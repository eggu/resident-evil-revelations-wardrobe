// Pure part-recolour logic (no Windows calls) so tests/test_parts.cpp and tools/parts_host.cpp run on the host.
// A part is one colour over a group of textures, each whole or through a label mask that is sampled by UV, so one set
// of data serves the vanilla, HD and mod sizes of a texture. The colour goes onto the DXT blocks themselves: a block's
// two endpoints are fitted again to its recoloured palette with the indices kept (that is the detail), and a block on
// a mask edge is decoded, recoloured texel by texel and encoded again. Each mip level is done from its own blocks.
#pragma once
#include "stockings_io.h"
#include <memory>
#include <cctype>
#include <string>
#include <vector>
#include "arc.h"
#include "stockings.h"

// ---- parts.ini ----
// [part name]
// Default=r,g,b                                  the colour the panel starts with (0..255)
// Texture=<game path> [<mask file> [<label>]]    one line per texture; no mask: the whole texture; a mask: the texels
//                                                of that label (1 when not given); the mask is a file in the _parts folder
// Group=<part name>                              a member of a group: a section with no Texture lines that sets all its
//                                                members at once; a member's own saved state wins over the group's
struct PartTexture {
    std::string path, mask;
    int label = 1;
};
struct PartDef {
    std::string name;
    std::vector<PartTexture> textures;
    float colour[3] = {0.5f, 0.5f, 0.5f};
    std::string group; // the group this part belongs to, or empty
};
// The nail colour part leaves a texture whose hands a body stocking covers (Sheva's nails are painted on her hand
// texture: over the glove they showed through it); it paints again once they are bare.
inline bool part_under_glove(const std::string &part, bool handsCovered) { return handsCovered && part == "nails"; }
// A part as drawn: nails painted on a covered hand's texture are left (the glove is over them); nails of their own
// (Excella's mesh, on another texture) take the gloves' colour, whole, while gloves are on (`glove`: their rgb, else null).
inline void part_as_drawn(const std::string &part, bool handsCovered, const uint8_t *glove, bool &on, float rgb[3], float &opacity) {
    if (part_under_glove(part, handsCovered))
        on = false;
    else if (glove && part == "nails") {
        on = true, opacity = 1;
        for (int i = 0; i < 3; i++)
            rgb[i] = glove[i] / 255.0f;
    }
}
// The parts the panel shows: those with textures, and the groups at least one of them names (in file order).
inline std::vector<PartDef> parts_shown(const std::vector<PartDef> &defs) {
    std::vector<PartDef> out;
    for (const PartDef &d : defs) {
        bool named = false;
        for (const PartDef &m : defs)
            named = named || (!m.textures.empty() && m.group == d.name);
        if (!d.textures.empty() || named)
            out.push_back(d);
    }
    return out;
}
inline std::string trim(const std::string &s) {
    size_t a = 0, b = s.size();
    while (a < b && isspace((unsigned char)s[a]))
        a++;
    while (b > a && isspace((unsigned char)s[b - 1]))
        b--;
    return s.substr(a, b - a);
}
inline std::vector<std::string> split_words(const std::string &s) {
    std::vector<std::string> out;
    size_t i = 0;
    while (i < s.size()) {
        while (i < s.size() && isspace((unsigned char)s[i]))
            i++;
        size_t start = i;
        while (i < s.size() && !isspace((unsigned char)s[i]))
            i++;
        if (i > start)
            out.push_back(s.substr(start, i - start));
    }
    return out;
}
// "r,g,b" (0..255) as a colour 0..1; false for anything else.
inline bool parse_rgb255(const char *text, float rgb[3]) {
    int r, g, b;
    char tail;
    if (sscanf(text, "%d,%d,%d%c", &r, &g, &b, &tail) != 3)
        return false;
    int v[3] = {r, g, b};
    for (int i = 0; i < 3; i++)
        rgb[i] = (v[i] < 0 ? 0 : v[i] > 255 ? 255 : v[i]) / 255.0f;
    return true;
}
inline std::string format_rgb255(const float rgb[3]) {
    char text[32];
    snprintf(text, sizeof text, "%d,%d,%d", (int)(rgb[0] * 255 + 0.5f), (int)(rgb[1] * 255 + 0.5f), (int)(rgb[2] * 255 + 0.5f));
    return text;
}
inline std::vector<PartDef> parts_parse(const std::string &text) {
    std::vector<PartDef> out;
    for (size_t pos = 0; pos < text.size();) {
        size_t end = text.find('\n', pos);
        end = end == std::string::npos ? text.size() : end;
        std::string line = trim(text.substr(pos, end - pos));
        pos = end + 1;
        if (line.empty() || line[0] == ';' || line[0] == '#')
            continue;
        if (line[0] == '[') {
            size_t close = line.find(']');
            PartDef p;
            p.name = trim(line.substr(1, close == std::string::npos ? std::string::npos : close - 1));
            if (!p.name.empty())
                out.push_back(p);
            continue;
        }
        size_t eq = line.find('=');
        if (out.empty() || eq == std::string::npos)
            continue;
        std::string key = trim(line.substr(0, eq)), value = trim(line.substr(eq + 1));
        for (char &c : key)
            c = (char)tolower((unsigned char)c);
        if (key == "texture") {
            std::vector<std::string> words = split_words(value);
            if (words.empty())
                continue;
            PartTexture t;
            t.path = words[0];
            if (words.size() > 1)
                t.mask = words[1];
            if (words.size() > 2)
                t.label = atoi(words[2].c_str());
            if (!t.mask.empty() && (t.label < 1 || t.label > 255))
                continue;
            out.back().textures.push_back(t);
        } else if (key == "default")
            parse_rgb255(value.c_str(), out.back().colour);
        else if (key == "group")
            out.back().group = value;
    }
    return out;
}

// ---- Painting a texture: when its wish has settled (the same at two checks) and is neither on it nor failed ----
// Keys: the parts on with their colours, empty for the texture as loaded (the costume's original colours). After a
// live variant switch or a figure reload nobody knows what a texture shows: kPaintUnknown, so the next settled wish is
// painted, the empty one too. (Clearing it to empty read as "as loaded", and preset "(none)" kept the old colours.)
static const char *const kPaintUnknown = "\x02";
inline bool part_paint_due(const std::string &want, const std::string &asked, const std::string &painted, const std::string &failed) {
    return want == asked && want != painted && want != failed;
}

// ---- The panel's state in RE5.Wardrobe.ini: [Parts <character>/<costume>] <part name> = on|off r,g,b [opacity%] ----
// Opacity 0..100 mixes the texture as loaded (0) with the recoloured one (100); written only below 100, so a state at
// full opacity reads in older versions too.
inline std::string parts_section(const std::string &character, const std::string &costume) { return "Parts " + character + "/" + costume; }
inline bool part_state_parse(const char *text, bool &on, float rgb[3], float *opacity = nullptr) {
    std::vector<std::string> words = split_words(text);
    if (words.size() > 2 && words.back()[0] == 'g') // a gloss 0.71-0.75 saved (g<percent>, since removed): read past it
        words.pop_back();
    if (words.size() < 2 || words.size() > 3 || (words[0] != "on" && words[0] != "off") || !parse_rgb255(words[1].c_str(), rgb))
        return false;
    int percent = 100;
    char tail;
    if (words.size() == 3 && (sscanf(words[2].c_str(), "%d%c", &percent, &tail) != 1 || percent < 0 || percent > 100))
        return false;
    on = words[0] == "on";
    if (opacity)
        *opacity = percent / 100.0f;
    return true;
}
inline std::string part_state_format(bool on, const float rgb[3], float opacity = 1) {
    int percent = (int)(opacity * 100 + 0.5f);
    return std::string(on ? "on " : "off ") + format_rgb255(rgb) + (percent < 100 ? " " + std::to_string(percent < 0 ? 0 : percent) : "");
}

// ---- Label masks ----
// A map of labels at its own size; a texel of a level of any size takes the label at the same place (nearest).
// `weights` (same size, may be empty: all 255) feathers a part's edge: how much of the recolour a texel takes.
struct LabelMask {
    std::vector<uint8_t> labels, weights;
    int width = 0, height = 0;
    size_t index(int x, int y, int w, int h) const {
        int mx = (int)((x + 0.5f) / w * width), my = (int)((y + 0.5f) / h * height);
        mx = mx < 0 ? 0 : mx >= width ? width - 1 : mx, my = my < 0 ? 0 : my >= height ? height - 1 : my;
        return (size_t)my * width + mx;
    }
    int at(int x, int y, int w, int h) const { return labels[index(x, y, w, h)]; }
    int weight(int x, int y, int w, int h) const { return weights.empty() ? 255 : weights[index(x, y, w, h)]; }
};
// UV regions after jill::split_uv. The center bottom panel narrows
// between the two top panels. Label whole DXT blocks on the largest mip.
inline LabelMask bikini_mask() {
    LabelMask m;
    m.width = m.height = 256;
    m.labels.resize(256*256);
    constexpr int left[] = {88,88,92,108,124,136,148,156,160,164,168,168,168};
    constexpr int right[] = {304,304,296,280,264,252,240,232,228,224,220,220,220};
    for (int y=512; y<1024; y+=4)
        for (int x=0; x<512; x+=4) {
            int row = (y-512)/16;
            bool bottom = y < 720 ? (x>=left[row] && x<right[row]) || x>=308+std::min(row,6)*12
                                  : y < 896 && x>=256;
            m.labels[(y/4)*256+x/4] = bottom ? 2 : 1;
        }
    return m;
}
// The Bikini's gear labels (tools/rerev_bikini_mask.py) under `top`'s swimsuit quadrant; false (top kept) without the file.
inline bool bikini_gear_mask(const std::string &file, LabelMask &top) {
    LabelMask gear;
    uint32_t head[3];
    if (!stocking_gen::read_packed(file, 3, head, gear.labels) || !head[1] || !head[2] || gear.labels.size() != (size_t)head[1] * head[2])
        return false;
    gear.width = (int)head[1], gear.height = (int)head[2];
    for (int y = gear.height / 2; y < gear.height; y++)
        for (int x = 0; x < gear.width / 2; x++)
            gear.labels[(size_t)y * gear.width + x] = top.labels[(size_t)(y * top.height / gear.height) * top.width + x * top.width / gear.width];
    top = std::move(gear);
    return true;
}
// An immutable mask and colour handed to the stocking worker.
struct SkinPaint {
    std::shared_ptr<const LabelMask> mask;
    int label;
    float rgb[3], opacity;
};
// Which texels of block (bx, by) of a w x h level carry `label`: a bit per texel (row-major), and how many. `share`
// (when given) gets each texel's weight 0..1 (0 outside the label); `soft` is set when one inside is under 1.
inline int block_cover(const LabelMask &m, int label, int bx, int by, int w, int h, uint16_t &bits, float *share = nullptr, bool *soft = nullptr) {
    bits = 0;
    int n = 0;
    if (soft)
        *soft = false;
    for (int p = 0; p < 16; p++) {
        int x = bx * 4 + p % 4, y = by * 4 + p / 4;
        x = x < w ? x : w - 1, y = y < h ? y : h - 1;
        bool in = m.at(x, y, w, h) == label;
        int k = in ? m.weight(x, y, w, h) : 0;
        if (in)
            bits |= (uint16_t)(1 << p), n++;
        if (share)
            share[p] = k / 255.0f;
        if (soft && in && k < 255)
            *soft = true;
    }
    return n;
}

// recolour() mixed with the texel as loaded by `opacity` (0: as loaded, 1: recoloured).
inline void recolour_mix(const uint8_t in[3], const uint8_t to[3], float opacity, uint8_t out[3], float gain = 1) {
    recolour(in, to, out, gain);
    for (int i = 0; i < 3; i++)
        out[i] = (uint8_t)(in[i] + (out[i] - in[i]) * opacity + 0.5f);
}

// ---- DXT colour blocks ----
// A texel's colour is the palette entry its 2-bit index names. A DXT1 block with c0 <= c1 has three colours and a
// transparent fourth; the colour block of DXT5 (at +8 of its 16 bytes) always has four.
struct Palette {
    float colour[4][3];
    bool three = false;
    uint16_t c0 = 0, c1 = 0;
    uint32_t bits = 0;
};
inline Palette palette_of(const uint8_t block[8], bool dxt1) {
    Palette p;
    p.c0 = (uint16_t)(block[0] | (block[1] << 8)), p.c1 = (uint16_t)(block[2] | (block[3] << 8));
    memcpy(&p.bits, block + 4, 4);
    p.three = dxt1 && p.c0 <= p.c1;
    from565(p.c0, p.colour[0]), from565(p.c1, p.colour[1]);
    for (int i = 0; i < 3; i++) {
        if (p.three)
            p.colour[2][i] = (p.colour[0][i] + p.colour[1][i]) / 2, p.colour[3][i] = 0;
        else
            p.colour[2][i] = (2 * p.colour[0][i] + p.colour[1][i]) / 3, p.colour[3][i] = (p.colour[0][i] + 2 * p.colour[1][i]) / 3;
    }
    return p;
}
inline void write_block(uint8_t block[8], uint16_t c0, uint16_t c1, uint32_t bits) {
    block[0] = (uint8_t)c0, block[1] = (uint8_t)(c0 >> 8), block[2] = (uint8_t)c1, block[3] = (uint8_t)(c1 >> 8);
    memcpy(block + 4, &bits, 4);
}
// Decodes blocks of a w x h level to RGB (a transparent texel is black).
inline void decode_level(const uint8_t *blocks, int width, int height, bool dxt1, std::vector<uint8_t> &rgb) {
    int w = width > 0 ? width : 1, h = height > 0 ? height : 1, bw = (w + 3) / 4;
    size_t stride = dxt1 ? 8 : 16, at = dxt1 ? 0 : 8;
    rgb.assign((size_t)w * h * 3, 0);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            Palette p = palette_of(blocks + ((size_t)(y / 4) * bw + x / 4) * stride + at, dxt1);
            const float *c = p.colour[(p.bits >> ((y % 4 * 4 + x % 4) * 2)) & 3];
            for (int i = 0; i < 3; i++)
                rgb[((size_t)y * w + x) * 3 + i] = (uint8_t)(c[i] + 0.5f);
        }
}
// A part's colour as the stored texel that shows it: the game multiplies texels by the file's colour scale. A colour
// brighter than the scale lets a texel show (Business's lens: 0.227) keeps its hue at the brightest it can be.
inline void part_target(const float rgb[3], const float scale[4], uint8_t out[3]) {
    float v[3], top = 255;
    for (int i = 0; i < 3; i++) {
        float s = scale[i] > 0.01f ? scale[i] : 1;
        v[i] = rgb[i] * 255 / s, top = v[i] > top ? v[i] : top;
    }
    for (int i = 0; i < 3; i++)
        out[i] = (uint8_t)(v[i] * 255 / top + 0.5f);
}
// Writes new endpoints a and b (0..255) over a block, keeping its colour mode: a four-colour DXT1 block needs c0 > c1
// (swapped endpoints swap all indices), a three-colour one c0 <= c1 (indices 0 and 1 trade places, 2 and the
// transparent 3 stay); DXT5 has no such rule.
inline void finish_block(uint8_t block[8], bool dxt1, bool three, const float a[3], const float b[3], uint32_t bits) {
    uint16_t q0 = to565(a), q1 = to565(b), swap;
    if (dxt1 && !three) {
        if (q0 < q1)
            swap = q0, q0 = q1, q1 = swap, bits ^= 0x55555555u;
        if (q0 == q1) // one colour: every texel names the kept endpoint (the other, one less as a word, borrows across
                      // channels: 0xf800 - 1 is near white)
            q1 ? (q1--, bits = 0) : (q0++, bits = 0x55555555u);
    } else if (dxt1 && q0 > q1)
        swap = q0, q0 = q1, q1 = swap, bits ^= ~(bits >> 1) & 0x55555555u;
    write_block(block, q0, q1, bits);
}
static const float kWeightFour[4] = {1, 0, 2 / 3.0f, 1 / 3.0f}, kWeightThree[4] = {1, 0, 0.5f, 0};
// Recolours a whole block: its endpoints are fitted (least squares, each channel) so that the palette the indices
// name comes nearest to the recoloured palette. recolour() is piecewise linear in luminance, so mapping the two
// endpoints alone would miss where its knees fall inside the block; the fit uses all four palette entries, weighted
// by how many texels use each. A little pull towards the mapped endpoints settles a block whose texels all share
// one index.
// `map(in, out)` gives a texel's new colour (refit_block: recolour_mix).
template <class Map> inline void refit_block_map(uint8_t block[8], bool dxt1, const Map &map) {
    Palette p = palette_of(block, dxt1);
    int colours = p.three ? 3 : 4, count[4] = {0, 0, 0, 0};
    const float *w = p.three ? kWeightThree : kWeightFour;
    float target[4][3];
    for (int k = 0; k < colours; k++) {
        uint8_t in[3] = {(uint8_t)(p.colour[k][0] + 0.5f), (uint8_t)(p.colour[k][1] + 0.5f), (uint8_t)(p.colour[k][2] + 0.5f)}, out[3];
        map(in, out);
        for (int i = 0; i < 3; i++)
            target[k][i] = out[i];
    }
    for (int t = 0; t < 16; t++)
        count[(p.bits >> (t * 2)) & 3]++;
    const float pull = 0.05f;
    float a[3], b[3];
    for (int i = 0; i < 3; i++) {
        float A = pull, B = 0, C = pull, ra = pull * target[0][i], rb = pull * target[1][i];
        for (int k = 0; k < colours; k++) {
            float n = (float)count[k];
            A += n * w[k] * w[k], B += n * w[k] * (1 - w[k]), C += n * (1 - w[k]) * (1 - w[k]);
            ra += n * w[k] * target[k][i], rb += n * (1 - w[k]) * target[k][i];
        }
        float det = A * C - B * B;
        a[i] = (ra * C - rb * B) / det, b[i] = (A * rb - B * ra) / det;
        a[i] = a[i] < 0 ? 0 : a[i] > 255 ? 255 : a[i], b[i] = b[i] < 0 ? 0 : b[i] > 255 ? 255 : b[i];
    }
    finish_block(block, dxt1, p.three, a, b, p.bits);
}
inline void refit_block(uint8_t block[8], bool dxt1, const uint8_t to[3], float opacity = 1, float gain = 1) {
    refit_block_map(block, dxt1, [&](const uint8_t in[3], uint8_t out[3]) { recolour_mix(in, to, opacity, out, gain); });
}
// A block on the edge of a part: the texels inside it (a bit each) take the colour and the block is encoded again from
// its texels. A three-colour DXT1 block may hold transparent texels the encoder cannot keep: that one is refitted whole.
// `share` (may be null: 1 each) scales the opacity of each texel inside (a feathered edge).
inline void recolour_edge(uint8_t block[8], bool dxt1, const uint8_t to[3], uint16_t inside, float opacity = 1, const float *share = nullptr, float gain = 1) {
    Palette p = palette_of(block, dxt1);
    if (p.three) { // refitted whole, by its texels' mean weight
        float k = 0;
        int n = 0;
        for (int t = 0; t < 16; t++)
            if (inside & (1 << t))
                k += share ? share[t] : 1, n++;
        return refit_block(block, dxt1, to, opacity * (n ? k / n : 1), gain);
    }
    uint8_t rgb[48];
    for (int t = 0; t < 16; t++) {
        const float *c = p.colour[(p.bits >> (t * 2)) & 3];
        uint8_t in[3] = {(uint8_t)(c[0] + 0.5f), (uint8_t)(c[1] + 0.5f), (uint8_t)(c[2] + 0.5f)};
        if (inside & (1 << t))
            recolour_mix(in, to, opacity * (share ? share[t] : 1), rgb + t * 3, gain);
        else
            memcpy(rgb + t * 3, in, 3);
    }
    dxt1_block(rgb, block);
}
// Recolours the part's blocks of one level: all of them without a mask, else those whose texels carry the label.
inline void recolour_level(uint8_t *blocks, int width, int height, bool dxt1, const uint8_t to[3], const LabelMask *mask, int label, float opacity = 1, float gain = 1) {
    int w = width > 0 ? width : 1, h = height > 0 ? height : 1, bw = (w + 3) / 4, bh = (h + 3) / 4;
    size_t stride = dxt1 ? 8 : 16, at = dxt1 ? 0 : 8;
    for (int by = 0; by < bh; by++)
        for (int bx = 0; bx < bw; bx++) {
            uint8_t *block = blocks + ((size_t)by * bw + bx) * stride + at;
            uint16_t bits;
            float share[16];
            bool soft = false;
            int n = mask ? block_cover(*mask, label, bx, by, w, h, bits, share, &soft) : 16;
            if (n == 16 && !soft)
                refit_block(block, dxt1, to, opacity, gain);
            else if (n)
                recolour_edge(block, dxt1, to, bits, opacity, mask ? share : nullptr, gain);
        }
}
// Recolours the part in every level of a parsed TEX file in place; false for a format other than DXT1 or DXT5.
// The brightness gain that makes a part's mean brightness `light` (0..1) a texel recolour() shows as the colour
// itself (shading 1, no highlight: 0.15). Kept within 0.1..3 so a near-black or white part is not pushed to extremes.
inline float part_gain(float light) {
    if (light <= 0.001f) // no texel sampled (a part too small for the level) or black: as before
        return 1;
    float g = 0.15f / light;
    return g < 0.1f ? 0.1f : g > 3 ? 3 : g;
}
// The mean brightness (0..1) of a decoded RGB level's texels carrying `label` (all without a mask); 0 when none do.
inline float part_light(const std::vector<uint8_t> &rgb, int w, int h, const LabelMask *mask, int label) {
    double sum = 0;
    size_t n = 0;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            if (!mask || mask->at(x, y, w, h) == label) {
                const uint8_t *c = &rgb[((size_t)y * w + x) * 3];
                sum += (c[0] * 0.3 + c[1] * 0.59 + c[2] * 0.11) / 255, n++;
            }
    return n ? (float)(sum / n) : 0;
}
inline bool recolour_tex(std::vector<uint8_t> &file, const TexInfo &t, const uint8_t to[3], const LabelMask *mask, int label, float opacity = 1, int minSize = 1, float gain = 1) {
    bool dxt1 = t.format == 0x31545844;
    if (!dxt1 && t.format != 0x35545844)
        return false;
    for (int level = 0; level < t.mips && (minSize == 1 || (std::min(t.width, t.height) >> level) >= minSize); level++)
        recolour_level(file.data() + t.offsets[level], t.width >> level, t.height >> level, dxt1, to, mask, label, opacity, gain);
    return true;
}
