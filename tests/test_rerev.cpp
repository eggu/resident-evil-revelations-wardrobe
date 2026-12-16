// c++ -std=c++17 tests/test_rerev.cpp -o build/test_rerev && build/test_rerev
// What RERev Wardrobe changes in RE5 Wardrobe's pure rules: Revelations' archive names (costume_slot, arc_key), its
// folders (loose_key, mod_packages.h game_root) and labels. The rules themselves are RE5 Wardrobe's and tested there.
#include <cassert>
#include <cstdio>
#include "../src/mod_packages.h"

static bool slot(const char *file, const char *character, const char *costume) {
    Slot s;
    return costume_slot(file, s) && s.character == character && s.costume == costume;
}
static bool no_slot(const char *file) {
    Slot s;
    return !costume_slot(file, s);
}

int main() {
    // A costume is one archive, pl<set><character> with hex digits, any case, any folder
    assert(slot("pl1000.arc", "chris", "1000") && slot("PL1010.ARC", "jill", "1010") && slot("x\\pl1120.arc", "parker", "1120"));
    assert(slot("pl1330.arc", "jessica", "1330") && slot("pl1240.arc", "keith", "1240") && slot("pl1250.arc", "quint", "1250"));
    assert(slot("pl1060.arc", "obrian", "1060") && slot("pl1070.arc", "raymond", "1070") && slot("pl1080.arc", "morgan", "1080"));
    assert(slot("pl1090.arc", "norman", "1090") && slot("pl10A0.arc", "rachael", "10a0") && slot("pl10b0.arc", "hunk", "10b0"));
    assert(slot("pl1400.arc", "chris", "1400") && slot("pl1420.arc", "parker", "1420"));
    Slot s;
    assert(costume_slot("pl1310.arc", s) && s.code == 1 && costume_slot("pl10b0.arc", s) && s.code == 11);
    // Not costumes: voice archives, the model-less ones (pl11a0, pl1320, pl15a0), enemies, other files
    assert(no_slot("pl1000_ENG.arc") && no_slot("pl1010_jpn.arc") && no_slot("pl11a0.arc") && no_slot("pl1320.arc") && no_slot("pl15a0.arc"));
    assert(no_slot("pl1000.tex") && no_slot("pl100.arc") && no_slot("em1000.arc") && no_slot("pl1001.arc") && no_slot("pl1350.arc"));
    for (const char *c : kRevCostumes)
        assert(costume_slot(std::string("pl") + c + ".arc", s));

    // The character select screen has archives of the same names (archive\gui\chara_sel\pl1000.arc): never redirected
    assert(arc_key("C:\\G\\nativePC\\archive\\game\\chara\\pl\\pl1000\\pl1000.arc") == "pl1000.arc");
    assert(arc_key("C:\\G\\nativePC\\archive\\gui\\chara_sel\\pl1000.arc") == "" && arc_key("pl1000.arc") == "pl1000.arc");
    assert(arc_key("nativePC/archive/gui/chara_sel/pl1310.arc") == "");
    // ... but they show the costume's model: chara_sel_key names the costume archive they follow
    assert(chara_sel_key("C:\\G\\nativePC\\archive\\gui\\chara_sel\\PL1010.arc") == "pl1010.arc" && chara_sel_key("nativePC/archive/gui/chara_sel/pl1310.arc") == "pl1310.arc");
    assert(chara_sel_key("C:\\G\\nativePC\\archive\\game\\chara\\pl\\pl1010\\pl1010.arc") == "" && chara_sel_key("chara_sel\\pl15a0.arc") == "");
    assert(chara_sel_key("C:\\G\\archive\\gui\\chara_sel\\x\\pl1010.arc") == "" && chara_sel_key("pl1010.arc") == "");

    // A variant's own select screen archive: its nearest gui\chara_sel or chara_sel folder, within the variant
    {
        const std::string root = "C:\\G\\Wardrobe";
        std::vector<std::string> c = chara_sel_files(root + "\\_mods\\Suit\\nativePC\\archive\\game\\chara\\pl\\pl1010\\pl1010.arc", root, "pl1010.arc");
        assert(c.size() == 14 && c[0] == root + "\\_mods\\Suit\\nativePC\\archive\\game\\chara\\pl\\pl1010\\gui\\chara_sel\\pl1010.arc");
        assert(std::find(c.begin(), c.end(), root + "\\_mods\\Suit\\nativePC\\archive\\gui\\chara_sel\\pl1010.arc") != c.end());
        assert(c.back() == root + "\\_mods\\Suit\\chara_sel\\pl1010.arc"); // never above the mod's folder
        c = chara_sel_files(root + "\\jill\\1010\\Red\\pl1010.arc", root, "pl1010.arc");
        assert(c.size() == 2 && c[0] == root + "\\jill\\1010\\Red\\gui\\chara_sel\\pl1010.arc" && c[1] == root + "\\jill\\1010\\Red\\chara_sel\\pl1010.arc");
        assert(chara_sel_files("D:\\Other\\pl1010.arc", root, "pl1010.arc").empty());
    }

    // Resource requests (Refresh): costume archives under chara\pl only
    assert(costume_request_key("archive\\game\\chara\\pl\\pl1010\\pl1010") == "pl1010.arc" && costume_request_key("archive/game/chara/pl/PL10A0/pl10A0") == "pl10a0.arc");
    assert(costume_request_key("archive\\gui\\chara_sel\\pl1010") == "" && costume_request_key("archive\\game\\chara\\pl\\pl1010\\pl1010_ENG") == "");
    assert(costume_request_key("archive\\game\\chara\\em\\em1000\\em1000") == "" && costume_request_key("archive\\game\\chara\\pl\\pl11a0\\pl11a0") == "");

    // Loose sound files under nativePC\sound
    assert(loose_key("C:\\Game\\nativePC\\sound\\se\\pl\\x.sngw") == "sound\\se\\pl\\x.sngw" && loose_key("C:\\Game\\nativePCNext\\sound\\x") == "");

    // A mod as Revelations mods ship: nativePC\archive\game\chara\pl\pl1010\pl1010.arc; a readme
    {
        const std::string a = "Black Jill\\nativePC\\archive\\game\\chara\\pl\\pl1010\\";
        ModPackage p = mod_package("Black Jill-12-1-1700000000", {{"Black Jill\\readme.txt", ""}, {a + "pl1010.arc", ""}});
        assert(p.refused.empty() && p.options.size() == 1);
        const ModOption &o = p.options[0];
        assert(o.root == "Black Jill" && o.variants.size() == 1 && o.variants[0].character == "jill" && o.variants[0].costume == "1010");
        assert(o.variants[0].files.size() == 1);
    }
    // The archive's own folder without the rest; two options of one costume in folders of their own
    {
        ModPackage p = mod_package("Jill Options", {{"Black\\pl1010\\pl1010.arc", ""}, {"White\\pl1010\\pl1010.arc", ""}});
        assert(p.refused.empty() && p.options.size() == 2 && p.options[0].root == "Black" && p.options[0].variants[0].costume == "1010");
    }
    // A character select screen model in the mod is left out, the costume archive taken
    {
        ModPackage p = mod_package("Sel", {{"nativePC\\archive\\gui\\chara_sel\\pl1010.arc", ""}, {"nativePC\\archive\\game\\chara\\pl\\pl1010\\pl1010.arc", ""}});
        assert(p.refused.empty() && p.options.size() == 1 && p.options[0].variants[0].files.size() == 1);
        assert(p.options[0].variants[0].files[0].find("chara_sel") == std::string::npos);
    }
    // Only voices: no costume archive
    assert(!mod_package("Voices", {{"nativePC\\archive\\game\\chara\\pl\\pl1010\\pl1010_ENG.arc", ""}}).refused.empty());

    for (const char *id : kRevCostumes) {
        assert(costume_label(id) != id);
        Costume co{id, {Variant{"original", {}, ""}}};
        assert(costume_keys(co) == std::vector<std::string>{"pl" + co.name + ".arc"});
        assert(build_redirects("root", {Character{"test", {co}}}).empty());
    }
    {
        Costume co{"1010", {Variant{"original", {}, ""}, Variant{"Blue", {"pl1010.arc"}, ""}}, 0, true};
        auto sets = shuffle_sets("root", {Character{"jill", {co}}});
        std::vector<ShuffleDraw> draws;
        std::string path;
        assert(shuffle_pick(sets, draws, "pl1010.arc", 0, path) && path.empty());
        assert(shuffle_pick(sets, draws, "pl1010.arc", 1, path) && !path.empty());
        assert(!shuffle_pick(sets, draws, "pl1110.arc", 0, path));
    }
    // Native Beach mod and transferred Diver option must coexist, with
    // their game and menu redirects pointing to the same generated pair.
    {
        const std::string root = "C:\\G\\Wardrobe";
        Costume beach{"1110", {Variant{"original", {}, ""}, Variant{"Pack", {"pl1110.arc"}, ""}}};
        Variant copy{"Pack (1010)", {"pl1110.arc"}, ""};
        copy.mod = "_cache\\jill\\12345";
        assert(add_mod_variant(beach, copy) == "Pack (1010)");
        beach.selected = pick_variant(beach, "Pack (1010)");
        assert(beach.selected == 2);
        auto redirects = build_redirects(root, {Character{"jill", {beach}}});
        auto file = find_redirect(redirects,"pl1110.arc");
        assert(file && *file == root+"\\_cache\\jill\\12345\\pl1110.arc");
        assert(!find_redirect(redirects,"pl1010.arc"));
        auto gui = chara_sel_files(*file, root, "pl1110.arc");
        assert(gui.size()==2 && gui.back()==root+"\\_cache\\jill\\12345\\chara_sel\\pl1110.arc");
    }
    // Labels
    assert(character_label("jill") == "Jill" && character_label("obrian") == "O'Brian" && character_label("hunk") == "HUNK");
    assert(costume_label("1010") == "Diver" && costume_label("1110") == "Beach" && costume_label("1310") == "Pirate");
    assert(costume_label("original") == "original");
    assert(load_label("jill\\1310\\Red\\pl1310.arc") == "Jill (Pirate): Red");
    puts("rerev: ok");
}
