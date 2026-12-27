// The panel's rows of controls wrap like text: a control goes on the current line when it fits in what is left of its
// table cell (or the window), else on the next line, so a narrow panel never cuts one off.
#pragma once
#include <algorithm>
#include <cfloat>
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

// ---- The window grows with what is opened ----
// Opening a section makes the window tall enough for all of it, up to the screen's height. It never shrinks by itself,
// and a height set by hand stays until the next section is opened.
inline int growFrames = 0;
inline bool open_section(const char *label) { // ImGui::TreeNode
    const bool open = ImGui::TreeNode(label);
    if (open && ImGui::IsItemToggledOpen())
        growFrames = 3; // the table's columns, and with them wrapped text, settle a frame later
    return open;
}
inline void grow_window() { // after everything in the window, before ImGui::End
    if (growFrames <= 0)
        return;
    growFrames--;
    const float screen = ImGui::GetIO().DisplaySize.y;
    const float content = ImGui::GetCursorPosY() - ImGui::GetStyle().ItemSpacing.y + ImGui::GetStyle().WindowPadding.y;
    const float height = std::min(content, screen);
    const ImVec2 at = ImGui::GetWindowPos(), size = ImGui::GetWindowSize();
    if (height <= size.y)
        return;
    ImGui::SetWindowSize(ImVec2(size.x, height));
    if (at.y + height > screen) // no room below: up
        ImGui::SetWindowPos(ImVec2(at.x, screen - height));
}

// ---- A long list ----
// Before BeginCombo: the list may take the larger room above or below its box, not ImGui's eight rows.
inline void tall_list() {
    const float top = ImGui::GetCursorScreenPos().y, below = ImGui::GetIO().DisplaySize.y - top - ImGui::GetFrameHeight();
    const float room = std::max(top, below) - ImGui::GetStyle().DisplaySafeAreaPadding.y * 2;
    ImGui::SetNextWindowSizeConstraints(ImVec2(0, 0), ImVec2(FLT_MAX, std::max(room, ImGui::GetFrameHeight() * 8)));
}
// After each entry: the list opens with the chosen one in its middle.
inline void show_chosen(bool chosen) {
    if (chosen && ImGui::IsWindowAppearing())
        ImGui::SetScrollHereY(0.5f);
}
