// Costume presets, as RE6 Wardrobe's: a costume's named looks in Wardrobe\_presets\<character>\<costume>.ini, each with
// every choice made for it (mod, body shape, parts, repaint: presets.h). Choosing one applies it; the rows below then edit
// that look, and Save puts it back into the preset. A character's costumes share the presets whose mod they can wear:
// another costume's are listed after its own, with its name. "(shuffle)" applies another preset at every load of the costume
// (the game opened its archive): colours show at once, what the model is made of at the next load.
// Each mod also keeps its own Repaint rows (presets_variant_changed); Parts are the game's own clothes' alone.
#include <algorithm>
#include <cfloat>
#include <map>
#include "imgui.h"
#include "lang.h"
#include "names.h"
#include "presets.h"
#include "ui_flow.h"
#include "wardrobe.h"

struct PresetUI {
    std::string key, selected, status, deleteName; // selected: a preset's label, kPresetShuffle or empty
    std::string drawn;                             // the preset the costume wears now (chosen or drawn), empty: none
    char name[64] = "";
    unsigned opens = 0, checked = 0;
    bool modified = false, opensSeen = false;
};
static std::map<std::string, PresetUI> editors; // costume key; render thread
static unsigned frame;

static std::string costume_key(const Character &ch, const Costume &co) { return ch.name + "/" + co.name; }
static std::string presets_file(const std::string &root, const std::string &character, const std::string &costume) { return root + "\\_presets\\" + character + "\\" + costume + ".ini"; }
static bool read_section(const std::string &file, const std::string &section, std::vector<std::string> &lines) {
    std::vector<char> data(32768);
    const DWORD n = GetPrivateProfileSectionA(section.c_str(), data.data(), (DWORD)data.size(), file.c_str());
    if (n >= data.size() - 2)
        return false;
    lines.clear();
    for (const char *p = data.data(); *p; p += strlen(p) + 1)
        lines.emplace_back(p);
    return true;
}
static bool write_section(const std::string &file, const std::string &section, const std::vector<std::string> &lines) {
    std::vector<char> data;
    for (const auto &line : lines)
        data.insert(data.end(), line.begin(), line.end()), data.push_back(0);
    data.push_back(0);
    if (lines.empty())
        data.push_back(0);
    return data.size() <= 32766 && WritePrivateProfileSectionA(section.c_str(), data.data(), file.c_str()) != 0;
}
static std::vector<std::string> preset_names(const std::string &file, bool *complete = nullptr) {
    std::vector<char> names(32768);
    const DWORD n = GetPrivateProfileSectionNamesA(names.data(), (DWORD)names.size(), file.c_str());
    std::vector<std::string> list;
    if (complete)
        *complete = n < names.size() - 2;
    if (n < names.size() - 2)
        for (const char *p = names.data(); *p; p += strlen(p) + 1)
            list.push_back(preset_name_of(p));
    return list;
}
static bool read_preset(const std::string &file, const std::string &name, PresetSnapshot &out) {
    std::vector<std::string> lines;
    return read_section(file, preset_ini_name(name), lines) && preset_decode(lines, out);
}

// ---- The list: the costume's own presets, then those of the character's other costumes whose mod it can wear ----
struct Listed {
    std::string label, name; // label: what the list, [Preset] and the shuffle's ticks go by
    std::string costume;     // saved on
};
struct KeptList {
    DWORD at;
    std::vector<Listed> list;
};
static std::map<std::string, KeptList> keptLists; // for a second: the panel asks every frame, each from several files
static const Listed *find_listed(const std::vector<Listed> &list, const std::string &label) { // INI sections differ by more than case
    auto it = std::find_if(list.begin(), list.end(), [&](const Listed &l) { return lower(l.label) == lower(label); });
    return it == list.end() ? nullptr : &*it;
}
static std::optional<PresetSnapshot> worn_on(const PresetSnapshot &s, const std::string &from, const Costume &to) {
    if (from == to.name)
        return s;
    return preset_worn_on(s, from, to.name, costume_label(from), costume_label(to.name), [&](const std::string &mod) {
        return std::any_of(to.variants.begin(), to.variants.end(), [&](const Variant &v) { return lower(v.name) == lower(mod); });
    });
}
static std::vector<Listed> listed_presets(const std::string &root, const Character &ch, const Costume &co) {
    const std::string key = costume_key(ch, co);
    auto kept = keptLists.find(key);
    if (kept != keptLists.end() && GetTickCount() - kept->second.at < 1000)
        return kept->second.list;
    std::vector<Listed> list;
    for (const std::string &name : preset_names(presets_file(root, ch.name, co.name)))
        list.push_back({name, name, co.name});
    for (const Costume &other : ch.costumes) {
        if (other.name == co.name)
            continue;
        const std::string file = presets_file(root, ch.name, other.name);
        for (const std::string &name : preset_names(file)) {
            PresetSnapshot look;
            if (!read_preset(file, name, look) || !worn_on(look, other.name, co))
                continue;
            std::string label = name + " (" + costume_label(other.name) + ")";
            while (find_listed(list, label)) // one of its own may be named so
                label += "'";
            list.push_back({label, name, other.name});
        }
    }
    keptLists[key] = {GetTickCount(), list};
    return list;
}
static std::vector<std::string> labels_of(const std::vector<Listed> &list) {
    std::vector<std::string> out;
    for (const Listed &l : list)
        out.push_back(l.label);
    return out;
}
// The preset as this costume wears it.
static bool read_listed(const std::string &root, const Character &ch, const Costume &co, const Listed &which, PresetSnapshot &out) {
    PresetSnapshot saved;
    if (!read_preset(presets_file(root, ch.name, which.costume), which.name, saved))
        return false;
    const std::optional<PresetSnapshot> worn = worn_on(saved, which.costume, co);
    if (worn)
        out = *worn;
    return worn.has_value();
}

// ---- The costume's look ----
static std::string chosen_mod(const Costume &co) {
    return co.shuffle ? kShuffle : co.selected >= 0 && co.selected < (int)co.variants.size() ? co.variants[co.selected].name : kPresetOriginal;
}
static bool current(const Character &ch, const Costume &co, PresetSnapshot &out) {
    out = {};
    out.mod = chosen_mod(co);
    if (figure::shapeable(co.name))
        out.shape = figure::format(shape_of(co.name));
    const std::string suit = parts_suit_section(ch, co);
    return read_section(iniPath, parts_section(ch.name, co.name), out.parts) && read_section(iniPath, tint_section(ch.name, co.name), out.tints) &&
           (suit.empty() || read_section(iniPath, suit, out.suit));
}
static bool write_rows(const Character &ch, const Costume &co, const PresetSnapshot &s) {
    const std::string suit = parts_suit_section(ch, co);
    return write_section(iniPath, parts_section(ch.name, co.name), s.parts) && write_section(iniPath, tint_section(ch.name, co.name), s.tints) &&
           (suit.empty() || write_section(iniPath, suit, s.suit));
}
// "(none)": the costume as its files have it; its mod stays.
static PresetSnapshot nothing_on(const Costume &co) {
    PresetSnapshot s;
    if (figure::shapeable(co.name))
        s.shape = figure::format(figure::Figure());
    return s;
}
// Puts a look on the costume; false with a reason in `status` and nothing changed. `ownParts`: a look from another costume
// has no say in this one's Parts.
static bool apply_snapshot(const Character &ch, const Costume &co, const PresetSnapshot &want, const std::string &name, bool ownParts, std::string &status) {
    if (want.mod && !select_mod(ch, co, *want.mod))
        return status = say("Its mod is not installed: %s. Nothing applied.", utf8(*want.mod)), false;
    PresetSnapshot was, next = want;
    if (!current(ch, co, was))
        return status = tr("Settings are too large; nothing applied."), false;
    if (!ownParts)
        next.parts = was.parts;
    tints_restore_for(ch, co);
    if (!write_rows(ch, co, next)) {
        const bool restored = write_rows(ch, co, was);
        presets_reload();
        return status = restored ? tr("Could not apply; previous settings restored.") : tr("Could not apply or fully restore settings; check the INI."), false;
    }
    figure::Figure shape;
    if (want.shape && figure::shapeable(co.name) && figure::parse(*want.shape, shape))
        body_shape_set(co.name, shape);
    presets_reload();
    status = name.empty() ? tr("Back to the costume as it comes.") : say("Applied %s.", name);
    log_line(("Preset " + costume_key(ch, co) + ": " + (name.empty() ? "(none)" : name) + " applied").c_str());
    return true;
}
// ---- Each mod's Repaint rows ----
// [Tint <costume>] holds the rows of the choice in the Mod list ("(shuffle)" is one too); the others' wait in
// [Tint <costume> @ <id>]. [Tint of] says whose the rows are: a mod whose folder is gone still gets its own back.
void presets_variant_changed(const Character &ch, const Costume &co, const std::string &from, const std::string &to) {
    char noted[160];
    const std::string key = costume_key(ch, co), section = tint_section(ch.name, co.name);
    GetPrivateProfileStringA("Tint of", key.c_str(), from.c_str(), noted, sizeof noted, iniPath);
    if (lower(noted) == lower(to))
        return;
    auto kept = [&](const std::string &mod) {
        const std::string id = preset_mod_id(mod);
        return section + " @ " + (id.empty() ? kPresetOriginal : id);
    };
    std::vector<std::string> rows, next;
    if (!read_section(iniPath, section, rows) || !read_section(iniPath, kept(to), next) || !write_section(iniPath, kept(noted), rows))
        return log_line(("Repaint " + key + ": could not keep the colours of " + noted + "; left as they are").c_str());
    tints_restore_for(ch, co);
    if (!write_section(iniPath, section, next) || !WritePrivateProfileStringA("Tint of", key.c_str(), to.c_str(), iniPath))
        log_line(("Repaint " + key + ": could not take out the colours of " + to).c_str());
    presets_reload();
}

// ---- The editor ----
static PresetUI &editor(const Character &ch, const Costume &co) {
    const std::string key = costume_key(ch, co);
    auto it = editors.find(key);
    if (it != editors.end())
        return it->second;
    PresetUI e;
    char text[320]; // 63 bytes as %XX, and a costume's name
    GetPrivateProfileStringA("Preset", key.c_str(), "", text, sizeof text, iniPath);
    e.key = key, e.selected = preset_name_of(text);
    e.drawn = e.selected == kPresetShuffle ? "" : e.selected;
    return editors.emplace(key, e).first->second;
}
static std::string off_key(const PresetUI &ui, const std::string &label) { return ui.key + "|" + preset_ini_name(label); }
static bool in_shuffle(const PresetUI &ui, const std::string &label) { return !GetPrivateProfileIntA("Preset shuffle off", off_key(ui, label).c_str(), 0, iniPath); }
static void choose(PresetUI &ui, const std::string &selected) {
    ui.selected = selected, ui.checked = 0;
    if (!WritePrivateProfileStringA("Preset", ui.key.c_str(), selected.empty() ? nullptr : preset_ini_name(selected).c_str(), iniPath))
        log_line("Could not save the preset choice");
}
static void note_drawn(PresetUI &ui, const std::string &label, const char *why) {
    if (label == ui.drawn)
        return;
    ui.drawn = label;
    log_line(preset_drawn_line(ui.key, label, why, ui.selected).c_str());
}
static void pick(const std::string &root, const Character &ch, const Costume &co, PresetUI &ui, const Listed *which, const char *why) {
    PresetSnapshot want = nothing_on(co);
    if (which && !read_listed(root, ch, co, *which, want))
        return void(ui.status = tr("Invalid or oversized preset; nothing applied."));
    const std::string label = which ? which->label : "";
    if (!apply_snapshot(ch, co, want, label, !which || which->costume == co.name, ui.status))
        return;
    choose(ui, label);
    if (which)
        snprintf(ui.name, sizeof ui.name, "%s", which->name.c_str());
    note_drawn(ui, label, why);
}
static void make_folder(const std::string &file) { // Wardrobe\_presets\<character>
    const std::string folder = file.substr(0, file.find_last_of('\\'));
    CreateDirectoryA(folder.substr(0, folder.find_last_of('\\')).c_str(), nullptr);
    CreateDirectoryA(folder.c_str(), nullptr);
}
// Saves the costume's look as the preset, on the costume it was saved on.
static bool save(const std::string &root, const Character &ch, const Costume &co, const Listed &as, std::string &status) {
    PresetSnapshot now, check;
    if (!current(ch, co, now))
        return status = tr("Settings are too large to save."), false;
    const std::string file = presets_file(root, ch.name, as.costume);
    if (as.costume != co.name) { // written as its own costume wears it, with the parts it had there
        auto home = std::find_if(ch.costumes.begin(), ch.costumes.end(), [&](const Costume &c) { return c.name == as.costume; });
        PresetSnapshot old;
        const std::optional<PresetSnapshot> there = home == ch.costumes.end() ? std::nullopt : worn_on(now, co.name, *home);
        if (!there || !read_preset(file, as.name, old))
            return status = tr("That costume cannot wear this look; use Save as."), false;
        now = *there, now.parts = old.parts;
        if (!now.shape)
            now.shape = old.shape;
    }
    const std::vector<std::string> lines = preset_encode(now);
    make_folder(file);
    keptLists.clear();
    if (!preset_decode(lines, check) || !write_section(file, preset_ini_name(as.name), lines))
        return status = say("Could not save %s.", as.label), false;
    status = say("Saved %s.", as.label);
    log_line(("Preset " + costume_key(ch, co) + ": saved " + as.label).c_str());
    return true;
}
static void export_preset(const std::string &root, const Character &ch, const Listed &which, PresetUI &ui) {
    SharedPreset preset{ch.name + "/" + which.costume, which.name, {}}, check;
    if (!read_preset(presets_file(root, ch.name, which.costume), which.name, preset.look))
        return void(ui.status = tr("Could not read the saved preset."));
    if (preset.look.mod) // a folder's name, in the system's code page
        preset.look.mod = utf8(*preset.look.mod);
    const std::string text = preset_share_encode(preset);
    if (!preset_share_decode(text, check))
        return void(ui.status = tr("This preset cannot be shared."));
    ImGui::SetClipboardText(text.c_str());
    const char *copied = ImGui::GetClipboardText();
    ui.status = copied && preset_share_decode(copied, check) && text == preset_share_encode(check) ? say("Copied %s to the clipboard.", preset.name)
                                                                                                    : tr("Could not copy the preset to the clipboard.");
}
static void import_preset(const std::string &root, const Character &ch, const Costume &co, PresetUI &ui) {
    const char *text = ImGui::GetClipboardText();
    SharedPreset preset;
    if (!text || !preset_share_decode(text, preset))
        return void(ui.status = tr("The clipboard does not contain a valid Wardrobe preset."));
    if (preset.look.mod)
        preset.look.mod = ansi(*preset.look.mod);
    if (preset.costume != ui.key)
        return void(ui.status = tr("Select the matching character and costume before importing."));
    const std::string file = presets_file(root, ch.name, co.name);
    bool complete;
    const std::vector<std::string> existing = preset_names(file, &complete);
    if (!complete)
        return void(ui.status = tr("There are too many presets to import another."));
    std::string name = preset.name;
    auto taken = [&] { return std::any_of(existing.begin(), existing.end(), [&](const std::string &old) { return lower(old) == lower(name); }); };
    for (size_t i = 2; taken(); i++) {
        const std::string suffix = " (" + std::to_string(i) + ")";
        size_t end = std::min(preset.name.size(), sizeof ui.name - 1 - suffix.size());
        while (end > 0 && end < preset.name.size() && ((unsigned char)preset.name[end] & 0xc0) == 0x80)
            --end; // on a UTF-8 character boundary
        name = preset.name.substr(0, end) + suffix;
    }
    make_folder(file);
    keptLists.clear();
    if (!write_section(file, preset_ini_name(name), preset_encode(preset.look)))
        return void(ui.status = tr("Could not save the imported preset."));
    const Listed made{name, name, co.name};
    pick(root, ch, co, ui, &made, "imported");
    if (ui.selected != name) // saved, but its mod is not here
        ui.status = say("Imported %s. ", name) + ui.status;
}

// ---- Panel ----
static void delete_popup(const std::string &root, const Character &ch, PresetUI &ui, const std::vector<Listed> &list) {
    if (!ImGui::BeginPopupModal(tr("Delete preset"), nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove))
        return;
    ImGui::Text(tr("Delete the preset '%s'?"), ui.deleteName.c_str());
    ImGui::TextUnformatted(tr("The costume keeps how it looks now."));
    if (ImGui::Button(tr("Delete"))) {
        const Listed *which = find_listed(list, ui.deleteName);
        keptLists.clear();
        if (which && WritePrivateProfileStringA(preset_ini_name(which->name).c_str(), nullptr, nullptr, presets_file(root, ch.name, which->costume).c_str())) {
            ui.status = say("Deleted %s.", ui.deleteName);
            log_line(("Preset " + ui.key + ": deleted " + ui.deleteName).c_str());
            if (ui.selected == ui.deleteName)
                choose(ui, "");
        } else
            ui.status = say("Could not delete %s.", ui.deleteName);
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button(tr("Cancel")))
        ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}
static void preset_combo(const std::string &root, const Character &ch, const Costume &co, PresetUI &ui, const std::vector<Listed> &list, bool named) {
    std::string shown = ui.selected == kPresetShuffle ? kPresetShuffle + (ui.drawn.empty() ? "" : ": " + ui.drawn)
                        : named                      ? ui.selected + (ui.modified ? " *" : "")
                                                     : ui.modified ? tr("(unsaved)") : tr("(none)");
    tall_list();
    if (!ImGui::BeginCombo("##preset", shown.c_str()))
        return;
    if (ImGui::Selectable(tr("(none)"), ui.selected.empty())) // also from "(unsaved)": back to the costume as it comes
        pick(root, ch, co, ui, nullptr, "panel");
    if (list.size() > 1 && ImGui::Selectable(kPresetShuffle, ui.selected == kPresetShuffle) && ui.selected != kPresetShuffle)
        choose(ui, kPresetShuffle), ui.opensSeen = false, ui.status = tr("A preset is drawn at every load of the costume; untick one in the list to leave it out.");
    for (const Listed &one : list) {
        ImGui::PushID(one.label.c_str());
        if (ui.selected == kPresetShuffle) { // a tick before each one the shuffle can draw
            bool in = in_shuffle(ui, one.label);
            if (ImGui::Checkbox("##in", &in))
                WritePrivateProfileStringA("Preset shuffle off", off_key(ui, one.label).c_str(), in ? nullptr : "1", iniPath);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", tr("Included in (shuffle). Untick to leave it out."));
            ImGui::SameLine();
        }
        const bool chosen = one.label == ui.selected;
        if (ImGui::Selectable(one.label.c_str(), chosen))
            pick(root, ch, co, ui, &one, "panel");
        show_chosen(chosen);
        ImGui::PopID();
    }
    ImGui::EndCombo();
}
static void save_row(const std::string &root, const Character &ch, const Costume &co, PresetUI &ui, const std::vector<Listed> &list, const Listed *chosen) {
    ImGui::BeginDisabled(!chosen);
    if (ImGui::Button(tr("Save")) && save(root, ch, co, *chosen, ui.status))
        ui.checked = 0;
    flow(button_width(tr("Delete")));
    if (ImGui::Button(tr("Delete"))) {
        ui.deleteName = ui.selected;
        ImGui::OpenPopup(tr("Delete preset"));
    }
    ImGui::EndDisabled();
    const float saveAs = button_width(tr("Save as"));
    flow(60 + saveAs);
    ImGui::SetNextItemWidth(-(saveAs + ImGui::GetStyle().ItemSpacing.x));
    ImGui::InputTextWithHint("##name", tr("new preset name"), ui.name, sizeof ui.name);
    flow(saveAs);
    ImGui::BeginDisabled(!preset_name_valid(ui.name));
    if (ImGui::Button(tr("Save as"))) {
        Listed as{ui.name, ui.name, co.name};
        for (const Listed &old : list) // one already there keeps its spelling
            if (old.costume == co.name && lower(old.name) == lower(as.name))
                as = old;
        if (save(root, ch, co, as, ui.status))
            choose(ui, as.label), note_drawn(ui, as.label, "saved as");
    }
    ImGui::EndDisabled();
}
void presets_draw(const std::string &root, const Character &ch, const Costume &co) {
    PresetUI &ui = editor(ch, co);
    const std::vector<Listed> list = listed_presets(root, ch, co);
    const Listed *chosen = find_listed(list, ui.selected);
    if (ui.selected != kPresetShuffle && frame - ui.checked >= 30) { // whether the costume still looks as chosen (reads files: not every frame)
        PresetSnapshot now, saved = nothing_on(co);
        ui.modified = !current(ch, co, now) || (chosen && !read_listed(root, ch, co, *chosen, saved));
        if (chosen && chosen->costume != co.name)
            now.parts.clear(); // that preset does not speak of them
        ui.modified = ui.modified || !preset_same(now, saved);
        ui.checked = frame;
    }
    ImGui::PushID("presets");
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    ImGui::Text(tr("Preset (%d)"), (int)list.size());
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", tr("Every choice for this costume: mod, body shape, parts and repaint."));
    ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(-(button_width(tr("Random")) + ImGui::GetStyle().ItemSpacing.x));
    preset_combo(root, ch, co, ui, list, chosen != nullptr);
    ImGui::SameLine();
    ImGui::BeginDisabled(list.empty());
    if (ImGui::Button(tr("Random"))) {
        const std::string label = preset_random(labels_of(list), ui.drawn, (unsigned)rand());
        pick(root, ch, co, ui, find_listed(list, label), "random");
    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("%s", tr("Chooses one of the presets at random, not the one worn now."));
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::TableNextColumn();
    save_row(root, ch, co, ui, list, chosen);
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::TableNextColumn();
    ImGui::BeginDisabled(!chosen);
    if (ImGui::Button(tr("Export")))
        export_preset(root, ch, *chosen, ui);
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("%s", tr("Copy the selected saved preset to the clipboard."));
    flow(button_width(tr("Import")));
    if (ImGui::Button(tr("Import")))
        import_preset(root, ch, co, ui);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", tr("Add and apply a preset from the clipboard for this costume."));
    delete_popup(root, ch, ui, list);
    if (!ui.status.empty())
        ImGui::TextWrapped("%s", ui.status.c_str());
    ImGui::PopID();
}
void presets_frame(const std::string &root, const std::vector<Character> &tree) {
    if (++frame % 15 != 7) // not in the frame of the parts and tints checks
        return;
    for (const Character &ch : tree)
        for (const Costume &co : ch.costumes) {
            PresetUI &ui = editor(ch, co);
            if (ui.selected != kPresetShuffle)
                continue;
            const unsigned opens = costume_opens(co);
            const bool due = ui.opensSeen && opens != ui.opens;
            ui.opens = opens, ui.opensSeen = true;
            if (!due)
                continue;
            const std::vector<Listed> list = listed_presets(root, ch, co); // from the disk: only at a load
            std::vector<std::string> labels = labels_of(list);
            labels.erase(std::remove_if(labels.begin(), labels.end(), [&](const std::string &l) { return !in_shuffle(ui, l); }), labels.end());
            const Listed *which = find_listed(list, preset_random(labels, ui.drawn, (unsigned)rand()));
            PresetSnapshot want;
            if (labels.empty() || !which || !read_listed(root, ch, co, *which, want))
                continue;
            std::string status;
            const bool on = apply_snapshot(ch, co, want, which->label, which->costume == co.name, status);
            ui.status = tr("Shuffle: ") + status;
            if (on)
                note_drawn(ui, which->label, "shuffle");
        }
}
