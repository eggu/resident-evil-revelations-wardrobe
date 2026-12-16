#include <cassert>
#include <cstdio>
#include "../src/live_rules.h"

int main() {
    // The game dropped two top levels of a 1024x512 file: its live levels are 256x128 down to 1x1.
    std::vector<std::pair<int, int>> live;
    for (int w = 256, h = 128; w >= 1; w /= 2, h = h > 1 ? h / 2 : 1)
        live.emplace_back(w, h);
    assert(live_level_of(1024, 512, live) == -1 && live_level_of(512, 256, live) == -1); // dropped
    assert(live_level_of(256, 128, live) == 0 && live_level_of(64, 32, live) == 2);
    assert(live_level_of(1, 0, live) == (int)live.size() - 1);  // 1x0 is 1x1
    assert(live_level_of(100, 50, live) == -2 && live_level_of(8, 8, {}) == -2); // fits none
    std::vector<std::pair<int, int>> game{{8, 8}, {4, 4}, {2, 2}};                // the game's maps stop at 2x2
    assert(live_level_of(1, 1, game) == -1 && live_level_of(2, 2, game) == 2);

    // A tint multiplies the endpoints; scale 1 copies; a four-colour DXT1 block stays four-colour.
    uint8_t block[8];
    write_block(block, 0xffff, 0x8410, 0x1b1b1b1b); // white, mid grey
    const float one[4] = {1, 1, 1, 1}, red[4] = {1, 0, 0, 1}, half[4] = {0.5f, 0.5f, 0.5f, 1};
    std::vector<uint8_t> out;
    scaled_level(block, 8, true, one, out);
    assert(!memcmp(out.data(), block, 8));
    scaled_level(block, 8, true, red, out);
    Palette p = palette_of(out.data(), true);
    assert(!p.three && p.colour[0][0] > 250 && p.colour[0][1] == 0 && p.colour[0][2] == 0);
    scaled_level(block, 8, true, half, out);
    p = palette_of(out.data(), true);
    assert(!p.three && p.colour[0][0] > 120 && p.colour[0][0] < 135 && p.colour[1][0] > 60 && p.colour[1][0] < 70);
    // DXT5: the colour half (bytes 8-15) is tinted, the alpha half kept.
    uint8_t five[16] = {0xff, 0x00, 1, 2, 3, 4, 5, 6};
    write_block(five + 8, 0xffff, 0x0000, 0);
    scaled_level(five, 16, false, red, out);
    assert(!memcmp(out.data(), five, 8) && palette_of(out.data() + 8, false).colour[0][1] == 0);

    LevelRows r = level_rows(0x31545844, 8, 8, 32);
    assert(r.rows == 2 && r.bytes == 16 && level_rows(0x31545844, 2, 2, 2).rows == 0 && level_rows(0x35545844, 4, 4, 16).rows == 1);
    puts("live: ok");
}
