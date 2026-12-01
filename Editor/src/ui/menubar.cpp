#include "menubar.h"

#include "editor_app.h"

#include "strafe/engine.h"
#include "strafe/ui/theme.h"

#include <imgui.h>

namespace strafe::editor {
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
      if (ImGui::MenuItem("Editor Log", nullptr, app.editorLog().open)) {
        app.editorLog().open = !app.editorLog().open;
      }
      ImGui::EndMenu();
    }

    if (app.project()) {
      const std::string &title = app.project()->game_data.title;
      ImGui::PushFont(ui::boldFont(), 0.0f);
      ImGui::SameLine(
          ImGui::GetWindowWidth() - ImGui::CalcTextSize(title.c_str()).x - (2.0f * ImGui::GetStyle().ItemSpacing.x));
      ImGui::TextColored(ui::color(ui::Color::TextMuted), "%s", title.c_str());
      ImGui::PopFont();
    }
    ImGui::EndMainMenuBar();
  }
}
} // namespace strafe::editor
