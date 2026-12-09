#pragma once

#include "strafe/ecs/entity.h"
#include "strafe/world/world.h"

#include <cstddef>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace strafe::ecs {
class ComponentRegistry;
class Registry;
} // namespace strafe::ecs

// How a map reloads while the game runs: what its files give each entity,
// and which placements of the changed map continue which of the old one.
namespace strafe::world {

// Every component of entity, written out in full.
std::vector<ComponentValue>
componentValues(const ecs::ComponentRegistry &components, ecs::Registry &registry, ecs::Entity entity);

// A new entity with the values read into its components.
ecs::Entity spawn(ecs::Registry &registry, std::span<const ComponentValue> values, std::string_view source);

// Puts on entity what changed between the files' values before and after,
// and leaves the rest as the game has it: changed fields are written, and
// components the files add or remove are added or removed. A component the
// game removed stays removed. True when the files changed anything.
bool merge(
    ecs::Registry &registry, ecs::Entity entity, std::span<const ComponentValue> before,
    std::span<const ComponentValue> after, std::string_view source);

struct PlacementKey {
  std::string_view text;
  std::string_view definition;
};

// For each placement after, the one before it continues, if any. Equal
// placements match in order, like lines in a text diff, and the unmatched
// ones between two matches pair up in order when they place the same
// definition, as a placement that was edited.
std::vector<std::optional<size_t>>
matchPlacements(std::span<const PlacementKey> before, std::span<const PlacementKey> after);

} // namespace strafe::world
