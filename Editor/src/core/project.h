#pragma once

#include "strafe/game_data.h"

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace strafe::editor {

// The model the material view shows a material on.
struct [[reflect]] MaterialPreview {
  std::string material;
  std::string model;
};

// What the editor remembers about one game between sessions, kept in the
// game's folder.
struct [[reflect, file("project")]] ProjectData {
  // Only for materials previewed on something other than the default sphere.
  std::vector<MaterialPreview> material_previews;
};

// The currently loaded game to edit
struct Project {
  std::filesystem::path root;
  // Where xmake runs for this game: the root project above it, see
  // findXmakeProject.
  std::filesystem::path xmake_project;
  std::string name;
  gamedata::GameData game_data;
  ProjectData data;

  // .strafe/editor.project in the game's folder.
  std::filesystem::path dataPath() const;
  // Writes data, after logging why when it can't.
  bool saveData() const;

  // The model the material is previewed on, empty for the default.
  std::string_view previewModel(std::string_view material) const;
  // Remembers it and saves. An empty model forgets the material's.
  void setPreviewModel(std::string_view material, std::string_view model);

  // Null when the game has no such type or component. Don't keep the pointer
  // across frames, since reloading the game data replaces what it points at.
  const gamedata::Type *findType(std::string_view type_name) const;
  const gamedata::Component *findComponent(std::string_view component_name) const;
};

// The highest folder at or above folder with an xmake.lua, which is the project
// xmake itself finds from inside folder. Empty when there's none.
std::filesystem::path findXmakeProject(const std::filesystem::path &folder);

} // namespace strafe::editor

#include "core/project.gen.h"
