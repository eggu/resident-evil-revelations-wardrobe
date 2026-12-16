// c++ -std=c++17 tests/test_stockings.cpp -o build/test_stockings && build/test_stockings
#include <cassert>
#include <cstdio>
#include "../src/arc.h"
#include "../src/stockings.h"

int main() {
    {   // stockings on/off: only Business putting them on selects the costume again (a shown figure reloads)
        assert(stockings_toggle_reselects("sheva", "Business", true, false));
        assert(!stockings_toggle_reselects("sheva", "Business", false, false));
        assert(!stockings_toggle_reselects("sheva", "Business", true, true)); // the figure viewer: its archive has the lighting
        assert(!stockings_toggle_reselects("sheva", "Tribal", true, false) && !stockings_toggle_reselects("sheva", "Clubbin", false, false));
    }
    {   // hues: red, green, blue at a third of a turn apart, and whole turns wrap
        float c[3];
        hue_colour(0, c), assert(c[0] == 1 && c[1] == 0 && c[2] == 0);
        hue_colour(1.0f / 3, c), assert(c[0] == 0 && c[1] == 1 && c[2] == 0);
        hue_colour(2 + 2.0f / 3, c), assert(c[0] == 0 && c[1] == 0 && c[2] == 1);
    }
    for (size_t count=2;count<12;count++) for(size_t current=0;current<count;current++)
        for(unsigned draw=0;draw<100;draw++) {
            size_t next=stocking_shuffle_index(count,current,draw);
            assert(next<count && next!=current);
        }
    assert(stocking_shuffle_index(1,0,32)==0 && stocking_shuffle_index(3,3,5)==2);
    {   // Excella's figure reload: the NPC body goes and comes back while the reload is pending -> no flip, so no new reload
        bool mode = true;
        int flips = 0;
        const bool shownDuringReload[] = {true, false, false, false, true, true}; // freed, loading, loaded
        for (bool shown : shownDuringReload) {
            bool next = excella_npc_source(mode, shown, true, true);
            flips += next != mode, mode = next;
        }
        assert(flips == 0 && mode);
        assert(!excella_npc_source(true, false, false, true));  // no reload: the figure was left, the playable source again
        assert(excella_npc_source(false, true, false, true));   // a figure or cutscene shows her NPC body
        assert(!excella_npc_source(true, false, true, false));  // a request stuck after the viewer closed holds nothing
        assert(!excella_npc_source(false, true, true, true));   // held the other way too
    }
    {
        StockingSpec look, back;
        look.material = "sheer", look.cut = "thigh high wide lace", look.motif[0] = 8, look.denier = 15, look.gloss = 1.25f;
        assert(stocking_spec_format(look) == "sheer||thigh high wide lace|20,20,22|8,20,22|15|1.25");
        assert(stocking_spec_parse(stocking_spec_format(look), back) && stocking_spec_format(back) == stocking_spec_format(look));
        assert(stocking_spec_parse("|fishnet||1,2,3|4,5,6|40|0", back) && back.material.empty() && back.pattern == "fishnet" && back.motif[2] == 6);
        for (const char *bad : {"", "||x|1,2,3|1,2,3|40|1", "a|b|c|1,2,3|1,2,3|40", "a|b|c|1,2,3|1,2,3|40|1|x", "a|||256,0,0|0,0,0|40|1",
                                "a|||1,2|0,0,0|40|1", "a|||1,2,3|0,0,0|4|1", "a|||1,2,3|0,0,0|40|9", "a|||1,2,3|0,0,0|40x|1", "a|||1,2,3|0,0,0|nan|1"})
            assert(!stocking_spec_parse(bad, back));
        look.footless = true;
        assert(stocking_spec_format(look) == "sheer||thigh high wide lace|20,20,22|8,20,22|15|1.25|footless");
        assert(stocking_spec_parse(stocking_spec_format(look), back) && back.footless && stocking_spec_format(back) == stocking_spec_format(look));
        assert(stocking_spec_parse("a|||1,2,3|1,2,3|40|1", back) && !back.footless); // seven fields: with the foot, as before
        assert(!stocking_spec_parse("a|||1,2,3|1,2,3|40|1|feet", back) && !stocking_spec_parse("a|||1,2,3|1,2,3|40|1|footless|x", back));
        // the pattern's size and angle: written only when not 1 and 0, in any order after the gloss, each once
        look.footless = false, look.scale = 1.5f, look.angle = -30;
        assert(stocking_spec_format(look) == "sheer||thigh high wide lace|20,20,22|8,20,22|15|1.25|s=1.5|a=-30");
        assert(stocking_spec_parse(stocking_spec_format(look), back) && back.scale == 1.5f && back.angle == -30 && !back.footless);
        assert(stocking_spec_parse("a|||1,2,3|1,2,3|40|1|a=90|footless", back) && back.angle == 90 && back.scale == 1 && back.footless);
        assert(stocking_spec_parse("a|||1,2,3|1,2,3|40|1|ring|footless", back) && back.footless && stocking_spec_format(back) == "a|||1,2,3|1,2,3|40|1|footless");
        // pattern strength: written only when not 1, read in any order, 0..2
        StockingSpec strong;
        strong.pattern = "lace", strong.strength = 1.5f, strong.angle = 10;
        assert(stocking_spec_parse(stocking_spec_format(strong), back) && back.strength == 1.5f && back.angle == 10);
        assert(stocking_spec_format(strong).find("|p=1.5") != std::string::npos);
        assert(stocking_spec_parse("|lace||1,2,3|1,2,3|40|1|p=0|footless", back) && back.strength == 0 && back.footless);
        assert(!stocking_spec_parse("|lace||1,2,3|1,2,3|40|1|p=2.5", back) && !stocking_spec_parse("|lace||1,2,3|1,2,3|40|1|p=1|p=1", back));
        assert(stocking_spec_format(StockingSpec{}).find("p=") == std::string::npos);
        // a body stocking: b=1 sleeveless, b=2 with sleeves, written only when on
        StockingSpec bodied;
        bodied.material = "sheer", bodied.body = 2;
        assert(stocking_spec_format(bodied).find("|b=2") != std::string::npos);
        assert(stocking_spec_parse(stocking_spec_format(bodied), back) && back.body == 2);
        assert(stocking_spec_parse("a|||1,2,3|1,2,3|40|1|b=1|footless", back) && back.body == 1 && back.footless);
        assert(!stocking_spec_parse("a|||1,2,3|1,2,3|40|1|b=3", back) && !stocking_spec_parse("a|||1,2,3|1,2,3|40|1|b=1|b=2", back));
        assert(stocking_spec_format(StockingSpec{}).find("b=") == std::string::npos);
        // the sleeves' end (L=: sleeveless, units past the armhole; with sleeves, a share of the arm) and the body's
        // hems (H=height,density), written when not the defaults
        StockingSpec cut = bodied;
        assert(stocking_spec_format(cut).find("L=") == std::string::npos && stocking_spec_format(cut).find("H=") == std::string::npos);
        cut.sleeveLength = 0.5f, cut.hemSize = 0.8f, cut.hemDensity = 1;
        assert(stocking_spec_format(cut).find("|L=0.5|H=0.8,1") != std::string::npos);
        assert(stocking_spec_parse(stocking_spec_format(cut), back) && back.sleeveLength == 0.5f && back.hemSize == 0.8f && back.hemDensity == 1);
        assert(stocking_spec_parse("a|||1,2,3|1,2,3|40|1|b=1|L=2.5", back) && back.armhole == 2.5f && back.sleeveLength == 1);
        assert(!stocking_spec_parse("a|||1,2,3|1,2,3|40|1|b=1|L=9", back) && !stocking_spec_parse("a|||1,2,3|1,2,3|40|1|b=2|L=0", back));
        assert(!stocking_spec_parse("a|||1,2,3|1,2,3|40|1|L=0.5", back) && !stocking_spec_parse("a|||1,2,3|1,2,3|40|1|b=2|H=0.4", back));
        assert(stocking_spec_parse("a|||1,2,3|1,2,3|40|1|b=2", back) && back.hemSize == 0.4f && back.hemDensity == 0.5f && !back.hands);
        // the hands covered too ("|hands"): with any body; sleeves to the wrists join them, shorter ones or none leave
        // a glove with a hem at the wrist (stocking_whole_sleeves)
        StockingSpec gloved = bodied;
        gloved.hands = true;
        assert(stocking_spec_format(gloved).find("|hands") != std::string::npos && stocking_whole_sleeves(gloved));
        assert(stocking_spec_parse(stocking_spec_format(gloved), back) && back.hands && back.body == 2 && back.sleeveLength == 1);
        assert(stocking_spec_parse("a|||1,2,3|1,2,3|40|1|hands|b=2|H=0.8,1", back) && back.hands && back.hemSize == 0.8f); // any order
        gloved.hemSize = 0.8f, gloved.hemDensity = 1; // H= is followed by |hands, not overwritten by it
        assert(stocking_spec_format(gloved).find("|H=0.8,1|hands") != std::string::npos);
        assert(stocking_spec_parse(stocking_spec_format(gloved), back) && back.hands && back.hemSize == 0.8f);
        StockingSpec shortSleeves = gloved, sleeveless = gloved, bare = gloved;
        shortSleeves.sleeveLength = 0.5f, sleeveless.body = 1, sleeveless.armhole = 2, bare.body = 0;
        for (const StockingSpec *s : {&shortSleeves, &sleeveless}) { // gloves: written and read back with the sleeves
            assert(stocking_spec_format(*s).find("|hands") != std::string::npos && !stocking_whole_sleeves(*s));
            assert(stocking_spec_parse(stocking_spec_format(*s), back) && back.hands && stocking_spec_format(back) == stocking_spec_format(*s));
        }
        assert(stocking_spec_format(bare).find("hands") == std::string::npos && stocking_spec_parse(stocking_spec_format(bare), back) && !back.hands);
        assert(stocking_spec_parse("a|||1,2,3|1,2,3|40|1|b=1|hands", back) && back.hands && back.body == 1);
        assert(stocking_spec_parse("a|||1,2,3|1,2,3|40|1|b=2|L=0.5|hands", back) && back.hands && back.sleeveLength == 0.5f);
        assert(stocking_spec_parse("a|||1,2,3|1,2,3|40|1|hands|L=-0.5|b=1", back) && back.hands && back.armhole == -0.5f); // any order
        assert(!stocking_spec_parse("a|||1,2,3|1,2,3|40|1|hands", back) && !stocking_spec_parse("a|||1,2,3|1,2,3|40|1|b=2|hands|hands", back));
        StockingSpec legs; // no body: no sleeves, nothing to hold the hands' coverage
        assert(!stocking_whole_sleeves(legs));
        StockingSpec longest; // every field written: the tail holds them all
        longest.material = "sheer", longest.footless = true, longest.scale = 0.333333f, longest.angle = -89.9999f, longest.strength = 0.333333f;
        longest.partColours = true, longest.cut = "garter", longest.denier = 119.999f, longest.gloss = 2.99999f, longest.body = 2;
        longest.hemSize = 0.333333f, longest.hemDensity = 0.333333f, longest.hands = true;
        for (auto &part : longest.parts)
            part[0] = part[1] = part[2] = 255;
        assert(stocking_spec_parse(stocking_spec_format(longest), back) && back.hands && back.footless && back.partColours && back.hemDensity == 0.333333f);
        // the body's own look: B=material;pattern;colour;motif;denier;gloss;scale;angle;strength, only with b=
        StockingSpec own = bodied;
        own.bodyLook.own = true, own.bodyLook.pattern = "fishnet", own.bodyLook.colour[0] = 200, own.bodyLook.motif[2] = 90;
        own.bodyLook.denier = 15, own.bodyLook.gloss = 1.5f, own.bodyLook.scale = 2, own.bodyLook.angle = -30, own.bodyLook.strength = 0.5f;
        assert(stocking_spec_format(own).find("|B=;fishnet;200,20,22;20,20,90;15;1.5;2;-30;0.5") != std::string::npos);
        assert(stocking_spec_parse(stocking_spec_format(own), back) && back.bodyLook.own && back.bodyLook.material.empty() &&
               back.bodyLook.pattern == "fishnet" && back.bodyLook.colour[0] == 200 && back.bodyLook.motif[2] == 90 && back.bodyLook.denier == 15 &&
               back.bodyLook.gloss == 1.5f && back.bodyLook.scale == 2 && back.bodyLook.angle == -30 && back.bodyLook.strength == 0.5f);
        assert(stocking_spec_parse(stocking_spec_format(bodied), back) && !back.bodyLook.own);
        StockingSpec legsOnly = own;
        legsOnly.body = 0; // no body: its look is not written
        assert(stocking_spec_format(legsOnly).find("B=") == std::string::npos);
        assert(!stocking_spec_parse("a|||1,2,3|1,2,3|40|1|B=a;;1,2,3;1,2,3;40;1;1;0;1", back));           // B= without b=
        assert(!stocking_spec_parse("a|||1,2,3|1,2,3|40|1|b=1|B=;;1,2,3;1,2,3;40;1;1;0;1", back));        // no base, no pattern
        assert(!stocking_spec_parse("a|||1,2,3|1,2,3|40|1|b=1|B=a;;1,2,3;1,2,3;400;1;1;0;1", back));      // denier out of range
        assert(!stocking_spec_parse("a|||1,2,3|1,2,3|40|1|b=1|B=a;;1,2,3;1,2,3;40;1;1;0", back));         // a field short
        assert(stocking_spec_parse("a|||1,2,3|1,2,3|40|1|b=1|B=a;;1,2,3;1,2,3;40;1;1;0;1", back) && back.bodyLook.material == "a");
        // the cut's parts in colours of their own: band; straps; pieces
        StockingSpec parted;
        parted.material = "sheer", parted.cut = "garter", parted.partColours = true;
        parted.parts[1][0] = 200, parted.parts[2][2] = 150;
        assert(stocking_spec_format(parted).find("|t=20,20,22;200,20,22;20,20,150") != std::string::npos);
        assert(stocking_spec_parse(stocking_spec_format(parted), back) && back.partColours && back.parts[1][0] == 200 && back.parts[2][2] == 150);
        assert(!stocking_spec_parse("a|||1,2,3|1,2,3|40|1|t=1,2,3;4,5,6", back) && !stocking_spec_parse("a|||1,2,3|1,2,3|40|1|t=1,2,3;4,5,6;7,8,300", back));
        assert(!stocking_spec_parse("a|||1,2,3|1,2,3|40|1|ring|ring", back)); // the old garter ring: read, dropped
        assert(!stocking_spec_parse("a|||1,2,3|1,2,3|40|1|s=9", back) && !stocking_spec_parse("a|||1,2,3|1,2,3|40|1|a=91", back) &&
               !stocking_spec_parse("a|||1,2,3|1,2,3|40|1|s=2|s=2", back) && !stocking_spec_parse("a|||1,2,3|1,2,3|40|1|s=", back));
        assert(stocking_spec_folder("v19-0123abcd", "a") == stocking_spec_folder("v19-0123abcd", "a"));
        assert(stocking_spec_folder("v19-0123abcd", "a") != stocking_spec_folder("v19-0123abcd", "b"));
        assert(stocking_spec_folder("v19-0123abcd", "a").size() == 21);
        // the cut's own numbers: written in key order after the rest, only with a cut, each key known and in its range
        const char *plain = "sheer||crotchless|20,20,22|8,20,22|15|1.25|footless|s=1.5";
        assert(stocking_spec_parse(plain, back) && back.cutValues.empty() && stocking_spec_format(back) == plain); // old specs: as before
        back.cutValues = {{"CrotchHem", 1}, {"Crotch", 3.5f}};
        assert(stocking_spec_format(back) == std::string(plain) + "|c=Crotch:3.5,CrotchHem:1");
        assert(stocking_spec_parse("sheer||crotchless|20,20,22|8,20,22|15|1.25|c=CrotchHem:1,Crotch:3.5|s=1.5|footless", look) &&
               look.cutValues == back.cutValues && stocking_spec_format(look) == stocking_spec_format(back));
        assert(stocking_spec_parse("a||garter lace|1,2,3|1,2,3|40|1|c=BandAt:-30,PantyRibs:200", back) && back.cutValues["BandAt"] == -30);
        for (const char *bad : {"c=", "c=Crotch", "c=Crotch:", "c=Crotch:3,", "c=Crotch:3,Crotch:4", "c=Crotch:16", "c=Crotch:0.5",
                                "c=BandAt:-31", "c=BandAt:21", "c=Band:1", "c=Crotch:3x", "c=Crotch:nan", "c=Crotch:3|c=CrotchHem:1"})
            assert(!stocking_spec_parse(std::string("a||crotchless|1,2,3|1,2,3|40|1|") + bad, back));
        assert(!stocking_spec_parse("a|||1,2,3|1,2,3|40|1|c=Crotch:3", back)); // no cut: nothing to change
        for (const CutNumber &n : kCutNumbers) // every number's range holds its library value or make_cut's default
            assert(cut_number(n.key) == &n && n.low < n.high);
        assert(!cut_number("Band") && !cut_number(""));
    }

    assert(denier_opacity(0) == 0 && denier_opacity(-5) == 0);
    assert(std::fabs(denier_opacity(20) - 0.36f) < 0.01f && std::fabs(denier_opacity(40) - 0.59f) < 0.01f && denier_opacity(80) > 0.8f);

    uint8_t t[256];
    opacity_table(40, 1, t);
    assert(t[0] == 0 && std::abs(t[255] - 150) <= 1); // a hole stays open; one layer is the denier's opacity
    for (int i = 1; i < 256; i++)
        assert(t[i] >= t[i - 1]);
    opacity_table(40, 8, t); // a thread or motif eight layers dense is opaque, the ground fabric (255 / 8) is one layer
    assert(t[255] >= 254 && std::abs(t[32] - 150) <= 2);

    // A fabric alone: open where its density map has holes, the shaded fabric colour where it is opaque.
    const uint8_t skinPixels[] = {200, 100, 50, 200, 100, 50, 200, 100, 50, 200, 100, 50};
    Rgb skin{skinPixels, 2, 2};
    const uint8_t cover[4] = {0, 255, 0, 255}, shade[4] = {255, 255, 255, 128}, full[4] = {255, 255, 255, 255};
    Look look{{10, 20, 30}, {200, 0, 0}, {}, {}};
    uint8_t row[12];
    look_tables(1000, 1, 1, false, look);
    diffuse_row(skin, cover, shade, nullptr, nullptr, look, Cut(), 0, 4, 4, row);
    assert(row[0] == 200 && row[1] == 100 && row[2] == 50);                  // hole: skin
    assert(row[3] == 10 && row[4] == 20 && row[5] == 30);                    // opaque: fabric colour
    assert(row[9] == 5 && row[10] == 10 && row[11] == 15);                   // opaque and shaded
    // A pattern alone lies on bare skin, in the motif colour.
    diffuse_row(skin, nullptr, nullptr, cover, full, look, Cut(), 0, 4, 4, row);
    assert(row[0] == 200 && row[2] == 50 && row[3] == 200 && row[4] == 0 && row[5] == 0);
    // A pattern over a sheer fabric: the fabric between the motifs, the motif opaque over it.
    {   // a fully opaque trim takes its part's colour: band, strap (share 255) or the motif when parts have none of their own
        Look look{{10, 20, 30}, {200, 0, 0}, {}, {}};
        look_tables(40, 1, 1, false, look);
        uint8_t solid[1] = {255}, strap[1] = {255}, none[1] = {0};
        Cut cut;
        cut.solid = solid, cut.strap = strap, cut.piece = none;
        float c[3];
        texel_look(look, Texel{}, cut, 0, c), assert(c[0] == 200 && c[1] == 0);
        look.partColours = true, look.parts[0][1] = 90, look.parts[1][2] = 70;
        texel_look(look, Texel{}, cut, 0, c), assert(c[0] == 0 && c[1] == 0 && c[2] == 70);
        cut.strap = none;
        texel_look(look, Texel{}, cut, 0, c), assert(c[1] == 90 && c[2] == 0);
        // a fabric-coloured band (ribbon band) is in the hem map: the fabric's colour, the band's with part colours
        Cut ribbon;
        uint8_t hemOn[1] = {255}, bandShare[1] = {255};
        ribbon.hem = hemOn, ribbon.fabricBand = bandShare;
        look.partColours = false;
        texel_look(look, Texel{}, ribbon, 0, c), assert(c[0] == 10 && c[1] == 20 && c[2] == 30);
        look.partColours = true;
        texel_look(look, Texel{}, ribbon, 0, c), assert(c[0] == 0 && c[1] == 90 && c[2] == 0);
    }
    {   // pattern strength scales the pattern's opacity only, clamped at opaque
        Look plain, weak, strong;
        look_tables(40, 1, 1, false, plain), look_tables(40, 1, 1, false, weak, 0.5f), look_tables(40, 1, 1, false, strong, 2);
        assert(weak.patternAlpha[200] == 100 && strong.patternAlpha[100] == 200 && strong.patternAlpha[200] == 255);
        assert(!memcmp(plain.fabricAlpha, strong.fabricAlpha, 256) && weak.patternAlpha[0] == 0);
    }
    look_tables(40, 1, 1, false, look);
    diffuse_row(skin, full, full, cover, full, look, Cut(), 0, 4, 4, row);
    assert(row[0] > 10 && row[0] < 200 && row[3] == 200 && row[4] == 0);
    // A pattern that keeps its ground fabric (gain 4: the ground is 64) is sheer there, like a fabric.
    look_tables(40, 1, 4, true, look);
    assert(std::abs(look.patternAlpha[64] - 150) <= 2 && look.patternAlpha[255] >= 245 && look.patternAlpha[0] == 0);
    look_tables(40, 1, 4, false, look);
    assert(look.patternAlpha[64] == 64 && look.patternAlpha[255] == 255);

    const uint8_t gloss[2] = {100, 100}, none[2] = {0, 0}, pair[8] = {0, 255, 0, 255, 0, 255, 0, 255};
    uint8_t spec[6];
    Look grey{{90, 90, 90}, {90, 90, 90}, {}, {}};
    look_tables(1000, 1, 1, false, grey);
    specular_row(skin, pair, gloss, nullptr, nullptr, 4, grey, Cut(), 2.0f, 0, 2, 2, spec);
    assert(spec[1] == 200);                                                   // opaque fabric: gloss 100 at level 2
    specular_row(skin, pair, gloss, nullptr, nullptr, 4, grey, Cut(), 9.0f, 0, 2, 2, spec);
    assert(spec[1] == 255);                                                   // gloss is clipped, not wrapped
    look_tables(40, 1, 1, false, grey);
    specular_row(skin, pair, gloss, nullptr, nullptr, 4, grey, Cut(), 2.0f, 0, 2, 2, spec);
    assert(spec[1] > 100 && spec[1] < 200);                                   // sheer: between the skin's 100 and the gloss
    // Where the pattern is, its gloss replaces the fabric's.
    const uint8_t all[8] = {255, 255, 255, 255, 255, 255, 255, 255};
    look_tables(1000, 1, 1, false, grey);
    specular_row(skin, all, gloss, all, none, 4, grey, Cut(), 1.0f, 0, 2, 2, spec);
    assert(spec[1] == 0);

    // A cut: nothing where `keep` is 0, an opaque motif-coloured trim where `solid` is 255, with an even gloss.
    const uint8_t keep[4] = {255, 0, 255, 255}, solid[4] = {0, 0, 255, 0};
    Cut cut;
    cut.keep = keep, cut.solid = solid;
    look_tables(1000, 1, 1, false, look);
    diffuse_row(skin, full, full, nullptr, nullptr, look, cut, 0, 4, 4, row);
    assert(row[0] == 10 && row[3] == 200 && row[4] == 100 && row[6] == 200 && row[8] == 0); // fabric, bare skin, trim
    const uint8_t trimAll[8] = {255, 255, 255, 255, 255, 255, 255, 255}, uneven[2] = {10, 250};
    Cut band;
    band.keep = trimAll, band.solid = trimAll;
    specular_row(skin, all, uneven, nullptr, nullptr, 4, grey, band, 1.0f, 0, 2, 2, spec);
    assert(spec[1] == spec[4] && spec[1] == 90);

    // Recolouring: black leather takes the colour (a little darker), a highlight stays bright.
    const uint8_t black[3] = {8, 8, 8}, shine[3] = {250, 250, 250}, red[3] = {200, 0, 0};
    uint8_t painted[3];
    recolour(black, red, painted);
    assert(painted[0] > 100 && painted[0] < 200 && painted[1] == 0 && painted[2] == 0);
    recolour(shine, red, painted);
    assert(painted[0] > 230 && painted[1] > 150 && painted[2] > 150);

    // DXT1: a flat block decodes to its colour; two colours keep their order.
    uint8_t flat[48], packed[8];
    for (int p = 0; p < 16; p++)
        flat[p * 3] = 255, flat[p * 3 + 1] = 0, flat[p * 3 + 2] = 255;
    dxt1_block(flat, packed);
    float c[3];
    from565((uint16_t)(packed[0] | (packed[1] << 8)), c);
    assert(c[0] == 255 && c[1] == 0 && c[2] == 255 && !packed[4] && !packed[5] && !packed[6] && !packed[7]);
    for (int p = 8; p < 16; p++)
        flat[p * 3] = 0, flat[p * 3 + 1] = 0, flat[p * 3 + 2] = 0;
    dxt1_block(flat, packed);
    assert((packed[0] | (packed[1] << 8)) > (packed[2] | (packed[3] << 8)));
    assert((packed[4] & 3) == 0 && (packed[7] >> 6) == 1); // first pixel the bright end, last pixel the dark end
    // An edge between unrelated colours (skin and a cyan thread) keeps both exactly: the endpoints are block colours.
    for (int p = 0; p < 16; p++) {
        const uint8_t skinColour[3] = {197, 121, 90}, thread[3] = {0, 130, 156};
        memcpy(flat + p * 3, p % 4 < 2 ? skinColour : thread, 3);
    }
    dxt1_block(flat, packed);
    float e0[3], e1[3];
    from565((uint16_t)(packed[0] | (packed[1] << 8)), e0), from565((uint16_t)(packed[2] | (packed[3] << 8)), e1);
    float *sk = e0[0] > e1[0] ? e0 : e1, *th = e0[0] > e1[0] ? e1 : e0;
    assert(std::fabs(sk[0] - 197) < 5 && std::fabs(sk[1] - 121) < 3 && std::fabs(sk[2] - 90) < 5);
    assert(th[0] < 5 && std::fabs(th[1] - 130) < 3 && std::fabs(th[2] - 156) < 5);

    // Normal-map blocks: what is encoded decodes to nearly the same; a flat block is exact.
    uint8_t nx[16], ny[16], nb[16], dx[16], dy[16];
    for (int p = 0; p < 16; p++)
        nx[p] = (uint8_t)(100 + p * 6), ny[p] = (uint8_t)(200 - p * 4);
    nm_encode_block(nx, ny, nb);
    nm_decode_block(nb, dx, dy);
    for (int p = 0; p < 16; p++)
        assert(std::abs(dx[p] - nx[p]) <= 7 && std::abs(dy[p] - ny[p]) <= 12);
    memset(nx, 128, 16), memset(ny, 128, 16);
    nm_encode_block(nx, ny, nb);
    nm_decode_block(nb, dx, dy);
    assert(dx[0] == 128 && dx[15] == 128 && std::abs(dy[7] - 128) <= 2 && nb[8] == 0x1f && (nb[9] & 0xf8) == 0xf8); // red and blue full
    // the x indices as ((hi - x) * 7 + (hi - lo) / 2) / (hi - lo), for every hi > lo and x between them
    for (int hi = 1; hi < 256; hi++)
        for (int lo = 0; lo < hi; lo++)
            for (int from = lo; from <= hi; from += 14) {
                nx[0] = (uint8_t)hi, nx[1] = (uint8_t)lo;
                for (int p = 2; p < 16; p++)
                    nx[p] = (uint8_t)std::min(hi, from + p - 2);
                nm_encode_block(nx, ny, nb);
                uint64_t bits = 0;
                memcpy(&bits, nb + 2, 6);
                for (int p = 0; p < 16; p++) {
                    int step = ((hi - nx[p]) * 7 + (hi - lo) / 2) / (hi - lo);
                    assert((int)((bits >> (p * 3)) & 7) == (step == 0 ? 0 : step == 7 ? 1 : step + 1));
                }
            }
    std::vector<uint8_t> xy(8 * 8 * 2, 90), nlevel;
    nm_level(xy, 8, 8, nlevel);
    assert(nlevel.size() == 4 * 16 && half_xy(xy, 8, 8).size() == 4 * 4 * 2 && half_xy(xy, 8, 8)[5] == 90);
    std::vector<uint8_t> parallelLevel;
    for (size_t i = 0; i < xy.size(); i++)
        xy[i] = (uint8_t)(i * 37 + i / 7);
    nlevel.clear(), nm_level(xy, 8, 8, nlevel), nm_level(xy, 8, 8, parallelLevel, true);
    assert(parallelLevel == nlevel); // block rows over threads: the same blocks
    std::vector<uint8_t> rgbLevel(10 * 6 * 3), dxtOne, dxtMany;
    for (size_t i = 0; i < rgbLevel.size(); i++)
        rgbLevel[i] = (uint8_t)(i * 53 + i / 5);
    dxt1_level(rgbLevel, 10, 6, dxtOne), dxt1_level(rgbLevel, 10, 6, dxtMany, true);
    assert(dxtOne.size() == 3 * 2 * 8 && dxtMany == dxtOne);
    puts("stockings: ok");
}
