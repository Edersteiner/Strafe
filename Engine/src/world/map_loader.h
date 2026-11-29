#pragma once

#include "strafe/world/map.h"

#include <string>

namespace strafe::ecs {
class ComponentRegistry;
class Registry;
} // namespace strafe::ecs

namespace strafe::world {

// A .map file, {"name": "...", "brushes": [...], "entities": [...]}, where
// each entity is placed from a .entity file with values changed on its
// components:
// {"entity": "assets/entities/goal.entity", "overrides": {"strafe::Transform": {"position": [0, 2, -8]}}}.
// Fills map and spawns the entities into registry. False after logging every
// error, with registry partly filled.
bool loadMap(const std::string &path, const ecs::ComponentRegistry &components, ecs::Registry &registry, Map &map);

} // namespace strafe::world
