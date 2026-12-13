#include "start_view.h"

#include "editor_app.h"

#include "core/main_thread.h"
#include "core/recent_projects.h"

#include "strafe/ui/image.h"
#include "strafe/ui/theme.h"

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cfloat>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace strafe::editor {

namespace {

constexpr float kCardWidth = 420.0f;
constexpr ImVec2 kCardPadding(32.0f, 28.0f);
constexpr float kCardRounding = 8.0f;
constexpr float kTitleSize = 30.0f;
constexpr std::string_view kLogo = "images/strafe.png";
constexpr float kButtonPaddingY = 8.0f;
constexpr float kRecentRowRounding = 6.0f;

// Centered on the card's width, which is the current window's.
void centeredText(std::string_view text) {
  const float width = ImGui::CalcTextSize(text.data(), text.data() + text.size()).x;
  ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), (ImGui::GetWindowWidth() - width) * 0.5f));
  ImGui::TextUnformatted(text.data(), text.data() + text.size());
}

// One recent project, its title over its folder. True when clicked.
bool recentRow(const RecentProject &project, bool missing) {
  const ImGuiStyle &style = ImGui::GetStyle();
  const float line = ImGui::GetTextLineHeight();
  const ImVec2 padding = style.FramePadding;
  const ImVec2 pos = ImGui::GetCursorScreenPos();
  const ImVec2 size(ImGui::GetContentRegionAvail().x, (2.0f * line) + style.ItemInnerSpacing.y + (2.0f * padding.y));
  const bool clicked = ImGui::InvisibleButton(project.path.c_str(), size);
  const bool hovered = ImGui::IsItemHovered();

  ImDrawList *draw_list = ImGui::GetWindowDrawList();
  if (hovered) {
    draw_list->AddRectFilled(pos, {pos.x + size.x, pos.y + size.y}, ui::colorU32(ui::Color::Hover), kRecentRowRounding);
  }
  const float left = pos.x + padding.x;
  const float right = pos.x + size.x - padding.x;
  ImGui::PushFont(ui::boldFont(), 0.0f);
  draw_list->AddText(
      {left, pos.y + padding.y}, ui::colorU32(missing ? ui::Color::TextMuted : ui::Color::Text), project.title.c_str());
  ImGui::PopFont();
  // Long folders end in an ellipsis rather than running off the card.
  const float path_y = pos.y + padding.y + line + style.ItemInnerSpacing.y;
  ImGui::PushStyleColor(ImGuiCol_Text, ui::color(ui::Color::TextMuted));
  ImGui::RenderTextEllipsis(
      draw_list, {left, path_y}, {right, path_y + line}, right, project.path.c_str(), nullptr, nullptr);
  ImGui::PopStyleColor();

  if (hovered && missing) {
    ImGui::SetTooltip("This folder no longer exists");
  }
  return clicked && !missing;
}

// The logo across the card, or the name in text when the logo can't load.
void drawTitle() {
  const ui::Image logo = ui::engineImage(kLogo);
  if (!logo.valid()) {
    ImGui::PushFont(ui::boldFont(), kTitleSize);
    centeredText("Strafe Editor");
    ImGui::PopFont();
    return;
  }
  const float width = ImGui::GetContentRegionAvail().x;
  ImGui::Image(logo.texture, {width, width * logo.size.y / logo.size.x});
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
    drawTitle();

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

    drawRecentProjects();

    card_height_ = ImGui::GetWindowHeight();
  }
  ImGui::EndChild();
  ImGui::PopStyleVar(2);
  ImGui::PopStyleColor(2);
}

void StartView::drawRecentProjects() {
  const std::vector<RecentProject> &projects = app_.recentProjects().projects;
  if (projects.empty()) {
    return;
  }
  ImGui::Dummy({0.0f, ImGui::GetStyle().ItemSpacing.y * 2.0f});
  ImGui::PushStyleColor(ImGuiCol_Text, ui::color(ui::Color::TextMuted));
  ImGui::SeparatorText("Recent");
  ImGui::PopStyleColor();

  std::optional<std::string> forget;
  for (const RecentProject &project : projects) {
    std::error_code error;
    const bool missing = !std::filesystem::is_directory(project.path, error);
    if (recentRow(project, missing)) {
      // Next frame, since opening a project changes the views being drawn now.
      postToMainThread([&app = app_, path = project.path] { app.openProject(path); });
    }
    if (ImGui::BeginPopupContextItem()) {
      if (ImGui::MenuItem("Remove from List")) {
        forget = project.path;
      }
      ImGui::EndPopup();
    }
  }
  // After the loop, which reads the list it changes.
  if (forget) {
    app_.forgetRecentProject(*forget);
  }
}

} // namespace strafe::editor
