#include "core/project.h"

#include "strafe/game_data.h"

#include <algorithm>
#include <filesystem>
#include <string_view>
#include <system_error>

namespace strafe::editor {

// Linear, since a game has tens of types. An index can replace this without
// changing callers.
const gamedata::Type *Project::findType(std::string_view type_name) const {
  const auto found = std::ranges::find(game_data.types, type_name, &gamedata::Type::name);
  return found == game_data.types.end() ? nullptr : &*found;
}

const gamedata::Component *Project::findComponent(std::string_view component_name) const {
  const auto found = std::ranges::find(game_data.components, component_name, &gamedata::Component::name);
  return found == game_data.components.end() ? nullptr : &*found;
}

std::filesystem::path findXmakeProject(const std::filesystem::path &folder) {
  std::filesystem::path found;
  std::error_code error;
  for (std::filesystem::path current = folder; !current.empty(); current = current.parent_path()) {
    if (std::filesystem::is_regular_file(current / "xmake.lua", error)) {
      found = current;
    }
    if (current == current.parent_path()) {
      break;
    }
  }
  return found;
}

} // namespace strafe::editor
