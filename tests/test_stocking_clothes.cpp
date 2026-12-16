// c++ -std=c++17 tests/test_stocking_clothes.cpp -o build/test_stocking_clothes && build/test_stocking_clothes
// A mod's own clothes on the original's skin texture keep the stocking off; its retoned skin and the original's body
// paint it left out do not. Colours from a Tribal mod (skin.cpp host check: its gold rim and the original's skin).
#include <cassert>
#include <cstdio>
#include "../src/stocking_clothes.h"
#include "../src/stocking_merge.h"

int main() {
    const int w = 32, h = 16;
    std::vector<uint8_t> data(w * h * 3), mod(w * h * 3), where(w * h, 255);
    auto put = [](std::vector<uint8_t> &img, int x, int y, int r, int g, int b) {
        uint8_t *p = &img[((size_t)y * w + x) * 3];
        p[0] = (uint8_t)r, p[1] = (uint8_t)g, p[2] = (uint8_t)b;
    };
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            put(data, x, y, 112, 70, 56); // the original's skin
            put(mod, x, y, 124, 80, 62);  // the mod's: a little lighter
        }
    for (int y = 4; y < 8; y++)
        for (int x = 4; x < 8; x++)
            put(data, x, y, 230, 225, 220); // the original's white body paint, which the mod leaves out (skin there)
    for (int y = 10; y < 14; y++)
        for (int x = 20; x < 24; x++)
            put(mod, x, y, 214, 170, 40); // the mod's gold rim where the original has skin
    std::vector<uint8_t> keep = stocking_clothes::keep_off_clothes(Rgb{data.data(), w, h}, Rgb{mod.data(), w, h}, where, w, h);
    assert(keep.size() == (size_t)w * h);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            bool gold = x >= 20 && x < 24 && y >= 10 && y < 14, inner = x >= 21 && x < 23 && y >= 11 && y < 13;
            if (inner)
                assert(keep[y * w + x] == 0); // bilinear sampling softens the rim's edge texels only
            if (!gold && (x < 19 || x > 24 || y < 9 || y > 14))
                assert(keep[y * w + x] == 255); // the skin and the paint's place keep the stocking
        }
    // not covered by the stocking: nothing to keep off; the same skin: no mask at all
    std::vector<uint8_t> none(w * h, 0);
    assert(stocking_clothes::keep_off_clothes(Rgb{data.data(), w, h}, Rgb{mod.data(), w, h}, none, w, h).empty());
    assert(stocking_clothes::keep_off_clothes(Rgb{data.data(), w, h}, Rgb{data.data(), w, h}, where, w, h).empty());
    // a texture of another size is sampled at the same place (Warrior's skin is half the original's)
    std::vector<uint8_t> half((w / 2) * (h / 2) * 3);
    for (size_t i = 0; i < half.size(); i += 3)
        half[i] = 124, half[i + 1] = 80, half[i + 2] = 62;
    std::vector<uint8_t> plain(w * h * 3);
    for (size_t i = 0; i < plain.size(); i += 3)
        plain[i] = 124, plain[i + 1] = 80, plain[i + 2] = 62;
    assert(stocking_clothes::keep_off_clothes(Rgb{plain.data(), w, h}, Rgb{half.data(), w / 2, h / 2}, where, w, h).empty());
    // why a mod gets no body or feet stocking
    assert(!*skin_off_reason(false, false, false, false) && !*skin_off_reason(true, true, true, true));
    assert(std::string(skin_off_reason(true, false, false, false)).find("body differs") != std::string::npos);
    assert(std::string(skin_off_reason(true, false, true, true)).find("feet differ") != std::string::npos);
    assert(std::string(skin_off_reason(true, true, false, false)).find("could not be read") != std::string::npos);
    puts("test_stocking_clothes passed");
}
