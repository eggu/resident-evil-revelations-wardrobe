// Scene archives with player models of their own (ev100_02 and ev115_00 carry Chris's and Sheva's Plain) composed with
// the selected Plain variants' archives, so the scene shows them. Pure code: tests/test_arc.cpp and
// tools/scene_compose_host.cpp run it on the host.
#pragma once
#include <algorithm>
#include <cctype>
#include <utility>
#include "arc.h"

// Texture names of an RE5 model (MOD 0x9c: count at 0x20, table offset at 0x34, 64 bytes each); empty when it is not one.
inline std::vector<std::string> mod_texture_names(const std::vector<uint8_t> &model) {
    std::vector<std::string> out;
    if (model.size() < 0xb0 || memcmp(model.data(), "MOD\0", 4) || model[4] != 0x9c)
        return out;
    uint32_t count, at;
    memcpy(&count, &model[0x20], 4);
    memcpy(&at, &model[0x34], 4);
    if (at > model.size() || count > (model.size() - at) / 64)
        return out;
    for (uint32_t i = 0; i < count; i++)
        out.emplace_back((const char *)&model[at + i * 64], strnlen((const char *)&model[at + i * 64], 64));
    return out;
}

// A zlib stream of stored (not compressed) blocks: valid for any inflater, made without a compressor.
inline std::vector<uint8_t> zlib_stored(const std::vector<uint8_t> &data) {
    std::vector<uint8_t> out{0x78, 0x01};
    size_t at = 0;
    do {
        size_t n = std::min<size_t>(data.size() - at, 0xffff);
        bool last = at + n == data.size();
        out.push_back(last ? 1 : 0);
        out.push_back((uint8_t)n), out.push_back((uint8_t)(n >> 8)), out.push_back((uint8_t)~n), out.push_back((uint8_t)(~n >> 8));
        out.insert(out.end(), data.begin() + at, data.begin() + at + n);
        at += n;
    } while (at < data.size());
    uint32_t s1 = 1, s2 = 0;
    for (uint8_t v : data)
        s1 = (s1 + v) % 65521, s2 = (s2 + s1) % 65521;
    uint32_t adler = s2 << 16 | s1;
    for (int shift = 24; shift >= 0; shift -= 8)
        out.push_back((uint8_t)(adler >> shift));
    return out;
}
// The model with its texture names replaced; empty when it is not a model or the count differs.
inline std::vector<uint8_t> mod_rename_textures(std::vector<uint8_t> model, const std::vector<std::string> &names) {
    if (mod_texture_names(model).size() != names.size())
        return std::vector<uint8_t>();
    uint32_t at;
    memcpy(&at, &model[0x34], 4);
    for (size_t i = 0; i < names.size(); i++) {
        memset(&model[at + i * 64], 0, 64);
        memcpy(&model[at + i * 64], names[i].data(), names[i].size());
    }
    return model;
}
struct SceneSource {
    std::vector<ArcEntry> entries;
    std::vector<std::string> textures; // the names its main model uses
};
inline std::string scene_lower(std::string s) {
    for (char &c : s)
        c = (char)tolower((unsigned char)c);
    return s;
}
// The entries of the composed scene and where each comes from (0 the scene, k the k-th source). A source whose main
// model the scene has puts in, of the scene's entries in that model's folder, those it has too (the model, its MTG,
// textures of the same name, face models when it brings its own), and adds the textures its model uses that the scene
// lacks. Sounds, effects, motions and other folders stay the scene's. A source whose model the scene lacks adds nothing.
inline std::vector<std::pair<ArcEntry, int>> scene_plan(const std::vector<ArcEntry> &scene, const std::vector<SceneSource> &sources) {
    std::vector<std::pair<ArcEntry, int>> plan;
    for (const ArcEntry &e : scene)
        plan.emplace_back(e, 0);
    auto find = [](const std::vector<ArcEntry> &list, uint32_t type, const std::string &low) -> const ArcEntry * {
        for (const ArcEntry &e : list)
            if (e.type == type && scene_lower(e.path) == low)
                return &e;
        return nullptr;
    };
    for (size_t k = 0; k < sources.size(); k++) {
        const ArcEntry *model = arc_main_model(sources[k].entries);
        if (!model || !find(scene, kModelType, scene_lower(model->path)))
            continue;
        std::string folder = scene_lower(model->path.substr(0, model->path.find_last_of('\\') + 1));
        for (auto &item : plan) {
            std::string low = scene_lower(item.first.path);
            const ArcEntry *same = low.compare(0, folder.size(), folder) == 0 ? find(sources[k].entries, item.first.type, low) : nullptr;
            if (same) {
                std::string path = item.first.path;
                item = {*same, (int)k + 1};
                item.first.path = path;
            }
        }
        for (const std::string &name : sources[k].textures) {
            std::string low = scene_lower(name);
            bool have = std::any_of(plan.begin(), plan.end(), [&](const auto &p) { return p.first.type == kTexType && scene_lower(p.first.path) == low; });
            if (const ArcEntry *tex = have ? nullptr : find(sources[k].entries, kTexType, low))
                plan.emplace_back(*tex, (int)k + 1);
        }
    }
    return plan;
}
// Cutscene faces (event\evfplNN.arc) taking the worn variant's face: an evf archive entry the variant's gameplay
// archive has under the same path is the variant's (any type: a mod's face textures, a face model it brings), and
// a texture an outfit build renamed into the costume's folder (<folder>\exd_<name>, see tools/outfit_merge.py) stands
// in for <folder>\<name>. Nothing is added; the rest stays the evf archive's. Entries named in `keep` (lower-case
// paths) stay the evf archive's whatever the variant has.
inline std::vector<std::pair<ArcEntry, int>> face_plan(const std::vector<ArcEntry> &evf, const std::vector<ArcEntry> &variant,
                                                       const std::vector<std::string> &keep = {}) {
    std::vector<std::pair<ArcEntry, int>> plan;
    for (const ArcEntry &e : evf) {
        std::string low = scene_lower(e.path), slash = low.substr(0, low.find_last_of('\\') + 1);
        std::string renamed = e.type == kTexType ? slash + "exd_" + low.substr(slash.size()) : std::string();
        const ArcEntry *hit = nullptr; // the build's renamed one first: the game's own name is still in its archive, unused
        for (const ArcEntry &v : variant)
            if (!renamed.empty() && v.type == e.type && scene_lower(v.path) == renamed)
                hit = &v;
        for (const ArcEntry &v : variant)
            if (!hit && v.type == e.type && scene_lower(v.path) == low)
                hit = &v;
        if (hit && std::find(keep.begin(), keep.end(), low) == keep.end()) {
            plan.emplace_back(*hit, 1);
            plan.back().first.path = e.path;
        } else
            plan.emplace_back(e, 0);
    }
    return plan;
}
inline std::string base_name(const std::string &path) { return scene_lower(path.substr(path.find_last_of('\\') + 1)); }
// An evf archive's hair model ("evfNN01": the face is evfNN00, the eyes evfNN03).
inline bool evf_hair(const ArcEntry &e) {
    std::string name = base_name(e.path);
    return e.type == kModelType && name.size() == 7 && name.compare(0, 3, "evf") == 0 && name.compare(5, 2, "01") == 0;
}
namespace compose_detail {
// The entry tables of the sources; false when one cannot be read or is damaged.
template <class Read> bool tables(const std::vector<size_t> &sizes, Read &read, std::vector<std::vector<ArcEntry>> &out) {
    std::vector<uint8_t> head;
    for (size_t i = 0; i < sizes.size(); i++) {
        if (!read(i, 0, 8, head))
            return false;
        size_t count = head[6] | (head[7] << 8);
        if (!read(i, 0, 8 + count * 80, head) || (out.push_back(arc_entries(head.data(), head.size(), sizes[i])), out.back().empty()))
            return false;
    }
    return true;
}
// Writes the planned archive; false (nothing put) when no entry comes from another source than 0.
template <class Read, class Put> bool write(const std::vector<std::pair<ArcEntry, int>> &plan, Read &read, Put &put) {
    if (std::none_of(plan.begin(), plan.end(), [](const auto &p) { return p.second > 0; }))
        return false;
    std::vector<ArcEntry> entries;
    for (const auto &p : plan)
        entries.push_back(p.first);
    std::vector<uint8_t> head = arc_header(entries), packed;
    if (head.empty())
        return false;
    put(head.data(), head.size());
    for (const auto &p : plan) {
        if (!read((size_t)p.second, p.first.offset, p.first.packed, packed))
            return false;
        put(packed.data(), packed.size());
    }
    return true;
}
} // namespace compose_detail

// Composes the scene (source 0, `sizes` its file sizes and then the others') with the sources. read(i, offset, size,
// out) reads bytes of source i, put(data, size) appends to the output. False when a read fails, an archive is damaged,
// or no source's model is in the scene (nothing to compose; nothing was put).
template <class Read, class Put> bool scene_compose(const std::vector<size_t> &sizes, Read read, Put put) {
    std::vector<std::vector<ArcEntry>> tables;
    std::vector<uint8_t> packed, model;
    if (!compose_detail::tables(sizes, read, tables))
        return false;
    std::vector<SceneSource> sources;
    for (size_t i = 1; i < tables.size(); i++) {
        SceneSource s{tables[i], {}};
        if (const ArcEntry *m = arc_main_model(s.entries)) {
            bool whole = m->packed == m->size; // stored, not deflated
            if (!read(i, m->offset, m->packed, packed) || !(whole ? (model = packed, true) : zlib_inflate(packed.data(), packed.size(), m->size, model)))
                return false;
            s.textures = mod_texture_names(model);
        }
        sources.push_back(s);
    }
    return compose_detail::write(scene_plan(tables[0], sources), read, put);
}
// An evf archive (source 0) with the face of a variant's gameplay archive (source 1), see face_plan. An outfit
// build (its model names <folder>\exd_<name> maps) gives only the maps the evf face and eye models name: its hair
// is meant to be the costume's own (tools/outfit_merge.py keeps Clubbin's hair), and the evf hair model is that
// costume's hairstyle. `taken` names the entries the variant gave. False as scene_compose, also when it gives none.
template <class Read, class Put> bool face_compose(const std::vector<size_t> &sizes, Read read, Put put, std::vector<std::string> &taken) {
    std::vector<std::vector<ArcEntry>> tables;
    std::vector<uint8_t> packed, model;
    if (sizes.size() != 2 || !compose_detail::tables(sizes, read, tables))
        return false;
    auto model_of = [&](size_t i, const ArcEntry &m, std::vector<uint8_t> &out) {
        return read(i, m.offset, m.packed, packed) && (m.packed == m.size ? (out = packed, true) : zlib_inflate(packed.data(), packed.size(), m.size, out));
    };
    bool built = false;
    if (const ArcEntry *m = arc_main_model(tables[1])) {
        if (!model_of(1, *m, model))
            return false;
        for (const std::string &n : mod_texture_names(model))
            built = built || base_name(n).compare(0, 4, "exd_") == 0;
    }
    std::vector<std::string> keep;
    if (built) {
        std::vector<std::string> face; // the maps the evf face and eye models name
        for (const ArcEntry &e : tables[0])
            if (e.type == kModelType && !evf_hair(e)) {
                if (!model_of(0, e, model))
                    return false;
                for (const std::string &n : mod_texture_names(model))
                    face.push_back(scene_lower(n));
            }
        for (const ArcEntry &e : tables[0])
            if (std::find(face.begin(), face.end(), scene_lower(e.path)) == face.end())
                keep.push_back(scene_lower(e.path));
    }
    std::vector<std::pair<ArcEntry, int>> plan = face_plan(tables[0], tables[1], keep);
    for (const auto &p : plan)
        if (p.second)
            taken.push_back(p.first.path);
    return compose_detail::write(plan, read, put);
}
