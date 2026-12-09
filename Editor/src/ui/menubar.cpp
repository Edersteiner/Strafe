#include "menubar.h"

#include "core/game_runner.h"
#include "core/project.h"
#include "editor_app.h"

#include "strafe/engine.h"
#include "strafe/ui/icons.h"
#include "strafe/ui/theme.h"
#include "strafe/ui/widgets/buttons.h"
#include "strafe/ui/widgets/text.h"

#include <imgui.h>

#include <string>

namespace strafe::editor {

namespace {

// What the runner is doing, beside its buttons. Empty while there's nothing to say.
struct RunnerStatus {
  std::string text;
  ui::Color color = ui::Color::TextMuted;
};

RunnerStatus statusOf(const GameRunner &runner) {
  switch (runner.state()) {
  case GameRunner::State::Building:
    return {.text = std::string(ui::icon::kBusy) + " Building"};
  case GameRunner::State::Running:
    return {.text = "Running", .color = ui::Color::Accent};
  case GameRunner::State::Idle:
    break;
  }
  if (runner.lastBuildFailed()) {
    return {.text = "Build failed", .color = ui::Color::Error};
  }
  return {};
}

float iconButtonWidth(const char *icon) {
  // flatButton's padding on both sides.
  return ImGui::CalcTextSize(icon).x + 8.0f;
}

// Right-aligned: the runner's status, build, play or stop, then the game's name.
void drawProjectControls(EditorApp &app, const Project &project) {
  GameRunner &runner = app.runner();
  const RunnerStatus status = statusOf(runner);
  const bool running = runner.state() == GameRunner::State::Running;
  const char *play_icon = running ? ui::icon::kStop : ui::icon::kPlay;
  const std::string &title = project.game_data.title;
  const float spacing = ImGui::GetStyle().ItemSpacing.x;

  ImGui::PushFont(ui::boldFont(), 0.0f);
  const float title_width = ImGui::CalcTextSize(title.c_str()).x;
  ImGui::PopFont();
  float width = iconButtonWidth(ui::icon::kHammer) + spacing + iconButtonWidth(play_icon) + spacing + title_width;
  if (!status.text.empty()) {
    width += ImGui::CalcTextSize(status.text.c_str()).x + spacing;
  }
  ImGui::SameLine(ImGui::GetWindowWidth() - width - (2.0f * spacing));

  if (!status.text.empty()) {
    ImGui::PushStyleColor(ImGuiCol_Text, ui::color(status.color));
    ImGui::TextUnformatted(status.text.c_str());
    ImGui::PopStyleColor();
    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("Show the build output");
    }
    if (ImGui::IsItemClicked()) {
      app.buildOutput().open = true;
    }
    ImGui::SameLine();
  }

  ImGui::BeginDisabled(runner.state() != GameRunner::State::Idle);
  if (ui::iconButton("build", ui::icon::kHammer, "Build the game, and read its game data again")) {
    runner.build(project);
  }
  ImGui::EndDisabled();
  ImGui::SameLine();
  ImGui::BeginDisabled(runner.state() == GameRunner::State::Building);
  if (running) {
    if (ui::iconButton("stop", ui::icon::kStop, "Stop the game")) {
      runner.stop();
    }
  } else if (ui::iconButton("play", ui::icon::kPlay, "Build the game, then run it")) {
    runner.play(project);
  }
  ImGui::EndDisabled();
  ImGui::SameLine();

  ImGui::PushFont(ui::boldFont(), 0.0f);
  ui::textMuted(title);
  ImGui::PopFont();
}

} // namespace

void showMenubar(EditorApp &app) {
  if (ImGui::BeginMainMenuBar()) {
    ImGui::PushFont(ui::boldFont(), 0.0f);
    ImGui::TextUnformatted("Strafe Editor");
    ImGui::PopFont();

    if (ImGui::BeginMenu("File")) {
      if (ImGui::MenuItem("Open Project...", nullptr, false, !app.project())) {
        app.chooseProject();
      }
      ImGui::Separator();
      if (ImGui::MenuItem("Quit")) {
        Engine::quit();
      }
      ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Tools")) {
      if (ImGui::MenuItem("Gamedata Explorer", nullptr, app.gameDataExplorer().open)) {
        app.gameDataExplorer().open = !app.gameDataExplorer().open;
      }
      if (ImGui::MenuItem("Save State Editor", nullptr, app.saveStateEditor().open)) {
        app.saveStateEditor().open = !app.saveStateEditor().open;
      }
      if (ImGui::MenuItem("Editor Log", nullptr, app.editorLog().open)) {
        app.editorLog().open = !app.editorLog().open;
      }
      if (ImGui::MenuItem("Build Output", nullptr, app.buildOutput().open)) {
        app.buildOutput().open = !app.buildOutput().open;
      }
      ImGui::EndMenu();
    }

    if (app.project()) {
      drawProjectControls(app, *app.project());
    }
    ImGui::EndMainMenuBar();
  }
}
} // namespace strafe::editor
