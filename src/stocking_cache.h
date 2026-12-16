// Which generated looks (<costume>\_stockings\presets\<cache key>-<spec hash>, stockings.h stocking_spec_folder) to
// remove. A costume keeps, for the variant it wears, the looks its saved presets wear and the look just made (so one
// unsaved look at most: a new one takes the last one's place, and a preset changed after choosing it counts as
// unsaved); looks of its other variants stay; looks of an older cache version go. Across all costumes at most `max`
// stay, the least recently worn going first, never one being worn. Pure: tests/test_stocking_cache.cpp.
#pragma once
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

// The folders of one costume's presets\ to remove. `cacheKey` is "v<version>-<variant hash>"; `keep` the folder names
// of the presets' looks and of the look just made.
inline std::vector<std::string> cache_prune(const std::vector<std::string> &names, const std::string &cacheKey,
                                            const std::vector<std::string> &keep) {
    std::string version = cacheKey.substr(0, cacheKey.find('-') + 1);
    std::vector<std::string> out;
    for (const std::string &name : names) {
        bool kept = std::find(keep.begin(), keep.end(), name) != keep.end();
        bool mine = name.compare(0, cacheKey.size() + 1, cacheKey + "-") == 0, current = name.compare(0, version.size(), version) == 0;
        if (!current || (mine && !kept))
            out.push_back(name);
    }
    return out;
}
struct CacheLook {
    std::string path;
    uint64_t used = 0; // when last worn (file time)
    bool worn = false; // a costume wears it now
};
// The looks beyond `max` to remove, the least recently worn first.
inline std::vector<std::string> cache_overflow(std::vector<CacheLook> all, size_t max) {
    std::sort(all.begin(), all.end(), [](const CacheLook &a, const CacheLook &b) { return a.used < b.used; });
    std::vector<std::string> out;
    size_t left = all.size();
    for (const CacheLook &look : all)
        if (left > max && !look.worn)
            out.push_back(look.path), left--;
    return out;
}
