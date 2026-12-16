// A body stocking's neckline other than the plain one (the neck's edge, hemmed): a round (scoop) neck, a V neck, a
// halter neck, a camisole and a tube top. Each is a signed distance per texel (model units, above 0 inside the fabric)
// from what the body data already holds (tools/stocking_body.py): the coordinate map's length (the height on the
// torso, the way down from the neck on the shoulders' tops), its turn (0.5 at the front, 0 the back) and radius,
// armpos.z (|x| less the armhole's) and neck_hem.z (the distance from the neck's edge). The generator
// (stockings_gen.h) cuts the stocking off where it is below 0 and hems it there; nothing here depends on the texture's
// islands, so the cut runs on across their seams, and |x| makes it left/right symmetric. A halter's band lies below the
// neck's edge (the head's mesh covers the body's texture near it), hemmed at its top as at its bottom (NeckEdge).
// Pure: tests/test_stocking_neckline.cpp.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>
#include <vector>

namespace stocking_neckline {
enum Kind { Crew = 0, Round, Vee, Halter, Cami, Tube, Kinds };
// A kind's further numbers after its value (n=<key>,<value>,<extra>...): a V's width (its half width at the neck's
// base), sleeveless tops' heights at the front and at the back (model units below the armpit, below 0
// above it): from high on the chest and the upper back (4 above the armpit) to about the bottom of the ribs (16 below;
// the navel is about 24 below on the three bodies). The fallbacks are the shapes' numbers before they could change.
struct ExtraInfo {
    const char *label;
    float low, high, fallback;
};
constexpr int kExtras = 2;
constexpr float kHeightLow = -4, kHeightHigh = 16;
struct KindInfo {
    const char *key, *label, *value; // spec key (n=<key>), panel name, what the value is
    float low, high, fallback;
    bool sleeves; // may have sleeves (else sleeveless, its armholes the neckline's own)
    int extras;   // how many of `extra` it has
    ExtraInfo extra[kExtras];
};
inline constexpr KindInfo kKinds[Kinds] = {
    {"", "crew (at the neck)", "", 0, 0, 0, true, 0, {}},
    {"round", "round (scoop)", "neckline size", 0, 1, 0.5f, true, 0, {}},
    {"v", "V neck", "V depth", 0, 1, 0.4f, true, 1, {{"V width", 4, 12, 7}}},
    {"halter", "halter", "neck band", 0.6f, 3, 1.5f, false, 2, {{"front height", kHeightLow, kHeightHigh, 8}, {"back height", kHeightLow, kHeightHigh, 8}}},
    {"cami", "camisole", "strap width", 0.4f, 2.5f, 0.8f, false, 2, {{"front height", kHeightLow, kHeightHigh, 5}, {"back height", kHeightLow, kHeightHigh, 7}}},
    {"tube", "tube top", "front height", kHeightLow, kHeightHigh, 5, false, 1, {{"back height", kHeightLow, kHeightHigh, 7}}},
};
// A kind's extras at their fallbacks (0 past its count).
inline void extras_default(int kind, float out[kExtras]) {
    for (int e = 0; e < kExtras; e++)
        out[e] = kind > 0 && kind < Kinds && e < kKinds[kind].extras ? kKinds[kind].extra[e].fallback : 0;
}
// How many of a kind's numbers a spec writes: the value, then its extras up to the last one not at its fallback (the
// value written whenever an extra is); 0 when all are at their fallbacks.
inline int numbers_written(int kind, float value, const float extra[kExtras]) {
    if (kind < 1 || kind >= Kinds)
        return 0;
    const KindInfo &k = kKinds[kind];
    for (int e = k.extras - 1; e >= 0; e--)
        if (extra[e] != k.extra[e].fallback)
            return 2 + e;
    return value != k.fallback ? 1 : 0;
}
inline int kind_of(const char *key, size_t length) {
    for (int k = 1; k < Kinds; k++)
        if (std::string_view(kKinds[k].key) == std::string_view(key, length))
            return k;
    return -1;
}

// The body's landmarks, in the coordinate map's lengths and |x| (model units), found in its data (marks()).
struct Marks {
    float armX = 16.5f;  // the armhole's |x| (armpos.z is |x| less it)
    float pit = 134;     // the armpit: the lowest the armhole's ring reaches
    float neck = 142;    // the neck's base at the front: the highest the front reaches 5 units out from the middle
    float navel = 110;   // just above the navel ([Body] Navel in stockings.ini; else pit - 24)
};
// One texel's place.
struct Place {
    float length, x, turn, radius; // x: |x|; turn as coord.z's
    float neck = 100;              // the distance from the neck's edge (neck_hem.z), 100 where it has none
    float neckFar = 100;           // the same estimated from the length (NeckEdge, a halter's), 100 without
    float strapX = 0;              // a camisole's strap's middle (|x|) at its length on its side (StrapLine), 0: strap_x()
};

// neck_hem.z holds the distance from the neck's edge only up to kNeckCoded (hem_code's range), and the edge itself
// zigzags along the mesh's triangles. A halter's band goes by a smooth estimate instead: the edge's height (length +
// distance) along the turn, measured where both are known (kNeckFitFrom on, the neck's lower part, where the length
// runs on round the shoulders as the distance does), less the length. Turn in kBins bins round the body, the median
// of each, empty bins from their nearest, a 1-2-1 smoothing, linear between the bins' middles.
constexpr float kNeckCoded = 3.45f, kNeckFitFrom = 2.0f;
struct NeckEdge {
    static constexpr int kBins = 32;
    std::vector<float> samples[kBins];
    float at[kBins] = {};
    bool ready = false;
    static int bin(float turn) { return std::clamp((int)(turn * kBins), 0, kBins - 1); }
    void add(float turn, float length, float distance) {
        if (distance >= kNeckFitFrom && distance <= kNeckCoded)
            samples[bin(turn)].push_back(length + distance);
    }
    bool finish() { // false without any samples
        bool any = false;
        for (int b = 0; b < kBins; b++)
            if (!samples[b].empty()) {
                std::vector<float> &v = samples[b];
                std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end());
                at[b] = v[v.size() / 2], any = true;
            }
        for (int b = 0; any && b < kBins; b++) // an empty bin: its nearest filled one round the body
            for (int d = 1; samples[b].empty() && d <= kBins / 2; d++) {
                int l = (b - d + kBins) % kBins, r = (b + d) % kBins;
                if (!samples[l].empty() || !samples[r].empty()) {
                    at[b] = !samples[l].empty() ? at[l] : at[r];
                    break;
                }
            }
        float raw[kBins];
        std::copy(at, at + kBins, raw);
        for (int b = 0; b < kBins; b++)
            at[b] = (raw[(b + kBins - 1) % kBins] + 2 * raw[b] + raw[(b + 1) % kBins]) / 4;
        for (auto &v : samples)
            std::vector<float>().swap(v);
        return ready = any;
    }
    float edge(float turn) const { // the edge's height at a turn
        float f = turn * kBins - 0.5f, lower = std::floor(f), t = f - lower;
        int a = ((int)lower % kBins + kBins) % kBins, b = (a + 1) % kBins;
        return at[a] + (at[b] - at[a]) * t;
    }
};
// The distance from the neck's edge a halter's band goes by: the estimate, neck_hem.z's without one.
inline float neck_distance(const Place &p) { return p.neckFar < 100 ? p.neckFar : p.neck; }

// Shape numbers (model units), fitted on Sheva's Tribal and Clubbin and Excella's bodies (host previews).
constexpr float kNeckX = 5;                       // marks(): the neck's base where the front is this far out
constexpr float kRoundWidth[2] = {7.5f, 12};      // round: half its width at the neck's base, size 0..1
constexpr float kRoundFront[2] = {4, 14};         // its depth at the front below the neck's base
constexpr float kRoundBack[2] = {1.5f, 6};        // and at the back
constexpr float kVeeWidth = 7, kVeeShallow = 5;   // V: half its width at the neck's base (the spec's; this by
                                                  // default); its point at depth 0
constexpr float kVeeBack = 2.5f;                  // its back: a shallow round one as wide (so that the front's and
                                                  // the back's edges meet over the shoulders in one line)
constexpr float kHalterNeckX = 3.5f;              // halter: the front panel's half width under the band
constexpr float kHalterSideX = 12;                // ... and where it meets the line round the back
constexpr float kHalterBelowPit = 8;              // that line (the back open above it): below the armpit (by default)
constexpr float kHalterBandTop = 1.6f;            // the band's top below the neck's edge (neck_distance)
constexpr float kHalterEdgeClear = 1;             // ... and at least this far below the edge itself (neck_hem.z)
constexpr float kHalterPanelMin = 3;              // the line at least this far below the front panel's top
constexpr float kHalterSide[2] = {0.6f, 0.5f};    // the front panel's sides (turn from the front, 0..1); with a
                                                  // higher front (1 unit or more) under the arm, where its line slopes
constexpr float kHalterSlope[2] = {0.5f, 0.75f};  // a higher front's line round the back: the front height to the side
                                                  // under the arm, a straight slope down to the back height behind it
                                                  // (turn from the front; the side's own width), the back height on
constexpr float kCamiFrontBelowPit = 5, kCamiBackBelowPit = 7; // camisole: its top edge, below the armpit (by default)
constexpr float kCamiStrapMid = 8.5f, kCamiStrapIn = 4.5f; // its straps' middle: halfway between this far out from
                                                  // the middle and this far in from the armhole, straight down
constexpr float kStrapTurn = 0.28f;               // ... further in where the body is narrower than that this far round
                                                  // from the front (or the back), so that they stay on it down to the
                                                  // top edge (StrapLine)
constexpr float kStrapFrom = 4;                   // ... from this far below the armpit down (above it: straight)

inline float smooth01(float x) {
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3 - 2 * x);
}
// 1 at the front, 0 at the back, a smooth step over the sides.
inline float front_weight(float turn) { return smooth01((0.62f - std::fabs(turn - 0.5f) * 2) / 0.24f); }
// A halter's line round the back where the front is higher: 1 (the front height) to the side under the arm, 0 (the
// back's) behind it, straight between them (kHalterSlope): a slanted line from under the arm down to the back height,
// its hem with it. Never below front_weight (so a lower front's line keeps it).
inline float halter_weight(float turn) {
    return std::clamp((kHalterSlope[1] - std::fabs(turn - 0.5f) * 2) / (kHalterSlope[1] - kHalterSlope[0]), 0.0f, 1.0f);
}
// A camisole's straps' middle (|x|) where the body is wide enough (from the middle).
inline float strap_x(float armX) { return (kCamiStrapMid + armX - kCamiStrapIn) / 2; }

// A camisole's straps' middle down the front and the back: strap_x() down to kStrapFrom below the armpit, then no
// further out than the body's |x| kStrapTurn round from the front (the back) at each length (so a low top edge still
// meets them on the front, not round the side), never back out lower down. Lengths in 1-unit bins, the median of
// each, a 1-2-1 smoothing of the filled ones; linear between the bins' middles.
struct StrapLine {
    static constexpr int kBins = 256; // lengths 0..256
    std::vector<float> samples[2][kBins];
    float at[2][kBins] = {};
    bool ready = false;
    static int bin(float length) { return std::clamp((int)std::floor(length), 0, kBins - 1); }
    void add(float length, float x, float turn) { // a torso texel's
        float d = std::fabs(turn - 0.5f) * 2;
        for (int s = 0; s < 2; s++)
            if (std::fabs(d - (s ? 1 - kStrapTurn : kStrapTurn)) < 0.03f)
                samples[s][bin(length)].push_back(x);
    }
    void finish(float armX, float pit) {
        float wide = strap_x(armX), from = pit - kStrapFrom;
        for (int s = 0; s < 2; s++) {
            float median[kBins];
            for (int b = 0; b < kBins; b++) {
                std::vector<float> &v = samples[s][b];
                median[b] = -1;
                if (!v.empty()) {
                    std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end());
                    median[b] = v[v.size() / 2];
                }
            }
            float x = wide;
            for (int b = kBins - 1; b >= 0; b--) { // down from the top
                if (b + 0.5f < from && median[b] >= 0) {
                    float sum = 2 * median[b], weight = 2;
                    for (int n : {b - 1, b + 1})
                        if (n >= 0 && n < kBins && median[n] >= 0)
                            sum += median[n], weight += 1;
                    x = std::min(x, sum / weight);
                }
                at[s][b] = x;
            }
            for (auto &v : samples[s])
                std::vector<float>().swap(v);
        }
        ready = true;
    }
    float middle(float length, float turn) const { // the strap's |x| at a length on a texel's side (front or back)
        int s = std::fabs(turn - 0.5f) * 2 > 0.5f;
        float f = std::clamp(length - 0.5f, 0.0f, kBins - 1.0f), lower = std::floor(f);
        int a = (int)lower, b = std::min(a + 1, kBins - 1);
        return at[s][a] + (at[s][b] - at[s][a]) * (f - lower);
    }
};

// Outside a scoop cut down from `top` (removed: x < width * profile((top - length) / depth), above `top` x < width):
// round, a quarter ellipse; else a V's straight sides meeting at depth.
inline float scoop(float length, float x, float top, float width, float depth, bool round) {
    float v = std::max(top - length, 0.0f);
    if (v <= 0)
        return x - width;
    if (round) {
        float f = (x / width) * (x / width) + (v / depth) * (v / depth) - 1;
        float g = 2 * std::hypot(x / (width * width), v / (depth * depth));
        return f / std::max(g, 1e-3f);
    }
    float k = width / depth, line = (x - width * (1 - v / depth)) / std::sqrt(1 + k * k);
    return v > depth ? std::max(line, v - depth) : line;
}

inline float top_edge_distance(const Place &p, const Marks &m, float frontBelow, float backBelow) {
    float wf = front_weight(p.turn);
    return (m.pit - frontBelow) * wf + (m.pit - backBelow) * (1 - wf) - p.length;
}

// A camisole's parts at a place: how far below its top edge, how far inside a strap (the strap's half width less the
// way from its middle).
inline void cami_parts(float value, const Place &p, const Marks &m, float frontBelow, float backBelow, float &below, float &strap) {
    float middle = p.strapX > 0 ? p.strapX : strap_x(m.armX);
    below = top_edge_distance(p, m, frontBelow, backBelow);
    strap = std::clamp(value, kKinds[Cami].low, kKinds[Cami].high) / 2 - std::fabs(p.x - middle);
}

// The signed distance (above 0: the fabric) of a place for a neckline. Arms (x past the armhole) are off for the
// sleeveless kinds; the round and V necks leave them to the sleeves' own cut.
// `extra`: the kind's further numbers (KindInfo::extra; clamped to their ranges), null for their fallbacks.
inline float distance(int kind, float value, const Place &p, const Marks &m, const float *extra = nullptr) {
    float wf = front_weight(p.turn), along = p.x - m.armX;
    auto more = [&](int e) {
        const ExtraInfo &x = kKinds[kind].extra[e];
        return extra ? std::clamp(extra[e], x.low, x.high) : x.fallback;
    };
    switch (kind) {
    case Round: {
        float s = std::clamp(value, 0.0f, 1.0f);
        float width = kRoundWidth[0] + (kRoundWidth[1] - kRoundWidth[0]) * s;
        float front = kRoundFront[0] + (kRoundFront[1] - kRoundFront[0]) * s, back = kRoundBack[0] + (kRoundBack[1] - kRoundBack[0]) * s;
        return scoop(p.length, p.x, m.neck, width, front * wf + back * (1 - wf), true);
    }
    case Vee: { // the V's point from just below the neck's base down to just above the navel; its width the back's too
        float depth = kVeeShallow + std::max(m.neck - m.navel - kVeeShallow, 0.0f) * std::clamp(value, 0.0f, 1.0f);
        float width = more(0);
        float v = scoop(p.length, p.x, m.neck, width, depth, false), back = scoop(p.length, p.x, m.neck, width, kVeeBack, true);
        return v * wf + back * (1 - wf);
    }
    case Halter: { // a band round the neck's base, a front panel narrowing up to it, the back open down to the line
        // The band: from kHalterBandTop below the neck's edge (on the body's texture all round, clear of the head's
        // mesh over its edge) down its height. The line round the back (the back open above it) at the front height
        // where it meets the front panel, the back height at the back, a smooth step between them over the sides
        // (front_weight's); a higher front's height to the side under the arm, where the panel then stops, and a
        // straight slope down to the back height behind it (halter_weight's; the higher of the two); at most
        // kHalterPanelMin below the panel's top.
        float band = std::clamp(value, kKinds[Halter].low, kKinds[Halter].high), fromEdge = neck_distance(p);
        float top = m.neck + 1, front = std::min(m.pit - more(0), top - kHalterPanelMin), back = std::min(m.pit - more(1), top - kHalterPanelMin);
        float line = front, span = top - line, widen = kHalterSideX - kHalterNeckX, around = std::max(back + (front - back) * wf, back + (front - back) * halter_weight(p.turn));
        float t = std::clamp((top - p.length) / span, 0.0f, 1.0f), edge = kHalterNeckX + widen * t * t, slope = 2 * widen * t / span;
        if (p.length < line) // on down past the line along its tangent
            edge = kHalterSideX + (line - p.length) * 2 * widen / span, slope = 2 * widen / span;
        float diagonal = (edge - p.x) / std::sqrt(1 + slope * slope);
        float side = kHalterSide[0] + (kHalterSide[1] - kHalterSide[0]) * std::clamp(front - back, 0.0f, 1.0f);
        float facing = (side - std::fabs(p.turn - 0.5f) * 2) * 3.14159265f * p.radius; // the front panel stops at the sides
        float panel = std::max(std::min(diagonal, facing), around - p.length);
        float below = std::min(fromEdge - kHalterBandTop, p.neck - kHalterEdgeClear); // its top, clear of the edge itself
        return std::min(std::min(std::max(kHalterBandTop + band - fromEdge, panel), below), -along);
    }
    case Cami: { // a straight top edge (a little lower at the back) and two straps straight down over the shoulders
        float below, strap;
        cami_parts(value, p, m, more(0), more(1), below, strap);
        return std::min(std::max(below, strap), -along);
    }
    case Tube:
        return std::min(top_edge_distance(p, m, std::clamp(value, kHeightLow, kHeightHigh), more(0)), -along);
    default:
        return 1e9f;
    }
}

// The landmarks from samples of the body's data: every texel's armpos (|x| less the armhole's), those on the
// armhole's ring's (armpos within 0.6 inside it) lengths, those at the front kNeckX out (lengths). `navel` 0: from
// the armpit. False when a sample set is empty.
inline float percentile(std::vector<float> v, float share) {
    size_t at = (size_t)std::lround(std::clamp(share * (v.size() - 1), 0.0f, (float)(v.size() - 1)));
    std::nth_element(v.begin(), v.begin() + at, v.end());
    return v[at];
}
inline bool marks(float minAlong, const std::vector<float> &ring, const std::vector<float> &frontNeck, float navel, Marks &out) {
    if (ring.empty() || frontNeck.empty() || !(minAlong < 0))
        return false;
    Marks m;
    m.armX = -minAlong, m.pit = percentile(ring, 0.02f), m.neck = percentile(frontNeck, 0.99f);
    m.navel = navel > 0 ? navel : m.pit - 24;
    out = m;
    return true;
}
// Whether a texel counts towards marks(): on the ring, at the front kNeckX out (turn as coord.z's).
inline bool on_ring(float along) { return along > -0.6f && along <= 0; }
inline bool at_front_neck(float x, float turn) { return std::fabs(x - kNeckX) < 0.4f && std::fabs(turn - 0.5f) * 2 < 0.2f; }

// A hem map's value (foot_hem.z's format: 1 + (distance inside + 0.5) * 64 within -0.5..3.45, else 0) and back.
inline uint8_t hem_code(float inside) {
    return inside >= -0.5f && inside <= 3.45f ? (uint8_t)std::lround(1 + (inside + 0.5f) * 64) : 0;
}
inline float hem_inside(uint8_t code) { return code ? (code - 1) / 64.0f - 0.5f : 1e9f; }
// The hem's distance (hem_code's) for a place: its neckline distance, but a camisole's straps all hem (the hem's look
// across them: their edges' as a hem's, at most `inner` inside, where the hem is whole, in their middle).
inline float hem_distance(int kind, float value, const Place &p, const Marks &m, const float *extra, float inner) {
    float d = distance(kind, value, p, m, extra);
    if (kind != Cami || d <= 0)
        return d;
    const ExtraInfo *x = kKinds[Cami].extra;
    float below, strap;
    cami_parts(value, p, m, extra ? std::clamp(extra[0], x[0].low, x[0].high) : x[0].fallback,
               extra ? std::clamp(extra[1], x[1].low, x[1].high) : x[1].fallback, below, strap);
    return strap > below ? std::min(d, inner) : d; // a strap's (else the top edge's, as before)
}
// Two edges' hems as the nearest one's (the generator's other hems merge by the larger value, which is the farther).
inline uint8_t hem_nearest(uint8_t code, float inside) { return hem_code(std::min(hem_inside(code), inside)); }
} // namespace stocking_neckline
