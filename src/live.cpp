// Live variant change: after a selection, the costume's archives the game has in memory are brought to the new
// variant at once when only textures and a swappable model differ, on the game's units (players and figures).
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include "figure_flow.h"
#include "model_swap.h"
#include "stockings_gen.h"
#include "names.h"
#include "wardrobe.h"

char liveStatus[200];       // render thread: what the last selection did
static bool figureReloading = false; // render thread: liveStatus says a figure is reloading

// Choosing a variant brings the costume's archives the game has in memory to it when textures and the main model (of
// the same skeleton) are all that differ. The files are read and compared on a worker thread; the render thread (the
// game's own, as the probe found) then only puts the textures and the model on.
struct ModelSwap {
    std::string path, tagged;                                // the model's path; the path its new version loads under
    std::vector<std::pair<std::string, std::string>> serve;  // loose files to serve for it: resource path -> file
    std::vector<std::string> textures;                       // every texture the new version names
};
struct LiveKey {
    std::string key, after;
    bool ok = false; // false: more than textures and a swappable model differs, or a file could not be read
    std::vector<std::pair<std::string, std::vector<uint8_t>>> textures; // changed textures: path -> TEX file
    std::vector<ModelSwap> models;
};
static struct LiveJob {
    volatile LONG state = 0; // 0 idle, 1 preparing, 2 ready for the render thread
    std::string character, costume;
    std::vector<std::pair<std::string, std::string>> work; // key -> (before, after) as "before\nafter"
    std::vector<LiveKey> keys;
    bool again = false; // another selection came while preparing: run once more for it
} liveJob;
// Writes a swappable model (and the textures it names that the game has not loaded) to _cache\swap for serving.
static bool prepare_swap(const std::string &path, const std::vector<uint8_t> &loaded, const std::vector<uint8_t> &fresh,
                         const std::vector<uint8_t> &archive, ModelSwap &out) {
    std::string folder = costumeRoot + "\\_cache\\swap";
    CreateDirectoryA((costumeRoot + "\\_cache").c_str(), nullptr);
    CreateDirectoryA(folder.c_str(), nullptr);
    out.path = path, out.tagged = model_swap::tagged_path(path, fresh), out.textures = model_swap::textures(fresh);
    out.serve = {{out.tagged, folder + "\\" + out.tagged.substr(out.tagged.rfind('\\') + 1) + ".mod"}};
    if (!stocking_gen::write_all(out.serve[0].second, fresh))
        return false;
    cache_added(out.serve[0].second);
    std::vector<ArcEntry> entries = arc_entries(archive.data(), archive.size());
    for (const std::string &texture : model_swap::new_textures(loaded, fresh))
        for (const ArcEntry &e : entries) {
            std::vector<uint8_t> tex;
            if (e.type == kTexType && !_stricmp(e.path.c_str(), texture.c_str()) && zlib_inflate(archive.data() + e.offset, e.packed, e.size, tex)) {
                std::string file = folder + "\\" + model_swap::tagged_path(texture.substr(texture.rfind('\\') + 1), tex) + ".tex";
                if (stocking_gen::write_all(file, tex))
                    out.serve.emplace_back(texture, file), cache_added(file);
            }
        }
    return true;
}
// Worker thread: what it takes to bring the archive the game read (before) to another variant's (after).
static LiveKey prepare_key(const std::string &key, const std::string &before, const std::string &after) {
    LiveKey k;
    k.key = key, k.after = after;
    std::vector<uint8_t> a, b;
    if (!read_file(before, a) || !read_file(after, b))
        return k;
    std::vector<ArcEntry> old = arc_entries(a.data(), a.size()), now = arc_entries(b.data(), b.size());
    if (old.empty() || now.empty())
        return k;
    // An entry of the new archive that the old one holds too: the same packed bytes, or (unpack) the same content
    // packed differently, as archives rebuilt by a tool are.
    auto same = [&](const ArcEntry &e, bool unpack) {
        for (const ArcEntry &o : old) {
            if (o.type != e.type || o.path != e.path)
                continue;
            if (o.size != e.size)
                return false;
            if (o.packed == e.packed && !memcmp(a.data() + o.offset, b.data() + e.offset, e.packed))
                return true;
            std::vector<uint8_t> x, y;
            return unpack && zlib_inflate(a.data() + o.offset, o.packed, o.size, x) && zlib_inflate(b.data() + e.offset, e.packed, e.size, y) && x == y;
        }
        return false;
    };
    for (const ArcEntry &e : now) {
        if (e.type == kTexType || same(e, true))
            continue;
        // A model of the same skeleton is swapped on the live units (apply_swap); anything else needs a scene load.
        std::vector<uint8_t> loaded, fresh;
        bool swappable = false;
        for (const ArcEntry &o : old)
            if (e.type == kModelType && o.type == kModelType && o.path == e.path)
                swappable = zlib_inflate(a.data() + o.offset, o.packed, o.size, loaded) && zlib_inflate(b.data() + e.offset, e.packed, e.size, fresh) &&
                            model_swap::swappable(loaded, fresh);
        ModelSwap m;
        if (!swappable || !prepare_swap(e.path, loaded, fresh, b, m))
            return k;
        k.models.push_back(m);
    }
    for (const ArcEntry &o : old) { // and nothing but textures may be missing from the new one
        bool kept = o.type == kTexType;
        for (const ArcEntry &e : now)
            kept = kept || (e.type == o.type && e.path == o.path);
        if (!kept)
            return k;
    }
    for (const ArcEntry &e : now) {
        std::vector<uint8_t> data;
        if (e.type == kTexType && !same(e, false) && zlib_inflate(b.data() + e.offset, e.packed, e.size, data))
            k.textures.emplace_back(e.path, data);
    }
    k.ok = true;
    return k;
}
static DWORD WINAPI live_thread(void *) {
    std::vector<LiveKey> keys;
    for (const auto &w : liveJob.work) {
        size_t cut = w.second.find('\n');
        std::string before = w.second.substr(0, cut), after = w.second.substr(cut + 1);
        if (_stricmp(before.c_str(), after.c_str())) {
            log_line(("Live: preparing " + before + " -> " + after).c_str());
            keys.push_back(prepare_key(w.first, before, after));
        } else {
            LiveKey same;
            same.key = w.first, same.after = after, same.ok = true;
            keys.push_back(same);
        }
    }
    liveJob.keys.swap(keys);
    InterlockedExchange(&liveJob.state, 2);
    return 0;
}
// Puts a prepared model on every unit drawing the loaded one: served as a loose file under its tagged path, loaded
// there (sResource, synchronous on this, the game's thread) and set through each unit's setModel (vtable +0x48, as
// the game's own face actor does at 0x8271c2). Units are found in the sUnit move lines (players and the figure viewer's
// uBioActorPlayer alike: every uModel keeps its rModel at +0xa80) and, as before, in the player manager's slots. The
// figure's +0x48 (0x827050) would hand it a live player's model instead for pl00/pl01 paths, so it gets the uModel
// one (0x585f50: setModel(model, 1)) directly. Returns the units changed, 0 when none draws it, -1 when it did not load.
static const uintptr_t kModelClassDti = 0x124b598, kPlayerManager = 0x11b27dc;
static const unsigned kPlayerSlots = 0x24, kPlayerModel = 0xa80, kSetModel = 0x48;
static const uintptr_t kUnitManager = 0x12340b0, kUModelDti = 0x124ae44, kFigureActorVtable = 0xf6bae0, kUModelSetModel = 0x585f50;
static const uintptr_t kImageLow = 0x400000, kImageHigh = 0x1d29000, kUnitLocks = 0x1249c2e;
typedef void(__attribute__((thiscall)) *SetModelFn)(BYTE *, BYTE *);
typedef BYTE *(__attribute__((thiscall)) *GetDtiFn)(BYTE *);
static bool in_image(const void *p) { return (uintptr_t)p >= kImageLow && (uintptr_t)p < kImageHigh; }
// Whether a unit is a uModel (its DTI's parents reach uModel's), so +0xa80 is its rModel.
static bool is_model_unit(BYTE *unit) {
    if (!readable(unit, 0x18) || !in_image(*(void **)unit) || !readable(*(BYTE **)unit + 0x10, 4) || !in_image(*(void **)(*(BYTE **)unit + 0x10)))
        return false;
    BYTE *dti = ((GetDtiFn)(*(void ***)unit)[0x10 / 4])(unit);
    if (!readable(dti, 0x24) || *(uint32_t *)(dti + 0x1c) < kPlayerModel + 4)
        return false;
    for (int depth = 0; dti && depth < 16 && readable(dti, 0x24); depth++, dti = *(BYTE **)(dti + 0x10))
        if ((uintptr_t)dti == kUModelDti)
            return true;
    return false;
}
// Visits every live unit: the sUnit move lines (32 lines at +0x20, each first unit at +0xc, a unit's next at +8), under
// the lock sUnit::add takes when the game runs units on more than one thread.
template <class Visit>
static void each_unit(Visit visit) {
    BYTE *units = readable((void *)kUnitManager, 4) ? *(BYTE **)kUnitManager : nullptr;
    if (!readable(units, 0x20 + 32 * 0x20))
        return;
    bool lock = *(uint32_t *)(units + 0x1c) || (readable((void *)kUnitLocks, 1) && *(uint8_t *)kUnitLocks);
    if (lock)
        EnterCriticalSection((CRITICAL_SECTION *)(units + 4));
    for (int line = 0; line < 32; line++) {
        BYTE *unit = *(BYTE **)(units + 0x20 + line * 0x20 + 0xc);
        for (int n = 0; unit && n < 4096 && readable(unit, 0x10); n++, unit = *(BYTE **)(unit + 8))
            visit(unit);
    }
    if (lock)
        LeaveCriticalSection((CRITICAL_SECTION *)(units + 4));
}
// Every live unit whose rModel is `a` or `b`.
static std::vector<BYTE *> units_drawing(BYTE *a, BYTE *b) {
    std::vector<BYTE *> out;
    each_unit([&](BYTE *unit) {
        if (is_model_unit(unit) && readable(unit + kPlayerModel, 4)) {
            BYTE *model = *(BYTE **)(unit + kPlayerModel);
            if (model && (model == a || model == b))
                out.push_back(unit);
        }
    });
    return out;
}
// Probe for live figure lights: every unit whose class name (DTI +4) has "Light" in it, with its first floats, so the
// colour and direction fields can be matched against the figure's fig_light values (to change them while shown).
std::vector<std::pair<BYTE *, std::string>> light_units() {
    std::vector<std::pair<BYTE *, std::string>> out;
    each_unit([&](BYTE *unit) {
        if (out.size() >= 64 || !readable(unit, 0x18) || !in_image(*(void **)unit) || !readable(*(BYTE **)unit + 0x10, 4) || !in_image(*(void **)(*(BYTE **)unit + 0x10)))
            return;
        BYTE *dti = ((GetDtiFn)(*(void ***)unit)[0x10 / 4])(unit);
        const char *name = readable(dti, 0x24) && readable(*(void **)(dti + 4), 32) ? *(const char **)(dti + 4) : nullptr;
        if (name && strstr(name, "Light") && readable(unit, std::min<unsigned>(*(uint32_t *)(dti + 0x1c), 0x70)))
            out.emplace_back(unit, name);
    });
    return out;
}
bool units_alive(const std::vector<BYTE *> &units) {
    bool alive = false;
    each_unit([&](BYTE *unit) { alive = alive || std::find(units.begin(), units.end(), unit) != units.end(); });
    return alive;
}
static std::vector<std::pair<std::string, BYTE *>> swapped; // render thread: model path -> the model last set in its place
static int apply_swap(const ModelSwap &s) {
    if (!liveReady || !readable((void *)kModelClassDti, 36) || *(uint32_t *)(kModelClassDti + 32) != kModelType)
        return -1;
    EnterCriticalSection(&redirectLock);
    for (const auto &f : s.serve) {
        looseFiles.erase(std::remove_if(looseFiles.begin(), looseFiles.end(), [&](const auto &l) { return l.first == f.first; }), looseFiles.end());
        looseFiles.push_back(f);
    }
    LeaveCriticalSection(&redirectLock);
    void *manager = *(void **)kResource;
    BYTE *old = manager ? ((ResourceGetFn)kResourceGet)(manager, (void *)kModelClassDti, s.path.c_str(), kGetExisting) : nullptr;
    if (!old) // the game has not this model loaded (another costume on): nothing to swap, and loading it would ask
        return 0; // for textures the game has not loaded either
    // Every texture the model names must be loaded or served, or the game stops at a missing loose file.
    for (const std::string &texture : s.textures) {
        bool served = std::any_of(s.serve.begin(), s.serve.end(), [&](const auto &f) { return !_stricmp(f.first.c_str(), texture.c_str()); });
        BYTE *tex = served ? nullptr : ((ResourceGetFn)kResourceGet)(manager, (void *)kTextureClass, texture.c_str(), kGetExisting);
        if (tex)
            ((ResourceReleaseFn)kResourceRelease)(tex);
        else if (!served) {
            log_line(("Model swap " + s.path + ": " + texture + " is not loaded; the change waits for a scene load").c_str());
            ((ResourceReleaseFn)kResourceRelease)(old);
            return -1;
        }
    }
    BYTE *last = nullptr;
    for (const auto &w : swapped)
        if (w.first == s.path)
            last = w.second;
    char line[400];
    snprintf(line, sizeof line, "Model swap %s: loading %s (%u new textures), loaded model %p", s.path.c_str(), s.tagged.c_str(), (unsigned)(s.serve.size() - 1), (void *)old);
    log_line(line);
    BYTE *fresh = manager ? ((ResourceGetFn)kResourceGet)(manager, (void *)kModelClassDti, s.tagged.c_str(), 1) : nullptr;
    int players = fresh ? 0 : -1;
    std::vector<BYTE *> targets = fresh ? units_drawing(old, last) : std::vector<BYTE *>();
    BYTE *players_at = readable((void *)kPlayerManager, 4) ? *(BYTE **)kPlayerManager : nullptr;
    for (int i = 0; fresh && players_at && i < 4 && readable(players_at + kPlayerSlots + i * 4, 4); i++) {
        BYTE *player = *(BYTE **)(players_at + kPlayerSlots + i * 4);
        BYTE *model = player && readable(player + kPlayerModel, 4) ? *(BYTE **)(player + kPlayerModel) : nullptr;
        if (model && (model == old || model == last) && std::find(targets.begin(), targets.end(), player) == targets.end())
            targets.push_back(player); // the slots as before, should a player not be on the move lines
    }
    for (BYTE *unit : targets) {
        void **vtable = *(void ***)unit;
        if (!readable(vtable, kSetModel + 4))
            continue;
        bool figure = (uintptr_t)vtable == kFigureActorVtable;
        ((SetModelFn)(figure ? (void *)kUModelSetModel : vtable[kSetModel / 4]))(unit, fresh);
        players++;
        snprintf(line, sizeof line, "Model swap: %s %p now draws %p", figure ? "figure" : "unit", (void *)unit, (void *)fresh);
        log_line(line);
    }
    if (fresh) {
        swapped.erase(std::remove_if(swapped.begin(), swapped.end(), [&](const auto &w) { return w.first == s.path; }), swapped.end());
        if (players)
            swapped.emplace_back(s.path, fresh);
        ((ResourceReleaseFn)kResourceRelease)(fresh); // the players hold it now
    }
    if (old)
        ((ResourceReleaseFn)kResourceRelease)(old);
    snprintf(line, sizeof line, "Model swap %s: %d units", s.path.c_str(), players);
    log_line(line);
    return players;
}
// After a selection: start preparing on the worker thread (or note the selection for when the running one ends).
void put_selection(const Character &ch, const Costume &co) {
    if (co.shuffle)
        return void(snprintf(liveStatus, sizeof liveStatus, "Shuffle draws at the next scene load."));
    if (co.selected >= 0 && co.selected < (int)co.variants.size() && !co.variants[co.selected].wears.empty()) // made at load
        return void(snprintf(liveStatus, sizeof liveStatus, "%s's Plain wears %s at the next scene load.", character_label(ch.name).c_str(), costume_label(co.variants[co.selected].wears).c_str()));
    // The figure viewer: the shown figure loads again when it wears this costume (it is made from the costume's
    // archive when opened; a live change of the costume's loaded archives does not reach it), its own archive is the
    // costume's, the costume's archives are not loaded, or the model differs (live_frame).
    auto reload_figure = [&]() {
        if (!figure_reload_request(("selection " + ch.name + "/" + co.name).c_str()))
            return false;
        snprintf(liveStatus, sizeof liveStatus, "%s: reloading the figure...", costume_title(ch.name, co.name).c_str());
        figureReloading = true;
        return true;
    };
    std::string shown = figures_shown();
    if (figure_carries(shown, costume_keys(co), !shown.empty() && figure_shows(shown, ch.name, co.name)) && reload_figure())
        return;
    if (liveJob.state != 0) {
        liveJob.again = true, liveJob.character = ch.name, liveJob.costume = co.name;
        return;
    }
    std::vector<std::pair<std::string, std::string>> work;
    for (const std::string &key : costume_keys(co)) {
        if (key.compare(0, 3, "fig") == 0) // a figure archive (Sheva's secret figure) is made again when a figure opens
            continue;
        std::string before, after;
        EnterCriticalSection(&redirectLock);
        for (const auto &entry : loaded)
            if (entry.first == key)
                before = entry.second;
        if (const std::string *hit = find_redirect(redirects, key))
            after = *hit;
        LeaveCriticalSection(&redirectLock);
        if (before.empty())
            continue; // the game has not read this archive: nothing to bring up to date
        if (after.empty()) // back to the game's own file
            after = costumeRoot.substr(0, costumeRoot.size() - 8) + "nativePC_MT\\Image\\Archive\\" + key;
        work.emplace_back(key, before + "\n" + after);
    }
    if ((work.empty() || !liveReady || !liveDevice) && !shown.empty() && reload_figure())
        return;
    if (work.empty() || !liveReady || !liveDevice)
        return void(snprintf(liveStatus, sizeof liveStatus, "%s: shows when the costume is loaded.", costume_title(ch.name, co.name).c_str()));
    liveJob.work = work, liveJob.character = ch.name, liveJob.costume = co.name, liveJob.again = false;
    InterlockedExchange(&liveJob.state, 1);
    HANDLE thread = CreateThread(nullptr, 0, live_thread, nullptr, 0, nullptr);
    if (!thread)
        return void(InterlockedExchange(&liveJob.state, 0));
    CloseHandle(thread);
    snprintf(liveStatus, sizeof liveStatus, "%s: loading the mod...", costume_title(ch.name, co.name).c_str());
}
// Render thread, every Present: puts a prepared change on.
void live_frame() {
    if (figureReloading && !figure_reload_pending()) { // the figure is back: say so instead of "reloading"
        char *dots = strstr(liveStatus, ": reloading the figure...");
        if (dots)
            snprintf(dots, liveStatus + sizeof liveStatus - dots, ": the figure shows it now.");
        figureReloading = false;
    }
    if (liveJob.state != 2 || !liveDevice)
        return;
    int textures = 0, pending = 0;
    for (const LiveKey &k : liveJob.keys) {
        int n = k.ok ? 0 : -1;
        TexInfo t;
        for (const auto &tex : k.textures) // first: the new model's materials then find them up to date
            if (n >= 0 && tex_parse(tex.second.data(), tex.second.size(), t))
                n += put_texture(tex.first, t, tex.second.data());
        for (const ModelSwap &m : k.models)
            if (n >= 0 && apply_swap(m) < 0)
                n = -1;
        char line[400];
        snprintf(line, sizeof line, n < 0 ? "Live: %s needs a scene load (more than textures and a swappable model differs)" : "Live: %s, %d textures replaced", k.key.c_str(), n);
        log_line(line);
        if (n < 0) {
            pending++;
            continue;
        }
        textures += n;
        if (n || !k.models.empty())
            stockings_invalidate(), parts_invalidate(), tints_invalidate(); // the costume's own textures are back
        EnterCriticalSection(&redirectLock);
        set_loaded(k.key, k.after);
        refreshOnce.erase(std::remove(refreshOnce.begin(), refreshOnce.end(), k.key), refreshOnce.end()); // already up to date
        LeaveCriticalSection(&redirectLock);
    }
    if (pending && figure_reload_request("a live model differs")) { // in a figure viewer: the shown figure loads again with it
        snprintf(liveStatus, sizeof liveStatus, "%s: the model differs; reloading the figure...", costume_title(liveJob.character, liveJob.costume).c_str());
        figureReloading = true;
    } else if (pending)
        snprintf(liveStatus, sizeof liveStatus, "%s: the model differs, shows at the next scene load (checkpoint restart).", costume_title(liveJob.character, liveJob.costume).c_str());
    else
        snprintf(liveStatus, sizeof liveStatus, "%s: %d textures replaced now.", costume_title(liveJob.character, liveJob.costume).c_str(), textures);
    liveJob.keys.clear();
    bool again = liveJob.again;
    InterlockedExchange(&liveJob.state, 0);
    if (again) // the last selection made while preparing
        for (Character &ch : tree)
            if (ch.name == liveJob.character)
                for (Costume &co : ch.costumes)
                    if (co.name == liveJob.costume)
                        put_selection(ch, co);
}
