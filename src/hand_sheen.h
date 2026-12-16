// A specular map for hands drawn with a diffuse map alone (Sheva's Clubbin: pl0100_08Hand_BM), so covered hands shine
// as the arms do. Their materials are the game's "diffuse only" kind (word1 0x83, word3 0x13); the game's "diffuse and
// specular" kind (word1 0x4083, word3 0x133, the specular in texture slot 8) draws without vertex tangents, which the
// hand meshes lack (bytes 20..23 all 0xff). Sheva BSAA's holster (pl01\pl0100 material 14) is that kind on the same
// word0 and parameters as her hand (material 11: the two records differ only in words 1, 3 and the diffuse and specular
// slots); checked with tools/mod_file.py over every player archive (319 meshes of that kind, 309 without tangents). The
// normal map kind (0x4483, 0x17b) needs tangents: not used.
// The texture's name goes into the model's texture table (64 bytes after its last name: the sections after it move,
// their header offsets with them, as tools/mod_file.py Mod.write lays them out). Pure, for tests/test_stocking_model.cpp.
#pragma once
#include <string>
#include <vector>
#include <algorithm>
#include <cstring>
#include "stocking_model.h"
#include "stockings.h"
namespace hand_sheen {
static const uint32_t kPlainKind = 0x83, kPlainShader = 0x13, kSheenKind = 0x4083, kSheenShader = 0x133;
// The specular map's name for a diffuse map "..._BM": "..._MM"; empty for another name or one too long for the table.
inline std::string specular_name(const std::string &diffuse) {
    size_t n = diffuse.size();
    if (n < 4 || n > 63 || diffuse.compare(n - 3, 3, "_BM"))
        return "";
    return diffuse.substr(0, n - 2) + "MM";
}
inline bool same_name(const char *have, size_t size, const std::string &name) {
    std::string s(have, strnlen(have, size));
    return s.size() == name.size() &&
           std::equal(s.begin(), s.end(), name.begin(), [](char x, char y) { return tolower((unsigned char)x) == tolower((unsigned char)y); });
}
// The materials drawing `diffuse` (any case) with that map alone, of the diffuse-only kind: the ones add() changes.
inline std::vector<unsigned> materials(const std::vector<uint8_t> &b, const std::string &diffuse) {
    using namespace stocking_model;
    std::vector<unsigned> out;
    if (diffuse.empty() || b.size() < 0xb0 || memcmp(b.data(), "MOD\0", 4) || b[4] != 0x9c)
        return out;
    size_t nt = word(b, 0x20), to = word(b, 0x34), nm = half(b, 10);
    if (to > b.size() || nt > (b.size() - to) / 64 || nm > (b.size() - to - nt * 64) / 160)
        return out;
    size_t mats = to + nt * 64;
    for (unsigned m = 0; m < nm; m++) {
        size_t p = mats + (size_t)m * 160;
        unsigned t = word(b, p + 24);
        bool alone = word(b, p + 28) == 0 && word(b, p + 32) == 0;
        if (t && t <= nt && alone && word(b, p + 4) == kPlainKind && word(b, p + 12) == kPlainShader &&
            same_name((const char *)b.data() + to + (t - 1) * 64, 64, diffuse))
            out.push_back(m);
    }
    return out;
}
// Gives those materials the specular map `name` (its name added to the table when the model has none of it). Returns how
// many materials changed; 0 leaves the bytes as they were.
inline int add(std::vector<uint8_t> &b, const std::string &diffuse, const std::string &name) {
    using namespace stocking_model;
    std::vector<unsigned> hits = materials(b, diffuse);
    if (hits.empty() || name.empty() || name.size() > 63)
        return 0;
    size_t nt = word(b, 0x20), to = word(b, 0x34), mo = word(b, 0x38), vo = word(b, 0x3c), v2o = word(b, 0x40), io = word(b, 0x44);
    size_t end = to + nt * 64; // the table's end: the materials begin here
    if (mo < end || vo < mo || io < vo || io > b.size() || (v2o && (v2o < vo || v2o > io)))
        return 0;
    unsigned number = 0; // 1-based
    for (size_t i = 0; i < nt && !number; i++)
        if (same_name((const char *)b.data() + to + i * 64, 64, name))
            number = (unsigned)i + 1;
    if (!number) {
        std::vector<uint8_t> row(64, 0);
        memcpy(row.data(), name.data(), name.size());
        b.insert(b.begin() + end, row.begin(), row.end());
        number = (unsigned)nt + 1;
        auto set = [&](size_t at, uint32_t v) { memcpy(b.data() + at, &v, 4); };
        set(0x20, (uint32_t)number), set(0x38, (uint32_t)(mo + 64)), set(0x3c, (uint32_t)(vo + 64)), set(0x44, (uint32_t)(io + 64));
        if (v2o)
            set(0x40, (uint32_t)(v2o + 64));
        end += 64;
    }
    for (unsigned m : hits) {
        uint8_t *p = b.data() + end + (size_t)m * 160;
        uint32_t kind = kSheenKind, shader = kSheenShader;
        memcpy(p + 4, &kind, 4), memcpy(p + 12, &shader, 4), memcpy(p + 32, &number, 4);
    }
    return (int)hits.size();
}
// The specular TEX the archive carries under that name until a look's is put on (and bare hands after one is taken off):
// the arm's skin level (Clubbin's pl0100_05Arm_MM: grey 16 almost everywhere), DXT1 at half the diffuse's size as the
// generator makes it (stockings_gen.h). Empty for a size it cannot make.
static const uint8_t kSkinLevel = 16;
inline std::vector<uint8_t> skin_tex(int diffuseWidth, int diffuseHeight) {
    int w = diffuseWidth / 2, h = diffuseHeight / 2;
    if (w < 8 || h < 8 || w % 4 || h % 4 || w > 4096 || h > 4096)
        return {};
    std::vector<uint8_t> image((size_t)w * h * 3, kSkinLevel), level0;
    dxt1_rows(image.data(), w, h / 4, level0);
    const float one[4] = {1, 1, 1, 1};
    return tex_dxt1(w, h, 0x02, one, level0, std::vector<uint8_t>((size_t)(w / 2) * (h / 2) * 3, kSkinLevel));
}
inline bool has_texture(const std::vector<ArcEntry> &entries, const std::string &name) {
    return std::any_of(entries.begin(), entries.end(), [&](const ArcEntry &e) { return e.type == kTexType && same_name(e.path.c_str(), e.path.size(), name); });
}
// The entry an archive needs for the specular `name` beside the hands' `diffuse` TEX: false when it has it already or the
// diffuse is not in it (or not a TEX skin_tex can match); else `entry` (offset 0: its packed bytes are `packed`).
inline bool archive_entry(const std::vector<ArcEntry> &entries, const uint8_t *arc, const std::string &diffuse, const std::string &name, ArcEntry &entry,
                          std::vector<uint8_t> &packed) {
    const ArcEntry *source = nullptr;
    for (const ArcEntry &e : entries) {
        if (e.type == kTexType && same_name(e.path.c_str(), e.path.size(), name))
            return false;
        if (e.type == kTexType && same_name(e.path.c_str(), e.path.size(), diffuse))
            source = &e;
    }
    std::vector<uint8_t> tex;
    if (!source || !zlib_inflate(arc + source->offset, source->packed, source->size, tex) || tex.size() < 0x10 || memcmp(tex.data(), "TEX\0", 4))
        return false;
    tex = skin_tex(tex[0x0c] | tex[0x0d] << 8, tex[0x0e] | tex[0x0f] << 8);
    if (tex.empty())
        return false;
    packed = stocking_model::pack(tex);
    entry = ArcEntry();
    entry.path = name, entry.type = kTexType, entry.packed = packed.size(), entry.size = tex.size();
    entry.sizeField = (source->sizeField & 0xe0000000u) | (uint32_t)tex.size(); // the diffuse's flags
    return true;
}
} // namespace hand_sheen
