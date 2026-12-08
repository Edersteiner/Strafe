#pragma once

#include "strafe/ecs/entity.h"
#include "strafe/world/map.h"

#include <string>
#include <vector>

namespace strafe::ecs {
class ComponentRegistry;
class Registry;
} // namespace strafe::ecs

namespace strafe::world {

// One entity a map placed.
struct PlacedEntity {
  // The placement as the map has it, to tell it from others when the map
  // changes.
  std::string text;
  std::string definition;
  ecs::Entity entity;
};

// A .map file, {"name": "...", "brushes": [...], "entities": [...]}, where
// each entity is placed from a .entity file with values changed on its
// components:
// {"entity": "assets/entities/goal.entity", "overrides": {"strafe::Transform": {"position": [0, 2, -8]}}}.
// Fills map and spawns the entities into registry, with each placement in
// placed in the map's order, and every definition it read in definitions.
// False after logging every error, with registry partly filled.
bool loadMap(
    const std::string &path, const ecs::ComponentRegistry &components, ecs::Registry &registry, Map &map,
    std::vector<PlacedEntity> &placed, std::vector<std::string> &definitions);

} // namespace strafe::world
