#include "strafe/ui/widgets/buttons.h"

#include "strafe/ui/theme.h"

#include <imgui.h>

#include <string>
#include <string_view>

namespace strafe::ui {

namespace {
constexpr float kFlatPaddingX = 4.0f;
} // namespace

bool flatButton(const char *label) {
  ImGui::PushStyleColor(ImGuiCol_Button, color(Color::Hover, 0.0f));
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, color(Color::Hover));
  ImGui::PushStyleColor(ImGuiCol_ButtonActive, color(Color::Pressed));
  // The usual height, so it lines up with text and other frames on its line.
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {kFlatPaddingX, ImGui::GetStyle().FramePadding.y});
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
  const bool clicked = ImGui::Button(label);
  ImGui::PopStyleVar(2);
  ImGui::PopStyleColor(3);
  return clicked;
}

bool iconButton(const char *id, std::string_view icon, std::string_view tooltip) {
  const std::string label = std::string(icon) + "##" + id;
  const bool clicked = flatButton(label.c_str());
  if (!tooltip.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
    ImGui::SetTooltip("%.*s", static_cast<int>(tooltip.size()), tooltip.data());
  }
  return clicked;
}

float iconButtonWidth(std::string_view icon) {
  return ImGui::CalcTextSize(icon.data(), icon.data() + icon.size()).x + (2.0f * kFlatPaddingX);
}

} // namespace strafe::ui
