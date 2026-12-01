#pragma once

#include <imgui.h>

namespace strafe::ui {

// A tab bar inside a window. The selected tab and its contents share one
// raised panel, so they stand out from the window. Docked windows keep the
// theme's tabs, whose selected tab merges with the window instead.
bool beginTabs(const char *id, ImGuiTabBarFlags flags = ImGuiTabBarFlags_None);
// Only after beginTabs returned true.
void endTabs();

// Like ImGui::BeginTabItem, and the tab's contents go on the panel.
bool beginTab(const char *label, ImGuiTabItemFlags flags = ImGuiTabItemFlags_None);
// Only after beginTab returned true.
void endTab();

} // namespace strafe::ui
