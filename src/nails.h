// Hides nails that are meshes of their own (Excella's long nails over her fingertips) while a body stocking covers the
// hands: painted over by the glove they sat on top of it. As the glasses (glasses.h), every strip index of such a mesh
// becomes its first, so it draws nothing; the model keeps its layout. Sheva's nails are painted on her hand textures
// (Tribal, Clubbin: no fingertip mesh of their own), which the nail colour part leaves while the hands are covered
// (parts.h part_under_glove). Pure, for tests/test_nails.cpp.
#pragma once
#include <string>
#include <vector>
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstring>
#include "stocking_model.h"
namespace nails {
// A nail mesh lies wholly this far out along the arm (|x|, model units, T pose): Excella's start at 70, the fingertips;
// her arm's meshes on the same texture start at 24.6.
static const float kFingertips = 65;
// The nail meshes' materials of a model to hide: none. Excella's (playable pl1e00 21 and 38, NPC body em8500 3, checked
// with tools/mod_file.py) are not hidden: with them hidden her fingertips showed holes where the nails sat (user, in
// game, 0.75.0), so her polished nails stay over a covered hand.
// ponytail: the hiding stays wired (hide(), the -nails archive, the live model state); give a model its materials here
// to use it again.
inline std::vector<unsigned> materials_for(const std::string &) { return {}; }
// The least |x| of a mesh's vertices (both hands' nails may be one mesh); false when the mesh does not fit the file.
inline bool mesh_reach(const std::vector<uint8_t> &b, size_t entry, float &least) {
    using namespace stocking_model;
    size_t vo = word(b, 0x3c), io = word(b, 0x44), stride = b[entry + 8], vb = word(b, entry + 20), start = word(b, entry + 28), count = word(b, entry + 32);
    if (stride < 6 || io > b.size() || start > (b.size() - io) / 2 || count > (b.size() - io - start * 2) / 2) return false;
    float lo, hi;
    memcpy(&lo, b.data() + 0x60, 4), memcpy(&hi, b.data() + 0x70, 4);
    least = FLT_MAX;
    for (size_t k = 0; k < count; k++) {
        size_t v = vo + vb + (size_t)half(b, io + (start + k) * 2) * stride;
        if (v > b.size() || b.size() - v < 6) return false;
        least = std::min(least, std::fabs(lo + (int16_t)half(b, v) / 32767.0f * (hi - lo)));
    }
    return true;
}
// Hides the meshes of `materials` whose material draws `diffuse` (the hands' texture) and that lie wholly past
// kFingertips: a variant whose materials are numbered otherwise keeps its meshes. Returns how many were hidden; 0
// leaves the bytes as they were.
inline int hide(std::vector<uint8_t> &b, const std::vector<unsigned> &materials, const std::string &diffuse) {
    using namespace stocking_model;
    if (materials.empty() || diffuse.empty() || b.size() < 0x80 || memcmp(b.data(), "MOD\0", 4) || b[4] != 0x9c) return 0;
    size_t nt = word(b, 0x20), to = word(b, 0x34), mo = word(b, 0x38), io = word(b, 0x44), nm = half(b, 10), meshes = half(b, 8);
    if (to > b.size() || nt > (b.size() - to) / 64) return 0;
    size_t mats = to + nt * 64;
    if (mats > b.size() || nm > (b.size() - mats) / 160 || mo > b.size() || meshes > (b.size() - mo) / 52 || io > b.size()) return 0;
    auto draws = [&](unsigned m) { // the material's diffuse texture is `diffuse` (names differ in case)
        unsigned t = word(b, mats + m * 160 + 24);
        if (!t || t > nt) return false;
        const char *name = (const char *)b.data() + to + (t - 1) * 64;
        std::string have(name, strnlen(name, 64));
        return have.size() == diffuse.size() && std::equal(have.begin(), have.end(), diffuse.begin(),
                                                           [](char x, char y) { return tolower((unsigned char)x) == tolower((unsigned char)y); });
    };
    std::vector<size_t> hits;
    for (size_t i = 0; i < meshes; i++) {
        size_t p = mo + i * 52;
        unsigned m = half(b, p + 2);
        float least;
        if (m >= nm || std::find(materials.begin(), materials.end(), m) == materials.end() || !draws(m) || !word(b, p + 32))
            continue;
        if (!mesh_reach(b, p, least) || least < kFingertips)
            return 0; // a listed material on more than the fingertips: not the model the list is for
        hits.push_back(p);
    }
    for (size_t p : hits) {
        size_t at = io + (size_t)word(b, p + 28) * 2, count = word(b, p + 32);
        for (size_t k = 1; k < count; k++)
            memcpy(b.data() + at + k * 2, b.data() + at, 2);
    }
    return (int)hits.size();
}
}
