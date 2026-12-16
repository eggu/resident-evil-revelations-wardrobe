// The Plain archive wearing another costume, made when the game opens it: the game's Plain archive with the costume's
// main model under the Plain model's path, unchanged but for its texture names. Pure code: tests/test_arc.cpp and
// tools/scene_compose_host.cpp --plain run it on the host.
// - Every texture the model names goes in under a path of its own, <Plain model folder>\<costume's pawn folder>_<name>,
//   so it is shared with neither the costume nor another Plain look (the game keeps one resource per path).
// - The hair chain (CHN) and its collision spheres (CCL) the costume keys to its own main model go in under the Plain
//   model's path; Plain's are left out when the costume has none so keyed (the game ships costumes without them, and
//   Plain's chain names joints the body may lack: Chris's Plain has joints 210-227, his other costumes do not). Its MTG
//   likewise, but Plain's stays when the costume has none.
// - The soft-body files (shared paths such as pawn\pl\pl01\soft\pl01) are the costume's: they follow its body.
// Motions, effects and sounds stay Plain's. The model's own counts (palettes, strips) are the costume's as the game
// ships them.
#pragma once
#include "scene_compose.h"

static const uint32_t kChainType = 0x3e363245, kChainCollisionType = 0x26e7ff, kMtgType = 0x4e2fef36, kJointExType = 0x2282360d;
static const uint32_t kSoftTypes[] = {0x253f147, 0xdadab62, 0x5802b3ff, 0x1ba81d3c};

// The path a texture of the costume whose main model is `costumeModel` takes in the Plain archive whose model is
// `plainModel`: <Plain model folder>\<costume's pawn folder>_<texture's name>; empty when the costume's model path has
// no pawn folder (pawn\pl\plNN\...).
inline std::string plain_texture_path(const std::string &plainModel, const std::string &costumeModel, const std::string &texture) {
    size_t a = costumeModel.find('\\'), b = a == std::string::npos ? a : costumeModel.find('\\', a + 1);
    size_t c = b == std::string::npos ? b : costumeModel.find('\\', b + 1);
    if (c == std::string::npos)
        return "";
    return plainModel.substr(0, plainModel.find_last_of('\\') + 1) + costumeModel.substr(b + 1, c - b - 1) + "_" + texture.substr(texture.find_last_of('\\') + 1);
}
// The same compose for another body than Plain (npc_compose.h: a story/NPC body or a figure's model wearing a
// costume). Defaults are Plain's.
struct SlotOptions {
    std::string slot;        // the model to replace (lower or any case); empty: the base archive's main model
    std::string model;       // the model to put in from the source; empty: the source's main model
    bool ownSoft = false;    // the base keeps its soft-body files the source lacks (Plain: the source must have them all)
    bool jointEx = false;    // the base's joint helper file (JointEx) in the slot's folder takes the source's
    std::string nameAs;      // a path whose pawn folder names the renamed maps (a head named like its body's maps, so
                             // it reuses them); empty: each map's own folder when reusing, else the model's (Plain)
    bool reuse = false;      // a renamed texture the base already has (an earlier compose put it in) is used, not refused;
                             // a map the source lacks keeps its name (the game finds it where it always does)
};
struct PlainPlan {
    std::vector<std::pair<ArcEntry, int>> entries; // 0 the Plain archive, 1 the costume's, 2 the renamed model
    std::vector<std::string> textures;             // the model's texture names as they become
};
// The plan for the Plain archive `plain` wearing the costume archive `source`, whose main model names `names`; false
// when an archive lacks what the plan needs (a texture the model names, a soft-body file) or a new path is too long or
// taken.
inline bool plain_plan(const std::vector<ArcEntry> &plain, const std::vector<ArcEntry> &source, const std::vector<std::string> &names, PlainPlan &out,
                       const SlotOptions &opt = SlotOptions()) {
    auto named = [](const std::vector<ArcEntry> &list, const std::string &path) -> const ArcEntry * {
        if (path.empty())
            return arc_main_model(list);
        for (const ArcEntry &e : list)
            if (e.type == kModelType && scene_lower(e.path) == scene_lower(path))
                return &e;
        return nullptr;
    };
    const ArcEntry *slot = named(plain, opt.slot), *model = named(source, opt.model);
    if (!slot || !model)
        return false;
    std::string slotPath = scene_lower(slot->path), modelPath = scene_lower(model->path);
    if (plain_texture_path(slot->path, model->path, "").empty())
        return false;
    auto texture = [](const std::vector<ArcEntry> &list, const std::string &low) -> const ArcEntry * {
        for (const ArcEntry &e : list)
            if (e.type == kTexType && scene_lower(e.path) == low)
                return &e;
        return nullptr;
    };
    std::vector<ArcEntry> added;
    out = PlainPlan();
    for (const std::string &name : names) {
        const ArcEntry *hit = texture(source, scene_lower(name));
        if (!hit && opt.reuse) { // a map the costume's archive does not carry (STARS names em80_cube): the name as it is
            out.textures.push_back(name);
            continue;
        }
        // NPC composes name a map by its own pawn folder: STARS names two em80_cube maps, one in pl15, one in pl16
        std::string path = plain_texture_path(slot->path, !opt.nameAs.empty() ? opt.nameAs : opt.reuse ? name : model->path, name);
        bool there = texture(plain, scene_lower(path)) != nullptr;
        if (!hit || path.size() > 63 || (there && !opt.reuse))
            return false;
        out.textures.push_back(path);
        if (there)
            continue; // reuse: the base has it (the same map, put in by an earlier compose)
        const ArcEntry *same = texture(added, scene_lower(path));
        if (same && (same->offset != hit->offset || same->packed != hit->packed))
            return false; // two textures of one name
        if (!same) {
            added.push_back(*hit);
            added.back().path = path;
        }
    }
    auto last = [&](uint32_t type, const std::string &low) -> const ArcEntry * {
        const ArcEntry *found = nullptr;
        for (const ArcEntry &e : source)
            if (e.type == type && scene_lower(e.path) == low)
                found = &e;
        return found;
    };
    std::string slotFolder = slotPath.substr(0, slotPath.find_last_of('\\') + 1);
    for (const ArcEntry &e : plain) {
        std::string low = scene_lower(e.path);
        bool soft = std::find(std::begin(kSoftTypes), std::end(kSoftTypes), e.type) != std::end(kSoftTypes);
        const ArcEntry *from = nullptr;
        if (opt.jointEx && e.type == kJointExType && low.compare(0, slotFolder.size(), slotFolder) == 0)
            for (const ArcEntry &j : source) // the source's own helpers (its archive has one JointEx, by its family's name)
                if (j.type == kJointExType && !from)
                    from = &j;
        if (e.type == kModelType && low == slotPath) {
            ArcEntry m = *model;
            m.path = e.path;
            out.entries.emplace_back(m, 2);
            continue;
        }
        if (!from && low == slotPath && (e.type == kChainType || e.type == kChainCollisionType || e.type == kMtgType)) {
            from = last(e.type, modelPath);
            if (!from && e.type != kMtgType)
                continue; // the costume has none: none
        } else if (!from && soft && !(from = last(e.type, low)) && !opt.ownSoft)
            return false;
        if (from) {
            ArcEntry taken = *from;
            taken.path = e.path;
            out.entries.emplace_back(taken, 1);
        } else
            out.entries.emplace_back(e, 0);
    }
    for (const ArcEntry &e : added)
        out.entries.emplace_back(e, 1);
    return true;
}
// Composes the Plain archive (source 0) wearing a costume archive (source 1), see plain_plan; read and put as
// scene_compose. Sources 2 on are whole TEX files (a stockings look's generated maps) standing in for the costume's
// textures named `legs` (one name each, in that order): its renamed copy in the Plain archive takes the file. False
// when a read fails, an archive is damaged or the plan cannot be made (nothing put).
template <class Read, class Put>
bool plain_compose(const std::vector<size_t> &sizes, Read read, Put put, const std::vector<std::string> &legs = {}, const SlotOptions &opt = SlotOptions()) {
    std::vector<std::vector<ArcEntry>> tables;
    std::vector<uint8_t> packed, model;
    if (sizes.size() != 2 + legs.size() || !compose_detail::tables(std::vector<size_t>(sizes.begin(), sizes.begin() + 2), read, tables))
        return false;
    const ArcEntry *m = arc_main_model(tables[1]);
    if (!opt.model.empty()) {
        m = nullptr;
        for (const ArcEntry &e : tables[1])
            if (e.type == kModelType && scene_lower(e.path) == scene_lower(opt.model))
                m = &e;
    }
    if (!m || !read(1, m->offset, m->packed, packed) || !(m->packed == m->size ? (model = packed, true) : zlib_inflate(packed.data(), packed.size(), m->size, model)))
        return false;
    std::vector<std::string> names = mod_texture_names(model);
    PlainPlan plan;
    if (!plain_plan(tables[0], tables[1], names, plan, opt))
        return false;
    std::vector<std::vector<uint8_t>> made{mod_rename_textures(model, plan.textures)}; // source sizes.size() + k
    if (made[0].empty())
        return false;
    made[0] = zlib_stored(made[0]);
    for (auto &p : plan.entries)
        if (p.second == 2)
            p.first.packed = made[0].size(), p.first.offset = 0, p.second = (int)sizes.size();
    for (size_t k = 0; k < legs.size(); k++) {
        std::string renamed;
        for (size_t i = 0; i < names.size(); i++)
            if (scene_lower(names[i]) == scene_lower(legs[k]))
                renamed = scene_lower(plan.textures[i]);
        auto entry = std::find_if(plan.entries.begin(), plan.entries.end(), [&](const auto &p) { return p.first.type == kTexType && scene_lower(p.first.path) == renamed; });
        if (renamed.empty() || entry == plan.entries.end() || !read(2 + k, 0, sizes[2 + k], packed))
            return false;
        TexInfo info;
        if (!tex_parse(packed.data(), packed.size(), info))
            return false;
        made.push_back(zlib_stored(packed));
        entry->first.sizeField = (entry->first.sizeField & 0xe0000000) | (uint32_t)packed.size(), entry->first.size = packed.size();
        entry->first.packed = made.back().size(), entry->first.offset = 0, entry->second = (int)(sizes.size() + made.size() - 1);
    }
    auto withMade = [&](size_t i, size_t offset, size_t size, std::vector<uint8_t> &to) {
        if (i < sizes.size())
            return read(i, offset, size, to);
        const std::vector<uint8_t> &blob = made[i - sizes.size()];
        return offset + size <= blob.size() && (to.assign(blob.begin() + offset, blob.begin() + offset + size), true);
    };
    return compose_detail::write(plan.entries, withMade, put);
}
