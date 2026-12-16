// The skin a stocking is made on (stockings_gen.h): its diffuse and specular as RGB and its normal map as a DXT5 TEX at
// the maps' size. From the data folder's skin_bm.z, skin_mm.z and nm_skin.z when it has them (packs, the kit's data,
// older installs), else from the game's textures: the selected archive's (`source`: a variant's own or the original's)
// and the data's original (`original`, the game's archive: empty when `source` is it).
// Plain C++ and stdio, so the same code runs in the mod and on the host.
#pragma once
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>
#include "parts.h"
#include "stockings.h"
#include "stockings_io.h"
#include "stocking_tiles.h"

namespace stocking_skin {
constexpr uint32_t kDxt1 = 0x31545844, kDxt5 = 0x35545844;

struct Image {
    std::vector<uint8_t> rgb;
    int width = 0, height = 0;
};
struct Skin {
    Image skin, spec;
    Image data;                             // the skin the data was made from when another (a variant's own) replaces it
    std::vector<uint8_t> normal, reference; // DXT5 TEX at the maps' size: the skin's normals, and the data's (the layers'
                                            // relief is made on it); reference empty: the same as normal
    bool relative = false;                  // the layers' normals move by normal - reference
    bool files = false;                     // read from the folder's skin files
};

// Recolour the diffuse skin before stocking coverage is mixed in. The decoded pixels already use the output scale.
inline bool paint(Image &image, float diffuseScale, const std::vector<SkinPaint> &paints) {
    for (const auto &part : paints) {
        if (!part.mask)
            return false;
        const LabelMask &mask = *part.mask;
        const float scale[4] = {diffuseScale, diffuseScale, diffuseScale, 0};
        uint8_t target[3];
        part_target(part.rgb, scale, target);
        for (int y = 0; y < image.height; y++)
            for (int x = 0; x < image.width; x++) {
                size_t at = mask.index(x, y, image.width, image.height);
                if (mask.labels[at] != part.label)
                    continue;
                float weight = mask.weights.empty() ? 1 : mask.weights[at] / 255.0f;
                uint8_t *pixel = &image.rgb[((size_t)y * image.width + x) * 3], mixed[3];
                recolour_mix(pixel, target, part.opacity * weight, mixed);
                memcpy(pixel, mixed, 3);
            }
    }
    return true;
}

// The data folder's coordinate files ([Data] From in its stockings.ini, relative: Excella's figure shares Tricell's), else
// the folder itself. Its stockings.ini, patterns and cuts stay its own.
inline std::string data_folder(const std::string &folder) {
    stocking_tiles::Ini ini;
    std::string from = ini.load(folder + "/stockings.ini") ? ini.get("Data", "From") : "";
    if (from.empty() || from[0] == '/' || from[0] == '\\' || from.find(':') != std::string::npos)
        return folder;
    return folder + "/" + from;
}
// The folder's own skin files (the fallback): all three, as the generator has always read them.
inline bool has_files(const std::string &folder) {
    for (const char *name : {"/skin_bm.z", "/skin_mm.z", "/nm_skin.z"})
        if (FILE *f = fopen((folder + name).c_str(), "rb"))
            fclose(f);
        else
            return false;
    return true;
}
// A game texture the data's maps (width x height) can be made on: a DXT1 or DXT5 TEX (DXT5 for a normal map) of any
// size in the maps' proportions (an HD texture is larger; another layout is not). width 0: any proportions (a variant's
// own, checked against the data by its model, as before).
inline bool fits(const std::vector<uint8_t> &tex, int width, int height, bool normal) {
    TexInfo t;
    if (tex.empty() || !tex_parse(tex.data(), tex.size(), t) || (normal ? t.format != kDxt5 : t.format != kDxt1 && t.format != kDxt5))
        return false;
    for (float v : t.scale)
        if (!std::isfinite(v))
            return false;
    return !width || (int64_t)t.width * height == (int64_t)t.height * width;
}
// A DXT5 TEX of width x height with every level (blocks zero), its header as the game's normal maps': `like`'s (one of
// them) when given, else theirs (flags 0x32, scale 1).
inline std::vector<uint8_t> blank_normal(int width, int height, const std::vector<uint8_t> *like = nullptr) {
    int mips = 1;
    for (int size = std::max(width, height); size > 1; size >>= 1)
        mips++;
    std::vector<uint8_t> out(0x28 + mips * 4);
    if (like && like->size() >= 0x28)
        std::copy(like->begin(), like->begin() + 0x28, out.begin());
    else {
        const float one[4] = {1, 1, 1, 1};
        memcpy(&out[0], "TEX\0", 4), out[4] = 0x70, out[6] = 0x32;
        memcpy(&out[0x18], one, 16);
    }
    memcpy(&out[0x14], "DXT5", 4);
    out[8] = (uint8_t)mips, out[9] = 1;
    out[0x0c] = (uint8_t)width, out[0x0d] = (uint8_t)(width >> 8), out[0x0e] = (uint8_t)height, out[0x0f] = (uint8_t)(height >> 8);
    uint32_t offset = (uint32_t)out.size();
    for (int i = 0; i < mips; i++) {
        memcpy(&out[0x28 + i * 4], &offset, 4);
        offset += (uint32_t)tex_level_size(kDxt5, std::max(width >> i, 1), std::max(height >> i, 1));
    }
    out.resize(offset);
    return out;
}
// The first level of `dst` (a DXT5 TEX) from the normal map `src` of any size: bilinear (nearest made each source texel
// a block that strong gloss shows as squares); flat (x and y 128) without `src`.
inline bool upscale_normal(const std::vector<uint8_t> *src, std::vector<uint8_t> &dst) {
    TexInfo s, d;
    if ((src && (!tex_parse(src->data(), src->size(), s) || s.format != kDxt5)) || !tex_parse(dst.data(), dst.size(), d) || d.format != kDxt5)
        return false;
    int width = d.width, height = d.height;
    uint8_t x[16], y[16], block[16];
    if (!src) {
        memset(x, 128, 16), memset(y, 128, 16), nm_encode_block(x, y, block);
        for (size_t at = 0; at < d.sizes[0]; at += 16)
            memcpy(dst.data() + d.offsets[0] + at, block, 16);
        return true;
    }
    std::vector<uint8_t> xy((size_t)s.width * s.height * 2);
    for (int by = 0; by < (s.height + 3) / 4; by++)
        for (int bx = 0; bx < (s.width + 3) / 4; bx++) {
            nm_decode_block(src->data() + s.offsets[0] + ((size_t)by * ((s.width + 3) / 4) + bx) * 16, x, y);
            for (int k = 0; k < 16; k++)
                if (bx * 4 + k % 4 < s.width && by * 4 + k / 4 < s.height) {
                    size_t p = ((size_t)(by * 4 + k / 4) * s.width + bx * 4 + k % 4) * 2;
                    xy[p] = x[k], xy[p + 1] = y[k];
                }
        }
    auto at = [&](int sx, int sy, int c) { return xy[((size_t)std::clamp(sy, 0, s.height - 1) * s.width + std::clamp(sx, 0, s.width - 1)) * 2 + c]; };
    parallel_rows(height / 4, 1, [&](int by0, int by1) { // rows of blocks over a few threads (parallel_rows.h)
    uint8_t x[16], y[16];
    for (int by = by0; by < by1; by++)
        for (int bx = 0; bx < width / 4; bx++) {
            for (int k = 0; k < 16; k++) {
                float fx = (bx * 4 + k % 4 + 0.5f) * s.width / width - 0.5f, fy = (by * 4 + k / 4 + 0.5f) * s.height / height - 0.5f;
                int x0 = (int)std::floor(fx), y0 = (int)std::floor(fy);
                float ax = fx - x0, ay = fy - y0;
                for (int c = 0; c < 2; c++) {
                    float v = (at(x0, y0, c) * (1 - ax) + at(x0 + 1, y0, c) * ax) * (1 - ay) + (at(x0, y0 + 1, c) * (1 - ax) + at(x0 + 1, y0 + 1, c) * ax) * ay;
                    (c ? y : x)[k] = (uint8_t)(v + 0.5f);
                }
            }
            nm_encode_block(x, y, dst.data() + d.offsets[0] + ((size_t)by * (width / 4) + bx) * 16);
        }
    });
    return true;
}
// A diffuse or specular TEX's first level as RGB, by its colour scale over `divide` (a diffuse map's: the data's scale).
inline bool decode(const std::vector<uint8_t> &tex, float divide, Image &out) {
    TexInfo t;
    if (!tex_parse(tex.data(), tex.size(), t) || (t.format != kDxt1 && t.format != kDxt5))
        return false;
    for (float v : t.scale)
        if (!std::isfinite(v))
            return false;
    decode_level(tex.data() + t.offsets[0], t.width, t.height, t.format == kDxt1, out.rgb);
    out.width = t.width, out.height = t.height;
    for (size_t i = 0; i < out.rgb.size(); i++)
        out.rgb[i] = (uint8_t)std::min(255.0f, std::max(0.0f, out.rgb[i] * t.scale[i % 3] / divide));
    return true;
}

// The folder's skin files, the textures of `source` over them (a variant's own): the generator as it was before the
// game's textures served.
inline bool load_files(const std::string &folder, const std::vector<uint8_t> (&source)[3], float diffuseScale, int width, int height, Skin &s) {
    uint32_t head[3];
    s.files = true;
    if (!stocking_gen::read_packed(folder + "/skin_bm.z", 3, head, s.skin.rgb) || s.skin.rgb.size() != (size_t)head[1] * head[2] * 3)
        return false;
    s.skin.width = head[1], s.skin.height = head[2];
    if (!source[0].empty()) {
        s.data = s.skin;
        if (!decode(source[0], diffuseScale, s.skin))
            return false;
    }
    if (!stocking_gen::read_packed(folder + "/skin_mm.z", 3, head, s.spec.rgb) || s.spec.rgb.size() != (size_t)head[1] * head[2] * 3)
        return false;
    s.spec.width = head[1], s.spec.height = head[2];
    if (!source[1].empty() && !decode(source[1], 1, s.spec))
        return false;
    if (!stocking_gen::read_packed(folder + "/nm_skin.z", 1, head, s.normal))
        return false;
    if (!source[2].empty()) {
        TexInfo t;
        if (!tex_parse(s.normal.data(), s.normal.size(), t) || t.width != width || t.height != height)
            return false;
        s.reference = s.normal, s.relative = true;
        if (!upscale_normal(&source[2], s.normal))
            return false;
    }
    return true;
}
// The game's textures: `source` drawn on (empty: `original`), `original` the data's skin (empty: `source`).
inline bool load_game(const std::vector<uint8_t> (&source)[3], const std::vector<uint8_t> (&original)[3], float diffuseScale, int width,
                      int height, Skin &s) {
    const auto &draw = source[0].empty() ? original : source, &data = original[0].empty() ? source : original;
    bool own = &draw != &data; // a variant's own skin over the data's
    for (const auto *tex : {&draw, &data}) {
        int w = tex == &data ? width : 0, h = tex == &data ? height : 0; // a variant's own: any proportions
        if (!fits((*tex)[0], w, h, false) || (!(*tex)[1].empty() && !fits((*tex)[1], w, h, false)) || (!(*tex)[2].empty() && !fits((*tex)[2], w, h, true)))
            return false;
    }
    if (!decode(draw[0], diffuseScale, s.skin) || (own && !decode(data[0], diffuseScale, s.data)))
        return false;
    if (draw[1].empty()) // a material with a diffuse map alone (Clubbin's hands): no highlight
        s.spec = Image{std::vector<uint8_t>(4 * 4 * 3, 0), 4, 4};
    else if (!decode(draw[1], 1, s.spec))
        return false;
    const std::vector<uint8_t> *like = !data[2].empty() ? &data[2] : !draw[2].empty() ? &draw[2] : nullptr;
    s.normal = blank_normal(width, height, like);
    if (!upscale_normal(data[2].empty() ? nullptr : &data[2], s.normal))
        return false;
    if (own) {
        s.reference.swap(s.normal), s.relative = true;
        s.normal = blank_normal(width, height, like);
        if (!upscale_normal(draw[2].empty() ? nullptr : &draw[2], s.normal))
            return false;
    }
    return true;
}
inline bool load(const std::string &folder, const std::vector<uint8_t> (&source)[3], const std::vector<uint8_t> (&original)[3], float diffuseScale,
                 int width, int height, Skin &s) {
    s = Skin();
    return has_files(folder) ? load_files(folder, source, diffuseScale, width, height, s) : load_game(source, original, diffuseScale, width, height, s);
}
} // namespace stocking_skin
