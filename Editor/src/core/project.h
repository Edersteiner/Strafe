#pragma once

#include "strafe/game_data.h"

#include <filesystem>
#include <string>
#include <string_view>

namespace strafe::editor {

// The currently loaded game to edit
struct Project {
  std::filesystem::path root;
  std::string name;
  gamedata::GameData game_data;

  // Null when the game has no such type or component. Don't keep the pointer
  // across frames, since reloading the game data replaces what it points at.
  const gamedata::Type *findType(std::string_view type_name) const;
  const gamedata::Component *findComponent(std::string_view component_name) const;
};

} // namespace strafe::editor
