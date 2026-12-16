// Cutscene archives made to show what is worn, composed at load and kept in Wardrobe\_cache (scene_compose.h):
// - Plain scenes: ev100_02 and ev115_00 carry Chris's and Sheva's Plain models of their own, so the game shows them
//   whatever is worn. When either Plain costume wears a variant, the scene archive the game opens (the game's, or a
//   variant's event\ copy) is composed with the selected Plain archives.
// - Plain looks: when Plain wears another costume, the Plain archive is made from the game's and that costume's
//   archive as it is selected (plain_compose.h).
// - Faces: event\evfplNN.arc holds the cutscene face of the costume whose pawn folder is plNN. When that costume wears
//   a variant without an evfplNN of its own, the face textures of the variant's gameplay archive go in.
#include <windows.h>
#include <cstdio>
#include <cfloat>
#include "imgui.h"
#include "names.h"
#include "npc_compose.h"
#include "wardrobe.h"

// ponytail: the two scenes the game's files carry Plain models in, by name; read every scene's table if more appear
static const char *const kPlainScenes[] = {"ev100_02.arc", "ev115_00.arc"};
static const char *const kPlainArchives[] = {"upl01shebaplain.arc", "upl00chrisplain.arc"};
// The game's archive of a key (one name for the cache, however the game spells its path).
static std::string game_archive(const std::string &key) { return costumeRoot.substr(0, costumeRoot.size() - 8) + "nativePC_MT\\Image\\Archive\\" + key; }

// The archive made from `files` (the first the one the game asked for) by `compose(sizes, read, put)`, made once per
// files' path, size and time and kept in _cache; empty when it cannot be made or there was nothing to compose.
template <class Compose> static std::string cached(const std::string &key, const std::vector<std::string> &files, Compose compose, const char *what) {
    std::vector<size_t> sizes;
    unsigned hash = 2166136261u;
    for (const std::string &file : files) {
        WIN32_FILE_ATTRIBUTE_DATA info;
        if (!GetFileAttributesExA(file.c_str(), GetFileExInfoStandard, &info))
            return log_line((std::string(what) + " not composed, file missing: " + file).c_str()), "";
        sizes.push_back(info.nFileSizeLow);
        for (char c : lower(file) + std::to_string(info.nFileSizeLow ^ info.ftLastWriteTime.dwLowDateTime ^ info.ftLastWriteTime.dwHighDateTime))
            hash = (hash ^ (unsigned char)c) * 16777619u;
    }
    char name[32];
    snprintf(name, sizeof name, "-%08x.arc", hash);
    std::string folder = costumeRoot + "\\_cache", out = folder + "\\" + key.substr(0, key.size() - 4) + name;
    if (GetFileAttributesA(out.c_str()) != INVALID_FILE_ATTRIBUTES)
        return out;
    CreateDirectoryA(folder.c_str(), nullptr);
    FILE *f = fopen((out + ".tmp").c_str(), "wb");
    bool okay = f != nullptr, written = true;
    if (f) {
        okay = compose(sizes, [&](size_t i, size_t offset, size_t size, std::vector<uint8_t> &to) { return i < files.size() && read_part(files[i], offset, size, to); },
                       [&](const uint8_t *data, size_t size) { written = written && fwrite(data, 1, size, f) == size; });
        okay = !fclose(f) && okay && written && MoveFileExA((out + ".tmp").c_str(), out.c_str(), MOVEFILE_REPLACE_EXISTING);
    }
    if (!okay)
        DeleteFileA((out + ".tmp").c_str());
    else
        cache_added(out);
    std::string from;
    for (size_t i = 1; i < files.size(); i++)
        from += " + " + files[i];
    log_line(((okay ? std::string(what) + " made: " + out + " from " : std::string(what) + " not made (the game's is used): ") + files[0] + from).c_str());
    return okay ? out : "";
}

// The file Plain's archive comes from: the costume archive it wears composed in, or the selected Plain variant's, or
// empty for the game's own. `game` is the game's Plain archive.
static std::string plain_file(const std::string &key, const std::string &game) {
    std::string wears;
    EnterCriticalSection(&redirectLock);
    for (const auto &w : plainWears)
        if (w.first == key)
            wears = w.second;
    LeaveCriticalSection(&redirectLock);
    if (wears.empty())
        return redirect_target(key);
    std::string source = redirect_target(wears);
    if (source.empty())
        source = game_archive(wears);
    // The costume's stockings look, when one is on and its maps are made: in place of its leg textures (their files'
    // stamps are in the cache name, so another look makes another Plain look).
    std::vector<std::string> files{game, source}, legs;
    for (const PlainLook &look : kPlainLooks)
        for (const StockingLook &l : wears == look.archive ? stocking_looks() : std::vector<StockingLook>())
            if (l.character == look.character && l.costume == look.costume) {
                std::vector<std::string> maps{l.folder + "\\bm.tex", l.folder + "\\mm.tex", l.folder + "\\nm.tex"}, names{l.diffuse, l.specular, l.normal};
                for (const auto &more : l.more) // the body's maps and the decals it hides
                    names.push_back(more.first), maps.push_back(more.second);
                if (std::all_of(maps.begin(), maps.end(), [](const std::string &m) { return GetFileAttributesA(m.c_str()) != INVALID_FILE_ATTRIBUTES; }))
                    files.insert(files.end(), maps.begin(), maps.end()), legs = names;
                else
                    log_line(("Plain look without stockings: the look is not made yet (it is made while " + l.costume + " is worn): " + l.folder).c_str());
            }
    std::string out = cached(key, files, [&](auto sizes, auto read, auto put) { return plain_compose(sizes, read, put, legs); }, "Plain look");
    if (out.empty() && !legs.empty()) // the stockings could not go in (another model, a map it cannot read): without them
        out = cached(key, {game, source}, [](auto sizes, auto read, auto put) { return plain_compose(sizes, read, put); }, "Plain look");
    return out;
}

// The costume archive of `character`/`costume` that Plain wears now, or empty.
static std::string plain_worn(const std::string &character, const std::string &costume) {
    for (const PlainLook &look : kPlainLooks) {
        if (character != look.character || costume != look.costume)
            continue;
        std::string plain = plain_archive(character);
        EnterCriticalSection(&redirectLock);
        bool worn = std::any_of(plainWears.begin(), plainWears.end(), [&](const auto &w) { return w.first == plain && w.second == look.archive; });
        LeaveCriticalSection(&redirectLock);
        if (worn)
            return look.archive;
    }
    return "";
}
std::string plain_alias(const std::string &character, const std::string &costume, const std::string &texture) {
    std::string archive = plain_worn(character, costume);
    std::string plainModel = archive.empty() ? "" : game_main_model(plain_archive(character)), model = archive.empty() ? "" : game_main_model(archive);
    return plainModel.empty() || model.empty() ? "" : plain_texture_path(plainModel, model, texture);
}
std::string plain_scene_alias(const std::string &character, const std::string &costume, const std::string &texture) {
    return plain_worn(character, costume).empty() ? "" : plain_scene_face(character, texture);
}

bool plain_redirect(const std::string &key, const std::string &, std::string &target) {
    if (!target.empty() || std::none_of(std::begin(kPlainArchives), std::end(kPlainArchives), [&](const char *a) { return key == a; }))
        return false;
    std::string out = plain_file(key, game_archive(key));
    return !out.empty() && (target = out, true);
}

bool scenes_redirect(const std::string &key, const std::string &requested, std::string &target) {
    if (std::none_of(std::begin(kPlainScenes), std::end(kPlainScenes), [&](const char *s) { return key == s; }))
        return false;
    std::vector<std::string> files{target.empty() ? requested : target};
    for (const char *plain : kPlainArchives) {
        std::string variant = plain_file(plain, game_archive(plain));
        if (!variant.empty())
            files.push_back(variant);
    }
    std::string out = files.size() > 1 ? cached(key, files, [](auto sizes, auto read, auto put) { return scene_compose(sizes, read, put); }, "Plain scene") : "";
    return !out.empty() && (target = out, true);
}

// The variant gameplay archive the costume owning pawn folder plNN was last read from (the costume's current draw
// first), or empty when it wears the game's own.
static std::string worn_archive(const std::string &folder) {
    const std::vector<PawnOwner> *owners = gameOwners;
    auto o = owners ? std::find_if(owners->begin(), owners->end(), [&](const PawnOwner &p) { return p.folder == folder; }) : std::vector<PawnOwner>::const_iterator();
    if (!owners || o == owners->end() || o->shared)
        return "";
    char full[MAX_PATH];
    DWORD n = GetFullPathNameA((costumeRoot + "\\" + o->slot.character + "\\" + o->slot.costume + "\\").c_str(), MAX_PATH, full, nullptr);
    std::string costume = lower(n && n < MAX_PATH ? full : costumeRoot + "\\" + o->slot.character + "\\" + o->slot.costume + "\\"), worn;
    std::string mods = costume.substr(0, costume.find_last_of('\\', costume.find_last_of('\\', costume.size() - 2) - 1) + 1) + "_mods\\";
    EnterCriticalSection(&redirectLock);
    for (const auto &l : loaded) {
        std::string file = lower(l.second);
        Slot slot; // a downloaded mod's archive (Wardrobe\_mods): its name tells the costume
        bool mod = !file.compare(0, mods.size(), mods) && costume_slot(l.second, slot) && slot.character == o->slot.character && slot.costume == o->slot.costume;
        if (l.first.compare(0, 3, "upl") || (file.compare(0, costume.size(), costume) && !mod))
            continue;
        bool drawn = std::find(bodyDraws.begin(), bodyDraws.end(), variant_folder(file)) != bodyDraws.end();
        if (worn.empty() || drawn)
            worn = l.second;
        if (drawn)
            break;
    }
    LeaveCriticalSection(&redirectLock);
    return worn;
}

bool faces_redirect(const std::string &key, const std::string &requested, std::string &target) {
    if (key.size() != 11 || key.compare(0, 5, "evfpl") || !target.empty()) // a variant's own evfplNN wins
        return false;
    std::string worn = worn_archive("pl" + key.substr(5, 2));
    if (worn.empty())
        return false;
    std::vector<std::string> taken;
    std::string out = cached(key, {requested, worn}, [&](auto sizes, auto read, auto put) { return face_compose(sizes, read, put, taken); }, "Cutscene face");
    std::string list;
    for (const std::string &t : taken)
        list += " " + t.substr(t.find_last_of('\\') + 1);
    if (!taken.empty())
        log_line(("Cutscene face takes:" + list).c_str());
    return !out.empty() && (target = out, true);
}

// ---- Story bodies in cutscenes (npc_compose.h): a scene archive embedding one wears the costume chosen for it ----
// The costume's gameplay archive as it is selected: its "normal" archive when it has several (its variant's file when
// one is selected), or empty.
static std::string costume_archive(const std::string &character, const std::string &costume) {
    // The game's player archives by costume, listed once (the loader thread calls this; the Wardrobe tree is the
    // render thread's).
    static const std::vector<std::pair<Slot, std::string>> archives = [] {
        std::vector<std::pair<Slot, std::string>> out;
        WIN32_FIND_DATAA d;
        HANDLE h = FindFirstFileA(game_archive("uPl*.arc").c_str(), &d);
        if (h == INVALID_HANDLE_VALUE)
            return out;
        do {
            Slot slot;
            if (!(d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && costume_slot(d.cFileName, slot))
                out.emplace_back(slot, lower(d.cFileName));
        } while (FindNextFileA(h, &d));
        FindClose(h);
        return out;
    }();
    std::string key;
    for (const auto &a : archives)
        if (a.first.character == character && a.first.costume == costume && (key.empty() || a.second.find("normal") != std::string::npos))
            key = a.second;
    if (key.empty())
        return "";
    std::string variant = redirect_target(key);
    return variant.empty() ? game_archive(key) : variant;
}
static std::string npc_wears(const NpcBody &b) {
    char text[128];
    GetPrivateProfileStringA("NPC wears", b.key, "", text, sizeof text, iniPath);
    return text;
}
// The scene `base` composed with each step in turn (npc_compose), kept as one _cache file named by every input (the
// steps' intermediate archives are deleted: scenes are 50-300 MB); empty when a step fails (logged by the caller).
static std::string npc_chain(const std::string &key, const std::string &base, const std::vector<NpcStep> &steps, std::string &failed) {
    unsigned hash = 2166136261u;
    auto mix = [&](const std::string &text) {
        for (char c : text)
            hash = (hash ^ (unsigned char)c) * 16777619u;
    };
    std::vector<std::string> inputs{base};
    for (const NpcStep &s : steps)
        inputs.push_back(s.file), mix(s.opt.slot + "|" + s.opt.model + "|" + s.opt.nameAs + (s.opt.jointEx ? "|j" : "|-"));
    for (const std::string &file : inputs) {
        WIN32_FILE_ATTRIBUTE_DATA info;
        if (!GetFileAttributesExA(file.c_str(), GetFileExInfoStandard, &info))
            return failed = "missing " + file, "";
        mix(lower(file) + std::to_string(info.nFileSizeLow ^ info.ftLastWriteTime.dwLowDateTime ^ info.ftLastWriteTime.dwHighDateTime));
    }
    char name[40];
    snprintf(name, sizeof name, "-npc%08x.arc", hash);
    std::string folder = costumeRoot + "\\_cache", out = folder + "\\" + key.substr(0, key.size() - 4) + name;
    if (GetFileAttributesA(out.c_str()) != INVALID_FILE_ATTRIBUTES)
        return out;
    CreateDirectoryA(folder.c_str(), nullptr);
    std::string current = base;
    std::vector<std::string> temps;
    for (size_t k = 0; k < steps.size() && failed.empty(); k++) {
        std::string tmp = out + "." + std::to_string(k) + ".tmp";
        std::vector<std::string> files{current, steps[k].file};
        std::vector<size_t> sizes;
        for (const std::string &file : files) {
            WIN32_FILE_ATTRIBUTE_DATA info;
            sizes.push_back(GetFileAttributesExA(file.c_str(), GetFileExInfoStandard, &info) ? info.nFileSizeLow : 0);
        }
        FILE *f = fopen(tmp.c_str(), "wb");
        bool written = f != nullptr;
        std::vector<int> missing;
        bool okay = f && npc_compose(sizes, [&](size_t i, size_t offset, size_t size, std::vector<uint8_t> &to) { return i < 2 && read_part(files[i], offset, size, to); },
                                     [&](const uint8_t *data, size_t size) { written = written && fwrite(data, 1, size, f) == size; }, steps[k].opt, missing);
        okay = f && !fclose(f) && okay && written;
        temps.push_back(tmp);
        if (!okay)
            failed = steps[k].opt.slot + " from " + steps[k].file +
                     (missing.empty() ? std::string(": compose failed") : ": lacks " + std::to_string(missing.size()) + " body joints (first " + std::to_string(missing[0]) + ")");
        current = tmp;
    }
    bool made = failed.empty() && MoveFileExA(current.c_str(), out.c_str(), MOVEFILE_REPLACE_EXISTING);
    for (const std::string &t : temps)
        DeleteFileA(t.c_str());
    if (made)
        cache_added(out);
    return made ? out : "";
}
bool npc_scenes_redirect(const std::string &key, const std::string &requested, std::string &target) {
    if (key.size() != 12 || key.compare(0, 2, "ev") || !isdigit((unsigned char)key[2])) // evNNN_NN.arc, not evfplNN
        return false;
    std::string base = target.empty() ? requested : target, scene = key.substr(0, 8) + " [" + scene_title(key) + "]";
    std::vector<ArcEntry> table = archive_table(base);
    std::vector<const NpcBody *> bodies = npc_bodies_in(table);
    if (bodies.empty())
        return false;
    std::vector<std::string> wears;
    for (const NpcBody *b : bodies)
        wears.push_back(npc_wears(*b));
    auto archive = [](const std::string &costume, const std::string &character) { return costume_archive(character, costume); };
    auto model = [](const std::string &file) {
        std::vector<ArcEntry> t = archive_table(file);
        const ArcEntry *m = arc_main_model(t);
        return m ? m->path : std::string();
    };
    std::vector<NpcStep> steps = npc_steps(table, bodies, wears, archive, model, game_archive("event\\"));
    for (size_t i = 0; i < bodies.size(); i++) {
        std::string file = wears[i].empty() ? "" : costume_archive(bodies[i]->character, wears[i]);
        log_line(("Scene " + scene + ": " + bodies[i]->label + " wears " +
                  (wears[i].empty() ? std::string("its own (as the game has it)")
                                    : bodies[i]->character + std::string("/") + wears[i] + (file.empty() ? ", which has no archive: as the game has it" : " (" + file + ")")))
                     .c_str());
    }
    for (const NpcStep &s : steps)
        log_line(("Scene " + scene + ": " + s.opt.slot + " takes " + (s.opt.model.empty() ? "the main model" : s.opt.model) + " of " + s.file +
                  (s.opt.jointEx ? ", its joint helpers too" : "")).c_str());
    if (steps.empty())
        return false;
    std::string failed, out = npc_chain(key, base, steps, failed);
    log_line(("Scene " + scene + (out.empty() ? ": not composed (" + failed + "), as the game has it" : ": composed, " + out)).c_str());
    return !out.empty() && (target = out, true);
}
// The Figure tab's rows for the character's story bodies: which costume each wears in cutscenes.
void npc_wears_draw(const Character &ch) {
    for (const NpcBody &b : kNpcBodies) {
        if (ch.name != b.character)
            continue;
        ImGui::PushID(b.key);
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::AlignTextToFramePadding();
        ImGui::Text("%s in cutscenes", b.label);
        ImGui::TableNextColumn();
        ImGui::SetNextItemWidth(-FLT_MIN);
        std::string wears = npc_wears(b), want = wears;
        const char *const asGame = "as the game has it";
        if (ImGui::BeginCombo("##npcwears", wears.empty() ? asGame : costume_label(wears).c_str())) {
            if (ImGui::Selectable(asGame, wears.empty()))
                want.clear();
            for (const Costume &co : ch.costumes)
                if (co.name != "Plain" && ImGui::Selectable(costume_label(co.name).c_str(), co.name == wears))
                    want = co.name;
            ImGui::EndCombo();
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("The costume (as selected, with its mod) worn in the cutscenes of %s; from the next cutscene on.",
                              scene_titles(b.scenes, npc_scene_count(b)).c_str());
        if (want != wears) {
            WritePrivateProfileStringA("NPC wears", b.key, want.empty() ? nullptr : want.c_str(), iniPath);
            log_line((std::string(b.label) + " set to wear " + (want.empty() ? std::string(asGame) : ch.name + "/" + want) + " in cutscenes").c_str());
        }
        ImGui::PopID();
    }
}
