// c++ -std=c++17 tests/test_npc_compose.cpp -o build/test_npc_compose && build/test_npc_compose
#include <cassert>
#include <cstdio>
#include "../src/npc_compose.h"

// A model: `textures` names, bones with `ids` at `boneAt` (em models keep them after other data), and some
// "strip" bytes that must come out unchanged.
static std::vector<uint8_t> make_model(const std::vector<std::string> &textures, const std::vector<int> &ids, uint32_t boneAt = 0xb0) {
    uint32_t texAt = boneAt + (uint32_t)ids.size() * 24, n = (uint32_t)textures.size();
    std::vector<uint8_t> m(texAt + n * 64 + 64, 0);
    memcpy(m.data(), "MOD\0\x9c", 5);
    uint16_t bones = (uint16_t)ids.size();
    memcpy(&m[6], &bones, 2), memcpy(&m[0x20], &n, 4), memcpy(&m[0x2c], &boneAt, 4), memcpy(&m[0x34], &texAt, 4);
    for (size_t i = 0; i < ids.size(); i++)
        m[boneAt + i * 24] = (uint8_t)ids[i];
    for (size_t i = 0; i < textures.size(); i++)
        memcpy(&m[texAt + i * 64], textures[i].data(), textures[i].size());
    for (size_t i = texAt + n * 64; i < m.size(); i++)
        m[i] = (uint8_t)(i * 13); // strips, indices
    return m;
}
struct Blob {
    std::string path;
    uint32_t type;
    std::vector<uint8_t> data;
};
static std::vector<uint8_t> make_arc(const std::vector<Blob> &blobs) {
    std::vector<ArcPiece> pieces;
    for (const Blob &b : blobs)
        pieces.push_back({ArcEntry{b.path, b.type, b.data.size(), b.data.size(), 0, (uint32_t)b.data.size()}, b.data.data()});
    return arc_write(pieces);
}
static std::vector<uint8_t> entry_data(const std::vector<uint8_t> &arc, const std::string &path, uint32_t type) {
    for (const ArcEntry &e : arc_entries(arc.data(), arc.size()))
        if (e.path == path && e.type == type) {
            std::vector<uint8_t> out;
            if (e.packed == e.size)
                return std::vector<uint8_t>(arc.begin() + e.offset, arc.begin() + e.offset + e.packed);
            assert(zlib_inflate(arc.data() + e.offset, e.packed, e.size, out));
            return out;
        }
    return {};
}

int main() {
    // joints: bones at the header's offset, also when it is not 0xb0 (em models)
    std::vector<uint8_t> em = make_model({"pawn\\em\\em80\\model\\em8000_BM"}, {0, 1, 2, 116, 241}, 0x400);
    assert(mod_joint_ids(em) == std::vector<int>({0, 1, 2, 116, 241}) && mod_joint_ids({1, 2, 3}).empty());
    // a body joint the costume lacks refuses it; outfit joints (100 on) do not
    assert(missing_body_joints({0, 1, 2, 106, 160}, {0, 1, 2, 124}).empty());              // story Jill -> BSAA
    assert(missing_body_joints({0, 1, 2, 50}, {0, 1, 2}) == std::vector<int>({50}));
    // JointEx follows only when no other body of the folder stays; heads do not count
    std::vector<ArcEntry> scene{{"pawn\\em\\em80\\model\\em8000", kModelType}, {"pawn\\em\\em80\\model\\evf0500", kModelType},
                                {"pawn\\em\\em80\\model\\em80", kJointExType}};
    assert(jointex_follows(scene, "pawn\\em\\em80\\model\\em8000", {"pawn\\em\\em80\\model\\em8000"}));
    scene.push_back({"pawn\\em\\em80\\model\\em8100", kModelType}); // ev613_00, ev614_00: LiN Wesker stays
    assert(!jointex_follows(scene, "pawn\\em\\em80\\model\\em8000", {"pawn\\em\\em80\\model\\em8000"}));
    // Jill's cutscene head slots, in face, hair, eyes order
    std::vector<ArcEntry> jill{{"pawn\\pl\\pl08\\model\\evf0203", kModelType}, {"pawn\\pl\\pl08\\model\\evf0200", kModelType},
                               {"pawn\\pl\\pl08\\model\\evf0201", kModelType}, {"pawn\\pl\\pl08\\model\\pl0800", kModelType},
                               {"pawn\\pl\\pl02\\model\\evf0210", kModelType}};
    assert(jill_head_slots(jill, "pawn\\pl\\pl08\\model\\pl0800") ==
           std::vector<std::string>({"pawn\\pl\\pl08\\model\\evf0200", "pawn\\pl\\pl08\\model\\evf0201", "pawn\\pl\\pl08\\model\\evf0203"}));
    assert(jill_head_slots({jill[1], jill[2]}, "pawn\\pl\\pl08\\model\\pl0800").empty()); // no eyes model
    assert(jill_head("BSAA") && std::string(jill_head("BSAA")->models[1]) == "evf0211" && !jill_head("Midnight"));

    // A scene with story Wesker (em8000: its JointEx, chain, soft body) and LiN Wesker's head, wearing STARS.
    std::vector<uint8_t> wesker = make_model({"pawn\\em\\em80\\model\\em8000_BM"}, {0, 1, 2}, 0x300);
    std::vector<uint8_t> stars = make_model({"pawn\\pl\\pl16\\model\\pl1600_00_BM", "pawn\\pl\\pl16\\model\\em8003_BM", "pawn\\em\\em80\\model\\em80_cube",
                                             "pawn\\pl\\pl15\\model\\cube", "pawn\\pl\\pl16\\Model\\cube"},
                                            {0, 1, 2, 242}); // em80_cube: in neither archive, kept as named; two "cube"s
    std::vector<uint8_t> tex(64, 7), tex2(64, 9), jx(32, 1), jxStars(32, 2), soft(16, 3), chain(16, 4), head(40, 5);
    std::vector<uint8_t> sceneArc = make_arc({{"pawn\\em\\em80\\model\\em8000", kModelType, wesker}, {"pawn\\em\\em80\\model\\em8000", kChainType, chain},
                                              {"pawn\\em\\em80\\model\\em80", kJointExType, jx}, {"pawn\\em\\em80\\soft\\em80", 0x253f147, soft},
                                              {"pawn\\em\\em80\\model\\evf0500", kModelType, head}, {"pawn\\em\\em80\\model\\em8000_BM", kTexType, tex}});
    std::vector<uint8_t> starsArc = make_arc({{"pawn\\pl\\pl16\\model\\pl1600", kModelType, stars}, {"pawn\\pl\\pl00\\model\\pl00", kJointExType, jxStars},
                                              {"pawn\\pl\\pl16\\model\\pl1600_00_BM", kTexType, tex2}, {"pawn\\pl\\pl16\\model\\em8003_BM", kTexType, tex},
                                              {"pawn\\pl\\pl15\\model\\cube", kTexType, jx}, {"pawn\\pl\\pl16\\Model\\cube", kTexType, soft}});
    std::vector<const std::vector<uint8_t> *> files{&sceneArc, &starsArc};
    std::vector<uint8_t> composed;
    auto read = [&](size_t i, size_t offset, size_t size, std::vector<uint8_t> &to) {
        if (i >= files.size() || offset + size > files[i]->size())
            return false;
        to.assign(files[i]->begin() + offset, files[i]->begin() + offset + size);
        return true;
    };
    auto put = [&](const uint8_t *d, size_t n) { composed.insert(composed.end(), d, d + n); };
    SlotOptions o = npc_options("PAWN\\em\\em80\\model\\em8000", "", true);
    // Plain's rules refuse it (the costume has no file under the scene's soft path); the NPC options keep the scene's
    assert(!plain_compose({sceneArc.size(), starsArc.size()}, read, put) && composed.empty());
    assert(plain_compose({sceneArc.size(), starsArc.size()}, read, put, {}, o));
    std::vector<ArcEntry> c = arc_entries(composed.data(), composed.size());
    assert(c.size() == 9);
    std::vector<uint8_t> model = entry_data(composed, "pawn\\em\\em80\\model\\em8000", kModelType);
    assert(mod_texture_names(model) ==
           std::vector<std::string>({"pawn\\em\\em80\\model\\pl16_pl1600_00_BM", "pawn\\em\\em80\\model\\pl16_em8003_BM", "pawn\\em\\em80\\model\\em80_cube",
                                     "pawn\\em\\em80\\model\\pl15_cube", "pawn\\em\\em80\\model\\pl16_cube"})); // by each map's own folder
    assert(mod_joint_ids(model) == mod_joint_ids(stars));
    size_t texAt = 0xb0 + 4 * 24 + 5 * 64; // strips and indices: byte for byte the costume's
    assert(model.size() == stars.size() && std::equal(model.begin() + texAt, model.end(), stars.begin() + texAt));
    assert(entry_data(composed, "pawn\\em\\em80\\model\\em80", kJointExType) == jxStars);      // JointEx follows
    assert(entry_data(composed, "pawn\\em\\em80\\soft\\em80", 0x253f147) == soft);            // soft body: the scene's
    assert(entry_data(composed, "pawn\\em\\em80\\model\\evf0500", kModelType) == head);       // the head stays
    assert(entry_data(composed, "pawn\\em\\em80\\model\\em8000_BM", kTexType) == tex);        // its maps stay (the head's)
    assert(entry_data(composed, "pawn\\em\\em80\\model\\pl16_pl1600_00_BM", kTexType) == tex2);
    assert(entry_data(composed, "pawn\\em\\em80\\model\\em8000", kChainType).empty());        // the costume has no chain: none
    // without JointEx following (LiN Wesker in the same folder) the scene's stays
    composed.clear();
    assert(plain_compose({sceneArc.size(), starsArc.size()}, read, put, {}, npc_options("pawn\\em\\em80\\model\\em8000", "", false)));
    assert(entry_data(composed, "pawn\\em\\em80\\model\\em80", kJointExType) == jx);
    // a second compose of the same archive (a head after the body) reuses a renamed map the first put in
    std::vector<uint8_t> first = composed;
    std::vector<uint8_t> starsHead = make_model({"pawn\\pl\\pl16\\model\\em8003_BM"}, {0, 1});
    std::vector<uint8_t> headArc = make_arc({{"pawn\\pl\\pl16\\model\\evf9999", kModelType, starsHead}, {"pawn\\pl\\pl16\\model\\em8003_BM", kTexType, tex}});
    files = {&first, &headArc};
    composed.clear();
    SlotOptions h = npc_options("pawn\\em\\em80\\model\\evf0500", "pawn\\pl\\pl16\\model\\evf9999", false);
    assert(plain_compose({first.size(), headArc.size()}, read, put, {}, h));
    c = arc_entries(composed.data(), composed.size());
    assert(c.size() == 9); // no second copy of pl16_em8003_BM
    assert(mod_texture_names(entry_data(composed, "pawn\\em\\em80\\model\\evf0500", kModelType))[0] == "pawn\\em\\em80\\model\\pl16_em8003_BM");
    h.reuse = false;
    composed.clear();
    assert(!plain_compose({first.size(), headArc.size()}, read, put, {}, h)); // Plain's rule: a taken name refuses
    // the story bodies a scene holds, and a costume lacking a body joint refused (nothing put)
    std::vector<ArcEntry> sceneTable = arc_entries(sceneArc.data(), sceneArc.size());
    assert(npc_bodies_in(sceneTable).size() == 1 && std::string(npc_bodies_in(sceneTable)[0]->key) == "wesker/story");
    assert(npc_bodies_in({{"pawn\\em\\em80\\model\\em8100", kModelType}}).empty()); // LiN Wesker: not a story body here
    files = {&sceneArc, &starsArc};
    composed.clear();
    std::vector<int> missing;
    assert(npc_compose({sceneArc.size(), starsArc.size()}, read, put, npc_options("pawn\\em\\em80\\model\\em8000", "", true), missing) && missing.empty());
    std::vector<uint8_t> armless = make_model({"pawn\\pl\\pl16\\model\\pl1600_00_BM"}, {0, 1}); // no joint 2
    std::vector<uint8_t> armlessArc = make_arc({{"pawn\\pl\\pl16\\model\\pl1600", kModelType, armless}, {"pawn\\pl\\pl16\\model\\pl1600_00_BM", kTexType, tex2}});
    files = {&sceneArc, &armlessArc};
    composed.clear();
    assert(!npc_compose({sceneArc.size(), armlessArc.size()}, read, put, npc_options("pawn\\em\\em80\\model\\em8000", "", true), missing));
    assert(missing == std::vector<int>({2}) && composed.empty());
    // the steps of a scene with story Jill (pl0800 and pl0801, her three heads) and story Wesker
    std::vector<ArcEntry> ev309{{"pawn\\pl\\pl08\\model\\Pl0800", kModelType}, {"pawn\\pl\\pl08\\model\\pl0801", kModelType},
                                {"pawn\\pl\\pl08\\model\\evf0200", kModelType}, {"pawn\\pl\\pl08\\model\\evf0201", kModelType},
                                {"pawn\\pl\\pl08\\model\\evf0203", kModelType}, {"pawn\\em\\em80\\model\\em8000", kModelType}};
    std::vector<const NpcBody *> in = npc_bodies_in(ev309);
    assert(in.size() == 2 && std::string(in[0]->key) == "wesker/story" && std::string(in[1]->key) == "jill/story");
    auto archive = [](const std::string &costume, const std::string &) { return costume == "Nothing" ? std::string() : "C:\\" + costume + ".arc"; };
    auto modelOf = [](const std::string &file) { return file == "C:\\BSAA.arc" ? std::string("pawn\\pl\\pl02\\model\\Pl0200") : std::string("pawn\\pl\\pl14\\model\\pl1400"); };
    std::vector<NpcStep> steps = npc_steps(ev309, in, {"STARS", "BSAA"}, archive, modelOf, "E\\");
    assert(steps.size() == 5 && steps[0].file == "C:\\STARS.arc" && steps[0].opt.slot == "pawn\\em\\em80\\model\\em8000" && steps[0].opt.jointEx);
    assert(steps[1].file == "C:\\BSAA.arc" && !steps[1].opt.jointEx); // pl0801 stays in pl08: Jill's JointEx stays
    assert(steps[2].file == "E\\ev606_00.arc" && steps[2].opt.slot == "pawn\\pl\\pl08\\model\\evf0200" && steps[2].opt.model == "pawn\\pl\\pl02\\model\\evf0210" &&
           steps[2].opt.nameAs == "pawn\\pl\\pl02\\model\\Pl0200" && steps[4].opt.model == "pawn\\pl\\pl02\\model\\evf0213");
    steps = npc_steps(ev309, in, {"", "Battle Suit"}, archive, modelOf, "E\\");     // her own outfit (a mod of it): her own head
    assert(steps.size() == 1 && steps[0].file == "C:\\Battle Suit.arc");
    assert(npc_steps(ev309, in, {"", ""}, archive, modelOf, "E\\").empty());          // as the game has it: nothing
    assert(npc_steps(ev309, in, {"Nothing", ""}, archive, modelOf, "E\\").empty());   // no archive for the costume
    puts("npc compose: ok");
}
