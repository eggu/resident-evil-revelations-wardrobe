// The panel: its key, opening and closing it, and the Wardrobe tab's choices (the Figure tab is figures.cpp's).
#include <windows.h>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include "imgui.h"
#include "names.h"
#include "ui_flow.h"
#include "wardrobe.h"

unsigned panelKey = VK_F9;
static char panelKeyName[32] = "F9";
LONG panel = 0;

// ---- Settings ----
static unsigned parse_key(const char *name) {
    if ((name[0] == 'F' || name[0] == 'f') && name[1]) {
        int n = atoi(name + 1);
        if (n >= 1 && n <= 24)
            return VK_F1 + n - 1;
    }
    if (name[0] && !name[1] && isalnum((unsigned char)name[0]))
        return (unsigned)toupper((unsigned char)name[0]);
    return 0;
}
void load_settings() {
    char key[32];
    GetPrivateProfileStringA("Keys", "PanelKey", "F9", key, sizeof key, iniPath);
    if (unsigned vk = parse_key(key)) {
        panelKey = vk;
        snprintf(panelKeyName, sizeof panelKeyName, "%s", key);
    } else
        log_line("Invalid PanelKey; F9 used");
}

// ---- Opening and closing ----
void close_panel() { InterlockedExchange(&panel, 0); }
bool capturing() { return panel && gameWindow && GetForegroundWindow() == gameWindow; }
void poll_keys() {
    static bool down = false;
    bool now = !!(GetAsyncKeyState(panelKey) & 0x8000);
    if (now && !down && GetForegroundWindow() == gameWindow) {
        if (!panel) { // pick up folders added while the game runs, only when the tree changed (a scan reads every mod)
            uint64_t signature = costumes_signature();
            if (signature != scannedTree) {
                DWORD start = GetTickCount();
                scan_costumes();
                scannedTree = signature;
                char line[64];
                snprintf(line, sizeof line, "Costumes rescanned in %lu ms", GetTickCount() - start);
                log_line(line);
            }
        }
        InterlockedExchange(&panel, !panel);
    }
    down = now;
}

// ---- Panel ----
// Character, costume, mod and preset are chosen at the top; the sections under them edit the chosen costume's look.
static std::string panelCharacter, panelCostume; // [Panel] in the INI
static void panel_row(const char *label) {
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(-FLT_MIN);
}
static void remember_panel(const char *key, const std::string &value, std::string &field) {
    field = value;
    WritePrivateProfileStringA("Panel", key, value.c_str(), iniPath);
}
static void draw_choices() {
    static bool loaded = false;
    if (!loaded) {
        char text[128];
        GetPrivateProfileStringA("Panel", "Character", "", text, sizeof text, iniPath), panelCharacter = text;
        GetPrivateProfileStringA("Panel", "Costume", "", text, sizeof text, iniPath), panelCostume = text;
        loaded = true;
    }
    Character *ch = &tree[0];
    for (Character &c : tree)
        if (c.name == panelCharacter)
            ch = &c;
    Costume *co = &ch->costumes[0];
    for (Costume &c : ch->costumes)
        if (c.name == panelCostume)
            co = &c;
    if (!ImGui::BeginTable("wardrobe", 2, ImGuiTableFlags_SizingFixedFit))
        return;
    // A set width, and no clipping: the editors' labels in this column may run on.
    ImGui::TableSetupColumn("label", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoClip, 135);
    ImGui::TableSetupColumn("control", ImGuiTableColumnFlags_WidthStretch);
    char label[160];
    panel_row("Character");
    if (ImGui::BeginCombo("##character", character_label(ch->name).c_str())) {
        for (Character &c : tree) {
            int total = 0;
            for (const Costume &k : c.costumes)
                total += added_variants(k);
            snprintf(label, sizeof label, "%s (%d)", character_label(c.name).c_str(), total);
            if (ImGui::Selectable(label, &c == ch) && &c != ch)
                remember_panel("Character", c.name, panelCharacter), ch = &c, co = &c.costumes[0];
        }
        ImGui::EndCombo();
    }
    panel_row("Costume");
    if (ImGui::BeginCombo("##costume", costume_label(co->name).c_str())) {
        for (Costume &c : ch->costumes) {
            snprintf(label, sizeof label, "%s (%d)", costume_label(c.name).c_str(), added_variants(c));
            if (ImGui::Selectable(label, &c == co) && &c != co)
                remember_panel("Costume", c.name, panelCostume), co = &c;
        }
        ImGui::EndCombo();
    }
    ImGui::PushID(ch->name.c_str());
    ImGui::PushID(co->name.c_str());
    panel_row("Mod");
    int follows = plain_follows(*ch, *co); // Plain at original wearing the selected BSAA mod's Plain archive
    std::string shown = follows >= 0 ? "from BSAA: " + co->variants[follows].name : co->variants[co->selected].name;
    if (ImGui::BeginCombo("##variant", co->shuffle ? kShuffle : shown.c_str())) {
        if (added_variants(*co) >= 1 && ImGui::Selectable(kShuffle, co->shuffle) && !co->shuffle) // original and at least one mod
            select_variant(*ch, *co, -1);
        bool ticks = added_variants(*co) >= 1; // a tick before each variant (shuffle) can draw: off leaves it out
        for (int i = 0; i < (int)co->variants.size(); i++) {
            ImGui::PushID(i);
            if (ticks && shuffle_eligible(co->variants[i])) {
                bool in = !co->variants[i].noShuffle;
                if (ImGui::Checkbox("##inShuffle", &in))
                    set_in_shuffle(*ch, *co, i, in);
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("Included in (shuffle). Untick to leave it out.");
                ImGui::SameLine();
            } else if (ticks) {
                ImGui::Dummy(ImVec2(ImGui::GetFrameHeight(), 0));
                ImGui::SameLine();
            }
            if (ImGui::Selectable(co->variants[i].name.c_str(), !co->shuffle && i == co->selected) &&
                (co->shuffle || i != co->selected)) // Plain's choices are costumes: named as the game does
                select_variant(*ch, *co, i);
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    presets_draw(costumeRoot, *ch, *co);
    stockings_draw(*ch, *co);
    parts_draw(*ch, *co);
    tints_draw(*ch, *co);
    glasses_draw(*ch, *co);
    clothes_draw(*ch, *co);
    ImGui::PopID();
    ImGui::PopID();
    ImGui::EndTable();
}
// The Settings tab: the mod itself (version, log, panel key) and its caches.
static void settings_row(const char *label) {
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    ImGui::TableNextColumn();
}
static void draw_settings() {
    if (!ImGui::BeginTable("settings", 2, ImGuiTableFlags_SizingFixedFit))
        return;
    ImGui::TableSetupColumn("label", ImGuiTableColumnFlags_WidthFixed, 135);
    ImGui::TableSetupColumn("control", ImGuiTableColumnFlags_WidthStretch);
    settings_row("Version");
    ImGui::TextUnformatted(kVersion);
    settings_row("Log");
    std::string log = iniPath;
    ImGui::TextWrapped("%s", (log.substr(0, log.find_last_of('\\') + 1) + "RERev.Wardrobe.log").c_str());
    settings_row("Panel key");
    static char key[8] = "";
    if (!key[0])
        snprintf(key, sizeof key, "%s", panelKeyName);
    ImGui::SetNextItemWidth(fit(60));
    if (ImGui::InputText("##panelkey", key, sizeof key, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CharsUppercase) || ImGui::IsItemDeactivatedAfterEdit()) {
        if (unsigned vk = parse_key(key)) {
            panelKey = vk;
            snprintf(panelKeyName, sizeof panelKeyName, "%s", key);
            WritePrivateProfileStringA("Keys", "PanelKey", key, iniPath);
            log_line((std::string("Panel key set to ") + key).c_str());
        } else
            snprintf(key, sizeof key, "%s", panelKeyName);
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("F1-F24 or a single letter or digit; Enter applies it.");
    uint64_t bytes = 0, limit = 0;
    unsigned files = 0;
    cache_info(bytes, files, limit);
    settings_row("Cache");
    ImGui::Text("%llu MB in %u files (Wardrobe\\_cache)", (unsigned long long)(bytes >> 20), files);
    settings_row("Cache limit");
    static int mb = -1;
    if (mb < 0)
        mb = (int)(limit >> 20);
    ImGui::SetNextItemWidth(fit(110));
    ImGui::InputInt("MB##limit", &mb, 512, 1024);
    if (ImGui::IsItemDeactivatedAfterEdit())
        cache_set_limit(mb < 0 ? (mb = 0) : mb);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Composed archives (figures, cutscenes, Plain, swaps) over this are deleted, least recently used first. 0: no limit.");
    settings_row("");
    if (ImGui::Button("Clear cache"))
        cache_clear();
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Deletes every cache file the game is not using now; they are made again when needed.");
    std::string status = cache_status();
    if (!status.empty()) {
        flow(ImGui::CalcTextSize(status.c_str()).x);
        ImGui::TextWrapped("%s", status.c_str());
    }
    ImGui::EndTable();
}
void draw_panel() {
    ImGui::SetNextWindowPos(ImVec2(20, 20), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(460, 520), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSizeConstraints(ImVec2(280, 120), ImVec2(FLT_MAX, FLT_MAX)); // resizable; a longer panel scrolls
    bool open = true;
    if (ImGui::Begin(kVersion, &open, ImGuiWindowFlags_NoCollapse)) {
        ImGui::PushTextWrapPos(0); // every text wraps at its column or the window's edge
        if (tree.empty())
            ImGui::TextWrapped("No costumes found. Put each costume mod in its own folder: Wardrobe\\<character>\\<costume>\\<mod name>\\ (see the README).");
        else if (ImGui::BeginTabBar("tabs")) {
            std::string jumpCharacter, jumpCostume; // the Figure tab's "edit its costume"
            bool jump = figures_take_jump(jumpCharacter, jumpCostume);
            if (jump)
                remember_panel("Character", jumpCharacter, panelCharacter), remember_panel("Costume", jumpCostume, panelCostume);
            if (ImGui::BeginTabItem("Wardrobe", nullptr, jump ? ImGuiTabItemFlags_SetSelected : 0)) {
                draw_choices();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Settings")) {
                draw_settings();
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        ImGui::Separator();
        if (liveStatus[0])
            ImGui::TextWrapped("%s", liveStatus);
        ImGui::TextDisabled("In gameplay, model changes appear on the next costume load.");
        EnterCriticalSection(&redirectLock);
        if (lastLoad[0])
            ImGui::TextDisabled("Last loaded: %s (%lu s ago)", load_label(lastLoad).c_str(), (GetTickCount() - lastLoadTick) / 1000);
        LeaveCriticalSection(&redirectLock);
        ImGui::TextDisabled("%s closes this panel. Keyboard and mouse go to the game while the mouse is off the panel.", panelKeyName);
        ImGui::PopTextWrapPos();
    }
    ImGui::End();
    if (!open)
        close_panel();
}
