// A stocking's pattern and cut layers made in game, from the shared library (Wardrobe\_stockings_lib,
// tools/stocking_lib.py) and the costume's coordinate map (_stockings\coord.z, tools/stocking_coords.py), instead of
// maps baked per costume: the arithmetic of tools/sheva_leg_bake.py (patterns) and tools/sheva_leg_shapes.py (cuts).
// The layers come out as the baked files would load (stocking_gen::Maps, cut maps). Pure, for tests and
// tools/stocking_tiles_host.cpp. Memory stays near the layers themselves: the map is read a chunk of rows at a time,
// and normals are built and block-compressed four rows at a time.
#pragma once
#include <algorithm>
#include <cmath>
#include <atomic>
#include <map>
#include <mutex>
#include <string>
#include "parallel_rows.h"
#include <vector>
#include "parts.h"
#include "stockings.h"
#include "stockings_io.h"

namespace stocking_tiles {
// ---- A small INI reader: [section] key=value ----
struct Ini {
    std::map<std::string, std::map<std::string, std::string>> sections;
    bool load(const std::string &path) {
        std::vector<uint8_t> file;
        if (!stocking_gen::read_all(path, file))
            return false;
        std::string text(file.begin(), file.end()), section;
        for (size_t at = 0; at < text.size();) {
            size_t end = text.find('\n', at);
            std::string line = trim(text.substr(at, end == std::string::npos ? std::string::npos : end - at));
            at = end == std::string::npos ? text.size() : end + 1;
            if (line.size() > 1 && line[0] == '[' && line.back() == ']')
                section = line.substr(1, line.size() - 2), sections[section];
            else if (size_t eq = line.find('='); eq != std::string::npos && !section.empty())
                sections[section][trim(line.substr(0, eq))] = trim(line.substr(eq + 1));
        }
        return true;
    }
    bool has(const std::string &section) const { return sections.count(section) != 0; }
    std::string get(const std::string &section, const std::string &key, const std::string &fallback = "") const {
        auto s = sections.find(section);
        if (s == sections.end())
            return fallback;
        auto k = s->second.find(key);
        return k == s->second.end() ? fallback : k->second;
    }
    float num(const std::string &section, const std::string &key, float fallback) const {
        std::string v = get(section, key);
        char *end;
        float f = strtof(v.c_str(), &end);
        return v.empty() || *end || !std::isfinite(f) ? fallback : f;
    }
};

// ---- 8-bit maps of the library: <I size, I width, I height> + zlib ----
struct Map8 {
    int w = 0, h = 0;
    std::vector<uint8_t> v;
    bool load(const std::string &path) {
        uint32_t head[3];
        if (!stocking_gen::read_packed(path, 3, head, v) || !head[1] || !head[2] || v.size() != (size_t)head[1] * head[2])
            return false;
        w = (int)head[1], h = (int)head[2];
        return true;
    }
};
// Bilinear lookup at (u, v) in 0..1 of the map; an axis that does not wrap is clamped and gives 0 outside 0..1.
inline float sample(const Map8 &t, float u, float v, bool wrapU, bool wrapV) {
    if ((!wrapU && (u < 0 || u > 1)) || (!wrapV && (v < 0 || v > 1)))
        return 0;
    float x = u * t.w - 0.5f, y = v * t.h - 0.5f;
    int x0 = (int)std::floor(x), y0 = (int)std::floor(y);
    float fx = x - x0, fy = y - y0;
    // wrapped: a library tile's power-of-two size takes a mask (the same as the modulo, also below 0), no division
    auto wrap = [](int i, int n) { return (n & (n - 1)) == 0 ? i & (n - 1) : ((i % n) + n) % n; };
    auto ix = [&](int i) { return wrapU ? wrap(i, t.w) : std::clamp(i, 0, t.w - 1); };
    auto iy = [&](int i) { return wrapV ? wrap(i, t.h) : std::clamp(i, 0, t.h - 1); };
    const uint8_t *r0 = &t.v[(size_t)iy(y0) * t.w], *r1 = &t.v[(size_t)iy(y0 + 1) * t.w];
    int xa = ix(x0), xb = ix(x0 + 1);
    return ((r0[xa] * (1 - fx) + r0[xb] * fx) * (1 - fy) + (r1[xa] * (1 - fx) + r1[xb] * fx) * fy) / 255.0f;
}
inline uint8_t q8(float a) { return (uint8_t)(std::clamp(a, 0.0f, 1.0f) * 255 + 0.5f); }

// ---- The coordinate map ----
struct CoordRow {
    std::vector<float> turn, length, radius, mask;
};
struct Coords {
    int width = 0, height = 0, rows = 0;
    float texel = 0, top = 0;
    std::vector<uint8_t> file;
    std::vector<size_t> chunks; // offset of each chunk's header in `file`
    bool open(const std::string &path) {
        if (!stocking_gen::read_all(path, file) || file.size() < 36 || memcmp(file.data(), "SCRD", 4))
            return false;
        uint32_t v[7];
        memcpy(v, file.data() + 4, 28);
        memcpy(&texel, &v[3], 4), memcpy(&top, &v[4], 4);
        width = (int)v[1], height = (int)v[2], rows = (int)v[5];
        if (v[0] != 1 || width < 8 || height < 8 || rows < 1 || !std::isfinite(texel) || texel <= 0 || v[6] != (uint32_t)((height + rows - 1) / rows))
            return false;
        for (size_t at = 32, i = 0; i < v[6]; i++) {
            uint32_t sizes[2];
            if (at + 8 > file.size())
                return false;
            memcpy(sizes, file.data() + at, 8);
            if (sizes[1] > file.size() - at - 8)
                return false;
            chunks.push_back(at);
            at += 8 + sizes[1];
        }
        return true;
    }
};
// Rows of the map in order, a chunk unpacked at a time.
struct CoordReader {
    const Coords &c;
    int chunk = -1;
    std::vector<uint8_t> raw;
    explicit CoordReader(const Coords &coords) : c(coords) {}
    bool row(int y, CoordRow &out) {
        if (y / c.rows != chunk) {
            chunk = y / c.rows;
            uint32_t sizes[2];
            memcpy(sizes, c.file.data() + c.chunks[chunk], 8);
            int count = std::min(c.rows, c.height - chunk * c.rows);
            if (sizes[0] != (size_t)count * c.width * 9 || !zlib_inflate(c.file.data() + c.chunks[chunk] + 8, sizes[1], sizes[0], raw))
                return false;
        }
        size_t w = c.width;
        const uint8_t *p = raw.data() + (size_t)(y % c.rows) * w * 9;
        out.turn.resize(w), out.length.resize(w), out.radius.resize(w), out.mask.resize(w);
        uint16_t t = 0, r = 0;
        uint32_t l = 0;
        uint8_t m = 0;
        for (size_t x = 0; x < w; x++) {
            uint16_t dt, dr;
            uint32_t dl;
            memcpy(&dt, p + x * 2, 2), memcpy(&dl, p + w * 2 + x * 4, 4), memcpy(&dr, p + w * 6 + x * 2, 2);
            t += dt, l += dl, r += dr, m += p[w * 8 + x];
            out.turn[x] = t / 65536.0f, out.length[x] = m ? (float)(l / 16384.0 - 64) : 0, out.radius[x] = r / 64.0f, out.mask[x] = m / 255.0f;
        }
        return true;
    }
};

// ---- Shared steps ----
// Halves an 8-bit map with a Lanczos-3 filter, as PIL resizes the bake's gloss maps.
inline std::vector<uint8_t> halve_lanczos(const std::vector<uint8_t> &in, int w, int h) {
    auto lz = [](float x) {
        x = std::fabs(x);
        if (x >= 3)
            return 0.0f;
        if (x < 1e-6f)
            return 1.0f;
        float px = 3.14159265f * x;
        return 3 * std::sin(px) * std::sin(px / 3) / (px * px);
    };
    auto weights = [&](int size, int half, std::vector<int> &start, std::vector<std::vector<float>> &k) {
        float scale = (float)size / half, support = 3 * scale;
        for (int o = 0; o < half; o++) {
            float c = (o + 0.5f) * scale, sum = 0;
            int a = std::max((int)(c - support + 0.5f), 0), b = std::min((int)(c + support + 0.5f), size);
            std::vector<float> kk;
            for (int x = a; x < b; x++)
                kk.push_back(lz((x - c + 0.5f) / scale)), sum += kk.back();
            for (float &q : kk)
                q /= sum;
            start.push_back(a), k.push_back(kk);
        }
    };
    int W = w / 2, H = h / 2;
    std::vector<int> sx, sy;
    std::vector<std::vector<float>> kx, ky;
    weights(w, W, sx, kx), weights(h, H, sy, ky);
    std::vector<uint8_t> mid((size_t)W * h), out((size_t)W * H);
    parallel_rows(h, 1, [&](int y0, int y1) {
        for (int y = y0; y < y1; y++)
            for (int x = 0; x < W; x++) {
                float s = 0;
                const uint8_t *r = &in[(size_t)y * w + sx[x]];
                for (size_t i = 0; i < kx[x].size(); i++)
                    s += r[i] * kx[x][i];
                mid[(size_t)y * W + x] = (uint8_t)std::clamp(s + 0.5f, 0.0f, 255.0f);
            }
    });
    parallel_rows(H, 1, [&](int y0, int y1) {
        for (int y = y0; y < y1; y++)
            for (int x = 0; x < W; x++) {
                float s = 0;
                for (size_t i = 0; i < ky[y].size(); i++)
                    s += mid[(size_t)(sy[y] + i) * W + x] * ky[y][i];
                out[(size_t)y * W + x] = (uint8_t)std::clamp(s + 0.5f, 0.0f, 255.0f);
            }
    });
    return out;
}
// The skin's normal map (a TEX at the layers' size, as nm_skin.z) tilted by the slope of a relief (model units per
// texel, `relief(x, y)`), block-compressed four rows at a time with its smaller levels: the layer's nm.
template <class Relief>
inline bool relief_normals(const std::vector<uint8_t> &skin, int width, int height, float normalY, Relief relief, std::vector<uint8_t> &out) {
    if (skin.size() < 0x2c)
        return false;
    uint32_t first;
    memcpy(&first, &skin[0x28], 4);
    if (first > skin.size() || skin.size() - first < (size_t)(width / 4) * (height / 4) * 16)
        return false;
    int w = width / 2, h = height / 2;
    out.assign(skin.begin(), skin.begin() + first);
    out.resize(first + (size_t)(width / 4) * (height / 4) * 16); // the first level, written in place by block rows
    out.reserve(skin.size());
    std::vector<uint8_t> halfXy((size_t)w * h * 2);
    auto at = [&](int x, int y) { return relief(std::clamp(x, 0, width - 1), std::clamp(y, 0, height - 1)); };
    parallel_rows(height / 4, 1, [&](int by0, int by1) {
    uint8_t sx[16], sy[16], ox[16], oy[16];
    for (int by = by0; by < by1; by++)
        for (int bx = 0; bx < width / 4; bx++) {
            nm_decode_block(&skin[first + ((size_t)by * (width / 4) + bx) * 16], sx, sy);
            for (int k = 0; k < 16; k++) {
                int x = bx * 4 + k % 4, y = by * 4 + k / 4;
                // np.gradient: central inside, one-sided at the edges
                float gx = x == 0 ? at(1, y) - at(0, y) : x == width - 1 ? at(x, y) - at(x - 1, y) : (at(x + 1, y) - at(x - 1, y)) * 0.5f;
                float gy = y == 0 ? at(x, 1) - at(x, 0) : y == height - 1 ? at(x, y) - at(x, y - 1) : (at(x, y + 1) - at(x, y - 1)) * 0.5f;
                float nx = sx[k] / 255.0f * 2 - 1, ny = sy[k] / 255.0f * 2 - 1, nz = std::sqrt(std::clamp(1 - nx * nx - ny * ny, 0.01f, 1.0f));
                nx -= gx * nz, ny += normalY * gy * nz;
                float n = std::sqrt(nx * nx + ny * ny + nz * nz);
                ox[k] = q8(nx / n * 0.5f + 0.5f), oy[k] = q8(ny / n * 0.5f + 0.5f);
            }
            nm_encode_block(ox, oy, &out[first + ((size_t)by * (width / 4) + bx) * 16]);
            for (int t = 0; t < 4; t++) { // the 2x2 means, for the smaller levels (as generate_stocking does)
                int a = (t / 2) * 8 + (t % 2) * 2;
                size_t to = ((size_t)(by * 2 + t / 2) * w + bx * 2 + t % 2) * 2;
                halfXy[to] = (uint8_t)((ox[a] + ox[a + 1] + ox[a + 4] + ox[a + 5] + 2) / 4);
                halfXy[to + 1] = (uint8_t)((oy[a] + oy[a + 1] + oy[a + 4] + oy[a + 5] + 2) / 4);
            }
        }
    });
    for (int lw = w, lh = h; out.size() < skin.size(); lw = lw > 1 ? lw / 2 : 1, lh = lh > 1 ? lh / 2 : 1) {
        nm_level(halfXy, lw, lh, out, true);
        if (lw == 1 && lh == 1)
            break;
        halfXy = half_xy(halfXy, lw, lh);
    }
    return out.size() == skin.size();
}
// A base fabric's density gain (the bake's Gain): 255 over the middle value of what the fabric covers at all.
inline float density_gain(const std::vector<uint8_t> &cover) {
    std::vector<uint8_t> v;
    for (size_t i = 0; i < cover.size(); i += 97)
        if (cover[i] > 5)
            v.push_back(cover[i]);
    if (v.empty())
        return 1;
    std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end());
    return 255.0f / v[v.size() / 2];
}

// ---- Patterns (sheva_leg_bake.py) ----
// The tile size the bake picks: oversample tile pixels per texel over one repeat, a power of two up to 1024.
inline int tile_size(float repeatHeight, float texel, float oversample) {
    float perTile = repeatHeight / texel * oversample;
    int n = 8;
    while (n < 1024 && n < perTile)
        n *= 2;
    return n;
}
// One pattern's layers from the library. False when a file is missing or does not fit.
// scale lays the tile larger (> 1) or smaller with a whole number of repeats around the leg (no seam at the back), and
// angle (degrees) turns it in tile units: 0 and +-90 stay seamless, other angles meet at the back of the leg.
// A body (tools/stocking_body.py) is wider round than a leg and its arms narrower: `zone` (a texel each, may be null:
// all torso) tells the arms (under 128) from the torso, and each takes its own whole number of repeats round, the
// pattern's times zoneAround[arm][torso] (their radius over the legs'), so a repeat is as wide as on the legs.
inline bool make_pattern(const Coords &c, const std::string &lib, const Ini &patterns, const std::string &name, const std::vector<uint8_t> &skinNormal,
                         stocking_gen::Maps &out, float scale = 1, float angle = 0, const uint8_t *zone = nullptr,
                         const float zoneAround[2] = nullptr, float *reliefTop = nullptr) {
    if (!patterns.has(name))
        return false;
    std::string tile = patterns.get(name, "Tile");
    float around = patterns.num(name, "Around", 0), repeat = patterns.num(name, "Height", 0), shadeK = patterns.num(name, "Shade", 0);
    float relief = patterns.num(name, "Relief", 0), oversample = patterns.num("Patterns", "Oversample", 1.5f), normalY = patterns.num("Patterns", "NormalY", -1);
    if (tile.empty() || around <= 0 || repeat <= 0 || !(scale > 0))
        return false;
    if (scale != 1)
        around = std::max(1.0f, std::round(around / scale)), repeat *= scale;
    float arounds[2] = {around, around}; // arm, torso
    if (zoneAround)
        for (int k = 0; k < 2; k++)
            arounds[k] = std::max(1.0f, std::round(around * zoneAround[k]));
    float turnCos = std::cos(angle * 3.14159265f / 180), turnSin = std::sin(angle * 3.14159265f / 180);
    // Path: the pattern only along a winding line (centre turn, swing in turns, length of one swing, half width in turns)
    float path[4] = {0, 0, 1, 0};
    bool pathed = sscanf(patterns.get(name, "Path").c_str(), "%f %f %f %f", &path[0], &path[1], &path[2], &path[3]) == 4 && path[2] > 0 && path[3] > 0;
    if (angle == 90 || angle == -90)
        turnCos = 0, turnSin = angle > 0 ? 1.0f : -1.0f; // exactly, so the turned tile still wraps around whole
    std::string at = lib + "/tiles/" + tile + "/", n = "_" + std::to_string(tile_size(repeat, c.texel, oversample)) + ".z";
    Map8 op, he, gl;
    if (!op.load(at + "opacity" + n) || !he.load(at + "height" + n) || !gl.load(at + "gloss" + n))
        return false;
    // A path over a tile of separate shapes (stars) keeps or drops each whole shape by where its centre falls:
    // anchoru/anchorv hold every texel's offset to its shape's centre (128 + 1024 * tile units).
    Map8 anchorU, anchorV;
    bool anchored = pathed && anchorU.load(at + "anchoru" + n) && anchorV.load(at + "anchorv" + n);
    auto nearest = [](const Map8 &t, float u, float v) {
        int x = (int)std::floor(u * t.w), y = (int)std::floor(v * t.h);
        return t.v[(size_t)(((y % t.h) + t.h) % t.h) * t.w + ((x % t.w) + t.w) % t.w];
    };
    size_t texels = (size_t)c.width * c.height;
    std::vector<uint8_t> gloss8(texels);
    std::vector<uint16_t> height(texels);
    out.cover.assign(texels, 0);
    float hmax = 1e-6f;
    std::atomic<bool> okay{true};
    std::mutex top;
    parallel_rows(c.height, c.rows, [&](int y0, int y1) { // whole chunks per thread: each reads its own
        CoordReader rows(c);
        CoordRow r;
        float most = 1e-6f;
        for (int y = y0; y < y1 && okay; y++) {
            if (!rows.row(y, r)) {
                okay = false;
                break;
            }
            for (int x = 0; x < c.width; x++) {
                float m = r.mask[x];
                if (m <= 0)
                    continue;
                // b runs down the tile as the length runs down the leg: tiles show as drawn (row 0 at the top)
                float here = arounds[!zone || zone[(size_t)y * c.width + x] >= 128];
                float a = r.turn[x] * here, b = -r.length[x] / repeat, u = a * turnCos - b * turnSin, v = a * turnSin + b * turnCos;
                if (pathed) {
                    float turn = r.turn[x], length = r.length[x], soft = 0.3f;
                    if (anchored) { // the shape's centre: its tile offset turned back into the leg's coordinates
                        float du = (nearest(anchorU, u, v) - 128) / 1024.0f, dv = (nearest(anchorV, u, v) - 128) / 1024.0f;
                        turn += (du * turnCos + dv * turnSin) / here, length -= (dv * turnCos - du * turnSin) * repeat, soft = 0.02f;
                    }
                    float off = turn - path[0] - path[1] * std::sin(6.2831853f * length / path[2]);
                    off -= std::round(off);
                    m *= std::clamp((path[3] - std::fabs(off)) / (path[3] * soft), 0.0f, 1.0f);
                    if (m <= 0)
                        continue;
                }
                size_t i = (size_t)y * c.width + x;
                float hh = sample(he, u, v, true, true) * m;
                out.cover[i] = q8(sample(op, u, v, true, true) * m);
                gloss8[i] = (uint8_t)(std::clamp(sample(gl, u, v, true, true) * m, 0.0f, 1.0f) * 255); // the bake truncates here
                height[i] = (uint16_t)(std::clamp(hh, 0.0f, 1.0f) * 65535 + 0.5f), most = std::max(most, hh);
            }
        }
        std::lock_guard<std::mutex> lock(top);
        hmax = std::max(hmax, most);
    });
    if (!okay)
        return false;
    // reliefTop: the top to shade by, given (another job's: the legs' for the feet, whose coarser tile has lower peaks and
    // came out brighter, 14% host-measured on Tribal) or taken from here
    if (reliefTop && *reliefTop > 0)
        hmax = *reliefTop;
    else if (reliefTop)
        *reliefTop = hmax;
    out.shade.resize(texels);
    for (size_t i = 0; i < texels; i++)
        out.shade[i] = q8(1 - shadeK * (1 - height[i] / 65535.0f / hmax));
    out.gloss = halve_lanczos(gloss8, c.width, c.height);
    std::vector<uint8_t>().swap(gloss8);
    float k = relief / c.texel / 65535.0f;
    return relief_normals(skinNormal, c.width, c.height, normalY, [&](int x, int y) { return height[(size_t)y * c.width + x] * k; }, out.normal);
}

// ---- Cuts (sheva_leg_shapes.py) ----
// hem: a footless stocking's lower edge finished like a cut's band, in the fabric's colour (the trim is in the motif's).
// `strap` and `piece`: the shares (0..255) of `solid` that are garter straps and pieces (clasps, bows), the rest the
// band; empty when the cut has none. `fabricBand`: the share of `hem` that is a fabric-coloured band (BandColour=fabric),
// empty when the cut has none: with part colours it takes the band's.
struct CutMaps {
    std::vector<uint8_t> keep, solid, shade, gloss, normal, hem, strap, piece, fabricBand;
};
// Height above a footless stocking's lower edge, as foot_hem.z holds it (tools/stocking_foot.py): 0 outside the hem's
// reach, else 1 + (height + 0.5) * 64.
inline float hem_height(uint8_t v) { return (v - 1) / 64.0f - 0.5f; }
// A crotchless pantyhose's openings on a costume (stockings.ini [Legs], tools/stocking_mid.py writes them): the front
// one's middle `front` (forward, up) from the crotch, the back one's `back` (back, up), the overall size and each one's.
struct CrotchShape {
    float front[2] = {4.2f, 5.0f}, back[2] = {7.5f, 4.0f}, size = 1.2f, frontSize = 1, backSize = 1.08f;
    void read(const Ini &ini) {
        sscanf(ini.get("Legs", "CrotchFront").c_str(), "%f,%f", &front[0], &front[1]);
        sscanf(ini.get("Legs", "CrotchBack").c_str(), "%f,%f", &back[0], &back[1]);
        size = strtof(ini.get("Legs", "CrotchSize", "1.2").c_str(), nullptr), frontSize = strtof(ini.get("Legs", "CrotchFrontSize", "1").c_str(), nullptr);
        backSize = strtof(ini.get("Legs", "CrotchBackSize", "1.08").c_str(), nullptr);
        if (!(size > 0) || !(frontSize > 0) || !(backSize > 0)) // a broken file: the default openings
            *this = CrotchShape();
    }
};
// How far a point (|x|, y, z from the crotch) lies from the nearer opening, over the size: tools/stocking_mid.py distance.
// Each opening is an ellipsoid, longer front to back and taller, narrower at the crotch (a U up to RISE above it); the
// distance grows faster below the crotch (not down the inner thighs).
inline float crotch_distance(float x, float y, float z, const CrotchShape &s) {
    const float narrowAt = 0.5f, rise = 5, longer = 1.3f, taller = 1.3f, steep = 0.9f;
    x /= narrowAt + (1 - narrowAt) * std::clamp(y / rise, 0.0f, 1.0f);
    auto sq = [](float v) { return v * v; };
    float front = std::sqrt(sq(x) + sq((y - s.front[1]) / taller) + sq((z - s.front[0]) / longer)) / s.frontSize;
    float rear = std::sqrt(sq(x) + sq((y - s.back[1]) / taller) + sq((z + s.back[0]) / longer)) / s.backSize;
    return (std::min(front, rear) + steep * std::max(-y, 0.0f)) / s.size;
}
// A version 2 crotch.z as stored (each u16 less the one before it along the row) made into places, in place.
inline void crotch_places(std::vector<uint8_t> &data, int width) {
    if (width <= 0)
        return;
    for (size_t row = 0; row + (size_t)width * 6 <= data.size(); row += (size_t)width * 6) {
        uint16_t sum[3] = {0, 0, 0};
        for (size_t at = row; at < row + (size_t)width * 6; at += 6)
            for (int k = 0; k < 3; k++) {
                uint16_t v;
                memcpy(&v, &data[at + k * 2], 2);
                sum[k] = (uint16_t)(sum[k] + v);
                memcpy(&data[at + k * 2], &sum[k], 2);
            }
    }
}
// A cut's maps, or (name empty) only a footless stocking's hem; both together.
// A cut (cuts.ini) has a Band (BandHeight, its top BandAt above the costume's top, BandColour=fabric for the stocking's
// own colour), a garter (Strap... and Piece...), or a Piece alone at PieceAt (turn, PieceDrop below the band's top);
// Tights=1 keeps the stocking above the band, Panty=<density> fills it from BandAt up in the fabric's colour (a control
// top; PantyRibs=<n> knits n ribs round the leg into it), LineHeight/LineDensity draw a plain band of the fabric's
// colour just under BandAt (a girdle line); Seam (SeamAt turn, SeamFrom above the top, SeamWidth) runs a seam up the leg.
// Crotch (a radius) opens the stocking round the crotch, edged by a CrotchHem-wide elastic in the fabric's colour, from
// the costume's crotch.z (tools/stocking_mid.py): a crotchless pantyhose. Its version 2 holds each texel's place from
// the crotch (3 u16, 32768 + 64 * units; 0 off the leg or far), measured from the costume's openings (`shape`) moved
// by CrotchFrontUp/CrotchFrontOut and CrotchBackUp/CrotchBackOut and sized by CrotchFrontScale and CrotchBackScale;
// version 1 (1 + distance * 20 per texel, 0 off the leg or far) has the costume's openings as they are.
// `level` (the costume's level.z, u16 (height + 64) * 256) gives the heights the cut's lines follow: the mean of both
// legs where they share a texel, so a band or a girdle line runs level on both. `garterAt` (stockings.ini [Legs] Garter,
// two thirds of the way from the knee to the crotch) centres a garter's band there instead of at the costume's top.
inline bool make_cut(const Coords &c, const std::string &lib, const Ini &cuts, const std::string &name, const std::vector<uint8_t> &skinNormal, CutMaps &out,
                     const std::vector<uint8_t> *hem = nullptr, const std::vector<uint8_t> *crotch = nullptr, const std::vector<uint8_t> *level = nullptr,
                     float garterAt = 0, const CrotchShape &shape = CrotchShape(), float hemSize = 0, float hemDensity = 1) {
    bool named = !name.empty();
    if ((named && !cuts.has(name)) || (!named && !hem))
        return false;
    bool banded = named && !cuts.get(name, "Band").empty(), tights = !named || cuts.num(name, "Tights", 0) != 0;
    bool bandFabric = named && cuts.get(name, "BandColour") == "fabric", seamed = named && !cuts.get(name, "Seam").empty();
    float panty = named ? cuts.num(name, "Panty", 0) : 0, pantyRibs = named ? cuts.num(name, "PantyRibs", 0) : 0;
    float lineHeight = named ? cuts.num(name, "LineHeight", 0) : 0, lineDensity = named ? cuts.num(name, "LineDensity", 0) : 0;
    float opening = named ? cuts.num(name, "Crotch", 0) : 0, openingHem = named ? cuts.num(name, "CrotchHem", 0.6f) : 0;
    struct Trim {
        Map8 op, he, gl;
        bool load(const std::string &at) { return op.load(at + "/opacity.z") && he.load(at + "/height.z") && gl.load(at + "/gloss.z"); }
    };
    std::string trims = lib + "/trims/";
    float bandHeight = banded ? cuts.num(name, "BandHeight", 0) : 0, bandAt = c.top + (named ? cuts.num(name, "BandAt", 0) : 0), hemHeight = hemSize > 0 ? hemSize : cuts.num("Cuts", "HemHeight", 0.8f), repeats = cuts.num("Cuts", "BandRepeats", 4), relief = cuts.num("Cuts", "Relief", 0.12f);
    float shadeK = cuts.num("Cuts", "Shade", 0.35f), soft = cuts.num("Cuts", "Soft", 0.15f), top = c.top, straps[2] = {0.42f, 0.08f};
    sscanf(cuts.get("Cuts", "Straps", "0.42 0.08").c_str(), "%f %f", &straps[0], &straps[1]);
    bool garter = banded && !cuts.get(name, "Strap").empty(), lonePiece = named && !garter && !cuts.get(name, "Piece").empty();
    if (garter && garterAt > 0)
        bandAt = garterAt + bandHeight / 2 + cuts.num(name, "BandAt", 0), top = bandAt;
    float pieceAt = named ? cuts.num(name, "PieceAt", 0.5f) : 0.5f, pieceDrop = named ? cuts.num(name, "PieceDrop", 0) : 0, seamAt = named ? cuts.num(name, "SeamAt", 0.75f) : 0;
    float seamFrom = c.top + (named ? cuts.num(name, "SeamFrom", 0) : 0), seamWidth = named ? cuts.num(name, "SeamWidth", 0.5f) : 1;
    float strapWidth = cuts.num(name, "StrapWidth", 1), strapRepeat = cuts.num(name, "StrapRepeat", 1);
    float pieceWidth = cuts.num(name, "PieceWidth", 1), pieceHeight = cuts.num(name, "PieceHeight", 1);
    Trim band, strap, piece, hemTrim, seam;
    size_t texels = (size_t)c.width * c.height;
    if ((banded && (bandHeight <= 0 || !band.load(trims + cuts.get(name, "Band")))) ||
        (garter && (!strap.load(trims + cuts.get(name, "Strap")) || !piece.load(trims + cuts.get(name, "Piece")))) ||
        (lonePiece && !piece.load(trims + cuts.get(name, "Piece"))) || (seamed && !seam.load(trims + cuts.get(name, "Seam"))) ||
        (hem && (hem->size() != texels || hemHeight <= 0 || !hemTrim.load(trims + cuts.get("Cuts", "Hem", "band-narrow")))))
        return false;
    auto edge = [&](float d) { return std::clamp(0.5f - d / soft, 0.0f, 1.0f); };
    std::vector<uint8_t> gloss8(texels, 0);
    std::vector<uint16_t> height(texels, 0); // the trim's relief: height x solid, 0..1
    bool placed = crotch && crotch->size() == texels * 6, crotchless = opening > 0 && crotch && (crotch->size() == texels || placed);
    CrotchShape moved = shape;
    if (named) {
        moved.front[0] += cuts.num(name, "CrotchFrontOut", 0), moved.front[1] += cuts.num(name, "CrotchFrontUp", 0);
        moved.back[0] += cuts.num(name, "CrotchBackOut", 0), moved.back[1] += cuts.num(name, "CrotchBackUp", 0);
        moved.frontSize *= cuts.num(name, "CrotchFrontScale", 1), moved.backSize *= cuts.num(name, "CrotchBackScale", 1);
    }
    bool fabricTrims = hem || bandFabric || panty > 0 || lineDensity > 0 || crotchless; // drawn in the stocking's own colour (CutMaps.hem)
    out.keep.assign(texels, tights ? 255 : 0), out.solid.assign(texels, 0), out.shade.assign(texels, q8(1 - shadeK)), out.hem.assign(fabricTrims ? texels : 0, 0);
    out.strap.assign(garter ? texels : 0, 0), out.piece.assign(garter || lonePiece ? texels : 0, 0);
    out.fabricBand.assign(banded && bandFabric ? texels : 0, 0);
    std::atomic<bool> okay{true};
    parallel_rows(c.height, c.rows, [&](int y0, int y1) { // whole chunks per thread: each reads its own
    CoordReader rows(c);
    CoordRow r;
    for (int y = y0; y < y1 && okay; y++) {
        if (!rows.row(y, r)) {
            okay = false;
            break;
        }
        for (int x = 0; x < c.width; x++) {
            float m = r.mask[x];
            if (m <= 0)
                continue;
            float turn = r.turn[x], len = r.length[x], o = 0, fo = 0, ht = 0, gs = 0, os = 0, op = 0, fb = 0; // os, op: the strap and piece share of o; fb the band's of fo
            if (level && level->size() == (size_t)c.width * c.height * 2) {
                uint16_t at;
                memcpy(&at, &(*level)[((size_t)y * c.width + x) * 2], 2);
                if (at)
                    len = at / 256.0f - 64;
            }
            // "over", as the bake stacks trims; a fabric-coloured one builds up fo instead of o
            // `part`: 1 a garter strap, 2 a piece (clasp, bow), 0 the band, -1 none of them (a seam) (their colours, Look::parts)
            auto lay = [&](const Trim &t, float u, float v, bool wu, bool wv, float mask, bool fabric = false, int part = 0) {
                float a = sample(t.op, u, v, wu, wv) * mask;
                ht = sample(t.he, u, v, wu, wv) * a + ht * (1 - a), gs = sample(t.gl, u, v, wu, wv) * a + gs * (1 - a);
                (fabric ? fo : o) = a + (fabric ? fo : o) * (1 - a), (fabric ? o : fo) *= 1 - a;
                os *= 1 - a, op *= 1 - a, fb *= 1 - a;
                if (fabric && part == 0)
                    fb += a;
                if (!fabric && part == 1)
                    os += a;
                if (!fabric && part == 2)
                    op += a;
            };
            auto around = [&](float at) { // signed distance (model units) around the leg from the line at turn `at`
                float d = turn - at + 0.5f;
                d -= std::floor(d);
                return (d - 0.5f) * 2 * 3.14159265f * r.radius[x];
            };
            if (panty > 0 && len > bandAt - soft) { // the control top: denser, knit in ribs, a plain gloss
                float rib = pantyRibs > 0 ? 0.82f + 0.18f * std::cos(6.2831853f * turn * pantyRibs) : 1;
                float a = panty * rib * edge(bandAt - len);
                fo = a + fo * (1 - a), gs = 0.35f * a + gs * (1 - a), ht = std::max(ht, 0.25f * (1 - rib) / 0.36f * a);
            }
            float gone = 0; // the crotch opening, and its elastic round it
            size_t at = (size_t)y * c.width + x;
            uint16_t p[3] = {0, 0, 0};
            if (placed)
                memcpy(p, crotch->data() + at * 6, 6);
            if (crotchless && (placed ? p[0] != 0 : (*crotch)[at] != 0)) {
                float d = placed ? crotch_distance((p[0] - 32768) / 64.0f, (p[1] - 32768) / 64.0f, (p[2] - 32768) / 64.0f, moved) : ((*crotch)[at] - 1) / 20.0f;
                float a = 0.9f * edge(opening - d) * edge(d - opening - openingHem);
                gone = edge(d - opening);
                fo *= 1 - gone, gs *= 1 - gone, ht *= 1 - gone; // bare skin in it: no brief or other fabric trim either
                fo = a + fo * (1 - a), gs = 0.35f * a + gs * (1 - a), ht = std::max(ht, 0.4f * a);
            }
            if (lineDensity > 0 && len > bandAt - lineHeight - soft && len < bandAt + soft) { // a plain girdle line
                float a = lineDensity * edge(bandAt - lineHeight - len) * edge(len - bandAt);
                fo = a + fo * (1 - a), gs = 0.30f * a + gs * (1 - a);
            }
            if (banded)
                lay(band, turn * repeats, (bandAt - len) / bandHeight, true, false, 1, bandFabric);
            if (seamed && len > seamFrom)
                lay(seam, 0.5f + around(seamAt) / seamWidth, len / seamWidth / 8, false, true, edge(seamFrom - len), true, -1);
            if (lonePiece)
                lay(piece, 0.5f + around(pieceAt) / pieceWidth, 0.5f - (len - (bandAt - pieceDrop)) / pieceHeight, false, false, 1, false, 2);
            if (garter)
                for (float s : straps) {
                    float across = around(s);
                    lay(strap, 0.5f + across / strapWidth, len / strapRepeat, false, true, edge(top - 1 - len), false, 1);
                    lay(piece, 0.5f + across / pieceWidth, 0.5f - (len - (top - 1)) / pieceHeight, false, false, 1, false, 2);
                }
            size_t i = (size_t)y * c.width + x;
            float hemmed = 0; // the hem: the band's trim upside down, its edge at the stocking's lower edge
            if (hem && (*hem)[i]) {
                float h = hem_height((*hem)[i]), within = edge(-h) * edge(h - hemHeight);
                if (within > 0) {
                    float u = turn * repeats, v = h / hemHeight;
                    hemmed = sample(hemTrim.op, u, v, true, false) * within * hemDensity;
                    ht = sample(hemTrim.he, u, v, true, false) * hemmed + ht * (1 - hemmed), gs = sample(hemTrim.gl, u, v, true, false) * hemmed + gs * (1 - hemmed);
                }
            }
            hemmed = std::max(hemmed, fo);
            if (fabricTrims)
                out.hem[i] = q8(hemmed * m);
            float solid = o * m, raised = std::max(o, hemmed) * m;
            if (banded && !tights)
                out.keep[i] = q8(edge(len - (bandAt - bandHeight)) * m);
            if (gone > 0)
                out.keep[i] = q8(out.keep[i] / 255.0f * (1 - gone));
            float shaded = o + hemmed > 0 ? (o + 0.3f * hemmed) / (o + hemmed) : 1; // fabric-coloured parts: a third of the shade
            out.solid[i] = q8(solid), out.shade[i] = q8(1 - shadeK * shaded * (1 - ht));
            if (o > 0 && !out.strap.empty())
                out.strap[i] = q8(os / o);
            if (o > 0 && !out.piece.empty())
                out.piece[i] = q8(op / o);
            if (hemmed > 0 && !out.fabricBand.empty())
                out.fabricBand[i] = q8(fb / hemmed);
            gloss8[i] = q8(gs), height[i] = (uint16_t)(std::clamp(ht * raised, 0.0f, 1.0f) * 65535 + 0.5f);
        }
    }
    });
    if (!okay)
        return false;
    out.gloss = halve_lanczos(gloss8, c.width, c.height);
    std::vector<uint8_t>().swap(gloss8);
    float k = relief / c.texel / 65535.0f;
    return relief_normals(skinNormal, c.width, c.height, cuts.num("Cuts", "NormalY", -1), [&](int x, int y) { return height[(size_t)y * c.width + x] * k; },
                          out.normal);
}
} // namespace stocking_tiles
