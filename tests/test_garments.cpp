// c++ -std=c++17 tests/test_garments.cpp -o build/test_garments && build/test_garments
#include <cassert>
#include <cstdio>
#include "../src/garments.h"
static void put(std::vector<uint8_t> &b, size_t p, uint32_t n) { memcpy(b.data() + p, &n, 4); }
static void put16(std::vector<uint8_t> &b, size_t p, int v) { b[p] = (uint8_t)v, b[p + 1] = (uint8_t)(v >> 8); }
// A model: textures 1 "skin", 2 "cloth". Materials 0 skin (body), 1 skin (top), 2 cloth, 3 cloth, 4 none (a companion pass). Meshes of 3 vertices
// (own indices) with their highest vertex at y `top`.
static std::vector<uint8_t> model(const std::vector<int> &mat, const std::vector<float> &top) {
    std::vector<uint8_t> b(0x1000);
    memcpy(b.data(), "MOD\0", 4), b[4] = 0x9c, b[8] = (uint8_t)mat.size(), b[10] = 5;
    put(b, 0x20, 2), put(b, 0x34, 0x80);
    size_t mats = 0x80 + 2 * 64, mo = mats + 5 * 160;
    put(b, 0x38, (uint32_t)mo), put(b, 0x3c, 0xa00), put(b, 0x44, 0xe00);
    float lo[3] = {-200, -200, -200}, hi[3] = {200, 200, 200};
    memcpy(b.data() + 0x60, lo, 12), memcpy(b.data() + 0x70, hi, 12);
    memcpy(b.data() + 0x80, "pl\\Skin_BM", 10), memcpy(b.data() + 0xc0, "pl\\cloth_BM", 11);
    unsigned diffuse[5] = {1, 1, 2, 2, 0};
    for (int m = 0; m < 5; m++) put(b, mats + m * 160 + 24, diffuse[m]);
    for (size_t i = 0; i < mat.size(); i++) {
        size_t p = mo + i * 52;
        put16(b, p + 2, mat[i]), b[p + 8] = 32, put(b, p + 20, (uint32_t)(i * 3 * 32)), put(b, p + 28, (uint32_t)(i * 3)), put(b, p + 32, 3);
        for (int k = 0; k < 3; k++) {
            put16(b, 0xa00 + (i * 3 + k) * 32 + 2, (int)((top[i] - 2 + k + 200) / 400 * 32767));
            put16(b, 0xe00 + (i * 3 + k) * 2, k);
        }
    }
    return b;
}
int main() {
    using namespace garments;
    auto strip = [](const std::vector<uint8_t> &m, int i) { return std::vector<uint8_t>(m.begin() + 0xe00 + i * 6, m.begin() + 0xe00 + i * 6 + 6); };
    auto hidden = [&](const std::vector<uint8_t> &m, int i) { auto s = strip(m, i); return s[0] == s[2] && s[2] == s[4] && s[1] == s[3] && s[3] == s[5]; };
    // meshes: 0 body skin, 1 the top on the skin texture, 2 cloth low (trousers), 3 cloth high (shirt), 4 cloth material 2 high
    auto b = model({0, 1, 2, 3, 2}, {150, 130, 90, 140, 140});
    std::vector<Rule> rules = {{kTop, "PL\\skin_bm", {1}}, {kBottom, "pl\\cloth_BM", {3}}, {kBottom, "pl\\cloth_BM", {2}, 110}};
    auto patched = b;
    assert(hide(patched, rules, kTop) == 1 && hidden(patched, 1) && !hidden(patched, 0) && !hidden(patched, 2)); // case aside; the skin stays
    patched = b;
    assert(hide(patched, rules, kBottom) == 2 && hidden(patched, 2) && hidden(patched, 3) && !hidden(patched, 4)); // material 2 above the waist stays
    for (size_t i = 0; i < b.size(); i++)
        if (i < 0xe00 + 2 * 6 || i >= 0xe00 + 4 * 6) assert(patched[i] == b[i]); // only the hidden meshes' strips
    patched = b;
    assert(hide(patched, rules, kTop | kBottom) == 3 && hide(patched = b, rules, kDress) == 0 && patched == b); // no dress rule
    assert(hide(patched, {}, kAll) == 0 && hide(patched, rules, 0) == 0 && patched == b);
    assert(hide(patched, {{kTop, "pl\\Skin_BM", {2}}}, kTop) == 0 && patched == b); // a material drawing another texture: kept
    // A texture-less companion pass in a hidden mesh's place goes with it (Clubbin's skirt band); one elsewhere stays
    auto pass = model({2, 4, 4, 0}, {90, 90, 60, 90});
    patched = pass;
    assert(hide(patched, rules, kBottom) == 2 && hidden(patched, 0) && hidden(patched, 1) && !hidden(patched, 2) && !hidden(patched, 3));
    patched = pass;
    assert(hide(patched, rules, kTop) == 0 && patched == pass); // no garment hidden: no pass either
    // The same on the index section as the live model holds it: composes with the glasses' state
    auto live = glasses::indices(b), want = live;
    hide_indices(want, ranges(b, rules, kBottom));
    patched = b, hide(patched, rules, kBottom);
    assert(want == glasses::indices(patched) && want != live);
    hide_indices(want, {{want.size() - 1, 5}, {want.size(), 2}}); // ranges past the end: left alone
    assert(want == glasses::indices(patched));
    for (size_t n = 0; n < b.size(); n += 7) { // cut short anywhere: no reads past the end
        std::vector<uint8_t> cut(b.begin(), b.begin() + n);
        hide(cut, rules, kAll);
    }
    // The costumes' garments: Clubbin and Tribal top and bottom, Business bottom, Excella's dress (both her models)
    assert(available(rules_for("sheva", "Clubbin")) == (kTop | kBottom) && available(rules_for("sheva", "Tribal")) == (kTop | kBottom));
    assert(available(rules_for("sheva", "Business")) == kBottom && available(rules_for("excella", "Tricell")) == kDress);
    assert(rules_for("sheva", "BSAA").empty() && rules_for("chris", "Clubbin").empty());
    assert(rules_for("sheva", "Tribal")[0].materials == std::vector<unsigned>({4})); // her top, not her skin
    // INI words
    assert(parse("top bottom") == (kTop | kBottom) && parse("dress") == kDress && parse("") == 0 && parse("hat,top") == kTop);
    assert(format(kTop | kBottom) == "top bottom" && format(0).empty() && parse(format(kAll)) == kAll);
    assert(enabled("1") && enabled("on") && !enabled("0") && !enabled(""));
    assert(states(kTop | kBottom) == std::vector<int>({0, 1, 2, 3}) && states(kDress) == std::vector<int>({0, 4}) && states(0) == std::vector<int>({0}));
    puts("test_garments passed");
}
