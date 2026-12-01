#include "strafe/ui/widgets/tabs.h"

#include "strafe/ui/theme.h"

#include <imgui.h>

namespace strafe::ui {

namespace {

constexpr int kTabColors = 2;

} // namespace

bool beginTabs(const char *id, ImGuiTabBarFlags flags) {
  ImGui::PushStyleColor(ImGuiCol_TabSelected, color(Color::Panel));
  ImGui::PushStyleColor(ImGuiCol_TabDimmedSelected, color(Color::Panel));
  // The panel's top edge takes the line's place, so its top corners can round.
  ImGui::PushStyleVar(ImGuiStyleVar_TabBarBorderSize, 0.0f);
  if (!ImGui::BeginTabBar(id, flags)) {
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(kTabColors);
    return false;
  }
  return true;
}

void endTabs() {
  ImGui::EndTabBar();
  ImGui::PopStyleVar();
  ImGui::PopStyleColor(kTabColors);
}

bool beginTab(const char *label, ImGuiTabItemFlags flags) {
  if (!ImGui::BeginTabItem(label, nullptr, flags)) {
    return false;
  }
  // The tab just submitted, which the panel joins without a rounded corner.
  const ImVec2 tab_min = ImGui::GetItemRectMin();
  const ImVec2 tab_max = ImGui::GetItemRectMax();

  // Up against the tab bar, without the usual gap between items.
  ImGui::SetCursorPosY(ImGui::GetCursorPosY() - ImGui::GetStyle().ItemSpacing.y);
  ImGui::BeginChild("##tab_panel", {0.0f, 0.0f}, ImGuiChildFlags_AlwaysUseWindowPadding);

  const ImVec2 min = ImGui::GetWindowPos();
  const ImVec2 max(min.x + ImGui::GetWindowWidth(), min.y + ImGui::GetWindowHeight());
  const float rounding = ImGui::GetStyle().ChildRounding;
  ImDrawFlags corners = ImDrawFlags_RoundCornersBottom;
  if (tab_min.x > min.x + rounding) {
    corners |= ImDrawFlags_RoundCornersTopLeft;
  }
  if (tab_max.x < max.x - rounding) {
    corners |= ImDrawFlags_RoundCornersTopRight;
  }
  // Drawn first, so it sits behind the contents. The child clips to inside its
  // padding, so the clip rect is widened to the whole panel.
  ImDrawList *draw_list = ImGui::GetWindowDrawList();
  draw_list->PushClipRect(min, max, false);
  draw_list->AddRectFilled(min, max, colorU32(Color::Panel), rounding, corners);
  draw_list->PopClipRect();
  return true;
}

void endTab() {
  ImGui::EndChild();
  ImGui::EndTabItem();
}

} // namespace strafe::ui
