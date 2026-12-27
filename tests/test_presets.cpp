// c++ -std=c++17 tests/test_presets.cpp -o build/test_presets && build/test_presets
#include <cassert>
#include <cstdio>
#include <set>
#include "../src/names.h"
#include "../src/presets.h"
using Lines = std::vector<std::string>;
static void test_random() {
    const Lines list = {"a", "b", "c"};
    bool seen[3] = {};
    for (unsigned d = 0; d < 30; d++) {
        const std::string pick = preset_random(list, "b", d);
        assert(pick != "b");
        seen[pick == "a" ? 0 : 2] = true;
    }
    assert(seen[0] && seen[2]);
    assert(preset_random({"only"}, "only", 7) == "only" && preset_random({}, "x", 1).empty() && !preset_random(list, "", 5).empty());
}
static void test_rows_and_sharing() {
    PresetSnapshot s;
    const Lines lines = {"Format=2", "Mod=Red [v2]", "Shape=120,95,110", "Part.shoes=on 20,20,22 40", "Tint.pawn\\hair=1 0 0 2 0.5", "Suit.top=on 1,2,3"};
    assert(preset_decode(lines, s) && s.mod == "Red [v2]" && s.shape == "120,95,110" && s.parts[0] == "shoes=on 20,20,22 40" && s.suit[0] == "top=on 1,2,3");
    assert(preset_encode(s) == lines);
    assert(preset_decode({"Format=2", "Tint.a=1 1 1 1 1 paint"}, s) && s.tints.size() == 1); // a repainted texture
    for (const char *bad : {"Mod=", "Shape=900,1,1", "Shape=", "Part.hair=invalid", "Tint.hair=nan 1 1", "Part.=on 1,2,3", "nonsense"})
        assert(!preset_decode({"Format=2", bad}, s));
    assert(!preset_decode({"Format=1"}, s) && !preset_decode({"Mod=x"}, s));
    preset_decode(lines, s);
    const SharedPreset shared{"jill/1010", "Black silk", s};
    SharedPreset back;
    const std::string text = preset_share_encode(shared);
    assert(preset_share_decode(text, back) && back.costume == shared.costume && back.name == shared.name && preset_encode(back.look) == lines);
    assert(!preset_share_decode(text + "[another preset]\n", back) && !preset_share_decode(text + "Suit.[bad]=on 20,20,22 40\n", back));
    assert(!preset_share_decode(std::string(kPresetShareLimit + 1, 'x'), back));
    assert(preset_name_valid("Navy") && !preset_name_valid("") && !preset_name_valid(" x") && !preset_name_valid(kPresetShuffle) && !preset_name_valid("a=b"));
}
static void test_same() { // what a preset does not speak of does not count
    PresetSnapshot now, saved;
    assert(preset_decode({"Format=2", "Mod=a", "Shape=120,95,110"}, now) && preset_decode({"Format=2"}, saved));
    assert(preset_same(now, saved) && !preset_same(saved, now));
    saved.mod = "b";
    assert(!preset_same(now, saved));
}
static void test_other_costumes() {
    PresetSnapshot s;
    assert(preset_decode({"Format=2", "Mod=Red", "Part.vest=on 1,2,3", "Tint.model\\chara\\pl\\pl1010\\pl1010_hair00_BM=1 1 1 1"}, s));
    auto on = [](const std::set<std::string> &mods) { return [mods](const std::string &m) { return mods.count(m) != 0; }; };
    const std::string diver = costume_label("1010"), beach = costume_label("1110");
    // a Diver mod on Beach goes by its transfer's name, its textures by Beach's; Diver's own parts stay behind
    const auto there = preset_worn_on(s, "1010", "1110", diver, beach, on({"Red (Diver)"}));
    assert(there && there->mod == "Red (Diver)" && there->parts.empty() && there->tints[0] == "model\\chara\\pl\\pl1110\\pl1110_hair00_BM=1 1 1 1");
    const auto back = preset_worn_on(*there, "1110", "1010", beach, diver, on({"Red"})); // and back
    assert(back && back->mod == "Red" && back->tints == s.tints);
    const auto own = preset_worn_on(s, "1010", "1110", diver, beach, on({"Red", "Red (Diver)"})); // the mod's own version for Beach
    assert(own && own->mod == "Red");
    assert(!preset_worn_on(s, "1010", "1110", diver, beach, on({"Blue"})));
    for (const char *none : {"original", "(shuffle)"}) {
        s.mod = none;
        assert(!preset_worn_on(s, "1010", "1110", diver, beach, [](const std::string &) { return true; }));
    }
    assert(preset_body("1400") == "1000" && preset_body("1310") == "1310");
}
int main() {
    for (const char *name : {"설산 100%", "plain", "%41", "a%"})
        assert(preset_name_of(preset_ini_name(name)) == name);
    assert(preset_ini_name("한 a%") == "%ED%95%9C a%25" && !preset_name_valid("abc "));
    test_random();
    test_rows_and_sharing();
    test_same();
    test_other_costumes();
    assert(preset_drawn_line("jill/1010", "red", "shuffle", kPresetShuffle) == "Preset drawn jill/1010: red (shuffle)");
    assert(preset_mod_id("Original").empty() && preset_mod_id("Red").size() == 8 && preset_mod_id("Red") == preset_mod_id("red") && preset_mod_id("Red") != preset_mod_id("Blue"));
    puts("test_presets passed");
}
