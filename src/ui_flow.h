// The panel's rows of controls wrap like text: a control goes on the current line when it fits in what is left of its
// table cell (or the window), else on the next line, so a narrow panel never cuts one off.
#pragma once
#include <algorithm>
#include "imgui.h"

inline float button_width(const char *label) { return ImGui::CalcTextSize(label, nullptr, true).x + ImGui::GetStyle().FramePadding.x * 2; }
// In place of ImGui::SameLine() before a control `width` wide.
inline void flow(float width) {
    ImGui::SameLine();
    if (ImGui::GetContentRegionAvail().x < width)
        ImGui::NewLine();
}
// A fixed control width, no wider than what is left.
inline float fit(float width) { return std::max(40.0f, std::min(width, ImGui::GetContentRegionAvail().x)); }
