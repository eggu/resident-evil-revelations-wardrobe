// stocking_skin.h: the normal map's TEX header made in code, the skin files' fallback against the game's textures, and
// [Data] From.
#include <cassert>
#include <chrono>
#include <filesystem>
#include <iostream>
#include "../src/stockings_gen.h"
#include "../src/stocking_model.h"
namespace fs = std::filesystem;
static void packed(const fs::path &p, const std::vector<uint8_t> &data, int w = 0, int h = 0) {
    std::vector<uint8_t> b;
    uint32_t head[3] = {(uint32_t)data.size(), (uint32_t)w, (uint32_t)h};
    const uint8_t *raw = (uint8_t *)head;
    b.insert(b.end(), raw, raw + (w ? 12 : 4));
    auto z = stocking_model::pack(data);
    b.insert(b.end(), z.begin(), z.end());
    assert(stocking_gen::write_all(p.string(), b));
}
static std::vector<uint8_t> normal(int w, int h, uint8_t x, uint8_t y) {
    auto b = stocking_skin::blank_normal(w, h);
    TexInfo t;
    assert(tex_parse(b.data(), b.size(), t));
    uint8_t xs[16], ys[16], block[16];
    memset(xs, x, 16), memset(ys, y, 16), nm_encode_block(xs, ys, block);
    for (size_t i = 0; i < t.sizes[0]; i += 16)
        memcpy(b.data() + t.offsets[0] + i, block, 16);
    return b;
}
static std::vector<uint8_t> colour(int w, int h, uint8_t r, uint8_t g, uint8_t b, float scale) {
    std::vector<uint8_t> rgb((size_t)w * h * 3);
    for (size_t i = 0; i < rgb.size(); i += 3)
        rgb[i] = r, rgb[i + 1] = g, rgb[i + 2] = b;
    std::vector<uint8_t> blocks;
    dxt1_rows(rgb.data(), w, h / 4, blocks);
    const float scales[4] = {scale, scale, scale, 1};
    return tex_dxt1(w, h, 0x22, scales, blocks, half_size(rgb, w, h));
}
static void first_normal(const std::vector<uint8_t> &tex, uint8_t &x, uint8_t &y) {
    TexInfo t;
    assert(tex_parse(tex.data(), tex.size(), t));
    uint8_t xs[16], ys[16];
    nm_decode_block(tex.data() + t.offsets[0], xs, ys);
    x = xs[5], y = ys[5];
}
int main() {
    { // Recolour only the skin label, with the mask's feather and the part's opacity.
        stocking_skin::Image skin{{90, 60, 45, 90, 60, 45, 90, 60, 45}, 3, 1};
        const auto mask = std::make_shared<LabelMask>(LabelMask{{1, 2, 1}, {255, 255, 128}, 3, 1});
        assert(stocking_skin::paint(skin, 1, {{mask, 1, {0.2f, 0.4f, 0.8f}, 0.5f}}));
        assert(skin.rgb[2] > skin.rgb[8] && skin.rgb[8] > 45);
        assert(skin.rgb[3] == 90 && skin.rgb[4] == 60 && skin.rgb[5] == 45);
        assert(!stocking_skin::paint(skin, 1, {{nullptr, 1, {}, 1}}));
    }
    // the header nm_skin.z had (tools/stocking_data.py from the game's normal map), at 2048x4096: 13 levels, every byte
    const uint8_t want[0x28] = {'T', 'E', 'X', 0, 0x70, 0, 0x32, 0, 13, 1, 0, 0, 0, 8, 0, 16, 0, 0, 0, 0, 'D', 'X', 'T', '5',
                                0, 0, 0x80, 0x3f, 0, 0, 0x80, 0x3f, 0, 0, 0x80, 0x3f, 0, 0, 0x80, 0x3f};
    auto big = stocking_skin::blank_normal(2048, 4096);
    assert(big.size() == 11184940 && !memcmp(big.data(), want, 0x28));
    const uint32_t offsets[13] = {92, 8388700, 10485852, 11010140, 11141212, 11173980, 11182172, 11184220, 11184732, 11184860, 11184892, 11184908, 11184924};
    assert(!memcmp(big.data() + 0x28, offsets, sizeof offsets));
    auto like = stocking_skin::blank_normal(1024, 512, &big); // another size: the header's own fields from `like`
    TexInfo t;
    assert(tex_parse(like.data(), like.size(), t) && t.width == 1024 && t.height == 512 && t.mips == 11 && like.size() == 699172);

    assert(stocking_skin::fits(colour(8, 16, 1, 2, 3, 1), 16, 32, false) && stocking_skin::fits(colour(32, 64, 1, 2, 3, 1), 16, 32, false));
    assert(!stocking_skin::fits(colour(16, 16, 1, 2, 3, 1), 16, 32, false)); // another layout
    assert(!stocking_skin::fits(colour(8, 16, 1, 2, 3, 1), 16, 32, true));   // a normal map is DXT5
    assert(!stocking_skin::fits({1, 2, 3}, 16, 32, false));

    fs::path root = fs::temp_directory_path() / ("wardrobe-skin-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(root / "figure/body");
    fs::create_directories(root / "patterns/test");
    // [Data] From: relative to the folder; none, or an absolute one, is the folder itself
    std::string figure = (root / "figure").string();
    assert(stocking_skin::data_folder(figure) == figure);
    assert(stocking_gen::write_all(figure + "/stockings.ini", std::vector<uint8_t>({'[', 'D', 'a', 't', 'a', ']', '\n', 'F', 'r', 'o', 'm', '=', '.', '.', '\n'})));
    assert(stocking_skin::data_folder(figure) == figure + "/..");
    assert(fs::equivalent(stocking_skin::data_folder(figure), root));
    std::string abs = "[Data]\nFrom=/elsewhere\n";
    assert(stocking_gen::write_all(figure + "/body/stockings.ini", std::vector<uint8_t>(abs.begin(), abs.end())));
    assert(stocking_skin::data_folder(figure + "/body") == figure + "/body");

    // the game's textures (no skin files): the original's alone, a variant's over it, a hand with a diffuse map alone
    std::string folder = root.string();
    const int W = 16, H = 32;
    std::vector<uint8_t> original[3] = {colour(8, 16, 80, 120, 160, 0.5f), colour(4, 8, 32, 64, 96, 1), normal(8, 16, 100, 150)}, none[3];
    stocking_skin::Skin s;
    assert(!stocking_skin::has_files(folder));
    assert(stocking_skin::load(folder, original, none, 0.5f, W, H, s) && !s.files && !s.relative && s.data.rgb.empty() && s.reference.empty());
    assert(s.skin.width == 8 && std::abs(s.skin.rgb[0] - 80) < 9 && s.spec.width == 4 && std::abs(s.spec.rgb[2] - 96) < 9);
    uint8_t x, y;
    assert(tex_parse(s.normal.data(), s.normal.size(), t) && t.width == W && t.height == H && s.normal.size() == stocking_skin::blank_normal(W, H).size());
    first_normal(s.normal, x, y);
    assert(std::abs(x - 100) < 4 && std::abs(y - 150) < 6);
    std::vector<uint8_t> variant[3] = {colour(16, 32, 200, 10, 10, 1), colour(16, 32, 1, 1, 1, 1), normal(16, 32, 180, 60)};
    assert(stocking_skin::load(folder, variant, original, 0.5f, W, H, s) && s.relative && s.data.width == 8 && s.skin.width == 16);
    first_normal(s.reference, x, y);
    assert(std::abs(x - 100) < 4);
    first_normal(s.normal, x, y);
    assert(std::abs(x - 180) < 4 && std::abs(y - 60) < 6);
    std::vector<uint8_t> wide[3] = {colour(16, 16, 200, 10, 10, 1), colour(16, 16, 1, 1, 1, 1), normal(16, 16, 180, 60)};
    assert(stocking_skin::load(folder, wide, original, 0.5f, W, H, s) && s.relative); // a variant's own: any proportions
    std::vector<uint8_t> hand[3] = {colour(8, 16, 90, 90, 90, 1), {}, {}};
    assert(stocking_skin::load(folder, none, hand, 1, W, H, s) && !s.relative && s.spec.width == 4 && s.spec.rgb[0] == 0);
    first_normal(s.normal, x, y);
    assert(std::abs(x - 128) < 3 && std::abs(y - 128) < 5);
    std::vector<uint8_t> other[3] = {colour(16, 16, 1, 2, 3, 1), {}, {}}; // a replaced archive of another layout
    assert(!stocking_skin::load(folder, none, other, 1, W, H, s));
    assert(!stocking_skin::load(folder, none, none, 1, W, H, s));

    // the folder's skin files win (packs, kit data, older installs): the game's textures do not replace them
    packed(root / "skin_bm.z", std::vector<uint8_t>(4 * 4 * 3, 7), 4, 4);
    packed(root / "skin_mm.z", std::vector<uint8_t>(2 * 2 * 3, 9), 2, 2);
    assert(!stocking_skin::has_files(folder));
    packed(root / "nm_skin.z", normal(W, H, 128, 128));
    assert(stocking_skin::has_files(folder));
    assert(stocking_skin::load(folder, none, original, 0.5f, W, H, s) && s.files && s.skin.width == 4 && s.skin.rgb[0] == 7 && s.spec.rgb[0] == 9);

    // the generator on the game's textures alone
    fs::remove(root / "skin_bm.z"), fs::remove(root / "skin_mm.z"), fs::remove(root / "nm_skin.z");
    fs::create_directory(root / "out");
    auto ref = normal(W, H, 128, 128);
    packed(root / "patterns/test/cover.z", std::vector<uint8_t>(W * H, 0));
    packed(root / "patterns/test/shade.z", std::vector<uint8_t>(W * H, 255));
    packed(root / "patterns/test/gloss.z", std::vector<uint8_t>(W * H / 4, 0));
    packed(root / "patterns/test/nm.z", ref);
    StockingJob j;
    j.folder = folder, j.out = (root / "out").string(), j.material = "test", j.width = W, j.height = H, j.diffuseScale = 0.5f;
    for (int i = 0; i < 3; i++)
        j.source[i] = original[i];
    assert(generate_stocking(j, [](int) {}));
    std::vector<uint8_t> b, rgb;
    assert(stocking_gen::read_all(j.out + "/bm.tex", b) && tex_parse(b.data(), b.size(), t));
    decode_level(b.data() + t.offsets[0], t.width, t.height, true, rgb);
    assert(std::abs(rgb[0] - 80) < 9 && std::abs(rgb[2] - 160) < 9); // the cover is 0: the skin, at the data's scale
    assert(stocking_gen::read_all(j.out + "/nm.tex", b) && b.size() == ref.size());
    first_normal(b, x, y); // the fabric's normals, made on the skin's (nothing moved: the skin is the data's own)
    assert(std::abs(x - 128) < 4 && std::abs(y - 128) < 6);
    j.source[0] = colour(16, 16, 1, 2, 3, 1); // misfit: no maps rather than garbage
    assert(!generate_stocking(j, [](int) {}));
    fs::remove_all(root);
    std::cout << "stocking skin: ok\n";
}
