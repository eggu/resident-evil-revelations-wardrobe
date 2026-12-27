// Body shape: the panel's section and the archives; live_shape.cpp puts a change on the loaded model. The shape (shape.h) belongs to a costume ([BodyShape] in the INI,
// whatever mod it wears). When the game opens the costume's archive, or its select screen archive, it gets a copy of the
// file it would have got with only the body model reshaped, made once per file and shape and kept in Wardrobe\\_cache.
#include <windows.h>
#include <cfloat>
#include <cstdio>
#include <map>
#include "imgui.h"
#include "lang.h"
#include "shape.h"
#include "ui_flow.h"
#include "wardrobe.h"

static const char *const kSection = "BodyShape";
static std::map<std::string, figure::Figure> shapes;      // redirectLock: costume ("1010") -> its shape, plain ones left out
static std::map<std::string, std::string> shapedSources;  // redirectLock: a shaped archive -> the file it was made from

void body_shape_init() {
    for (const char *costume : kRevCostumes) {
        char text[64];
        figure::Figure f;
        if (!figure::shapeable(costume) || !GetPrivateProfileStringA(kSection, costume, "", text, sizeof text, iniPath))
            continue;
        if (!figure::parse(text, f))
            log_line(("Body shape " + std::string(costume) + ": invalid value in the INI, ignored: " + text).c_str());
        else if (!f.plain())
            shapes[costume] = f;
    }
}
figure::Figure shape_of(const std::string &costume) {
    if (!figure::shapeable(costume))
        return figure::Figure();
    EnterCriticalSection(&redirectLock);
    auto it = shapes.find(costume);
    figure::Figure f = it == shapes.end() ? figure::Figure() : it->second;
    LeaveCriticalSection(&redirectLock);
    return f;
}
std::string body_shape_source(const std::string &file) {
    EnterCriticalSection(&redirectLock);
    auto it = shapedSources.find(file);
    std::string source = it == shapedSources.end() ? file : it->second;
    LeaveCriticalSection(&redirectLock);
    return source;
}
static bool write_file(const std::string &out, const std::vector<uint8_t> &data) {
    const std::string tmp = out + ".tmp";
    FILE *f = fopen(tmp.c_str(), "wb");
    bool okay = f && fwrite(data.data(), 1, data.size(), f) == data.size();
    if (f)
        okay = !fclose(f) && okay;
    okay = okay && MoveFileExA(tmp.c_str(), out.c_str(), MOVEFILE_REPLACE_EXISTING);
    if (!okay)
        DeleteFileA(tmp.c_str());
    return okay;
}
std::string body_shape_redirect(const std::string &key, const std::string &source) {
    Slot slot;
    if (!costume_slot(key, slot) || !figure::shapeable(slot.costume))
        return "";
    const figure::Figure f = shape_of(slot.costume);
    WIN32_FILE_ATTRIBUTE_DATA info;
    if (f.plain() || !source_info(source, info)) {
        shape_opened(source, source, slot.costume, figure::Figure());
        return "";
    }
    unsigned h = 2166136261u;
    for (char c : lower(source) + "|" + std::to_string(info.nFileSizeLow) + "|" + std::to_string(info.ftLastWriteTime.dwLowDateTime) + "|" +
                      std::to_string(info.ftLastWriteTime.dwHighDateTime))
        h = (h ^ (unsigned char)c) * 16777619u;
    unsigned shape = 2166136261u; // apart, so the cache tells another shape of the same source (cache_group)
    for (char c : figure::kFieldVersion + std::string("|") + figure::format(f))
        shape = (shape ^ (unsigned char)c) * 16777619u;
    char name[64];
    snprintf(name, sizeof name, "shape_pl%s-%08x-%08x.arc", slot.costume.c_str(), h, shape);
    const std::string folder = costumeRoot + "\\_cache", out = folder + "\\" + name;
    if (GetFileAttributesA(out.c_str()) == INVALID_FILE_ATTRIBUTES) {
        std::vector<uint8_t> data;
        if (read_file(source, data))
            data = figure::shaped_archive(data, f);
        CreateDirectoryA(folder.c_str(), nullptr);
        if (data.empty() || !write_file(out, data)) {
            log_line(("Body shape " + slot.costume + ": not made, the costume keeps its own body: " + source).c_str());
            shape_opened(source, source, slot.costume, figure::Figure());
            return "";
        }
        cache_added(out);
        log_line(("Body shape " + slot.costume + ": " + figure::format(f) + " made from " + source).c_str());
    }
    EnterCriticalSection(&redirectLock);
    shapedSources[out] = source;
    LeaveCriticalSection(&redirectLock);
    shape_opened(source, source, slot.costume, f);
    return out;
}

// ---- Panel ----
static void save_shape(const std::string &costume) {
    const figure::Figure f = shape_of(costume);
    if (!WritePrivateProfileStringA(kSection, costume.c_str(), f.plain() ? nullptr : figure::format(f).c_str(), iniPath))
        log_line("Could not save the body shape");
    log_line(("Body shape " + costume + ": " + figure::format(f)).c_str());
}
static void set_shape(const std::string &costume, const figure::Figure &f) { // the loaded model follows (live_shape.cpp), and the next load
    EnterCriticalSection(&redirectLock);
    if (f.plain())
        shapes.erase(costume);
    else
        shapes[costume] = f;
    LeaveCriticalSection(&redirectLock);
    shape_changed();
}
void body_shape_set(const std::string &costume, const figure::Figure &f) {
    if (f == shape_of(costume))
        return;
    set_shape(costume, f);
    save_shape(costume);
}
void shape_not_live(const std::string &costume) { // the select screen loads its model again, the game at the next request
    const Costume co{costume, {}};
    wardrobe_redirect(co);
    put_selection(Character(), co);
}
void body_shape_draw(const Character &, const Costume &co) {
    static std::string unsaved; // the costume a slider is held on: into the INI when it is let go
    bool held = false;
    if (figure::shapeable(co.name)) {
        figure::Figure f = shape_of(co.name);
        ImGui::PushID("bodyshape");
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        const bool open = open_section(tr(f.plain() ? "Body shape (off)###bodyshape" : "Body shape (on)###bodyshape"));
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", tr("Shows as you drag. Kept for the costume, whatever mod it wears."));
        ImGui::TableNextColumn();
        if (open) {
            static const char *const names[figure::kAxes] = {"bust", "waist", "hips", "thighs", "calves"};
            for (int i = 0; i < figure::kAxes; i++) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(tr(names[i]));
                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(-FLT_MIN);
                ImGui::PushID(i);
                if (ImGui::SliderInt("##shape", f.at(i), figure::kMin, figure::kMax[i], "%d%%", ImGuiSliderFlags_AlwaysClamp)) {
                    *f.at(i) = (*f.at(i) + figure::kStep / 2) / figure::kStep * figure::kStep;
                    if (!(f == shape_of(co.name)))
                        set_shape(co.name, f), unsaved = co.name;
                }
                held = held || ImGui::IsItemActive();
                ImGui::PopID();
            }
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TableNextColumn();
            ImGui::BeginDisabled(f.plain());
            if (ImGui::Button(tr("Reset")))
                set_shape(co.name, figure::Figure()), unsaved = co.name;
            ImGui::EndDisabled();
            ImGui::TreePop();
        }
        ImGui::PopID();
    }
    if (!unsaved.empty() && !held)
        save_shape(unsaved), unsaved.clear();
}
