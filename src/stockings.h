// The stocking generator's arithmetic: a material's and a pattern's maps, two colours, a denier and a gloss level
// become the leg's diffuse and specular textures. Pure code (tests/test_stockings.cpp); the files and the game side are in stockings.cpp.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <vector>
#include <string>
#include "parallel_rows.h"
#include "stocking_glove.h"
#include "stocking_neckline.h"

// Draw uniformly from the alternatives, excluding the currently shown one when possible.
inline size_t stocking_shuffle_index(size_t count, size_t current, unsigned draw) {
    if (count <= 1) return 0;
    if (current >= count) return draw % count;
    size_t next = draw % (count - 1);
    return next >= current ? next + 1 : next;
}

// Excella's stockings source: her NPC body when it shows, else the playable one. A figure reload frees that body and
// loads it again within a few frames; while one is under way in a shown viewer the mode holds, so a reload flips
// nothing (each flip used to ask for another reload, so one preset change reloaded the figure dozens of times). A
// request left behind by a closed viewer holds nothing.
inline bool excella_npc_source(bool current, bool npcShown, bool reloadPending, bool viewerShown) {
    return reloadPending && viewerShown ? current : npcShown;
}

// Stockings put on or taken off: whether the costume is selected again (its model changes now). Only Sheva Business's
// leg-lighting model goes with stockings, and only putting them on asks for it; taking them off (preset none, Take off)
// keeps the shown model, the next load takes the plain one. In the figure viewer never: its archive has the lighting
// always (stockings_figure_file), so selecting again would only reload the figure.
inline bool stockings_toggle_reselects(const std::string &character, const std::string &costume, bool on, bool figureShown) {
    return on && !figureShown && character == "sheva" && costume == "Business";
}

// A number of a cut (cuts.ini, src/stocking_tiles.h make_cut) the panel may change for one look: its plain name, the
// range a spec may hold, make_cut's default, and the key whose presence in the cut's section makes it apply (empty:
// only when the section has the number itself). Heights in model units; BandAt is a garter's offset from the
// costume's [Legs] Garter, other cuts' from the costume's top; the crotch openings' from the costume's openings
// (stockings.ini [Legs] Crotch...), their sizes a factor on its. "piece" reads "clasp" or "bow" in the panel.
struct CutNumber {
    const char *key, *label, *when;
    float low, high, fallback;
};
inline constexpr CutNumber kCutNumbers[] = {
    {"BandHeight", "band height", "Band", 1, 16, 0},         {"BandAt", "band position", "Band", -30, 20, 0},
    {"Panty", "brief density", "", 0, 1, 0},                 {"PantyRibs", "brief ribs", "", 0, 200, 0},
    {"LineHeight", "girdle line height", "LineDensity", 0.5f, 8, 0}, {"LineDensity", "girdle line density", "", 0, 1, 0},
    {"Crotch", "opening size", "", 1, 15, 0},                {"CrotchHem", "opening hem", "Crotch", 0, 2, 0.6f},
    {"CrotchFrontUp", "front opening height", "Crotch", -10, 10, 0}, {"CrotchFrontOut", "front opening depth", "Crotch", -10, 10, 0},
    {"CrotchFrontScale", "front opening size", "Crotch", 0.5f, 2, 1}, {"CrotchBackUp", "back opening height", "Crotch", -10, 10, 0},
    {"CrotchBackOut", "back opening depth", "Crotch", -10, 10, 0}, {"CrotchBackScale", "back opening size", "Crotch", 0.5f, 2, 1},
    {"SeamAt", "seam position", "Seam", 0, 1, 0.75f},        {"SeamFrom", "seam start", "Seam", -40, 10, 0},
    {"SeamWidth", "seam width", "Seam", 0.1f, 3, 0.5f},      {"StrapWidth", "strap width", "Strap", 0.3f, 6, 1},
    {"StrapRepeat", "strap pattern length", "Strap", 2, 30, 1}, {"PieceWidth", "piece width", "Piece", 0.5f, 15, 1},
    {"PieceHeight", "piece height", "Piece", 0.5f, 15, 1},   {"PieceAt", "piece position", "", 0, 1, 0.5f},
    {"PieceDrop", "piece drop", "", -10, 15, 0},
};
inline const CutNumber *cut_number(const std::string &key) {
    for (const CutNumber &n : kCutNumbers)
        if (key == n.key)
            return &n;
    return nullptr;
}
// A look's own cut numbers as "Key:value,Key:value" (keys in order, so one set of numbers is one cache folder).
inline std::string cut_values_format(const std::map<std::string, float> &values) {
    std::string out;
    for (const auto &[key, value] : values) {
        char text[48];
        snprintf(text, sizeof text, "%s%s:%g", out.empty() ? "" : ",", key.c_str(), value);
        out += text;
    }
    return out;
}
// False for an empty list, an unknown or repeated key, or a value outside its range.
inline bool cut_values_parse(const std::string &text, std::map<std::string, float> &out) {
    std::map<std::string, float> values;
    for (size_t a = 0; a <= text.size();) {
        size_t b = text.find(',', a), colon = text.find(':', a);
        b = b == std::string::npos ? text.size() : b;
        if (colon >= b)
            return false;
        const CutNumber *n = cut_number(text.substr(a, colon - a));
        std::string number = text.substr(colon + 1, b - colon - 1);
        char *end;
        float v = strtof(number.c_str(), &end);
        if (!n || number.empty() || *end || !(v >= n->low && v <= n->high) || !values.emplace(n->key, v).second)
            return false;
        a = b + 1;
    }
    out = values;
    return true;
}

// What a costume's legs show, as one line: "material|pattern|cut|r,g,b|r,g,b|denier|gloss" (fabric colour, then the
// pattern's and the cut's trim), then "|footless" when it stops at the ankle, "|s=<size>" and "|a=<degrees>" when the
// pattern is laid larger or smaller (0.25..4) or turned (-90..90), "|p=<strength>" when the pattern shows weaker or
// stronger than the library has it (0..2, its opacity scaled), "|t=r,g,b;r,g,b;r,g,b" when the cut's band, garter straps
// and pieces (clasps, bows) have colours of their own instead of the pattern's, "|b=1" or "|b=2" when it goes on over
// the body (sleeveless, or with sleeves; the costume's _stockings\body), "|hands" when the hands are covered too (the
// costume's _stockings\hands; with any body: past sleeves to the wrists they join them, else a glove with a hem at the
// wrist; "|g=<share>" then has the glove reach up that share of the arm from the wrist, above 0 to 1, written when not
// 0: stocking_glove.h), "|n=<round|v|halter|cami|tube>[,<value>[,<extra>...]]" when the body's neckline is not the plain
// one at the neck (value and extras through the last number that differs from its default; see kKinds).
// Sleeveless necklines have no separate armhole length. Use "|c=<Key:value,...>" when the cut's numbers differ from
// its library ones (cut_values_parse; a cut must be chosen); those in any order. ("|ring", a garter ring the mod
// no longer draws, is read and dropped.) Material or pattern may
// be empty, not both; an empty line is no stockings.
struct StockingSpec {
    std::string material, pattern, cut;
    uint8_t colour[3] = {20, 20, 22}, motif[3] = {20, 20, 22};
    float denier = 40, gloss = 0.6f;
    bool footless = false;
    float scale = 1, angle = 0;
    float strength = 1; // the pattern's opacity, scaled (0: none, 2: twice as dense)
    bool partColours = false;     // the cut's trims in colours of their own (else all in the motif colour)
    uint8_t parts[3][3] = {{20, 20, 22}, {20, 20, 22}, {20, 20, 22}}; // band, straps, pieces
    int body = 0;                 // a body stocking too: 1 sleeveless, 2 with sleeves (0: legs only)
    float armhole = 0;            // sleeveless: where it ends, model units down the arm past the armhole (below 0: in)
    float sleeveLength = 1;       // with sleeves: the share of the arm they cover (1: to the wrists)
    float hemSize = 0.4f, hemDensity = 0.5f; // the body's hems: height (model units) and opacity
    bool hands = false;           // the hands covered too (a body on): joined to sleeves to the wrists without a hem, else
                                  // a glove hemmed at the wrist (else bare hands)
    float gloveLength = 0;        // the glove's (hands with short sleeves or none): the share of the arm it reaches up
                                  // from the wrist (stocking_glove.h; 0 at the wrist)
    int neckline = 0;             // the body's neckline (stocking_neckline::Kind; 0 the plain one at the neck)
    float neckValue = 0;          // its number (kKinds[neckline]: size, depth, band, strap width or front height)
    float neckExtra[stocking_neckline::kExtras] = {}; // its further numbers (KindInfo::extra: V width, front and back
                                  // heights); set with the kind (stocking_neckline::extras_default)
    struct BodyLook {             // the body's own look (own: else the legs'), as the legs' fields
        bool own = false;
        std::string material, pattern;
        uint8_t colour[3] = {20, 20, 22}, motif[3] = {20, 20, 22};
        float denier = 40, gloss = 0.6f, scale = 1, angle = 0, strength = 1;
    } bodyLook;
    BodyLook gloveLook;           // the gloves' own look (own: else the body's; with `hands` only): the covered hands from
                                  // the wrist and a glove's part up the arm (stocking_glove::look_share)
    std::map<std::string, float> cutValues; // the cut's numbers this look changes (kCutNumbers)
};
inline std::string stocking_spec_format(const StockingSpec &s) {
    char tail[384];
    int n = snprintf(tail, sizeof tail, "|%d,%d,%d|%d,%d,%d|%g|%g", s.colour[0], s.colour[1], s.colour[2], s.motif[0], s.motif[1], s.motif[2], s.denier, s.gloss);
    if (s.footless)
        n += snprintf(tail + n, sizeof tail - n, "|footless");
    if (s.scale != 1)
        n += snprintf(tail + n, sizeof tail - n, "|s=%g", s.scale);
    if (s.angle != 0)
        n += snprintf(tail + n, sizeof tail - n, "|a=%g", s.angle);
    if (s.strength != 1)
        n += snprintf(tail + n, sizeof tail - n, "|p=%g", s.strength);
    if (s.partColours)
        n += snprintf(tail + n, sizeof tail - n, "|t=%d,%d,%d;%d,%d,%d;%d,%d,%d", s.parts[0][0], s.parts[0][1], s.parts[0][2], s.parts[1][0],
                      s.parts[1][1], s.parts[1][2], s.parts[2][0], s.parts[2][1], s.parts[2][2]);
    if (s.body)
        n += snprintf(tail + n, sizeof tail - n, "|b=%d", s.body);
    if (s.body == 1 && s.armhole != 0 && stocking_neckline::kKinds[s.neckline > 0 && s.neckline < stocking_neckline::Kinds ? s.neckline : 0].sleeves)
        n += snprintf(tail + n, sizeof tail - n, "|L=%g", s.armhole);
    if (s.body == 2 && s.sleeveLength != 1)
        n += snprintf(tail + n, sizeof tail - n, "|L=%g", s.sleeveLength);
    if (s.body && (s.hemSize != 0.4f || s.hemDensity != 0.5f))
        n += snprintf(tail + n, sizeof tail - n, "|H=%g,%g", s.hemSize, s.hemDensity);
    if (s.body && s.neckline > 0 && s.neckline < stocking_neckline::Kinds) {
        const auto &k = stocking_neckline::kKinds[s.neckline];
        int numbers = stocking_neckline::numbers_written(s.neckline, s.neckValue, s.neckExtra);
        n += snprintf(tail + n, sizeof tail - n, numbers ? "|n=%s,%g" : "|n=%s", k.key, s.neckValue);
        for (int e = 0; e + 1 < numbers; e++)
            n += snprintf(tail + n, sizeof tail - n, ",%g", s.neckExtra[e]);
    }
    if (s.body && s.hands)
        n += snprintf(tail + n, sizeof tail - n, "|hands");
    if (s.body && s.hands && !(s.body == 2 && s.sleeveLength >= 1) && s.gloveLength != 0) // gloves (not whole sleeves)
        snprintf(tail + n, sizeof tail - n, "|g=%g", s.gloveLength);
    auto look = [](const char *key, const StockingSpec::BodyLook &b) {
        char numbers[128];
        snprintf(numbers, sizeof numbers, ";%d,%d,%d;%d,%d,%d;%g;%g;%g;%g;%g", b.colour[0], b.colour[1], b.colour[2], b.motif[0], b.motif[1], b.motif[2],
                 b.denier, b.gloss, b.scale, b.angle, b.strength);
        return std::string("|") + key + "=" + b.material + ";" + b.pattern + numbers;
    };
    std::string body = s.body && s.bodyLook.own ? look("B", s.bodyLook) : "";
    if (s.body && s.hands && s.gloveLook.own)
        body += look("G", s.gloveLook);
    return s.material + "|" + s.pattern + "|" + s.cut + tail + body + (s.cutValues.empty() ? "" : "|c=" + cut_values_format(s.cutValues));
}
// The body's own look (B=, without the key): material;pattern;r,g,b;r,g,b;denier;gloss;scale;angle;strength, in the
// legs' ranges. The gloves' own look (G=, with "hands" only, written after B=) is the same.
inline bool body_look_parse(const std::string &text, StockingSpec::BodyLook &out) {
    std::vector<std::string> f;
    for (size_t a = 0;;) {
        size_t b = text.find(';', a);
        f.push_back(text.substr(a, b == std::string::npos ? std::string::npos : b - a));
        if (b == std::string::npos) break;
        a = b + 1;
    }
    if (f.size() != 9 || (f[0].empty() && f[1].empty())) return false;
    StockingSpec::BodyLook b;
    b.own = true, b.material = f[0], b.pattern = f[1];
    for (int k = 0; k < 2; k++) {
        int c[3];
        char tail;
        if (sscanf(f[2 + k].c_str(), "%d,%d,%d%c", &c[0], &c[1], &c[2], &tail) != 3) return false;
        for (int i = 0; i < 3; i++) {
            if (c[i] < 0 || c[i] > 255) return false;
            (k ? b.motif : b.colour)[i] = (uint8_t)c[i];
        }
    }
    float *values[5] = {&b.denier, &b.gloss, &b.scale, &b.angle, &b.strength};
    const float low[5] = {5, 0, 0.25f, -90, 0}, high[5] = {120, 3, 4, 90, 2};
    for (int k = 0; k < 5; k++) {
        char *end;
        *values[k] = strtof(f[4 + k].c_str(), &end);
        if (f[4 + k].empty() || *end || !(*values[k] >= low[k] && *values[k] <= high[k])) return false;
    }
    out = b;
    return true;
}
inline bool stocking_spec_parse(const std::string &text, StockingSpec &out) {
    std::vector<std::string> f;
    for (size_t a = 0;;) {
        size_t b = text.find('|', a);
        f.push_back(text.substr(a, b == std::string::npos ? std::string::npos : b - a));
        if (b == std::string::npos) break;
        a = b + 1;
    }
    if (f.size() < 7 || (f[0].empty() && f[1].empty())) return false;
    StockingSpec s;
    s.material = f[0], s.pattern = f[1], s.cut = f[2];
    bool scaled = false, turned = false, ring = false, cutValued = false, strong = false, hemmed = false;
    float sleeve = 0; // L=, the body's mode decides which
    bool sleeved = false, gloved = false;
    for (size_t i = 7; i < f.size(); i++) {
        char *end;
        if (f[i] == "footless" && !s.footless)
            s.footless = true;
        else if (f[i] == "hands" && !s.hands)
            s.hands = true;
        else if (f[i] == "ring" && !ring)
            ring = true;
        else if (!f[i].compare(0, 2, "s=") && !scaled && f[i].size() > 2) {
            s.scale = strtof(f[i].c_str() + 2, &end), scaled = true;
            if (*end || !(s.scale >= 0.25f && s.scale <= 4)) return false;
        } else if (!f[i].compare(0, 2, "a=") && !turned && f[i].size() > 2) {
            s.angle = strtof(f[i].c_str() + 2, &end), turned = true;
            if (*end || !(s.angle >= -90 && s.angle <= 90)) return false;
        } else if (!f[i].compare(0, 2, "p=") && !strong && f[i].size() > 2) {
            s.strength = strtof(f[i].c_str() + 2, &end), strong = true;
            if (*end || !(s.strength >= 0 && s.strength <= 2)) return false;
        } else if ((f[i] == "b=1" || f[i] == "b=2") && !s.body) {
            s.body = f[i][2] - '0';
        } else if (!f[i].compare(0, 2, "t=") && !s.partColours) {
            int c[9];
            char tail;
            if (sscanf(f[i].c_str() + 2, "%d,%d,%d;%d,%d,%d;%d,%d,%d%c", &c[0], &c[1], &c[2], &c[3], &c[4], &c[5], &c[6], &c[7], &c[8], &tail) != 9)
                return false;
            for (int k = 0; k < 9; k++) {
                if (c[k] < 0 || c[k] > 255) return false;
                s.parts[k / 3][k % 3] = (uint8_t)c[k];
            }
            s.partColours = true;
        } else if (!f[i].compare(0, 2, "L=") && !sleeved && f[i].size() > 2) {
            sleeve = strtof(f[i].c_str() + 2, &end), sleeved = true;
            if (*end || !std::isfinite(sleeve)) return false;
        } else if (!f[i].compare(0, 2, "g=") && !gloved && f[i].size() > 2) {
            s.gloveLength = strtof(f[i].c_str() + 2, &end), gloved = true;
            if (*end || !(s.gloveLength > stocking_glove::kLow && s.gloveLength <= stocking_glove::kHigh)) return false;
        } else if (!f[i].compare(0, 2, "H=") && !hemmed) {
            char tail;
            if (sscanf(f[i].c_str() + 2, "%f,%f%c", &s.hemSize, &s.hemDensity, &tail) != 2 || !(s.hemSize >= 0.1f && s.hemSize <= 2) ||
                !(s.hemDensity >= 0 && s.hemDensity <= 1))
                return false;
            hemmed = true;
        } else if (!f[i].compare(0, 2, "n=") && !s.neckline) {
            size_t comma = f[i].find(',');
            int kind = stocking_neckline::kind_of(f[i].c_str() + 2, (comma == std::string::npos ? f[i].size() : comma) - 2);
            if (kind < 1) return false;
            const auto &k = stocking_neckline::kKinds[kind];
            s.neckline = kind, s.neckValue = k.fallback;
            stocking_neckline::extras_default(kind, s.neckExtra);
            for (int at = -1; comma != std::string::npos; at++) { // the value, then the extras
                size_t next = f[i].find(',', comma + 1);
                std::string number = f[i].substr(comma + 1, next == std::string::npos ? std::string::npos : next - comma - 1);
                if (at >= k.extras || number.empty()) return false;
                float v = strtof(number.c_str(), &end);
                float low = at < 0 ? k.low : k.extra[at].low, high = at < 0 ? k.high : k.extra[at].high;
                if (*end || !(v >= low && v <= high)) return false;
                (at < 0 ? s.neckValue : s.neckExtra[at]) = v;
                comma = next;
            }
        } else if (!f[i].compare(0, 2, "B=") && !s.bodyLook.own) {
            if (!body_look_parse(f[i].substr(2), s.bodyLook)) return false;
        } else if (!f[i].compare(0, 2, "G=") && !s.gloveLook.own) {
            if (!body_look_parse(f[i].substr(2), s.gloveLook)) return false;
        } else if (!f[i].compare(0, 2, "c=") && !cutValued && !s.cut.empty()) {
            if (!cut_values_parse(f[i].substr(2), s.cutValues)) return false;
            cutValued = true;
        } else
            return false;
    }
    for (int k = 0; k < 2; k++) {
        int c[3];
        char tail;
        if (sscanf(f[3 + k].c_str(), "%d,%d,%d%c", &c[0], &c[1], &c[2], &tail) != 3) return false;
        for (int i = 0; i < 3; i++) {
            if (c[i] < 0 || c[i] > 255) return false;
            (k ? s.motif : s.colour)[i] = (uint8_t)c[i];
        }
    }
    if ((s.bodyLook.own || hemmed || sleeved || s.hands || s.neckline) && !s.body) return false; // a body's settings without a body
    // a halter, camisole or tube top: sleeveless, its armholes its own (no armhole length)
    if (s.neckline && !stocking_neckline::kKinds[s.neckline].sleeves && (s.body != 1 || sleeved)) return false;
    if (sleeved) {
        if (s.body == 1 ? !(sleeve >= -0.5f && sleeve <= 6) : !(sleeve >= 0.1f && sleeve <= 1)) return false;
        (s.body == 1 ? s.armhole : s.sleeveLength) = sleeve;
    }
    if (gloved && (!s.hands || (s.body == 2 && s.sleeveLength >= 1))) return false; // a glove's length without gloves
    if (s.gloveLook.own && !s.hands) return false; // the gloves' look without covered hands
    char *end;
    s.denier = strtof(f[5].c_str(), &end);
    if (*end || !(s.denier >= 5 && s.denier <= 120)) return false;
    s.gloss = strtof(f[6].c_str(), &end);
    if (*end || !(s.gloss >= 0 && s.gloss <= 3)) return false;
    out = s;
    return true;
}
// Sleeves to the wrists: covered hands join them without a hem; any other body leaves the hands a glove of their own.
inline bool stocking_whole_sleeves(const StockingSpec &s) { return s.body == 2 && s.sleeveLength >= 1; }
// The cache folder's name for a spec under a source (the variant's own skin): one folder per look, whichever presets share it.
inline std::string stocking_spec_folder(const std::string &source, const std::string &spec) {
    uint32_t h = 2166136261u;
    for (unsigned char c : spec) h = (h ^ c) * 16777619u;
    char name[16];
    snprintf(name, sizeof name, "-%08x", h);
    return source + name;
}

// Share of the stocking colour over skin for one layer of fabric: about 0.36 at 20 denier, 0.59 at 40, 0.83 at 80.
inline float denier_opacity(float denier) { return 1 - std::exp(-(denier > 0 ? denier : 0) / 45.0f); }

// Opacity (0..255) for every value of a pattern's density map. A map value of 255 / gain is one layer of fabric;
// denser parts (motifs, threads) stack layers and go opaque, holes (0) stay open.
inline void opacity_table(float denier, float gain, uint8_t table[256]) {
    float through = 1 - denier_opacity(denier);
    for (int i = 0; i < 256; i++)
        table[i] = (uint8_t)(255 * (1 - std::pow(through, i / 255.0f * gain)) + 0.5f);
}

struct Rgb {
    const uint8_t *data;
    int width, height;
    // Bilinear sample at (u, v) in 0..1, clamped at the edges.
    void sample(float u, float v, float out[3]) const {
        float x = u * width - 0.5f, y = v * height - 0.5f;
        int x0 = (int)std::floor(x), y0 = (int)std::floor(y);
        float fx = x - x0, fy = y - y0;
        auto at = [&](int xx, int yy) {
            xx = xx < 0 ? 0 : xx >= width ? width - 1 : xx;
            yy = yy < 0 ? 0 : yy >= height ? height - 1 : yy;
            return data + ((size_t)yy * width + xx) * 3;
        };
        const uint8_t *a = at(x0, y0), *b = at(x0 + 1, y0), *c = at(x0, y0 + 1), *d = at(x0 + 1, y0 + 1);
        for (int i = 0; i < 3; i++)
            out[i] = (a[i] * (1 - fx) + b[i] * fx) * (1 - fy) + (c[i] * (1 - fx) + d[i] * fx) * fy;
    }
};

// A stocking is two layers: a fabric (the material: sheer, opaque, rib knit...) and a pattern over it (fishnet, dots,
// lace...). Either may be missing: a pattern alone lies on bare skin, a fabric alone is plain.
//   fabricAlpha   opacity of the fabric for each value of the material's density map (opacity_table)
//   patternAlpha  opacity of the pattern for each value of the pattern's map. The map is the motif's own mask (the
//                 exporter takes the pattern's ground fabric out, so the ground is the base's to give), except for a
//                 pattern that keeps its ground (a back seam with its sheer stocking): that one is a fabric too.
// specWhite: how far the highlight goes from the stocking's hue towards white; iridescent: its hue follows the
// fabric's gloss map instead (a colour-shifting sheen).
struct Look {
    uint8_t fabric[3], motif[3];
    uint8_t fabricAlpha[256], patternAlpha[256];
    float specWhite = 0.4f;
    bool iridescent = false;
    bool partColours = false;  // the cut's band, straps and pieces in `parts` (else all in the motif colour)
    uint8_t parts[3][3] = {};
};
// A fully saturated colour for a hue (any real number, one turn per unit).
inline void hue_colour(float hue, float out[3]) {
    hue = (hue - std::floor(hue)) * 6;
    for (int i = 0; i < 3; i++) { // HSV at full saturation and value: channels at 5, 3 and 1 sixths
        float k = std::fmod(5 - 2 * i + hue, 6.0f), m = k < 4 - k ? k : 4 - k;
        out[i] = 1 - (m < 0 ? 0 : m > 1 ? 1 : m);
    }
}
// `strength` scales the pattern's opacity (StockingSpec::strength).
inline void look_tables(float denier, float materialGain, float patternGain, bool patternGround, Look &look, float strength = 1) {
    opacity_table(denier, materialGain, look.fabricAlpha);
    if (patternGround)
        opacity_table(denier, patternGain, look.patternAlpha);
    else
        for (int i = 0; i < 256; i++)
            look.patternAlpha[i] = (uint8_t)i;
    if (strength != 1)
        for (int i = 0; i < 256; i++)
            look.patternAlpha[i] = (uint8_t)std::min(255L, std::lround(look.patternAlpha[i] * strength));
}
// A cut (thigh-high, garter): `keep` is where the stocking is at all, `solid` an opaque trim (band, straps) in the
// motif colour. Both are rows of a map `step` times the stocking's size; null rows mean full tights.
// `shade` darkens the trim's low parts (same layout as solid), `gloss` is the trim's gloss (specular rows only, half
// that size); without them the trim is flat. `hem` is a footless stocking's finished lower edge: a trim like the cut's,
// in the fabric's colour; it shares shade and gloss with the cut's trim (they never overlap).
// `strap` and `piece` (same layout as solid, may be null) are the shares of the trim that are garter straps and pieces
// (clasps, bows); the rest is the band. Each part has its colour (Look::parts).
// `fabricBand` (same layout as hem, may be null) is the share of the hem map that is a fabric-coloured band: with part
// colours it takes the band's colour.
struct Cut {
    const uint8_t *keep = nullptr, *solid = nullptr, *shade = nullptr, *gloss = nullptr, *hem = nullptr, *strap = nullptr, *piece = nullptr,
                  *fabricBand = nullptr;
    int step = 1;
};
// One texel's density and shading in the material's and the pattern's maps; a missing layer has density 0.
struct Texel {
    int fabric = 0, fabricShade = 255, pattern = 0, patternShade = 255;
};
// Opacity (0..1) and colour of one texel; `pattern` gets the pattern's share of it (for gloss and relief).
inline float texel_look(const Look &look, Texel t, const Cut &cut, int x, float colour[3], float *pattern = nullptr) {
    if (cut.keep)
        t.fabric = t.fabric * cut.keep[x * cut.step] / 255, t.pattern = t.pattern * cut.keep[x * cut.step] / 255;
    float af = look.fabricAlpha[t.fabric] / 255.0f, ap = look.patternAlpha[t.pattern] / 255.0f;
    float trim = cut.solid ? cut.solid[x * cut.step] / 255.0f : 0, hem = cut.hem ? cut.hem[x * cut.step] / 255.0f : 0;
    float a = 1 - (1 - af) * (1 - ap), kf = t.fabricShade / 255.0f, kp = t.patternShade / 255.0f, ks = cut.shade ? cut.shade[x * cut.step] / 255.0f : 1;
    float ps = cut.strap ? cut.strap[x * cut.step] / 255.0f : 0, pp = cut.piece ? cut.piece[x * cut.step] / 255.0f : 0;
    float fb = look.partColours && cut.fabricBand ? cut.fabricBand[x * cut.step] / 255.0f : 0;
    for (int i = 0; i < 3; i++) {
        float c = a > 0 ? (look.fabric[i] * kf * af * (1 - ap) + look.motif[i] * kp * ap) / a : look.fabric[i];
        float part = look.partColours ? look.parts[0][i] * (1 - ps - pp) + look.parts[1][i] * ps + look.parts[2][i] * pp : look.motif[i];
        colour[i] = c * (1 - trim) + part * ks * trim; // the trim in its parts' colours
        float fabric = fb > 0 ? look.fabric[i] * (1 - fb) + look.parts[0][i] * fb : look.fabric[i];
        colour[i] = colour[i] * (1 - hem) + fabric * ks * hem; // the hem the fabric's (a fabric band the band's, with part colours)
    }
    if (pattern)
        *pattern = ap * (1 - trim) * (1 - hem);
    a = 1 - (1 - a) * (1 - hem); // fabric-coloured parts are more of the same fabric: they stack on the stocking
    return a > trim ? a : trim;
}
// One row of the diffuse map: skin showing through the stocking, the fabric's low parts a little darker.
// Rows that are null belong to a missing layer.
inline void diffuse_row(const Rgb &skin, const uint8_t *fabric, const uint8_t *fabricShade, const uint8_t *pattern, const uint8_t *patternShade,
                        const Look &look, const Cut &cut, int y, int width, int height, uint8_t *out) {
    for (int x = 0; x < width; x++) {
        Texel t;
        if (fabric)
            t.fabric = fabric[x], t.fabricShade = fabricShade[x];
        if (pattern)
            t.pattern = pattern[x], t.patternShade = patternShade[x];
        float s[3], c[3], a = texel_look(look, t, cut, x, c);
        skin.sample((x + 0.5f) / width, (y + 0.5f) / height, s);
        for (int i = 0; i < 3; i++)
            out[x * 3 + i] = (uint8_t)(s[i] * (1 - a) + c[i] * a + 0.5f);
    }
}
static const float kTrimGloss = 90; // gloss of a trim without a gloss map, as a gloss map value
// One row of the specular map (half the diffuse map's size): the stocking's gloss over the skin's own specular.
// fabric/pattern point at the first of the two diffuse-size density rows this row covers (stride: that map's width),
// the gloss rows are specular-size; null rows belong to a missing layer. The cut's rows are those of the first row.
inline void specular_row(const Rgb &skin, const uint8_t *fabric, const uint8_t *fabricGloss, const uint8_t *pattern, const uint8_t *patternGloss,
                         int stride, const Look &look, const Cut &cut, float level, int y, int width, int height, uint8_t *out) {
    auto mean = [&](const uint8_t *row, int x) { return (row[x * 2] + row[x * 2 + 1] + row[stride + x * 2] + row[stride + x * 2 + 1] + 2) / 4; };
    for (int x = 0; x < width; x++) {
        Texel t;
        if (fabric)
            t.fabric = mean(fabric, x);
        if (pattern)
            t.pattern = mean(pattern, x);
        float s[3], c[3], share, tint[3], a = texel_look(look, t, cut, x * 2, c, &share);
        float g = (fabric ? fabricGloss[x] : 0) * (1 - share) + (pattern ? patternGloss[x] : 0) * share;
        if (cut.solid || cut.hem) { // the trim and the hem have their own gloss, none of the stocking's
            float trim = cut.solid ? cut.solid[x * 2 * cut.step] / 255.0f : 0, hem = cut.hem ? cut.hem[x * 2 * cut.step] / 255.0f : 0;
            trim = trim > hem ? trim : hem;
            g = g * (1 - trim) + (cut.gloss ? cut.gloss[x * cut.step] : kTrimGloss) * trim;
        }
        g *= level;
        int top = c[0] > c[1] ? (int)c[0] : (int)c[1];
        top = top > c[2] ? top : (int)c[2];
        for (int i = 0; i < 3; i++) // the gloss has the stocking's hue, lightened towards white
            tint[i] = look.specWhite + (1 - look.specWhite) * (top ? c[i] / top : 1.0f);
        if (look.iridescent && fabric) { // or a hue that drifts with the fabric's gloss (about half a turn over its range)
            float shift[3];
            hue_colour(fabricGloss[x] / 255.0f * 1.2f, shift);
            for (int i = 0; i < 3; i++)
                tint[i] = look.specWhite + (1 - look.specWhite) * shift[i];
        }
        skin.sample((x + 0.5f) / width, (y + 0.5f) / height, s);
        for (int i = 0; i < 3; i++) {
            float v = s[i] * (1 - a) + (g * tint[i] > 255 ? 255 : g * tint[i]) * a;
            out[x * 3 + i] = (uint8_t)(v + 0.5f);
        }
    }
}

// ---- Recolouring a part ----
// A new colour for a texel of a dark glossy part (the shoes): the colour takes over the texel's shading, and what was
// a highlight stays a highlight. `gain` scales the texel's brightness first (parts.h part_gain: a part's own mean
// brightness shows the colour as it is).
inline void recolour(const uint8_t in[3], const uint8_t colour[3], uint8_t out[3], float gain = 1) {
    float light = (in[0] * 0.3f + in[1] * 0.59f + in[2] * 0.11f) / 255.0f * gain;
    float shading = 0.55f + light * 3, highlight = (light - 0.25f) / 0.75f * 0.8f;
    shading = shading > 1 ? 1 : shading, highlight = highlight < 0 ? 0 : highlight;
    for (int i = 0; i < 3; i++) {
        float v = colour[i] * shading * (1 - highlight) + 255 * highlight;
        out[i] = (uint8_t)(v > 255 ? 255 : v + 0.5f);
    }
}

// ---- DXT1 ----
inline uint16_t to565(const float c[3]) {
    auto q = [](float v, int max) {
        int n = (int)(v / 255.0f * max + 0.5f);
        return n < 0 ? 0 : n > max ? max : n;
    };
    return (uint16_t)((q(c[0], 31) << 11) | (q(c[1], 63) << 5) | q(c[2], 31));
}
inline void from565(uint16_t v, float c[3]) {
    c[0] = ((v >> 11) & 31) * 255.0f / 31, c[1] = ((v >> 5) & 63) * 255.0f / 63, c[2] = (v & 31) * 255.0f / 31;
}
// Encodes one 4x4 block (16 RGB pixels). The endpoints are two colours of the block itself, far apart (the one
// farthest from the mean and the one farthest from that): at an edge between two unrelated colours, such as skin and a
// coloured thread, both stay exact. Channel-wise minimum and maximum would give two colours the block does not contain.
inline void dxt1_block(const uint8_t *rgb, uint8_t out[8]) {
    float mean[3] = {0, 0, 0};
    for (int p = 0; p < 16; p++)
        for (int i = 0; i < 3; i++)
            mean[i] += rgb[p * 3 + i] / 16.0f;
    auto farthest = [&](const float from[3]) {
        int best = 0;
        float bestDistance = -1;
        for (int p = 0; p < 16; p++) {
            float d = 0;
            for (int i = 0; i < 3; i++)
                d += (rgb[p * 3 + i] - from[i]) * (rgb[p * 3 + i] - from[i]);
            if (d > bestDistance)
                bestDistance = d, best = p;
        }
        return best;
    };
    int first = farthest(mean);
    float high[3] = {(float)rgb[first * 3], (float)rgb[first * 3 + 1], (float)rgb[first * 3 + 2]};
    int second = farthest(high);
    float low[3] = {(float)rgb[second * 3], (float)rgb[second * 3 + 1], (float)rgb[second * 3 + 2]};
    uint16_t c0 = to565(high), c1 = to565(low);
    if (c0 < c1) {
        uint16_t t = c0;
        c0 = c1, c1 = t;
    }
    uint32_t bits = 0;
    if (c0 != c1) { // c0 > c1: four colours
        float pal[4][3];
        from565(c0, pal[0]), from565(c1, pal[1]);
        for (int i = 0; i < 3; i++)
            pal[2][i] = (2 * pal[0][i] + pal[1][i]) / 3, pal[3][i] = (pal[0][i] + 2 * pal[1][i]) / 3;
        for (int p = 0; p < 16; p++) {
            int best = 0;
            float bestError = 1e9f;
            for (int k = 0; k < 4; k++) {
                float e = 0;
                for (int i = 0; i < 3; i++)
                    e += (rgb[p * 3 + i] - pal[k][i]) * (rgb[p * 3 + i] - pal[k][i]);
                if (e < bestError)
                    bestError = e, best = k;
            }
            bits |= (uint32_t)best << (p * 2);
        }
    } // equal endpoints: index 0 everywhere is that colour
    out[0] = (uint8_t)c0, out[1] = (uint8_t)(c0 >> 8), out[2] = (uint8_t)c1, out[3] = (uint8_t)(c1 >> 8);
    memcpy(out + 4, &bits, 4);
}
// Encodes rows*4 pixel rows of an RGB image (width a multiple of 4) into the blocks at `out`.
inline void dxt1_blocks(const uint8_t *rgb, int width, int rows, uint8_t *out) {
    uint8_t block[48];
    for (int by = 0; by < rows; by++)
        for (int bx = 0; bx < width / 4; bx++, out += 8) {
            for (int y = 0; y < 4; y++)
                memcpy(block + y * 12, rgb + ((size_t)(by * 4 + y) * width + bx * 4) * 3, 12);
            dxt1_block(block, out);
        }
}
// The same, appending the blocks.
inline void dxt1_rows(const uint8_t *rgb, int width, int rows, std::vector<uint8_t> &out) {
    size_t at = out.size();
    out.resize(at + (size_t)rows * (width / 4) * 8);
    dxt1_blocks(rgb, width, rows, out.data() + at);
}
// Halves an RGB image by averaging 2x2 pixels (sizes at least 1).
inline std::vector<uint8_t> half_size(const std::vector<uint8_t> &rgb, int width, int height) {
    int w = width > 1 ? width / 2 : 1, h = height > 1 ? height / 2 : 1;
    std::vector<uint8_t> out((size_t)w * h * 3);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            for (int i = 0; i < 3; i++) {
                int x1 = x * 2 + 1 < width ? x * 2 + 1 : x * 2, y1 = y * 2 + 1 < height ? y * 2 + 1 : y * 2;
                int sum = rgb[((size_t)y * 2 * width + x * 2) * 3 + i] + rgb[((size_t)y * 2 * width + x1) * 3 + i] +
                          rgb[((size_t)y1 * width + x * 2) * 3 + i] + rgb[((size_t)y1 * width + x1) * 3 + i];
                out[((size_t)y * w + x) * 3 + i] = (uint8_t)((sum + 2) / 4);
            }
    return out;
}
// Encodes an RGB image of any size at least 1x1 as one DXT1 mip level (edge pixels repeated into partial blocks),
// appending the blocks; `parallel`: its block rows over parallel_rows' threads.
inline void dxt1_level(const std::vector<uint8_t> &rgb, int width, int height, std::vector<uint8_t> &out, bool parallel = false) {
    int bw = (width + 3) / 4, bh = (height + 3) / 4;
    size_t at = out.size();
    out.resize(at + (size_t)bw * bh * 8);
    auto rows = [&](int by0, int by1) {
        uint8_t block[48];
        for (int by = by0; by < by1; by++)
            for (int bx = 0; bx < bw; bx++) {
                for (int p = 0; p < 16; p++) {
                    int x = bx * 4 + p % 4, y = by * 4 + p / 4;
                    x = x < width ? x : width - 1, y = y < height ? y : height - 1;
                    memcpy(block + p * 3, &rgb[((size_t)y * width + x) * 3], 3);
                }
                dxt1_block(block, &out[at + ((size_t)by * bw + bx) * 8]);
            }
    };
    if (parallel)
        parallel_rows(bh, 1, rows);
    else
        rows(0, bh);
}

// ---- TEX ----
// A DXT1 TEX file: mip 0 already encoded (blocks), the remaining levels are made from half (mip 1 as RGB).
// flags, scale: RE5's (a diffuse map 0x22, a specular map 0x02; the colour scale), not in Revelations' TEX.
// `parallel`: the levels encoded over parallel_rows' threads.
inline std::vector<uint8_t> tex_dxt1(int width, int height, uint16_t flags, const float scale[4], const std::vector<uint8_t> &level0,
                                     std::vector<uint8_t> half, bool parallel = false) {
    int mips = 1;
    for (int size = width > height ? width : height; size > 1; size >>= 1)
        mips++;
    std::vector<std::vector<uint8_t>> levels(1, level0);
    for (int i = 1, w = width > 1 ? width / 2 : 1, h = height > 1 ? height / 2 : 1; i < mips; i++) {
        if (i > 1) {
            half = half_size(half, w, h);
            w = w > 1 ? w / 2 : 1, h = h > 1 ? h / 2 : 1;
        }
        levels.emplace_back();
        dxt1_level(half, w, h, levels.back(), parallel);
    }
    // TEX 0x9d (arc.h): no flags and no colour scale in the header; `flags` and `scale` are RE5's and unused here.
    (void)flags, (void)scale;
    std::vector<uint8_t> out(16 + mips * 4);
    uint32_t head[3] = {0x2000209d, (uint32_t)mips | (uint32_t)width << 6 | (uint32_t)height << 19, 1u | 0x14u << 8 | 1u << 16};
    memcpy(&out[0], "TEX\0", 4), memcpy(&out[4], head, sizeof head);
    uint32_t offset = (uint32_t)out.size();
    for (int i = 0; i < mips; i++) {
        memcpy(&out[16 + i * 4], &offset, 4);
        offset += (uint32_t)levels[i].size();
    }
    for (const auto &level : levels)
        out.insert(out.end(), level.begin(), level.end());
    return out;
}

// ---- Normal maps ----
// The game's normal maps are DXT5 with x in the alpha block and y in the colour block's green (red and blue full).
// Layers are mixed texel by texel on these two values, so the edge of a pattern is as smooth as its mask.
inline void nm_decode_block(const uint8_t b[16], uint8_t x[16], uint8_t y[16]) {
    int a[8] = {b[0], b[1]};
    for (int i = 2; i < 8; i++)
        a[i] = a[0] > a[1] ? ((8 - i) * a[0] + (i - 1) * a[1]) / 7 : i < 6 ? ((6 - i) * a[0] + (i - 1) * a[1]) / 5 : i == 6 ? 0 : 255;
    uint64_t bits = 0;
    memcpy(&bits, b + 2, 6);
    for (int p = 0; p < 16; p++)
        x[p] = (uint8_t)a[(bits >> (p * 3)) & 7];
    auto green = [](int c) { int g = (c >> 5) & 63; return (g << 2) | (g >> 4); };
    int g[4] = {green(b[8] | (b[9] << 8)), green(b[10] | (b[11] << 8))};
    g[2] = (2 * g[0] + g[1]) / 3, g[3] = (g[0] + 2 * g[1]) / 3; // the colour block of DXT5 always has four colours
    for (int p = 0; p < 16; p++)
        y[p] = (uint8_t)g[(b[12 + p / 4] >> (p % 4 * 2)) & 3];
}
inline void nm_encode_block(const uint8_t x[16], const uint8_t y[16], uint8_t out[16]) {
    int hi = 0, lo = 255;
    for (int p = 0; p < 16; p++)
        hi = x[p] > hi ? x[p] : hi, lo = x[p] < lo ? x[p] : lo;
    out[0] = (uint8_t)hi, out[1] = (uint8_t)lo;
    uint64_t bits = 0;
    if (hi > lo) { // eight steps from hi to lo: index 0 is hi, 1 is lo, 2..7 run between them
        uint32_t d = (uint32_t)(hi - lo), over = (1u << 19) / d + 1; // n / d as n * over >> 19: exact for n * d < 2^19
        for (int p = 0; p < 16; p++) {
            int step = (int)((((uint32_t)(hi - x[p]) * 7 + d / 2) * over) >> 19); // ((hi - x) * 7 + d / 2) / d: 0 = hi .. 7 = lo
            bits |= (uint64_t)(step == 0 ? 0 : step == 7 ? 1 : step + 1) << (p * 3);
        }
    }
    memcpy(out + 2, &bits, 6);
    hi = 0, lo = 255;
    for (int p = 0; p < 16; p++)
        hi = y[p] > hi ? y[p] : hi, lo = y[p] < lo ? y[p] : lo;
    int g0 = (hi * 63 + 127) / 255, g1 = (lo * 63 + 127) / 255, c0 = 0xf81f | (g0 << 5), c1 = 0xf81f | (g1 << 5);
    out[8] = (uint8_t)c0, out[9] = (uint8_t)(c0 >> 8), out[10] = (uint8_t)c1, out[11] = (uint8_t)(c1 >> 8);
    int e0 = (g0 << 2) | (g0 >> 4), e1 = (g1 << 2) | (g1 >> 4);
    const int pal[4] = {e0, e1, (2 * e0 + e1) / 3, (e0 + 2 * e1) / 3};
    memset(out + 12, 0, 4);
    for (int p = 0; p < 16 && g0 != g1; p++) {
        int best = 0;
        for (int k = 1; k < 4; k++)
            if (std::abs(y[p] - pal[k]) < std::abs(y[p] - pal[best]))
                best = k;
        out[12 + p / 4] |= (uint8_t)(best << (p % 4 * 2));
    }
}
// Encodes an x/y image (two bytes per texel) of any size as one level of normal-map blocks, appended; `parallel`: its
// block rows over parallel_rows' threads.
inline void nm_level(const std::vector<uint8_t> &xy, int width, int height, std::vector<uint8_t> &out, bool parallel = false) {
    int bw = (width + 3) / 4, bh = (height + 3) / 4;
    size_t at = out.size();
    out.resize(at + (size_t)bw * bh * 16);
    auto rows = [&](int by0, int by1) {
        uint8_t x[16], y[16];
        for (int by = by0; by < by1; by++)
            for (int bx = 0; bx < bw; bx++) {
                for (int p = 0; p < 16; p++) {
                    int px = bx * 4 + p % 4, py = by * 4 + p / 4;
                    px = px < width ? px : width - 1, py = py < height ? py : height - 1;
                    x[p] = xy[((size_t)py * width + px) * 2], y[p] = xy[((size_t)py * width + px) * 2 + 1];
                }
                nm_encode_block(x, y, &out[at + ((size_t)by * bw + bx) * 16]);
            }
    };
    if (parallel)
        parallel_rows(bh, 1, rows);
    else
        rows(0, bh);
}
// Halves an x/y image by averaging 2x2 texels (sizes at least 1).
inline std::vector<uint8_t> half_xy(const std::vector<uint8_t> &xy, int width, int height) {
    int w = width > 1 ? width / 2 : 1, h = height > 1 ? height / 2 : 1;
    std::vector<uint8_t> out((size_t)w * h * 2);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            for (int i = 0; i < 2; i++) {
                int x1 = x * 2 + 1 < width ? x * 2 + 1 : x * 2, y1 = y * 2 + 1 < height ? y * 2 + 1 : y * 2;
                int sum = xy[((size_t)y * 2 * width + x * 2) * 2 + i] + xy[((size_t)y * 2 * width + x1) * 2 + i] +
                          xy[((size_t)y1 * width + x * 2) * 2 + i] + xy[((size_t)y1 * width + x1) * 2 + i];
                out[((size_t)y * w + x) * 2 + i] = (uint8_t)((sum + 2) / 4);
            }
    return out;
}
