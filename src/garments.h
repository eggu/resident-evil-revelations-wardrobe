// Developer option ([Dev] HideClothes=1 in RE5.Wardrobe.ini): hides a costume's garments so the body stocking under
// them shows (its neckline checked in game). As the glasses (glasses.h), every strip index of a garment's mesh becomes
// its first, so it draws nothing; the model keeps its layout. A garment is the meshes whose material draws its diffuse
// texture, narrowed to listed material numbers where that texture also holds other parts (Tribal's top on her skin
// texture, Business's bottom on the suit's with shirt, buttons, shoes and the glasses frame), and to meshes lying below
// a height (Business's material 7 also holds the shirt and buttons above the waist). Checked against the game's models
// and the parts' masks (Wardrobe\<char>\<costume>\_parts). Pure, for tests/test_garments.cpp.
#pragma once
#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cstring>
#include <string>
#include <cmath>
#include <utility>
#include <vector>
#include "glasses.h"
namespace garments {
enum : int { kTop = 1, kBottom = 2, kDress = 4, kAll = 7 };
static const char *const kNames[3] = {"top", "bottom", "dress"};
struct Rule {
    int garment;                      // kTop, kBottom or kDress
    std::string diffuse;              // the game's texture name (case aside)
    std::vector<unsigned> materials;  // empty: any material drawing it
    float below = FLT_MAX;            // the mesh's highest vertex lies under this (model units)
};
// The garments of a costume as the game's models have them; none for others.
inline std::vector<Rule> rules_for(const std::string &character, const std::string &costume) {
    if (character == "sheva" && costume == "Clubbin") // top and skirt (with its belt) are textures of their own
        return {{kTop, "pawn\\pl\\pl13\\model\\pl0100_06Body_BM", {}}, {kBottom, "pawn\\pl\\pl13\\model\\pl0100_07Pants_BM", {}}};
    if (character == "sheva" && costume == "Tribal") // the top: material 4 on her skin texture; the cloth ("clothing" part): its own
        return {{kTop, "pawn\\pl\\pl12\\model\\pl1200_14Skin_BM", {4}}, {kBottom, "pawn\\pl\\pl12\\model\\pl1200_11nuno_BM", {}}};
    if (character == "sheva" && costume == "Business") // the trousers: material 12, and material 7 below the waist
        return {{kBottom, "pawn\\pl\\pl21\\model\\pl0f00_suit_BM", {12}}, {kBottom, "pawn\\pl\\pl21\\model\\pl0f00_suit_BM", {7}, 110}};
    if (character == "excella" && costume == "Tricell") // bodice, skirt and belt; her playable model and her NPC body
        return {{kDress, "pawn\\pl\\pl1e\\model\\em8500_04_BM", {}}, {kDress, "pawn\\em\\em85\\model\\em8500_04_BM", {}}};
    return {};
}
// The garments a costume's rules can hide (kTop | kBottom | kDress).
inline int available(const std::vector<Rule> &rules) {
    int out = 0;
    for (const Rule &r : rules) out |= r.garment;
    return out;
}
// Every garment state a model may hold (the live buffer is one of them): each subset of `available`, none first.
inline std::vector<int> states(int available) {
    std::vector<int> out;
    for (int s = 0; s <= kAll; s++)
        if (!(s & ~available)) out.push_back(s);
    return out;
}
// The INI's words ("top bottom") as a mask, unknown words left out; and back.
inline int parse(const std::string &text) {
    int out = 0;
    size_t at = 0;
    while (at < text.size()) {
        size_t end = text.find_first_of(" ,", at);
        std::string w = text.substr(at, end == std::string::npos ? std::string::npos : end - at);
        for (int g = 0; g < 3; g++)
            if (w == kNames[g]) out |= 1 << g;
        at = end == std::string::npos ? text.size() : end + 1;
    }
    return out;
}
inline std::string format(int mask) {
    std::string out;
    for (int g = 0; g < 3; g++)
        if (mask & (1 << g)) out += (out.empty() ? "" : " ") + std::string(kNames[g]);
    return out;
}
// Whether the developer key's value turns the option on ("1", "true", "on", "yes").
inline bool enabled(const std::string &value) { return value == "1" || value == "true" || value == "on" || value == "yes"; }
// The index ranges (first index, count) of the meshes hiding the garments in `mask`; empty when none matches or the
// model does not fit the file.
inline std::vector<std::pair<size_t, size_t>> ranges(const std::vector<uint8_t> &b, const std::vector<Rule> &rules, int mask) {
    using namespace stocking_model;
    std::vector<std::pair<size_t, size_t>> out;
    if (!mask || rules.empty() || b.size() < 0x80 || memcmp(b.data(), "MOD\0", 4) || b[4] != 0x9c) return out;
    size_t nt = word(b, 0x20), to = word(b, 0x34), mo = word(b, 0x38), io = word(b, 0x44), nm = half(b, 10), meshes = half(b, 8);
    if (to > b.size() || nt > (b.size() - to) / 64) return out;
    size_t mats = to + nt * 64;
    if (mats > b.size() || nm > (b.size() - mats) / 160 || mo > b.size() || meshes > (b.size() - mo) / 52 || io > b.size()) return out;
    auto same = [](const std::string &x, const std::string &y) {
        return x.size() == y.size() && std::equal(x.begin(), x.end(), y.begin(), [](char p, char q) { return tolower((unsigned char)p) == tolower((unsigned char)q); });
    };
    auto diffuse = [&](unsigned m) { // the material's diffuse texture name, empty for none
        unsigned t = word(b, mats + m * 160 + 24);
        if (!t || t > nt) return std::string();
        const char *name = (const char *)b.data() + to + (t - 1) * 64;
        return std::string(name, strnlen(name, 64));
    };
    std::vector<size_t> hit;
    for (size_t i = 0; i < meshes; i++) {
        size_t p = mo + i * 52, start = word(b, p + 28), count = word(b, p + 32);
        unsigned m = half(b, p + 2);
        if (m >= nm || count < 2 || start > (b.size() - io) / 2 || count > (b.size() - io) / 2 - start) continue;
        std::string tex = diffuse(m);
        for (const Rule &r : rules) {
            if (!(r.garment & mask) || !same(tex, r.diffuse) || (!r.materials.empty() && std::find(r.materials.begin(), r.materials.end(), m) == r.materials.end()))
                continue;
            glasses::Box box;
            if (r.below < FLT_MAX && (!glasses::mesh_box(b, p, box) || box.hi[1] >= r.below)) continue;
            out.push_back({start, count});
            hit.push_back(i);
            break;
        }
    }
    // A texture-less mesh in a hidden mesh's very place (its box within kSame on every side) is its companion pass
    // (Clubbin's skirt band: meshes of materials 22 and 24 over those of 32 and 33): hidden with it. Matched per mesh,
    // not by the material that follows a listed one (Clubbin's 22 and 24 have meshes all over her body).
    static const float kSame = 0.3f;
    std::vector<glasses::Box> boxes(hit.size());
    for (size_t k = 0; k < hit.size(); k++)
        if (!glasses::mesh_box(b, mo + hit[k] * 52, boxes[k])) boxes[k] = glasses::Box();
    for (size_t i = 0; i < meshes && !hit.empty(); i++) {
        size_t p = mo + i * 52, start = word(b, p + 28), count = word(b, p + 32);
        unsigned m = half(b, p + 2);
        glasses::Box box;
        if (m >= nm || !diffuse(m).empty() || count < 2 || start > (b.size() - io) / 2 || count > (b.size() - io) / 2 - start || !glasses::mesh_box(b, p, box)) continue;
        for (const glasses::Box &h : boxes) {
            bool same = true;
            for (int a = 0; a < 3; a++) same = same && std::fabs(h.lo[a] - box.lo[a]) <= kSame && std::fabs(h.hi[a] - box.hi[a]) <= kSame;
            if (same) {
                out.push_back({start, count});
                break;
            }
        }
    }
    return out;
}
// The ranges' meshes hidden in a model's index section (glasses::indices): every index of a range becomes its first.
inline void hide_indices(std::vector<uint16_t> &indices, const std::vector<std::pair<size_t, size_t>> &list) {
    for (const auto &r : list)
        if (r.first < indices.size() && r.second <= indices.size() - r.first)
            for (size_t k = 1; k < r.second; k++) indices[r.first + k] = indices[r.first];
}
// The garments in `mask` hidden in a model file. Returns how many meshes were hidden; 0 leaves the bytes as they were.
inline int hide(std::vector<uint8_t> &b, const std::vector<Rule> &rules, int mask) {
    auto list = ranges(b, rules, mask);
    size_t io = stocking_model::word(b, 0x44);
    for (const auto &r : list)
        for (size_t k = 1; k < r.second; k++) memcpy(b.data() + io + (r.first + k) * 2, b.data() + io + r.first * 2, 2);
    return (int)list.size();
}
}
