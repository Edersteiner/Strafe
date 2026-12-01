#include "strafe/ui/widgets/lists.h"

#include "strafe/ui/widgets/text.h"

#include <imgui.h>

#include <string_view>

namespace strafe::ui {

bool beginSidePanel(const char *id, float width) {
  return ImGui::BeginChild(id, {width, 0.0f}, ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeX);
}

void endSidePanel() {
  ImGui::EndChild();
  ImGui::SameLine();
}

bool selectableWithNote(const char *label, std::string_view note, bool selected) {
  const bool clicked = ImGui::Selectable(label, selected);
  if (!note.empty()) {
    ImGui::SameLine();
    textMuted(note);
  }
  return clicked;
}

} // namespace strafe::ui
