// Tint "repaint": a map's own texels take the chosen colour, for colours a multiplier cannot reach (a mod's knit drawn at
// 8/255 stays near black at 4x). The texel at the map's median brightness shows the colour; brighter and darker ones
// keep their difference, compressed (kPaintDetail), so the weave or folds stay. The result is stored as shown (the
// colour scale becomes 1 and the panel's brightness multiplies it), mixed by opacity with the map as it showed.
// Blocks are refitted as Parts does (refit_block_map): indices and alpha stay. Pure, for tests/test_tints.cpp.
#pragma once
#include <cmath>
#include "parts.h"

static const float kPaintDetail = 0.35f; // exponent on brightness / median: 0 flat colour, 1 the map's full contrast

inline float paint_light(const uint8_t c[3]) { return c[0] * 0.3f + c[1] * 0.59f + c[2] * 0.11f; }
// The median brightness of a DXT level's texels (0..255, at least 1).
inline float paint_median(const uint8_t *blocks, int width, int height, bool dxt1) {
    int w = width > 0 ? width : 1, h = height > 0 ? height : 1, bw = (w + 3) / 4, bh = (h + 3) / 4;
    size_t stride = dxt1 ? 8 : 16, at = dxt1 ? 0 : 8, histogram[256] = {}, total = 0;
    for (int b = 0; b < bw * bh; b++) {
        Palette p = palette_of(blocks + b * stride + at, dxt1);
        for (int t = 0; t < 16; t++) {
            const float *c = p.colour[(p.bits >> (t * 2)) & 3];
            float l = c[0] * 0.3f + c[1] * 0.59f + c[2] * 0.11f;
            histogram[l > 255 ? 255 : (int)l]++, total++;
        }
    }
    size_t seen = 0;
    for (int i = 0; i < 256; i++)
        if ((seen += histogram[i]) * 2 >= total)
            return i > 0 ? (float)i : 1;
    return 1;
}
// The map's own colour as shown (per-channel median of the top level times its scale, 0..1): what the panel shows for a
// texture not repainted, so choosing any colour, white included, is a change. False for a format other than DXT1/DXT5.
inline bool paint_own_colour(const std::vector<uint8_t> &file, const TexInfo &t, float out[3]) {
    bool dxt1 = t.format == 0x31545844;
    if ((!dxt1 && t.format != 0x35545844) || t.mips < 1)
        return false;
    int w = std::max(t.width, 1), h = std::max(t.height, 1), blocks = ((w + 3) / 4) * ((h + 3) / 4);
    size_t histogram[3][256] = {}, total = 0;
    for (int b = 0; b < blocks; b++) {
        Palette p = palette_of(file.data() + t.offsets[0] + b * (dxt1 ? 8 : 16) + (dxt1 ? 0 : 8), dxt1);
        for (int k = 0; k < 16; k++, total++)
            for (int i = 0; i < 3; i++)
                histogram[i][(int)(p.colour[(p.bits >> (k * 2)) & 3][i] + 0.5f) & 255]++;
    }
    for (int i = 0; i < 3; i++) {
        size_t seen = 0;
        int v = 0;
        while (v < 255 && (seen += histogram[i][v]) * 2 < total)
            v++;
        out[i] = std::fmin(v * t.scale[i] / 255, 1);
    }
    return true;
}
// One texel: stored `in` shown at `scale`, repainted towards `colour` (0..1), mixed by `opacity`; out is stored at scale 1.
inline void paint_texel(const uint8_t in[3], const float colour[3], float median, const float scale[3], float opacity, uint8_t out[3]) {
    float shade = std::pow(std::fmax(paint_light(in), 0.5f) / median, kPaintDetail);
    for (int i = 0; i < 3; i++) {
        float was = std::fmin(in[i] * scale[i], 255), now = std::fmin(colour[i] * 255 * shade, 255);
        float v = was + (now - was) * opacity;
        out[i] = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v + 0.5f);
    }
}
// Repaints every level of a parsed TEX in place; false for a format other than DXT1 or DXT5.
inline bool paint_tex(std::vector<uint8_t> &file, const TexInfo &t, const float colour[3], float opacity) {
    bool dxt1 = t.format == 0x31545844;
    if ((!dxt1 && t.format != 0x35545844) || t.mips < 1)
        return false;
    float median = paint_median(file.data() + t.offsets[0], t.width, t.height, dxt1);
    auto map = [&](const uint8_t in[3], uint8_t out[3]) { paint_texel(in, colour, median, t.scale, opacity, out); };
    for (int level = 0; level < t.mips; level++) {
        int w = std::max(t.width >> level, 1), h = std::max(t.height >> level, 1), blocks = ((w + 3) / 4) * ((h + 3) / 4);
        for (int b = 0; b < blocks; b++)
            refit_block_map(file.data() + t.offsets[level] + b * (dxt1 ? 8 : 16) + (dxt1 ? 0 : 8), dxt1, map);
    }
    return true;
}
