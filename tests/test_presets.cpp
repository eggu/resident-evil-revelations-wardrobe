// c++ -std=c++17 tests/test_presets.cpp -o build/test_presets && build/test_presets
#include <cassert>
#include <cstdio>
#include <fstream>
#include "../src/presets.h"
int main() {
    {   // 6: an edited shuffle draw becomes that preset, chosen; nothing else changes the selection
        assert(preset_choice_after_edit(kPresetShuffle, "rose polka dot", true) == "rose polka dot");
        assert(preset_choice_after_edit(kPresetShuffle, "rose polka dot", false) == kPresetShuffle);
        assert(preset_choice_after_edit(kPresetShuffle, "", true) == kPresetShuffle); // nothing drawn yet
        assert(preset_choice_after_edit("black seamed classic", "rose polka dot", true) == "black seamed classic");
    }
    {   // 7: Random never repeats the shown preset when it can, covers the others, and works from nothing shown
        std::vector<std::string> list = {"a", "b", "c"};
        bool seen[3] = {};
        for (unsigned d = 0; d < 30; d++) {
            std::string pick = preset_random(list, "b", d);
            assert(pick != "b");
            seen[pick == "a" ? 0 : 2] = true;
        }
        assert(seen[0] && seen[2]);
        assert(preset_random({"only"}, "only", 7) == "only" && preset_random({}, "x", 1).empty());
        assert(!preset_random(list, "", 5).empty());
    }
    {   // 8: the drawn preset is logged, with the panel's selection when they differ
        assert(preset_drawn_line("sheva/Business", "rose polka dot", "figure preset", "black seamed classic") ==
               "Preset drawn sheva/Business: rose polka dot (figure preset); the panel shows black seamed classic");
        assert(preset_drawn_line("sheva/Business", "", "panel", "") == "Preset drawn sheva/Business: (none) (panel)");
        assert(preset_drawn_line("sheva/Business", "red fishnet", "shuffle", kPresetShuffle) == "Preset drawn sheva/Business: red fishnet (shuffle)");
    }
    PresetSnapshot s;
    std::vector<std::string> lines = {"Format=2", "Stockings=sheer|back seam||20,20,22|8,8,10|15|1", "Glasses=hide",
                                      "Part.shoes=on 20,20,22 40", "Tint.pawn\\hair=1 0 0 2 0.5"};
    assert(preset_decode(lines, s) && s.glasses == 1 && s.parts[0] == "shoes=on 20,20,22 40" && s.tints[0] == "pawn\\hair=1 0 0 2 0.5");
    assert(preset_encode(s) == lines); // round trip in a fixed order
    {
        SharedPreset shared{"sheva/Business", "Black silk", s}, back;
        std::string text = preset_share_encode(shared);
        assert(preset_share_decode(text, back) && back.costume == shared.costume && back.name == shared.name);
        assert(preset_encode(back.look) == lines);
        std::string crlf;
        for (char c : text) {
            if (c == '\n') crlf += '\r';
            crlf += c;
        }
        assert(preset_share_decode(crlf, back) && preset_share_encode(back) == text);
        assert(preset_share_decode(std::string_view(text).substr(0, text.size() - 1), back));
        assert(!preset_share_decode("RE5 Wardrobe preset 2\nCostume=sheva/Business\nName=Black silk\nFormat=2\n", back));
        assert(!preset_share_decode(text + "[another preset]\n", back));
        assert(!preset_share_decode(text + "Part.[bad]=on 20,20,22 40\n", back));
        std::string nul = text;
        nul.insert(nul.begin() + 24, '\0');
        assert(!preset_share_decode(nul, back));
        assert(!preset_share_decode(std::string(kPresetShareLimit + 1, 'x'), back));
        shared.name = "(shuffle)";
        assert(!preset_share_decode(preset_share_encode(shared), back));
    }
    assert(preset_decode({"Format=2", "Stockings="}, s) && s.stockings.empty() && s.glasses == -1 && s.parts.empty());
    assert(preset_encode(s) == (std::vector<std::string>{"Format=2", "Stockings="}));
    { // a look's own cut numbers go with it, as written
        const std::vector<std::string> cut = {"Format=2", "Stockings=sheer||crotchless|20,20,22|20,20,22|30|0.6|c=Crotch:3,CrotchHem:1"};
        assert(preset_decode(cut, s) && preset_encode(s) == cut);
    }
    for (const char *bad : {"Format=1", "Stockings=x", "Glasses=maybe", "Part.hair=invalid", "Tint.hair=nan 1 1", "Part.=on 1,2,3", "nonsense"})
        assert(!preset_decode({"Format=2", bad}, s) || std::string(bad) == "Format=1");
    assert(!preset_decode({"Format=1"}, s) && !preset_decode({"Stockings="}, s));
    assert(preset_name_valid("Navy pinstripe") && !preset_name_valid("") && !preset_name_valid(" x") && !preset_name_valid(kPresetShuffle) && !preset_name_valid("a=b"));
    for (const char *costume : {"business", "clubbin", "tribal", "excella"}) { // assets/sample_presets: four that load
        std::ifstream in(std::string("assets/sample_presets/") + costume + ".ini");
        std::vector<std::vector<std::string>> sections;
        for (std::string line; std::getline(in, line);)
            if (line[0] == '[') sections.emplace_back();
            else sections.back().push_back(line);
        assert(sections.size() >= 5);
        for (const auto &lines : sections) assert(preset_decode(lines, s) && !s.stockings.empty());
    }
    for (const char *costume : {"barry-STARS", "chris-BSAA", "chris-Heavy Metal", "chris-Lost in Nightmares", "chris-STARS",
                                "chris-Safari", "chris-Warrior", "irving-normal", "jill-BSAA", "jill-Battle Suit", "josh-BSAA",
                                "rebecca-STARS", "sheva-BSAA", "sheva-Fairy Tale", "wesker-Midnight", "wesker-STARS"}) {
        std::ifstream in(std::string("assets/sample_presets/parts/") + costume + ".ini"); // parts only, two or three
        std::vector<std::vector<std::string>> sections;
        for (std::string line; std::getline(in, line);)
            if (line[0] == '[') sections.emplace_back();
            else sections.back().push_back(line);
        assert(sections.size() >= 2 && sections.size() <= 3);
        for (const auto &lines : sections) assert(preset_decode(lines, s) && s.stockings.empty() && !s.parts.empty());
    }
    {   // presets per mod: ids for file and INI names, and where presets saved before go
        assert(preset_mod_id("original").empty() && preset_mod_id("Original").empty());
        assert(preset_mod_id("GLOSSY CLUBBIN SHEVA [new hair]").size() == 8 && preset_mod_id("a") != preset_mod_id("b"));
        assert(preset_mod_id("Hound Wolf") == preset_mod_id("hound wolf"));
        PresetSnapshot look;
        std::set<std::string> original{"pawn\\pl\\pl12\\model\\pl1200_14skin_bm"};
        std::vector<std::set<std::string>> mods{{"path\\to_textures\\shvknit", "pawn\\pl\\pl12\\model\\pl1200_14skin_bm"}, {"path\\to_textures\\shvknit"}, {"other"}};
        assert(preset_owners(look, original, mods).empty());                                          // nothing tinted: original
        look.tints = {"pawn\\pl\\pl12\\model\\pl1200_14Skin_BM=1 1 1 1"};
        assert(preset_owners(look, original, mods).empty());                                          // original's textures only
        look.tints.push_back("path\\to_textures\\SHVKnit=1 1 1 1 1 paint");
        assert(preset_owners(look, original, mods) == (std::vector<size_t>{0, 1}));                   // both mods hold it: each
        look.tints.push_back("x\\unknown=1 1 1 1");
        assert(preset_owners(look, original, mods).empty());                                          // no mod holds them all
    }
    puts("test_presets passed");
}
