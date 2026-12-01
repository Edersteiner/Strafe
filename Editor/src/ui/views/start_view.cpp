#include "start_view.h"

#include "editor_app.h"

#include "strafe/ui/theme.h"

#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <string>
#include <string_view>

namespace strafe::editor {

namespace {

constexpr float kCardWidth = 420.0f;
constexpr ImVec2 kCardPadding(32.0f, 28.0f);
constexpr float kCardRounding = 8.0f;
constexpr float kTitleSize = 30.0f;
constexpr float kButtonPaddingY = 8.0f;

// Centered on the card's width, which is the current window's.
void centeredText(std::string_view text) {
  const float width = ImGui::CalcTextSize(text.data(), text.data() + text.size()).x;
  ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), (ImGui::GetWindowWidth() - width) * 0.5f));
  ImGui::TextUnformatted(text.data(), text.data() + text.size());
}

} // namespace

void StartView::drawContents() {
  const ImVec2 available = ImGui::GetContentRegionAvail();
  const ImVec2 cursor = ImGui::GetCursorPos();
  ImGui::SetCursorPos(
      {cursor.x + std::max(0.0f, (available.x - kCardWidth) * 0.5f),
       cursor.y + std::max(0.0f, (available.y - card_height_) * 0.5f)});

  ImGui::PushStyleColor(ImGuiCol_ChildBg, ui::color(ui::Color::Raised));
  ImGui::PushStyleColor(ImGuiCol_Border, ui::color(ui::Color::BorderStrong));
  ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, kCardRounding);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, kCardPadding);
  constexpr ImGuiChildFlags kCard =
      ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_AutoResizeY;
  if (ImGui::BeginChild("card", {kCardWidth, 0.0f}, kCard)) {
    ImGui::PushFont(ui::boldFont(), kTitleSize);
    centeredText("Strafe Editor");
    ImGui::PopFont();

    ImGui::PushStyleColor(ImGuiCol_Text, ui::color(ui::Color::TextMuted));
    centeredText("Open a game's folder to start editing");
    ImGui::PopStyleColor();

    ImGui::Dummy({0.0f, ImGui::GetStyle().ItemSpacing.y * 3.0f});

    ImGui::PushStyleColor(ImGuiCol_Button, ui::color(ui::Color::Accent, 0.85f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ui::color(ui::Color::AccentBright));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ui::color(ui::Color::Accent));
    ImGui::PushStyleColor(ImGuiCol_Text, ui::color(ui::Color::Deep));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {ImGui::GetStyle().FramePadding.x, kButtonPaddingY});
    ImGui::PushFont(ui::boldFont(), 0.0f);
    if (ImGui::Button("Open Project...", {-FLT_MIN, 0.0f})) {
      app_.chooseProject();
    }
    ImGui::PopFont();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(4);

    card_height_ = ImGui::GetWindowHeight();
  }
  ImGui::EndChild();
  ImGui::PopStyleVar(2);
  ImGui::PopStyleColor(2);
}

} // namespace strafe::editor
