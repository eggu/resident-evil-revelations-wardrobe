// c++ -std=c++17 tests/test_nails.cpp -o build/test_nails && build/test_nails
#include <cassert>
#include <cstdio>
#include "../src/nails.h"
static void put(std::vector<uint8_t> &b, size_t p, uint32_t n) { memcpy(b.data() + p, &n, 4); }
static void put16(std::vector<uint8_t> &b, size_t p, int v) { b[p] = (uint8_t)v, b[p + 1] = (uint8_t)(v >> 8); }
// A model: textures 1 "skin" (the hands'), 2 "dress". Materials 0 skin (arm), 1 skin (nails), 2 dress (nails' place),
// 3 skin (nails, coarser). Meshes of 3 vertices at |x| `at` (one vertex mirrored to -x when `both`: both hands' nails).
static std::vector<uint8_t> model(const std::vector<int> &mat, const std::vector<float> &at, bool both) {
    std::vector<uint8_t> b(0x1000);
    memcpy(b.data(), "MOD\0", 4), b[4] = 0x9c, b[8] = (uint8_t)mat.size(), b[10] = 4;
    put(b, 0x20, 2), put(b, 0x34, 0x80);
    size_t mats = 0x80 + 2 * 64, mo = mats + 4 * 160;
    put(b, 0x38, (uint32_t)mo), put(b, 0x3c, 0xa00), put(b, 0x44, 0xe00);
    float lo[3] = {-100, -100, -100}, hi[3] = {100, 100, 100};
    memcpy(b.data() + 0x60, lo, 12), memcpy(b.data() + 0x70, hi, 12);
    memcpy(b.data() + 0x80, "Skin_BM", 7), memcpy(b.data() + 0xc0, "dress_BM", 8);
    unsigned diffuse[4] = {1, 1, 2, 1};
    for (int m = 0; m < 4; m++) put(b, mats + m * 160 + 24, diffuse[m]);
    for (size_t i = 0; i < mat.size(); i++) {
        size_t p = mo + i * 52;
        put16(b, p + 2, mat[i]), b[p + 8] = 32, put(b, p + 20, (uint32_t)(i * 3 * 32)), put(b, p + 28, (uint32_t)(i * 3)), put(b, p + 32, 3);
        for (int k = 0; k < 3; k++) {
            float x = (both && k == 2 ? -1 : 1) * (at[i] + k * 0.5f);
            put16(b, 0xa00 + (i * 3 + k) * 32, (int)((x + 100) / 200 * 32767));
            put16(b, 0xe00 + (i * 3 + k) * 2, k);
        }
    }
    return b;
}
int main() {
    auto strip = [](const std::vector<uint8_t> &m, int i) { return std::vector<uint8_t>(m.begin() + 0xe00 + i * 6, m.begin() + 0xe00 + i * 6 + 6); };
    auto hidden = [&](const std::vector<uint8_t> &m, int i) { auto s = strip(m, i); return s[0] == s[2] && s[2] == s[4] && s[1] == s[3] && s[3] == s[5]; };
    // meshes: 0 the arm (material 0), 1 nails of both hands (1), 2 the dress at the fingertips (2), 3 coarser nails (3)
    auto b = model({0, 1, 2, 3}, {25, 70, 70, 72}, true), patched = b;
    assert(nails::hide(patched, {1, 3}, "skin_bm") == 2); // the texture's name in any case
    assert(!hidden(patched, 0) && hidden(patched, 1) && !hidden(patched, 2) && hidden(patched, 3));
    for (size_t i = 0; i < b.size(); i++)
        if (i < 0xe00 + 3 * 2 || (i >= 0xe00 + 6 * 2 && i < 0xe00 + 9 * 2) || i >= 0xe00 + 12 * 2) assert(patched[i] == b[i]); // only the nails' strips
    // a material listed that also draws the arm (a variant numbered otherwise): nothing hidden, the bytes as they were
    patched = b;
    assert(nails::hide(patched, {0, 1}, "Skin_BM") == 0 && patched == b);
    // listed materials on another texture, no list, no texture: nothing
    assert(nails::hide(patched, {2}, "Skin_BM") == 0 && nails::hide(patched, {1}, "dress_BM") == 0 && patched == b);
    assert(nails::hide(patched, {}, "Skin_BM") == 0 && nails::hide(patched, {1}, "") == 0 && patched == b);
    // one hand's nails alone, past the fingertips' line
    auto one = model({1}, {66}, false);
    assert(nails::hide(one, {1}, "Skin_BM") == 1 && hidden(one, 0));
    // Excella's models (tools/mod_file.py: pl1e00 meshes 30, 84, 129; em8500 mesh 1); none for Sheva's
    assert(nails::materials_for("pawn\\pl\\pl1e\\model\\pl1e00").empty() && nails::materials_for("pawn\\em\\em85\\model\\em8500").empty()); // none hidden
    assert(nails::materials_for("pawn\\pl\\pl12\\model\\pl1200").empty() && nails::materials_for("pawn\\pl\\pl13\\model\\pl0100").empty());
    for (size_t n = 0; n < b.size(); n += 7) { // cut short anywhere: no reads past the end
        std::vector<uint8_t> cut(b.begin(), b.begin() + n);
        nails::hide(cut, {1, 3}, "Skin_BM");
    }
    puts("test_nails passed");
}
