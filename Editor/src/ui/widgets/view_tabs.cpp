#include "ui/widgets/view_tabs.h"

#include "strafe/ui/theme.h"

#include <imgui.h>
#include <imgui_internal.h>

namespace strafe::editor {

namespace {

// Space around the tabs, on the strip's left and top.
constexpr ImVec2 kStripPadding{8.0f, 6.0f};
constexpr ImVec2 kTabPadding{12.0f, 6.0f};
constexpr float kOverlineSize = 2.0f;

constexpr int kStyleColors = 6;
constexpr int kStyleVars = 3;

void pushStripStyle() {
  // Tab bars keep the frame padding they begin with.
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, kTabPadding);
  ImGui::PushStyleVar(ImGuiStyleVar_TabBarBorderSize, 0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_TabBarOverlineSize, kOverlineSize);
  ImGui::PushStyleColor(ImGuiCol_Tab, ui::color(ui::Color::Deep, 0.0f));
  ImGui::PushStyleColor(ImGuiCol_TabDimmed, ui::color(ui::Color::Deep, 0.0f));
  ImGui::PushStyleColor(ImGuiCol_TabHovered, ui::color(ui::Color::Raised));
  ImGui::PushStyleColor(ImGuiCol_TabSelected, ui::color(ui::Color::Surface));
  ImGui::PushStyleColor(ImGuiCol_TabDimmedSelected, ui::color(ui::Color::Surface));
  ImGui::PushStyleColor(ImGuiCol_TabSelectedOverline, ui::color(ui::Color::Accent));
}

void popStripStyle() {
  ImGui::PopStyleColor(kStyleColors);
  ImGui::PopStyleVar(kStyleVars);
}

} // namespace

bool beginViewTabs(const char *id) {
  pushStripStyle();

  const ImVec2 min = ImGui::GetCursorScreenPos();
  const ImVec2 max(min.x + ImGui::GetContentRegionAvail().x, min.y + kStripPadding.y + ImGui::GetFrameHeight());
  // Drawn before the tabs, so the selected one covers the bottom line and
  // opens onto its view.
  ImDrawList *draw_list = ImGui::GetWindowDrawList();
  draw_list->AddRectFilled(min, max, ui::colorU32(ui::Color::Deep));
  draw_list->AddLine({min.x, max.y - 0.5f}, {max.x, max.y - 0.5f}, ui::colorU32(ui::Color::Border));

  ImGui::SetCursorScreenPos({min.x + kStripPadding.x, min.y + kStripPadding.y});
  constexpr ImGuiTabBarFlags kFlags =
      ImGuiTabBarFlags_Reorderable | ImGuiTabBarFlags_AutoSelectNewTabs | ImGuiTabBarFlags_DrawSelectedOverline;
  if (!ImGui::BeginTabBar(id, kFlags)) {
    popStripStyle();
    return false;
  }
  return true;
}

void endViewTabs() {
  ImGui::EndTabBar();
  popStripStyle();
}

bool beginViewTab(const char *label, bool *open, ImGuiTabItemFlags flags) {
  const ImGuiTabBar &tab_bar = *ImGui::GetCurrentTabBar();
  // The tab bar's ids, which ImGui knows the selected and hovered tabs by.
  const ImGuiID tab_id = ImGui::GetID(label);
  const bool lit = tab_bar.SelectedTabId == tab_id || ImGui::GetHoveredID() == tab_id;
  ImGui::PushStyleColor(ImGuiCol_Text, ui::color(lit ? ui::Color::Text : ui::Color::TextMuted));
  const bool selected = ImGui::BeginTabItem(label, open, flags);
  ImGui::PopStyleColor();
  if (selected) {
    // Under the strip and flush with its left edge. The tab bar starts its
    // contents under the first tab instead.
    ImGui::SetCursorScreenPos({tab_bar.BarRect.Min.x - kStripPadding.x, tab_bar.BarRect.Max.y});
    // The view draws with the theme's style. Its dock nodes size their tab
    // bars from the frame padding, which has to match the panels' own.
    popStripStyle();
  }
  return selected;
}

void endViewTab() {
  pushStripStyle();
  ImGui::EndTabItem();
}

} // namespace strafe::editor
