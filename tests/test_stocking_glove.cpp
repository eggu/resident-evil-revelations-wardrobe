// c++ -std=c++17 tests/test_stocking_glove.cpp -o build/test_stocking_glove && build/test_stocking_glove
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>
#include "../src/stocking_glove.h"
#include "../src/stocking_reuse.h"
#include "../src/stockings.h"

namespace sg = stocking_glove;

static bool near(float a, float b) { return std::fabs(a - b) < 1e-4f; }

int main() {
    const char *base = "sheer|fishnet||20,20,22|30,25,25|15|0.7";
    auto spec = [&](const std::string &tail) { return std::string(base) + tail; };
    {   // the spec: g= after |hands, written when not 0, for gloves only; old lines read and write as before
        StockingSpec s, back;
        for (const char *old : {"|b=1|hands", "|b=2|L=0.5|H=0.6,0.3|hands", "|b=2|hands", "|b=1|n=cami,1.2|hands", "|b=1|L=2", ""}) {
            assert(stocking_spec_parse(spec(old), s) && s.gloveLength == 0 && stocking_spec_format(s) == spec(old));
        }
        assert(stocking_spec_parse(spec("|b=1|hands|g=0.5"), s) && s.gloveLength == 0.5f && stocking_spec_format(s) == spec("|b=1|hands|g=0.5"));
        assert(stocking_spec_parse(spec("|g=1|b=2|L=0.3|hands"), s) && s.gloveLength == 1 && stocking_spec_format(s) == spec("|b=2|L=0.3|hands|g=1"));
        assert(stocking_spec_parse(stocking_spec_format(s), back) && back.gloveLength == 1 && back.sleeveLength == 0.3f);
        // not written without gloves: hands off, whole sleeves
        s.hands = false;
        assert(stocking_spec_format(s) == spec("|b=2|L=0.3"));
        s.hands = true, s.sleeveLength = 1;
        assert(stocking_spec_format(s) == spec("|b=2|hands"));
        for (const char *bad : {"|g=0.5", "|b=1|g=0.5", "|b=2|hands|g=0.5", "|b=1|hands|g=0", "|b=1|hands|g=1.5", "|b=1|hands|g=-0.1", "|b=1|hands|g=",
                                "|b=1|hands|g=x", "|b=1|hands|g=0.5|g=0.6"})
            assert(!stocking_spec_parse(spec(bad), back));
        // every field at once still fits the line
        std::string full = "a-long-material-name|a-long-pattern-name|a-long-cut-name|255,255,255|255,255,255|120|3|footless|s=0.333333|a=-89.5|"
                           "p=1.95|t=255,255,255;255,255,255;255,255,255|b=1|L=-0.45|H=1.95,0.95|n=v,0.85|hands|g=0.95|B=opaque;polka dot;1,2,3;4,5,6;30;0.5;1;0;1|c=BandAt:3";
        assert(stocking_spec_parse(full, s) && s.gloveLength == 0.95f && stocking_spec_format(s) == full);
    }
    {   // the reuse keys: the glove's length is the body's (with gloves), not the legs'
        StockingSpec a, b;
        assert(stocking_spec_parse(spec("|b=1|hands"), a) && stocking_spec_parse(spec("|b=1|hands|g=0.4"), b));
        assert(stocking_reuse::legs_key(a, false) == stocking_reuse::legs_key(b, false));
        assert(stocking_reuse::body_key(a, true) != stocking_reuse::body_key(b, true));
        assert(stocking_reuse::body_key(b, true).find("|g=0.4") != std::string::npos);
        assert(stocking_reuse::body_key(a, false) == stocking_reuse::body_key(b, false)); // the costume cannot cover the hands
    }
    {   // the arm's fabric: the sleeve's up to its end, the glove's from its top; without a top the sleeve's alone
        assert(sg::arm_inside(5, 10, sg::kNone) == 10 - 5.0f && sg::arm_inside(30, 10, sg::kNone) == 10 - 30.0f);
        assert(sg::arm_inside(5, 10, 25) == 5);    // in the sleeve
        assert(sg::arm_inside(30, 10, 25) == 5);   // in the glove
        assert(sg::arm_inside(17.5f, 10, 25) == -7.5f); // bare between, as far from both
        assert(sg::arm_inside(12, 10, 25) == -2 && sg::arm_inside(23, 10, 25) == -2);
    }
    {   // the wrist's lowest edge: armpos.z's along plus wrist_hem.z's inside, over the texels that have both
        auto texel = [](float along, float inside, std::vector<uint8_t> &arm, std::vector<uint8_t> &wrist) {
            unsigned a = (unsigned)std::lround((along + 32) * 256);
            arm.push_back((uint8_t)a), arm.push_back((uint8_t)(a >> 8));
            wrist.push_back(inside < -1 ? 0 : (uint8_t)std::lround(1 + (inside + 0.5f) * 64));
        };
        std::vector<uint8_t> arm, wrist;
        texel(40, 3, arm, wrist), texel(42, 1, arm, wrist), texel(43.5f, 0.25f, arm, wrist), texel(20, -5, arm, wrist);
        arm.push_back(0), arm.push_back(0), wrist.push_back(200); // off the stocking
        assert(near(sg::wrist_low(arm.data(), wrist.data(), wrist.size()), 43));
        std::vector<uint8_t> none(4, 0);
        assert(sg::wrist_low(none.data(), none.data(), 2) == 0);
    }
    {   // the top: a share of the arm up from the wrist, kept above the wrist's lowest edge and below the sleeve
        const float arm = 44, wristLow = 43, hem = 0.4f;
        const float lowest = wristLow - hem - sg::kWristClear;
        assert(sg::glove_top(0, arm, wristLow, 0, hem) == sg::kNone);              // at the wrist
        assert(near(sg::glove_top(0.5f, arm, wristLow, 0, hem), 22));               // the elbow
        assert(near(sg::glove_top(0.01f, arm, wristLow, 0, hem), lowest));         // its hem whole above the wrist
        assert(near(sg::glove_top(1, arm, wristLow, 0, hem), sg::kGap));          // to just below the armhole
        assert(near(sg::glove_top(1, arm, wristLow, -0.5f, hem), -0.5f + sg::kGap));
        assert(near(sg::glove_top(0.8f, arm, wristLow, 13, hem), 13 + sg::kGap)); // short sleeves: below them
        assert(near(sg::glove_top(0.25f, arm, wristLow, 13, hem), 33));
        assert(near(sg::glove_top(0.01f, arm, wristLow, 0, 2), wristLow - 2 - sg::kWristClear)); // a taller hem: lower
        // no room between the sleeve and the wrist, whole sleeves, or no measures: the glove at the wrist
        assert(sg::glove_top(0.5f, arm, wristLow, 41, hem) == sg::kNone);
        assert(sg::glove_top(0.5f, arm, wristLow, 1e9f, hem) == sg::kNone);
        assert(sg::glove_top(0.5f, 0, wristLow, 0, hem) == sg::kNone && sg::glove_top(0.5f, arm, 0, 0, hem) == sg::kNone);
        // the top only rises with the length (a slider never moves it back)
        for (float sleeve : {-0.5f, 0.0f, 13.0f, 30.0f})
            for (float g = 0.05f, last = 1e9f; g <= 1; g += 0.05f) {
                float top = sg::glove_top(g, arm, wristLow, sleeve, hem);
                assert(top <= last && (top == sg::kNone || top >= sleeve + sg::kGap - 1e-4f));
                last = top;
            }
    }
    {   // the gloves' own look in the spec: G= after B=, with "hands" only; old lines as before
        StockingSpec s, back;
        const char *look = "|G=opaque;floral lace;240,240,245;250,250,255;20;0.8;1;0;1";
        for (const char *old : {"|b=1|hands|g=0.5", "|b=2|hands|B=sheer;;10,10,10;10,10,10;30;0.6;1;0;1", "|b=1|n=cami,0.8,3|hands"})
            assert(stocking_spec_parse(spec(old), s) && !s.gloveLook.own && stocking_spec_format(s) == spec(old));
        for (std::string line : {std::string("|b=1|hands|g=0.5") + look, std::string("|b=2|hands|B=sheer;;10,10,10;10,10,10;30;0.6;1;0;1") + look,
                                 std::string("|b=2|L=0.4|hands") + look}) {
            assert(stocking_spec_parse(spec(line), s) && s.gloveLook.own && s.gloveLook.pattern == "floral lace" && s.gloveLook.motif[2] == 255);
            assert(stocking_spec_format(s) == spec(line) && stocking_spec_parse(stocking_spec_format(s), back) && stocking_spec_format(back) == spec(line));
        }
        // in any order, written in its place; not without hands, nor twice, nor malformed
        assert(stocking_spec_parse(spec(std::string(look) + "|hands|b=1"), s) && stocking_spec_format(s) == spec(std::string("|b=1|hands") + look));
        for (std::string bad : {std::string("|b=1") + look, std::string(look), std::string("|b=1|hands") + look + look, std::string("|b=1|hands|G=;;1,1,1;1,1,1;20;0.8;1;0;1"),
                                std::string("|b=1|hands|G=opaque;;1,1,1;1,1,1;200;0.8;1;0;1"), std::string("|b=1|hands|G=opaque;;1,1,1;1,1,1;20;0.8")})
            assert(!stocking_spec_parse(spec(bad), back));
        // the reuse keys: the gloves' look is the body's part's (with the hands as made), not the legs'
        StockingSpec a, b;
        assert(stocking_spec_parse(spec("|b=1|hands"), a) && stocking_spec_parse(spec(std::string("|b=1|hands") + look), b));
        assert(stocking_reuse::legs_key(a, false) == stocking_reuse::legs_key(b, false));
        assert(stocking_reuse::body_key(a, true) != stocking_reuse::body_key(b, true) && stocking_reuse::body_key(b, true).find("|G=opaque") != std::string::npos);
        assert(stocking_reuse::body_key(a, false) == stocking_reuse::body_key(b, false)); // hands not covered as made: none
    }
    {   // its share: the hands' data's hands, a glove's arm past the middle of the bare gap below its top, soft
        assert(sg::look_share(false, 0, sg::kNone, true, 0.15f) == 1 && sg::look_share(false, 0, 20, false, 0.15f) == 0);
        assert(sg::look_share(true, 40, sg::kNone, true, 0.15f) == 0 && sg::look_share(true, 40, sg::kNone, false, 0.15f) == 0); // the wrist glove's arm
        float top = 20, middle = top - sg::kGap / 2;
        assert(sg::look_share(true, top, top, false, 0.15f) == 1 && sg::look_share(true, top, top, true, 0.15f) == 1);
        assert(sg::look_share(true, middle - 0.2f, top, false, 0.15f) == 0 && near(sg::look_share(true, middle, top, false, 0.15f), 0.5f));
        assert(sg::look_share(true, top + 10, top, false, 0.15f) == 1); // on down to the wrist
        float prev = 0; // rising, without a step larger than the softness allows
        for (float along = middle - 1; along < middle + 1; along += 0.01f) {
            float k = sg::look_share(true, along, top, false, 0.15f);
            assert(k >= prev && k - prev < 0.01f / 0.15f + 1e-4f);
            prev = k;
        }
    }
    puts("stocking glove tests passed");
    return 0;
}
