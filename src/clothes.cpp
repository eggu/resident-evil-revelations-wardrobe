// Developer option: hides a costume's garments (garments.h) so the body stocking's neckline can be checked in game.
// Off unless RE5.Wardrobe.ini has [Dev] HideClothes=1; then the costume's panel shows a "Hide top/bottom/dress" row
// under the glasses, kept in [Hide clothes]. It works as the glasses do: the live model's indices now, the redirected
// archive from the next load, a shown figure wearing the costume loaded again.
#include <windows.h>
#include "imgui.h"
#include "stockings_state.h"
#include "figure_flow.h"
#include "wardrobe.h"

static bool developer() {
    char text[16];
    GetPrivateProfileStringA("Dev", "HideClothes", "", text, sizeof text, iniPath);
    return garments::enabled(text);
}
void read_clothes(Layer &l) {
    l.clothesRules.clear(), l.clothes = l.hideClothes = 0;
    if (!developer())
        return;
    l.clothesRules = garments::rules_for(l.character, l.costume);
    l.clothes = garments::available(l.clothesRules);
    char text[64];
    GetPrivateProfileStringA("Hide clothes", layer_key(l).c_str(), "", text, sizeof text, iniPath);
    l.hideClothes = garments::parse(text) & l.clothes;
}
static Layer *clothes_layer(const std::string &character, const std::string &costume) {
    for (Layer &l : layers)
        if (l.character == character && l.costume == costume && l.clothes)
            return &l;
    return nullptr;
}
void clothes_draw(const Character &ch, const Costume &co) {
    Layer *l = clothes_layer(ch.name, co.name);
    if (!l || co.shuffle)
        return;
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Clothes (dev)");
    ImGui::TableNextColumn();
    int before = l->hideClothes;
    bool first = true;
    for (int g = 0; g < 3; g++) {
        if (!(l->clothes & (1 << g)))
            continue;
        if (!first)
            ImGui::SameLine();
        first = false;
        bool hide = l->hideClothes & (1 << g);
        if (ImGui::Checkbox((std::string("Hide ") + garments::kNames[g] + "##clothes").c_str(), &hide))
            l->hideClothes = hide ? l->hideClothes | (1 << g) : l->hideClothes & ~(1 << g);
    }
    if (l->hideClothes != before) {
        l->clothesStatus.clear();
        std::string words = garments::format(l->hideClothes);
        if (!WritePrivateProfileStringA("Hide clothes", layer_key(*l).c_str(), words.empty() ? nullptr : words.c_str(), iniPath))
            log_line("Could not save the clothes");
        wardrobe_redirect(co); // the live model takes it now (stockings_frame)
        // A figure wearing the costume has its own model name: it loads again. Not on Excella's NPC body (figure mode):
        // its archive is not patched, the live model takes the state.
        std::string shown = figures_shown();
        if (!l->figureMode && figure_carries(shown, costume_keys(co), !shown.empty() && figure_shows(shown, ch.name, co.name)))
            figure_reload_request("clothes");
    }
    if (!l->clothesStatus.empty()) {
        ImGui::SameLine();
        ImGui::TextDisabled("%s", l->clothesStatus.c_str());
    }
}
