// c++ -std=c++17 tests/test_stocking_cache.cpp -o build/test_stocking_cache && build/test_stocking_cache
#include <cassert>
#include <cstdio>
#include "../src/stocking_cache.h"

int main() {
    // The presets' looks and the one just made stay; the last unsaved one goes; another variant's stays; an old version goes.
    std::vector<std::string> names = {"v29-aaaa-p1", "v29-aaaa-p2", "v29-aaaa-old", "v29-aaaa-new", "v29-bbbb-x", "v28-aaaa-p1"};
    std::vector<std::string> gone = cache_prune(names, "v29-aaaa", {"v29-aaaa-p1", "v29-aaaa-p2", "v29-aaaa-new"});
    assert((gone == std::vector<std::string>{"v29-aaaa-old", "v28-aaaa-p1"}));
    assert(cache_prune({"v29-aaaa-x"}, "v29-aaaa", {"v29-aaaa-x"}).empty());

    // Beyond the limit the least recently worn go, never a worn one.
    std::vector<CacheLook> all = {{"a", 5, false}, {"b", 1, true}, {"c", 2, false}, {"d", 9, false}};
    assert((cache_overflow(all, 2) == std::vector<std::string>{"c", "a"}));
    assert(cache_overflow(all, 4).empty());
    assert((cache_overflow(all, 0) == std::vector<std::string>{"c", "a", "d"})); // the worn one stays even over the limit
    puts("stocking cache: ok");
}
