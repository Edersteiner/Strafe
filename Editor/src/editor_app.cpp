#include "editor_app.h"

#include "strafe/engine.h"

#include <imgui.h>

namespace strafe::editor {

bool EditorApp::onInit() { return true; }

void EditorApp::onRender() {
  if (ImGui::BeginMainMenuBar()) {
    if (ImGui::BeginMenu("File")) {
      if (ImGui::MenuItem("Quit")) {
        Engine::quit();
      }
      ImGui::EndMenu();
    }
    ImGui::EndMainMenuBar();
  }
}

} // namespace strafe::editor
