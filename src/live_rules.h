// Pure rules of Revelations 2's live textures (live_textures.cpp), so tests/test_live.cpp runs on the host.
// The game drops top mip levels by its quality setting, so a file level goes to the live level of its size. Its TEX
// files have no colour scale and its texture objects none either: RE5 Wardrobe's colour scale (the tint multiplier) is
// put on the texels instead, as each block's endpoints times the scale (clamped at white, as RE6 Wardrobe's tint).
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <utility>
#include <vector>
#include "parts.h"

// The live level (index into `levels`, each width x height) that file level width x height is; -1 when the live
// texture has none of that size to fill (larger than its level 0: dropped by the game; smaller than its last: the
// game's own maps stop at 2x2, generated ones go on to 1x1), -2 when it fits none.
inline int live_level_of(int width, int height, const std::vector<std::pair<int, int>> &levels) {
    int w = width > 1 ? width : 1, h = height > 1 ? height : 1;
    for (size_t i = 0; i < levels.size(); i++)
        if (levels[i].first == w && levels[i].second == h)
            return (int)i;
    return !levels.empty() && (w > levels[0].first || w < levels.back().first) ? -1 : -2;
}
inline bool scale_is_one(const float scale[4]) { return scale[0] == 1 && scale[1] == 1 && scale[2] == 1; }
// One block's endpoints times rgb, its colour mode and indices kept.
inline void tint_block(uint8_t block[8], bool dxt1, const float rgb[3]) {
    Palette p = palette_of(block, dxt1);
    float a[3], b[3];
    for (int i = 0; i < 3; i++)
        a[i] = p.colour[0][i] * rgb[i], b[i] = p.colour[1][i] * rgb[i]; // to565 clamps at white
    finish_block(block, dxt1, p.three, a, b, p.bits);
}
// A level's blocks as the live texture shows them: `in` times `scale` (a copy when the scale is 1).
inline void scaled_level(const uint8_t *in, size_t size, bool dxt1, const float scale[4], std::vector<uint8_t> &out) {
    out.assign(in, in + size);
    if (scale_is_one(scale))
        return;
    size_t stride = dxt1 ? 8 : 16, at = dxt1 ? 0 : 8;
    for (size_t o = 0; o + stride <= size; o += stride)
        tint_block(out.data() + o + at, dxt1, scale);
}
// A level is copied as rows of 4x4 blocks (the locked pitch may be wider than a row); a level the file keeps short
// (the game's 2x2 and 1x1) is not copied: 0 rows.
struct LevelRows {
    size_t rows = 0, bytes = 0; // rows of blocks, bytes per row
};
inline LevelRows level_rows(uint32_t format, int width, int height, size_t have) {
    LevelRows r;
    size_t full = tex_level_size(format, width, height);
    if (!full || have < full)
        return r;
    int h = height > 1 ? height : 1;
    r.rows = (size_t)(h + 3) / 4, r.bytes = full / r.rows;
    return r;
}
