// Figure lights: the panel's level and per-light rows (strength, colour, direction, presets) and the shown figure's
// live light units, which follow them at once. The figure archives they are made into are figures.cpp's.
#include <windows.h>
#include <algorithm>
#include <array>
#include <map>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "names.h"
#include "imgui.h"
#include "ui_flow.h"
#include "figures_state.h"
#include "MinHook.h"

static void save_light(const std::string &name, const figure_light::Light &l);
// A row of the panel: the figure viewer's light, applied when a figure is opened.
void figures_draw_light() {
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Figure lights");
    ImGui::TableNextColumn();
    int percent = (int)brightness;
    ImGui::SetNextItemWidth(fit(190));
    if (ImGui::SliderInt("##figurelight", &percent, kBrightnessMin, 100, "%d%%", ImGuiSliderFlags_AlwaysClamp))
        InterlockedExchange(&brightness, percent / kBrightnessStep * kBrightnessStep), lightsPending = true;
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        char text[16];
        snprintf(text, sizeof text, "%ld", (long)brightness);
        WritePrivateProfileStringA("Figures", "Brightness", text, iniPath);
    }
    // The lights show when the figure is made again: Apply reloads the shown figure with the level and every light.
    if (figures_lights_live()) { // the lights follow the controls at once: a reset of the level and every light instead of Apply
        lightsPending = false;
        flow(button_width("reset"));
        if (ImGui::Button("reset##lights")) {
            EnterCriticalSection(&lock);
            figure_light::Lights all = lightSettings;
            LeaveCriticalSection(&lock);
            for (const auto &kv : all)
                save_light(kv.first, figure_light::Light());
            InterlockedExchange(&brightness, 100);
            WritePrivateProfileStringA("Figures", "Brightness", "100", iniPath);
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("The level back to 100%% and every light back to as the figure has it.");
        return;
    }
    flow(button_width("apply"));
    if (lightsPending)
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.75f, 0.45f, 0.10f, 1));
    bool apply = ImGui::Button("apply");
    if (lightsPending)
        ImGui::PopStyleColor();
    if (apply && figure_reload_request())
        lightsPending = false, log_line("Figure lights applied: reloading the shown figure");
}
// The shown figure's lights follow the panel at once: each named light of its fig_light is bound to the live light unit
// the scheduler made (uInfiniteLight / uHemiSphereLight by the direction it was made with, uPointLight by its place),
// and every frame its colour (the figure archive's own, times the level and its setting: a light made at 0% comes back)
// and direction are written. Of the viewer's stage lights (units no figure archive names) the one point light that
// reaches the figure is bound too, as "Stage Point" with what it had when bound. Unit layouts (probe of fig44): colour RGB at +0x30 (a hemisphere's ground
// colour at +0x40), an infinite light's direction at +0x40, a hemisphere's at +0x50, a point light's place at +0x40.
//
// The stage lights are the top menu's own (id\jpn\menu\top01\top01_light00 in TitleResource.arc: one InfiniteLight
// 1/0.6/0.6 towards 0.5625 0.6875 0.4593, four PointLights). That scheduler loops (its first point light moves), and
// uScheduler::move (0x45cde0) evaluates every track again whenever its frame advances, so whatever was written at
// Present was back to the archive's values before the next frame was drawn. A figure's scheduler stops at its end and
// writes nothing more, which is why the figure's own lights kept what was written. So the values are also put back
// right after each scheduler's move, into the units of that scheduler's own list only (alive while it moves).
struct LiveLight {
    BYTE *unit = nullptr;
    std::string name, cls;
    bool stage = false;    // the viewer's own light: no level, its colour as bound
    figure_light::Base base; // where it is and its colour(s), unturned and unscaled
};
static std::vector<LiveLight> liveLights; // render thread
static std::string liveFigure;            // the figure they belong to
static unsigned dir_at(const std::string &cls) { return cls == "uHemiSphereLight" ? 0x50 : 0x40; }
static float *unit_dir(const LiveLight &l) { return (float *)(l.unit + dir_at(l.cls)); }

namespace {
struct Kept {
    BYTE *unit;
    figure_light::Live v;
    unsigned dirAt;
};
typedef void(__attribute__((thiscall)) *SchedulerMoveFn)(BYTE *);
const uintptr_t kSchedulerMove = 0x45cde0; // uScheduler::move (vtable 0x10ae544 slot 6)
const unsigned char kSchedulerMoveCode[] = {0x55, 0x8b, 0xec, 0x83, 0xe4, 0xf8, 0x51, 0x56, 0x8b, 0xf1};
const unsigned kEntries = 0x30, kEntryCount = 0x34, kEntryUnit = 8; // its units: entries (0x45e9f0), entry +8 the unit
SchedulerMoveFn schedulerMove;
CRITICAL_SECTION keptLock;
volatile LONG keptCount = 0, hooked = 0;
std::vector<Kept> kept;         // under keptLock: what the bound units are given
std::vector<BYTE *> keptLogged; // under keptLock: schedulers already logged for this binding

void put(const Kept &k) {
    for (int part = 0; part < 2; part++)
        if (k.v.colours & (1 << part))
            memcpy(k.unit + 0x30 + part * 0x10, k.v.colour[part], 12);
    if (k.v.hasDir)
        memcpy(k.unit + k.dirAt, k.v.dir, 12);
}
void __attribute__((thiscall)) scheduler_move(BYTE *s) {
    schedulerMove(s);
    if (!keptCount)
        return; // ponytail: every scheduler of the game passes here; nothing but this read while no figure shows
    BYTE **entries = *(BYTE ***)(s + kEntries);
    unsigned n = *(unsigned *)(s + kEntryCount);
    if (!entries || n > 4096)
        return;
    EnterCriticalSection(&keptLock);
    int done = 0;
    for (unsigned i = 0; i < n; i++) {
        BYTE *unit = entries[i] ? *(BYTE **)(entries[i] + kEntryUnit) : nullptr;
        for (const Kept &k : kept)
            if (unit && k.unit == unit)
                put(k), done++;
    }
    if (done && std::find(keptLogged.begin(), keptLogged.end(), s) == keptLogged.end()) {
        keptLogged.push_back(s);
        char line[160];
        snprintf(line, sizeof line, "Figure lights kept after scheduler %p moves: %d of %d bound lights (thread %lu)", (void *)s, done, (int)kept.size(),
                 GetCurrentThreadId());
        log_line(line);
    }
    LeaveCriticalSection(&keptLock);
}
void install_scheduler_hook() {
    static bool tried = false;
    if (tried)
        return;
    tried = true;
    InitializeCriticalSection(&keptLock);
    bool okay = memory_readable((void *)kSchedulerMove, sizeof kSchedulerMoveCode) && !memcmp((void *)kSchedulerMove, kSchedulerMoveCode, sizeof kSchedulerMoveCode) &&
                MH_CreateHook((void *)kSchedulerMove, (void *)scheduler_move, (void **)&schedulerMove) == MH_OK && MH_EnableHook((void *)kSchedulerMove) == MH_OK;
    InterlockedExchange(&hooked, okay);
    log_line(okay ? "Figure lights: scheduler hook ready (stage lights kept after the menu's scheduler writes them)"
                  : "Figure lights: scheduler hook unavailable (other game version?): stage lights may not follow");
}
// What the bound units are given from now on (empty: nothing).
void set_kept(std::vector<Kept> now) {
    if (!hooked)
        return;
    EnterCriticalSection(&keptLock);
    bool same = now.size() == kept.size() && std::equal(now.begin(), now.end(), kept.begin(), [](const Kept &a, const Kept &b) { return a.unit == b.unit; });
    if (!same)
        keptLogged.clear();
    kept = std::move(now);
    InterlockedExchange(&keptCount, (LONG)kept.size());
    LeaveCriticalSection(&keptLock);
}
} // namespace

static void drop_live() { liveLights.clear(), liveFigure.clear(), set_kept({}); }
static void bind_live_lights(const std::string &figure) {
    install_scheduler_hook();
    drop_live(), liveFigure = figure;
    EnterCriticalSection(&lock);
    std::map<std::string, figure_light::Base> bases = lightBases.count(figure) ? lightBases[figure] : std::map<std::string, figure_light::Base>();
    figure_light::Lights made = madeWith.count(figure) ? madeWith[figure].first : figure_light::Lights();
    uint32_t lit = litGroups.count(figure) ? litGroups[figure] : 0;
    LeaveCriticalSection(&lock);
    std::vector<std::pair<BYTE *, std::string>> units = light_units();
    auto taken = [&](BYTE *unit) { return std::any_of(liveLights.begin(), liveLights.end(), [&](const LiveLight &o) { return o.unit == unit; }); };
    for (const auto &[name, base] : bases) {
        float want[3] = {base.v[0], base.v[1], base.v[2]};
        if (base.has == 1 && made.count(name))
            figure_light::turn(want[0], want[1], want[2], made.at(name).yaw, made.at(name).pitch);
        float len = std::sqrt(want[0] * want[0] + want[1] * want[1] + want[2] * want[2]);
        for (const auto &[unit, cls] : units) {
            LiveLight l{unit, name, cls, false, base};
            bool point = cls == "uPointLight";
            if (!base.has || (base.has == 2) != point || !(len > 0) || taken(unit))
                continue;
            const float *v = unit_dir(l);
            bool same = point ? std::fabs(v[0] - want[0]) + std::fabs(v[1] - want[1]) + std::fabs(v[2] - want[2]) < 0.5f
                              : (v[0] * want[0] + v[1] * want[1] + v[2] * want[2]) / len > 0.999f;
            if (same) {
                liveLights.push_back(l);
                break;
            }
        }
    }
    // The viewer's stage: of the top menu's lights (units no figure archive names) only a point light whose group
    // (uLight +0x1c, mGroup, a bit mask) shares a bit with the figure characters' mLightGroup reaches the figure
    // (in game, 2026-11-22: on fig44 only the group-2 point did; the infinite light and the other points are group 1).
    // It is bound as "Stage Point"; the others are left to the menu.
    std::vector<std::pair<BYTE *, std::string>> points;
    std::vector<uint32_t> groups;
    for (const auto &[unit, cls] : units)
        if (cls == "uPointLight" && !taken(unit))
            points.emplace_back(unit, cls), groups.push_back(*(const uint32_t *)(unit + 0x1c));
    int pick = figure_light::stage_point(lit, groups);
    if (pick >= 0) {
        LiveLight l{points[pick].first, "Stage Point", points[pick].second, true, {}};
        l.base.has = 2, l.base.colours = 1;
        memcpy(l.base.v, unit_dir(l), 12), memcpy(l.base.colour[0], l.unit + 0x30, 12);
        liveLights.push_back(l);
    }
    char line[200];
    snprintf(line, sizeof line, "Figure lights live: %s, %d of %d lights bound; stage point %s (figure lit group %u, %d stage points)", figure.c_str(),
             (int)liveLights.size() - (pick >= 0), (int)bases.size(), pick < 0 ? "none" : "kept", (unsigned)lit, (int)points.size());
    log_line(line);
    if (pick >= 0) {
        const LiveLight &l = liveLights.back();
        snprintf(line, sizeof line, "Figure lights stage point: unit %p group %u at %.4g %.4g %.4g colour %.4g %.4g %.4g", (void *)l.unit, groups[pick],
                 l.base.v[0], l.base.v[1], l.base.v[2], l.base.colour[0][0], l.base.colour[0][1], l.base.colour[0][2]);
        log_line(line);
    }
}
void figures_frame() {
    static unsigned frame = 0;
    std::string shown = figures_shown();
    if (shown.empty() || figure_reload_pending() || !live_ready())
        return drop_live();
    if (shown != liveFigure) {
        // Another figure while lights are still bound: let go first, so the menu's scheduler puts the stage lights'
        // own values back before they are read as their base (else the panel's would be, and compound).
        if (!liveLights.empty())
            return drop_live();
        if (++frame % 30) // a second for the scene to make its lights
            return;
        bind_live_lights(shown);
    }
    std::vector<BYTE *> units;
    for (const LiveLight &l : liveLights)
        units.push_back(l.unit);
    for (BYTE *unit : units) // every frame, before writing: a unit freed (viewer left, figure remade) is never touched
        if (!units_alive({unit}))
            return drop_live();
    EnterCriticalSection(&lock);
    figure_light::Lights now = lightSettings;
    LeaveCriticalSection(&lock);
    float level = brightness / 100.0f;
    std::vector<Kept> keep;
    for (const LiveLight &l : liveLights) {
        figure_light::Live v = figure_light::live(l.base, now.count(l.name) ? now.at(l.name) : figure_light::Light(), level, l.stage);
        keep.push_back({l.unit, v, dir_at(l.cls)});
        put(keep.back()); // now, and again after a scheduler that owns it moves (scheduler_move)
    }
    set_kept(std::move(keep));
}
// The stage lights bound now, with where they are, for the panel's rows.
std::vector<std::pair<std::string, figure_light::Base>> stage_lights() {
    std::vector<std::pair<std::string, figure_light::Base>> out;
    for (const LiveLight &l : liveLights)
        if (l.stage)
            out.emplace_back(l.name, l.base);
    return out;
}
bool figures_lights_live() { return !liveLights.empty(); }
// The light rows' column names over the controls of light_row (same widths).
static const float kStrengthWidth = 75, kTurnWidth = 52, kTiltWidth = 48;
void light_header() {
    tab_row("");
    float x = ImGui::GetCursorPosX(), y = ImGui::GetCursorPosY(), gap = ImGui::GetStyle().ItemSpacing.x, swatch = ImGui::GetFrameHeight();
    const std::pair<const char *, float> columns[] = {{"strength", kStrengthWidth}, {"color", swatch}, {"turn", kTurnWidth}, {"tilt", kTiltWidth}};
    for (const auto &c : columns) { // each name centred over its control
        ImGui::SetCursorPos(ImVec2(x + (c.second - ImGui::CalcTextSize(c.first).x) / 2, y));
        ImGui::TextUnformatted(c.first);
        x += c.second + gap;
    }
}
static void save_light(const std::string &name, const figure_light::Light &l) {
    bool plain = l.k == 1 && l.rgb[0] == 1 && l.rgb[1] == 1 && l.rgb[2] == 1 && l.yaw == 0 && l.pitch == 0;
    char text[96];
    snprintf(text, sizeof text, "%g %g %g %g %g %g", l.k, l.rgb[0], l.rgb[1], l.rgb[2], l.yaw, l.pitch);
    EnterCriticalSection(&lock);
    if (plain)
        lightSettings.erase(name);
    else
        lightSettings[name] = l;
    LeaveCriticalSection(&lock);
    WritePrivateProfileStringA("Figure lights", name.c_str(), plain ? nullptr : text, iniPath);
}
// Where a light comes from, as turned: a top view (the viewer's starting side at the bottom) and a side view (that side
// at the right), the figure a dot in the middle. A direction is an arrow in from the rim; a point light, a dot where it
// is. Follows the sliders at once.
static void light_diagram(const figure_light::Base &base, const figure_light::Light &l) {
    const float r = 14;
    ImVec2 at = ImGui::GetCursorScreenPos();
    ImGui::Dummy(ImVec2(4 * r + 6, 2 * r));
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip(base.has == 1 ? "Where the light comes from: seen from above (front at the bottom) and from the side (front at the right)."
                                        : "Where the light is: seen from above (front at the bottom) and from the side (front at the right).");
    float x = base.v[0], y = base.v[1], z = base.v[2];
    if (base.has == 1)
        figure_light::turn(x, y, z, l.yaw, l.pitch);
    float len = std::sqrt(x * x + y * y + z * z);
    if (!(len > 0))
        return;
    x /= len, y /= len, z /= len;
    ImDrawList *draw = ImGui::GetWindowDrawList();
    ImU32 rim = ImGui::GetColorU32(ImGuiCol_TextDisabled), figure = ImGui::GetColorU32(ImGuiCol_Text), light = IM_COL32(255, 200, 60, 255);
    for (int view = 0; view < 2; view++) {
        ImVec2 c(at.x + r + view * (2 * r + 6), at.y + r);
        float sx = view ? z : x, sy = view ? -y : z; // top: x right, front down; side: front right, up
        ImVec2 from(c.x + sx * (r - 2), c.y + sy * (r - 2));
        draw->AddCircle(c, r - 1, rim);
        draw->AddCircleFilled(c, 1.5f, figure);
        draw->AddCircleFilled(from, 2, light);
        float dx = c.x - from.x, dy = c.y - from.y, d = std::sqrt(dx * dx + dy * dy);
        if (base.has != 1 || d < 4)
            continue; // a place, or straight above or below in this view
        dx /= d, dy /= d;
        ImVec2 tip(c.x - dx * 3, c.y - dy * 3);
        draw->AddLine(from, tip, light, 1.0f);
        draw->AddTriangleFilled(tip, ImVec2(tip.x - dx * 4 - dy * 2.5f, tip.y - dy * 4 + dx * 2.5f), ImVec2(tip.x - dx * 4 + dy * 2.5f, tip.y - dy * 4 - dx * 2.5f), light);
    }
}
// One light's row: its strength, colour and direction on top of the overall level; saved by name, applied by
// reloading the figure when a control is let go. `base`: where the shown figure has it, drawn under the controls.
void light_row(const std::string &name, const figure_light::Base &base) {
    EnterCriticalSection(&lock);
    figure_light::Light l = lightSettings.count(name) ? lightSettings[name] : figure_light::Light();
    LeaveCriticalSection(&lock);
    ImGui::PushID(name.c_str());
    tab_row(("  " + light_label(name)).c_str());
    int percent = (int)std::lround(l.k * 100);
    bool done = false, changed = false;
    ImGui::SetNextItemWidth(fit(kStrengthWidth));
    changed |= ImGui::SliderInt("##strength", &percent, 0, 300, "%d%%", ImGuiSliderFlags_AlwaysClamp);
    done |= ImGui::IsItemDeactivatedAfterEdit();
    flow(ImGui::GetFrameHeight());
    changed |= ImGui::ColorEdit3("##colour", l.rgb, ImGuiColorEditFlags_NoInputs);
    done |= ImGui::IsItemDeactivatedAfterEdit();
    if (name.find("Point") == std::string::npos) { // a point light has a place, not a direction
        flow(kTurnWidth);
        ImGui::SetNextItemWidth(fit(kTurnWidth));
        changed |= ImGui::SliderFloat("##yaw", &l.yaw, -180, 180, "%.0f", ImGuiSliderFlags_AlwaysClamp);
        done |= ImGui::IsItemDeactivatedAfterEdit();
        flow(kTiltWidth);
        ImGui::SetNextItemWidth(fit(kTiltWidth));
        changed |= ImGui::SliderFloat("##pitch", &l.pitch, -90, 90, "%.0f", ImGuiSliderFlags_AlwaysClamp);
        done |= ImGui::IsItemDeactivatedAfterEdit();
    }
    flow(button_width("reset"));
    bool reset = ImGui::SmallButton("reset");
    if (changed || reset) {
        l.k = percent / 100.0f;
        if (reset)
            l = figure_light::Light();
        save_light(name, l);
        lightsPending = true; // shows when Apply is pressed
    }
    (void)done;
    if (base.has) // on its own line: beside the controls it falls outside a narrow panel
        light_diagram(base, l);
    ImGui::PopID();
}
// Light presets ([Figure light presets]): the level and every light's setting under a name.
void light_presets() {
    static char name[48] = "";
    static std::string chosen;
    tab_row("Light presets");
    char section[16384];
    DWORD got = GetPrivateProfileSectionA("Figure light presets", section, sizeof section, iniPath);
    std::vector<std::pair<std::string, std::string>> saved;
    for (const char *line = section; got && *line; line += strlen(line) + 1)
        if (const char *eq = strchr(line, '='))
            saved.emplace_back(std::string(line, eq), eq + 1);
    ImGui::SetNextItemWidth(100);
    if (ImGui::BeginCombo("##lightpreset", chosen.empty() ? "(choose to apply)" : chosen.c_str())) {
        for (const auto &p : saved)
            if (ImGui::Selectable(p.first.c_str(), p.first == chosen)) { // "percent;light=k r g b yaw pitch;..."
                chosen = p.first;
                snprintf(name, sizeof name, "%s", p.first.c_str());
                figure_light::Lights lights;
                LONG percent = strtol(p.second.c_str(), nullptr, 10);
                for (size_t at = p.second.find(';'); at != std::string::npos; at = p.second.find(';', at + 1)) {
                    std::string item = p.second.substr(at + 1, p.second.find(';', at + 1) - at - 1);
                    size_t eq = item.find('=');
                    figure_light::Light l;
                    if (eq != std::string::npos && sscanf(item.c_str() + eq + 1, "%f %f %f %f %f %f", &l.k, &l.rgb[0], &l.rgb[1], &l.rgb[2], &l.yaw, &l.pitch) >= 4)
                        lights[item.substr(0, eq)] = l;
                }
                EnterCriticalSection(&lock);
                for (const auto &l : lightSettings)
                    WritePrivateProfileStringA("Figure lights", l.first.c_str(), nullptr, iniPath);
                LeaveCriticalSection(&lock);
                for (const auto &l : lights)
                    save_light(l.first, l.second);
                EnterCriticalSection(&lock);
                for (auto it = lightSettings.begin(); it != lightSettings.end();)
                    it = lights.count(it->first) ? std::next(it) : lightSettings.erase(it);
                LeaveCriticalSection(&lock);
                if (percent >= kBrightnessMin && percent <= 100) {
                    InterlockedExchange(&brightness, percent);
                    WritePrivateProfileStringA("Figures", "Brightness", std::to_string(percent).c_str(), iniPath);
                }
                lightsPending = true;
            }
        ImGui::EndCombo();
    }
    flow(75);
    ImGui::SetNextItemWidth(fit(75));
    ImGui::InputTextWithHint("##lightname", "name", name, sizeof name);
    flow(button_width("save"));
    ImGui::BeginDisabled(!*name || strchr(name, '=') || strchr(name, ';'));
    if (ImGui::SmallButton("save")) {
        std::string value = std::to_string((long)brightness);
        EnterCriticalSection(&lock);
        for (const auto &l : lightSettings) {
            char text[128];
            snprintf(text, sizeof text, ";%s=%g %g %g %g %g %g", l.first.c_str(), l.second.k, l.second.rgb[0], l.second.rgb[1], l.second.rgb[2], l.second.yaw,
                     l.second.pitch);
            value += text;
        }
        LeaveCriticalSection(&lock);
        WritePrivateProfileStringA("Figure light presets", name, value.c_str(), iniPath);
        chosen = name;
    }
    ImGui::EndDisabled();
    flow(button_width("delete"));
    ImGui::BeginDisabled(chosen.empty());
    if (ImGui::SmallButton("delete")) {
        WritePrivateProfileStringA("Figure light presets", chosen.c_str(), nullptr, iniPath);
        chosen.clear();
    }
    ImGui::EndDisabled();
}
