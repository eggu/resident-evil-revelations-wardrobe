// Archive open redirect: CreateFile of an archive the game opens is sent to the selected variant's file (a character
// select screen archive to one made with it, chara_sel.cpp), the game's archive request made to read a costume archive
// again after its variant changed ("Refresh"), and the mod's own file reads, which bypass the redirect.
#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "MinHook.h"
#include "wardrobe.h"

Redirects redirects;         // redirectLock
std::vector<std::string> bodyDraws; // redirectLock: the variant folder each costume's archives last came from
std::vector<ShuffleSet> shuffles;    // redirectLock: the shuffling costumes' candidates (shuffle_sets)
std::vector<ShuffleDraw> shuffleDraws; // redirectLock: what each of them was last drawn as
std::vector<std::pair<std::string, std::string>> plainWears; // redirectLock: plain_wears
static std::vector<StockingLook> stockingLooks; // redirectLock
void publish_stocking_looks(std::vector<StockingLook> looks) {
    EnterCriticalSection(&redirectLock);
    stockingLooks.swap(looks);
    LeaveCriticalSection(&redirectLock);
}
std::vector<StockingLook> stocking_looks() {
    EnterCriticalSection(&redirectLock);
    std::vector<StockingLook> out = stockingLooks;
    LeaveCriticalSection(&redirectLock);
    return out;
}
std::vector<std::string> refreshOnce, refreshAlways; // redirectLock: archive keys to load again (see "Refresh")
std::vector<std::pair<std::string, std::string>> loaded; // redirectLock: archive key -> the file the game last read for it
static std::vector<std::pair<std::string, unsigned>> opens;      // redirectLock: archive key -> how often the game opened it
std::vector<std::pair<std::string, std::string>> looseFiles; // redirectLock: a resource path the game may open as a
                                                             // loose file (a swapped model, its new textures) -> the file served
char lastLoad[160];          // redirectLock: the last archive the game opened through a redirect
DWORD lastLoadTick;

typedef HANDLE(WINAPI *CreateFileAFn)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
typedef HANDLE(WINAPI *CreateFileWFn)(LPCWSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
static CreateFileAFn originalCreateFileA;
static CreateFileWFn originalCreateFileW;
// Whether the game last read one of the costume's archives from `expected` (with `prefix`: from a file whose path begins so).
bool loaded_archive(const Costume& co,const std::string& expected,bool prefix) {
    bool match=false;
    EnterCriticalSection(&redirectLock);
    for(const auto& e:loaded) for(const auto& key:costume_keys(co))
        if(e.first==key && !_strnicmp(e.second.c_str(),expected.c_str(),prefix?expected.size():std::max(expected.size(),e.second.size()))) match=true;
    LeaveCriticalSection(&redirectLock);return match;
}
unsigned costume_opens(const Costume& co) {
    unsigned n=0;EnterCriticalSection(&redirectLock);
    for(const auto& o:opens) for(const auto& key:costume_keys(co)) if(o.first==key) n+=o.second;
    LeaveCriticalSection(&redirectLock);return n;
}
bool archive_loaded_from(const std::string& key,const std::string& file) {
    bool found=false;EnterCriticalSection(&redirectLock);
    for(const auto& e:loaded) if(e.first==key && !_stricmp(e.second.c_str(),file.c_str())) found=true;
    LeaveCriticalSection(&redirectLock);return found;
}
// redirectLock held.
void set_loaded(const std::string &key, const std::string &requested) {
    char full[MAX_PATH];
    DWORD n=GetFullPathNameA(requested.c_str(),MAX_PATH,full,nullptr);
    std::string file=n && n<MAX_PATH?full:requested;
    // Kept in load order (the newest last): costumes of one character share maps (pl14x0 draws pl10x0's), and their
    // tints follow the one loaded last (load_order).
    for (size_t i = 0; i < loaded.size(); i++)
        if (loaded[i].first == key) {
            loaded.erase(loaded.begin() + i);
            break;
        }
    loaded.emplace_back(key, file);
}
bool loaded_stock(const std::string &key) {
    std::string root = lower(gameRoot + "nativePC\\"), file;
    EnterCriticalSection(&redirectLock);
    for (const auto &e : loaded)
        if (e.first == key)
            file = e.second;
    LeaveCriticalSection(&redirectLock);
    return file.empty() || lower(file).compare(0, root.size(), root) == 0;
}
int load_order(const std::string &key) {
    EnterCriticalSection(&redirectLock);
    int order = -1;
    for (size_t i = 0; i < loaded.size(); i++)
        if (loaded[i].first == key)
            order = (int)i;
    LeaveCriticalSection(&redirectLock);
    return order;
}
std::string shuffle_worn(const std::string &costume) {
    EnterCriticalSection(&redirectLock);
    std::string name = shuffle_drawn(shuffles, shuffleDraws, costume);
    LeaveCriticalSection(&redirectLock);
    return name;
}
// The selected variant's path for an archive the game is opening, or empty.
static std::string redirect_for(const std::string &path) {
    std::string key = arc_key(path);
    if (key.empty()) {
        key = chara_sel_key(path);
        if (key.empty())
            return "";
        std::vector<ShuffleDraw> previewDraws; // never advance the gameplay draw
        std::string variant;
        EnterCriticalSection(&redirectLock);
        bool shuffled = !shuffles.empty() && shuffle_pick(shuffles, previewDraws, key, (unsigned)rand(), variant);
        if (!shuffled)
            if (const std::string *hit = find_redirect(redirects, key))
                variant = *hit;
        LeaveCriticalSection(&redirectLock);
        std::string preview = chara_sel_redirect(path, key, variant), shaped = body_shape_redirect(key, preview.empty() ? path : preview);
        return shaped.empty() ? preview : shaped;
    }
    std::string target;
    EnterCriticalSection(&redirectLock);
    bool event = event_archive(key); // a cutscene archive comes from the variant the body came from
    bool shuffled = shuffle_pick(shuffles, shuffleDraws, key, (unsigned)rand(), target); // its draw (empty: the game's own file)
    if (shuffled)
        log_line(("Shuffle " + key + ": " + (target.empty() ? std::string("original") : target)).c_str());
    else if (const std::string *hit = event ? event_redirect(redirects, key, bodyDraws, (unsigned)rand()) : find_redirect(redirects, key, (unsigned)rand())) {
        target = *hit;
        if (!event)
            record_draw(bodyDraws, target);
    }
    LeaveCriticalSection(&redirectLock);
    std::string figure, sourceKey, sourceFile;
    if (figures_redirect(key, path, target, figure, sourceKey, sourceFile)) // a figure that carries a costume's model follows the costume
        target = figure;
    figures_light(key, path, target); // figure archives with the panel's light level
    plain_redirect(key, path, target);  // Plain wearing another costume
    scenes_redirect(key, path, target); // Plain scenes with the selected Plain variants
    faces_redirect(key, path, target);  // cutscene faces with the worn variant's face
    npc_scenes_redirect(key, path, target); // story bodies (Wesker, Jill) in the costume chosen for them
    EnterCriticalSection(&redirectLock);
    if (!target.empty()) {
        snprintf(lastLoad, sizeof lastLoad, "%s", target.c_str() + std::min(target.size(), costumeRoot.size() + 1));
        lastLoadTick = GetTickCount();
    }
    set_loaded(key, target.empty() ? path : target);
    auto count = std::find_if(opens.begin(), opens.end(), [&](const auto &o) { return o.first == key; });
    if (count == opens.end()) opens.emplace_back(key, 1), count = opens.end() - 1; else count->second++;
    Slot slot;
    if (costume_slot(key, slot)) { // which costume archives Revelations opens, from where and how often (Refresh)
        char head[64];
        snprintf(head, sizeof head, "Costume archive open %u at %lu ms: ", count->second, (unsigned long)GetTickCount());
        log_line((head + path + (target.empty() ? std::string() : " -> " + target)).c_str());
    }
    if (!sourceKey.empty()) set_loaded(sourceKey, sourceFile); // composed figures carry these costume resources too
    LeaveCriticalSection(&redirectLock);
    std::string shaped = body_shape_redirect(key, target.empty() ? path : target); // `loaded` keeps the file it is made from: the same textures
    return shaped.empty() ? target : shaped;
}
std::string redirect_target(const std::string &key) {
    EnterCriticalSection(&redirectLock);
    const std::string *hit = find_redirect(redirects, key);
    std::string target = hit ? *hit : "";
    LeaveCriticalSection(&redirectLock);
    return target;
}
// The file to serve for a loose resource file the game opens (nativePC\<path>.<ext>), or empty: a swapped model's,
// or a worn mod's loose sound file (loose_key).
static std::string loose_for(const char *name) {
    std::string low = lower(name), file, sound = loose_key(name);
    EnterCriticalSection(&redirectLock);
    for (const auto &l : looseFiles)
        if (low.find("\\" + lower(l.first) + ".") != std::string::npos)
            file = l.second;
    std::string drawn;
    if (file.empty() && !sound.empty() && shuffle_pick(shuffles, shuffleDraws, sound, (unsigned)rand(), drawn))
        file = drawn; // a shuffling costume's sound: from its draw
    else if (const std::string *hit = file.empty() && !sound.empty() ? find_redirect(redirects, sound, (unsigned)rand()) : nullptr)
        file = *hit;
    LeaveCriticalSection(&redirectLock);
    return file;
}
// A Wardrobe\_cache file served: its last-write time becomes now, so the cache cap (cache.cpp) goes by last use.
static void touch_cache(const std::string &file) {
    if (!cache_file(file))
        return;
    HANDLE h = originalCreateFileA(file.c_str(), FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                                   FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        return;
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    SetFileTime(h, nullptr, nullptr, &now);
    CloseHandle(h);
}
// Only publish a preview after its actual file opens. Parts and Repaint read
// the same archive as the renderer, including mod-supplied and composed previews.
static HANDLE opened(HANDLE h, const char *requested, const std::string &file = {}) {
    const std::string served = file.empty() ? file : body_shape_source(file); // Parts and Repaint read a shaped archive's own source
    if (h != INVALID_HANDLE_VALUE && requested && (strchr(requested, '/') || strchr(requested, '\\'))) {
        std::string key = chara_sel_key(requested);
        if (!key.empty()) {
            EnterCriticalSection(&redirectLock);
            set_loaded(key, served.empty() ? requested : served);
            LeaveCriticalSection(&redirectLock);
            log_line(("Preview source " + key + ": " + (served.empty() ? requested : served)).c_str());
        }
    }
    return h;
}
static HANDLE WINAPI create_file_a(LPCSTR name, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disposition, DWORD flags,
                                   HANDLE templateFile) {
    if (name && disposition == OPEN_EXISTING) {
        std::string target = loose_for(name);
        if (target.empty())
            target = redirect_for(name);
        if (!target.empty()) {
            touch_cache(target);
            HANDLE h = originalCreateFileA(target.c_str(), access, share, sa, disposition, flags, templateFile);
            log_line((std::string(h != INVALID_HANDLE_VALUE ? "Redirect (A) " : "Redirect failed, game file used: ") + target).c_str());
            if (h != INVALID_HANDLE_VALUE)
                return opened(h, name, target);
        }
        return opened(originalCreateFileA(name, access, share, sa, disposition, flags, templateFile), name);
    }
    return originalCreateFileA(name, access, share, sa, disposition, flags, templateFile);
}
static HANDLE WINAPI create_file_w(LPCWSTR name, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disposition, DWORD flags,
                                   HANDLE templateFile) {
    if (name && disposition == OPEN_EXISTING) {
        char narrow[MAX_PATH];
        if (WideCharToMultiByte(CP_ACP, 0, name, -1, narrow, sizeof narrow, nullptr, nullptr)) {
            std::string target = loose_for(narrow);
            if (target.empty())
                target = redirect_for(narrow);
            if (!target.empty()) {
                touch_cache(target);
                HANDLE h = originalCreateFileA(target.c_str(), access, share, sa, disposition, flags, templateFile);
                log_line((std::string(h != INVALID_HANDLE_VALUE ? "Redirect (W) " : "Redirect failed, game file used: ") + target).c_str());
                if (h != INVALID_HANDLE_VALUE)
                    return opened(h, narrow, target);
            }
            return opened(originalCreateFileW(name, access, share, sa, disposition, flags, templateFile), narrow);
        }
    }
    return originalCreateFileW(name, access, share, sa, disposition, flags, templateFile);
}
bool install_redirect() {
    HMODULE kernel = GetModuleHandleA("kernel32.dll");
    void *a = (void *)GetProcAddress(kernel, "CreateFileA"), *w = (void *)GetProcAddress(kernel, "CreateFileW");
    bool okay = a && w && MH_CreateHook(a, (void *)create_file_a, (void **)&originalCreateFileA) == MH_OK &&
                MH_CreateHook(w, (void *)create_file_w, (void **)&originalCreateFileW) == MH_OK && MH_EnableHook(a) == MH_OK &&
                MH_EnableHook(w) == MH_OK;
    log_line(okay ? "Archive redirect ready" : "Archive redirect unavailable; disabled");
    return okay;
}

// ---- Refresh ----
// Revelations keeps a loaded archive in its resource manager (sGameResource, *0x11e00fc) while anything holds it, and a
// request for it returns the one loaded (0x9b2680, through which every archive request goes: the manager's slot 0x30
// jumps there); so do the requests for the models and textures inside it (0x9b2280). For a costume archive whose
// variant changed, its next request first takes the loaded archive and the resources it holds out of the manager's
// table (0x9b02e0, as the manager does itself with a failed or dropped entry), so the archive is read as new and its
// resources are made from the new file; whatever holds the old ones keeps them until it lets go. Costume archives only
// (archive\game\chara\pl\...), once after a change (refreshOnce).
// ponytail: whether Revelations asks for a costume archive again at each scene load is not traced; the log's
// "Costume archive open" and "Refresh" lines show it. Shuffle (refreshAlways) is not forced: RE5 forced it once per
// scene load at its load manager, and how often Revelations requests an archive is not known yet.
static const uintptr_t kFind = 0x9b2680, kRelease = 0x9b10b0, kUnlink = 0x9b02e0, kLoadThreads = 0x11e04ec;
static const uintptr_t kArchiveDti = 0x11e0274, kArchiveVtable = 0x10c3468;
static const unsigned kFindOnly = 0x80, kChildren = 0x68, kChildCount = 0x6c;
struct RefreshAnchor {
    uintptr_t address;
    size_t size;
    const char *bytes;
};
static const RefreshAnchor kRefreshAnchors[] = {
    {0x9b2680, 16, "\x83\xec\x40\x53\x55\x56\x57\x6a\x40\x8b\xf1\x8b\x4c\x24\x5c\x8d"}, // find (dti, path, flags)
    {0x9b26ba, 11, "\x38\x56\x1c\x75\x08\x38\x15\xec\x04\x1e\x01"},                 // its lock: [+0x1c] or [0x11e04ec]
    {0x9b2745, 8, "\x8b\x44\x24\x5c\x84\xc0\x79\x0c"},                              // flag 0x80: found only
    {0x9b10b0, 10, "\x53\x56\x8b\xf1\x32\xdb\x57\x38\x5e\x1c"},                      // release (resource)
    {0x9b02e0, 8, "\x8b\x44\x24\x04\x53\x8b\x58\x58"},                              // unlink (resource, 0)
    {0x9b67a9, 9, "\x39\x5e\x6c\x76\x20\x8b\xff\x8b\x46"},                          // rArchive: children +0x68, count +0x6c
    {0x10c3478, 4, "\x80\x67\x9b\x00"},                                             // rArchive vtable: its getDTI
};
typedef BYTE *(__attribute__((thiscall)) *FindFn)(void *manager, void *dti, const char *path, unsigned flags);
typedef void(__attribute__((thiscall)) *ResourceFn)(void *manager, BYTE *resource);
typedef void(__attribute__((thiscall)) *UnlinkFn)(void *manager, BYTE *resource, int zero);
static FindFn originalFind;

// Whether the archive of `key` is to be read again now; takes its refreshOnce entry.
static bool take_refresh(const std::string &key) {
    EnterCriticalSection(&redirectLock);
    auto once = std::find(refreshOnce.begin(), refreshOnce.end(), key);
    bool force = once != refreshOnce.end();
    if (force)
        refreshOnce.erase(once);
    LeaveCriticalSection(&redirectLock);
    return force;
}
// Takes the loaded archive of `path` and its resources out of the manager's table; the number taken out, -1 when none
// is loaded or it is not what it should be.
static int unlink_archive(void *manager, void *dti, const char *path) {
    BYTE *old = originalFind(manager, dti, path, kFindOnly); // counted: released below
    if (!old)
        return -1;
    int taken = -1;
    if (readable(old, kChildCount + 4) && *(uintptr_t *)old == kArchiveVtable) {
        BYTE *m = (BYTE *)manager;
        bool lock = m[0x1c] || *(volatile BYTE *)kLoadThreads; // the manager's own rule (0x9b26ba)
        if (lock)
            EnterCriticalSection((CRITICAL_SECTION *)(m + 4));
        BYTE **children = *(BYTE ***)(old + kChildren);
        unsigned count = *(unsigned *)(old + kChildCount);
        taken = 0;
        if (children && count < 0x10000 && readable(children, count * 4))
            for (unsigned i = 0; i < count; i++)
                if (children[i])
                    ((UnlinkFn)kUnlink)(manager, children[i], 0), taken++;
        ((UnlinkFn)kUnlink)(manager, old, 0);
        if (lock)
            LeaveCriticalSection((CRITICAL_SECTION *)(m + 4));
    }
    ((ResourceFn)kRelease)(manager, old);
    return taken;
}
// Keep the pending preview separate from the next gameplay load. Only
// the native update thread touches the GUI object, never the panel thread.
static constexpr uintptr_t kPreviewUpdate = 0x7d5ec0;
using PreviewUpdate = void (__attribute__((thiscall)) *)(BYTE *);
static PreviewUpdate originalPreview;
static LONG previewDirty[0x600] = {}; // pl1000..pl15ff, coalesce rapid changes
void put_selection(const Character &, const Costume &co) {
    Slot slot;
    std::string key = "pl" + lower(co.name) + ".arc";
    if (!costume_slot(key, slot))
        return;
    unsigned id = strtoul(slot.costume.c_str(), nullptr, 16);
    if (id < 0x1000 || id >= 0x1600)
        return;
    EnterCriticalSection(&redirectLock);
    std::string request = "preview/" + key;
    if (std::find(refreshOnce.begin(), refreshOnce.end(), request) == refreshOnce.end())
        refreshOnce.push_back(request);
    InterlockedExchange(&previewDirty[id - 0x1000], 1);
    LeaveCriticalSection(&redirectLock);
}
static volatile LONG previewShown, previewTick; // the costume id on the select screen, and when it said so
std::string select_screen_costume() {
    const LONG id = previewShown;
    char text[8];
    snprintf(text, sizeof text, "%04lx", (unsigned long)id);
    return id && GetTickCount() - (DWORD)previewTick < 500 ? text : "";
}
static void __attribute__((thiscall)) preview_update(BYTE *gui) {
    auto field = [gui](unsigned offset) -> DWORD & { return *(DWORD *)(gui + offset); };
    if (field(0x470) >= 0x1000 && field(0x470) < 0x1600) // the id is briefly unset while a model is loaded again
        InterlockedExchange(&previewShown, (LONG)field(0x470)), InterlockedExchange(&previewTick, (LONG)GetTickCount());
    // State 1 compares the menu choice with +470. The native mismatch
    // path releases both handles (state 3) before requesting the new ARC.
    if (!gui[0x422] && field(0x418) == 1 && field(0x4a4) && field(0x49c) &&
        (int)field(0x410) > 0 && field(0x428) < field(0x31c)) {
        DWORD id = field(0x470);
        if (id >= 0x1000 && id < 0x1600 && InterlockedExchange(&previewDirty[id - 0x1000], 0)) {
            field(0x470) = 0xffffffff;
            log_line("Preview: requested native model reload");
        }
    }
    originalPreview(gui);
}
static bool install_preview() {
    static const RefreshAnchor checks[] = {
        {kPreviewUpdate, 11, "\x51\x56\x8b\xf1\x80\xbe\x22\x04\x00\x00\x00"},
        {0x7d5f0f, 7, "\x8b\x86\x18\x04\x00\x00\x57"},
        {0x7d5f5b, 19, "\x8b\x14\x95\xec\x3d\x08\x01\x83\xfa\xff\x74\x5b\x3b\x96\x70\x04\x00\x00\x74"},
        {0x7d6069, 29, "\x6a\x00\xe8\x80\x18\x1e\x00\x8d\x8e\x8c\x04\x00\x00\xe8\xe5\xa4\xff\xff\x8d\x8e\x98\x04\x00\x00\xe8\xda\xa4\xff\xff"},
        {0x7d6193, 10, "\x68\x64\x48\x08\x01\x68\x58\x48\x08\x01"},
    };
    for (const auto &a : checks)
        if (!readable((void *)a.address, a.size) || memcmp((void *)a.address, a.bytes, a.size))
            return false;
    void *update = (void *)kPreviewUpdate;
    return MH_CreateHook(update, (void *)preview_update, (void **)&originalPreview) == MH_OK && MH_EnableHook(update) == MH_OK;
}
static BYTE *__attribute__((thiscall)) find_hook(void *manager, void *dti, const char *path, unsigned flags) {
    if ((uintptr_t)dti == kArchiveDti && path && !(flags & kFindOnly)) {
        std::string key = costume_request_key(path);
        if (key.empty()) {
            std::string preview = chara_sel_key(std::string(path) + ".arc");
            if (!preview.empty()) {
                unsigned id = strtoul(preview.c_str() + 2, nullptr, 16);
                if (id >= 0x1000 && id < 0x1600)
                    InterlockedExchange(&previewDirty[id - 0x1000], 0);
                key = "preview/" + preview;
            }
        }
        if (!key.empty() && take_refresh(key)) {
            int taken = unlink_archive(manager, dti, path);
            char line[96];
            snprintf(line, sizeof line, taken < 0 ? " (not loaded: read as usual)" : " (%d of its resources let go)", taken);
            log_line(("Refresh: " + std::string(path) + " is read again" + line).c_str());
        }
    }
    return originalFind(manager, dti, path, flags);
}
// Waits for the game's code (the executable is unwrapped as it starts), then hooks the request. Other game versions:
// no refresh, a change shows when the game reads the archive again by itself.
void install_refresh() {
    unsigned i = 0;
    auto ready = [] {
        for (const RefreshAnchor &a : kRefreshAnchors)
            if (!readable((void *)a.address, a.size) || memcmp((void *)a.address, a.bytes, a.size))
                return false;
        return true;
    };
    while (!ready() && ++i < 2400)
        Sleep(50);
    bool okay = i < 2400 && MH_CreateHook((void *)kFind, (void *)find_hook, (void **)&originalFind) == MH_OK && MH_EnableHook((void *)kFind) == MH_OK;
    log_line(okay && install_preview() ? "Preview reload ready" : "Preview reload off");
    log_line(okay ? "Refresh ready" : "Refresh off: game code differs (a change shows when the game reads the costume again)");
}

bool read_file(const std::string &path, std::vector<uint8_t> &out) {
    // Internal archive reads must bypass our redirect and must not become the game's loaded-source record.
    auto open=originalCreateFileA?originalCreateFileA:CreateFileA;
    HANDLE f=open(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(f==INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size;DWORD got=0;
    bool okay=GetFileSizeEx(f,&size) && size.QuadPart>0 && size.QuadPart<=0x7fffffff;
    if(okay) {
        out.resize((size_t)size.QuadPart);
        okay=ReadFile(f,out.data(),(DWORD)out.size(),&got,nullptr) && got==out.size();
    }
    CloseHandle(f);if(!okay) out.clear();return okay;
}
bool read_part(const std::string &path, size_t offset, size_t size, std::vector<uint8_t> &out) {
    auto open=originalCreateFileA?originalCreateFileA:CreateFileA;
    HANDLE f=size<=0x7fffffff?open(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr):INVALID_HANDLE_VALUE;
    if(f==INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER at;at.QuadPart=(LONGLONG)offset;DWORD got=0;
    out.resize(size);
    bool okay=SetFilePointerEx(f,at,nullptr,FILE_BEGIN) && ReadFile(f,out.data(),(DWORD)size,&got,nullptr) && got==size;
    CloseHandle(f);if(!okay) out.clear();return okay;
}
// The entry table of an archive file, without reading its data.
std::vector<ArcEntry> archive_table(const std::string &path) {
    std::vector<ArcEntry> out;
    auto open = originalCreateFileA ? originalCreateFileA : CreateFileA;
    HANDLE f = open(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE)
        return out;
    LARGE_INTEGER size;
    std::vector<uint8_t> head(8);
    DWORD got = 0;
    if (GetFileSizeEx(f, &size) && ReadFile(f, head.data(), 8, &got, nullptr) && got == 8) {
        size_t count = head[6] | (head[7] << 8);
        head.resize(8 + count * 80);
        if (ReadFile(f, head.data() + 8, (DWORD)(count * 80), &got, nullptr) && got == count * 80)
            out = arc_entries(head.data(), head.size(), (size_t)size.QuadPart);
    }
    CloseHandle(f);
    return out;
}
