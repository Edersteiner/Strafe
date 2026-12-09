#pragma once

#include "strafe/core/json_value.h"
#include "strafe/world/save_file.h"
#include "strafe/world/world.h"

#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace strafe::ecs {
class ComponentRegistry;
class Registry;
} // namespace strafe::ecs

// Turning the world into a SaveFile and back.
namespace strafe::world {

// Every pool of registry in order, each component written out in full. A
// pool of a type that isn't a [[component]] can't be written, so it's left
// out with a warning. Empty after logging a value JSON can't hold, like NaN.
std::optional<std::vector<SavedPool>> savePools(const ecs::ComponentRegistry &components, ecs::Registry &registry);

// Fills registry, which never had an entity, with the save's slots and
// pools. False after logging every error, with registry partly filled.
bool restoreRegistry(
    const ecs::ComponentRegistry &components, const SaveFile &save, ecs::Registry &registry, std::string_view source);

// {"component name": value, ...}
json::Value valuesObject(std::span<const ComponentValue> values);
// The inverse of valuesObject. Empty after logging an unknown component.
std::optional<std::vector<ComponentValue>>
valuesFromObject(const ecs::ComponentRegistry &components, const json::Value &object, std::string_view source);

} // namespace strafe::world
