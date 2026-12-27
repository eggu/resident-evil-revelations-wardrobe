// The Body shape sliders of Jill, Jessica and Rachael: every vertex of a body model (skin, clothes, shadow meshes alike)
// moved by one smooth field in bind space, so clothes stay on the skin; RE6 Wardrobe's field (figure.h there) at these
// bodies' heights (hips x 7.5 y 96, knees y 56.5, neck y 144, the waist narrowest at y 115). Head and hands: the field is
// zero there. Cloth chains keep the game's shape, so far from 100 % long cloth may pass through the body.
// Pure: tests/test_shape.cpp; body_shape.cpp makes the archives.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <set>
#include <string>
#include <vector>
#include "costumes.h"
#include "scene_compose.h"

namespace figure {

struct Vec3 {
    double x, y, z;
};
inline bool shapeable(const std::string &costume) { // "1010": the character's digit is the third
    Slot s;
    return costume_slot("pl" + costume + ".arc", s) && (s.character == "jill" || s.character == "jessica" || s.character == "rachael");
}
static const int kMin = 50, kStep = 5, kAxes = 5, kMax[kAxes] = {180, 200, 200, 160, 160}; // bust, waist, hips, thighs, calves
struct Figure {
    int bust = 100, waist = 100, hips = 100, thighs = 100, calves = 100;
    int *at(int i) { return i == 0 ? &bust : i == 1 ? &waist : i == 2 ? &hips : i == 3 ? &thighs : &calves; }
    int get(int i) const { return const_cast<Figure *>(this)->at(i)[0]; }
    bool plain() const { return bust == 100 && waist == 100 && hips == 100 && thighs == 100 && calves == 100; }
    bool operator==(const Figure &o) const {
        for (int i = 0; i < kAxes; i++)
            if (get(i) != o.get(i))
                return false;
        return true;
    }
};
// INI value "bust,waist,hips[,thighs,calves]" ("110,95,105"), and back; false for anything else or out of range.
inline bool parse(const std::string &s, Figure &f) {
    Figure g;
    char tail;
    int n = sscanf(s.c_str(), "%d,%d,%d,%d,%d%c", &g.bust, &g.waist, &g.hips, &g.thighs, &g.calves, &tail);
    if (n != 3 && n != 5)
        return false;
    if (n == 3)
        g.thighs = g.calves = 100;
    for (int i = 0; i < kAxes; i++)
        if (g.get(i) < kMin || g.get(i) > kMax[i])
            return false;
    return f = g, true;
}
inline std::string format(const Figure &f) { // the legs only when shaped: earlier values (and cache names) stay
    std::string out = std::to_string(f.bust) + "," + std::to_string(f.waist) + "," + std::to_string(f.hips);
    return f.thighs == 100 && f.calves == 100 ? out : out + "," + std::to_string(f.thighs) + "," + std::to_string(f.calves);
}

static const double kAxisZ = -1, kWaistY = 115, kWaistSpread = 5;
static const double kLegY[7] = {14, 30, 36, 54, 63, 76, 92}; // ankle 0, calf, calf, knee, thigh, thigh, hip 0
static const double kKneeShare = 0.8; // the knee follows the thigh and calf: this share of their mean
// The leg's flesh center line (x, z) at kLegY's heights (cuts through every costume's legs, 2026-12-25).
static const double kLegCX[7] = {6.8, 7.4, 7.7, 7.2, 6.5, 6.5, 6.5}, kLegCZ[7] = {-1.2, -2.8, -3.7, -2.2, -1.5, -1.2, -1.2};
static const char *const kFieldVersion = "2"; // part of a made archive's cache name: a new field makes new files
// The breasts. Every step is smooth and one to one: a field that folds over breaks the coarse meshes' outline into corners.
static const double kBustX = 5.5, kBustFold = 118.5, kBustTop = 137, kBustSide = 16, kBustArm = 18, kBustMiddle = 0.65;
static const double kBustForward = 5.2, kBustBack = 4.4, kBustWiden = 4.2, kBustSink = 2.8, kBustUpper = 0.8, kBustHang = 2.4; // at 180 %; back: smaller
static const double kBustLow = 124, kBustHigh = 130.5, kBustUsual = 127.5; // the height of the most forward point: the bodies' range
inline double ease(double lo, double hi, double x) {
    const double t = std::clamp((x - lo) / (hi - lo), 0.0, 1.0);
    return t * t * (3 - 2 * t);
}
// A dome over a height: 1 at `at`, level there and at both ends, where it is 0.
inline double swell(double y, double low, double at, double high) {
    const double v = std::min(std::fabs(y - at) / (y > at ? high - at : at - low), 1.0);
    return (1 - v * v) * (1 - v * v) * (1 + v * v);
}
inline void breasts(Vec3 &o, double k, double at) {
    const double raise = std::max(0.0, at - 128), low = kBustFold + raise, high = kBustTop + raise; // a higher breast has its fold higher too
    if (k == 0 || o.z <= 2 || o.y <= 112 || o.y >= high || std::fabs(o.x) >= kBustArm)
        return;
    const double s = k / 0.8, y = o.y;
    const double dome = std::pow(swell(y, low, at, high), k > 0 && y > at ? kBustUpper : 1); // clothes hold it: fuller above
    auto across = [](double x) { return (kBustMiddle + (1 - kBustMiddle) * ease(0, kBustX, x)) * (1 - ease(kBustX, kBustSide, x)); };
    o.z += s * (k < 0 ? kBustBack : kBustForward) * across(std::fabs(o.x)) * dome * ease(2, 7, o.z);
    if (k < 0)
        return;
    // the whole breast grows outward as well as forward, its outer half (x 9) most, up to where the arm starts (x 18)
    o.x += (o.x < 0 ? -1 : 1) * s * kBustWiden * ease(0, 9, std::fabs(o.x)) * (1 - ease(9, kBustArm, std::fabs(o.x))) * dome * ease(2, 6, o.z);
    // the larger, the lower its most forward point (cup size charts); the
    // surface sinks as a whole, so its textures stay on it, but no more than there is room for
    const double wide = across(std::fabs(o.x)), sink = std::min(kBustSink, 0.4 * (at - low));
    o.y -= s * wide * ease(2, 7, o.z) * sink * ease(low, at, y) * (1 - ease(at, high, y));
    // what stands in front of the belly (its front: 10.2 in the middle, 6.5 at x 10 on every body) hangs, the
    // further in front the more: hung from the fold on, it stood out over the belly as a ledge
    const double front = o.z - (10.2 - 0.037 * o.x * o.x);
    o.y -= s * kBustHang * wide * ease(0.5, 7, front) * ease(112, low, o.y) * (1 - ease(low, 124.5, o.y));
}
// The buttocks: the same dome backward and a little outward, on one height (y 92: the bodies' own is 93 to 96, and skirts
// and gear hide it from a search), from under the waist (107.5) down into the thigh (72), fuller below.
static const double kHipAt = 92, kHipTop = 107.5, kHipFold = 72, kHipX = 6.5, kHipSide = 21, kHipMiddle = 0.8, kHipBack = 7, kHipWiden = 2, kHipLower = 0.75;
// The hips' sides: widest where the bodies are, running out over the thighs to the knee (a narrow band stood out as a point).
static const double kSideFold = 54, kSideAt = 86, kSideTop = 109;
inline void buttocks(Vec3 &o, double k) {
    if (k == 0 || o.z >= 1 || o.y >= kHipTop || o.y <= kHipFold)
        return;
    const double x = std::fabs(o.x), dome = std::pow(swell(o.y, kHipFold, kHipAt, kHipTop), o.y < kHipAt ? kHipLower : 1);
    const double in = ease(-1, 6, -o.z), back = ease(-1, 8, -o.z);
    o.z -= k * kHipBack * (kHipMiddle + (1 - kHipMiddle) * ease(0, kHipX, x)) * (1 - ease(kHipX, kHipSide, x)) * dome * back;
    o.x += (o.x < 0 ? -1 : 1) * k * kHipWiden * ease(0, 11, x) * (1 - ease(11, 24, x)) * dome * in;
}
// The height of a body's most forward breast point: the front outline (x 3 to 9) of its points evened over 5 units.
inline double bust_at(const std::vector<Vec3> &points) {
    double front[20] = {}, best = 0, at = kBustUsual; // y 117 to 137
    for (const Vec3 &p : points)
        if (std::fabs(p.x) >= 3 && std::fabs(p.x) <= 9 && p.y >= 117 && p.y < 137)
            front[(int)(p.y - 117)] = std::max(front[(int)(p.y - 117)], p.z);
    for (int i = 2; i < 18; i++) {
        const double sum = front[i - 2] + front[i - 1] + front[i] + front[i + 1] + front[i + 2];
        if (117.5 + i >= kBustLow && 117.5 + i <= kBustHigh && sum > best)
            best = sum, at = 117.5 + i;
    }
    return at;
}
// A bind-pose point of the body moved by the figure. No folds over kMin..kMax. `bust`: bust_at of the body.
inline Vec3 moved(const Vec3 &p, const Figure &f, double bust = kBustUsual) {
    Vec3 out = p;
    double hips = f.hips / 100.0 - 1;
    breasts(out, f.bust / 100.0 - 1, bust);
    const Vec3 o = out; // the waist grows round where the breast moved to: round where it was, both at their most folded over
    buttocks(out, hips);
    double waist = (f.waist / 100.0 - 1) * std::exp(-(o.y - kWaistY) * (o.y - kWaistY) / (2 * kWaistSpread * kWaistSpread)), side = hips / 3 * swell(p.y, kSideFold, kSideAt, kSideTop);
    out.x += o.x * waist + p.x * side, out.z += (o.z - kAxisZ) * waist;
    // thighs and calves: round each leg's flesh center line (kLegCX/CZ, from the leg skin; the bones run outside it) in
    // over y 63-76 and 30-36, the knee (y 54) by 0.8 of their mean, easing out by the hip (92) and ankle (14); toward the middle the growth fades to nothing at x 0 (the legs do not cross over)
    double thigh = f.thighs / 100.0 - 1, calf = f.calves / 100.0 - 1, knee = kKneeShare * (thigh + calf) / 2;
    const double at[7] = {0, calf, calf, knee, thigh, thigh, 0};
    double legs = 0, cx = kLegCX[6], cz = kLegCZ[6];
    for (int i = 0; i + 1 < 7; i++) // smoothstep from point to point; the center line straight between them
        if (p.y >= kLegY[i] && p.y < kLegY[i + 1]) {
            double u = (p.y - kLegY[i]) / (kLegY[i + 1] - kLegY[i]);
            legs = at[i] + (at[i + 1] - at[i]) * u * u * (3 - 2 * u);
            cx = kLegCX[i] + (kLegCX[i + 1] - kLegCX[i]) * u, cz = kLegCZ[i] + (kLegCZ[i + 1] - kLegCZ[i]) * u;
        }
    if (p.y < kLegY[0])
        cx = kLegCX[0], cz = kLegCZ[0];
    if (legs != 0) {
        double ax = p.x < 0 ? -cx : cx, dx = p.x - ax, inward = dx * ax < 0 ? std::min(std::fabs(p.x) / cx, 1.0) : 1;
        out.x += dx * legs * inward, out.z += (p.z - cz) * legs;
    }
    return out;
}
// A normal and its tangent turned as the surface at `p` turns: by the cofactors of the move's derivative and by the
// derivative itself (what was square to each other stays so). False where nothing turns.
template <class Move> bool turned(const Vec3 &p, const Move &to, double (&n)[3], double (&t)[3]) {
    const double h = 0.05;
    double d[3][3]; // the move's change along x, y and z
    for (int i = 0; i < 3; i++) {
        Vec3 a = p, b = p;
        (i == 0 ? a.x : i == 1 ? a.y : a.z) -= h, (i == 0 ? b.x : i == 1 ? b.y : b.z) += h;
        a = to(a), b = to(b);
        d[i][0] = (b.x - a.x) / (2 * h), d[i][1] = (b.y - a.y) / (2 * h), d[i][2] = (b.z - a.z) / (2 * h);
    }
    double out[3] = {0, 0, 0}, along[3] = {0, 0, 0};
    for (int i = 0; i < 3; i++)
        for (int c = 0; c < 3; c++) {
            const double *u = d[(i + 1) % 3], *v = d[(i + 2) % 3];
            out[c] += n[i] * (u[(c + 1) % 3] * v[(c + 2) % 3] - u[(c + 2) % 3] * v[(c + 1) % 3]);
            along[c] += t[i] * d[i][c];
        }
    auto set = [](double (&to)[3], const double (&from)[3]) {
        const double length = std::hypot(from[0], from[1], from[2]), was = std::hypot(to[0], to[1], to[2]);
        const double dot = from[0] * to[0] + from[1] * to[1] + from[2] * to[2];
        if (length < 1e-6 || was < 1e-6 || dot > 0.999995 * length * was)
            return false;
        for (int c = 0; c < 3; c++)
            to[c] = from[c] / length;
        return true;
    };
    const bool normal = set(n, out), tangent = set(t, along);
    return normal || tangent;
}
template <class T> T rd(const std::vector<uint8_t> &d, size_t at) {
    T v;
    memcpy(&v, d.data() + at, sizeof v);
    return v;
}
template <class T> void wr(std::vector<uint8_t> &d, size_t at, T v) { memcpy(d.data() + at, &v, sizeof v); }
// The offsets in the file of every vertex the model's meshes draw, each once; empty when it is not a MOD 0xd2 laid out as
// the game's (bones: 24 bytes, a 64-byte local and a 64-byte inverse bind matrix each; meshes: 48 bytes, vertex offset
// +0x10, stride +0xa, first index +0x18, index count +0x1c). Positions are three s16 at the start of a vertex.
inline std::set<size_t> model_vertices(const std::vector<uint8_t> &d) {
    std::set<size_t> out;
    if (d.size() < 0x70 || memcmp(d.data(), "MOD\0", 4) || rd<uint16_t>(d, 4) != 0xd2)
        return out;
    const size_t bones = rd<uint16_t>(d, 6), meshes = rd<uint16_t>(d, 8), bonesAt = rd<uint32_t>(d, 0x24), rows = rd<uint32_t>(d, 0x30),
                 vb = rd<uint32_t>(d, 0x34), ib = rd<uint32_t>(d, 0x38);
    if (!bones || (uint64_t)bonesAt + 152ull * bones > d.size() || (uint64_t)rows + 48ull * meshes > d.size() || vb > ib || ib > d.size())
        return out;
    for (size_t i = 0; i < meshes; i++) {
        const size_t o = rows + i * 48, stride = d[o + 10], off = rd<uint32_t>(d, o + 16), first = rd<uint32_t>(d, o + 24), n = rd<uint32_t>(d, o + 28);
        if (stride < 8 || (uint64_t)ib + ((uint64_t)first + n) * 2 > d.size())
            return {};
        for (size_t k = 0; k < n; k++) {
            const uint64_t at = (uint64_t)vb + off + (uint64_t)rd<uint16_t>(d, ib + (first + k) * 2) * stride;
            if (at + stride > ib)
                return {};
            out.insert((size_t)at);
        }
    }
    return out;
}
// The vertex formats of the drawn body and clothes meshes with a normal at +8 (three bytes, 127 is 0) and where their
// tangent is (surveyed 2026-12-25); the shadow meshes have none.
struct NormalFormat {
    uint32_t format;
    int tangent;
};
static const NormalFormat kNormalFormats[] = {{0x14d40020, 12}, {0x64593023, 12}, {0xa8fab018, 12}, {0xc31f201c, 12}, {0xd877801b, 12}, {0xbb424024, 32}};
// The normals and tangents turned with the surface by the move `to`, or a grown part is lit as before; `place` gives a
// vertex's point as it was. `model` has parsed (model_vertices).
template <class Place, class Move> void turn_normals(std::vector<uint8_t> &model, const Place &place, const Move &to) {
    const size_t meshes = rd<uint16_t>(model, 8), rows = rd<uint32_t>(model, 0x30), vb = rd<uint32_t>(model, 0x34), ib = rd<uint32_t>(model, 0x38);
    std::set<size_t> done;
    for (size_t i = 0; i < meshes; i++) {
        const size_t o = rows + i * 48, stride = model[o + 10], off = rd<uint32_t>(model, o + 16), first = rd<uint32_t>(model, o + 24), count = rd<uint32_t>(model, o + 28);
        const uint32_t format = rd<uint32_t>(model, o + 20);
        const auto known = std::find_if(std::begin(kNormalFormats), std::end(kNormalFormats), [&](const NormalFormat &f) { return f.format == format; });
        if (known == std::end(kNormalFormats) || stride < (size_t)known->tangent + 4)
            continue;
        for (size_t k = 0; k < count; k++) {
            const size_t at = vb + off + (size_t)rd<uint16_t>(model, ib + (first + k) * 2) * stride;
            if (!done.insert(at).second)
                continue;
            uint8_t *n = &model[at + 8], *t = &model[at + (size_t)known->tangent];
            double normal[3], tangent[3];
            for (int a = 0; a < 3; a++)
                normal[a] = n[a] / 127.0 - 1, tangent[a] = t[a] / 127.0 - 1;
            if (!turned(place(at), to, normal, tangent))
                continue;
            for (int a = 0; a < 3; a++)
                n[a] = (uint8_t)std::clamp(std::nearbyint((normal[a] + 1) * 127), 0.0, 254.0), t[a] = (uint8_t)std::clamp(std::nearbyint((tangent[a] + 1) * 127), 0.0, 254.0);
        }
    }
}
// The body model reshaped in place: only its vertices change, so a loaded model takes another shape by its vertices alone
// (live_shape.cpp). Positions are signed s16 steps from the box minimum, which every inverse bind translation holds: the
// box stays and a vertex may go behind it. False when the model does not parse or a vertex would leave the s16 range
// (the model is then not to be used).
inline bool shape(std::vector<uint8_t> &model, const Figure &f) {
    const std::set<size_t> vertices = model_vertices(model);
    if (vertices.empty())
        return false;
    const double step = rd<float>(model, rd<uint32_t>(model, 0x24) + 88 * (size_t)rd<uint16_t>(model, 6)) / 32767.0;
    if (!(step > 0 && step < 1))
        return false;
    const double lo[3] = {rd<float>(model, 0x50), rd<float>(model, 0x54), rd<float>(model, 0x58)};
    auto place = [&](size_t at) { return Vec3{lo[0] + rd<int16_t>(model, at) * step, lo[1] + rd<int16_t>(model, at + 2) * step, lo[2] + rd<int16_t>(model, at + 4) * step}; };
    std::vector<Vec3> points;
    for (size_t at : vertices)
        points.push_back(place(at));
    const double bust = bust_at(points);
    const auto move = [&](const Vec3 &p) { return moved(p, f, bust); };
    turn_normals(model, place, move); // from the positions as they were
    for (size_t at : vertices) {
        const Vec3 to = move(place(at));
        const double xyz[3] = {to.x, to.y, to.z};
        for (int a = 0; a < 3; a++) {
            const double q = std::nearbyint((xyz[a] - lo[a]) / step);
            if (q < -0x8000 || q > 0x7fff)
                return false;
            wr<int16_t>(model, at + a * 2, (int16_t)q);
        }
    }
    return true;
}
// Where a model file's vertex buffer is (+0x34 on, +0x18 bytes) and its counts, as the game's loaded model keeps them.
struct VertexBlock {
    size_t at = 0;
    uint32_t bytes = 0, vertices = 0, indices = 0;
};
inline VertexBlock vertex_block(const std::vector<uint8_t> &model) { // none (0 bytes) when the model does not parse
    VertexBlock b;
    if (!model_vertices(model).empty() && rd<uint32_t>(model, 0x34) + (uint64_t)rd<uint32_t>(model, 0x18) <= model.size())
        b.at = rd<uint32_t>(model, 0x34), b.bytes = rd<uint32_t>(model, 0x18), b.vertices = rd<uint32_t>(model, 0xc), b.indices = rd<uint32_t>(model, 0x10);
    return b;
}
// A costume archive (the game's, a mod's, a select screen's) with its body model reshaped and every other entry as it was;
// empty when it has no body model this can shape.
inline std::vector<uint8_t> shaped_archive(const std::vector<uint8_t> &arc, const Figure &f) {
    const std::vector<ArcEntry> entries = arc_entries(arc.data(), arc.size());
    const ArcEntry *body = arc_main_model(entries);
    std::vector<uint8_t> model;
    if (!body || !(body->packed == body->size ? (model.assign(arc.data() + body->offset, arc.data() + body->offset + body->size), true) : zlib_inflate(arc.data() + body->offset, body->packed, body->size, model)) ||
        model.size() != body->size || !shape(model, f))
        return {};
    const std::vector<uint8_t> packed = zlib_stored(model);
    std::vector<ArcPiece> pieces;
    for (const ArcEntry &e : entries)
        pieces.push_back({e, arc.data()});
    ArcPiece &made = pieces[(size_t)(body - entries.data())];
    made.entry.offset = 0, made.entry.packed = packed.size(), made.archive = packed.data();
    return arc_write(pieces);
}

} // namespace figure
