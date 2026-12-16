// c++ -std=c++17 tests/test_names.cpp -o build/test_names && build/test_names
// The panel never shows internal names: the labels it makes, and the strings the panel code writes, are checked.
#include <cassert>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <vector>
#include "../src/names.h"

// The string literals on the lines of `file` that draw or set panel text (ImGui calls, status texts), not log lines.
static std::vector<std::string> panel_literals(const std::string &file) {
    std::ifstream in(file);
    assert(in && "source file");
    std::vector<std::string> out;
    std::string line;
    while (std::getline(in, line)) {
        bool panel = line.find("ImGui::") != std::string::npos || line.find("liveStatus") != std::string::npos || line.find("status =") != std::string::npos ||
                     line.find("status +=") != std::string::npos || line.find("->status") != std::string::npos || line.find("l.status") != std::string::npos ||
                     line.find("Status =") != std::string::npos;
        if (!panel || line.find("log_line") != std::string::npos)
            continue;
        for (size_t i = 0; i < line.size(); i++) {
            if (line[i] != '"' || (i && line[i - 1] == '\'' && i + 1 < line.size() && line[i + 1] == '\'')) // not a '"' character
                continue;
            std::string text;
            size_t k = i + 1;
            for (; k < line.size() && line[k] != '"'; k++)
                text += line[k] == '\\' && k + 1 < line.size() ? line[++k] : line[k];
            out.push_back(text);
            i = k;
        }
    }
    return out;
}

int main() {
    // the game's own figure names, a readable fallback
    assert(figure_name("fig04") == "No.04 Jill (Brainwashed)" && figure_name("FIG05.arc") == "No.05 Wesker");
    assert(figure_name("fig47") == "Ex. No.01 Chris (Warrior)" && figure_name("fig54") == "Ex. No.08 Jill & Josh");
    assert(figure_name("fig99") == "Figure 99" && figure_name("") == "a figure");
    for (const FigureName &f : kFigureNames)
        assert(!shows_internal_name(f.name));
    assert(character_label("sheva") == "Sheva" && costume_label("STARS") == "S.T.A.R.S." && costume_label("Clubbin") == "Clubbin'" &&
           costume_title("chris", "STARS") == "Chris (S.T.A.R.S.)");
    for (const char *light : {"HemiSphereLight", "Infinit_main", "Infinit_Back", "Infinit_SP", "Stage Point", "Infinit_Rim2"})
        assert(!shows_internal_name(light_label(light)) && !light_label(light).empty());
    assert(light_label("Infinit_main") == "Main light" && light_label("Infinit_Rim2") == "Rim2");
    // "Last loaded"
    assert(load_label("sheva\\Tribal\\N\\uPl01ShebaCos1.arc") == "Sheva (Tribal): N");
    assert(load_label("_cache\\fig44-lit667e35f2-94507b22.arc") == "No.44 Sheva (Rare) (made by Wardrobe)");
    for (const char *made : {"_cache\\ev309_00-npc1234abcd.arc", "_cache\\upl01shebaplain-bc19d025.arc", "_cache\\uom0019-floorless.arc",
                             "_cache\\swap\\pl2100_wd93efa69b.mod", "_cache\\v38-95818369-legs.arc", "x.arc"})
        assert(!shows_internal_name(load_label(made)));
    // cutscenes: the chapter (and its area) the game's checkpoint table gives their stage, or the episode
    assert(scene_title("ev100_02") == "Chapter 1-1 Civilian Checkpoint" && scene_title("EV309_00.arc") == "Chapter 5-3 Uroboros Research Facility");
    assert(scene_title("ev606_00") == "Chapter 3-1 Marshlands" && scene_title("ev512_00") == "Chapter 6-3 Bridge Deck");
    assert(scene_title("ev616_00") == "Lost in Nightmares" && scene_title("ev706_00") == "Lost in Nightmares" && scene_title("ev704_10") == "Desperate Escape");
    assert(scene_title("ev999_00") == "a cutscene" && scene_title("evfpl12") == "a cutscene" && scene_title("") == "a cutscene");
    for (const StageChapter &st : kStageChapters) {
        char key[16];
        snprintf(key, sizeof key, "ev%03d_00", st.stage);
        assert(scene_title(key) != "a cutscene" && !shows_internal_name(scene_title(key)));
    }
    const char *const wesker[] = {"ev309_00", "ev309_10", "ev503_00", "ev609_00", "ev613_00", "ev614_00"};
    assert(scene_titles(wesker, 6) == "Chapter 5-3 Uroboros Research Facility, Chapter 6-2 Main Deck, Chapter 6-1 Ship Deck, Chapter 4-1 Caves");
    assert(load_label("_cache\\ev309_00-npc1234abcd.arc") == "a cutscene in Chapter 5-3 Uroboros Research Facility (made by Wardrobe)");
    assert(load_label("sheva\\BSAA\\in Black v4\\event\\ev100_02.arc") == "Sheva (BSAA): in Black v4 (a cutscene in Chapter 1-1 Civilian Checkpoint)");
    // the Tint list's texture names
    assert(texture_words("pawn\\pl\\pl12\\model\\pl1200_14Skin_BM") == "Skin" && texture_words("pawn\\wp\\wp0e\\model\\wp0e_00knife_BM") == "Knife");
    assert(texture_words("pawn\\em\\em85\\model\\em8500_04_BM").empty() && texture_label("", "pawn\\em\\em85\\model\\em8500_04_BM", 2) == "Texture 3");
    assert(texture_label("Dress, belt", "x_BM", 0) == "Dress, belt");
    // the checker itself
    for (const char *bad : {"fig04", "cache\\fig04-lit.arc", "pl0d", "PL12", "em80", "ev309_00", "uPl01ShebaCos1.arc", "pl1200_14Skin_BM", "Sheva pl21"})
        assert(shows_internal_name(bad));
    for (const char *good : {"Sheva (Tribal)", "place", "Green Viper", "every", "No.04 Jill (Brainwashed)", "Story Wesker in cutscenes", "plain"})
        assert(!shows_internal_name(good));
    // the panel code's own strings
    std::string src = __FILE__;
    src = src.substr(0, src.find_last_of("/\\") + 1) + "../src/";
    int checked = 0;
    for (const char *file : {"panel.cpp", "figures.cpp", "figures_lights.cpp", "presets.cpp", "parts.cpp", "tints.cpp", "stockings_panel.cpp",
                             "stockings.cpp", "scenes.cpp", "live.cpp"})
        for (const std::string &text : panel_literals(src + file)) {
            if (shows_internal_name(text))
                fprintf(stderr, "%s: panel text with an internal name: \"%s\"\n", file, text.c_str());
            assert(!shows_internal_name(text));
            checked++;
        }
    assert(checked > 100);
    printf("names: ok (%d panel strings)\n", checked);
}
