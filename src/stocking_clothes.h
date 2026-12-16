// A mod's own clothes on a skin texture the costume's stocking data was made from the original of. The data keeps the
// stocking off the original's clothes (part labels, baked into coord.z's mask); a mod with the original's mesh may
// paint its clothes larger or elsewhere (a Tribal mod: its top's gold rim, its belt's ends and its sandals' straps
// reach past the original's). Such texels are where the variant's skin differs from the data's and is no skin colour:
// a mod that only retones the skin or drops the original's body paint keeps the stocking there. Pure code:
// tests/test_stocking_clothes.cpp.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>
#include "stockings.h"

namespace stocking_clothes {
static const float kDiff = 31;          // 0..255: the variant's texel differs from the data's by more (any channel)
static const float kChroma = 0.035f;    // and its r/(r+g+b) or g/(r+g+b) is this far from the skin's median
static const float kDark = 0.45f, kBright = 1.7f; // or its lightness is under/over these times the skin's median
inline void chroma(const float c[3], float &r, float &g, float &light) {
    float sum = c[0] + c[1] + c[2] + 0.01f;
    r = c[0] / sum, g = c[1] / sum, light = sum / 3;
}
// 255 where the stocking may go, 0 on the variant's own clothes, for the maps' width x height texels covered by `where`
// (coord.z's mask); empty when there are none (the variant is the original, or only retoned).
inline std::vector<uint8_t> keep_off_clothes(const Rgb &data, const Rgb &variant, const std::vector<uint8_t> &where, int width, int height) {
    if ((size_t)width * height != where.size())
        return {};
    // the variant's skin colour: medians over the covered texels (a sample of them)
    std::vector<float> rs, gs, ls;
    for (size_t i = 0, step = std::max<size_t>(1, where.size() / 4096); i < where.size(); i += step)
        if (where[i]) {
            float c[3], r, g, l;
            variant.sample(((float)(i % width) + 0.5f) / width, ((float)(i / width) + 0.5f) / height, c);
            chroma(c, r, g, l), rs.push_back(r), gs.push_back(g), ls.push_back(l);
        }
    if (rs.size() < 16)
        return {};
    auto median = [](std::vector<float> &v) { std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end()); return v[v.size() / 2]; };
    float skinR = median(rs), skinG = median(gs), skinL = median(ls);
    std::vector<uint8_t> keep;
    for (int y = 0; y < height; y++)
        for (int x = 0; x < width; x++) {
            size_t i = (size_t)y * width + x;
            if (!where[i])
                continue;
            float u = (x + 0.5f) / width, v = (y + 0.5f) / height, a[3], b[3], r, g, l;
            data.sample(u, v, a), variant.sample(u, v, b);
            if (std::max({std::fabs(a[0] - b[0]), std::fabs(a[1] - b[1]), std::fabs(a[2] - b[2])}) <= kDiff)
                continue;
            chroma(b, r, g, l);
            if (std::fabs(r - skinR) <= kChroma && std::fabs(g - skinG) <= kChroma && l >= kDark * skinL && l <= kBright * skinL)
                continue;
            if (keep.empty())
                keep.assign(where.size(), 255);
            keep[i] = 0;
        }
    return keep;
}
} // namespace stocking_clothes
