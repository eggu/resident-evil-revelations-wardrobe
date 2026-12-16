// c++ -std=c++17 tests/test_stocking_tiles.cpp -o build/test_stocking_tiles && build/test_stocking_tiles
#include <cassert>
#include <cstdio>
#include "../src/stocking_model.h"
#include "../src/stocking_tiles.h"
#include "../src/stocking_merge.h"
using namespace stocking_tiles;
static void put(std::vector<uint8_t> &b, const void *v, size_t n) { b.insert(b.end(), (const uint8_t *)v, (const uint8_t *)v + n); }
int main() {
    // INI: sections, keys, numbers, missing values.
    const char *text = "[Patterns]\nOversample=1.5\n[sheer]\nKind=material\nAround = 6\nHeight=6.0\nGround=1\n[x]\nHeight=abc\n";
    FILE *f = fopen("build/test_tiles.ini", "wb");
    fputs(text, f), fclose(f);
    Ini ini;
    assert(ini.load("build/test_tiles.ini") && ini.has("sheer") && !ini.has("nope"));
    assert(ini.get("sheer", "Kind") == "material" && ini.num("sheer", "Around", 0) == 6 && ini.num("x", "Height", 7) == 7 && ini.get("x", "No", "d") == "d");
    // The bake's tile size: a power of two over oversample x texels per repeat, 8..1024.
    assert(tile_size(6, 0.02395f, 1.5f) == 512 && tile_size(1.8f, 0.02395f, 1.5f) == 128 && tile_size(48, 0.02395f, 1.5f) == 1024 && tile_size(0.01f, 1, 1.5f) == 8);
    // Bilinear sampling: wraps where asked, clamps and gives 0 outside where not.
    Map8 t;
    t.w = 2, t.h = 2, t.v = {0, 255, 255, 0};
    assert(sample(t, 0.25f, 0.25f, true, true) == 0 && sample(t, 0.75f, 0.25f, true, true) == 1);
    assert(sample(t, 1.25f, 0.25f, true, true) == 0 && sample(t, 1.25f, 0.25f, false, true) == 0 && sample(t, 0.5f, 0.25f, true, true) == 0.5f);
    // The coordinate map: chunks of rows, each row's four planes delta coded.
    int w = 8, h = 9, rows = 4, chunks = (h + rows - 1) / rows; // the last chunk is short
    std::vector<uint8_t> file = {'S', 'C', 'R', 'D'};
    uint32_t head[7] = {1, (uint32_t)w, (uint32_t)h, 0, 0, (uint32_t)rows, (uint32_t)chunks};
    float texel = 0.5f, top = 70;
    memcpy(&head[3], &texel, 4), memcpy(&head[4], &top, 4);
    put(file, head, 28);
    for (int chunk = 0; chunk < chunks; chunk++) {
        std::vector<uint8_t> raw;
        for (int y = chunk * rows; y < std::min(h, chunk * rows + rows); y++) {
            uint16_t pt = 0, pr = 0;
            uint32_t pl = 0;
            uint8_t pm = 0;
            std::vector<uint16_t> dt, dr;
            std::vector<uint32_t> dl;
            std::vector<uint8_t> dm;
            for (int x = 0; x < w; x++) {
                uint16_t tv = (uint16_t)(x * 16384), rv = (uint16_t)(64 * (x + 1));
                uint32_t lv = (uint32_t)((64 + y + x) * 16384);
                uint8_t mv = x == 7 ? 0 : 255;
                if (!mv)
                    tv = 0, rv = 0, lv = 0;
                dt.push_back((uint16_t)(tv - pt)), dl.push_back(lv - pl), dr.push_back((uint16_t)(rv - pr)), dm.push_back((uint8_t)(mv - pm));
                pt = tv, pl = lv, pr = rv, pm = mv;
            }
            put(raw, dt.data(), w * 2), put(raw, dl.data(), w * 4), put(raw, dr.data(), w * 2), put(raw, dm.data(), w);
        }
        std::vector<uint8_t> z = stocking_model::pack(raw);
        uint32_t sizes[2] = {(uint32_t)raw.size(), (uint32_t)z.size()};
        put(file, sizes, 8), put(file, z.data(), z.size());
    }
    f = fopen("build/test_tiles.coord", "wb");
    fwrite(file.data(), 1, file.size(), f), fclose(f);
    Coords c;
    assert(c.open("build/test_tiles.coord") && c.width == 8 && c.height == 9 && c.texel == 0.5f && c.top == 70);
    CoordReader reader(c);
    CoordRow r;
    for (int y = 0; y < h; y++) {
        assert(reader.row(y, r));
        assert(r.turn[1] == 0.25f && r.turn[2] == 0.5f && r.length[2] == y + 2 && r.radius[0] == 1 && r.mask[0] == 1 && r.mask[7] == 0 && r.length[7] == 0);
    }
    file[4] = 2; // another version
    f = fopen("build/test_tiles.coord", "wb");
    fwrite(file.data(), 1, file.size(), f), fclose(f);
    Coords bad;
    assert(!bad.open("build/test_tiles.coord"));
    // The bake's Gain: 255 over the middle covered value of every 97th texel.
    std::vector<uint8_t> cover(97 * 5, 0);
    uint8_t v[5] = {0, 51, 51, 85, 255};
    for (int i = 0; i < 5; i++)
        cover[i * 97] = v[i];
    assert(density_gain(cover) == 3.0f && density_gain(std::vector<uint8_t>(10, 0)) == 1);
    assert(hem_height(1) == -0.5f && hem_height(33) == 0 && hem_height(129) == 1.5f); // foot_hem.z: 1 + (height + 0.5) * 64
    // The crotch openings: distances as tools/stocking_mid.py distance has them (its numbers for these points), at the
    // default openings and at Jill BSAA N's.
    {
        const float pts[5][3] = {{0, 0, 0}, {1, 5, 4}, {3, -2, -6}, {6, 10, 2}, {0.5f, 2, -9}};
        const float plain[5] = {3.48821f, 0.70261f, 6.17363f, 5.08686f, 1.31909f}, jill[5] = {2.41864f, 3.20304f, 5.52352f, 7.4201f, 0.92167f};
        CrotchShape s, j;
        s.size = 1.44f, j.front[0] = 3.6f, j.front[1] = 0.4f, j.back[1] = 1.4f, j.size = 1.44f, j.frontSize = 0.8f;
        Ini legs;
        legs.sections["Legs"] = {{"CrotchFront", "3.6,0.4"}, {"CrotchBack", "7.5,1.4"}, {"CrotchSize", "1.44"}, {"CrotchFrontSize", "0.8"}};
        CrotchShape read;
        read.read(legs);
        for (int i = 0; i < 5; i++)
            assert(std::fabs(crotch_distance(pts[i][0], pts[i][1], pts[i][2], s) - plain[i]) < 1e-4f && std::fabs(crotch_distance(pts[i][0], pts[i][1], pts[i][2], j) - jill[i]) < 1e-4f &&
                   std::fabs(crotch_distance(pts[i][0], pts[i][1], pts[i][2], read) - jill[i]) < 1e-4f);
        legs.sections["Legs"]["CrotchSize"] = "0";
        read.read(legs);
        assert(read.size == 1.2f && read.front[0] == 4.2f);
        // Stored along each row as differences (mod 65536): two rows of two texels.
        uint16_t places[12] = {32768, 32800, 1, 65535, 2, 32760, 0, 0, 0, 40000, 100, 7}, stored[12];
        for (int k = 0; k < 12; k++)
            stored[k] = (uint16_t)(places[k] - (k % 6 >= 3 ? places[k - 3] : 0));
        std::vector<uint8_t> data((uint8_t *)stored, (uint8_t *)stored + 24);
        crotch_places(data, 2);
        assert(!memcmp(data.data(), places, 24));
    }
    {   // Feet over a body: the blocks holding a feet texel come from the feet at every level, the rest stays the body's.
        auto tex = [](uint8_t fill, int w, int h) { // DXT1, two levels
            std::vector<uint8_t> t(0x28 + 8 + (size_t)(w / 4) * (h / 4) * 8 + 8, fill);
            memcpy(t.data(), "TEX\0", 4), t[4] = 0x70, t[5] = 0, t[8] = 2, t[9] = 1, t[0x0c] = (uint8_t)w, t[0x0d] = 0, t[0x0e] = (uint8_t)h, t[0x0f] = 0;
            memcpy(t.data() + 0x14, "DXT1", 4);
            uint32_t at[2] = {0x30, 0x30 + (uint32_t)(w / 4) * (h / 4) * 8};
            memcpy(t.data() + 0x28, at, 8);
            return t;
        };
        std::vector<uint8_t> body = tex(0xaa, 8, 8), feet = tex(0x55, 8, 8), out, mask(16 * 16); // the mask at twice the size
        mask[2 * 16 + 11] = 255;                                                                  // texel (5, 1): block 1 of level 0
        assert(tex_merge_blocks(body, feet, mask, 16, 16, out) && out.size() == body.size());
        for (int k = 0; k < 4; k++)
            assert(out[0x30 + k * 8] == (k == 1 ? 0x55 : 0xaa) && out[0x30 + k * 8 + 7] == (k == 1 ? 0x55 : 0xaa));
        assert(out[0x50] == 0x55 && !memcmp(out.data(), body.data(), 0x30)); // level 1's one block; the header the body's
        assert(tex_merge_blocks(body, feet, std::vector<uint8_t>(256), 16, 16, out) && out == body); // no feet: the body's bytes
        assert(!tex_merge_blocks(body, tex(0x55, 8, 4), mask, 16, 16, out) && !tex_merge_blocks(body, feet, mask, 16, 8, out));
        assert(std::string(skin_maps(true, true)) == "skin" && std::string(skin_maps(true, false)) == "body" &&
               std::string(skin_maps(false, true)) == "feet" && !*skin_maps(false, false));
        assert(std::string(skin_maps(true, false, true)) == "skin" && std::string(skin_maps(true, true, true)) == "skin" &&
               !*skin_maps(false, false, true)); // hands merged into the body's maps; never without the body
    }
    {   // Looks one after another on Tribal (body, feet and hands on textures of their own). `live`: whether each part's
        // texture holds our maps (its live source); a rescan of the costumes makes the layers anew and touches no texture.
        struct Look { bool body, feet, hands; };
        SkinParts live;
        auto put_on = [&](const SkinParts &shown, Look look) {
            SkinParts want;
            want.body = look.body, want.feet = look.feet, want.hands = look.hands && look.body;
            SkinPlan p = skin_plan(shown, want);
            if (p.off.feet) live.feet = false;
            if (p.off.hands) live.hands = false;
            if (p.off.body) live.body = false;
            if (p.on.body) live.body = true;
            if (p.on.feet) live.feet = true;
            if (p.on.hands) live.hands = true;
        };
        const Look bodyHands{true, true, true}, legsOnly{false, true, false}, bodyBare{true, true, false};
        // preset with body and hands -> (rescan) -> preset without the body: the body and the hands come off
        put_on(live, bodyHands);
        assert(live.body && live.hands);
        put_on(live, legsOnly);
        assert(!live.body && !live.hands && live.feet);
        // -> a body turned on in the panel, hands bare: the earlier hands do not come back
        put_on(live, bodyBare);
        assert(live.body && !live.hands);
        // a covered look, then legs only, then bare hands: the hands go and stay gone
        put_on(live, bodyHands), put_on(live, bodyBare);
        assert(live.body && !live.hands);
        // what the mod did before: the shown state remembered in the layer, which a rescan cleared -> nothing came off
        live = SkinParts();
        put_on(live, bodyHands);
        SkinParts remembered; // the rescanned layer's
        put_on(remembered, legsOnly);
        assert(live.body && live.hands); // the bug: the body and the hands stayed on
        assert(!skin_plan(live, SkinParts()).on.body && skin_plan(live, SkinParts()).off.body && skin_plan(live, SkinParts()).off.hands);
    }
    puts("test_stocking_tiles passed");
}
