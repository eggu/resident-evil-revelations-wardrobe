// The stockings editor: the rows stockings_draw puts in the panel's table under the costume's.
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include "imgui.h"
#include "ui_flow.h"
#include "stockings_state.h"

static float chance() { return rand() / (float)RAND_MAX; }
static void random_colour(float out[3]) {
    // Half the time a saturated colour, otherwise anything from near black to pale.
    float h = chance() * 6, s = chance() < 0.5f ? 0.7f + 0.3f * chance() : chance(), v = 0.08f + 0.92f * chance();
    float c = v * s, x = c * (1 - std::fabs(std::fmod(h, 2.0f) - 1)), m = v - c;
    float rgb[6][3] = {{c, x, 0}, {x, c, 0}, {0, c, x}, {0, x, c}, {x, 0, c}, {c, 0, x}};
    for (int i = 0; i < 3; i++)
        out[i] = rgb[(int)h % 6][i] + m;
}
// The library's [cut] keys that set which of its numbers apply (cut_details, randomise).
static std::map<std::string, std::string> cut_section(const std::string &cut) {
    std::map<std::string, std::string> section;
    std::vector<const char *> keys = {"Strap", "Piece", "Seam"};
    for (const CutNumber &n : kCutNumbers)
        keys.push_back(n.key), keys.push_back(n.when);
    for (const char *key : keys) {
        char text[64];
        if (*key && GetPrivateProfileStringA(cut.c_str(), key, "", text, sizeof text, (libFolder + "\\cuts.ini").c_str()))
            section[key] = text;
    }
    return section;
}
// A pattern's size, angle and strength: mostly near the library's look.
static void random_pattern_numbers(float &scale, float &angle, float &strength) {
    scale = std::round((0.7f + 0.8f * chance()) * 20) / 20;
    angle = chance() < 0.7f ? 0 : (chance() < 0.5f ? -45.0f : 45.0f) * chance();
    angle = std::round(angle);
    strength = std::round((0.6f + 0.9f * chance()) * 20) / 20;
}
static void randomise(Layer &l) {
    auto pick = [](const std::vector<std::string> &list, float none) { return list.empty() || chance() < none ? std::string() : list[rand() % list.size()]; };
    auto kind = [&](std::string &material, std::string &pattern) {
        material = pick(l.materials, 0.25f), pattern = pick(l.patterns, 0.35f);
        if (material.empty() && pattern.empty())
            (l.materials.empty() ? pattern : material) = pick(l.materials.empty() ? l.patterns : l.materials, 0);
    };
    std::string material, pattern;
    kind(material, pattern);
    set_kind(l, material, pattern);
    random_colour(l.editColour);
    l.twoColours = !pattern.empty() && chance() < 0.5f;
    if (l.twoColours)
        random_colour(l.editMotif);
    l.edit.scale = 1, l.edit.angle = 0, l.edit.strength = 1;
    if (!pattern.empty())
        random_pattern_numbers(l.edit.scale, l.edit.angle, l.edit.strength);
    l.edit.denier = 12 + 98 * chance() * chance(); // more often sheer than opaque
    l.edit.gloss = 0.2f + 2.3f * chance() * chance();
    // the cut: its numbers half the time each, within a quarter of their range of the library's; its trims' colours
    l.edit.cut = pick(l.cuts, 0.6f), l.edit.cutValues.clear(), l.edit.partColours = false;
    if (!l.edit.cut.empty() && tiled(l.dataFolder)) {
        std::map<std::string, std::string> section = cut_section(l.edit.cut);
        for (const CutNumber &n : kCutNumbers) {
            if ((!section.count(n.key) && !(*n.when && section.count(n.when))) || chance() < 0.5f)
                continue;
            float library = section.count(n.key) ? strtof(section[n.key].c_str(), nullptr) : n.fallback;
            float v = std::clamp(library + (n.high - n.low) * 0.25f * (2 * chance() - 1), n.low, n.high);
            l.edit.cutValues[n.key] = n.high > 50 ? std::round(v) : std::round(v * 100) / 100;
        }
    }
    if (!l.edit.cut.empty() && chance() < 0.3f) {
        l.edit.partColours = true;
        for (auto &part : l.edit.parts) {
            float c[3];
            random_colour(c);
            for (int i = 0; i < 3; i++)
                part[i] = (uint8_t)(c[i] * 255 + 0.5f);
        }
    }
    l.edit.footless = (foot_choice(l) || feet_choice(l)) && chance() < 0.3f;
    // the body: off, sleeveless or with sleeves; its length, hems, hands and own look
    l.edit.body = body_choice(l) ? rand() % 3 : 0;
    l.edit.hands = false, l.edit.bodyLook.own = false, l.edit.gloveLook.own = false, l.edit.neckline = 0;
    if (!l.edit.body)
        return;
    if (chance() < 0.6f) { // a neckline of its own; the sleeveless necklines set their own armholes
        namespace nl = stocking_neckline;
        l.edit.neckline = 1 + rand() % (nl::Kinds - 1);
        const nl::KindInfo &k = nl::kKinds[l.edit.neckline];
        l.edit.neckValue = std::round((k.low + (k.high - k.low) * chance()) * 20) / 20;
        nl::extras_default(l.edit.neckline, l.edit.neckExtra);
        for (int e = 0; e < k.extras; e++) // its width or heights: half the time each, anywhere in their range
            if (chance() < 0.5f)
                l.edit.neckExtra[e] = std::round((k.extra[e].low + (k.extra[e].high - k.extra[e].low) * chance()) * 2) / 2;
        if (!k.sleeves)
            l.edit.body = 1, l.edit.armhole = 0;
    }
    if (l.edit.body == 1 && stocking_neckline::kKinds[l.edit.neckline].sleeves) // (a halter's armholes are its own)
        l.edit.armhole = std::round((-0.5f + 3.5f * chance()) * 10) / 10;
    else if (l.edit.body == 2)
        l.edit.sleeveLength = chance() < 0.4f ? 1 : std::round((0.2f + 0.8f * chance()) * 20) / 20;
    l.edit.hemSize = std::round((0.2f + 0.6f * chance()) * 20) / 20;
    l.edit.hemDensity = std::round((0.2f + 0.6f * chance()) * 20) / 20;
    l.edit.hands = (stocking_whole_sleeves(l.edit) ? hands_choice(l) : glove_choice(l)) && chance() < 0.4f;
    // gloves: at the wrist, or up the arm (elbow, opera length)
    l.edit.gloveLength = l.edit.hands && !stocking_whole_sleeves(l.edit) && chance() < 0.6f ? std::round((0.1f + 0.9f * chance()) * 20) / 20 : 0;
    auto &own = l.edit.bodyLook;
    if (chance() < 0.3f) {
        own.own = true;
        std::string m, pt;
        kind(m, pt);
        set_kind(l, m, pt, own.material, own.pattern, own.denier, own.gloss);
        own.denier = 12 + 98 * chance() * chance(), own.gloss = 0.2f + 2.3f * chance() * chance();
        own.scale = 1, own.angle = 0, own.strength = 1;
        if (!pt.empty())
            random_pattern_numbers(own.scale, own.angle, own.strength);
        random_colour(l.bodyColour);
        l.bodyTwo = !pt.empty() && chance() < 0.5f;
        if (l.bodyTwo)
            random_colour(l.bodyMotif);
    }
    auto &glove = l.edit.gloveLook; // the covered hands in a look of their own
    if (l.edit.hands && chance() < 0.3f) {
        glove.own = true;
        std::string m, pt;
        kind(m, pt);
        set_kind(l, m, pt, glove.material, glove.pattern, glove.denier, glove.gloss);
        glove.denier = 12 + 98 * chance() * chance(), glove.gloss = 0.2f + 2.3f * chance() * chance();
        glove.scale = 1, glove.angle = 0, glove.strength = 1;
        if (!pt.empty())
            random_pattern_numbers(glove.scale, glove.angle, glove.strength);
        random_colour(l.gloveColour);
        l.gloveTwo = !pt.empty() && chance() < 0.5f;
        if (l.gloveTwo)
            random_colour(l.gloveMotif);
    }
}
static void field(const char *label);
static void glove_look_rows(Layer &l);
// The body's neckline: its kind and its number. Choosing a sleeveless neckline
// makes the body sleeveless; choosing sleeves takes it back to the plain neck.
static void neckline_rows(StockingSpec &s) {
    namespace nl = stocking_neckline;
    if (!s.body) {
        s.neckline = 0;
        return;
    }
    if (s.neckline < 0 || s.neckline >= nl::Kinds || (s.body == 2 && !nl::kKinds[s.neckline].sleeves))
        s.neckline = 0;
    field("neckline");
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::BeginCombo("##neckline", nl::kKinds[s.neckline].label)) {
        for (int k = 0; k < nl::Kinds; k++)
            if (ImGui::Selectable(nl::kKinds[k].label, s.neckline == k) && s.neckline != k) {
                s.neckline = k, s.neckValue = nl::kKinds[k].fallback;
                nl::extras_default(k, s.neckExtra);
                if (!nl::kKinds[k].sleeves)
                    s.body = 1, s.armhole = 0;
            }
        ImGui::EndCombo();
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Where the body ends at the top: crew, round (scoop) or V neck (with or without sleeves),\n"
                          "or a sleeveless halter, camisole or tube top.");
    if (!s.neckline)
        return;
    const nl::KindInfo &k = nl::kKinds[s.neckline];
    field(k.value);
    bool tube = s.neckline == nl::Tube;
    ImGui::SliderFloat("##neckvalue", &s.neckValue, k.low, k.high, tube ? "%.1f" : "%.2f", ImGuiSliderFlags_AlwaysClamp);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip(s.neckline == nl::Round ? "How far the neckline opens: down the chest and out over the shoulders."
                          : s.neckline == nl::Vee ? "How deep the V goes: 0 just below the neck, 1 just above the navel."
                          : s.neckline == nl::Halter ? "How tall the band round the base of the neck is, down from its top."
                          : tube ? "How far below the armpit the front edge sits (negative values raise it above the armpit)."
                                 : "How wide the straps are.");
    float steps = tube ? 2 : 20;
    s.neckValue = std::clamp(std::round(s.neckValue * steps) / steps, k.low, k.high);
    for (int e = 0; e < k.extras; e++) { // a V's width or a sleeveless top's heights
        const nl::ExtraInfo &x = k.extra[e];
        field(x.label);
        ImGui::PushID(e);
        ImGui::SliderFloat("##neckextra", &s.neckExtra[e], x.low, x.high, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::PopID();
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip(s.neckline == nl::Vee ? "How wide the V is at the base of the neck (half its width; 7 by default)."
                              : s.neckline == nl::Halter && e == 0
                                  ? "Where the front panel's sides meet the line round the back, under the arms: how far below the\n"
                                    "armpit (below 0: above it), from high on the chest (-4) to the bottom of the ribs (16)."
                              : s.neckline == nl::Halter ? "How low the open back goes: how far below the armpit its edge runs (below 0:\n"
                                                           "above it), from the upper back (-4) to the bottom of the ribs (16)."
                              : e == 0 && !tube ? "How high the top edge is at the front: how far below the armpit (below 0: above it),\n"
                                         "from high on the chest (-4) to the bottom of the ribs (16)."
                                       : "How high the top edge is at the back: how far below the armpit (below 0: above it),\n"
                                         "from the upper back (-4) to the bottom of the ribs (16).");
        s.neckExtra[e] = std::clamp(std::round(s.neckExtra[e] * 2) / 2, x.low, x.high);
    }
}
// The editor's values as a spec line.
static std::string edited(Layer &l) {
    for (int i = 0; i < 3; i++) {
        l.edit.colour[i] = (uint8_t)(l.editColour[i] * 255 + 0.5f);
        l.edit.motif[i] = l.twoColours ? (uint8_t)(l.editMotif[i] * 255 + 0.5f) : l.edit.colour[i];
        l.edit.bodyLook.colour[i] = (uint8_t)(l.bodyColour[i] * 255 + 0.5f);
        l.edit.bodyLook.motif[i] = l.bodyTwo ? (uint8_t)(l.bodyMotif[i] * 255 + 0.5f) : l.edit.bodyLook.colour[i];
        l.edit.gloveLook.colour[i] = (uint8_t)(l.gloveColour[i] * 255 + 0.5f);
        l.edit.gloveLook.motif[i] = l.gloveTwo ? (uint8_t)(l.gloveMotif[i] * 255 + 0.5f) : l.edit.gloveLook.colour[i];
    }
    return stocking_spec_format(l.edit);
}
// A combo over a list with a leading entry for none; returns true when the choice changed.
static bool choose(const char *label, const char *none, const std::vector<std::string> &list, std::string &value) {
    bool changed = false;
    if (ImGui::BeginCombo(label, value.empty() ? none : value.c_str())) {
        if (ImGui::Selectable(none, value.empty()) && !value.empty())
            value.clear(), changed = true;
        for (const std::string &item : list)
            if (ImGui::Selectable(item.c_str(), item == value) && item != value)
                value = item, changed = true;
        ImGui::EndCombo();
    }
    return changed;
}

// A row of the panel's table: the field's name, then its control.
static void field(const char *label) {
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(-FLT_MIN);
}
// A row saying why a choice is not there for the selected mod (nothing when there is no reason).
static void off_reason(const char *label, const std::string &reason) {
    if (reason.empty())
        return;
    field(label);
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextDisabled("%s", reason.c_str());
    ImGui::PopTextWrapPos();
}
// A row holding a folded group of detailed numbers (closed until opened, every session); TreePop after its rows.
static bool details(const char *label) {
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    bool open = ImGui::TreeNode(label);
    return open;
}
// The chosen library cut's numbers (kCutNumbers that apply to it), each at the look's value or the library's; the look
// keeps only those that differ, so moving one back is the library's look again.
static void cut_details(Layer &l) {
    static std::string cut;
    static std::map<std::string, std::string> section; // the library's [cut], read when the choice changes
    if (cut != l.edit.cut)
        cut = l.edit.cut, section = cut_section(cut);
    auto has = [&](const char *key) { return section.count(key) != 0; };
    std::string piece = has("Piece") && section["Piece"].find("bow") != std::string::npos ? "bow" : "clasp";
    for (const CutNumber &n : kCutNumbers) {
        if (!has(n.key) && !(*n.when && has(n.when)))
            continue;
        float library = has(n.key) ? strtof(section[n.key].c_str(), nullptr) : n.fallback;
        auto at = l.edit.cutValues.find(n.key);
        float v = at != l.edit.cutValues.end() ? at->second : std::clamp(library, n.low, n.high);
        std::string label = !strcmp(n.key, "BandAt") && has("Strap") ? "garter height" : n.label;
        if (size_t p = label.find("piece"); p != std::string::npos)
            label.replace(p, 5, piece);
        field(label.c_str());
        bool whole = n.high > 50; // rib counts
        if (ImGui::SliderFloat((std::string("##") + n.key).c_str(), &v, n.low, n.high, whole ? "%.0f" : "%.2f", ImGuiSliderFlags_AlwaysClamp)) {
            v = whole ? std::round(v) : std::round(v * 100) / 100;
            if (std::fabs(v - library) < 1e-4f)
                l.edit.cutValues.erase(n.key);
            else
                l.edit.cutValues[n.key] = v;
        }
        if (!strcmp(n.key, "BandAt") && ImGui::IsItemHovered())
            ImGui::SetTooltip("Up or down from where the cut sits on this costume.");
    }
    field("");
    ImGui::BeginDisabled(l.edit.cutValues.empty());
    if (ImGui::Button("reset##cut"))
        l.edit.cutValues.clear();
    ImGui::EndDisabled();
}

// One look's rows (the legs', or the body's own): base, its colour, denier and gloss, pattern, its colour and details.
struct LookEdit {
    std::string &material, &pattern;
    float *colour, *motif;
    bool &twoColours;
    float &denier, &gloss, &scale, &angle, &strength;
};
static void look_rows(Layer &l, LookEdit &k, const std::string &indent = "") {
    auto row = [&](const char *name) { field((indent + name).c_str()); };
    std::string material = k.material, pattern = k.pattern;
    row("base");
    bool kind = choose("##base", "none (pattern on bare skin)", l.materials, material);
    row("base color");
    ImGui::ColorEdit3("##colour", k.colour);
    row("denier");
    ImGui::SliderFloat("##denier", &k.denier, 5, 120, "%.0f", ImGuiSliderFlags_AlwaysClamp);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("How dense the base fabric is: thin and see-through to opaque.");
    row("gloss");
    ImGui::SliderFloat("##gloss", &k.gloss, 0, 3, "%.2f", ImGuiSliderFlags_AlwaysClamp);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("How glossy: the base's own level at first (about the game's own costumes); past it, glossier.");
    row("pattern");
    kind = choose("##pattern", "none (plain)", l.patterns, pattern) || kind;
    if (kind)
        set_kind(l, material, pattern, k.material, k.pattern, k.denier, k.gloss); // ignored when both would be none
    row("pattern color");
    ImGui::Checkbox("##two", &k.twoColours);
    flow(60);
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::BeginDisabled(!k.twoColours);
    ImGui::ColorEdit3("##motif", k.twoColours ? k.motif : k.colour);
    ImGui::EndDisabled();
    bool laid = !k.pattern.empty() && tiled(l.dataFolder); // laid from the library: any size and angle
    if (!k.pattern.empty() && details("pattern details")) {
        if (laid) {
            row("pattern size");
            ImGui::SliderFloat("##size", &k.scale, 0.25f, 4, "%.2fx", ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_Logarithmic);
            row("pattern angle");
            ImGui::SliderFloat("##angle", &k.angle, -90, 90, "%.0f deg", ImGuiSliderFlags_AlwaysClamp);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("0 and +-90 wrap around the leg seamlessly; other angles meet at the back.");
        }
        row("pattern strength");
        ImGui::SliderFloat("##strength", &k.strength, 0, 2, "%.2fx", ImGuiSliderFlags_AlwaysClamp);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("How dense the pattern is: 0 hides it, 1 as the pattern has it, 2 twice as dense.");
        ImGui::TreePop();
    }
    if (laid)
        k.scale = std::round(k.scale * 20) / 20, k.angle = std::round(k.angle);
    else
        k.scale = 1, k.angle = 0;
    k.strength = k.pattern.empty() ? 1 : std::round(k.strength * 20) / 20;
}
// The covered hands' own look: off, they follow the body's (its own or the legs'); on, a base, pattern and colours
// of their own, starting from the body's as it is now.
static void glove_look_rows(Layer &l) {
    auto &glove = l.edit.gloveLook;
    field("glove look");
    if (ImGui::Checkbox("own look##glovelook", &glove.own) && glove.own) {
        const auto &body = l.edit.bodyLook;
        bool own = body.own;
        glove.material = own ? body.material : l.edit.material, glove.pattern = own ? body.pattern : l.edit.pattern;
        glove.denier = own ? body.denier : l.edit.denier, glove.gloss = own ? body.gloss : l.edit.gloss;
        glove.scale = own ? body.scale : l.edit.scale, glove.angle = own ? body.angle : l.edit.angle, glove.strength = own ? body.strength : l.edit.strength;
        memcpy(l.gloveColour, own ? l.bodyColour : l.editColour, sizeof l.gloveColour);
        memcpy(l.gloveMotif, own ? l.bodyMotif : l.editMotif, sizeof l.gloveMotif);
        l.gloveTwo = own ? l.bodyTwo : l.twoColours;
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("The covered hands in a base, pattern and colors of their own (none: no pattern); off, they follow the body.\n"
                          "With gloves it is the whole glove, up the arm to its hemmed top; with the sleeves joined to the hands\n"
                          "it starts at the wrist.");
    if (!glove.own)
        return;
    ImGui::PushID("glove"); // its rows' names are the legs'
    LookEdit k{glove.material, glove.pattern, l.gloveColour, l.gloveMotif, l.gloveTwo, glove.denier, glove.gloss, glove.scale, glove.angle, glove.strength};
    look_rows(l, k, "  ");
    ImGui::PopID();
}

void stockings_draw(const Character &ch, const Costume &co) {
    Layer *l = find_layer(ch.name, co.name);
    if (!l || co.shuffle) return;
    ImGui::PushID("stockings");
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    bool open = ImGui::TreeNode(l->spec.empty() ? "Stockings (off)###stockings" : "Stockings (on)###stockings");
    ImGui::TableNextColumn();
    if (!l->compatible)
        ImGui::TextDisabled("Unavailable for this mod (model/UV or texture mismatch).");
    else if (l->status[0])
        ImGui::TextWrapped("%s", l->status);
    if (open) {
        ImGui::BeginDisabled(!l->compatible || job.state != JobIdle);
        LookEdit legs{l->edit.material, l->edit.pattern, l->editColour, l->editMotif, l->twoColours, l->edit.denier, l->edit.gloss,
                  l->edit.scale, l->edit.angle, l->edit.strength};
        look_rows(*l, legs);
        if (!l->cuts.empty()) {
            field("cut");
            if (choose("##cut", "tights", l->cuts, l->edit.cut))
                l->edit.cutValues.clear(); // another cut's numbers
            if (!l->edit.cut.empty() && tiled(l->dataFolder) && details("cut details")) {
                cut_details(*l);
                ImGui::TreePop();
            }
            if (!l->edit.cut.empty()) { // the band, garter straps and pieces in colours of their own
                field("cut colors");
                if (ImGui::Checkbox("own colors##parts", &l->edit.partColours) && l->edit.partColours)
                    for (auto &part : l->edit.parts) // starting from the pattern colour they had
                        for (int i = 0; i < 3; i++)
                            part[i] = (uint8_t)((l->twoColours ? l->editMotif : l->editColour)[i] * 255 + 0.5f);
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("The cut's band, garter straps and clasps or bows each in a color of its own, instead of the pattern color.");
                if (l->edit.partColours) {
                    const char *names[3] = {"band", "straps", "clasp / bow"};
                    for (int k = 0; k < 3; k++) {
                        field(("  " + std::string(names[k])).c_str());
                        float c[3] = {l->edit.parts[k][0] / 255.0f, l->edit.parts[k][1] / 255.0f, l->edit.parts[k][2] / 255.0f};
                        ImGui::PushID(k);
                        if (ImGui::ColorEdit3("##part", c))
                            for (int i = 0; i < 3; i++)
                                l->edit.parts[k][i] = (uint8_t)(c[i] * 255 + 0.5f);
                        ImGui::PopID();
                    }
                }
            } else
                l->edit.partColours = false;
        } else
            l->edit.cutValues.clear(), l->edit.partColours = false;
        if (foot_choice(*l) || feet_choice(*l)) {
            field("feet");
            const char *kinds[2] = {"footed", "footless"};
            int footless = l->edit.footless;
            ImGui::SetNextItemWidth(-FLT_MIN);
            if (ImGui::Combo("##feet", &footless, kinds, 2))
                l->edit.footless = footless == 1;
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip(feet_choice(*l) ? "Footed covers the whole foot, toes and sole too, under the sandal straps; footless stops at the ankle."
                                                  : "Footed covers the foot; footless stops at the ankle in a hem.");
        } else {
            l->edit.footless = false;
            off_reason("feet", l->feetOff); // a mod whose feet the stocking's feet do not fit: why
        }
        if (body_choice(*l)) { // the same look over the body too
            field("body");
            const char *kinds[3] = {"legs only", "sleeveless", "with sleeves"};
            ImGui::SetNextItemWidth(-FLT_MIN);
            ImGui::Combo("##body", &l->edit.body, kinds, 3);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("The stocking goes on over the body too (not the head): without or with its arms.");
            neckline_rows(l->edit);
            bool ownArmholes = l->edit.body == 1 && !stocking_neckline::kKinds[l->edit.neckline].sleeves;
            if (l->edit.body == 1 && !ownArmholes) {
                field("armhole");
                ImGui::SliderFloat("##armhole", &l->edit.armhole, -0.5f, 6, "%.1f", ImGuiSliderFlags_AlwaysClamp);
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("Where it ends at the shoulder: 0 at the armhole, more runs on down the arm as a cap sleeve.");
                l->edit.armhole = std::round(l->edit.armhole * 10) / 10;
            } else if (l->edit.body == 2) {
                field("sleeve length");
                ImGui::SliderFloat("##sleeve", &l->edit.sleeveLength, 0.1f, 1, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("How much of the arm the sleeves cover: 1 to the wrists.");
                l->edit.sleeveLength = std::round(l->edit.sleeveLength * 20) / 20;
            }
            bool whole = stocking_whole_sleeves(l->edit);
            if (l->edit.body && (whole ? hands_choice(*l) : glove_choice(*l))) { // the hands too: joined to the sleeves, or gloves
                field("hands");
                const char *kinds[2] = {"bare", "covered"};
                int hands = l->edit.hands;
                ImGui::SetNextItemWidth(-FLT_MIN);
                if (ImGui::Combo("##hands", &hands, kinds, 2))
                    l->edit.hands = hands == 1;
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip(whole ? "Covered: the sleeves go on over the hands and fingers without a seam; bare: they end at the wrists in a hem.\n"
                                              "Painted nails are covered too; nails of their own (Excella's) stay on top."
                                            : "Covered: gloves over the hands and fingers, hemmed at the top; the arm between the sleeve and the glove stays bare.\n"
                                              "Painted nails are covered too; nails of their own (Excella's) stay on top.");
                if (!whole && l->edit.hands) { // gloves: how far up the arm they reach
                    field("glove length");
                    ImGui::SliderFloat("##glovelength", &l->edit.gloveLength, stocking_glove::kLow, stocking_glove::kHigh, "%.2f",
                                       ImGuiSliderFlags_AlwaysClamp);
                    if (ImGui::IsItemHovered())
                        ImGui::SetTooltip("How far up the arm the gloves reach: 0 at the wrist, 0.5 about the elbow, 1 to just below the sleeve\n"
                                          "(or the armhole). A bare gap always stays between the sleeve and the glove.");
                    l->edit.gloveLength = std::round(l->edit.gloveLength * 20) / 20;
                }
                if (l->edit.hands)
                    glove_look_rows(*l);
            } else
                l->edit.hands = false;
            if (!l->edit.hands)
                l->edit.gloveLook.own = false;
            if (l->edit.body) {
                field("hem height");
                ImGui::SliderFloat("##hemsize", &l->edit.hemSize, 0.1f, 2, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("The hems along the neckline, where the sleeves end and at the gloves' tops: how tall.");
                field("hem density");
                ImGui::SliderFloat("##hemdensity", &l->edit.hemDensity, 0, 1, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                l->edit.hemSize = std::round(l->edit.hemSize * 20) / 20, l->edit.hemDensity = std::round(l->edit.hemDensity * 20) / 20;
            }
            auto &own = l->edit.bodyLook;
            if (l->edit.body) {
                field("body look");
                if (ImGui::Checkbox("own look##bodylook", &own.own) && own.own) { // from the legs' look as it is now
                    own.material = l->edit.material, own.pattern = l->edit.pattern, own.denier = l->edit.denier, own.gloss = l->edit.gloss;
                    own.scale = l->edit.scale, own.angle = l->edit.angle, own.strength = l->edit.strength;
                    memcpy(l->bodyColour, l->editColour, sizeof l->bodyColour), memcpy(l->bodyMotif, l->editMotif, sizeof l->bodyMotif);
                    l->bodyTwo = l->twoColours;
                }
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("The body in a base, pattern and colors of its own; off, it follows the legs.");
            }
            if (l->edit.body && own.own) {
                ImGui::PushID("body"); // its rows' names are the legs'
                LookEdit body{own.material, own.pattern, l->bodyColour, l->bodyMotif, l->bodyTwo, own.denier, own.gloss, own.scale, own.angle, own.strength};
                look_rows(*l, body, "  ");
                ImGui::PopID();
            }
        } else {
            l->edit.body = 0;
            off_reason("body", l->bodyOff);
        }
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TableNextColumn();
        std::string want = edited(*l);
        ImGui::BeginDisabled(want == l->spec);
        bool apply = ImGui::Button(l->spec.empty() ? "Put on" : "Apply");
        ImGui::EndDisabled();
        flow(button_width("Random"));
        if (ImGui::Button("Random")) {
            randomise(*l);
            want = edited(*l), apply = true;
        }
        flow(button_width("Take off"));
        ImGui::BeginDisabled(l->spec.empty());
        bool off = ImGui::Button("Take off");
        ImGui::EndDisabled();
        flow(button_width("Clear cache"));
        if (ImGui::Button("Clear cache"))
            snprintf(l->status, sizeof l->status, "%s", clear_looks().c_str());
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Removes the generated stockings of every costume but the ones worn now; they are made again when chosen.\n"
                              "Each costume keeps its presets' stockings and the last unsaved one by itself.");
        ImGui::EndDisabled();
        if (apply || off) {
            bool was = !l->spec.empty();
            set_spec(*l, off ? "" : want);
            if (was != !l->spec.empty()) {
                if (stockings_toggle_reselects(ch.name, co.name, !l->spec.empty(), !figures_shown().empty()))
                    wardrobe_refresh(ch, co);
                else
                    wardrobe_redirect(co); // the next load takes the archive for the new state; nothing reloads now
            }
        }
        ImGui::TreePop(); // after the rows: the tree's indent is what sets the labels in
    }
    if (job.state == JobRunning && job.layerKey == layer_key(*l))
        ImGui::OpenPopup("Generating stockings");
    if (ImGui::BeginPopupModal("Generating stockings", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) {
        ImGui::ProgressBar(job.progress / 100.0f, ImVec2(210, 0));
        if (job.state != JobRunning)
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    ImGui::PopID();
}
