// Wardrobe\_cache kept under [Cache] LimitMB (cache_evict.h). Every cache file's last-write time is set to now when it
// is served to the game (redirect.cpp), so its age is its last use. On a thread of its own (never the loader's): at
// start, leftovers of unfinished writes (*.tmp) go, then the least recently used files until the total is within the
// limit; again when a new cache file pushes the running total past the limit, about two minutes after the last new one
// (older versions of a file but the last go: cache_old_versions), and from the panel's "Clear cache"
// (every file not in use). A file in the redirect table, the last read of an archive, a loose file served, or one
// used in the last two minutes is never deleted.
#include <windows.h>
#include <cstdio>
#include <set>
#include "cache_evict.h"
#include "lang.h"
#include "wardrobe.h"

static CRITICAL_SECTION cacheLock; // total, limit, status; ready before DllMain (stockings write a cache file during the first scan)
static struct CacheLockInit {
    CacheLockInit() { InitializeCriticalSection(&cacheLock); }
} cacheLockInit;
static uint64_t total = 0, limit = 0;
static unsigned count = 0; // files, with total kept by every scan and every new cache file
static std::string status;
static volatile LONG busy = 0, tidying = 0, lastAdded = 0; // lastAdded: GetTickCount
static const uint64_t kMB = 1 << 20, kMinute = 600000000ULL; // FILETIME units of 100 ns
enum Mode { kStart, kOver, kClear };

static std::string full_lower(const std::string &path) {
    char full[MAX_PATH];
    DWORD n = GetFullPathNameA(path.c_str(), MAX_PATH, full, nullptr);
    return lower(n && n < MAX_PATH ? full : path);
}
bool cache_file(const std::string &path) {
    std::string folder = full_lower(costumeRoot + "\\_cache\\"), file = full_lower(path);
    return file.compare(0, folder.size(), folder) == 0;
}
static uint64_t filetime(const FILETIME &t) { return (uint64_t)t.dwHighDateTime << 32 | t.dwLowDateTime; }
static void list(const std::string &dir, std::vector<CacheFile> &out) {
    WIN32_FIND_DATAA d;
    HANDLE h = FindFirstFileA((dir + "\\*").c_str(), &d);
    if (h == INVALID_HANDLE_VALUE)
        return;
    do {
        std::string name = d.cFileName, path = dir + "\\" + name;
        if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (name != "." && name != "..")
                list(path, out);
        } else
            out.push_back(CacheFile{path, (uint64_t)d.nFileSizeHigh << 32 | d.nFileSizeLow, filetime(d.ftLastWriteTime), false});
    } while (FindNextFileA(h, &d));
    FindClose(h);
}
// Served again after it was listed: a loader thread is about to open it.
static bool used_since(const CacheFile &f) {
    WIN32_FILE_ATTRIBUTE_DATA now;
    return GetFileAttributesExA(f.name.c_str(), GetFileExInfoStandard, &now) && filetime(now.ftLastWriteTime) != f.lastUse;
}
static DWORD WINAPI run(void *param) {
    Mode mode = (Mode)(intptr_t)param;
    std::vector<CacheFile> files, kept;
    list(costumeRoot + "\\_cache", files);
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    uint64_t now = filetime(ft);
    std::set<std::string> used;
    EnterCriticalSection(&redirectLock);
    for (const auto &file : transferFiles)
        used.insert(full_lower(file));
    for (const auto &r : redirects)
        for (const std::string &p : r.second)
            used.insert(full_lower(p));
    for (const auto &l : loaded)
        used.insert(full_lower(l.second));
    for (const auto &l : looseFiles)
        used.insert(full_lower(l.second));
    LeaveCriticalSection(&redirectLock);
    size_t tmps = 0;
    for (CacheFile &f : files) {
        if (cache_stale_tmp(lower(f.name), f.lastUse, now, 10 * kMinute)) {
            tmps += DeleteFileA(f.name.c_str()) != 0;
            continue;
        }
        bool fresh = f.lastUse + 2 * kMinute > now; // served or written just now (a write in progress too)
        f.inUse = fresh || used.count(full_lower(f.name)) || (f.name.size() > 4 && !lower(f.name).compare(f.name.size() - 4, 4, ".tmp"));
        kept.push_back(f);
    }
    EnterCriticalSection(&cacheLock);
    uint64_t cap = limit;
    LeaveCriticalSection(&cacheLock);
    std::vector<std::string> dead = cache_old_versions(kept, [](const std::string &path) { return cache_group(lower(path)); });
    std::vector<CacheFile> rest;
    for (const CacheFile &f : kept)
        if (std::find(dead.begin(), dead.end(), f.name) == dead.end())
            rest.push_back(f);
    for (const std::string &name : cache_evict(rest, mode == kClear ? kCacheClearAll : cap))
        dead.push_back(name);
    uint64_t sum = 0, freed = 0;
    for (const CacheFile &f : kept)
        sum += f.size;
    size_t deleted = 0;
    for (const std::string &name : dead)
        for (const CacheFile &f : kept)
            if (f.name == name && !used_since(f) && DeleteFileA(name.c_str()))
                freed += f.size, deleted++;
    char line[200];
    snprintf(line, sizeof line, "Cache: %u files, %llu MB freed (limit %llu MB, now %llu MB in %u files)%s", (unsigned)deleted, (unsigned long long)(freed / kMB),
             (unsigned long long)(cap / kMB), (unsigned long long)((sum - freed) / kMB), (unsigned)(kept.size() - deleted),
             tmps ? (", " + std::to_string(tmps) + " unfinished writes removed").c_str() : "");
    EnterCriticalSection(&cacheLock);
    total = sum - freed, count = (unsigned)(kept.size() - deleted);
    status = mode == kClear ? say("Freed %s MB.", std::to_string(freed / kMB)) + " " + say("%s MB in use stays.", std::to_string((sum - freed) / kMB))
                            : status;
    LeaveCriticalSection(&cacheLock);
    if (mode != kOver || deleted)
        log_line(line);
    InterlockedExchange(&busy, 0);
    return 0;
}
static bool start(Mode mode) {
    if (InterlockedCompareExchange(&busy, 1, 0))
        return false;
    HANDLE h = CreateThread(nullptr, 0, run, (void *)(intptr_t)mode, 0, nullptr);
    if (!h)
        return InterlockedExchange(&busy, 0), false;
    CloseHandle(h);
    return true;
}
// Two minutes after the last new file (none is "used just now" any more), once: the older versions go.
static DWORD WINAPI tidy(void *) {
    do
        Sleep(5000);
    while (GetTickCount() - (DWORD)lastAdded < 125000 || busy);
    InterlockedExchange(&tidying, 0); // before the scan: a file added from here on asks again
    start(kOver);
    return 0;
}
static void tidy_later() {
    InterlockedExchange(&lastAdded, (LONG)GetTickCount());
    if (InterlockedCompareExchange(&tidying, 1, 0))
        return;
    if (HANDLE h = CreateThread(nullptr, 0, tidy, nullptr, 0, nullptr))
        CloseHandle(h);
    else
        InterlockedExchange(&tidying, 0);
}
// A file's size and time, for the name of what is made from it. A cache file's time is its last use and its name goes by
// its content already: no time, else each use would name (and make) the same archive anew.
bool source_info(const std::string &file, WIN32_FILE_ATTRIBUTE_DATA &info) {
    if (!GetFileAttributesExA(file.c_str(), GetFileExInfoStandard, &info))
        return false;
    if (cache_file(file))
        info.ftLastWriteTime = FILETIME{};
    return true;
}
void cache_init() {
    int mb = GetPrivateProfileIntA("Cache", "LimitMB", 4096, iniPath);
    limit = mb > 0 ? (uint64_t)mb * kMB : 0;
    start(kStart);
}
void cache_added(const std::string &file) {
    WIN32_FILE_ATTRIBUTE_DATA info;
    if (!GetFileAttributesExA(file.c_str(), GetFileExInfoStandard, &info))
        return;
    EnterCriticalSection(&cacheLock);
    total += (uint64_t)info.nFileSizeHigh << 32 | info.nFileSizeLow, count++;
    bool over = limit && total > limit;
    LeaveCriticalSection(&cacheLock);
    tidy_later();
    if (over)
        start(kOver);
}
bool cache_clear() {
    bool started = start(kClear);
    EnterCriticalSection(&cacheLock);
    status = started ? tr("Clearing the cache...") : tr("The cache is being checked; try again in a moment.");
    LeaveCriticalSection(&cacheLock);
    return started;
}
std::string cache_status() {
    EnterCriticalSection(&cacheLock);
    std::string s = status;
    LeaveCriticalSection(&cacheLock);
    return s;
}
void cache_info(uint64_t &bytes, unsigned &files, uint64_t &cap) {
    EnterCriticalSection(&cacheLock);
    bytes = total, files = count, cap = limit;
    LeaveCriticalSection(&cacheLock);
}
// The Settings tab's limit: saved and applied at once (a lower limit runs the check).
void cache_set_limit(int mb) {
    mb = mb < 0 ? 0 : mb;
    WritePrivateProfileStringA("Cache", "LimitMB", std::to_string(mb).c_str(), iniPath);
    EnterCriticalSection(&cacheLock);
    limit = (uint64_t)mb * kMB;
    bool over = limit && total > limit;
    LeaveCriticalSection(&cacheLock);
    log_line(("Cache: limit set to " + std::to_string(mb) + " MB").c_str());
    if (over)
        start(kOver);
}
// The generated stockings' looks (Wardrobe\<character>\<costume>\_stockings\...\presets, kept by stocking_cache.h).
uint64_t stockings_looks_bytes() {
    std::vector<CacheFile> files;
    WIN32_FIND_DATAA a, b;
    HANDLE h = FindFirstFileA((costumeRoot + "\\*").c_str(), &a);
    if (h == INVALID_HANDLE_VALUE)
        return 0;
    do {
        if (!(a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || a.cFileName[0] == '.' || a.cFileName[0] == '_')
            continue;
        std::string character = costumeRoot + "\\" + a.cFileName;
        HANDLE k = FindFirstFileA((character + "\\*").c_str(), &b);
        if (k == INVALID_HANDLE_VALUE)
            continue;
        do
            if ((b.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && b.cFileName[0] != '.') {
                std::string stockings = character + "\\" + b.cFileName + "\\_stockings";
                list(stockings + "\\presets", files), list(stockings + "\\_figure\\presets", files);
            }
        while (FindNextFileA(k, &b));
        FindClose(k);
    } while (FindNextFileA(h, &a));
    FindClose(h);
    uint64_t sum = 0;
    for (const CacheFile &f : files)
        sum += f.size;
    return sum;
}
