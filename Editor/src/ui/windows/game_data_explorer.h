#pragma once

#include "core/project.h"

#include <imgui.h>

#include <cstdint>
#include <optional>
#include <string>

namespace strafe::editor {

// Everything the open game's .gamedata describes: its components, types,
// built-in entities and systems.
class GameDataExplorer {
public:
  void draw(const std::optional<Project> &project);

  bool open = false;

private:
  enum class Tab : uint8_t { Components, Types, BuiltinEntities, Systems };

  // Like ImGui::BeginTabItem, and selects the tab when a link asked for it.
  bool beginTab(const char *label, Tab tab);

  void drawComponents(const Project &project);
  void drawTypes(const Project &project);
  void drawBuiltinEntities(const Project &project);
  void drawSystems(const Project &project);

  void drawType(const Project &project, const gamedata::Type &type);
  void drawRecord(const Project &project, const gamedata::Type &type, const gamedata::Component *component);
  // A type name that opens the type in the Types tab when clicked.
  void typeLink(const Project &project, const std::string &name);

  // Selections are names, not pointers, so they survive the game data being reloaded.
  std::string selected_component_;
  std::string selected_type_;
  std::string selected_entity_;
  // Set by a type link, and used up by the next frame's tab bar.
  std::optional<Tab> pending_tab_;
  ImGuiTextFilter component_filter_;
  ImGuiTextFilter type_filter_;
};

} // namespace strafe::editor
