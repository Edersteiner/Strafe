#pragma once

#include "strafe/game_data.h"

#include <filesystem>
#include <string>
#include <string_view>

namespace strafe::editor {

// The currently loaded game to edit
struct Project {
  std::filesystem::path root;
  // Where xmake runs for this game: the root project above it, see
  // findXmakeProject.
  std::filesystem::path xmake_project;
  std::string name;
  gamedata::GameData game_data;

  // Null when the game has no such type or component. Don't keep the pointer
  // across frames, since reloading the game data replaces what it points at.
  const gamedata::Type *findType(std::string_view type_name) const;
  const gamedata::Component *findComponent(std::string_view component_name) const;
};

// The highest folder at or above folder with an xmake.lua, which is the project
// xmake itself finds from inside folder. Empty when there's none.
std::filesystem::path findXmakeProject(const std::filesystem::path &folder);

} // namespace strafe::editor
