// The panel: its key, opening and closing it, and the Wardrobe tab's choices (the Figure tab is figures.cpp's).
#include <windows.h>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "imgui.h"
#include "lang.h"
#include "names.h"
#include "ui_flow.h"
#include "wardrobe.h"

unsigned panelKey = VK_F8;
static char panelKeyName[32] = "F8";
static const char *const kLanguages[] = {"auto", "en", "ko"};
static int language = 0; // of kLanguages
// On the character select screen: the mod before or after the one worn.
static struct StepKey {
    const char *setting;
    int step;
    char name[8];
    unsigned key; // 0: off
} stepKeys[] = {{"PreviousModKey", -1, "-", VK_OEM_MINUS}, {"NextModKey", 1, "=", VK_OEM_PLUS}};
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
    static const struct {
        char sign;
        unsigned key;
    } kSigns[] = {{'-', VK_OEM_MINUS}, {'=', VK_OEM_PLUS}, {'[', VK_OEM_4}, {']', VK_OEM_6}, {',', VK_OEM_COMMA}, {'.', VK_OEM_PERIOD}};
    for (const auto &s : kSigns)
        if (name[0] == s.sign && !name[1])
            return s.key;
    return 0;
}
void load_settings() {
    char key[32];
    GetPrivateProfileStringA("Keys", "PanelKey", "F8", key, sizeof key, iniPath);
    if (unsigned vk = parse_key(key)) {
        panelKey = vk;
        snprintf(panelKeyName, sizeof panelKeyName, "%s", key);
    } else
        log_line("Invalid PanelKey; F8 used");
    for (StepKey &k : stepKeys) {
        GetPrivateProfileStringA("Keys", k.setting, k.name, key, sizeof key, iniPath);
        const bool off = !_stricmp(key, "off");
        const unsigned vk = off ? 0 : parse_key(key);
        if (off || vk)
            k.key = vk, snprintf(k.name, sizeof k.name, "%.7s", key);
        else
            log_line((std::string("Invalid ") + k.setting + "; " + k.name + " used").c_str());
    }
    GetPrivateProfileStringA("Panel", "Language", "auto", key, sizeof key, iniPath);
    for (int i = 0; i < 3; i++)
        if (!_stricmp(key, kLanguages[i]))
            language = i;
}

// ---- Opening and closing ----
void close_panel() { InterlockedExchange(&panel, 0); }
bool capturing() { return panel && gameWindow && GetForegroundWindow() == gameWindow; }
static void follow_language() {
    korean = koreanFont && (language == 2 || (language == 0 && PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_KOREAN));
}
static std::string shown_costume(const std::string &name) { return tr(costume_label(name).c_str()); }
static std::string shown_character(const std::string &name) { return tr(character_label(name).c_str()); }
static std::string shown_mod(const std::string &name) { return lower(name) == "original" ? tr("original") : utf8(name); }

// ---- The mod keys of the character select screen ----
static std::string noteText; // what the keys chose, shown for a moment (render thread)
static DWORD noteAt;
bool note_showing() { return !noteText.empty() && GetTickCount() - noteAt < 2500; }
void draw_note() {
    ImGui::SetNextWindowPos(ImVec2(ImGui::GetIO().DisplaySize.x * 0.5f, 40), ImGuiCond_Always, ImVec2(0.5f, 0));
    ImGui::Begin("##note", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
    ImGui::TextUnformatted(noteText.c_str());
    ImGui::End();
}
// The entry before or after the one worn in the Mod list (without "(shuffle)") of the costume the select screen shows.
static void step_mod(int step) {
    const std::string costume = select_screen_costume();
    for (Character &ch : tree)
        for (Costume &co : ch.costumes) {
            if (costume.empty() || lower(co.name) != costume)
                continue;
            follow_language(); // the panel may not have been opened yet
            const size_t count = co.variants.size(), next = step_choice((size_t)co.selected, count, step);
            noteText = shown_character(ch.name) + ", " + shown_costume(co.name) + ": ";
            noteAt = GetTickCount();
            if (count < 2)
                return void(noteText += tr("no other mod"));
            select_variant(ch, co, (int)next);
            noteText += shown_mod(co.variants[next].name) + "  (" + std::to_string(next + 1) + "/" + std::to_string(count) + ")";
            return;
        }
}
static void poll_step_keys() {
    static bool held[2];
    for (int i = 0; i < 2; i++) {
        const bool pressed = stepKeys[i].key && (GetAsyncKeyState(stepKeys[i].key) & 0x8000);
        if (pressed && !held[i] && GetForegroundWindow() == gameWindow && !(panel && ImGui::GetIO().WantTextInput))
            step_mod(stepKeys[i].step);
        held[i] = pressed;
    }
}
void poll_keys() {
    poll_step_keys();
    static bool down = false;
    bool now = !!(GetAsyncKeyState(panelKey) & 0x8000);
    const bool letter = panel && !(panelKey >= VK_F1 && panelKey <= VK_F24) && ImGui::GetIO().WantTextInput; // of a name typed here
    if (now && !down && !letter && GetForegroundWindow() == gameWindow) {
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
    panel_row(tr("Character"));
    if (ImGui::BeginCombo("##character", shown_character(ch->name).c_str())) {
        for (Character &c : tree) {
            int total = 0;
            for (const Costume &k : c.costumes)
                total += added_variants(k);
            snprintf(label, sizeof label, "%s (%d)", shown_character(c.name).c_str(), total);
            if (ImGui::Selectable(label, &c == ch) && &c != ch)
                remember_panel("Character", c.name, panelCharacter), ch = &c, co = &c.costumes[0];
        }
        ImGui::EndCombo();
    }
    panel_row(tr("Costume"));
    if (ImGui::BeginCombo("##costume", shown_costume(co->name).c_str())) {
        for (Costume &c : ch->costumes) {
            snprintf(label, sizeof label, "%s (%d)", shown_costume(c.name).c_str(), added_variants(c));
            if (ImGui::Selectable(label, &c == co) && &c != co)
                remember_panel("Costume", c.name, panelCostume), co = &c;
        }
        ImGui::EndCombo();
    }
    ImGui::PushID(ch->name.c_str());
    ImGui::PushID(co->name.c_str());
    panel_row(tr("Mod"));
    int follows = plain_follows(*ch, *co); // Plain at original wearing the selected BSAA mod's Plain archive
    std::string shown = follows >= 0 ? "from BSAA: " + co->variants[follows].name : shown_mod(co->variants[co->selected].name);
    if (co->shuffle) { // with the mod its last draw gave
        const std::string drawn = shuffle_worn(ch->name + "/" + co->name);
        shown = kShuffle + (drawn.empty() ? "" : ": " + shown_mod(drawn));
    }
    ImGui::SetNextItemWidth(-(button_width(tr("Rescan")) + ImGui::GetStyle().ItemSpacing.x));
    tall_list();
    if (ImGui::BeginCombo("##variant", shown.c_str())) {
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
                    ImGui::SetTooltip("%s", tr("Included in (shuffle). Untick to leave it out."));
                ImGui::SameLine();
            } else if (ticks) {
                ImGui::Dummy(ImVec2(ImGui::GetFrameHeight(), 0));
                ImGui::SameLine();
            }
            if (ImGui::Selectable(shown_mod(co->variants[i].name).c_str(), !co->shuffle && i == co->selected) &&
                (co->shuffle || i != co->selected)) // Plain's choices are costumes: named as the game does
                select_variant(*ch, *co, i);
            show_chosen(!co->shuffle && i == co->selected);
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    const bool again = ImGui::Button(tr("Rescan"));
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", tr("Looks for new or changed mods again."));
    presets_draw(costumeRoot, *ch, *co);
    body_shape_draw(*ch, *co);
    stockings_draw(*ch, *co);
    parts_draw(*ch, *co);
    tints_draw(*ch, *co);
    glasses_draw(*ch, *co);
    clothes_draw(*ch, *co);
    ImGui::PopID();
    ImGui::PopID();
    ImGui::EndTable();
    if (again) // last: it makes the tree anew
        rescan_costumes();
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
    settings_row(tr("Version"));
    ImGui::TextUnformatted(kVersion);
    settings_row(tr("Log"));
    std::string log = iniPath;
    ImGui::TextWrapped("%s", (log.substr(0, log.find_last_of('\\') + 1) + "RERev.Wardrobe.log").c_str());
    settings_row(tr("Language"));
    ImGui::SetNextItemWidth(fit(160));
    const char *names[] = {T("Windows language", "Windows 언어"), "English", koreanFont ? "한국어" : "Korean (no Korean font)"};
    if (ImGui::Combo("##language", &language, names, 3))
        WritePrivateProfileStringA("Panel", "Language", kLanguages[language], iniPath);
    settings_row(tr("Mod keys"));
    ImGui::TextWrapped(tr("%s and %s: the previous and the next mod on the character select screen"), stepKeys[0].name, stepKeys[1].name);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", tr("[Keys] PreviousModKey and NextModKey in RERev.Wardrobe.ini change them; off turns one off."));
    settings_row(tr("Panel key"));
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
        ImGui::SetTooltip("%s", tr("F1-F24 or a single letter or digit; Enter applies it."));
    uint64_t bytes = 0, limit = 0;
    unsigned files = 0;
    cache_info(bytes, files, limit);
    settings_row(tr("Cache"));
    ImGui::Text(tr("%llu MB in %u files (Wardrobe\\_cache)"), (unsigned long long)(bytes >> 20), files);
    settings_row(tr("Cache limit"));
    static int mb = -1;
    if (mb < 0)
        mb = (int)(limit >> 20);
    ImGui::SetNextItemWidth(fit(110));
    ImGui::InputInt("MB##limit", &mb, 512, 1024);
    if (ImGui::IsItemDeactivatedAfterEdit())
        cache_set_limit(mb < 0 ? (mb = 0) : mb);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", tr("Costumes Wardrobe made over this are deleted, least recently used first. 0: no limit."));
    settings_row("");
    if (ImGui::Button(tr("Clear cache")))
        cache_clear();
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", tr("Deletes every cache file the game is not using now; they are made again when needed."));
    std::string status = cache_status();
    if (!status.empty()) {
        flow(ImGui::CalcTextSize(status.c_str()).x);
        ImGui::TextWrapped("%s", status.c_str());
    }
    ImGui::EndTable();
}
void draw_panel() {
    follow_language();
    ImGui::SetNextWindowPos(ImVec2(20, 20), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(460, 520), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSizeConstraints(ImVec2(280, 120), ImVec2(FLT_MAX, FLT_MAX)); // resizable; a longer panel scrolls
    bool open = true;
    if (ImGui::Begin(kVersion, &open, ImGuiWindowFlags_NoCollapse)) {
        ImGui::PushTextWrapPos(0); // every text wraps at its column or the window's edge
        if (tree.empty())
            ImGui::TextWrapped("%s", tr("No costumes found. Put each costume mod in its own folder: Wardrobe\\<character>\\<costume>\\<mod name>\\ (see the README)."));
        else if (ImGui::BeginTabBar("tabs")) {
            std::string jumpCharacter, jumpCostume; // the Figure tab's "edit its costume"
            bool jump = figures_take_jump(jumpCharacter, jumpCostume);
            if (jump)
                remember_panel("Character", jumpCharacter, panelCharacter), remember_panel("Costume", jumpCostume, panelCostume);
            if (ImGui::BeginTabItem(tr("Wardrobe###wardrobe"), nullptr, jump ? ImGuiTabItemFlags_SetSelected : 0)) {
                draw_choices();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(tr("Settings###settings"))) {
                draw_settings();
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        ImGui::Separator();
        if (liveStatus[0])
            ImGui::TextWrapped("%s", liveStatus);
        ImGui::TextDisabled("%s", tr("In gameplay, model changes appear on the next costume load."));
        EnterCriticalSection(&redirectLock);
        if (lastLoad[0])
            ImGui::TextDisabled(tr("Last loaded: %s (%lu s ago)"), load_label(lastLoad).c_str(), (GetTickCount() - lastLoadTick) / 1000);
        LeaveCriticalSection(&redirectLock);
        ImGui::TextDisabled(tr("%s closes this panel. Keyboard and mouse go to the game while the mouse is off the panel."), panelKeyName);
        ImGui::PopTextWrapPos();
        grow_window();
    }
    ImGui::End();
    if (!open)
        close_panel();
}
