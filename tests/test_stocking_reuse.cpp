// c++ -std=c++17 tests/test_stocking_reuse.cpp -o build/test_stocking_reuse && build/test_stocking_reuse
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <unistd.h>
#include "../src/stocking_reuse.h"

using namespace stocking_reuse;
static StockingSpec spec(const char *text) {
    StockingSpec s;
    bool okay = stocking_spec_parse(text, s);
    assert(okay);
    return s;
}

int main() {
    auto L = [](const StockingSpec &s) { return legs_key(s, s.footless); }; // made as the spec has it
    auto B = [](const StockingSpec &s) { return body_key(s, s.hands); };
    // The legs' key: the legs' look alone; the body's fields (its own look too) leave it as it is.
    StockingSpec legsOnly = spec("sheer|fishnet|thigh high wide lace|20,20,22|30,25,25|15|0.7");
    StockingSpec withBody = spec("sheer|fishnet|thigh high wide lace|20,20,22|30,25,25|15|0.7|b=2|hands");
    StockingSpec ownBody = spec("sheer|fishnet|thigh high wide lace|20,20,22|30,25,25|15|0.7|b=2|hands|B=opaque;polka dot;1,2,3;4,5,6;30;0.5;1;0;1");
    StockingSpec otherOwn = spec("sheer|fishnet|thigh high wide lace|20,20,22|30,25,25|15|0.7|b=2|hands|B=opaque;;1,2,3;4,5,6;30;0.5;1;0;1");
    assert(L(withBody) == L(legsOnly) && L(ownBody) == L(legsOnly) && L(otherOwn) == L(legsOnly));
    assert(L(legsOnly) == stocking_spec_format(legsOnly));
    for (const char *other : {"sheer|fishnet||20,20,22|30,25,25|15|0.7",                                     // another cut
                              "sheer|fishnet|thigh high wide lace|20,20,22|30,25,25|15|0.7|footless",        // footless
                              "sheer|fishnet|thigh high wide lace|20,20,22|30,25,25|15|0.7|c=BandAt:3",      // its cut's numbers
                              "sheer|fishnet|thigh high wide lace|20,20,22|30,25,25|15|0.7|t=1,2,3;4,5,6;7,8,9", // part colours
                              "sheer|fishnet|thigh high wide lace|20,20,22|30,25,26|15|0.7|b=2"})            // the motif colour
        assert(L(spec(other)) != L(legsOnly));

    // The body's key: the body's fields and the look on it; the legs' cut, footless, part colours and cut values are not it.
    assert(B(legsOnly).empty());
    assert(B(withBody) == B(spec("sheer|fishnet|garter lace|20,20,22|30,25,25|15|0.7|footless|c=BandAt:3|b=2|hands")));
    assert(B(withBody) != B(spec("sheer|fishnet|thigh high wide lace|20,20,22|30,25,25|15|0.7|b=2")));        // no hands
    assert(B(withBody) != B(spec("sheer|fishnet|thigh high wide lace|20,20,22|30,25,25|15|0.7|b=1|hands")));  // sleeveless
    assert(B(withBody) != B(spec("sheer|fishnet|thigh high wide lace|20,20,22|30,25,25|15|0.7|b=2|L=0.5|hands")));
    assert(B(withBody) != B(spec("sheer|fishnet|thigh high wide lace|20,20,22|30,25,25|15|0.7|b=2|H=0.6,0.5|hands")));
    assert(B(withBody) != B(spec("sheer|fishnet|thigh high wide lace|20,20,22|30,25,25|16|0.7|b=2|hands"))); // the legs' denier
    assert(B(ownBody) != B(withBody) && B(ownBody) != B(otherOwn));
    // its own look: the legs' look does not matter; its own look the same as the legs' is the same body
    assert(B(ownBody) == B(spec("opaque|leopard||9,9,9|9,9,9|80|1|b=2|hands|B=opaque;polka dot;1,2,3;4,5,6;30;0.5;1;0;1")));
    assert(B(withBody) == B(spec("opaque|leopard||9,9,9|9,9,9|80|1|b=2|hands|B=sheer;fishnet;20,20,22;30,25,25;15;0.7;1;0;1")));

    // as made: footless where the costume has no foot data is footed; hands the data cannot cover are bare
    StockingSpec footless = spec("sheer|fishnet|thigh high wide lace|20,20,22|30,25,25|15|0.7|footless");
    assert(legs_key(footless, false) == L(legsOnly) && legs_key(legsOnly, true) == L(footless));
    assert(body_key(withBody, false) == B(spec("sheer|fishnet|thigh high wide lace|20,20,22|30,25,25|15|0.7|b=2")));

    // The record.
    std::string l, b;
    assert(parts_parse(parts_format("a|b", ""), l, b) && l == "a|b" && b.empty());
    assert(parts_parse("Body=x;y\r\nLegs=p|q=1\r\n", l, b) && l == "p|q=1" && b == "x;y");
    assert(!parts_parse("Legs=a\n", l, b) && !parts_parse("", l, b));

    // A donor: same cache key, not the look itself, the part's key in its record.
    std::vector<std::pair<std::string, std::string>> looks = {{"v53-aaaa-1", parts_format("L1", "B1")},
                                                              {"v53-bbbb-2", parts_format("L2", "B2")},
                                                              {"v53-aaaa-3", parts_format("L2", "B1")},
                                                              {"v53-aaaa-4", "broken"},
                                                              {"v53-aaaa-5", parts_format("L2", "B2")}};
    assert(donor(looks, "v53-aaaa", "v53-aaaa-9", true, "L2") == "v53-aaaa-3");  // not another variant's (bbbb)
    assert(donor(looks, "v53-aaaa", "v53-aaaa-3", true, "L2") == "v53-aaaa-5");  // not itself
    assert(donor(looks, "v53-aaaa", "v53-aaaa-9", false, "B2") == "v53-aaaa-5"); // the body's key
    assert(donor(looks, "v53-aaaa", "v53-aaaa-9", false, "L2").empty() && donor(looks, "v53-aaaa", "x", true, "").empty());
    assert(donor(looks, "v53-aaa", "x", true, "L1").empty()); // a cache key's prefix is not it

    // The files of a part.
    assert((part_files(true, false) == std::vector<std::string>{"bm.tex", "mm.tex", "nm.tex"}));
    assert((part_files(true, true) == std::vector<std::string>{"bm.tex", "mm.tex", "nm.tex", "feet/bm.tex", "feet/mm.tex", "feet/nm.tex"}));
    assert((part_files(false, true) == std::vector<std::string>{"body/bm.tex", "body/mm.tex", "body/nm.tex", "hands/bm.tex", "hands/mm.tex", "hands/nm.tex"}));

    // Copying: every file whole, false when one is missing.
    char dir[] = "/tmp/stocking_reuse_XXXXXX";
    assert(mkdtemp(dir));
    std::string from = std::string(dir) + "/a", to = std::string(dir) + "/b";
    assert(!system(("mkdir -p '" + from + "/body' '" + to + "/body'").c_str()));
    for (const char *name : {"body/bm.tex", "body/mm.tex"})
        assert(stocking_gen::write_all(from + "/" + name, std::vector<uint8_t>{1, 2, 3}));
    assert(copy_part(from, to, {"body/bm.tex", "body/mm.tex"}));
    std::vector<uint8_t> back;
    assert(stocking_gen::read_all(to + "/body/mm.tex", back) && back == (std::vector<uint8_t>{1, 2, 3}));
    assert(!copy_part(from, to, part_files(false, false))); // body/nm.tex is missing
    assert(!system(("rm -rf '" + std::string(dir) + "'").c_str()));
    puts("stocking reuse: ok");
}
