#include "ui/widgets/document_buttons.h"

#include "strafe/ui/icons.h"
#include "strafe/ui/theme.h"
#include "strafe/ui/widgets/buttons.h"

#include <imgui.h>

#include <algorithm>

namespace strafe::editor {

namespace {

constexpr const char *kReloadPopup = "reload";

} // namespace

DocumentAction documentShortcuts() {
  constexpr ImGuiInputFlags kGlobal = ImGuiInputFlags_RouteGlobal;
  if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_S, kGlobal)) {
    return DocumentAction::Save;
  }
  if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Z, kGlobal)) {
    return DocumentAction::Undo;
  }
  if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z, kGlobal) ||
      ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Y, kGlobal)) {
    return DocumentAction::Redo;
  }
  return DocumentAction::None;
}

DocumentAction documentButtons(const DocumentState &state) {
  float width = 0.0f;
  for (const char *icon : {ui::icon::kUndo, ui::icon::kRedo, ui::icon::kSave, ui::icon::kRefresh}) {
    width += ui::iconButtonWidth(icon);
  }
  const float right = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
  ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), right - width));

  DocumentAction action = DocumentAction::None;
  ImGui::BeginDisabled(!state.can_undo);
  if (ui::iconButton("undo", ui::icon::kUndo, "Undo (Ctrl+Z)")) {
    action = DocumentAction::Undo;
  }
  ImGui::EndDisabled();
  ImGui::SameLine(0.0f, 0.0f);
  ImGui::BeginDisabled(!state.can_redo);
  if (ui::iconButton("redo", ui::icon::kRedo, "Redo (Ctrl+Shift+Z)")) {
    action = DocumentAction::Redo;
  }
  ImGui::EndDisabled();
  ImGui::SameLine(0.0f, 0.0f);
  ImGui::BeginDisabled(!state.unsaved);
  if (ui::iconButton("save", ui::icon::kSave, "Save (Ctrl+S)")) {
    action = DocumentAction::Save;
  }
  ImGui::EndDisabled();
  ImGui::SameLine(0.0f, 0.0f);
  if (ui::iconButton("reload", ui::icon::kRefresh, "Read the file again")) {
    if (state.unsaved) {
      ImGui::OpenPopup(kReloadPopup);
    } else {
      action = DocumentAction::Reload;
    }
  }
  if (ImGui::BeginPopup(kReloadPopup)) {
    ImGui::TextUnformatted("Reading the file again loses the unsaved changes.");
    if (ImGui::Button("Discard Changes")) {
      action = DocumentAction::Reload;
      ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel")) {
      ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
  }
  return action;
}

DiskChoice diskChangeNotice() {
  DiskChoice choice = DiskChoice::None;
  ImGui::AlignTextToFramePadding();
  ImGui::PushStyleColor(ImGuiCol_Text, ui::color(ui::Color::Warning));
  ImGui::TextUnformatted(ui::icon::kWarning);
  ImGui::SameLine();
  ImGui::TextUnformatted("Changed on disk");
  ImGui::PopStyleColor();
  ImGui::SetItemTooltip("Another program changed the file while this had unsaved changes");
  ImGui::SameLine();
  if (ui::flatButton("Reload")) {
    choice = DiskChoice::Reload;
  }
  ImGui::SetItemTooltip("Show the file's version. Undo brings back yours");
  ImGui::SameLine(0.0f, 0.0f);
  if (ui::flatButton("Keep Mine")) {
    choice = DiskChoice::KeepMine;
  }
  ImGui::SetItemTooltip("Keep this version, which saving writes over the file");
  return choice;
}

} // namespace strafe::editor
