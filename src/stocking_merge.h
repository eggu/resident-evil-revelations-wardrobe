// A footed stocking's feet on a texture the body stocking paints too (Tribal: both on her skin, pl1200_14Skin): the
// feet are made on the costume's own skin (tools/stocking_feet.py's data, _stockings\feet) and their blocks put into
// the body's maps. Covered hands on the body's texture (Excella's, em8500_02: tools/stocking_hands.py's data,
// _stockings\hands) the same way, their blocks those holding a texel of its merge.z (the hands and a unit of the
// forearm, whose coordinates are the body's: the blocks round the wrist match). Generating the feet over the body's maps instead re-encoded every body block (DXT: up to 17/255 off
// in the specular map, host check); a block copy leaves the body's bytes as they were. Pure code:
// tests/test_stocking_tiles.cpp.
#pragma once
#include <cstring>
#include <vector>
#include "arc.h"
#include "stocking_tiles.h"

// The folder of a look's skin maps: the body's with the feet's and/or the hands' merged (hands on the body's texture),
// either alone, or none.
inline const char *skin_maps(bool body, bool feet, bool hands = false) { return body && (feet || hands) ? "skin" : body ? "body" : feet ? "feet" : ""; }

// The parts beside the legs whose own textures a look puts its maps on: the body, the feet, the hands of their own (on
// the body's texture they go with it).
struct SkinParts {
    bool body = false, feet = false, hands = false;
};
// What putting a look on does to them: `off` (ours on, not wanted now) get their own textures back first, then `on`
// get the look's maps. `shown` is what the live textures hold now (stockings.cpp asks their sources), not a remembered
// flag: a rescan of the costumes made the layers anew with such flags cleared, and the next look without a body (or
// without hands) then left the body's and the hands' maps on.
struct SkinPlan {
    SkinParts off, on;
};
inline SkinPlan skin_plan(const SkinParts &shown, const SkinParts &want) {
    SkinPlan p;
    p.on = want;
    p.off.body = shown.body && !want.body, p.off.feet = shown.feet && !want.feet, p.off.hands = shown.hands && !want.hands;
    return p;
}

// Why a variant gets no body (or feet) stocking from data made for the original costume: empty when it fits or when there
// is no such data. `fits`: the variant's mesh on that texture is the original's (stocking_model::compatible);
// `readable`: its own textures of it could be read.
inline const char *skin_off_reason(bool data, bool fits, bool readable, bool feet) {
    if (!data || (fits && readable))
        return "";
    if (!fits)
        return feet ? "This mod's feet differ from the original costume's, which the stocking's feet are made for."
                    : "This mod's body differs from the original costume's, which the body stocking is made for.";
    return "This mod's skin textures could not be read.";
}
// The coverage mask of a coord.z (0..255 a texel), row by row; empty when it does not read.
inline std::vector<uint8_t> coord_mask(const stocking_tiles::Coords &c) {
    std::vector<uint8_t> out((size_t)c.width * c.height);
    stocking_tiles::CoordReader rows(c);
    stocking_tiles::CoordRow row;
    for (int y = 0; y < c.height; y++) {
        if (!rows.row(y, row))
            return {};
        for (int x = 0; x < c.width; x++)
            out[(size_t)y * c.width + x] = (uint8_t)(row.mask[x] * 255 + 0.5f);
    }
    return out;
}

// `base` (a TEX) with every 4x4 block, at every mip level, that holds a texel of `mask` (mw x mh, any size: scaled to
// each level) taken from `over`; both the same size, format (DXT1/DXT5) and levels. False (out untouched) otherwise.
// ponytail: a low mip's block that mixes both takes over's (a few blocks from 1/8 size down on Tribal).
inline bool tex_merge_blocks(const std::vector<uint8_t> &base, const std::vector<uint8_t> &over, const std::vector<uint8_t> &mask, int mw, int mh,
                             std::vector<uint8_t> &out) {
    TexInfo a, b;
    if (!tex_parse(base.data(), base.size(), a) || !tex_parse(over.data(), over.size(), b) || a.width != b.width || a.height != b.height ||
        a.format != b.format || a.mips != b.mips || a.offsets != b.offsets || (a.format != 0x31545844 && a.format != 0x35545844) || mw < 1 || mh < 1 ||
        mask.size() != (size_t)mw * mh)
        return false;
    out = base;
    size_t blockBytes = a.format == 0x31545844 ? 8 : 16;
    for (int level = 0; level < a.mips; level++) {
        int lw = std::max(1, a.width >> level), lh = std::max(1, a.height >> level), bw = (lw + 3) / 4, bh = (lh + 3) / 4;
        std::vector<uint8_t> take((size_t)bw * bh);
        for (int y = 0; y < mh; y++)
            for (int x = 0; x < mw; x++)
                if (mask[(size_t)y * mw + x])
                    take[(size_t)((int64_t)y * lh / mh / 4) * bw + (int64_t)x * lw / mw / 4] = 1;
        for (size_t k = 0; k < take.size(); k++)
            if (take[k])
                memcpy(out.data() + a.offsets[level] + k * blockBytes, over.data() + b.offsets[level] + k * blockBytes, blockBytes);
    }
    return true;
}
