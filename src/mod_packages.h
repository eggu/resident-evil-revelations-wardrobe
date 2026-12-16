// Downloaded mods as they come (local/mod-package-review.md): the user drops a mod's extracted folder into
// Wardrobe\_mods, whatever its layout (nativePC\archive\game\chara\pl\pl<NNNN> at its root or under folders of its
// own, part of that path, bare .arc files). Each archive's name tells its character and costume (costume_slot); each
// Fluffy Mod Manager option (a folder with modinfo.ini) or, without one, each distinct folder of archives is one variant
// of every costume it dresses. Pure code: tests/test_mod_packages.cpp.
#pragma once
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>
#include "costumes.h"
#include "names.h"

struct ModEntry {
    std::string path; // relative to the mod's folder, '\\' between folders
    std::string text; // a modinfo.ini's contents (other files: empty)
};
struct ModVariant {
    std::string character, costume;
    std::vector<std::string> files; // its costume archives (and the option's figure archives), paths as in ModEntry
};
struct ModOption {
    std::string name, root;          // the name the panel shows; the option's folder in the mod ("" its top)
    std::vector<ModVariant> variants;
    std::vector<std::string> events; // cutscene archives (event\ or not): the scan gives each to the costume owning it
    std::vector<std::string> loose = {}; // loose files under nativePC\sound (a new voice): served while a costume of it
                                         // is worn, those the game lacks only (selection.cpp)
};
struct ModSkip {
    std::string reason;
    std::vector<std::string> paths;
};
struct ModPackage {
    std::vector<ModOption> options;
    std::vector<ModSkip> skipped;
    std::string refused; // why nothing of it is added (no costume archive, a game-wide pack), empty when it is
};
static const size_t kModWideCostumes = 8; // a mod dressing more costumes is a game-wide pack (the HD pack: 32)

namespace mod_detail {
inline std::string parent(const std::string &path) {
    size_t at = path.find_last_of('\\');
    return at == std::string::npos ? std::string() : path.substr(0, at);
}
inline std::string leaf(const std::string &path) { return path.substr(path.find_last_of('\\') + 1); }
inline std::string extension(const std::string &path) {
    std::string name = lower(leaf(path));
    size_t dot = name.find_last_of('.');
    return dot == std::string::npos ? std::string() : name.substr(dot + 1);
}
inline std::string trim(const std::string &s) {
    size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}
// A value of modinfo.ini ("name=..."), its key in any case; UTF-16 files come as bytes and are read as ASCII.
inline std::string modinfo_value(std::string text, const std::string &key) {
    if (text.size() >= 2 && (uint8_t)text[0] == 0xff && (uint8_t)text[1] == 0xfe)
        text.erase(std::remove(text.begin(), text.end(), '\0'), text.end()), text.erase(0, 2);
    if (text.compare(0, 3, "\xef\xbb\xbf") == 0)
        text.erase(0, 3);
    for (size_t at = 0; at < text.size();) {
        size_t end = text.find('\n', at), eq = text.find('=', at);
        if (end == std::string::npos)
            end = text.size();
        if (eq < end && lower(trim(text.substr(at, eq - at))) == key) {
            std::string value;
            for (char c : trim(text.substr(eq + 1, end - eq - 1)))
                if ((uint8_t)c >= 0x20)
                    value += c;
            return value;
        }
        at = end + 1;
    }
    return "";
}
// The folder an archive's option starts at without a modinfo.ini: its own, game folders left out
// ("X\\nativePC\\archive\\game\\chara\\pl\\pl1010" -> "X").
inline bool game_folder(const std::string &last) {
    static const char *const names[] = {"event", "nativepc", "archive", "game", "chara", "pl"};
    for (const char *n : names)
        if (last == n)
            return true;
    return last.size() == 6 && last.compare(0, 2, "pl") == 0 && std::all_of(last.begin() + 2, last.end(), [](char c) { return isxdigit((unsigned char)c); });
}
inline std::string game_root(std::string dir) {
    for (;;) {
        std::string last = lower(leaf(dir));
        if (dir.empty() || !game_folder(last))
            return dir;
        dir = parent(dir);
    }
}
inline void skip(ModPackage &p, const std::string &reason, const std::string &path) {
    auto s = std::find_if(p.skipped.begin(), p.skipped.end(), [&](const ModSkip &k) { return k.reason == reason; });
    if (s == p.skipped.end())
        p.skipped.push_back({reason, {path}});
    else
        s->paths.push_back(path);
}
// The part of a folder name its siblings do not share at the start, cut at a word ("SHINY CLUBBIN SHEVA [new hair]"
// beside "...[old hair]" -> "[new hair]").
inline std::string distinct(const std::string &name, const std::vector<std::string> &others) {
    size_t common = name.size();
    for (const std::string &o : others) {
        size_t n = 0;
        while (n < name.size() && n < o.size() && tolower((unsigned char)name[n]) == tolower((unsigned char)o[n]))
            n++;
        common = std::min(common, n);
    }
    while (common > 0 && name[common - 1] != ' ')
        common--;
    std::string rest = trim(name.substr(common));
    return rest.empty() ? name : rest;
}
} // namespace mod_detail

// The options of a mod's folder (`folder`: its name in Wardrobe\_mods) from its files.
inline ModPackage mod_package(const std::string &folder, std::vector<ModEntry> entries) {
    using namespace mod_detail;
    ModPackage p;
    std::sort(entries.begin(), entries.end(), [](const ModEntry &a, const ModEntry &b) { return lower(a.path) < lower(b.path); });
    std::vector<const ModEntry *> infos; // modinfo.ini files: each folder holding one is an option
    for (const ModEntry &e : entries)
        if (lower(leaf(e.path)) == "modinfo.ini")
            infos.push_back(&e);
    auto option_of = [&](const std::string &file) -> ModOption & {
        std::string root;
        const ModEntry *info = nullptr;
        for (std::string dir = parent(file);; dir = parent(dir)) { // the nearest modinfo.ini above it
            for (const ModEntry *i : infos)
                if (lower(parent(i->path)) == lower(dir))
                    info = i;
            if (info || dir.empty())
                break;
        }
        root = info ? parent(info->path) : game_root(parent(file));
        auto o = std::find_if(p.options.begin(), p.options.end(), [&](const ModOption &x) { return lower(x.root) == lower(root); });
        if (o != p.options.end())
            return *o;
        std::string name = info ? modinfo_value(info->text, "name") : "", addon = info ? modinfo_value(info->text, "addonfor") : "";
        if (!name.empty() && !addon.empty())
            name = addon + " - " + name;
        if (name.empty())
            name = root.empty() ? download_name(folder) : leaf(root);
        p.options.push_back(ModOption{name, root, {}, {}});
        return p.options.back();
    };
    std::vector<std::pair<std::string, std::string>> figures; // option root, file
    for (const ModEntry &e : entries) {
        std::string ext = extension(e.path), name = leaf(e.path), key = arc_key(e.path);
        Slot slot;
        if (lower(name) == "modinfo.ini")
            continue;
        if (!loose_key(e.path).empty()) // its option: the one of the folder holding its nativePC
            option_of(e.path.substr(0, e.path.size() - loose_key(e.path).size()) + "x").loose.push_back(e.path);
        else if (ext == "dll" || ext == "asi" || ext == "exe" || ext == "bat" || ext == "cmd")
            skip(p, "a program, never run by Wardrobe", e.path);
        else if (ext != "arc")
            skip(p, ext == "txt" || ext == "ini" || ext == "md" || ext == "pdf" || ext == "url" || ext == "htm" || ext == "html" || ext == "jpg" ||
                            ext == "jpeg" || ext == "png" || ext == "gif" || ext == "bmp" || ext == "webp"
                        ? "a readme or picture, not needed"
                        : "a loose game file, not a costume archive",
                 e.path);
        else if (key.empty())
            skip(p, "a character select screen model, shown when the costume is worn (chara_sel.cpp)", e.path);
        else if (costume_slot(name, slot)) {
            ModOption &o = option_of(e.path);
            auto v = std::find_if(o.variants.begin(), o.variants.end(), [&](const ModVariant &x) { return x.character == slot.character && x.costume == slot.costume; });
            if (v == o.variants.end())
                o.variants.push_back(ModVariant{slot.character, slot.costume, {}}), v = o.variants.end() - 1;
            v->files.push_back(e.path);
        } else if (event_archive(key))
            option_of(e.path).events.push_back(e.path);
        else if (key.size() > 5 && key.compare(0, 3, "fig") == 0 && isdigit((unsigned char)key[3]))
            figures.push_back({option_of(e.path).root, e.path});
        else
            skip(p, "not a costume archive (other game data)", e.path);
    }
    // A BSAA variant keeps its Plain archive too, as a BSAA folder does: Plain left at original follows it (plain_follows).
    for (ModOption &o : p.options)
        for (const ModVariant &plain : o.variants)
            if (plain.costume == "Plain")
                for (ModVariant &v : o.variants)
                    if (v.costume == "BSAA" && v.character == plain.character)
                        v.files.insert(v.files.end(), plain.files.begin(), plain.files.end());
    // Figure archives go with the option's costumes, as in a variant folder (figures.cpp uses one only for the costume
    // its figure shows).
    for (const auto &f : figures) {
        auto o = std::find_if(p.options.begin(), p.options.end(), [&](const ModOption &x) { return lower(x.root) == lower(f.first); });
        for (ModVariant &v : o->variants)
            v.files.push_back(f.second);
        if (o->variants.empty())
            skip(p, "a figure archive without a costume beside it", f.second);
    }
    for (ModOption &o : p.options)
        if (o.variants.empty())
            for (const std::string &e : o.events)
                skip(p, "a cutscene archive without a costume beside it", e);
    for (ModOption &o : p.options)
        if (o.variants.empty())
            for (const std::string &e : o.loose)
                skip(p, "a loose sound file without a costume beside it", e);
    p.options.erase(std::remove_if(p.options.begin(), p.options.end(), [](const ModOption &o) { return o.variants.empty(); }), p.options.end());
    // Options of one mod with the same name: the part of their folder names that tells them apart
    std::vector<std::string> names;
    for (const ModOption &o : p.options) {
        std::vector<std::string> same;
        for (const ModOption &x : p.options)
            if (&x != &o && lower(x.name) == lower(o.name))
                same.push_back(leaf(x.root));
        names.push_back(!same.empty() && !o.root.empty() ? o.name + " " + distinct(leaf(o.root), same) : o.name);
    }
    for (size_t i = 0; i < names.size(); i++)
        p.options[i].name = names[i];
    std::vector<std::string> dressed;
    for (const ModOption &o : p.options)
        for (const ModVariant &v : o.variants)
            if (std::find(dressed.begin(), dressed.end(), v.character + "/" + v.costume) == dressed.end())
                dressed.push_back(v.character + "/" + v.costume);
    if (dressed.empty())
        p.refused = "it has no costume archive";
    else if (dressed.size() > kModWideCostumes)
        p.refused = "it is a game-wide pack (" + std::to_string(dressed.size()) + " costumes): install it as its readme says";
    if (!p.refused.empty())
        p.options.clear();
    return p;
}

// Adds a downloaded mod's variant to its costume under a name no other variant of it has ("X", "X (2)"...); the name.
inline std::string add_mod_variant(Costume &co, Variant v) {
    std::string base = v.name;
    for (int n = 2; std::any_of(co.variants.begin(), co.variants.end(), [&](const Variant &w) { return lower(w.name) == lower(v.name); }); n++)
        v.name = base + " (" + std::to_string(n) + ")";
    co.variants.push_back(v);
    return v.name;
}
