// Wardrobe\_cache size cap ([Cache] LimitMB in RE5.Wardrobe.ini): the files to delete, least recently used first, until
// the total is within the limit. A file in use (in the redirect table, the last read of an archive, served now) is never
// deleted. Pure code: tests/test_cache_evict.cpp; the scan and the deletes are in cache.cpp.
#pragma once
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

struct CacheFile {
    std::string name;
    uint64_t size = 0, lastUse = 0; // lastUse: the file's last-write time, set to "now" whenever it is served
    bool inUse = false;
};
static const uint64_t kCacheClearAll = 1; // as a limit: every file not in use goes ("Clear cache")
// The names to delete: oldest use first (ties by name), skipping files in use, until the total is at most `limit`
// bytes. A limit of 0 is no limit.
inline std::vector<std::string> cache_evict(std::vector<CacheFile> files, uint64_t limit) {
    std::vector<std::string> out;
    uint64_t total = 0;
    for (const CacheFile &f : files)
        total += f.size;
    if (!limit || total <= limit)
        return out;
    std::sort(files.begin(), files.end(), [](const CacheFile &a, const CacheFile &b) { return a.lastUse != b.lastUse ? a.lastUse < b.lastUse : a.name < b.name; });
    for (const CacheFile &f : files) {
        if (total <= limit)
            break;
        if (f.inUse)
            continue;
        out.push_back(f.name);
        total -= f.size;
    }
    return out;
}
// A leftover from a write that never finished (a crash): a *.tmp file not written for `ageLimit` (the same clock as lastUse).
inline bool cache_stale_tmp(const std::string &name, uint64_t lastUse, uint64_t now, uint64_t ageLimit) {
    return name.size() > 4 && name.compare(name.size() - 4, 4, ".tmp") == 0 && now > lastUse && now - lastUse >= ageLimit;
}
