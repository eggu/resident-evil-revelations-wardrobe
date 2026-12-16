// A costume's named presets, one file per variant (Wardrobe\<character>\<costume>\_presets.ini for original,
// _presets_<id>.ini for a mod, preset_mod_id), one section each: its stockings spec, whether its glasses are hidden,
// and its Parts and Tint rows, as the INI keeps them. Pure, for tests/test_presets.cpp.
#pragma once
#include <cctype>
#include <cstdint>
#include <set>
#include <string_view>
#include "parts.h"
#include "stockings.h"
#include "tints.h"
static const char *const kPresetShuffle = "(shuffle)";
static const char *const kPresetNone = "(none)"; // a figure preset: no stockings, parts or tints
struct PresetSnapshot {
    std::vector<std::string> parts, tints; // "name=value" lines of [Parts ...] and [Tint ...]
    std::string stockings;                 // a spec line, empty for none
    int glasses = -1;                      // 1 hidden, 0 shown, -1 the costume has no glasses to hide
};
inline bool preset_decode(const std::vector<std::string> &lines, PresetSnapshot &out) {
    out = {};
    bool format = false;
    for (const auto &line : lines) {
        std::string key, value;
        if (!ini_pair(line, key, value)) return false;
        float rgb[3], colour[3], brightness, opacity;
        bool on;
        StockingSpec spec;
        if (key == "Format") { if (value != "2") return false; format = true; }
        else if (key == "Stockings") { if (!value.empty() && !stocking_spec_parse(value, spec)) return false; out.stockings = value; }
        else if (key == "Glasses") { if (value != "hide" && value != "show") return false; out.glasses = value == "hide"; }
        else if (key.compare(0, 5, "Part.") == 0 && key.size() > 5 && part_state_parse(value.c_str(), on, rgb, &opacity)) out.parts.push_back(key.substr(5) + "=" + value);
        else if (key.compare(0, 5, "Tint.") == 0 && key.size() > 5 && tint_controls_parse(value, colour, brightness, rgb, &opacity)) out.tints.push_back(key.substr(5) + "=" + value);
        else return false;
    }
    return format;
}
inline std::vector<std::string> preset_encode(const PresetSnapshot &s) {
    std::vector<std::string> lines = {"Format=2", "Stockings=" + s.stockings};
    if (s.glasses >= 0) lines.push_back(std::string("Glasses=") + (s.glasses ? "hide" : "show"));
    for (const auto &v : s.parts) lines.push_back("Part." + v);
    for (const auto &v : s.tints) lines.push_back("Tint." + v);
    return lines;
}
// A variant's id in file and INI names: empty for original, else 8 hex digits of its lower-case name (a mod's name may
// hold "[", "]", "=" or characters a file name cannot).
inline std::string preset_mod_id(const std::string &variant) {
    std::string low;
    for (char c : variant) low += (char)tolower((unsigned char)c);
    if (low == "original") return "";
    uint32_t h = 2166136261u;
    for (unsigned char c : low) h = (h ^ c) * 16777619u;
    char id[9];
    snprintf(id, sizeof id, "%08x", h);
    return id;
}
// Where a preset saved before presets belonged to a mod goes: the mods whose archives hold every texture its Tint rows
// name that the game's own archives do not (each of them, when several do); none (original) when it names no such texture or no mod
// holds them all. Texture sets in lower case.
inline std::vector<size_t> preset_owners(const PresetSnapshot &s, const std::set<std::string> &original, const std::vector<std::set<std::string>> &mods) {
    std::vector<std::string> own;
    for (const std::string &row : s.tints) {
        std::string texture;
        for (char c : row.substr(0, row.find('='))) texture += (char)tolower((unsigned char)c);
        if (!original.count(texture)) own.push_back(texture);
    }
    std::vector<size_t> out;
    if (own.empty()) return out;
    for (size_t i = 0; i < mods.size(); i++)
        if (std::all_of(own.begin(), own.end(), [&](const std::string &t) { return mods[i].count(t) != 0; }))
            out.push_back(i);
    return out;
}
// A name for a section of the presets file and an entry of the combo.
inline bool preset_name_valid(const std::string &name) {
    return !name.empty() && name[0] != ' ' && name[0] != '(' && name.size() < 64 && name.find_first_of("[]=\r\n") == std::string::npos;
}
// Clipboard envelope around the same settings used by saved presets.
inline constexpr std::string_view kPresetShareHeader = "RE5 Wardrobe preset 1";
inline constexpr size_t kPresetShareLimit = 65536;
struct SharedPreset {
    std::string costume, name;
    PresetSnapshot look;
};
inline std::string preset_share_encode(const SharedPreset &preset) {
    std::string text = std::string(kPresetShareHeader) + "\nCostume=" + preset.costume + "\nName=" + preset.name + "\n";
    for (const auto &line : preset_encode(preset.look))
        text += line + "\n";
    return text;
}
inline bool preset_share_decode(std::string_view text, SharedPreset &out) {
    if (text.size() > kPresetShareLimit)
        return false;
    auto next = [&]() {
        size_t end = text.find('\n');
        auto line = text.substr(0, end);
        text.remove_prefix(end == text.npos ? text.size() : end + 1);
        if (!line.empty() && line.back() == '\r')
            line.remove_suffix(1);
        return line;
    };
    if (next() != kPresetShareHeader)
        return false;
    auto costume = next(), name = next();
    if (costume.substr(0, 8) != "Costume=" || costume.size() == 8 || name.substr(0, 5) != "Name=")
        return false;
    SharedPreset parsed;
    parsed.costume = costume.substr(8);
    parsed.name = name.substr(5);
    auto printable = [](std::string_view line) {
        return std::none_of(line.begin(), line.end(), [](unsigned char c) { return c < 32 || c == 127; });
    };
    if (!printable(parsed.costume) || !printable(parsed.name) || !preset_name_valid(parsed.name) || parsed.name.back() == ' ')
        return false;
    std::vector<std::string> lines;
    size_t sectionSize = 1;
    while (!text.empty()) {
        auto line = next();
        if (!printable(line))
            return false;
        // Part and Tint keys become INI rows in the game's active settings.
        if ((line.substr(0, 5) == "Part." || line.substr(0, 5) == "Tint.") &&
            (line.size() <= 5 || std::string_view(" [;#").find(line[5]) != std::string_view::npos))
            return false;
        sectionSize += line.size() + 1;
        if (sectionSize > 32766)
            return false;
        lines.emplace_back(line);
    }
    if (!preset_decode(lines, parsed.look))
        return false;
    out = std::move(parsed);
    return true;
}
// A look drawn by shuffle and then edited in the panel becomes that preset, chosen: the edit sticks (no new draw at the
// next scene load) and Save keeps it in that preset.
inline std::string preset_choice_after_edit(const std::string &selected, const std::string &drawn, bool edited) {
    return selected == kPresetShuffle && edited && preset_name_valid(drawn) ? drawn : selected;
}
// "Random": one of the presets, never the one shown now when there are two or more; empty without presets.
inline std::string preset_random(const std::vector<std::string> &list, const std::string &shown, unsigned draw) {
    if (list.empty()) return "";
    size_t now = std::find(list.begin(), list.end(), shown) - list.begin();
    return list[stocking_shuffle_index(list.size(), now, draw)];
}
// The log line whenever what a costume wears changes: the preset ("(none)" for the costume as it comes), why, and the
// panel's selection when the two differ (a shuffle draw is the panel's "(shuffle)" and does not count).
inline std::string preset_drawn_line(const std::string &key, const std::string &drawn, const std::string &why, const std::string &selected) {
    std::string line = "Preset drawn " + key + ": " + (drawn.empty() ? "(none)" : drawn) + " (" + why + ")";
    if (selected != drawn && selected != kPresetShuffle)
        line += "; the panel shows " + (selected.empty() ? std::string("(none)") : selected);
    return line;
}
