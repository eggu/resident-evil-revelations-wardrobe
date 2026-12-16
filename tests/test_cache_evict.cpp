// c++ -std=c++17 tests/test_cache_evict.cpp -o build/test_cache_evict && build/test_cache_evict
#include <cassert>
#include <cstdio>
#include "../src/cache_evict.h"

int main() {
    const uint64_t MB = 1 << 20;
    std::vector<CacheFile> files{{"b.arc", 300 * MB, 20, false}, {"a.arc", 300 * MB, 10, false}, {"used.arc", 300 * MB, 1, true}, {"c.arc", 300 * MB, 30, false}};
    // 1200 MB in all, limit 700: the two oldest not in use go (the older in-use one stays)
    assert(cache_evict(files, 700 * MB) == std::vector<std::string>({"a.arc", "b.arc"}));
    assert(cache_evict(files, 1200 * MB).empty() && cache_evict(files, 0).empty()); // within the limit; 0: no limit
    // clear: every file not in use, in-use kept even when the total stays above
    assert(cache_evict(files, kCacheClearAll) == std::vector<std::string>({"a.arc", "b.arc", "c.arc"}));
    // ties in last use: by name
    std::vector<CacheFile> tie{{"z", 10, 5, false}, {"y", 10, 5, false}, {"x", 10, 9, false}};
    assert(cache_evict(tie, 15) == std::vector<std::string>({"y", "z"}));
    // all in use: nothing, whatever the size
    assert(cache_evict({{"u", 100, 1, true}}, 1).empty() && cache_evict({}, 1).empty());
    // leftover writes: *.tmp old enough
    assert(cache_stale_tmp("x.arc.tmp", 0, 1000, 600) && !cache_stale_tmp("x.arc.tmp", 900, 1000, 600) && !cache_stale_tmp("x.arc", 0, 1000, 600));
    puts("cache evict: ok");
}
