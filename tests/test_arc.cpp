// c++ -std=c++17 tests/test_arc.cpp -o build/test_arc && build/test_arc
#include <cassert>
#include <cstdio>
#include "../src/plain_compose.h"
#include "arc_vectors.h"

static unsigned fnv(const std::vector<uint8_t> &v) {
    unsigned h = 2166136261u;
    for (uint8_t c : v)
        h = (h ^ c) * 16777619u;
    return h;
}

int main() {
    std::vector<uint8_t> out;
    assert(zlib_inflate(kLevel9, sizeof kLevel9, kPlainSize, out) && fnv(out) == kPlainHash); // dynamic Huffman
    assert(zlib_inflate(kLevel1, sizeof kLevel1, kPlainSize, out) && fnv(out) == kPlainHash);
    assert(zlib_inflate(kStored, sizeof kStored, kPlainSize, out) && fnv(out) == kPlainHash); // stored blocks
    assert(zlib_inflate(kFixed, sizeof kFixed, 21, out) && !memcmp(out.data(), "abcabcabc hello hello", 21)); // fixed Huffman
    // a stored block right after a Huffman block: the bits read ahead past its end go back to the input
    assert(zlib_inflate(kFlushed, sizeof kFlushed, kFlushedSize, out) && fnv(out) == kFlushedHash);
    for (size_t cut = 0; cut + 4 < sizeof kFlushed; cut++) // cut short before its checksum: false, nothing read past it
        assert(!zlib_inflate(kFlushed, cut, kFlushedSize, out) && out.size() <= kFlushedSize);
    assert(zlib_inflate(kFlushed, sizeof kFlushed, 100, out, true) && fnv(out) != kFlushedHash && out.size() == 100); // a prefix
    assert(!zlib_inflate(kLevel9, sizeof kLevel9, kPlainSize - 1, out)); // wrong size
    assert(!zlib_inflate(kLevel9, sizeof kLevel9 / 2, kPlainSize, out)); // cut short
    assert(!zlib_inflate((const uint8_t *)"\x00\x00\x00", 3, 1, out));   // not zlib

    std::vector<ArcEntry> e = arc_entries(kArc, sizeof kArc);
    assert(e.size() == 2 && e[0].path == "pawn\\pl\\tex_BM" && e[0].type == kTexType && e[1].type == kModelType && e[1].size == 11);
    assert(arc_entries(kArc, 40).empty() && arc_entries(kArc, sizeof kArc - 1).empty()); // cut short
    assert(zlib_inflate(kArc + e[0].offset, e[0].packed, e[0].size, out));
    TexInfo t;
    assert(!tex_parse(out.data(), out.size(), t)); // RE5's TEX 0x70: not Revelations 2's
    { // TEX 0x9d: 8x8 DXT1, levels 8x8 (32 bytes), 4x4 (8), 2x2 kept short (2)
        std::vector<uint8_t> tex(16 + 3 * 4 + 32 + 8 + 2, 0x11);
        uint32_t head[7] = {0x2000209d, 3 | 8 << 6 | 8 << 19, 1 | 0x14 << 8 | 1 << 16, 28, 60, 68};
        memcpy(tex.data(), "TEX", 4), memcpy(tex.data() + 4, head, 24);
        assert(tex_parse(tex.data(), tex.size(), t) && t.width == 8 && t.height == 8 && t.mips == 3 && t.format == 0x31545844);
        assert(t.scale[0] == 1 && t.scale[3] == 1 && t.offsets[0] == 28 && t.sizes[0] == 32 && t.sizes[1] == 8 && t.sizes[2] == 2);
        tex[13] = 0x18; // DXT5: level 0 needs 64 bytes
        assert(!tex_parse(tex.data(), tex.size(), t));
        tex[13] = 0x14, tex[12] = 6; // a cube map (faces in the low byte of the third word)
        assert(!tex_parse(tex.data(), tex.size(), t));
        tex[12] = 1;
        assert(tex_parse(tex.data(), tex.size(), t));
        std::vector<uint8_t> cut(tex.begin(), tex.begin() + 60);
        assert(!tex_parse(cut.data(), cut.size(), t)); // level 1 runs past the end
        // Revelations: version 0xa09d, DXT1 as 0x13, DXT5 as 0x17
        uint32_t rev = 0x2000a09d;
        memcpy(tex.data() + 4, &rev, 4), tex[13] = 0x13;
        assert(tex_parse(tex.data(), tex.size(), t) && t.format == 0x31545844 && t.sizes[0] == 32);
        tex[13] = 0x17;
        assert(!tex_parse(tex.data(), tex.size(), t)); // DXT5 needs 64 bytes at level 0
        tex[13] = 0x27;
        assert(!tex_parse(tex.data(), tex.size(), t)); // RGBA8: not uploaded
        rev = 0x2000b09d, tex[13] = 0x13;
        memcpy(tex.data() + 4, &rev, 4);
        assert(!tex_parse(tex.data(), tex.size(), t)); // another version
    }
    assert(tex_level_size(0x35545844, 2, 1) == 16 && tex_level_size(21, 4, 2) == 32 && tex_level_size(0x33545844, 4, 4) == 0);

    // Writing: an archive rebuilt from its own pieces reads back the same.
    std::vector<ArcPiece> pieces;
    for (const ArcEntry &entry : e)
        pieces.push_back(ArcPiece{entry, kArc});
    std::vector<uint8_t> rebuilt = arc_write(pieces);
    std::vector<ArcEntry> again = arc_entries(rebuilt.data(), rebuilt.size());
    assert(again.size() == 2 && again[0].path == e[0].path && again[1].sizeField == e[1].sizeField && again[0].offset == 0x8000);
    assert(zlib_inflate(rebuilt.data() + again[1].offset, again[1].packed, again[1].size, out) && !memcmp(out.data(), "hello model", 11));

    // A figure taking a costume's model and textures: same-named entries are replaced, a main model under another
    // name takes the figure's name, the costume's extra textures are added, the figure's own data stays.
    auto archive = [&](std::vector<std::pair<std::string, uint32_t>> names) {
        std::vector<ArcPiece> list;
        for (auto &n : names) {
            ArcEntry x = e[1]; // any packed blob will do
            x.path = n.first, x.type = n.second;
            list.push_back(ArcPiece{x, kArc});
        }
        return arc_write(list);
    };
    std::vector<uint8_t> figure = archive({{"id\\fig\\pose", 0x76820d81}, {"pawn\\pl\\pl12\\model\\pl1200", kModelType}, {"pawn\\pl\\pl12\\model\\skin_BM", kTexType}});
    std::vector<uint8_t> same = archive({{"pawn\\pl\\pl12\\model\\pl1200", kModelType}, {"pawn\\pl\\pl12\\model\\skin_BM", kTexType}, {"pawn\\pl\\pl12\\model\\new_BM", kTexType},
                                         {"id_bhr\\10_cockpit\\tex_HD\\cockpit_00_ID", kTexType}}); // a HUD texture: not added
    std::vector<uint8_t> other = archive({{"pawn\\pl\\pl13\\model\\pl0100", kModelType}, {"pawn\\pl\\pl13\\model\\dress_BM", kTexType}});
    std::vector<uint8_t> made = figure_compose(figure, same);
    std::vector<ArcEntry> m = arc_entries(made.data(), made.size());
    assert(m.size() == 4 && m[0].path == "id\\fig\\pose" && m[1].path == "pawn\\pl\\pl12\\model\\pl1200" && m[3].path == "pawn\\pl\\pl12\\model\\new_BM");
    made = figure_compose(figure, other);
    m = arc_entries(made.data(), made.size());
    assert(m.size() == 4 && m[1].path == "pawn\\pl\\pl12\\model\\pl1200" && m[1].type == kModelType && m[2].path == "pawn\\pl\\pl12\\model\\skin_BM" &&
           m[3].path == "pawn\\pl\\pl13\\model\\dress_BM");
    assert(figure_compose(figure, std::vector<uint8_t>(10)).empty());

    // A Plain scene composed with a Plain variant: the variant's model (stored, its texture table read) and the entries
    // of its model folder the scene has replace the scene's, the textures its model names are added, the rest stays.
    std::vector<uint8_t> mod(0xb0 + 2 * 64, 0);
    memcpy(mod.data(), "MOD\0\x9c", 5);
    uint32_t two = 2, at = 0xb0;
    memcpy(&mod[0x20], &two, 4), memcpy(&mod[0x34], &at, 4);
    strcpy((char *)&mod[0xb0], "pawn\\pl\\pl0d\\model\\pl13_dress_BM");
    strcpy((char *)&mod[0xf0], "pawn\\pl\\pl0d\\model\\pl0d00_00Face_BM");
    assert(mod_texture_names(mod).size() == 2 && mod_texture_names(mod)[0] == "pawn\\pl\\pl0d\\model\\pl13_dress_BM");
    assert(mod_texture_names(std::vector<uint8_t>(0xb0)).empty());
    ArcEntry stored{"pawn\\pl\\pl0d\\model\\pl0d00", kModelType, mod.size(), mod.size(), 0, (uint32_t)mod.size()};
    std::vector<uint8_t> variantArc = arc_write({{stored, mod.data()}});
    std::vector<ArcEntry> v0 = arc_entries(variantArc.data(), variantArc.size());
    std::vector<ArcPiece> vp{{v0[0], variantArc.data()}};
    for (const char *n : {"pawn\\pl\\pl0d\\model\\pl13_dress_BM", "pawn\\pl\\pl0d\\model\\pl0d00_00Face_BM", "pawn\\pl\\pl0d\\model\\unused_BM"}) {
        ArcEntry x = strstr(n, "Face") ? e[0] : e[1]; // a blob the scene's texture does not have
        x.path = n, x.type = kTexType;
        vp.push_back(ArcPiece{x, kArc});
    }
    variantArc = arc_write(vp);
    std::vector<uint8_t> sceneArc = archive({{"event\\s100\\ev02\\ev_scene", 0x4c0db839}, {"pawn\\pl\\pl0d\\model\\PL0D00", kModelType},
                                             {"pawn\\pl\\pl0d\\model\\evf0110", kModelType}, {"pawn\\pl\\pl0d\\model\\pl0d00_00Face_BM", kTexType},
                                             {"pawn\\pl\\pl03\\model\\pl0300", kModelType}});
    std::vector<const std::vector<uint8_t> *> files{&sceneArc, &variantArc};
    auto read = [&](size_t i, size_t offset, size_t size, std::vector<uint8_t> &to) {
        if (i >= files.size() || offset + size > files[i]->size())
            return false;
        return to.assign(files[i]->begin() + offset, files[i]->begin() + offset + size), true;
    };
    std::vector<uint8_t> composed;
    auto put = [&](const uint8_t *d, size_t n) { composed.insert(composed.end(), d, d + n); };
    assert(scene_compose({sceneArc.size(), variantArc.size()}, read, put));
    std::vector<ArcEntry> c = arc_entries(composed.data(), composed.size());
    assert(c.size() == 6 && c[1].path == "pawn\\pl\\pl0d\\model\\PL0D00" && c[1].size == mod.size() && c[5].path == "pawn\\pl\\pl0d\\model\\pl13_dress_BM");
    assert(!memcmp(&composed[c[1].offset], mod.data(), mod.size()) && c[2].path == "pawn\\pl\\pl0d\\model\\evf0110"); // the face stays the scene's
    assert(c[3].packed == e[0].packed && e[0].packed != e[1].packed && c[4].path == "pawn\\pl\\pl03\\model\\pl0300");                 // same-named texture: the variant's
    std::vector<uint8_t> chrisOnly = archive({{"pawn\\pl\\pl03\\model\\pl0300", kModelType}});
    composed.clear();
    files = {&chrisOnly, &variantArc};
    assert(!scene_compose({chrisOnly.size(), variantArc.size()}, read, put) && composed.empty()); // its model is not in the scene

    // A cutscene face taking the worn variant's: same path (a mod's face) or an outfit build's exd_ name in the same
    // folder; models only when the variant has the same path; nothing added, the rest the evf archive's.
    std::vector<ArcEntry> evf = arc_entries(sceneArc.data(), sceneArc.size()); // any table will do for the plan
    std::vector<ArcEntry> faceEvf{evf[1], evf[2], evf[3]};                      // PL0D00 model, evf0110 model, pl0d00_00Face_BM
    faceEvf[0].path = "pawn\\pl\\pl13\\model\\evf0100", faceEvf[1].path = "pawn\\pl\\pl13\\model\\pl0100_00Face_BM", faceEvf[1].type = kTexType;
    faceEvf[2].path = "pawn\\pl\\pl13\\model\\pl0100_32Fhair_BM";
    std::vector<ArcEntry> worn{e[0], e[0], e[0], e[1]};
    worn[0].path = "pawn\\pl\\pl13\\model\\exd_pl0100_00Face_BM";          // outfit build
    worn[1].path = "PAWN\\pl\\pl13\\model\\pl0100_32Fhair_BM";             // a mod, same path
    worn[2].path = "pawn\\pl\\pl12\\model\\exd_pl0100_00Face_BM";          // another folder: not it
    worn[3].path = "pawn\\pl\\pl13\\model\\pl0100";                        // the body model: not in the evf archive
    worn.push_back(e[1]);
    worn.back().path = "pawn\\pl\\pl13\\model\\pl0100_00Face_BM";      // the game's name, left unused in a build
    auto fp = face_plan(faceEvf, worn);
    assert(fp.size() == 3 && fp[0].second == 0 && fp[1].second == 1 && fp[1].first.path == faceEvf[1].path && fp[1].first.packed == e[0].packed &&
           fp[2].second == 1 && fp[2].first.path == faceEvf[2].path);
    worn[3].path = "pawn\\pl\\pl13\\model\\evf0100", worn[3].type = kModelType; // a face model of its own: taken
    assert(face_plan(faceEvf, worn)[0].second == 1);
    assert(face_plan(faceEvf, {evf[0]})[1].second == 0);                        // nothing of the face: nothing taken
    std::vector<std::string> taken;
    composed.clear();
    std::vector<uint8_t> unrelated = archive({{"pawn\\om\\om0811\\model\\om0811", kModelType}});
    files = {&sceneArc, &unrelated};
    assert(!face_compose({sceneArc.size(), unrelated.size()}, read, put, taken) && composed.empty() && taken.empty());
    files = {&sceneArc, &variantArc};                                           // same-named Face texture: taken
    assert(face_compose({sceneArc.size(), variantArc.size()}, read, put, taken) && taken.size() == 2);
    c = arc_entries(composed.data(), composed.size());
    assert(c.size() == 5 && c[3].packed == e[0].packed && c[1].path == "pawn\\pl\\pl0d\\model\\PL0D00");

    // the rename rule the Plain compose and the live parts and tints share (plain_alias)
    assert(plain_texture_path("pawn\\pl\\pl0d\\model\\pl0d00", "pawn\\pl\\pl12\\model\\pl1200", "pawn\\pl\\pl12\\model\\pl1200_14Skin_BM") ==
           "pawn\\pl\\pl0d\\model\\pl12_pl1200_14Skin_BM");
    assert(plain_texture_path("pawn\\pl\\pl0d\\model\\pl0d00", "pl1200", "x").empty());
    // The Plain archive wearing another costume: its model under Plain's path, its textures renamed into Plain's
    // folder, its keyed chain taken, Plain's chain spheres left out (the costume has none), Plain's MTG kept (none
    // either), its soft-body file taken, the rest Plain's.
    auto entry = [&](const char *path, uint32_t type, size_t blob) { ArcEntry x = e[blob]; x.path = path, x.type = type; return x; };
    std::vector<ArcEntry> plainArc{entry("pawn\\pl\\pl0d\\model\\pl0d00", kModelType, 1), entry("pawn\\pl\\pl0d\\model\\pl0d00", kChainType, 0),
                                   entry("pawn\\pl\\pl0d\\model\\pl0d00", kChainCollisionType, 0), entry("pawn\\pl\\pl0d\\model\\pl0d00", kMtgType, 0),
                                   entry("pawn\\pl\\pl01\\soft\\pl01", 0x253f147, 0), entry("pawn\\pl\\pl01\\motion\\pl01action", 0x76820d81, 0),
                                   entry("pawn\\pl\\pl0d\\model\\pl0d00_00Face_BM", kTexType, 0)};
    std::vector<ArcEntry> costumeArc{entry("pawn\\pl\\pl13\\model\\pl0100", kModelType, 1), entry("pawn\\pl\\pl13\\model\\pl0100", kChainType, 1),
                                     entry("pawn\\pl\\pl01\\soft\\pl01", 0x253f147, 1), entry("pawn\\pl\\pl13\\model\\pl0100_00Face_BM", kTexType, 1)};
    PlainPlan pp;
    assert(plain_plan(plainArc, costumeArc, {"pawn\\pl\\pl13\\model\\pl0100_00Face_BM", "PAWN\\pl\\pl13\\model\\pl0100_00Face_BM"}, pp));
    assert(pp.textures.size() == 2 && pp.textures[0] == "pawn\\pl\\pl0d\\model\\pl13_pl0100_00Face_BM");
    auto &pe = pp.entries;
    assert(pe.size() == 7 && pe[0].second == 2 && pe[0].first.path == plainArc[0].path && pe[1].second == 1 && pe[1].first.type == kChainType &&
           pe[1].first.path == plainArc[1].path && pe[2].first.type == kMtgType && pe[2].second == 0 && pe[3].second == 1 &&
           pe[4].second == 0 && pe[5].second == 0 && pe[6].second == 1 && pe[6].first.path == pp.textures[0]); // one texture added for both names
    assert(!plain_plan(plainArc, costumeArc, {"pawn\\pl\\pl13\\model\\missing_BM"}, pp));           // a texture it lacks
    assert(!plain_plan(plainArc, {costumeArc[0], costumeArc[3]}, {}, pp));                              // no soft-body file
    std::vector<uint8_t> big(70000);
    for (size_t i = 0; i < big.size(); i++)
        big[i] = (uint8_t)(i * 7);
    std::vector<uint8_t> storedZ = zlib_stored(big);
    assert(zlib_inflate(storedZ.data(), storedZ.size(), big.size(), out) && out == big);                   // two stored blocks
    std::vector<uint8_t> renamedMod = mod_rename_textures(mod, {"a", "pawn\\pl\\pl0d\\model\\pl13_x"});
    assert(mod_texture_names(renamedMod) == std::vector<std::string>({"a", "pawn\\pl\\pl0d\\model\\pl13_x"}) && mod_rename_textures(mod, {"a"}).empty());

    // (RE5's Plain archive with a stockings map: not in Revelations 2, whose TEX the test's RE5 texture is not.)

    // An outfit build gives the evf face only the maps the face and eye models name; the evf hair stays the costume's.
    auto makeMod = [](std::vector<std::string> names) {
        std::vector<uint8_t> m(0xb0 + names.size() * 64, 0);
        memcpy(m.data(), "MOD\0\x9c", 5);
        uint32_t n = (uint32_t)names.size(), at = 0xb0;
        memcpy(&m[0x20], &n, 4), memcpy(&m[0x34], &at, 4);
        for (size_t i = 0; i < names.size(); i++)
            memcpy(&m[0xb0 + i * 64], names[i].data(), names[i].size());
        return m;
    };
    auto storedEntry = [](const char *path, uint32_t type, const std::vector<uint8_t> &data) {
        return ArcEntry{path, type, data.size(), data.size(), 0, (uint32_t)data.size()};
    };
    std::vector<uint8_t> evfFace = makeMod({"pawn\\pl\\pl13\\model\\pl0100_00Face_BM"}), evfHair = makeMod({"pawn\\pl\\pl13\\model\\pl0100_32Fhair_BM"});
    std::vector<uint8_t> buildModel = makeMod({"pawn\\pl\\pl13\\model\\exd_pl0100_00Face_BM", "pawn\\pl\\pl13\\model\\exd_pl0100_32Fhair_BM"});
    std::vector<uint8_t> evfArc = arc_write({{storedEntry("pawn\\pl\\pl13\\model\\evf0100", kModelType, evfFace), evfFace.data()},
                                             {storedEntry("pawn\\pl\\pl13\\model\\evf0101", kModelType, evfHair), evfHair.data()},
                                             {entry("pawn\\pl\\pl13\\model\\pl0100_00Face_BM", kTexType, 1), kArc},
                                             {entry("pawn\\pl\\pl13\\model\\pl0100_32Fhair_BM", kTexType, 1), kArc}});
    std::vector<uint8_t> buildArc = arc_write({{storedEntry("pawn\\pl\\pl13\\model\\pl0100", kModelType, buildModel), buildModel.data()},
                                               {entry("pawn\\pl\\pl13\\model\\exd_pl0100_00Face_BM", kTexType, 0), kArc},
                                               {entry("pawn\\pl\\pl13\\model\\exd_pl0100_32Fhair_BM", kTexType, 0), kArc}});
    assert(evf_hair(arc_entries(evfArc.data(), evfArc.size())[1]) && !evf_hair(arc_entries(evfArc.data(), evfArc.size())[0]));
    files = {&evfArc, &buildArc};
    composed.clear(), taken.clear();
    assert(face_compose({evfArc.size(), buildArc.size()}, read, put, taken));
    assert(taken == std::vector<std::string>({"pawn\\pl\\pl13\\model\\pl0100_00Face_BM"}));   // the face, not the hair
    c = arc_entries(composed.data(), composed.size());
    assert(c.size() == 4 && c[2].packed == e[0].packed && c[3].packed == e[1].packed);
    puts("arc: ok");
}
