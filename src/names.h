// The names the panel shows: the game's own (English) for figures, characters and costumes, and readable words for the
// rest; never a file, resource or texture name (fig04, pl0d, em80, ev309_00, uPl01ShebaCos1.arc, ..._BM). The log keeps
// the internal names. Pure code: tests/test_names.cpp.
#pragma once
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <string>

// The figure viewer's lists (mes_system_e in MsgResource_e.arc, tools/game_names.py): No.01-46 are fig01-fig46,
// Ex. No.01-10 fig47-fig56, in archive order (checked against each figure's actors: fig48 Sheva Fairy Tale, fig53
// Chris & Jill, fig54 Jill & Josh).
struct FigureName {
    const char *key, *name;
};
inline constexpr FigureName kFigureNames[] = {
    {"fig01", "No.01 Chris (BSAA)"},
    {"fig02", "No.02 Sheva (BSAA)"},
    {"fig03", "No.03 Josh"},
    {"fig04", "No.04 Jill (Brainwashed)"},
    {"fig05", "No.05 Wesker"},
    {"fig06", "No.06 Excella"},
    {"fig07", "No.07 Irving"},
    {"fig08", "No.08 Spencer"},
    {"fig09", "No.09 DeChant"},
    {"fig10", "No.10 Dave"},
    {"fig11", "No.11 Kirk"},
    {"fig12", "No.12 Reynard"},
    {"fig13", "No.13 Majini (Town A)"},
    {"fig14", "No.14 Majini (Town B)"},
    {"fig15", "No.15 Majini (Town C)"},
    {"fig16", "No.16 Majini (Town D)"},
    {"fig17", "No.17 Majini (Cephalo)"},
    {"fig18", "No.18 Majini (Agitator)"},
    {"fig19", "No.19 Majini (Wetlands A)"},
    {"fig20", "No.20 Majini (Wetlands B)"},
    {"fig21", "No.21 Majini (Wetlands C)"},
    {"fig22", "No.22 Giant Majini"},
    {"fig23", "No.23 Majini (Base A)"},
    {"fig24", "No.24 Majini (Base B)"},
    {"fig25", "No.25 Majini (Duvalia)"},
    {"fig26", "No.26 Reaper"},
    {"fig27", "No.27 Big man Majini"},
    {"fig28", "No.28 Executioner Majini"},
    {"fig29", "No.29 Chainsaw Majini"},
    {"fig30", "No.30 Gatling gun Majini"},
    {"fig31", "No.31 Motorcycle Majini"},
    {"fig32", "No.32 Uroboros"},
    {"fig33", "No.33 Licker β"},
    {"fig34", "No.34 Kipepeo"},
    {"fig35", "No.35 Bui kichwa"},
    {"fig36", "No.36 Adjule"},
    {"fig37", "No.37 Crocodile"},
    {"fig38", "No.38 Uroboros Aheri"},
    {"fig39", "No.39 U-8"},
    {"fig40", "No.40 Popokarimu"},
    {"fig41", "No.41 Ndesu"},
    {"fig42", "No.42 Irving (Transformed)"},
    {"fig43", "No.43 Chris (Rare)"},
    {"fig44", "No.44 Sheva (Rare)"},
    {"fig45", "No.45 Jill (Rare)"},
    {"fig46", "No.46 Wesker (Rare)"},
    {"fig47", "Ex. No.01 Chris (Warrior)"},
    {"fig48", "Ex. No.02 Sheva (Fairy Tale)"},
    {"fig49", "Ex. No.03 Chris (Heavy Metal)"},
    {"fig50", "Ex. No.04 Sheva (Business)"},
    {"fig51", "Ex. No.05 Barry"},
    {"fig52", "Ex. No.06 Rebecca"},
    {"fig53", "Ex. No.07 Chris & Jill"},
    {"fig54", "Ex. No.08 Jill & Josh"},
    {"fig55", "Ex. No.09 Chris & Sheva 1"},
    {"fig56", "Ex. No.10 Chris & Sheva 2"},
};
// The chapter select's chapters and areas (mes_system_e), chapter 0-15 = 1-1 ... 6-3.
struct ChapterName {
    const char *chapter, *area;
};
inline constexpr ChapterName kChapters[] = {
    {"Chapter 1-1", "Civilian Checkpoint"},
    {"Chapter 1-2", "Public Assembly"},
    {"Chapter 2-1", "Storage Facility"},
    {"Chapter 2-2", "Train Station"},
    {"Chapter 2-3", "Savanna"},
    {"Chapter 3-1", "Marshlands"},
    {"Chapter 3-2", "Execution Ground"},
    {"Chapter 3-3", "Oil Field"},
    {"Chapter 4-1", "Caves"},
    {"Chapter 4-2", "Worship Area"},
    {"Chapter 5-1", "Underground Garden"},
    {"Chapter 5-2", "Experimental Facility"},
    {"Chapter 5-3", "Uroboros Research Facility"},
    {"Chapter 6-1", "Ship Deck"},
    {"Chapter 6-2", "Main Deck"},
    {"Chapter 6-3", "Bridge Deck"},
};
// Each stage's chapter from the game's checkpoint table (0x10cafb0 in the running image, tools/game_names.py): the
// chapter where it is first played (a stage across a chapter's end counts for the earlier one). 16: Lost in
// Nightmares, 17: Desperate Escape (their checkpoints, 14000s and 15000s). A cutscene archive evNNN_NN belongs to
// stage NNN (ev606 to stage 606, the Spencer estate flashback in chapter 3-1).
struct StageChapter {
    int stage, chapter;
};
inline constexpr StageChapter kStageChapters[] = {
    {601, 0},
    {100, 0},
    {115, 0},
    {116, 0},
    {114, 0},
    {102, 1},
    {117, 1},
    {103, 1},
    {118, 1},
    {104, 2},
    {113, 2},
    {105, 2},
    {106, 2},
    {615, 2},
    {119, 3},
    {107, 3},
    {108, 3},
    {109, 4},
    {111, 4},
    {606, 5},
    {200, 5},
    {202, 5},
    {201, 6},
    {207, 6},
    {203, 6},
    {209, 6},
    {204, 7},
    {607, 7},
    {205, 7},
    {313, 8},
    {300, 8},
    {301, 8},
    {614, 8},
    {302, 9},
    {303, 9},
    {312, 9},
    {305, 10},
    {304, 10},
    {310, 11},
    {316, 11},
    {307, 11},
    {308, 11},
    {314, 12},
    {315, 12},
    {311, 12},
    {309, 12},
    {609, 12},
    {500, 13},
    {501, 13},
    {613, 13},
    {503, 14},
    {504, 14},
    {511, 14},
    {512, 15},
    {505, 15},
    {612, 15},
    {506, 15},
    {610, 15},
    {508, 15},
    {611, 15},
    {616, 16},
    {700, 16},
    {701, 16},
    {705, 16},
    {706, 16},
    {617, 16},
    {618, 17},
    {702, 17},
    {703, 17},
    {620, 17},
    {704, 17},
    {619, 17},
};
inline const char *const kEpisodes[] = {"Lost in Nightmares", "Desperate Escape"}; // mes_system_e
inline std::string names_lower(std::string s) {
    for (char &c : s)
        c = (char)tolower((unsigned char)c);
    return s;
}
// "fig04" or "fig04.arc" -> "No.04 Jill (Brainwashed)"; another figure: "Figure <n>".
inline std::string figure_name(const std::string &key) {
    std::string low = names_lower(key.substr(0, 5));
    for (const FigureName &f : kFigureNames)
        if (low == f.key)
            return f.name;
    int n = low.size() == 5 && !low.compare(0, 3, "fig") ? atoi(low.c_str() + 3) : 0;
    return n > 0 ? "Figure " + std::to_string(n) : "a figure";
}
// A character as the game names it (Coop_eng.gmd: Jill, Chris, ..., O'Brian, Rachael, HUNK).
inline std::string character_label(const std::string &name) {
    if (name == "obrian")
        return "O'Brian";
    if (name == "hunk")
        return "HUNK";
    std::string out = name;
    if (!out.empty())
        out[0] = (char)toupper((unsigned char)out[0]);
    return out;
}
// Raid order from the Steam select table at 0x1083dec (stride 0x74).
// Campaign-only models and single outfits use descriptive labels.
inline std::string costume_label(const std::string &name) {
    static constexpr struct { const char *id, *label; } outfits[] = {
        {"1010", "Diver"}, {"1110", "Beach"}, {"1310", "Pirate"}, {"1210", "Scuba Gear"},
        {"1100", "Snowy Mountain"}, {"1000", "Diver"}, {"1300", "Sailor"},
        {"1200", "Scuba Gear"}, {"1400", "Diver (Campaign)"},
        {"1020", "Diver"}, {"1120", "Beach"}, {"1220", "Vintage (FBC)"}, {"1420", "Diver (Campaign)"},
        {"1130", "Snowy Mountain"}, {"1030", "Diver"}, {"1230", "Vintage (FBC)"}, {"1330", "Diver (Campaign)"},
        {"1140", "Snowy Mountain"}, {"1040", "Home Base"}, {"1240", "Ninja"},
        {"1150", "Snowy Mountain"}, {"1050", "Home Base"}, {"1250", "Snowy Mountain (Campaign)"},
        {"1060", "BSAA Office"}, {"1070", "FBC Agent"}, {"1080", "Suit"},
        {"1090", "Veltro"}, {"10a0", "FBC Diver"}, {"10b0", "U.S.S. Gear"},
    };
    for (const auto &outfit : outfits)
        if (name == outfit.id)
            return outfit.label;
    return name;
}
inline std::string costume_title(const std::string &character, const std::string &costume) { return character_label(character) + " (" + costume_label(costume) + ")"; }
// A figure light by the scheduler's node name (HemiSphereLight, Infinit_main, Infinit_Back, Infinit_SP) or the bound
// stage light: what it does.
inline std::string light_label(const std::string &name) {
    std::string low = names_lower(name);
    if (low == "hemispherelight")
        return "Ambient light";
    if (low == "infinit_main")
        return "Main light";
    if (low == "infinit_back")
        return "Back light";
    if (low == "infinit_sp")
        return "Second light";
    if (low == "stage point")
        return "Stage light";
    std::string out; // another: its words
    for (char c : name.compare(0, 8, "Infinit_") ? name : name.substr(8))
        out += c == '_' ? ' ' : c;
    return out.empty() ? "Light" : out;
}
// A cutscene archive ("ev309_00", "ev309_00.arc", "ev309_00-npc1234.arc") as the game names where it plays:
// "Chapter 3-1 Marshlands", "Lost in Nightmares"; "a cutscene" for one not in the table.
inline std::string scene_title(const std::string &key) {
    std::string low = names_lower(key);
    if (low.size() < 5 || low.compare(0, 2, "ev") || !isdigit((unsigned char)low[2]) || !isdigit((unsigned char)low[3]) || !isdigit((unsigned char)low[4]))
        return "a cutscene";
    int stage = atoi(low.substr(2, 3).c_str());
    for (const StageChapter &s : kStageChapters)
        if (s.stage == stage)
            return s.chapter < 16 ? std::string(kChapters[s.chapter].chapter) + " " + kChapters[s.chapter].area : kEpisodes[s.chapter - 16];
    return "a cutscene";
}
// The places a list of cutscene archives play, each once, in the list's order: "Chapter 3-1 Marshlands, ...".
inline std::string scene_titles(const char *const *keys, size_t n) {
    std::string out;
    for (size_t i = 0; i < n; i++) {
        std::string title = scene_title(keys[i]);
        if (title != "a cutscene" && out.find(title) == std::string::npos)
            out += (out.empty() ? "" : ", ") + title;
    }
    return out;
}
// The last archive the game was served (relative to Wardrobe\), for "Last loaded": a mod variant as
// "Character (Costume): mod", an archive Wardrobe made as what it is for.
// A downloaded mod's folder name without the Nexus Mods download suffix: "Neon Sheva-101-1-1700000001" (id, version,
// upload time) and "Wolf Pack Sheva 107 1 2026-01-25T05-04Z StUvWxYzA" (id, version, date, token) -> the name.
inline std::string download_name(const std::string &folder) {
    auto number = [](const std::string &t, bool version) {
        if (version && t.size() > 1 && (t[0] == 'v' || t[0] == 'V'))
            return std::all_of(t.begin() + 1, t.end(), [](char c) { return isdigit((unsigned char)c) || c == '.'; });
        return !t.empty() && std::all_of(t.begin(), t.end(), [&](char c) { return isdigit((unsigned char)c) || (version && c == '.'); });
    };
    std::string s = folder;
    size_t token = s.find_last_of(' '), date = token == std::string::npos || !token ? std::string::npos : s.find_last_of(' ', token - 1);
    std::string d = date == std::string::npos ? "" : s.substr(date + 1, token - date - 1);
    if (d.size() == 17 && d[4] == '-' && d[7] == '-' && d[10] == 'T' && d[13] == '-' && d[16] == 'Z') { // the newer style
        s.resize(date);
        for (int k = 0, at; k < 2 && (at = (int)s.find_last_of(' ')) > 0 && number(s.substr(at + 1), true); k++)
            s.resize(at);
    } else if (size_t dash = s.find_last_of('-'); dash != std::string::npos && s.size() - dash > 9 && number(s.substr(dash + 1), false)) {
        for (s.resize(dash); (dash = s.find_last_of('-')) != std::string::npos && number(s.substr(dash + 1), true);)
            s.resize(dash);
    }
    while (!s.empty() && (s.back() == ' ' || s.back() == '-'))
        s.pop_back();
    return s.empty() ? folder : s;
}
inline std::string load_label(const std::string &relative) {
    std::string low = names_lower(relative);
    size_t slash = low.find_last_of('\\');
    std::string base = slash == std::string::npos ? low : low.substr(slash + 1);
    if (!low.compare(0, 7, "_cache\\")) {
        if (!base.compare(0, 3, "fig") && base.size() > 5 && isdigit((unsigned char)base[3]))
            return figure_name(base) + " (made by Wardrobe)";
        if (!base.compare(0, 2, "ev") && base.size() > 3 && isdigit((unsigned char)base[2]))
            return (scene_title(base) == "a cutscene" ? std::string("a cutscene") : "a cutscene in " + scene_title(base)) + " (made by Wardrobe)";
        if (base.find("plain") != std::string::npos)
            return "a Plain costume (made by Wardrobe)";
        if (!base.compare(0, 7, "uom0019"))
            return "the figure stand";
        if (low.find("\\swap\\") != std::string::npos)
            return "a changed model";
        return "a costume made by Wardrobe";
    }
    if (!low.compare(0, 6, "_mods\\")) { // a downloaded mod (Wardrobe\_mods\<its folder>\...)
        size_t end = relative.find('\\', 6);
        std::string mod = "a downloaded mod: " + download_name(relative.substr(6, end == std::string::npos ? std::string::npos : end - 6));
        if (!base.compare(0, 2, "ev") && base.size() > 4 && isdigit((unsigned char)base[2]))
            mod += scene_title(base) == "a cutscene" ? " (a cutscene)" : " (a cutscene in " + scene_title(base) + ")";
        return mod;
    }
    // character\costume\mod\...
    size_t a = relative.find('\\'), b = a == std::string::npos ? a : relative.find('\\', a + 1), c = b == std::string::npos ? b : relative.find('\\', b + 1);
    if (c == std::string::npos)
        return "a mod";
    std::string mod = costume_title(relative.substr(0, a), relative.substr(a + 1, b - a - 1)) + ": " + relative.substr(b + 1, c - b - 1);
    if (!base.compare(0, 2, "ev") && base.size() > 4 && isdigit((unsigned char)base[2])) // a mod's own cutscene archive
        mod += scene_title(base) == "a cutscene" ? " (a cutscene)" : " (a cutscene in " + scene_title(base) + ")";
    return mod;
}
// True when a text shown in the panel holds an internal name: figNN, plNN (a pawn folder: two hex digits, a digit among
// them), emNN, evNNN, a .arc file or a texture (_BM, _NM, _MM).
inline bool shows_internal_name(const std::string &text) {
    std::string t = names_lower(text);
    auto word_start = [&](size_t i) { return i == 0 || !isalnum((unsigned char)t[i - 1]); };
    for (size_t i = 0; i + 2 < t.size() + 1; i++) {
        if (!word_start(i))
            continue;
        auto digits = [&](size_t from, size_t n) {
            for (size_t k = 0; k < n; k++)
                if (from + k >= t.size() || !isdigit((unsigned char)t[from + k]))
                    return false;
            return true;
        };
        if (!t.compare(i, 3, "fig") && digits(i + 3, 2))
            return true;
        if (!t.compare(i, 2, "em") && digits(i + 2, 2))
            return true;
        if (!t.compare(i, 2, "ev") && digits(i + 2, 3))
            return true;
        if (!t.compare(i, 2, "pl") && i + 3 < t.size() && isxdigit((unsigned char)t[i + 2]) && isxdigit((unsigned char)t[i + 3]) &&
            (isdigit((unsigned char)t[i + 2]) || isdigit((unsigned char)t[i + 3])))
            return true;
    }
    return t.find(".arc") != std::string::npos || t.find("_bm") != std::string::npos || t.find("_nm") != std::string::npos ||
           t.find("_mm") != std::string::npos;
}
// A texture's name as words (the Tint list): its file name without the id parts (pl1200, em8500, wp0e, evf0100), the
// numbers before a word and the map kind: "pl1200_14Skin_BM" -> "Skin", "wp0e_00knife_BM" -> "Knife"; empty when
// nothing readable is left.
inline std::string texture_words(const std::string &path) {
    size_t slash = path.find_last_of('\\');
    std::string base = slash == std::string::npos ? path : path.substr(slash + 1), out, token;
    auto flush = [&]() {
        std::string low = names_lower(token);
        size_t letters = 0;
        while (letters < low.size() && isalpha((unsigned char)low[letters]))
            letters++;
        bool id = letters >= 1 && letters <= 3 && letters < low.size() && isdigit((unsigned char)low[letters]); // pl1200, em8500, wp0e, evf0100
        bool kind = low == "bm" || low == "nm" || low == "mm" || low == "cmm" || low == "dm" || low == "hq" || low == "360";
        if (!id && !kind) {
            size_t from = 0;
            while (from < token.size() && isdigit((unsigned char)token[from]))
                from++;
            std::string word = token.substr(from);
            if (!word.empty())
                out += (out.empty() ? "" : " ") + word;
        }
        token.clear();
    };
    for (char c : base)
        c == '_' ? flush() : (void)(token += c);
    flush();
    if (!out.empty())
        out[0] = (char)toupper((unsigned char)out[0]);
    return shows_internal_name(out) ? "" : out;
}
// The Tint list's name for texture `index` (0 on) of a costume: the parts that use it (parts.ini), else its words,
// else "Texture <n>".
inline std::string texture_label(const std::string &parts, const std::string &path, size_t index) {
    if (!parts.empty())
        return parts;
    std::string words = texture_words(path);
    return words.empty() ? "Texture " + std::to_string(index + 1) : words;
}
