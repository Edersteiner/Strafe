#pragma once

#include <string>
#include <string_view>

namespace strafe {

namespace ecs {
class ComponentRegistry;
class Schedule;
} // namespace ecs

namespace reflect {
class TypeRegistry;
} // namespace reflect

struct GameData {
  std::string_view title;
  const reflect::TypeRegistry &types;
  const ecs::ComponentRegistry &components;
  const ecs::Schedule &systems;
};

// As JSON, with "format_version" first. Creates the folders on the way.
bool writeGameData(const std::string &path, const GameData &data);

} // namespace strafe
