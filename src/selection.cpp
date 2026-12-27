// Costume folders and selection: the Wardrobe tree as scanned, the variant chosen per costume (saved in the INI) and
// the redirect table it makes.
#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include "mod_packages.h"
#include "wardrobe.h"

std::vector<Character> tree; // render thread after startup
static std::vector<std::pair<std::string, int>> characterCodes; // the game's character numbers, from its archives
uint64_t scannedTree = 0; // the Wardrobe tree's signature at the last scan
const std::vector<PawnOwner> *gameOwners; // set by the first scan, then unchanged

static std::vector<std::string> list_folder(const std::string &folder, bool directories) {
    std::vector<std::string> names;
    WIN32_FIND_DATAA d;
    HANDLE h = FindFirstFileA((folder + (directories ? "\\*" : "\\*.arc")).c_str(), &d);
    if (h == INVALID_HANDLE_VALUE)
        return names;
    do {
        bool isDirectory = (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        if (isDirectory == directories && d.cFileName[0] != '.' && d.cFileName[0] != '_') // _folders are not variants
            names.push_back(d.cFileName);
    } while (FindNextFileA(h, &d));
    FindClose(h);
    // "original" first, then by name
    std::sort(names.begin(), names.end(), [](const std::string &a, const std::string &b) {
        bool ao = lower(a) == "original", bo = lower(b) == "original";
        return ao != bo ? ao : lower(a) < lower(b);
    });
    return names;
}
// Revelations' player costume archives, one folder each: nativePC\archive\game\chara\pl\pl<NNNN>\pl<NNNN>.arc.
std::string game_archive(const std::string &file) {
    return gameRoot + "nativePC\\archive\\game\\chara\\pl\\" + file.substr(0, file.size() - 4) + "\\" + file;
}
// The file names of the game's costume archives (costume_slot), listed once a scan.
std::vector<std::string> game_costume_files() {
    std::vector<std::string> files;
    for (const std::string &folder : list_folder(gameRoot + "nativePC\\archive\\game\\chara\\pl", true)) {
        Slot slot;
        std::string file = folder + ".arc";
        if (costume_slot(file, slot) && GetFileAttributesA(game_archive(file).c_str()) != INVALID_FILE_ATTRIBUTES)
            files.push_back(file);
    }
    return files;
}
// The player models of an archive (its model entries' paths).
static std::vector<std::string> archive_models(const std::string &path) {
    std::vector<std::string> models;
    for (const ArcEntry &e : archive_table(path))
        if (e.type == kModelType)
            models.push_back(e.path);
    return models;
}
// Pawn folder owners from the game's player archives, read once: the game's files do not change while it runs.
static const std::vector<PawnOwner> &pawn_owners(const std::vector<std::string> &gameFiles) {
    static std::vector<PawnOwner> owners;
    static bool read = false;
    if (!read) {
        read = true;
        for (const std::string &file : gameFiles) {
            Slot slot;
            if (costume_slot(file, slot))
                add_pawn_owners(owners, slot, archive_models(game_archive(file)));
        }
    }
    return owners;
}
// The variant's event\ archives that belong to its costume; the others are logged and left alone.
// A Plain costume also takes a scene archive with both characters' Plain models (plain_scene). A lent variant (quiet)
// takes only those: its lender's own scan already logged the rest.
static std::vector<std::string> variant_events(const std::string &folder, const std::string &character, const std::string &costume,
                                               const std::vector<PawnOwner> &owners, bool quiet = false) {
    std::vector<std::string> events;
    for (const std::string &file : list_folder(folder + "\\event", false)) {
        std::vector<std::string> models = archive_models(folder + "\\event\\" + file);
        bool plain = costume == "Plain" && plain_scene(models, owners);
        if (event_archive(lower(file)) && (plain || (!quiet && event_belongs(models, owners, character, costume))))
            events.push_back(file);
        else if (!quiet && !plain_scene(models, owners))
            log_line(("Cutscene archive not used, it is not " + character + " " + costume + "'s alone: " + folder + "\\event\\" + file).c_str());
        else if (!quiet)
            log_line(("Cutscene archive left to " + character + " Plain's variant of the same name: " + folder + "\\event\\" + file).c_str());
    }
    return events;
}
// ---- Downloaded mods (Wardrobe\_mods, mod_packages.h) ----
struct ModReady {
    std::string character, costume;
    Variant variant;
};
// Every file under a mod's folder (paths relative to it); modinfo.ini files read.
static void mod_files(const std::string &top, const std::string &rel, std::vector<ModEntry> &out) {
    WIN32_FIND_DATAA d;
    HANDLE h = FindFirstFileA((top + (rel.empty() ? "" : "\\" + rel) + "\\*").c_str(), &d);
    if (h == INVALID_HANDLE_VALUE)
        return;
    do {
        std::string name = d.cFileName, path = rel.empty() ? name : rel + "\\" + name;
        if (name == "." || name == "..")
            continue;
        if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            mod_files(top, path, out);
            continue;
        }
        ModEntry e{path, ""};
        std::vector<uint8_t> text;
        if (lower(name) == "modinfo.ini" && d.nFileSizeLow < 65536 && read_file(top + "\\" + path, text))
            e.text.assign(text.begin(), text.end());
        out.push_back(e);
    } while (FindNextFileA(h, &d));
    FindClose(h);
}
// The variants of one mod's folder: its options (mod_package) with their cutscene archives given to the costumes owning
// them (as a variant folder's event\ archives: event_belongs, plain_scene). Logged as it is read.
static std::vector<ModReady> read_mod(const std::string &folder, const std::vector<PawnOwner> &owners) {
    std::vector<ModEntry> entries;
    std::string top = costumeRoot + "\\_mods\\" + folder, title = "Mod " + download_name(folder) + ": ";
    mod_files(top, "", entries);
    ModPackage p = mod_package(folder, entries);
    std::vector<ModReady> out;
    std::string game = gameRoot + "nativePC\\"; // the game folder's
    for (const ModOption &o : p.options) {
        // Loose sound files are served only where the game has no file of its own: a mod's new voice folder, never a
        // replacement of the game's music or voices for everyone.
        std::vector<std::string> loose, kept;
        for (const std::string &l : o.loose)
            (GetFileAttributesA((game + loose_key(l)).c_str()) == INVALID_FILE_ATTRIBUTES ? loose : kept).push_back(l);
        if (!loose.empty())
            log_line((title + o.name + ": " + std::to_string(loose.size()) + " loose sound file(s) served while worn").c_str());
        if (!kept.empty())
            log_line((title + o.name + ": skipped " + std::to_string(kept.size()) + " loose sound file(s), the game's own file kept: " + kept[0] +
                      (kept.size() > 1 ? ", ..." : "")).c_str());
        std::vector<std::vector<std::string>> models;
        std::vector<bool> taken(o.events.size());
        for (const std::string &e : o.events)
            models.push_back(archive_models(top + "\\" + e));
        for (const ModVariant &m : o.variants) {
            ModReady r{m.character, m.costume, Variant{o.name, m.files, "", {}, "", "_mods\\" + folder, loose}};
            for (size_t i = 0; i < o.events.size(); i++)
                if ((m.costume == "Plain" && plain_scene(models[i], owners)) || event_belongs(models[i], owners, m.character, m.costume))
                    r.variant.events.push_back(o.events[i]), taken[i] = true;
            log_line((title + m.character + "/" + m.costume + " variant " + o.name + " (" + std::to_string(m.files.size() + r.variant.events.size()) + " archives)").c_str());
            out.push_back(r);
        }
        for (size_t i = 0; i < o.events.size(); i++)
            if (!taken[i])
                log_line((title + "skipped " + o.events[i] + ": a cutscene archive not of one of its costumes alone").c_str());
    }
    for (const ModSkip &k : p.skipped) {
        std::string some;
        for (size_t i = 0; i < k.paths.size() && i < 3; i++)
            some += (i ? ", " : "") + k.paths[i];
        log_line((title + "skipped " + std::to_string(k.paths.size()) + " file(s), " + k.reason + ": " + some + (k.paths.size() > 3 ? ", ..." : "")).c_str());
    }
    if (!p.refused.empty())
        log_line((title + "not added, " + p.refused).c_str());
    return out;
}
// Every downloaded mod's variants, a mod's folder read again only when its write time changed (the panel scans at every
// open). ponytail: a change deep inside a mod's folder shows after a restart; dropping or renaming the folder at once.
static bool readModsAgain = false; // "Rescan": every mod's folder, whatever its time says
static std::vector<ModReady> scan_mods(const std::vector<PawnOwner> &owners) {
    static std::vector<std::pair<std::string, std::pair<uint64_t, std::vector<ModReady>>>> known; // folder -> (stamp, variants)
    std::vector<std::pair<std::string, std::pair<uint64_t, std::vector<ModReady>>>> next;
    std::vector<ModReady> out;
    if (readModsAgain)
        known.clear(), readModsAgain = false;
    WIN32_FIND_DATAA d;
    HANDLE h = FindFirstFileA((costumeRoot + "\\_mods\\*").c_str(), &d);
    std::vector<std::pair<std::string, uint64_t>> folders;
    if (h != INVALID_HANDLE_VALUE) {
        do
            if ((d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && d.cFileName[0] != '.' && d.cFileName[0] != '_')
                folders.push_back({d.cFileName, (uint64_t)d.ftLastWriteTime.dwHighDateTime << 32 | d.ftLastWriteTime.dwLowDateTime});
        while (FindNextFileA(h, &d));
        FindClose(h);
    }
    std::sort(folders.begin(), folders.end(), [](const auto &a, const auto &b) { return lower(a.first) < lower(b.first); });
    for (const auto &f : folders) {
        auto k = std::find_if(known.begin(), known.end(), [&](const auto &x) { return x.first == f.first && x.second.first == f.second; });
        next.push_back(k != known.end() ? *k : std::make_pair(f.first, std::make_pair(f.second, read_mod(f.first, owners))));
        out.insert(out.end(), next.back().second.second.begin(), next.back().second.second.end());
    }
    known.swap(next);
    return out;
}
static std::string selection_key(const Character &ch, const Costume &co) { return ch.name + "/" + co.name; }
static void apply_selection() {
    Redirects next = build_redirects(costumeRoot, tree);
    next.erase(std::remove_if(next.begin(),next.end(),[](const auto& d) {
        return d.second.size()==1 && GetFileAttributesA(d.second[0].c_str())==INVALID_FILE_ATTRIBUTES;
    }),next.end());
    stockings_redirects(costumeRoot, tree, next);
    std::vector<ShuffleSet> sets = shuffle_sets(costumeRoot, tree);
    std::vector<std::string> shuffled; // a shuffling costume draws again at every scene load
    for (const Character &ch : tree)
        for (const Costume &co : ch.costumes)
            if (co.shuffle)
                for (const std::string &key : costume_keys(co))
                    shuffled.push_back(key);
    std::vector<std::pair<std::string, std::string>> wears = plain_wears(tree);
    EnterCriticalSection(&redirectLock);
    redirects.swap(next);
    plainWears.swap(wears);
    refreshAlways.swap(shuffled);
    bodyDraws.clear(); // the next costume loads draw again
    shuffleDraws = shuffle_keep_draws(shuffles, sets, shuffleDraws); // what is loaded stays drawn
    shuffles.swap(sets);
    LeaveCriticalSection(&redirectLock);
}
static std::string chosen_name(const Costume &co) { return co.shuffle ? kShuffle : co.variants[co.selected].name; }
void scan_costumes() {
    std::vector<Character> next;
    // The game's archives, listed once a scan (over a thousand files: listing them per costume made the panel slow to open).
    std::vector<std::string> gameFiles = game_costume_files();
    const std::vector<PawnOwner> &owners = pawn_owners(gameFiles);
    gameOwners = &owners;
    std::vector<ModReady> mods = scan_mods(owners);
    for (const std::string &chName : list_folder(costumeRoot, true)) {
        Character ch{chName, {}};
        for (const std::string &coName : list_folder(costumeRoot + "\\" + chName, true)) {
            Costume co{coName, {}};
            std::string folder = costumeRoot + "\\" + chName + "\\" + coName;
            for (const std::string &vName : list_folder(folder, true)) {
                Variant v{vName, list_folder(folder + "\\" + vName, false), "", variant_events(folder + "\\" + vName, chName, coName, owners)};
                if (!v.files.empty() || !v.events.empty())
                    co.variants.push_back(v);
            }
            // Without an "original" folder, original is the game's own file: a variant with nothing to redirect.
            if (co.variants.empty() || lower(co.variants[0].name) != "original")
                co.variants.insert(co.variants.begin(), Variant{"original", {}, ""});
            ch.costumes.push_back(co);
        }
        for (const ModReady &m : mods) // each downloaded mod dressing one of this character's costumes: a variant of it
            for (Costume &co : ch.costumes)
                if (m.character == chName && m.costume == co.name)
                    add_mod_variant(co, m.variant);
        lend_variants(ch);
        add_plain_looks(ch);
        if (!ch.costumes.empty())
            next.push_back(std::move(ch));
    }
    costume_transfers(next);
    for (Character &ch : next) {
        const std::string &chName = ch.name;
        for (Costume &co : ch.costumes) {
            for (Variant &v : co.variants)
                if (v.folder.compare(0, 3, "..\\") == 0) {
                    log_line(("Plain archive lent: " + chName + "\\" + co.name + "\\" + v.folder + " is " + co.name + " variant " + v.name).c_str());
                    v.events = variant_events(costumeRoot + "\\" + chName + "\\" + co.name + "\\" + v.folder, chName, co.name, owners, true);
                }
            char saved[128];
            GetPrivateProfileStringA("Selection", selection_key(ch, co).c_str(), "", saved, sizeof saved, iniPath);
            if(!strcmp(saved,kStockingsVariant)) {
                strcpy(saved,"original");
                WritePrivateProfileStringA("Selection",selection_key(ch,co).c_str(),saved,iniPath);
            }
            co.shuffle = !strcmp(saved, kShuffle);
            co.selected = pick_variant(co, co.shuffle ? "" : saved);
            for (Variant &v : co.variants)
                v.noShuffle = GetPrivateProfileIntA("Shuffle off", (selection_key(ch, co) + "|" + v.name).c_str(), 0, iniPath) != 0;
        }
    }
    // The game's character order; folders the game has no archives for come last, by name.
    auto code = [](const Character &ch) {
        for (const auto &known : characterCodes)
            if (lower(known.first) == lower(ch.name))
                return known.second;
        return 1000;
    };
    std::stable_sort(next.begin(), next.end(), [&](const Character &a, const Character &b) { return code(a) < code(b); });
    tree.swap(next);
    stockings_scan(costumeRoot, tree);
    apply_selection();
    parts_scan(costumeRoot, tree);
    tints_scan(tree);
    for (const Character &ch : tree) // a chosen mod whose folder went or came back: its Repaint is put away or taken out
        for (const Costume &co : ch.costumes)
            presets_variant_changed(ch, co, chosen_name(co), chosen_name(co));
}
static std::string recode(const std::string &s, UINT from, UINT to) {
    std::wstring wide(s.size(), 0); // never more units than bytes
    wide.resize(MultiByteToWideChar(from, 0, s.data(), (int)s.size(), &wide[0], (int)wide.size()));
    std::string out(wide.size() * 4, 0);
    out.resize(WideCharToMultiByte(to, 0, wide.data(), (int)wide.size(), &out[0], (int)out.size(), nullptr, nullptr));
    return out;
}
std::string utf8(const std::string &s) { return recode(s, CP_ACP, CP_UTF8); }
std::string ansi(const std::string &s) { return recode(s, CP_UTF8, CP_ACP); }
void rescan_costumes() {
    readModsAgain = true;
    scan_costumes();
    scannedTree = costumes_signature();
}
void presets_reload() { parts_scan(costumeRoot,tree);tints_scan(tree); }
// The tick of a variant in the Mod list: off leaves it out of (shuffle). Saved by name ("Shuffle off").
void set_in_shuffle(const Character &ch, Costume &co, int index, bool in) {
    Variant &v = co.variants[index];
    v.noShuffle = !in;
    if (!WritePrivateProfileStringA("Shuffle off", (selection_key(ch, co) + "|" + v.name).c_str(), in ? nullptr : "1", iniPath))
        log_line("Could not save the shuffle tick");
    log_line(("Shuffle " + selection_key(ch, co) + ": " + v.name + (in ? " drawn again" : " left out")).c_str());
    if (co.shuffle) {
        apply_selection();
        put_selection(ch, co);
    }
}
// index -1 selects shuffle.
void select_variant(const Character &ch, Costume &co, int index) {
    const std::string from = chosen_name(co);
    co.shuffle = index < 0;
    if (!co.shuffle)
        co.selected = index;
    apply_selection();
    EnterCriticalSection(&redirectLock);
    for (const std::string &key : costume_keys(co))
        if (std::find(refreshOnce.begin(), refreshOnce.end(), key) == refreshOnce.end())
            refreshOnce.push_back(key);
    for (const Costume &plain : ch.costumes) // Plain may follow a BSAA mod or wear another costume as selected
        if (co.name != "Plain" && plain.name == "Plain")
            for (const std::string &key : costume_keys(plain))
                if (std::find(refreshOnce.begin(), refreshOnce.end(), key) == refreshOnce.end())
                    refreshOnce.push_back(key);
    LeaveCriticalSection(&redirectLock);
    const char *name = co.shuffle ? kShuffle : co.variants[index].name.c_str();
    if (!WritePrivateProfileStringA("Selection", selection_key(ch, co).c_str(), name, iniPath))
        log_line("Could not save the selection");
    char line[256];
    snprintf(line, sizeof line, "Selected %s/%s = %s", ch.name.c_str(), co.name.c_str(), name);
    log_line(line);
    presets_variant_changed(ch, co, from, name); // each choice keeps its own Repaint
    put_selection(ch, co);
}

// By name ("(shuffle)" too), for a preset; false when the costume has no such mod.
bool select_mod(const Character &ch, const Costume &co, const std::string &name) {
    for (Character &c : tree)
        for (Costume &k : c.costumes) {
            if (c.name != ch.name || k.name != co.name)
                continue;
            int index = name == kShuffle ? -1 : 0;
            while (index >= 0 && index < (int)k.variants.size() && lower(k.variants[index].name) != lower(name))
                index++;
            if (index == (int)k.variants.size())
                return false;
            if (index < 0 ? !k.shuffle : k.shuffle || k.selected != index)
                select_variant(c, k, index);
            return true;
        }
    return false;
}
void wardrobe_refresh(const Character &ch,const Costume &co) {
    for(Character& c:tree) if(c.name==ch.name) for(Costume& k:c.costumes) if(k.name==co.name)
        return select_variant(c,k,k.shuffle?-1:k.selected);
}
// The redirect table again for a costume whose patched model changed (glasses), without putting the selected variant's
// textures back on as select_variant does: the next load of its archives takes the new file.
void wardrobe_redirect(const Costume &co) {
    apply_selection();
    EnterCriticalSection(&redirectLock);
    for (const std::string &key : costume_keys(co))
        if (std::find(refreshOnce.begin(), refreshOnce.end(), key) == refreshOnce.end())
            refreshOnce.push_back(key);
    LeaveCriticalSection(&redirectLock);
}
// Creates Wardrobe\<character>\<costume> for every player costume archive of the game, ready for variant folders.
void create_folders() {
    std::vector<std::string> files = game_costume_files();
    if (files.empty())
        return log_line(("No player costume archives found in " + gameRoot + "nativePC\\archive\\game\\chara\\pl; costume folders not created").c_str());
    for (const std::string &file : files) {
        Slot slot;
        costume_slot(file, slot);
        bool known = false;
        for (const auto &c : characterCodes)
            known = known || c.first == slot.character;
        if (!known)
            characterCodes.emplace_back(slot.character, slot.code);
        CreateDirectoryA(costumeRoot.c_str(), nullptr);
        CreateDirectoryA((costumeRoot + "\\_mods").c_str(), nullptr); // downloaded mods as they come (mod_packages.h)
        CreateDirectoryA((costumeRoot + "\\" + slot.character).c_str(), nullptr);
        CreateDirectoryA((costumeRoot + "\\" + slot.character + "\\" + slot.costume).c_str(), nullptr);
    }
}
// The Wardrobe tree's shape: every folder three levels down (character, costume, mod; _stockings_mods\<character>\<id>)
// by name and last write time. A folder added, removed or renamed below changes its parent's time.
uint64_t costumes_signature() {
    uint64_t hash = 1469598103934665603ull;
    auto walk = [&](auto &self, const std::string &folder, int depth) -> void {
        WIN32_FIND_DATAA d;
        HANDLE h = FindFirstFileA((folder + "\\*").c_str(), &d);
        if (h == INVALID_HANDLE_VALUE)
            return;
        do {
            if (!(d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || d.cFileName[0] == '.')
                continue;
            for (const char *c = d.cFileName; *c; c++)
                hash = (hash ^ (uint8_t)*c) * 1099511628211ull;
            hash = (hash ^ d.ftLastWriteTime.dwLowDateTime ^ ((uint64_t)d.ftLastWriteTime.dwHighDateTime << 32)) * 1099511628211ull;
            if (depth < 2)
                self(self, folder + "\\" + d.cFileName, depth + 1);
        } while (FindNextFileA(h, &d));
        FindClose(h);
    };
    walk(walk, costumeRoot, 0);
    return hash;
}
