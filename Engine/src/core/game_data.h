#pragma once

#include "strafe/game_data.h"

#include <string_view>

namespace strafe {

namespace ecs {
class ComponentRegistry;
class Schedule;
} // namespace ecs

namespace reflect {
class TypeRegistry;
} // namespace reflect

// Everything registered, as --dump-reflection writes it.
gamedata::GameData describeGame(
    std::string_view title, std::string_view executable, const reflect::TypeRegistry &types,
    const ecs::ComponentRegistry &components, const ecs::Schedule &systems);

} // namespace strafe
