// A costume's named presets, a section each in Wardrobe\_presets\<character>\<costume>.ini: every choice made for it, as
// the INI keeps them: its mod, body shape, and Parts and Repaint rows (RE6 Wardrobe's costume presets). Pure, for
// tests/test_presets.cpp.
#pragma once
#include <cstdlib>
#include <cctype>
#include <cstdint>
#include <optional>
#include <string_view>
#include "jill.h"
#include "parts.h"
#include "shape.h"
#include "tints.h"
static const char *const kPresetShuffle = "(shuffle)", *const kPresetOriginal = "original";
struct PresetSnapshot {
    std::optional<std::string> mod;        // a variant's name, "original" or "(shuffle)"; unset: left as it is
    std::optional<std::string> shape;      // "bust,waist,hips[,thighs,calves]"; unset: the costume has none, or left as it is
    std::vector<std::string> parts, tints; // "name=value" lines of [Parts ...] and [Tint ...]
    std::vector<std::string> suit;         // of the worn mod's own parts (parts_suit_section)
};
inline bool preset_decode(const std::vector<std::string> &lines, PresetSnapshot &out) {
    out = {};
    bool format = false;
    for (const auto &line : lines) {
        std::string key, value;
        if (!ini_pair(line, key, value))
            return false;
        float rgb[3], colour[3], brightness, opacity;
        bool on;
        figure::Figure f;
        auto row = [&](const char *kind) { return key.compare(0, 5, kind) == 0 && key.size() > 5; };
        if (key == "Format") {
            if (value != "2")
                return false;
            format = true;
        } else if (key == "Mod") {
            if (value.empty())
                return false;
            out.mod = value;
        } else if (key == "Shape") {
            if (!figure::parse(value, f))
                return false;
            out.shape = value;
        } else if (row("Part.") && part_state_parse(value.c_str(), on, rgb, &opacity))
            out.parts.push_back(key.substr(5) + "=" + value);
        else if (row("Suit.") && part_state_parse(value.c_str(), on, rgb, &opacity))
            out.suit.push_back(key.substr(5) + "=" + value);
        else if (row("Tint.") && tint_controls_parse(value, colour, brightness, rgb, &opacity))
            out.tints.push_back(key.substr(5) + "=" + value);
        else
            return false;
    }
    return format;
}
inline std::vector<std::string> preset_encode(const PresetSnapshot &s) {
    std::vector<std::string> lines = {"Format=2"};
    if (s.mod)
        lines.push_back("Mod=" + *s.mod);
    if (s.shape)
        lines.push_back("Shape=" + *s.shape);
    for (const auto &v : s.parts)
        lines.push_back("Part." + v);
    for (const auto &v : s.tints)
        lines.push_back("Tint." + v);
    for (const auto &v : s.suit)
        lines.push_back("Suit." + v);
    return lines;
}
// Whether the costume (now) looks as the preset (saved) says, of what the preset speaks of.
inline bool preset_same(PresetSnapshot now, const PresetSnapshot &saved) {
    if (!saved.mod)
        now.mod.reset();
    if (!saved.shape)
        now.shape.reset();
    return preset_encode(now) == preset_encode(saved);
}
// The body a costume's textures are named for: some wear another's (jill.h body_id).
inline std::string preset_body(const std::string &costume) {
    static const char *const kBorrowed[][2] = {{"1400", "1000"}, {"1420", "1020"}, {"1250", "1150"}, {"1330", "1030"}};
    for (const auto &b : kBorrowed)
        if (costume == b[0])
            return b[1];
    return costume;
}
// A preset saved on one costume (from) as another of the same character (to) wears it: the same mod there, under the name it
// has on that costume (a mod made for `from` is "<mod> (<its costume>)" there, costume_transfers), with its Repaint rows on
// the textures' names there. Its Parts rows are of `from`'s own clothes and are left out. Empty: the look has no mod, or `to`
// cannot wear it. The other way round it is the same rule (Save on a shared preset). `has(name)`: `to` lists that mod.
template <typename Has>
std::optional<PresetSnapshot> preset_worn_on(const PresetSnapshot &s, const std::string &from, const std::string &to, const std::string &fromLabel, const std::string &toLabel, Has has) {
    if (!s.mod || *s.mod == kPresetShuffle || lower(*s.mod) == kPresetOriginal)
        return std::nullopt;
    const std::string own = " (" + toLabel + ")", &mod = *s.mod;
    std::string name = mod;
    if (!has(name) && mod.size() > own.size() && mod.compare(mod.size() - own.size(), own.size(), own) == 0)
        name = mod.substr(0, mod.size() - own.size());
    if (!has(name))
        name = mod + " (" + fromLabel + ")";
    if (!has(name))
        return std::nullopt;
    PresetSnapshot out = s;
    out.mod = name, out.parts.clear();
    const std::string old = "pl" + preset_body(from), now = "pl" + preset_body(to);
    for (std::string &row : out.tints)
        for (size_t at = 0; (at = lower(row).find(old, at)) != std::string::npos && at < row.find('='); at += now.size())
            row.replace(at, old.size(), now);
    return out;
}
// A mod's id in the INI ([Tint <costume> @ <id>]): empty for original, else 8 hex digits of its lower-case name (a mod's
// name may hold "[", "]" or "=").
inline std::string preset_mod_id(const std::string &variant) {
    const std::string low = lower(variant);
    if (low == kPresetOriginal)
        return "";
    uint32_t h = 2166136261u;
    for (unsigned char c : low)
        h = (h ^ c) * 16777619u;
    char id[9];
    snprintf(id, sizeof id, "%08x", h);
    return id;
}
// A name for a section of the presets file and an entry of the combo.
inline bool preset_name_valid(const std::string &name) {
    return !name.empty() && name[0] != ' ' && name.back() != ' ' && name[0] != '(' && name.size() < 64 && name.find_first_of("[]=\r\n") == std::string::npos;
}
// A preset's name (UTF-8) as the INI files hold it: other than ASCII, and "%", as %XX. Windows reads them in the system's
// code page, which has no room for every name.
inline std::string preset_ini_name(const std::string &name) {
    std::string out;
    for (unsigned char c : name) {
        char hex[4];
        snprintf(hex, sizeof hex, "%%%02X", c);
        out += c >= 128 || c == '%' ? std::string(hex) : std::string(1, (char)c);
    }
    return out;
}
inline std::string preset_name_of(const std::string &ini) {
    std::string out;
    for (size_t i = 0; i < ini.size(); i++)
        if (ini[i] == '%' && i + 2 < ini.size() && isxdigit((unsigned char)ini[i + 1]) && isxdigit((unsigned char)ini[i + 2]))
            out += (char)strtoul(ini.substr(i + 1, 2).c_str(), nullptr, 16), i += 2;
        else
            out += ini[i];
    return out;
}
// Clipboard envelope around the same settings used by saved presets.
inline constexpr std::string_view kPresetShareHeader = "RERev Wardrobe preset 1";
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
    if (!printable(parsed.costume) || !printable(parsed.name) || !preset_name_valid(parsed.name))
        return false;
    std::vector<std::string> lines;
    size_t sectionSize = 1;
    while (!text.empty()) {
        auto line = next();
        if (!printable(line))
            return false;
        // Part, Tint and Suit keys become INI rows in the game's active settings.
        if ((line.substr(0, 5) == "Part." || line.substr(0, 5) == "Tint." || line.substr(0, 5) == "Suit.") &&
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
// "Random" and the shuffle: one of the presets, never the one shown now when there are two or more; empty without presets.
inline std::string preset_random(const std::vector<std::string> &list, const std::string &shown, unsigned draw) {
    if (list.empty())
        return "";
    const size_t now = std::find(list.begin(), list.end(), shown) - list.begin();
    if (now == list.size() || list.size() == 1)
        return list[draw % list.size()];
    const size_t pick = draw % (list.size() - 1);
    return list[pick >= now ? pick + 1 : pick];
}
// The log line whenever what a costume wears changes: the preset ("(none)" for the costume as it comes), why, and the
// panel's selection when the two differ (a shuffle draw is the panel's "(shuffle)" and does not count).
inline std::string preset_drawn_line(const std::string &key, const std::string &drawn, const std::string &why, const std::string &selected) {
    std::string line = "Preset drawn " + key + ": " + (drawn.empty() ? "(none)" : drawn) + " (" + why + ")";
    if (selected != drawn && selected != kPresetShuffle)
        line += "; the panel shows " + (selected.empty() ? std::string("(none)") : selected);
    return line;
}
