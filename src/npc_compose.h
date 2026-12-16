// A story/NPC body or a figure's model wearing a Wardrobe costume: the Plain compose (plain_compose.h) with the body's
// model as the slot (SlotOptions), local/jill-wesker-outfit-review.md. The costume's whole model goes in as the game
// built it (its strips, palettes and indices untouched: only its texture names change), so a model swap keeps the
// strip rules; whether it can stand in is decided by its skeleton. Pure code: tests/test_npc_compose.cpp.
#pragma once
#include "plain_compose.h"

// The joint ids of a model. Its bone records (24 bytes, the id first) sit at the header's bone offset (0x2c): 0xb0 in
// player models, after other data in the em models (story Wesker's em8000). Empty when it is not a model.
inline std::vector<int> mod_joint_ids(const std::vector<uint8_t> &m) {
    std::vector<int> out;
    if (m.size() < 0xb0 || memcmp(m.data(), "MOD\0", 4) || m[4] != 0x9c)
        return out;
    uint16_t n;
    uint32_t at;
    memcpy(&n, &m[6], 2), memcpy(&at, &m[0x2c], 4);
    if (at > m.size() || n > (m.size() - at) / 24)
        return out;
    for (uint16_t i = 0; i < n; i++)
        out.push_back(m[at + i * 24]);
    return out;
}
// The body's joints below kBodyJoints (spine, limbs, fingers, head: every player and story body numbers them alike)
// that the costume's model lacks; the motions of the body's scenes and figures drive these, so a costume may stand in
// only when none is missing. Joints from kBodyJoints on are outfit joints (hair, coats, devices): a body's own that the
// costume lacks lose their motion, the costume's own stay at rest. Host-checked: story Jill (pl08, 136 joints) has
// every one below 100 in BSAA Jill; story Wesker's em8000 joints are all in STARS and Midnight; the cutscene heads
// evf0200/evf0210 share all 86.
static const int kBodyJoints = 100;
inline std::vector<int> missing_body_joints(const std::vector<int> &body, const std::vector<int> &costume) {
    std::vector<int> out;
    for (int id : body)
        if (id < kBodyJoints && std::find(costume.begin(), costume.end(), id) == costume.end())
            out.push_back(id);
    return out;
}
// The base's joint helper file (JointEx) in the slot's folder follows the swapped model only when no other body of that
// folder stays (ev613_00/ev614_00 hold story and Lost in Nightmares Wesker, em8000 and em8100, under one em80 JointEx).
// Cutscene heads (evfNNNN) have their own rigs and do not count.
inline bool jointex_follows(const std::vector<ArcEntry> &base, const std::string &slot, const std::vector<std::string> &swapped) {
    std::string low = scene_lower(slot), folder = low.substr(0, low.find_last_of('\\') + 1);
    for (const ArcEntry &e : base) {
        std::string path = scene_lower(e.path);
        if (e.type != kModelType || path.compare(0, folder.size(), folder) || base_name(path).compare(0, 3, "evf") == 0)
            continue;
        if (std::find_if(swapped.begin(), swapped.end(), [&](const std::string &s) { return scene_lower(s) == path; }) == swapped.end())
            return false;
    }
    return true;
}
// The options for one body: its model as the slot, its soft-body files kept (the costume's archive has no file under
// the story body's soft path), its JointEx following when jointex_follows, and textures put in by an earlier compose
// of this archive (another body, a head) reused.
inline SlotOptions npc_options(const std::string &slot, const std::string &model, bool jointEx) {
    SlotOptions o;
    o.slot = slot, o.model = model, o.ownSoft = true, o.jointEx = jointEx, o.reuse = true;
    return o;
}

// The cutscene head that goes with a costume a Jill body wears: Battle Suit's (evf0200..) or BSAA's (evf0210..),
// from the game's own scene archives (the faces share all 86 joints). Hair and eyes in the same order; the 4th BSAA
// model (evf0214, a hat) has no Battle Suit slot and is not put in.
struct JillHead {
    const char *costume, *archive, *folder, *models[3]; // the scene archive under event\ and the models' folder there
};
inline constexpr JillHead kJillHeads[] = {
    {"Battle Suit", "ev618_00.arc", "pawn\\pl\\pl17\\model\\", {"evf0200", "evf0201", "evf0203"}},
    {"BSAA", "ev606_00.arc", "pawn\\pl\\pl02\\model\\", {"evf0210", "evf0211", "evf0213"}},
};
inline const JillHead *jill_head(const std::string &costume) {
    for (const JillHead &h : kJillHeads)
        if (costume == h.costume)
            return &h;
    return nullptr;
}
// The head models of a Jill body in a scene: the three evf models in the body's folder (evf020x or evf021x), in the
// order of JillHead::models; empty when the scene lacks one.
inline std::vector<std::string> jill_head_slots(const std::vector<ArcEntry> &scene, const std::string &body) {
    std::string low = scene_lower(body), folder = low.substr(0, low.find_last_of('\\') + 1);
    std::vector<std::string> out;
    for (const char *suffix : {"0", "1", "3"}) {
        std::string found;
        for (const ArcEntry &e : scene) {
            std::string path = scene_lower(e.path), name = base_name(path);
            if (e.type == kModelType && !path.compare(0, folder.size(), folder) && name.size() == 7 && !name.compare(0, 5, "evf02") &&
                (name[5] == '0' || name[5] == '1') && name[6] == suffix[0])
                found = e.path;
        }
        if (found.empty())
            return {};
        out.push_back(found);
    }
    return out;
}

// The story bodies a cutscene may dress (local/jill-wesker-outfit-review.md): the scene archives embed their own copy
// of the model, so only a compose of the scene changes them. Masked Jill (pl07, a cloak the motions drive) and the
// gameplay NPC archives (uEm80/81/83/84) are left alone. Settings: [NPC wears] <key>=<costume>, none: as the game has it.
// `scenes`: the game's scene archives that embed the body (host scan of event\\*.arc), for the panel's "where".
struct NpcBody {
    const char *key, *label, *character, *model, *own; // own: the costume the body is (its cutscene head's)
    const char *scenes[8];
};
inline constexpr NpcBody kNpcBodies[] = {
    {"wesker/story", "Story Wesker", "wesker", "pawn\\em\\em80\\model\\em8000", "Midnight",
     {"ev309_00", "ev309_10", "ev503_00", "ev609_00", "ev613_00", "ev614_00"}},
    {"jill/story", "Story Jill", "jill", "pawn\\pl\\pl08\\model\\pl0800", "Battle Suit",
     {"ev309_00", "ev309_10", "ev309_30", "ev508_90", "ev512_00", "ev611_00"}},
    {"jill/de", "Desperate Escape Jill", "jill", "pawn\\pl\\pl17\\model\\pl1700", "Battle Suit",
     {"ev618_00", "ev619_00", "ev619_10", "ev620_00", "ev703_00", "ev703_10", "ev704_10", "ev704_20"}},
    // the Spencer estate: the story's flashbacks (chapters 2-1, 3-1) and Lost in Nightmares
    {"jill/lin", "BSAA Jill", "jill", "pawn\\pl\\pl02\\model\\pl0200", "BSAA", {"ev606_00", "ev615_00", "ev616_00", "ev617_00", "ev706_00"}},
};
inline size_t npc_scene_count(const NpcBody &b) {
    size_t n = 0;
    while (n < 8 && b.scenes[n])
        n++;
    return n;
}
// One compose of a scene: the body or head `opt.slot` takes the model `opt.model` (empty: the main model) of `file`.
struct NpcStep {
    std::string file;
    SlotOptions opt;
};
// The steps that dress the bodies of a scene: each body wearing a costume (wears[i] for bodies[i], empty: as the game
// has it) takes that costume's archive (`archive(costume)`, empty: skipped); a Jill wearing another costume than her
// own also takes that costume's cutscene head (jill_head, from `headFolder` + its archive) in the three head slots of
// her folder, its maps named as the costume's (`model(file)`: its main model's path), so the head reuses the maps the
// body put in (the selected variant's face and hair). JointEx follows a body when no other body of its folder stays.
template <class Archive, class Model>
std::vector<NpcStep> npc_steps(const std::vector<ArcEntry> &scene, const std::vector<const NpcBody *> &bodies, const std::vector<std::string> &wears,
                               Archive archive, Model model, const std::string &headFolder) {
    std::vector<std::string> swapped;
    for (size_t i = 0; i < bodies.size(); i++)
        if (!wears[i].empty() && !archive(wears[i], bodies[i]->character).empty())
            swapped.push_back(bodies[i]->model);
    std::vector<NpcStep> steps;
    for (size_t i = 0; i < bodies.size(); i++) {
        const NpcBody &b = *bodies[i];
        std::string file = wears[i].empty() ? "" : archive(wears[i], b.character);
        if (file.empty())
            continue;
        steps.push_back({file, npc_options(b.model, "", jointex_follows(scene, b.model, swapped))});
        const JillHead *head = std::string(b.character) == "jill" && wears[i] != b.own ? jill_head(wears[i]) : nullptr;
        std::vector<std::string> slots = head ? jill_head_slots(scene, b.model) : std::vector<std::string>();
        for (size_t k = 0; k < slots.size(); k++) {
            steps.push_back({headFolder + head->archive, npc_options(slots[k], std::string(head->folder) + head->models[k], false)});
            steps.back().opt.nameAs = model(file);
        }
    }
    return steps;
}
// The bodies a scene archive holds, in kNpcBodies order.
inline std::vector<const NpcBody *> npc_bodies_in(const std::vector<ArcEntry> &scene) {
    std::vector<const NpcBody *> out;
    for (const NpcBody &b : kNpcBodies)
        if (std::any_of(scene.begin(), scene.end(), [&](const ArcEntry &e) { return e.type == kModelType && scene_lower(e.path) == scene_lower(b.model); }))
            out.push_back(&b);
    return out;
}
// A scene (or any base archive, source 0) with the body `opt.slot` wearing the costume archive (source 1): the Plain
// compose with the NPC options, refused (nothing put, `missing` filled) when the costume's model lacks a body joint of
// the slot's (missing_body_joints).
template <class Read, class Put> bool npc_compose(const std::vector<size_t> &sizes, Read read, Put put, const SlotOptions &opt, std::vector<int> &missing) {
    std::vector<std::vector<ArcEntry>> tables;
    std::vector<uint8_t> packed, slot, model;
    missing.clear();
    if (sizes.size() != 2 || !compose_detail::tables(sizes, read, tables))
        return false;
    auto load = [&](size_t i, const std::string &path, std::vector<uint8_t> &out) {
        const ArcEntry *m = path.empty() ? arc_main_model(tables[i]) : nullptr;
        for (const ArcEntry &e : tables[i])
            if (!m && e.type == kModelType && scene_lower(e.path) == scene_lower(path))
                m = &e;
        return m && read(i, m->offset, m->packed, packed) && (m->packed == m->size ? (out = packed, true) : zlib_inflate(packed.data(), packed.size(), m->size, out));
    };
    if (!load(0, opt.slot, slot) || !load(1, opt.model, model))
        return false;
    missing = missing_body_joints(mod_joint_ids(slot), mod_joint_ids(model));
    return missing.empty() && plain_compose(sizes, read, put, {}, opt);
}
