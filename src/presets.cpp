// Presets: a costume's named looks (presets.h) and the panel's preset rows. Choosing one applies it: its Parts and
// Tint rows replace the costume's sections, its stockings spec and glasses become the costume's state; the panel's
// sections below then edit that state, and Save puts it back into the preset. A costume without a presets file gets its
// stockings data's samples (_stockings\sample_presets.ini, tools/sample_presets.py), else its part data's
// (_parts\sample_presets.ini, assets/sample_presets/parts). "(shuffle)" applies another preset at
// every scene load (when the game opens the costume's archive), glasses excepted: they belong to the model the game
// is loading at that moment.
#include <algorithm>
#include <cfloat>
#include <map>
#include <set>
#include "imgui.h"
#include "ui_flow.h"
#include "mod.h"
#include "presets.h"

struct PresetUI {
    std::string key, selected, status, deleteName; // selected: a preset, kPresetShuffle or empty
    std::string drawn;                             // the preset the costume wears now (shuffle draw, figure preset...), empty: none
    char name[64] = "";
    unsigned opens = 0, checked = 0;
    bool modified = false, opensSeen = false, seeded = false;
};
static std::vector<PresetUI> editors; // render thread
static unsigned frame;
// A costume may wear another preset while a figure viewer shows it: its state before is kept and put back after.
static std::map<std::string, PresetSnapshot> beforeFigure; // render thread
static std::map<std::string, std::string> beforeFigureDrawn; // the preset it wore before, by name

static std::string costume_key(const Character &ch, const Costume &co) { return ch.name + "/" + co.name; }
// ---- Per mod ----
// Presets and the look belong to a variant (preset_mod_id): the costume's INI sections hold the look of the variant it
// wears ([Wearing]: the selected one, or under shuffle the one drawn last); switching variants puts that look away in
// _looks.ini and takes out the other's.
static std::string selected_name(const Costume &co) {
    return co.selected >= 0 && co.selected < (int)co.variants.size() ? co.variants[co.selected].name : "original";
}
std::string presets_worn(const Character &ch, const Costume &co) {
    char text[160];
    GetPrivateProfileStringA("Wearing", costume_key(ch, co).c_str(), "", text, sizeof text, iniPath);
    return *text ? std::string(text) : co.shuffle ? std::string("original") : selected_name(co);
}
static void set_worn(const Character &ch, const Costume &co, const std::string &variant) {
    WritePrivateProfileStringA("Wearing", costume_key(ch, co).c_str(), variant.c_str(), iniPath);
}
static std::string costume_folder(const std::string &root, const Character &ch, const Costume &co) { return root + "\\" + ch.name + "\\" + co.name; }
static std::string look_key(const Character &ch, const Costume &co) { // the [Preset] key and the editor's: original's as before
    std::string id = preset_mod_id(presets_worn(ch, co));
    return costume_key(ch, co) + (id.empty() ? "" : "#" + id);
}
static std::string presets_file(const std::string &root, const Character &ch, const Costume &co) {
    std::string id = preset_mod_id(presets_worn(ch, co));
    return costume_folder(root, ch, co) + (id.empty() ? "\\_presets.ini" : "\\_presets_" + id + ".ini");
}
static bool read_section(const std::string &file, const std::string &section, std::vector<std::string> &lines) {
    std::vector<char> data(32768);
    DWORD n = GetPrivateProfileSectionA(section.c_str(), data.data(), data.size(), file.c_str());
    if (n >= data.size() - 2) return false;
    lines.clear();
    for (const char *p = data.data(); *p; p += strlen(p) + 1) lines.emplace_back(p);
    return true;
}
static bool write_section(const std::string &file, const std::string &section, const std::vector<std::string> &lines) {
    std::vector<char> data;
    for (const auto &line : lines) { data.insert(data.end(), line.begin(), line.end()); data.push_back(0); }
    data.push_back(0);
    if (lines.empty()) data.push_back(0);
    if (data.size() > 32766) return false;
    return WritePrivateProfileSectionA(section.c_str(), data.data(), file.c_str()) != 0;
}
static std::vector<std::string> preset_names(const std::string &file, bool *complete = nullptr) {
    std::vector<char> names(32768);
    DWORD n = GetPrivateProfileSectionNamesA(names.data(), names.size(), file.c_str());
    std::vector<std::string> list;
    if (complete) *complete = n < names.size() - 2;
    if (n < names.size() - 2)
        for (const char *p = names.data(); *p; p += strlen(p) + 1) list.emplace_back(p);
    return list;
}
// The costume's state as a preset.
static bool current(const Character &ch, const Costume &co, PresetSnapshot &out) {
    out = {};
    out.stockings = stockings_state(ch.name, co.name);
    out.glasses = glasses_available(ch.name, co.name) ? glasses_hidden(ch.name, co.name) : -1;
    return read_section(iniPath, parts_section(ch.name, co.name), out.parts) && read_section(iniPath, tint_section(ch.name, co.name), out.tints);
}
static bool read_preset(const std::string &file, const std::string &name, PresetSnapshot &out) {
    std::vector<std::string> lines;
    return read_section(file, name, lines) && preset_decode(lines, out);
}
// Puts a preset on the costume; glasses only when asked (not under shuffle). False with a reason in `status`.
// "(none)": the costume as its files have it: no stockings, parts or tints, glasses shown.
static PresetSnapshot nothing_on(const Character &ch, const Costume &co) {
    PresetSnapshot s;
    s.glasses = glasses_available(ch.name, co.name) ? 0 : -1;
    return s;
}
static bool apply_snapshot(const Character &ch, const Costume &co, const PresetSnapshot &want, const std::string &name, bool withGlasses, std::string &status) {
    PresetSnapshot was;
    std::string ps = parts_section(ch.name, co.name), ts = tint_section(ch.name, co.name);
    if (!current(ch, co, was))
        return status = "Settings are too large; nothing applied.", false;
    tints_restore_for(ch, co);
    if (!write_section(iniPath, ps, want.parts) || !write_section(iniPath, ts, want.tints)) {
        bool restored = write_section(iniPath, ps, was.parts) && write_section(iniPath, ts, was.tints);
        presets_reload();
        return status = restored ? "Could not apply; previous settings restored." : "Could not apply or fully restore settings; check the INI.", false;
    }
    status = name.empty() ? "Back to the costume as it comes." : "Applied " + name + ".";
    bool refresh = false, redirect = false;
    if (stockings_has(ch.name, co.name)) {
        if (stockings_set(ch.name, co.name, want.stockings)) {
            bool toggled = was.stockings.empty() != want.stockings.empty();
            refresh = toggled && stockings_toggle_reselects(ch.name, co.name, !want.stockings.empty(), !figures_shown().empty());
            redirect = toggled && !refresh;
        }
        else
            status += " Its stockings cannot be made here.";
    } else if (!want.stockings.empty())
        status += " Its stockings cannot be made here.";
    bool glasses = withGlasses && want.glasses >= 0 && glasses_set(ch.name, co.name, want.glasses != 0);
    presets_reload();
    if (refresh)
        wardrobe_refresh(ch, co);
    else if (glasses || redirect)
        wardrobe_redirect(co);
    log_line(("Preset " + costume_key(ch, co) + ": " + status).c_str());
    return true;
}
static bool apply(const std::string &root, const Character &ch, const Costume &co, const std::string &name, bool withGlasses, std::string &status) {
    PresetSnapshot want;
    if (!read_preset(presets_file(root, ch, co), name, want))
        return status = "Invalid or oversized preset; nothing applied.", false;
    return apply_snapshot(ch, co, want, name, withGlasses, status);
}
// ---- Each variant's look ----
static std::string looks_file(const std::string &root, const Character &ch, const Costume &co) { return costume_folder(root, ch, co) + "\\_looks.ini"; }
static std::string look_section(const std::string &variant) {
    std::string id = preset_mod_id(variant);
    return id.empty() ? "original" : id;
}
// Puts the costume's look away under the variant it belongs to: all of it, or (shuffle) its Parts and Tint rows only,
// the stockings and glasses kept as that variant last had them.
static void stash(const std::string &root, const Character &ch, const Costume &co, const std::string &variant, bool rowsOnly) {
    PresetSnapshot now, kept;
    if (!current(ch, co, now)) return log_line(("Look " + costume_key(ch, co) + ": too large to keep for " + variant).c_str());
    if (rowsOnly && read_preset(looks_file(root, ch, co), look_section(variant), kept))
        now.stockings = kept.stockings, now.glasses = kept.glasses;
    if (!write_section(looks_file(root, ch, co), look_section(variant), preset_encode(now)))
        log_line(("Look " + costume_key(ch, co) + ": could not keep the look of " + variant).c_str());
}
// The look a variant was last left with; the costume as its files have it for a variant never worn.
static PresetSnapshot stashed(const std::string &root, const Character &ch, const Costume &co, const std::string &variant) {
    PresetSnapshot look;
    return read_preset(looks_file(root, ch, co), look_section(variant), look) ? look : nothing_on(ch, co);
}
static bool swapping = false; // apply_snapshot may select the variant again (stockings): no second swap
void presets_variant_changed(const std::string &root, const Character &ch, const Costume &co, const std::string &from, const std::string &to, bool fromShuffle) {
    if (swapping || (!fromShuffle && lower(from) == lower(to))) // out of shuffle onto the drawn one: its stockings too
        return;
    swapping = true;
    stash(root, ch, co, from, fromShuffle); // a shuffle draw's stockings and glasses were never its own
    if (to.empty()) { // into shuffle: the draws take the looks out (follow_draw)
        swapping = false;
        return log_line(("Look " + costume_key(ch, co) + ": " + from + " put away for shuffle").c_str());
    }
    set_worn(ch, co, to);
    std::string status;
    apply_snapshot(ch, co, stashed(root, ch, co, to), "the look of " + to, true, status);
    log_line(("Look " + costume_key(ch, co) + ": " + from + " put away, " + to + " taken out").c_str());
    swapping = false;
}
// Under shuffle: the drawn variant's Parts and Tint rows replace the last one's (stockings and glasses do not shuffle).
static void follow_draw(const std::string &root, const Character &ch, const Costume &co) {
    std::string drawn = shuffle_worn(costume_key(ch, co)), worn = presets_worn(ch, co);
    if (drawn.empty() || lower(drawn) == lower(worn))
        return;
    stash(root, ch, co, worn, true);
    PresetSnapshot look = stashed(root, ch, co, drawn);
    set_worn(ch, co, drawn);
    tints_restore_for(ch, co);
    if (!write_section(iniPath, parts_section(ch.name, co.name), look.parts) || !write_section(iniPath, tint_section(ch.name, co.name), look.tints))
        log_line(("Look " + costume_key(ch, co) + ": could not take out the parts and tints of " + drawn).c_str());
    presets_reload();
    log_line(("Look " + costume_key(ch, co) + ": shuffle drew " + drawn + ", its parts and tints taken out").c_str());
}

// ---- Presets saved before they belonged to a mod ----
// Texture names in an archive, from its entry table alone, in lower case.
static std::set<std::string> texture_names(const std::string &file) {
    std::set<std::string> out;
    FILE *f = fopen(file.c_str(), "rb");
    if (!f) return out;
    uint8_t head[8];
    std::vector<uint8_t> table;
    if (fread(head, 1, sizeof head, f) == sizeof head) {
        table.assign(head, head + sizeof head);
        table.resize(8 + (size_t)(head[6] | (head[7] << 8)) * 80);
        if (fread(table.data() + 8, 1, table.size() - 8, f) != table.size() - 8) table.clear();
    }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fclose(f);
    for (const ArcEntry &e : arc_entries(table.data(), table.size(), size > 0 ? (size_t)size : 0))
        if (e.type == kTexType) out.insert(lower(e.path));
    return out;
}
// Once per costume: the presets of _presets.ini (all variants shared them) go to the mods whose own textures they tint
// (preset_owners: textures in none of the game's player or weapon archives); the rest stay original's. The file is kept as _presets.before-1.4.ini first.
static void move_old_presets(const std::string &root, const Character &ch, const Costume &co) {
    static std::set<std::string> done; // render thread
    std::string key = costume_key(ch, co), file = costume_folder(root, ch, co) + "\\_presets.ini";
    if (!done.insert(key).second || GetPrivateProfileIntA("Presets per mod", key.c_str(), 0, iniPath)) return;
    auto finished = [&]() { WritePrivateProfileStringA("Presets per mod", key.c_str(), "1", iniPath); };
    std::vector<std::string> names = preset_names(file);
    std::vector<const Variant *> mods;
    for (const Variant &v : co.variants)
        if (!preset_mod_id(v.name).empty() && v.folder.empty() && !v.files.empty()) mods.push_back(&v);
    if (names.empty() || mods.empty()) return finished();
    // The game's own textures: every player and weapon archive's (a preset may tint the knife, from uWp0e.arc).
    static std::set<std::string> original;
    if (original.empty()) {
        std::string archives = root.substr(0, root.size() - 8) + "nativePCNext\\arc\\DX9NEXT\\";
        for (const char *pattern : {"uPl*.arc", "uWp*.arc"}) {
            WIN32_FIND_DATAA d;
            HANDLE h = FindFirstFileA((archives + pattern).c_str(), &d);
            if (h == INVALID_HANDLE_VALUE) continue;
            do
                for (const std::string &t : texture_names(archives + d.cFileName)) original.insert(t);
            while (FindNextFileA(h, &d));
            FindClose(h);
        }
    }
    std::vector<std::set<std::string>> modTextures;
    for (const Variant *v : mods) {
        std::set<std::string> textures;
        for (const std::string &f : v->files)
            for (const std::string &t : texture_names(variant_dir(root, ch.name, co.name, *v) + "\\" + f)) textures.insert(t);
        modTextures.push_back(textures);
    }
    if (!CopyFileA(file.c_str(), (costume_folder(root, ch, co) + "\\_presets.before-1.4.ini").c_str(), TRUE) && GetLastError() != ERROR_FILE_EXISTS)
        return log_line(("Presets " + key + ": could not back up _presets.ini; presets left as they are (tried again next start)").c_str());
    char chosen[96];
    GetPrivateProfileStringA("Preset", key.c_str(), "", chosen, sizeof chosen, iniPath);
    for (const std::string &name : names) {
        PresetSnapshot look;
        std::vector<std::string> lines;
        if (!read_section(file, name, lines) || !preset_decode(lines, look)) continue;
        std::vector<size_t> owners = preset_owners(look, original, modTextures);
        bool moved = !owners.empty();
        for (size_t i : owners) {
            std::string id = preset_mod_id(mods[i]->name), to = costume_folder(root, ch, co) + "\\_presets_" + id + ".ini";
            std::vector<std::string> there = preset_names(to);
            if (std::find(there.begin(), there.end(), name) == there.end() && !write_section(to, name, lines)) moved = false;
            if (name == chosen) WritePrivateProfileStringA("Preset", (key + "#" + id).c_str(), name.c_str(), iniPath);
            log_line(("Presets " + key + ": " + name + " now belongs to " + mods[i]->name).c_str());
        }
        if (moved) {
            WritePrivateProfileStringA(name.c_str(), nullptr, nullptr, file.c_str());
            if (name == chosen) WritePrivateProfileStringA("Preset", key.c_str(), nullptr, iniPath);
        }
    }
    finished();
}

static PresetUI &editor(const Character &ch, const Costume &co) {
    std::string key = look_key(ch, co);
    for (PresetUI &e : editors)
        if (e.key == key) return e;
    PresetUI e;
    e.key = key;
    char text[96];
    GetPrivateProfileStringA("Preset", key.c_str(), "", text, sizeof text, iniPath);
    e.selected = text;
    e.drawn = e.selected == kPresetShuffle ? "" : e.selected; // the INI's sections are the look last put on
    snprintf(e.name, sizeof e.name, "%s", e.selected == kPresetShuffle ? "" : text);
    editors.push_back(e);
    return editors.back();
}
static void choose(PresetUI &ui, const std::string &selected) {
    ui.selected = selected, ui.checked = 0;
    if (!WritePrivateProfileStringA("Preset", ui.key.c_str(), selected.empty() ? nullptr : selected.c_str(), iniPath))
        log_line("Could not save the preset choice");
}
// What the costume wears changed: one log line, naming the panel's selection when it differs.
static void note_drawn(PresetUI &ui, const std::string &name, const char *why) {
    if (name == ui.drawn)
        return;
    ui.drawn = name;
    log_line(preset_drawn_line(ui.key, name, why, ui.selected).c_str());
}
// A preset chosen in the panel while a figure preset is worn stays after the figure (its "before" was put back over it).
static void panel_took(PresetUI &ui) {
    if (beforeFigure.erase(ui.key) | beforeFigureDrawn.erase(ui.key))
        log_line(("Preset " + ui.key + ": chosen while a figure preset is worn; it stays after the figure").c_str());
}
static void pick(const std::string &root, const Character &ch, const Costume &co, PresetUI &ui, const std::string &name, const char *why) {
    choose(ui, name);
    if (!name.empty())
        snprintf(ui.name, sizeof ui.name, "%s", name.c_str());
    if (name.empty())
        apply_snapshot(ch, co, nothing_on(ch, co), "", true, ui.status);
    else
        apply(root, ch, co, name, true, ui.status);
    panel_took(ui);
    note_drawn(ui, name, why);
}
// A shuffle draw edited in the panel: that preset, chosen (preset_choice_after_edit). Glasses are not drawn by shuffle.
static void keep_edited_draw(const std::string &file, const Character &ch, const Costume &co, PresetUI &ui) {
    PresetSnapshot now, saved;
    bool edited = current(ch, co, now) && read_preset(file, ui.drawn, saved) && (now.glasses = saved.glasses, preset_encode(now) != preset_encode(saved));
    std::string next = preset_choice_after_edit(ui.selected, ui.drawn, edited);
    if (next == ui.selected)
        return;
    choose(ui, next);
    snprintf(ui.name, sizeof ui.name, "%s", next.c_str());
    ui.status = "Edited: " + next + " is chosen now (no longer shuffled); Save keeps the edit in it.";
    log_line(("Preset " + ui.key + ": the shuffled " + next + " was edited; it is chosen now").c_str());
}
static bool save(const std::string &file, const Character &ch, const Costume &co, const std::string &name, std::string &status) {
    PresetSnapshot now, check;
    std::vector<std::string> lines;
    if (!current(ch, co, now)) return status = "Settings are too large to save.", false;
    lines = preset_encode(now);
    if (!preset_decode(lines, check) || !write_section(file, name, lines)) return status = "Could not save " + name + ".", false;
    status = "Saved " + name + ".";
    log_line(("Preset " + costume_key(ch, co) + ": " + status).c_str());
    return true;
}

static void export_preset(const std::string &file, const std::string &costume, PresetUI &ui) {
    SharedPreset preset{costume, ui.selected, {}}, check;
    if (!read_preset(file, preset.name, preset.look)) {
        ui.status = "Could not read the saved preset.";
        return;
    }
    std::string text = preset_share_encode(preset);
    if (!preset_share_decode(text, check)) {
        ui.status = "This preset cannot be shared.";
        return;
    }
    ImGui::SetClipboardText(text.c_str());
    const char *copied = ImGui::GetClipboardText();
    ui.status = copied && preset_share_decode(copied, check) && text == preset_share_encode(check) ? "Copied " + preset.name + " to the clipboard." : "Could not copy the preset to the clipboard.";
}
static void import_preset(const std::string &file, const Character &ch, const Costume &co, PresetUI &ui) {
    const char *text = ImGui::GetClipboardText();
    SharedPreset preset;
    if (!text || !preset_share_decode(text, preset)) {
        ui.status = "The clipboard does not contain a valid Wardrobe preset.";
        return;
    }
    if (preset.costume != costume_key(ch, co)) {
        ui.status = "Select the matching character and costume before importing.";
        return;
    }
    bool complete;
    const auto existing = preset_names(file, &complete);
    if (!complete) {
        ui.status = "There are too many presets to import another.";
        return;
    }
    auto taken = [&](const std::string &name) {
        return std::any_of(existing.begin(), existing.end(), [&](const std::string &old) {
            return CompareStringA(LOCALE_USER_DEFAULT, NORM_IGNORECASE, old.c_str(), -1, name.c_str(), -1) == CSTR_EQUAL;
        });
    };
    std::string name = preset.name;
    for (size_t i = 2; taken(name); i++) {
        std::string suffix = " (" + std::to_string(i) + ")";
        size_t end = std::min(preset.name.size(), sizeof ui.name - 1 - suffix.size());
        while (end > 0 && end < preset.name.size() && ((unsigned char)preset.name[end] & 0xc0) == 0x80)
            --end; // keep the name within the editor's limit on a UTF-8 character boundary
        name = preset.name.substr(0, end) + suffix;
    }
    if (!write_section(file, name, preset_encode(preset.look))) {
        ui.status = "Could not save the imported preset.";
        return;
    }
    if (apply_snapshot(ch, co, preset.look, name, true, ui.status)) {
        choose(ui, name);
        snprintf(ui.name, sizeof ui.name, "%s", name.c_str());
        panel_took(ui);
        note_drawn(ui, name, "imported");
    } else
        ui.status = "Imported " + name + ". " + ui.status;
}

void presets_draw(const std::string &root, const Character &ch, const Costume &co) {
    move_old_presets(root, ch, co);
    if (co.shuffle) return; // a shuffled mod: the costume's look is the drawn mod's
    PresetUI &ui = editor(ch, co);
    std::string file = presets_file(root, ch, co);
    if (!ui.seeded) { // original without presets starts with its stockings data's samples, else its part data's
        ui.seeded = true;
        if (preset_mod_id(presets_worn(ch, co)).empty())
            for (const char *from : {"\\_stockings\\sample_presets.ini", "\\_parts\\sample_presets.ini"})
                if (CopyFileA((costume_folder(root, ch, co) + from).c_str(), file.c_str(), TRUE)) {
                    log_line(("Presets " + ui.key + ": samples copied from " + std::string(from + 1)).c_str());
                    break;
                }
    }
    std::vector<std::string> list = preset_names(file);
    bool named = std::find(list.begin(), list.end(), ui.selected) != list.end();
    bool figureWorn = beforeFigure.count(ui.key) != 0;
    if (ui.selected == kPresetShuffle && !figureWorn && std::find(list.begin(), list.end(), ui.drawn) != list.end() && frame - ui.checked >= 30)
        keep_edited_draw(file, ch, co, ui), ui.checked = frame, named = ui.selected != kPresetShuffle;
    if ((named || ui.selected.empty()) && frame - ui.checked >= 30) { // whether the costume still looks as chosen (reads files: not every frame)
        PresetSnapshot now, saved = nothing_on(ch, co);
        ui.modified = !current(ch, co, now) || (named && !read_preset(file, ui.selected, saved)) || preset_encode(now) != preset_encode(saved);
        ui.checked = frame;
    }
    ImGui::PushID("presets");
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Preset (%d)", (int)list.size());
    ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(-(button_width("Random") + ImGui::GetStyle().ItemSpacing.x));
    std::string shown = ui.selected.empty() ? (ui.modified ? "(unsaved)" : "(none)") : ui.selected + (named && ui.modified ? " *" : "");
    if (ui.selected == kPresetShuffle && !ui.drawn.empty())
        shown += ": " + ui.drawn;
    if (figureWorn) // the figure shows its own preset; the selection comes back after it
        shown += " (figure: " + (ui.drawn.empty() ? std::string("(none)") : ui.drawn) + ")";
    if (ImGui::BeginCombo("##preset", shown.c_str())) {
        if (ImGui::Selectable("(none)", ui.selected.empty())) // also from "(unsaved)": back to the costume as it comes
            pick(root, ch, co, ui, "", "panel");
        if (list.size() > 1 && ImGui::Selectable(kPresetShuffle, ui.selected == kPresetShuffle) && ui.selected != kPresetShuffle)
            choose(ui, kPresetShuffle), ui.opensSeen = false, ui.status = "A preset is drawn at every scene load.";
        for (const std::string &name : list)
            if (ImGui::Selectable(name.c_str(), name == ui.selected))
                pick(root, ch, co, ui, name, "panel");
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(list.empty());
    if (ImGui::Button("Random")) // another preset than the one worn, chosen as if picked in the list
        pick(root, ch, co, ui, preset_random(list, ui.drawn, (unsigned)rand()), "random");
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Chooses one of the presets at random, not the one worn now.");
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::TableNextColumn();
    ImGui::BeginDisabled(!named);
    if (ImGui::Button("Save") && save(file, ch, co, ui.selected, ui.status))
        ui.checked = 0;
    flow(button_width("Delete"));
    if (ImGui::Button("Delete")) {
        ui.deleteName = ui.selected;
        ImGui::OpenPopup("Delete preset");
    }
    ImGui::EndDisabled();
    flow(60 + button_width("Save as"));
    float button = ImGui::CalcTextSize("Save as").x + ImGui::GetStyle().FramePadding.x * 2 + ImGui::GetStyle().ItemSpacing.x;
    ImGui::SetNextItemWidth(-button);
    ImGui::InputTextWithHint("##name", "new preset name", ui.name, sizeof ui.name);
    flow(button_width("Save as"));
    ImGui::BeginDisabled(!preset_name_valid(ui.name));
    if (ImGui::Button("Save as") && save(file, ch, co, ui.name, ui.status))
        choose(ui, ui.name), note_drawn(ui, ui.name, "saved as");
    ImGui::EndDisabled();
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::TableNextColumn();
    ImGui::BeginDisabled(!named);
    if (ImGui::Button("Export"))
        export_preset(file, costume_key(ch, co), ui);
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Copy the selected saved preset to the clipboard.");
    flow(button_width("Import"));
    if (ImGui::Button("Import"))
        import_preset(file, ch, co, ui);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Add and apply a preset from the clipboard for this costume.");
    if (ImGui::BeginPopupModal("Delete preset", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) {
        ImGui::Text("Delete the preset '%s'?", ui.deleteName.c_str());
        ImGui::TextUnformatted("The costume keeps how it looks now.");
        if (ImGui::Button("Delete")) {
            if (WritePrivateProfileStringA(ui.deleteName.c_str(), nullptr, nullptr, file.c_str())) {
                ui.status = "Deleted " + ui.deleteName + ".";
                log_line(("Preset " + ui.key + ": " + ui.status).c_str());
                if (ui.selected == ui.deleteName) choose(ui, "");
            } else
                ui.status = "Could not delete " + ui.deleteName + ".";
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (!ui.status.empty()) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TableNextColumn();
        ImGui::TextWrapped("%s", ui.status.c_str());
    }
    ImGui::PopID();
}

void presets_frame(const std::string &root, const std::vector<Character> &tree) {
    if (++frame % 15) return;
    for (const Character &ch : tree)
        for (const Costume &co : ch.costumes) {
            move_old_presets(root, ch, co);
            if (co.shuffle) {
                follow_draw(root, ch, co);
                continue;
            }
            PresetUI &ui = editor(ch, co);
            if (ui.selected != kPresetShuffle) continue;
            // ponytail: no draw while a figure preset is worn (the figure shows its own); the next scene load draws.
            if (beforeFigure.count(ui.key)) continue;
            // ponytail: one draw per change of the open count; archives of one scene opened across two checks draw twice.
            unsigned opens = costume_opens(co);
            bool fresh = ui.opensSeen && opens != ui.opens;
            ui.opens = opens, ui.opensSeen = true;
            std::vector<std::string> list = preset_names(presets_file(root, ch, co));
            if (!fresh || list.empty()) continue;
            std::string drawn = preset_random(list, ui.drawn, (unsigned)rand());
            snprintf(ui.name, sizeof ui.name, "%s", drawn.c_str());
            std::string status;
            apply(root, ch, co, drawn, false, status);
            ui.status = "Shuffle: " + status;
            note_drawn(ui, drawn, "shuffle");
        }
}

// ---- Figures ----
std::vector<std::string> presets_list(const std::string &root, const Character &ch, const Costume &co) {
    move_old_presets(root, ch, co);
    return preset_names(presets_file(root, ch, co));
}
bool presets_figure_on(const std::string &root, const Character &ch, const Costume &co, const std::string &name) {
    std::string key = look_key(ch, co), status;
    PresetSnapshot was;
    PresetUI &ui = editor(ch, co);
    if (!beforeFigure.count(key) && current(ch, co, was))
        beforeFigure[key] = was, beforeFigureDrawn[key] = ui.drawn;
    note_drawn(ui, name == kPresetNone ? "" : name, "figure preset");
    if (name == kPresetNone) // the costume as its files have it
        return apply_snapshot(ch, co, nothing_on(ch, co), "", false, status);
    return apply(root, ch, co, name, false, status);
}
void presets_figure_off(const Character &ch, const Costume &co) {
    auto it = beforeFigure.find(look_key(ch, co));
    if (it == beforeFigure.end())
        return;
    std::string status, key = it->first;
    apply_snapshot(ch, co, it->second, "the costume's own look", false, status);
    beforeFigure.erase(it);
    note_drawn(editor(ch, co), beforeFigureDrawn[key], "the figure is gone");
    beforeFigureDrawn.erase(key);
}
