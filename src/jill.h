// Rev1: one costume's body in another costume of the same character (and the Jill Bikini mod's split atlas).
// Keep the destination's motion, GUI and game data; substitute the body, material library and its textures.
#pragma once
#include "scene_compose.h"
#include "costumes.h"

namespace jill {
constexpr uint32_t mrl = 0x2749c8a8, ctc = 0x535d969f; // ctc: cloth and chain physics
using Bytes = std::vector<uint8_t>;
inline std::string body(const std::string &id) { return "model\\chara\\pl\\pl" + id + "\\pl" + id; }
inline const ArcEntry *get(const std::vector<ArcEntry> &entries, uint32_t type, const std::string &name) {
    for (const auto &e : entries)
        if (e.type == type && lower(e.path) == lower(name))
            return &e;
    return nullptr;
}
inline bool unpack(const Bytes &file, const ArcEntry *e, Bytes &out) {
    return e && e->size <= 32u * 1024 * 1024 && zlib_inflate(file.data()+e->offset, e->packed, e->size, out);
}
inline uint32_t word(const Bytes &b, size_t pos) {
    uint32_t n;
    memcpy(&n, b.data()+pos, 4);
    return n;
}
// MOD d2 has 24-byte joints, two 4x4 matrix arrays, then a 256-byte
// ID-to-index map. Diver and Beach order joints differently.
inline bool skeleton(const Bytes &mod, std::vector<int> &parents) {
    if (mod.size() < 0x84 || memcmp(mod.data(), "MOD\0\xd2\0", 6) || mod[7])
        return false;
    unsigned n = mod[6];
    size_t at = word(mod, 0x24);
    if (!n || at > mod.size() || mod.size()-at < n*(24+128)+256)
        return false;
    size_t ids = at + n*(24+128);
    parents.assign(256,-2);
    for (unsigned i=0; i<n; ++i) {
        unsigned id = mod[at+24*i], parent = mod[at+24*i+1];
        if (mod[ids+id] != i || (parent >= n && parent != 255))
            return false;
        parents[id] = parent == 255 ? -1 : mod[at+24*parent];
    }
    return true;
}
inline std::string cloth(const std::string &id) { return body(id) + "_bikini_BM"; }
inline uint32_t fingerprint(const Bytes &data) {
    uint32_t h = 2166136261u;
    for (auto b : data)
        h = (h ^ b) * 16777619u;
    return h;
}
inline bool bikini_map(const Bytes &tex) {
    return tex.size() == 699124 && fingerprint(tex) == 0x20a78a06u;
}
inline bool bikini(const Bytes &file) {
    auto entries = arc_entries(file.data(), file.size());
    Bytes tex;
    auto e = get(entries, kTexType, body("1010") + "_skin_BM");
    return e && e->size == 699124 && unpack(file, e, tex) && bikini_map(tex);
}
// Mesh 16 shares two UV islands between garments. Move the top strap
// down 256 texels and the bottom ties up 192 into unused space. V stays
// in [0.5,1), where one half-float increment is half a texel at 1024.
inline bool split_uv(Bytes &mod) {
    if (mod.size() != 754702 || fingerprint(mod) != 0x96d46dbdu)
        return false;
    size_t mesh = word(mod, 0x30) + 16*48;
    size_t vb = word(mod, 0x34) + word(mod, mesh+16);
    size_t ib = word(mod, 0x38) + 2*word(mod, mesh+24);
    std::vector<bool> seen(65536);
    for (unsigned i=0; i<word(mod, mesh+28); ++i) {
        uint16_t index;
        memcpy(&index, mod.data()+ib+2*i, 2);
        if (seen[index])
            continue;
        seen[index] = true;
        size_t at = vb + index*mod[mesh+10];
        uint16_t y, u, v;
        memcpy(&y, mod.data()+at+2, 2);
        memcpy(&u, mod.data()+at+20, 2);
        memcpy(&v, mod.data()+at+22, 2);
        // U between 0.125 and 0.21875 excludes both cups.
        if (y > 15000 && u >= 0x3000 && u < 0x3300 && v < 0x38b0)
            v += 512;
        else if (y < 15000 && v >= 0x3b58)
            v -= 384;
        memcpy(mod.data()+at+22, &v, 2);
    }
    return true;
}
// Copy the same rectangles in the diffuse, normal and material maps.
// Offsets and extents are whole compressed blocks at every copied mip.
inline bool split_atlas(Bytes &data) {
    TexInfo t;
    if (!tex_parse(data.data(),data.size(),t) || t.width!=1024 || t.height!=1024 ||
        (t.format!=0x31545844 && t.format!=0x35545844))
        return false;
    size_t stride = t.format==0x31545844 ? 8 : 16;
    for (int level=0; level<t.mips && level<=3; ++level) {
        int block = 4 << level;
        auto copy = [&](int x, int y, int w, int h, int dy) {
            for (int row=y; row<y+h; row+=block) {
                size_t offset = t.offsets[level]+(row/block*(1024/block)+x/block)*stride;
                size_t dst = t.offsets[level]+((row+dy)/block*(1024/block)+x/block)*stride;
                memcpy(data.data()+dst,data.data()+offset,w/block*stride);
            }
        };
        copy(128,512,128,128,256);
        copy(256,928,192,64,-192);
    }
    return true;
}
// The costume id of an archive's body: its main model, model\chara\pl\pl<id>\pl<id>. Some costumes wear another's
// body under that costume's name (1400 wears 1000's, 1250 1150's), so this is not always the archive's own number.
inline std::string body_id(const std::vector<ArcEntry> &entries) {
    const ArcEntry *e = arc_main_model(entries);
    std::string id = e && e->path.size() == body("0000").size() ? lower(e->path).substr(17, 4) : "";
    return !id.empty() && lower(e->path) == body(id) ? id : "";
}
// Costumes of one character play the same motions. Joints from 100 up are cloth and hair chains the costume's own
// physics move (Pirate adds a hat joint 103 and hangs 102 elsewhere; Scuba Gear has no ponytail 100-102), so only the
// joints below 100 must agree. The game itself runs chain physics over bodies lacking some of their joints (Scuba
// Gear and Jessica's 1230 load Diver's).
inline bool same_frame(const std::vector<int> &a, const std::vector<int> &b) {
    return std::equal(a.begin(), a.begin()+100, b.begin());
}
// Dresses the target costume archive (game or select screen) in the source archive's body: its model, material
// library and textures, renamed to the target's body. The target keeps its motions and game data; its own cloth
// physics give way to the source body's when both have one under their body's name.
inline Bytes compose(const Bytes &target, const Bytes &source, bool swim) {
    auto dst = arc_entries(target.data(), target.size()), src = arc_entries(source.data(), source.size());
    std::string from = body_id(src), id = body_id(dst);
    if (from.empty() || id.empty() || from[2] != id[2] || (swim && (from != "1010" || !bikini(source))))
        return {};
    auto model = get(src, kModelType, body(from)), material = get(src, mrl, body(from));
    auto dstModel = get(dst, kModelType, body(id)), dstMaterial = get(dst, mrl, body(id));
    Bytes mod, lib;
    std::vector<int> fromJoints, to;
    if (!dstMaterial || !unpack(source, model, mod) || !skeleton(mod, fromJoints) ||
        !unpack(target, dstModel, mod) || !skeleton(mod, to) || !same_frame(fromJoints, to) || !unpack(source, material, lib) ||
        lib.size() < 28 || memcmp(lib.data(), "MRL\0", 4))
        return {};
    auto srcCtc = get(src, ctc, body(from)), dstCtc = srcCtc ? get(dst, ctc, body(id)) : nullptr;
    Bytes splitModel;
    std::vector<Bytes> maps;
    if (swim) {
        if (!unpack(source,model,mod) || !split_uv(mod))
            return {};
        splitModel = zlib_stored(mod);
    }
    bool foundCloth = false;
    size_t count = word(lib, 12), start = word(lib, 20);
    if (!count || start > lib.size() || count > (lib.size()-start)/76)
        return {};
    std::vector<ArcPiece> textures;
    for (size_t i=0; i<count; ++i) {
        char *path = (char *)lib.data()+start+i*76+12;
        std::string name(path, strnlen(path, 64));
        auto tex = get(src, kTexType, name);
        if (!tex)
            continue; // external shared resource
        std::string mapped = name;
        if (swim && lower(name) == body("1010") + "_skin_bm") {
            mapped = cloth(id);
            foundCloth = true;
        } else {
            for (size_t pos=0; (pos=lower(mapped).find("pl"+from,pos)) != std::string::npos; pos+=6)
                mapped.replace(pos, 6, "pl"+id);
            // Separate the mod's maps from stock Parts and saved whole-map tints.
            if (swim && mapped.find(body(id)) == 0)
                mapped.insert(body(id).size(), "_swim");
        }
        if (mapped.size() >= 64)
            return {};
        memset(path, 0, 64);
        memcpy(path, mapped.data(), mapped.size());
        if (std::none_of(textures.begin(), textures.end(), [&](const ArcPiece &p){return p.entry.path == mapped;})) {
            ArcEntry e = *tex;
            e.path = mapped;
            if (swim && lower(name).find(body("1010")+"_skin_") == 0) {
                Bytes data;
                if (!unpack(source,tex,data) || !split_atlas(data))
                    return {};
                maps.push_back(zlib_stored(data));
                e.offset = 0;
                e.packed = maps.back().size();
                textures.push_back({e,maps.back().data()});
                continue;
            }
            textures.push_back({e,source.data()});
        }
    }
    if (textures.empty())
        return {};
    if (swim && !foundCloth)
        return {};
    Bytes packed = zlib_stored(lib);
    ArcEntry replacement = *material;
    replacement.offset = 0;
    replacement.path = dstMaterial->path;
    replacement.packed = packed.size();
    std::vector<ArcPiece> pieces;
    // Retain the destination's load order. Extra textures precede the MRL.
    for (const auto &e : dst) {
        if (&e == dstModel) {
            ArcEntry renamed = *model;
            renamed.path = e.path;
            if (swim) {
                renamed.offset = 0;
                renamed.packed = splitModel.size();
                pieces.push_back({renamed,splitModel.data()});
                continue;
            }
            pieces.push_back({renamed,source.data()});
        } else if (&e == dstCtc) {
            ArcEntry renamed = *srcCtc;
            renamed.path = e.path;
            pieces.push_back({renamed,source.data()});
        } else if (&e == dstMaterial) {
            pieces.insert(pieces.end(), textures.begin(), textures.end());
            pieces.push_back({replacement,packed.data()});
        } else if (e.type != kTexType || (lower(e.path).find(body(id)+"_") != 0 &&
                   std::none_of(textures.begin(),textures.end(),[&](const ArcPiece &p){return lower(p.entry.path)==lower(e.path);})))
            pieces.push_back({e,target.data()});
    }
    return arc_write(pieces);
}
}
