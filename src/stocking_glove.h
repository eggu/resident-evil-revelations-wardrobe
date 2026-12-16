// Gloves up the arm: a body stocking with short sleeves (or none) and covered hands wears gloves; StockingSpec::
// gloveLength (a spec's "g=") lets them reach up the arm past the wrist, wrist length (0) to just below the sleeve's end
// (or the armhole). The glove's top is a cut across the arm at a place along it (armpos.z, model units from the armhole,
// as the sleeve's end), hemmed inside as the sleeve's: the body's arm keeps its fabric up to the sleeve's end and again
// from the glove's top, bare between. Past the wrist the glove is the hands' maps, whole without a hem at the wrist (as
// hands joined to whole sleeves): its top stays above the wrist's edge all round with its hem (the edge is not square
// to the arm: Tribal's runs 42.97..44.70 along it), else it ends at the wrist as before. Pure: tests/test_stocking_glove.cpp.
#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace stocking_glove {
constexpr float kNone = 1e9f;       // no top on the arm: the glove ends at the wrist (glove_hem.z)
constexpr float kLow = 0, kHigh = 1; // the spec's range: the share of the arm (wrist to armhole) the glove reaches up
constexpr float kGap = 2.0f;        // model units of bare arm at least between the sleeve's end and the glove's top
constexpr float kWristClear = 0.5f; // model units at least between the top's hem and the wrist's edge

// How far inside the body's fabric a place `along` the arm is (below 0: outside, bare): the sleeve's up to
// `sleeveCut`, the glove's from `top`. With top kNone the sleeve's alone, as before gloves reached up the arm.
inline float arm_inside(float along, float sleeveCut, float top) { return std::max(sleeveCut - along, along - top); }

// The gloves' own look (StockingSpec::gloveLook): its share (0..1) of a texel, the rest the body's look. On the
// hands' data (`handsJob`) the hands are the glove's (no armpos.z: from the wrist on), and so on the body's data none
// is; a texel on the arm (`onArm`, armpos.z `along`) is the glove's past the middle of the bare gap (kGap at least)
// below the glove's top, `soft` model units wide, so the change lies where neither look shows and the glove's top
// keeps its hem in its own look. With hands joined to whole sleeves or a glove at the wrist (top kNone) the arm is the
// body's: the look changes at the wrist.
inline float look_share(bool onArm, float along, float top, bool handsJob, float soft) {
    if (!onArm)
        return handsJob ? 1.0f : 0.0f;
    if (!(top < kNone / 2))
        return 0;
    return std::clamp(0.5f + (along - (top - kGap / 2)) / std::max(soft, 1e-4f), 0.0f, 1.0f);
}

// The wrist's lowest edge along the arm (the body's wrist_hem.z, foot_hem.z's format: 1 + (inside + 0.5) * 64, and
// armpos.z's u16: (along + 32) * 256, 0 off the stocking), over `texels`; 0 when no texel has both.
inline float wrist_low(const uint8_t *armpos, const uint8_t *wristHem, size_t texels) {
    float low = 0;
    bool found = false;
    for (size_t i = 0; i < texels; i++) {
        unsigned a = armpos[i * 2] | armpos[i * 2 + 1] << 8;
        if (!a || !wristHem[i])
            continue;
        float edge = a / 256.0f - 32 + (wristHem[i] - 1) / 64.0f - 0.5f;
        low = found ? std::min(low, edge) : edge, found = true;
    }
    return found ? low : 0;
}

// The glove's top along the arm for a spec's `length` (kLow..kHigh): from the wrist (`armLength` along, [Body]
// ArmLength) up that share of the arm, no lower than above the wrist's lowest edge (`wristLow`) by the hem
// (`hemSize`) and kWristClear, no higher than kGap below the sleeve's end (`sleeveCut`, kNone or above with whole
// sleeves). kNone (the wrist glove) at length 0, without the arm's measures, or with no room between the two.
inline float glove_top(float length, float armLength, float wristLow, float sleeveCut, float hemSize) {
    if (!(length > 0) || !(armLength > 0) || !(wristLow > 0) || !(sleeveCut < kNone / 2))
        return kNone;
    float lowest = wristLow - std::max(hemSize, 0.0f) - kWristClear, highest = sleeveCut + kGap;
    if (highest > lowest)
        return kNone;
    return std::clamp(armLength * (1 - std::min(length, kHigh)), highest, lowest);
}
} // namespace stocking_glove
