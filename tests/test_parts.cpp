// c++ -std=c++17 tests/test_parts.cpp -o build/test_parts && build/test_parts
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include "../src/parts.h"
#include "parts_vectors.h"

// The ideal: every texel of a decoded block recoloured on its own.
static void ideal_block(const uint8_t block[8], bool dxt1, const uint8_t to[3], float out[48]) {
    Palette p = palette_of(block, dxt1);
    for (int t = 0; t < 16; t++) {
        const float *c = p.colour[(p.bits >> (t * 2)) & 3];
        uint8_t in[3] = {(uint8_t)(c[0] + 0.5f), (uint8_t)(c[1] + 0.5f), (uint8_t)(c[2] + 0.5f)}, o[3];
        recolour(in, to, o);
        for (int i = 0; i < 3; i++)
            out[t * 3 + i] = o[i];
    }
}
// The two endpoints alone put through recolour(), indices kept: the simplest endpoint-only method.
static void map_block(uint8_t block[8], bool dxt1, const uint8_t to[3]) {
    Palette p = palette_of(block, dxt1);
    float a[3], b[3];
    for (int k = 0; k < 2; k++) {
        uint8_t in[3] = {(uint8_t)(p.colour[k][0] + 0.5f), (uint8_t)(p.colour[k][1] + 0.5f), (uint8_t)(p.colour[k][2] + 0.5f)}, o[3];
        recolour(in, to, o);
        for (int i = 0; i < 3; i++)
            (k ? b : a)[i] = o[i];
    }
    finish_block(block, dxt1, p.three, a, b, p.bits);
}
// The full path: decode, recolour every texel, encode again with the stocking generator's encoder.
static void full_block(uint8_t block[8], bool dxt1, const uint8_t to[3]) { recolour_edge(block, dxt1, to, 0xffff); }
struct Error {
    double sum = 0;
    float worst = 0;
    size_t n = 0;
    void add(const uint8_t block[8], bool dxt1, const float ideal[48]) {
        Palette p = palette_of(block, dxt1);
        for (int t = 0; t < 16; t++) {
            const float *c = p.colour[(p.bits >> (t * 2)) & 3];
            for (int i = 0; i < 3; i++) {
                float e = std::fabs(c[i] - ideal[t * 3 + i]);
                sum += e * e, worst = e > worst ? e : worst, n++;
            }
        }
    }
    float rms() const { return (float)std::sqrt(sum / (n ? n : 1)); }
};
// Runs the three methods over real blocks and prints their error against the ideal; returns the refit's and the full path's RMS.
static void compare(const char *name, const unsigned char *data, size_t size, bool dxt1, const uint8_t to[3], float &refitRms, float &fullRms) {
    size_t stride = dxt1 ? 8 : 16, at = dxt1 ? 0 : 8;
    Error map, refit, full;
    int three = 0;
    for (size_t i = 0; i + stride <= size; i += stride) {
        uint8_t a[8], b[8], c[8];
        memcpy(a, data + i + at, 8), memcpy(b, a, 8), memcpy(c, a, 8);
        float ideal[48];
        ideal_block(a, dxt1, to, ideal);
        three += palette_of(a, dxt1).three;
        map_block(a, dxt1, to), refit_block(b, dxt1, to), full_block(c, dxt1, to);
        map.add(a, dxt1, ideal), refit.add(b, dxt1, ideal), full.add(c, dxt1, ideal);
        // The mode and, for DXT5, the alpha half are what they were.
        assert(palette_of(b, dxt1).three == palette_of(data + i + at, dxt1).three);
    }
    printf("%s colour %d,%d,%d: %zu blocks (%d three-colour) RMS/max error  endpoint map %.2f/%.0f  refit %.2f/%.0f  full re-encode %.2f/%.0f\n", name,
           to[0], to[1], to[2], size / stride, three, map.rms(), map.worst, refit.rms(), refit.worst, full.rms(), full.worst);
    refitRms = refit.rms(), fullRms = full.rms();
}

int main() {
    {   // a part's own mean brightness shows the chosen colour as it is (a light part was washed out to pink)
        uint8_t pale[3] = {90, 140, 181}, red[3] = {173, 23, 3}, out[3];
        float light = (90 * 0.3f + 140 * 0.59f + 181 * 0.11f) / 255;
        recolour(pale, red, out, part_gain(light));
        for (int i = 0; i < 3; i++)
            assert(abs(out[i] - red[i]) <= 1);
        uint8_t dark[3] = {38, 38, 38}; // a dark part (shoes) keeps a highlight and a shade
        recolour(dark, red, out, part_gain(38 / 255.0f));
        for (int i = 0; i < 3; i++)
            assert(abs(out[i] - red[i]) <= 1);
        uint8_t shine[3] = {250, 250, 250};
        recolour(shine, red, out, part_gain(38 / 255.0f));
        assert(out[1] > 200);
        // the mean over a part's texels (mask label 1 of a two-texel strip)
        std::vector<uint8_t> rgb = {255, 255, 255, 0, 0, 0};
        LabelMask m;
        m.width = 2, m.height = 1, m.labels = {1, 2};
        assert(fabsf(part_light(rgb, 2, 1, &m, 1) - 1) < 0.01f && part_light(rgb, 2, 1, &m, 2) < 0.01f);
        assert(fabsf(part_light(rgb, 2, 1, nullptr, 0) - 0.5f) < 0.01f);
    }
    {   // a saturated colour can fit both endpoints to one 565 value: every texel keeps it (q1-- borrowed into green and blue:
        // white-cyan blocks on a red wetsuit)
        uint8_t block[8];
        float a[3] = {255, 0, 0};
        for (uint32_t bits : {0u, 0xffffffffu, 0x1b1b1b1bu}) {
            finish_block(block, true, false, a, a, bits);
            Palette p = palette_of(block, true);
            assert(!p.three);
            for (int t = 0; t < 16; t++) {
                const float *c = p.colour[(p.bits >> (t * 2)) & 3];
                assert(c[0] > 250 && c[1] < 1 && c[2] < 1);
            }
        }
        float black[3] = {0, 0, 0};
        finish_block(block, true, false, black, black, 0x1b1b1b1bu);
        Palette p = palette_of(block, true);
        for (int t = 0; t < 16; t++) {
            const float *c = p.colour[(p.bits >> (t * 2)) & 3];
            assert(c[0] < 1 && c[1] < 1 && c[2] < 1);
        }
    }
    {   // preset "(none)" after a live switch: the old colours are on, the state is unknown -> the original colours go back
        const std::string none, red = "top=on 200,30,30;", ok = "\x01";
        assert(part_paint_due(none, none, kPaintUnknown, ok));  // the bug: painted was cleared to "" = as loaded, so never
        assert(!part_paint_due(none, none, none, ok));          // a texture loaded anew is as loaded: nothing to do
        assert(!part_paint_due(none, red, kPaintUnknown, ok));  // not settled yet (asked red at the last check)
        assert(part_paint_due(red, red, none, ok) && !part_paint_due(red, red, red, ok) && !part_paint_due(red, red, none, red));
    }
    {   // feathered masks: a texel takes the recolour by its weight (0 none, 255 all); no weights is all
        uint8_t grey[48];
        memset(grey, 128, sizeof grey);
        auto first = [](const uint8_t *b) { Palette p = palette_of(b, true); return p.colour[p.bits & 3][0]; };
        const uint8_t red[3] = {200, 30, 30};
        LabelMask m;
        m.width = m.height = 4, m.labels.assign(16, 1);
        uint8_t full[8], none[8], half[8];
        dxt1_block(grey, full), dxt1_block(grey, none), dxt1_block(grey, half);
        float before = first(full);
        recolour_level(full, 4, 4, true, red, &m, 1);
        m.weights.assign(16, 0), recolour_level(none, 4, 4, true, red, &m, 1);
        m.weights.assign(16, 128), recolour_level(half, 4, 4, true, red, &m, 1);
        assert(first(full) > before + 20 && std::fabs(first(none) - before) < 4);
        assert(first(half) > before + 5 && first(half) < first(full) - 5);
    }
    // parts.ini
    std::vector<PartDef> defs = parts_parse("; comment\r\n[hair]\r\nDefault = 120,80,40\r\nTexture=pawn\\pl\\a_BM\r\ntexture = pawn\\pl\\b_BM beads.z 2\r\n"
                                            "Texture=pawn\\pl\\c_BM beads.z\n\n[ shoes ]\nTexture=pawn\\pl\\bag_BM shoes.z 1\nTexture=\nTexture=x m.z 0\n[]\n");
    assert(defs.size() == 2 && defs[0].name == "hair" && defs[1].name == "shoes");
    assert(defs[0].textures.size() == 3 && defs[0].textures[0].path == "pawn\\pl\\a_BM" && defs[0].textures[0].mask.empty());
    assert(defs[0].textures[1].mask == "beads.z" && defs[0].textures[1].label == 2 && defs[0].textures[2].label == 1);
    assert(std::fabs(defs[0].colour[0] - 120 / 255.0f) < 1e-6 && std::fabs(defs[0].colour[2] - 40 / 255.0f) < 1e-6);
    assert(defs[1].textures.size() == 1 && defs[1].colour[0] == 0.5f); // an empty line and a label of 0 are dropped
    // Groups: a section without textures that members name; one nobody names is dropped.
    {
        std::vector<PartDef> g = parts_parse("[outfit]\nDefault=80,80,80\n[top]\nGroup=outfit\nTexture=t a.z 3\n[lonely]\nDefault=1,2,3\n[shoes]\nTexture=t a.z 1\n");
        assert(g.size() == 4 && g[1].group == "outfit" && g[3].group.empty());
        std::vector<PartDef> shown = parts_shown(g);
        assert(shown.size() == 3 && shown[0].name == "outfit" && shown[0].textures.empty() && shown[1].name == "top" && shown[2].name == "shoes");
    }
    bool on;
    float rgb[3];
    assert(part_state_parse("on 40,80,200", on, rgb) && on && rgb[2] == 200 / 255.0f);
    assert(part_state_parse("off 1,2,3", on, rgb) && !on && rgb[0] == 1 / 255.0f);
    assert(!part_state_parse("40,80,200", on, rgb) && !part_state_parse("on", on, rgb) && !part_state_parse("maybe 1,2,3", on, rgb));
    const float blue[3] = {40 / 255.0f, 80 / 255.0f, 200 / 255.0f};
    assert(part_state_format(true, blue) == "on 40,80,200" && part_state_format(false, blue) == "off 40,80,200");
    assert(parts_section("sheva", "Clubbin") == "Parts sheva/Clubbin");
    float opacity = 0;
    assert(part_state_parse("on 40,80,200", on, rgb, &opacity) && opacity == 1); // an old state: full opacity
    assert(part_state_parse("on 40,80,200 35", on, rgb, &opacity) && opacity == 0.35f && on);
    assert(!part_state_parse("on 40,80,200 101", on, rgb) && !part_state_parse("on 1,2,3 5x", on, rgb) && !part_state_parse("on 1,2,3 5 6", on, rgb));
    assert(part_state_format(true, blue, 1) == "on 40,80,200" && part_state_format(true, blue, 0.35f) == "on 40,80,200 35");
    // a row saved with a gloss (0.71-0.75, since removed) still reads, the gloss dropped
    assert(part_state_parse("on 40,80,200 82 g300", on, rgb, &opacity) && on && opacity == 0.82f && rgb[2] == 200 / 255.0f);
    assert(part_state_parse("off 40,80,200 g169", on, rgb, &opacity) && !on && opacity == 1);
    {
        uint8_t in[3] = {90, 140, 30}, to[3] = {200, 20, 20}, out[3], full[3];
        recolour_mix(in, to, 0, out);
        assert(!memcmp(in, out, 3));
        recolour_mix(in, to, 1, out), recolour(in, to, full);
        assert(!memcmp(out, full, 3));
        recolour_mix(in, to, 0.5f, out);
        for (int i = 0; i < 3; i++)
            assert(abs(out[i] - (in[i] + full[i]) / 2) <= 1);
    }

    // The target texel for a colour scale: divided by the scale, clamped at 255; a zero channel (DXT1 files have alpha 0) is left alone.
    const float scale[4] = {0.5f, 1, 0.25f, 0};
    uint8_t to[3];
    part_target(blue, scale, to);
    assert(to[0] == 26 && to[1] == 26 && to[2] == 255); // 80,80,800 is too bright: the hue stays at 255 top
    const float dark[3] = {10 / 255.0f, 20 / 255.0f, 30 / 255.0f};
    part_target(dark, scale, to);
    assert(to[0] == 20 && to[1] == 20 && to[2] == 120);

    // Mask sampling by UV: a mask 100 wide with its first 37 columns labelled covers the same share of a 512- and a 1024-wide level.
    LabelMask mask;
    mask.width = 100, mask.height = 10, mask.labels.assign(1000, 0);
    for (int y = 0; y < 10; y++)
        for (int x = 0; x < 37; x++)
            mask.labels[y * 100 + x] = 1;
    for (int w : {512, 1024}) {
        int covered = 0, full = 0, edge = 0;
        uint16_t bits;
        for (int bx = 0; bx < w / 4; bx++) {
            int n = block_cover(mask, 1, bx, 0, w, 8, bits);
            covered += n, full += n == 16, edge += n && n < 16;
        }
        assert(std::fabs(covered / 16.0f * 4 / w - 0.37f) < 1.0f / w * 2); // within a texel of 37 %
        assert(edge == 1 && full * 4 == (int)(0.37f * w) / 4 * 4);      // one block straddles the edge
        assert(block_cover(mask, 2, 0, 0, w, 8, bits) == 0 && block_cover(mask, 1, w / 4 - 1, 0, w, 8, bits) == 0);
    }
    assert(mask.at(0, 0, 4, 4) == 1 && mask.at(1, 0, 4, 4) == 0 && mask.at(3, 3, 4, 4) == 0); // a 4x4 level samples columns 12, 37, 62, 87

    // Endpoint refit against the full path, on real blocks, for a bright, a dark and a mid colour.
    const uint8_t colours[3][3] = {{40, 80, 200}, {20, 20, 22}, {150, 15, 25}};
    for (const uint8_t *c : colours) {
        float refit, full;
        compare("09bag_BM DXT1", kBagBlocks, sizeof kBagBlocks, true, c, refit, full);
        assert(refit < full + 1.5f && refit < 8);
        compare("32Fhair_BM DXT5", kHairBlocks, sizeof kHairBlocks, false, c, refit, full);
        assert(refit < full + 1.5f && refit < 8);
    }
    // Decoding three-colour blocks, index flips: a block whose fit swaps the endpoints decodes to the same order of texels.
    {
        uint8_t block[8] = {0x00, 0x00, 0xff, 0xff, 0x1b, 0xe4, 0x1b, 0xe4}; // c0 black < c1 white: three colours + transparent
        Palette p = palette_of(block, true);
        assert(p.three && p.colour[2][0] == 127.5f && p.colour[3][0] == 0);
        const float a[3] = {200, 200, 200}, b[3] = {10, 10, 10};
        finish_block(block, true, true, a, b, p.bits); // asks for c0 > c1: must swap and trade indices 0 and 1
        Palette q = palette_of(block, true);
        assert(q.three && q.c0 < q.c1);
        for (int t = 0; t < 16; t++) {
            int was = (p.bits >> (t * 2)) & 3, now = (q.bits >> (t * 2)) & 3;
            assert(was < 2 ? now == 1 - was : now == was);
        }
        uint8_t four[8] = {0xff, 0xff, 0x00, 0x00, 0x1b, 0xe4, 0x1b, 0xe4};
        p = palette_of(four, true);
        finish_block(four, true, false, b, a, p.bits);
        q = palette_of(four, true);
        assert(!q.three && q.c0 > q.c1 && q.bits == (p.bits ^ 0x55555555u));
        const float same[3] = {100, 100, 100};
        finish_block(four, true, false, same, same, 0);
        assert(!palette_of(four, true).three); // equal endpoints nudged apart: still four colours, no transparent texel
        uint8_t dxt5[16] = {200, 10, 0, 0, 0, 0, 0, 0, 0x00, 0x00, 0xff, 0xff, 0x1b, 0xe4, 0x1b, 0xe4};
        finish_block(dxt5 + 8, false, false, b, a, 0x1be41be4u);
        assert(palette_of(dxt5 + 8, false).c0 == to565(b)); // DXT5: any order
    }
    // DXT5: the alpha half of every block is untouched by a whole-texture recolour and by an edge recolour.
    {
        std::vector<uint8_t> hair(kHairBlocks, kHairBlocks + sizeof kHairBlocks);
        int w = 64, h = 16; // 256 blocks
        recolour_level(hair.data(), w, h, false, colours[0], nullptr, 1);
        LabelMask half;
        half.width = 2, half.height = 1, half.labels = {1, 0};
        std::vector<uint8_t> edged(kHairBlocks, kHairBlocks + sizeof kHairBlocks);
        LabelMask odd;
        odd.width = 100, odd.height = 1, odd.labels.assign(100, 0);
        for (int x = 0; x < 37; x++)
            odd.labels[x] = 1;
        recolour_level(edged.data(), w, h, false, colours[0], &odd, 1);
        bool changedLeft = false, changedRight = false;
        for (size_t i = 0; i < hair.size(); i += 16) {
            assert(!memcmp(&hair[i], kHairBlocks + i, 8) && !memcmp(&edged[i], kHairBlocks + i, 8));
            int bx = (int)(i / 16 % 16);
            if (bx < 5)
                changedLeft = changedLeft || memcmp(&edged[i + 8], kHairBlocks + i + 8, 8);
            else if (bx > 6)
                changedRight = changedRight || memcmp(&edged[i + 8], kHairBlocks + i + 8, 8);
        }
        assert(changedLeft && !changedRight); // 37 % of 64 texels = 23.7: blocks 0-4 whole, block 5 the edge, 6- outside
    }
    // A whole TEX file: a small DXT1 texture with two mip levels, recoloured through a mask at another size.
    {
        std::vector<uint8_t> rgb(8 * 8 * 3, 0), level0, tex;
        for (int y = 0; y < 8; y++)
            for (int x = 0; x < 8; x++)
                rgb[(y * 8 + x) * 3] = rgb[(y * 8 + x) * 3 + 1] = rgb[(y * 8 + x) * 3 + 2] = (uint8_t)(x < 4 ? 40 : 120);
        dxt1_level(rgb, 8, 8, level0);
        const float one[4] = {1, 1, 1, 0};
        tex = tex_dxt1(8, 8, 0x22, one, level0, half_size(rgb, 8, 8));
        TexInfo t;
        assert(tex_parse(tex.data(), tex.size(), t) && t.mips == 4);
        LabelMask left;
        left.width = 2, left.height = 1, left.labels = {1, 0};
        std::vector<uint8_t> before = tex;
        assert(recolour_tex(tex, t, colours[0], &left, 1));
        std::vector<uint8_t> out, was;
        decode_level(tex.data() + t.offsets[0], 8, 8, true, out);
        decode_level(before.data() + t.offsets[0], 8, 8, true, was);
        uint8_t want[3];
        recolour(&rgb[0], colours[0], want);
        assert(std::abs(out[0] - want[0]) <= 8 && std::abs(out[2] - want[2]) <= 8 && !memcmp(&out[7 * 3], &was[7 * 3], 3)); // right half as it was
        decode_level(tex.data() + t.offsets[1], 4, 4, true, out);
        assert(out[2] > out[0] && out[3 * 3 + 2] == out[3 * 3]); // the 4x4 level: left half blue-ish, right half grey
        assert(memcmp(tex.data(), before.data(), 16 + 4 * 4) == 0); // the header is untouched (TEX 0x9d: 16 bytes and the offsets)
        t.format = 21;
        assert(!recolour_tex(tex, t, colours[0], nullptr, 1));
    }
    // Opacity on DXT5: alpha halves stay; at 1 the result is the plain recolour's.
    {
        std::vector<uint8_t> half(kHairBlocks, kHairBlocks + sizeof kHairBlocks), full(half), plain(half);
        recolour_level(half.data(), 64, 16, false, colours[0], nullptr, 1, 0.5f);
        recolour_level(full.data(), 64, 16, false, colours[0], nullptr, 1, 1);
        recolour_level(plain.data(), 64, 16, false, colours[0], nullptr, 1);
        assert(full == plain && half != plain);
        for (size_t i = 0; i < half.size(); i += 16)
            assert(!memcmp(&half[i], kHairBlocks + i, 8));
    }
    // the nail colour under a body stocking's covered hands: left off; bare hands, or another part: painted
    assert(part_under_glove("nails", true) && !part_under_glove("nails", false));
    assert(!part_under_glove("lips", true) && !part_under_glove("skin", true));
    {   // nails: left under a glove painted over them; Excella's own nail mesh takes the gloves' colour, whole
        bool on = true; float rgb[3] = {0.5f, 0.5f, 0.5f}, op = 0.4f;
        part_as_drawn("nails", true, nullptr, on, rgb, op), assert(!on);
        const uint8_t glove[3] = {255, 0, 51};
        on = false, part_as_drawn("nails", false, glove, on, rgb, op), assert(on && op == 1 && rgb[0] == 1 && rgb[1] == 0 && rgb[2] == 0.2f);
        on = true, rgb[0] = 0.3f, op = 0.5f, part_as_drawn("top", false, glove, on, rgb, op), assert(on && rgb[0] == 0.3f && op == 0.5f);
        on = false, part_as_drawn("nails", false, nullptr, on, rgb, op), assert(!on);
    }
    puts("test_parts passed");
    return 0;
}
