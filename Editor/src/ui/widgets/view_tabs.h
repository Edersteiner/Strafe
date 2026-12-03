#pragma once

#include <imgui.h>

namespace strafe::editor {

// The tab bar holding the open views, on a dark strip along the top of the
// window. The selected tab carries the accent and opens onto its view.
bool beginViewTabs(const char *id);
// Only after beginViewTabs returned true.
void endViewTabs();

// Like ImGui::BeginTabItem. Tabs that aren't selected have muted labels.
bool beginViewTab(const char *label, bool *open, ImGuiTabItemFlags flags = ImGuiTabItemFlags_None);
// Only after beginViewTab returned true.
void endViewTab();

} // namespace strafe::editor
