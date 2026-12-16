// c++ -std=c++17 tests/test_stocking_neckline.cpp -o build/test_stocking_neckline && build/test_stocking_neckline
#include <cassert>
#include <cmath>
#include <cstdio>
#include "../src/stocking_reuse.h"
#include "../src/stockings.h"

namespace nl = stocking_neckline;

static nl::Place at(float length, float x, float turn, float radius = 12, float neck = 100, float neckFar = 100) {
    return {length, x, turn, radius, neck, neckFar};
}

int main() {
    const char *base = "sheer|fishnet||20,20,22|30,25,25|15|0.7";
    auto spec = [&](const std::string &tail) { return std::string(base) + tail; };
    {   // the spec: n= after the hems, its value only when not the kind's default; old lines read and write as before
        StockingSpec s, back;
        for (const char *old : {"|b=1", "|b=2|L=0.5|H=0.6,0.3|hands", "|b=1|L=2", ""}) {
            assert(stocking_spec_parse(spec(old), s) && s.neckline == 0 && stocking_spec_format(s) == spec(old));
        }
        assert(stocking_spec_parse(spec("|b=2|n=round"), s) && s.neckline == nl::Round && s.neckValue == 0.5f);
        assert(stocking_spec_format(s) == spec("|b=2|n=round"));
        s.neckValue = 0.8f;
        assert(stocking_spec_format(s) == spec("|b=2|n=round,0.8"));
        assert(stocking_spec_parse(stocking_spec_format(s), back) && back.neckValue == 0.8f && back.neckline == nl::Round);
        assert(stocking_spec_parse(spec("|b=1|L=1.5|H=0.6,0.3|n=v,1|hands"), s) && s.neckline == nl::Vee && s.neckValue == 1 && s.armhole == 1.5f);
        assert(stocking_spec_format(s) == spec("|b=1|L=1.5|H=0.6,0.3|n=v,1|hands"));
        assert(stocking_spec_parse(spec("|n=halter,2|b=1"), s) && stocking_spec_format(s) == spec("|b=1|n=halter,2"));
        assert(stocking_spec_parse(spec("|b=1|n=cami,1.2|hands"), s) && s.neckline == nl::Cami && s.hands);
        // a halter's armhole length is not written (its armholes are its own)
        s.armhole = 2;
        assert(stocking_spec_format(s) == spec("|b=1|n=cami,1.2|hands"));
        for (const char *bad : {"|n=round", "|b=1|n=", "|b=1|n=square", "|b=1|n=round,", "|b=1|n=round,2", "|b=1|n=round,x", "|b=1|n=round|n=v",
                                "|b=2|n=halter", "|b=2|n=cami", "|b=1|L=1|n=halter", "|b=1|n=halter,0.2", "|b=1|n=cami,9"})
            assert(!stocking_spec_parse(spec(bad), back));
    }
    {
        StockingSpec s;
        assert(stocking_spec_parse(spec("|b=1|n=tube"), s) && s.neckline == nl::Tube);
        assert(s.neckValue == 5 && s.neckExtra[0] == 7);
        for (const char *line : {"|b=1|n=tube", "|b=1|n=tube,-4,16|hands", "|b=1|n=tube,5,9"})
            assert(stocking_spec_parse(spec(line), s) && stocking_spec_format(s) == spec(line));
        for (const char *bad : {"|n=tube", "|b=2|n=tube", "|b=1|L=1|n=tube",
                                "|b=1|n=tube,-5", "|b=1|n=tube,5,17", "|b=1|n=tube,5,7,8"})
            assert(!stocking_spec_parse(spec(bad), s));
    }
    {   // the extras: read with the kind at their fallbacks, written up to the last one not at it (the value then too)
        StockingSpec s, back;
        assert(stocking_spec_parse(spec("|b=1|n=cami"), s) && s.neckExtra[0] == 5 && s.neckExtra[1] == 7);
        assert(stocking_spec_parse(spec("|b=1|n=halter,2"), s) && s.neckExtra[0] == 8 && s.neckExtra[1] == 8);
        assert(stocking_spec_parse(spec("|b=2|n=v"), s) && s.neckExtra[0] == 7 && s.neckExtra[1] == 0);
        assert(stocking_spec_parse(spec("|b=2|n=round,0.8"), s) && s.neckExtra[0] == 0);
        for (const char *line : {"|b=1|n=cami,0.8,3", "|b=1|n=cami,0.8,5,12", "|b=1|n=halter,2,-4,16", "|b=1|n=halter,1.5,10", "|b=2|n=v,0.4,11.5",
                                 "|b=2|L=0.5|n=v,1,4|hands"}) {
            assert(stocking_spec_parse(spec(line), s) && stocking_spec_format(s) == spec(line));
            assert(stocking_spec_parse(stocking_spec_format(s), back) && stocking_spec_format(back) == spec(line));
        }
        assert(stocking_spec_parse(spec("|b=1|n=cami,0.8,5,7"), s) && stocking_spec_format(s) == spec("|b=1|n=cami"));
        assert(stocking_spec_parse(spec("|b=1|n=cami,1,5,7"), s) && stocking_spec_format(s) == spec("|b=1|n=cami,1"));
        assert(stocking_spec_parse(spec("|b=1|n=cami,0.8,3,7"), s) && stocking_spec_format(s) == spec("|b=1|n=cami,0.8,3"));
        s.neckExtra[1] = 9;
        assert(stocking_spec_format(s) == spec("|b=1|n=cami,0.8,3,9"));
        for (const char *bad : {"|b=1|n=cami,0.8,", "|b=1|n=cami,0.8,3,", "|b=1|n=cami,0.8,3,4,5", "|b=1|n=cami,0.8,17", "|b=1|n=cami,0.8,-5",
                                "|b=1|n=cami,,3", "|b=2|n=v,0.4,3", "|b=2|n=v,0.4,13", "|b=2|n=v,0.4,7,1", "|b=2|n=round,0.5,3", "|b=1|n=halter,1.5,x"})
            assert(!stocking_spec_parse(spec(bad), back));
        assert(nl::numbers_written(nl::Round, 0.5f, s.neckExtra) == 0 && nl::numbers_written(0, 1, s.neckExtra) == 0);
    }
    {   // the reuse keys: the neckline is the body's, not the legs'
        StockingSpec a, b;
        assert(stocking_spec_parse(spec("|b=2"), a) && stocking_spec_parse(spec("|b=2|n=v,0.7"), b));
        assert(stocking_reuse::legs_key(a, false) == stocking_reuse::legs_key(b, false));
        assert(stocking_reuse::body_key(a, false) != stocking_reuse::body_key(b, false));
        assert(stocking_reuse::body_key(b, false).find("|n=v,0.7") != std::string::npos);
        StockingSpec c; // the extras are the body's too
        assert(stocking_spec_parse(spec("|b=2|n=v,0.7,10"), c));
        assert(stocking_reuse::legs_key(b, false) == stocking_reuse::legs_key(c, false));
        assert(stocking_reuse::body_key(c, false).find("|n=v,0.7,10") != std::string::npos);
    }
    nl::Marks m; // Sheva's (Tribal's data): armhole 16.5, armpit 134.3, neck base 141.6, navel 110.5
    m.armX = 16.5f, m.pit = 134.3f, m.neck = 141.6f, m.navel = 110.5f;
    const float front = 0.5f, back = 0.0f, side = 0.25f;
    {   // round: the neck and the middle of the chest open, the shoulders' ends and the waist covered; larger opens more
        assert(nl::distance(nl::Round, 0.5f, at(146, 3, front), m) < 0);   // the neck
        assert(nl::distance(nl::Round, 0.5f, at(136, 0, front), m) < 0);   // the upper chest
        assert(nl::distance(nl::Round, 0.5f, at(130, 0, front), m) > 0);   // below the scoop
        assert(nl::distance(nl::Round, 0.5f, at(144, 13, side), m) > 0);   // the shoulder's end
        assert(nl::distance(nl::Round, 0.5f, at(136, 0, back), m) > 0);    // the back: shallower
        assert(nl::distance(nl::Round, 1, at(130, 0, front), m) < 0 && nl::distance(nl::Round, 0, at(136, 0, front), m) > 0);
        // a distance near the edge (where the hem is): half a unit further down is half a unit more (the edge at 132.6)
        float d0 = nl::distance(nl::Round, 0.5f, at(132.4f, 0, front), m), d1 = nl::distance(nl::Round, 0.5f, at(131.9f, 0, front), m);
        assert(std::fabs(d0 - 0.2f) < 0.05f && std::fabs(d1 - d0 - 0.5f) < 0.05f);
    }
    {   // V: its point between just below the neck's base and just above the navel
        assert(nl::distance(nl::Vee, 1, at(m.navel + 0.3f, 0, front), m) < 0);
        assert(nl::distance(nl::Vee, 1, at(m.navel - 0.3f, 0, front), m) > 0);
        assert(nl::distance(nl::Vee, 0, at(m.neck - nl::kVeeShallow + 0.3f, 0, front), m) < 0);
        assert(nl::distance(nl::Vee, 0, at(m.neck - nl::kVeeShallow - 0.3f, 0, front), m) > 0);
        assert(nl::distance(nl::Vee, 1, at(125, 6, front), m) > 0); // narrow: the breast beside it covered
        assert(nl::distance(nl::Vee, 1, at(125, 2, front), m) < 0);
        assert(nl::distance(nl::Vee, 1, at(125, 2, back), m) > 0); // the back: a shallow round neck
    }
    {   // halter: the band round the neck, the front panel, the back open down to below the armpit, no arms
        // the band: kHalterBandTop (1.6) to 3.1 below the neck's edge, by the estimate (neckFar) where there is one,
        // its top at least kHalterEdgeClear below the edge itself
        auto band = [&](float neck, float neckFar = 100) { return nl::distance(nl::Halter, 1.5f, at(147, 4, back, 5, neck, neckFar), m); };
        assert(band(0.7f) < 0 && band(1.2f) < 0);                    // the edge itself: clear of it (the head's mesh over it)
        assert(band(2.2f) > 0 && std::fabs(band(2.2f) - 0.6f) < 1e-4f); // the band at the base of the neck
        assert(band(3.3f) < 0 && band(100, 4) < 0);                 // under it: bare
        assert(band(1.5f, 2.2f) > 0 && band(1.5f, 3.3f) < 0);        // by the estimate
        assert(band(0.8f, 2.2f) < 0);                                // never on the edge itself
        assert(nl::distance(nl::Halter, 3, at(147, 4, back, 5, 100, 4.4f), m) > 0); // a tall band past neck_hem.z's reach
        assert(nl::distance(nl::Halter, 1.5f, at(135, 0, back), m) < 0);               // the upper back
        assert(nl::distance(nl::Halter, 1.5f, at(124, 0, back), m) > 0);               // below the opening
        assert(nl::distance(nl::Halter, 1.5f, at(135, 1, front), m) > 0);              // the front panel
        assert(nl::distance(nl::Halter, 1.5f, at(138, 11, front), m) < 0);             // the shoulder in front
        assert(nl::distance(nl::Halter, 1.5f, at(120, 20, side), m) < 0);              // an arm
        assert(nl::distance(nl::Halter, 1.5f, at(120, 14, side), m) > 0);              // the side below the armpit
    }
    {
        float strap = nl::strap_x(m.armX);
        for (float turn : {front, side, back}) {
            auto shoulder = at(144, strap, turn);
            assert(nl::distance(nl::Cami, 0.8f, shoulder, m) > 0);
            assert(nl::distance(nl::Tube, 5, shoulder, m) < 0);
            auto torso = at(m.pit - 9, 2, turn);
            assert(nl::distance(nl::Tube, 5, torso, m) == nl::distance(nl::Cami, 0.8f, torso, m));
        }
        const auto edge = at(m.pit - 5, 2, front);
        assert(nl::distance(nl::Tube, 5, edge, m) == 0);
        assert(nl::hem_distance(nl::Tube, 5, edge, m, nullptr, 0.325f) == 0);
        assert(nl::distance(nl::Tube, 5, at(110, m.armX + 1, side), m) < 0);
        const float lowBack[] = {16};
        assert(nl::distance(nl::Tube, -4, at(m.pit + 3, 2, front), m, lowBack) > 0);
        assert(nl::distance(nl::Tube, -4, at(m.pit - 15, 2, back), m, lowBack) < 0);
    }
    {   // camisole: straps over the shoulders, a top edge across, no arms
        // the straps halfway between 8.5 out from the middle and 4.5 in from the armhole, straight down front and back
        float strap = nl::strap_x(m.armX);
        assert(std::fabs(strap - 10.25f) < 1e-4f);
        assert(nl::distance(nl::Cami, 0.8f, at(144, strap, side), m) > 0);
        assert(nl::distance(nl::Cami, 0.8f, at(144, strap, front), m) > 0 && nl::distance(nl::Cami, 0.8f, at(144, strap, back), m) > 0);
        for (float length = 132; length < 146; length += 1) // the same |x| all the way down (vertical from the front)
            assert(std::fabs(nl::distance(nl::Cami, 0.8f, at(length, strap, front), m) - 0.4f) < 1e-4f);
        assert(nl::distance(nl::Cami, 0.8f, at(144, 8.5f, side), m) < 0);   // not in towards the neck
        assert(nl::distance(nl::Cami, 0.8f, at(144, m.armX - 4.5f, side), m) < 0); // nor out over the shoulder
        assert(nl::distance(nl::Cami, 0.8f, at(144, strap + 0.6f, side), m) < 0);
        assert(nl::distance(nl::Cami, 1.6f, at(144, strap + 0.6f, side), m) > 0); // wider straps (the width as before)
        assert(std::fabs(nl::distance(nl::Cami, 1.6f, at(144, strap, side), m) - 0.8f) < 1e-4f);
        assert(nl::distance(nl::Cami, 0.8f, at(m.pit - nl::kCamiFrontBelowPit + 0.3f, 2, front), m) < 0);
        assert(nl::distance(nl::Cami, 0.8f, at(m.pit - nl::kCamiFrontBelowPit - 0.3f, 2, front), m) > 0);
        assert(nl::distance(nl::Cami, 0.8f, at(m.pit - nl::kCamiFrontBelowPit - 1, 2, back), m) < 0); // lower at the back
        assert(nl::distance(nl::Cami, 0.8f, at(110, 18, side), m) < 0);
        // a place's own strap middle (StrapLine's) over strap_x()
        nl::Place in = at(125, 8, front);
        in.strapX = 8;
        const float low[2] = {16, 16};
        assert(nl::distance(nl::Cami, 0.8f, in, m, low) > 0 && nl::distance(nl::Cami, 0.8f, at(125, 8, front), m, low) < 0);
        // the straps hem all across (the hem's look, at most `inner` inside); the top edge's hem as before
        const float inner = 0.325f;
        assert(std::fabs(nl::hem_distance(nl::Cami, 2.5f, at(140, strap, front), m, nullptr, inner) - inner) < 1e-4f); // the middle
        assert(std::fabs(nl::hem_distance(nl::Cami, 2.5f, at(140, strap + 1.1f, front), m, nullptr, inner) - 0.15f) < 1e-4f); // near its edge
        assert(nl::hem_distance(nl::Cami, 2.5f, at(140, strap + 1.5f, front), m, nullptr, inner) < 0);                       // off it
        float under = m.pit - nl::kCamiFrontBelowPit - 2; // 2 below the top edge, away from the straps
        assert(std::fabs(nl::hem_distance(nl::Cami, 0.8f, at(under, 2, front), m, nullptr, inner) - 2) < 1e-4f);
        for (int k = 1; k < nl::Kinds; k++) // the other kinds: their distance
            if (k != nl::Cami)
                assert(nl::hem_distance(k, nl::kKinds[k].fallback, at(138, 6, front, 12, 2.5f, 2.5f), m, nullptr, inner) ==
                       nl::distance(k, nl::kKinds[k].fallback, at(138, 6, front, 12, 2.5f, 2.5f), m));
    }
    {   // the straps' middle down a body narrowing below the bust: straight down to kStrapFrom below the armpit, then no
        // further out than the body kStrapTurn round from the front (or the back), never back out, the two sides apart
        nl::StrapLine s;
        for (float length = 100.25f; length < 150; length += 0.5f) {
            float below = m.pit - length, x = below < 8 ? 12 : 12 - (below - 8) * 0.5f; // 12 down to 8 below, then narrower
            for (int i = 0; i < 5; i++) {
                s.add(length, x + (i == 0 ? 30 : 0), 0.5f - nl::kStrapTurn / 2);        // the front (a stray one)
                s.add(length, below > 20 ? 6 : 12, nl::kStrapTurn / 2);                 // the back: narrower lower down
                s.add(length, 3, 0.45f);                                                 // too near the middle: not counted
            }
        }
        s.add(m.pit - 12.5f, 30, 0.5f - nl::kStrapTurn / 2); // a stray wider bin lower down: never back out
        for (int i = 0; i < 20; i++)
            s.add(m.pit - 12.5f, 30, 0.5f - nl::kStrapTurn / 2);
        s.finish(m.armX, m.pit);
        assert(s.ready);
        float wide = nl::strap_x(m.armX);
        assert(std::fabs(s.middle(m.pit + 5, front) - wide) < 1e-4f && std::fabs(s.middle(m.pit - 6, front) - wide) < 1e-4f);
        assert(std::fabs(s.middle(m.pit - 16, front) - (12 - 4)) < 0.6f);  // in where the body is narrower
        assert(std::fabs(s.middle(m.pit - 16, 0.62f) - (12 - 4)) < 0.6f);  // the front half's (turn 0.62: 0.24 from the front)
        float last = wide;
        for (float length = m.pit + 5; length > 101; length -= 0.25f) { // only ever in, going down; no jumps
            float now = s.middle(length, front);
            assert(now <= last + 1e-4f && last - now < 0.5f);
            last = now;
        }
        assert(std::fabs(s.middle(m.pit - 10, back) - wide) < 1e-4f && std::fabs(s.middle(m.pit - 26, back) - 6) < 0.6f);
        nl::StrapLine none; // no samples: strap_x() all the way down
        none.finish(m.armX, m.pit);
        assert(std::fabs(none.middle(m.pit - 20, front) - wide) < 1e-4f);
    }
    {   // the extras: the fallbacks give the shapes as before; heights move the edges, a V's width its sides
        for (int k = 1; k < nl::Kinds; k++) {
            float fallback[nl::kExtras];
            nl::extras_default(k, fallback);
            for (float length = 100; length < 150; length += 1.5f)
                for (float x = 0; x < 16; x += 1.5f)
                    for (float turn = 0; turn <= 1; turn += 0.1f) {
                        nl::Place p = at(length, x, turn, 12, 2.5f, 2.5f);
                        assert(nl::distance(k, nl::kKinds[k].fallback, p, m) == nl::distance(k, nl::kKinds[k].fallback, p, m, fallback));
                    }
        }
        float cami[2] = {-4, 16}; // high at the front, low at the back
        assert(nl::distance(nl::Cami, 0.8f, at(m.pit + 3.7f, 2, front), m, cami) > 0);
        assert(nl::distance(nl::Cami, 0.8f, at(m.pit + 4.3f, 2, front), m, cami) < 0);
        assert(nl::distance(nl::Cami, 0.8f, at(m.pit - 15.7f, 2, back), m, cami) < 0);
        assert(nl::distance(nl::Cami, 0.8f, at(m.pit - 16.3f, 2, back), m, cami) > 0);
        float out[2] = {-40, 40}; // clamped to the range
        assert(nl::distance(nl::Cami, 0.8f, at(m.pit + 4.3f, 2, front), m, out) < 0 && nl::distance(nl::Cami, 0.8f, at(m.pit + 3.7f, 2, front), m, out) > 0);
        float halter[2] = {8, 0}; // the back covered up to the armpit, the front as by default
        assert(nl::distance(nl::Halter, 1.5f, at(m.pit - 0.5f, 0, back), m, halter) > 0);
        assert(nl::distance(nl::Halter, 1.5f, at(m.pit - 0.5f, 0, back), m) < 0);
        assert(nl::distance(nl::Halter, 1.5f, at(m.pit + 0.5f, 0, back), m, halter) < 0);
        // the line round the side from the front height to the back height without a step (as a camisole's top), at
        // the front height on the side under the arm, the back height at the back; a lower front as before
        const float sides[][2] = {{-4, 16}, {16, -4}, {2, 14}, {14, 0}};
        for (const float *heights : sides) {
            auto edge = [&](float turn) { // the highest fabric at 14 out (the side under the arm), scanning down
                for (float length = 150; length > 90; length -= 0.05f)
                    if (nl::distance(nl::Halter, 1.5f, at(length, 14, turn, 12, 100, 100), m, heights) > 0)
                        return length;
                return 90.0f;
            };
            float last = edge(0.25f);
            if (heights[0] < heights[1]) // a higher front: on round the side itself (else the line rises over it as before)
                assert(std::fabs(last - (m.pit - heights[0])) < 0.3f);
            assert(std::fabs(edge(0.5f + 0.33f / 2) - (m.pit - heights[0])) < 0.3f); // the side under the arm: the front's
            assert(std::fabs(edge(0) - (m.pit - heights[1])) < 0.3f);               // the back
            if (heights[0] < heights[1]) { // a higher front: a straight slope from under the arm to the back height
                float a = edge(0.5f - nl::kHalterSlope[0] / 2), b = edge(0.5f - nl::kHalterSlope[1] / 2);
                float mid = edge(0.5f - (nl::kHalterSlope[0] + nl::kHalterSlope[1]) / 4), quarter = edge(0.5f - (3 * nl::kHalterSlope[0] + nl::kHalterSlope[1]) / 8);
                assert(std::fabs(mid - (a + b) / 2) < 0.3f && std::fabs(quarter - (3 * a + b) / 4) < 0.3f);
                assert(std::fabs(edge(0.5f - (nl::kHalterSlope[1] + 1) / 4) - (m.pit - heights[1])) < 0.3f); // the back height on
            }
            for (float turn = 0.25f; turn >= 0; turn -= 0.005f) { // round the side to the back: no step
                float now = edge(turn);
                assert(std::fabs(now - last) < 2); // a smooth step: at most 1.5 times its mean slope
                last = now;
            }
        }
        for (const float *heights : {sides[1], sides[3]}) // a front lower than the back: the line as before over the sides
            for (float turn = 0; turn <= 1; turn += 0.01f) {
                float wf = nl::front_weight(turn), around = (m.pit - heights[1]) + (heights[1] - heights[0]) * wf;
                assert(nl::distance(nl::Halter, 1.5f, at(around - 0.3f, 14, turn, 12, 100, 100), m, heights) > 0);
            }
        float halterHigh[2] = {-4, -4}; // the line never above the front panel's top less kHalterPanelMin
        assert(std::isfinite(nl::distance(nl::Halter, 1.5f, at(140, 6, front), m, halterHigh)));
        float narrow[1] = {4}, wide[1] = {12}; // a V's half width at the neck's base
        assert(nl::distance(nl::Vee, 0.4f, at(m.neck + 1, 5, front), m, narrow) > 0);
        assert(nl::distance(nl::Vee, 0.4f, at(m.neck + 1, 5, front), m) < 0);
        assert(nl::distance(nl::Vee, 0.4f, at(m.neck + 1, 11, front), m, wide) < 0);
        assert(nl::distance(nl::Vee, 0.4f, at(m.neck + 1, 11, front), m) > 0);
        // the back as wide as the front at the neck's base, so that their edges meet over the shoulders at any width:
        // all round the body the edge there at the width; the back's middle still shallow
        for (float width : {4.0f, 7.0f, 12.0f}) {
            float w[1] = {width};
            for (float depth : {0.0f, 0.4f, 1.0f})
                for (float turn = 0; turn <= 1; turn += 0.05f) {
                    assert(nl::distance(nl::Vee, depth, at(m.neck + 1, width - 0.3f, turn), m, w) < 0);
                    assert(nl::distance(nl::Vee, depth, at(m.neck + 1, width + 0.3f, turn), m, w) > 0);
                }
            assert(nl::distance(nl::Vee, 1, at(m.neck - nl::kVeeBack + 0.3f, 0, back), m, w) < 0);
            assert(nl::distance(nl::Vee, 1, at(m.neck - nl::kVeeBack - 0.3f, 0, back), m, w) > 0);
        }
    }
    {   // the neck's edge round the body from samples: medians per bin, gaps filled, smoothed, its height interpolated
        nl::NeckEdge e;
        assert(!e.finish() && !e.ready);
        nl::NeckEdge f;
        for (int i = 0; i < 400; i++) {
            float turn = (i % 200) / 200.0f;
            if (turn > 0.3f && turn < 0.4f)
                continue; // a gap
            f.add(turn, 148 - 2.5f, 2.5f);         // the edge at 148 all round
            f.add(turn, 140, 1.0f);                // too near the edge to count
            f.add(turn, i % 7 ? 145 : 151, 3.0f); // now and then a stray one: the median keeps the edge
            f.add(turn, 150, 4.0f);               // past neck_hem.z's range: not counted
        }
        assert(f.finish() && f.ready);
        for (float turn = 0; turn < 1; turn += 0.01f) // the gap from its neighbours too
            assert(std::fabs(f.edge(turn) - 148) < 1e-3f);
        nl::NeckEdge g; // a slope round the body: interpolated between the bins' middles
        for (int b = 0; b < nl::NeckEdge::kBins; b++)
            g.add((b + 0.5f) / nl::NeckEdge::kBins, 140 + (b == 10) * 4 - 2.5f, 2.5f);
        assert(g.finish() && std::fabs(g.edge(10.5f / nl::NeckEdge::kBins) - 142) < 1e-3f && std::fabs(g.edge(11 / (float)nl::NeckEdge::kBins) - 141.5f) < 1e-3f);
    }
    {   // smooth: no jump between neighbouring places round the body and down it, for every kind
        for (int k = 1; k < nl::Kinds; k++)
            for (float length = 100; length < 150; length += 0.5f)
                for (float x = 0; x < 16; x += 0.5f) {
                    float prev = nl::distance(k, nl::kKinds[k].fallback, at(length, x, 0), m);
                    for (float turn = 0.01f; turn <= 0.5f; turn += 0.01f) {
                        float d = nl::distance(k, nl::kKinds[k].fallback, at(length, x, turn), m);
                        // a step of 0.01 turn is 0.75 units round at radius 12; near the edge (the hem's reach)
                        // the distance changes by no more than the way
                        if (std::fabs(d) < 3.5f && std::fabs(prev) < 3.5f)
                            assert(std::fabs(d - prev) < 1.0f);
                        prev = d;
                    }
                    // left and right alike: the turn mirrored about the front
                    float mid = 0.5f * (nl::kKinds[k].low + nl::kKinds[k].high);
                    for (float turn = 0; turn <= 0.5f; turn += 0.05f)
                        assert(std::fabs(nl::distance(k, mid, at(length, x, turn), m) - nl::distance(k, mid, at(length, x, 1 - turn), m)) < 1e-3f);
                }
    }
    {   // landmarks and hems
        nl::Marks got;
        assert(!nl::marks(-16.5f, {}, {141}, 0, got) && !nl::marks(0, {134}, {141}, 0, got));
        std::vector<float> ring(100, 134.5f);
        ring[0] = 108; // a stray low texel (Tribal's hips past the armhole's |x|) does not move it
        assert(nl::marks(-15.5f, ring, {140, 141, 142}, 0, got) && got.armX == 15.5f && got.pit == 134.5f && got.neck == 142 && got.navel == 134.5f - 24);
        assert(nl::marks(-15.5f, ring, {142}, 111, got) && got.navel == 111);
        assert(nl::hem_code(-0.6f) == 0 && nl::hem_code(3.5f) == 0 && nl::hem_code(0) == 33 && std::fabs(nl::hem_inside(nl::hem_code(1.2f)) - 1.2f) < 0.01f);
        assert(nl::hem_nearest(0, 0.5f) == nl::hem_code(0.5f));
        assert(nl::hem_nearest(nl::hem_code(0.2f), 2) == nl::hem_code(0.2f)); // the nearer edge's
        assert(nl::hem_nearest(nl::hem_code(0.2f), -1) == 0);                // cut away: no hem left
    }
    puts("stocking neckline ok");
    return 0;
}
