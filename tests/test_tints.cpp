// c++ -std=c++17 tests/test_tints.cpp -o build/test_tints && build/test_tints
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include "../src/tints.h"
#include "../src/presets.h"
#include "../src/tint_paint.h"

int main() {
    float hdr[3]={2.55f,4,1},colour[3],back[3];
    float brightness=tint_colour(hdr,colour);
    assert(brightness==4 && colour[1]==1);
    tint_from_colour(colour,brightness,back);
    for(int i=0;i<3;i++) assert(std::fabs(back[i]-hdr[i])<0.0001f);
    float black[3]={};assert(tint_colour(black,colour)==0 && colour[0]==1);
    tint_from_colour(colour,0,back);assert(back[0]==0 && back[1]==0 && back[2]==0);

    float control[3]={0.25f,0.25f,0.25f}, strength=2, effective[3], restored[3], restoredStrength;
    assert(tint_controls_parse(tint_controls_format(control,strength),restored,restoredStrength,effective));
    assert(restored[0]==0.25f && restored[1]==0.25f && restoredStrength==2 && effective[0]==0.5f);
    control[0]=control[1]=control[2]=0;
    assert(tint_controls_parse(tint_controls_format(control,1),restored,restoredStrength,effective));
    assert(restored[0]==0 && restoredStrength==1);
    assert(tint_controls_parse("0 0 0",restored,restoredStrength,effective) && restored[0]==0 && restoredStrength==1);
    assert(tint_controls_parse("0.5 0.5 0.5",restored,restoredStrength,effective) && restored[0]==0.5f && restoredStrength==1);
    assert(tint_controls_parse("2.55 4 1",restored,restoredStrength,effective) && restoredStrength==4);
    assert(!tint_controls_parse("1 0 0 9",restored,restoredStrength,effective));
    assert(!tint_controls_parse("1 0 0 1 garbage",restored,restoredStrength,effective));
    // Opacity: 0 is the texture as loaded, 1 the filter; written only below 1, so four-value lines stay as they were.
    float tred[3]={1,0,0},blend[3],opacity=0;
    tint_from_colour(tred,2,blend,0);assert(blend[0]==1 && blend[1]==1 && blend[2]==1);
    tint_from_colour(tred,2,blend,0.5f);assert(blend[0]==1.5f && blend[1]==0.5f);
    assert(tint_controls_format(tred,2,1)==tint_controls_format(tred,2));
    assert(tint_controls_parse(tint_controls_format(tred,2,0.25f),restored,restoredStrength,effective,&opacity));
    assert(opacity==0.25f && restoredStrength==2 && restored[0]==1 && effective[0]==1.25f && effective[1]==0.75f);
    assert(tint_controls_parse("0.5 0.5 0.5 1",restored,restoredStrength,effective,&opacity) && opacity==1);
    assert(tint_controls_parse("2 1 1",restored,restoredStrength,effective,&opacity) && opacity==1);
    assert(!tint_controls_parse("1 0 0 1 2",restored,restoredStrength,effective) && !tint_controls_parse("1 0 0 1 -0.1",restored,restoredStrength,effective));
    assert(!tint_controls_parse("1 0 0 1 0.5 1",restored,restoredStrength,effective));
    assert(tint_texture("model\\chara\\pl\\pl1010\\pl1010_skin_BM") && tint_texture("model\\chara\\np\\np1000\\x_bm"));
    assert(!tint_texture("model\\chara\\pl\\pl1010\\pl1010_skin_NM") && !tint_texture("model\\chara\\pl\\pl1010\\pl1010_skin_MM"));
    assert(!tint_texture("model\\chara\\textures\\Chara000_DM_HQ") && !tint_texture("effect\\tex\\0000\\tx0000_BM"));
    assert(!tint_texture("model\\chara\\pl\\x_BMX") && !tint_texture("BM") && !tint_texture("pawn\\pl\\pl21\\model\\pl0f00_suit_BM"));
    { // diffuse_textures: the material's diffuse slot names the map, whatever it is called; effect\ maps left out
        std::vector<uint8_t> m(0x80 + 3 * 64 + 3 * 160);
        memcpy(m.data(), "MOD\0", 4), m[4] = 0x9c, m[10] = 3;
        uint32_t nt = 3, to = 0x80;
        memcpy(&m[0x20], &nt, 4), memcpy(&m[0x34], &to, 4);
        strcpy((char *)&m[to], "path\\to_textures\\ShevaBodyBM"), strcpy((char *)&m[to + 64], "pawn\\x_NM"), strcpy((char *)&m[to + 128], "effect\\mod\\x_BM");
        uint32_t slots[3] = {1, 3, 1}; // material 0 and 2 draw texture 1, material 1 an effect map
        for (int i = 0; i < 3; i++) memcpy(&m[to + 3 * 64 + i * 160 + 24], &slots[i], 4);
        auto d = diffuse_textures(m);
        assert(d.size() == 1 && d[0] == "path\\to_textures\\ShevaBodyBM");
        m[4] = 0;
        assert(diffuse_textures(m).empty());
    }
    { // repaint: a last word, five numbers before it; presets keep the row as it is
        float c[3] = {1, 1, 1}, br, mixed[3], op;
        bool paint = false;
        std::string text = tint_controls_format(c, 1, 1, true);
        assert(tint_controls_parse(text, restored, br, mixed, &op, &paint) && paint && op == 1 && br == 1);
        assert(tint_controls_parse(tint_controls_format(c, 1), restored, br, mixed, &op, &paint) && !paint);
        assert(!tint_controls_parse("1 1 1 paint", restored, br, mixed) && !tint_controls_parse("1 1 1 1 1 paintx", restored, br, mixed));
        PresetSnapshot snap, back;
        snap.tints.push_back("path\\to_textures\\SHVKnit=" + text);
        assert(preset_decode(preset_encode(snap), back) && back.tints == snap.tints);
    }
    { // repaint: the median texel shows the colour; opacity 0 shows the map as it was (now stored at scale 1)
        const float white[3] = {1, 1, 1}, scale[3] = {0.7f, 0.7f, 0.7f};
        uint8_t dark[3] = {8, 8, 8}, darker[3] = {2, 2, 2}, out[3];
        paint_texel(dark, white, 8, scale, 1, out);
        assert(out[0] == 255 && out[1] == 255 && out[2] == 255);
        paint_texel(darker, white, 8, scale, 1, out);
        assert(out[0] > 100 && out[0] < 255); // darker than the median: still darker, detail kept
        paint_texel(dark, white, 8, scale, 0, out);
        assert(out[0] == 6); // 8 x 0.7
        // DXT5: the alpha half stays; a uniform block at the median turns white
        uint8_t block[16] = {0x12, 0x34, 0x56, 0x78, 0x9a, 0xbc, 0xde, 0xf0};
        float c8[3] = {8, 8, 8};
        uint16_t q = to565(c8);
        block[8] = (uint8_t)q, block[9] = (uint8_t)(q >> 8), block[10] = (uint8_t)q, block[11] = (uint8_t)(q >> 8);
        float median = paint_median(block, 4, 4, false);
        refit_block_map(block + 8, false, [&](const uint8_t in[3], uint8_t o[3]) { paint_texel(in, white, median, scale, 1, o); });
        const uint8_t alpha[8] = {0x12, 0x34, 0x56, 0x78, 0x9a, 0xbc, 0xde, 0xf0};
        assert(!memcmp(block, alpha, 8));
        std::vector<uint8_t> rgbOut;
        decode_level(block + 8 - 8, 4, 4, false, rgbOut);
        assert(rgbOut[0] >= 250 && rgbOut[1] >= 250);
    }
    { // the map's own colour: a uniform dark DXT1 map at scale 0.7
        std::vector<uint8_t> file(8);
        float c8[3] = {80, 40, 20};
        uint16_t q = to565(c8);
        file[0] = file[2] = (uint8_t)q, file[1] = file[3] = (uint8_t)(q >> 8);
        TexInfo info;
        info.width = info.height = 4, info.mips = 1, info.format = 0x31545844, info.offsets = {0}, info.sizes = {8};
        info.scale[0] = info.scale[1] = info.scale[2] = 0.7f;
        float own[3];
        assert(paint_own_colour(file, info, own));
        assert(std::fabs(own[0] - 80 * 0.7f / 255) < 0.02f && std::fabs(own[2] - 20 * 0.7f / 255) < 0.02f && own[0] < 1);
    }
    float rgb[3];
    assert(tint_controls_parse("-1 9 1", restored, restoredStrength, rgb) && rgb[0] == 0 && rgb[1] == kTintMax && rgb[2] == 1); // clamped to 0..4
    assert(!tint_controls_parse("1 2", restored, restoredStrength, rgb) && !tint_controls_parse("", restored, restoredStrength, rgb));
    assert(!tint_controls_parse("1 2 3x", restored, restoredStrength, rgb) && !tint_controls_parse("nan 1 1", restored, restoredStrength, rgb));
    assert(tint_clamp(-0.5f) == 0 && tint_clamp(4.5f) == kTintMax && tint_clamp(1.5f) == 1.5f);

    // Round trip through the INI text.
    const float in[3] = {1.2345f, 0.001f, 3.999f};
    std::string text = tint_format(in);
    assert(text == "1.234 0.001 3.999" || text == "1.235 0.001 3.999");
    assert(tint_controls_parse(text, restored, restoredStrength, rgb));
    for (int i = 0; i < 3; i++)
        assert(std::fabs(rgb[i] - in[i]) < 0.0006f);
    const float one[3] = {1, 1, 1};
    assert(tint_format(one) == "1.000 1.000 1.000");

    // Applied scale: over a variant's non-1.0 scale, alpha untouched.
    const float base[4] = {0.7f, 0.7f, 0.7f, 0.5f}, tint[3] = {2, 0.5f, 1};
    float out[4];
    tint_apply(base, tint, out);
    assert(std::fabs(out[0] - 1.4f) < 1e-6f && std::fabs(out[1] - 0.35f) < 1e-6f && std::fabs(out[2] - 0.7f) < 1e-6f && out[3] == 0.5f);
    tint_apply(base, one, out);
    assert(!memcmp(out, base, sizeof out)); // identity: as loaded

    assert(tint_section("sheva", "Business") == "Tint sheva/Business");
    std::string key, value;
    assert(ini_pair("pl\\pl01\\model\\pl01_body_BM=1.000 0.500 2.000", key, value) && key == "pl\\pl01\\model\\pl01_body_BM" && value == "1.000 0.500 2.000");
    assert(ini_pair("a=", key, value) && key == "a" && value.empty());
    assert(!ini_pair("no equals", key, value) && !ini_pair("=x", key, value));

    // Names: the folder every texture shares is dropped, the last shared backslash decides.
    std::vector<std::string> paths = {"pl\\pl01\\model\\pl01_body_BM", "pl\\pl01\\model\\pl01_body_MM", "pl\\pl01\\model\\face\\pl01_face_BM"};
    assert(common_folder(paths) == strlen("pl\\pl01\\model\\"));
    std::vector<std::string> mixed = {"pl\\pl01\\model\\a", "pl\\pl02\\model\\a"};
    assert(common_folder(mixed) == strlen("pl\\")); // "pl\\pl0" is shared, but a name is cut only at a backslash
    std::vector<std::string> one_path = {"pl\\pl01\\model\\a"};
    assert(common_folder(one_path) == strlen("pl\\pl01\\model\\")); // alone: its file name
    std::vector<std::string> none = {"abc", "abd"}, empty;
    assert(common_folder(none) == 0 && common_folder(empty) == 0);
    puts("test_tints passed");
    return 0;
}
