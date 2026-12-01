#include "core/project.h"

#include "strafe/game_data.h"

#include <algorithm>
#include <string_view>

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

} // namespace strafe::editor
