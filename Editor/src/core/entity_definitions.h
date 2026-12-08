#pragma once

#include "strafe/core/file_watcher.h"
#include "strafe/core/json_value.h"
#include "strafe/ecs/entity.h"

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace strafe::ecs {
class Registry;
} // namespace strafe::ecs

// Entity definitions as JSON, written like a .entity file.
namespace strafe::editor {

struct Project;

// The definition's "components", or null when it has none.
const json::Value::Object *componentsOf(const json::Value &definition);
// Adds an empty "components" when there's none, so one can be added.
json::Value::Object &componentsOf(json::Value &definition);

// "strafe::Transform" as "Transform", for headers that have the full name in
// a tooltip.
std::string_view shortName(std::string_view component);

// Over's members replace under's, and records merge member by member, the way
// a definition's values go over a component's defaults.
json::Value overlay(const json::Value &under, const json::Value &over);

// Transform, whose fields maps can always change, since placing an entity is
// what a map is for.
bool alwaysExposed(std::string_view component);
// The fields of a component that the definition exposes to maps, by name.
std::vector<std::string> exposedFields(const json::Value &definition, std::string_view component);
// Replaces the component's exposed fields, leaving out what's empty so a
// definition that exposes nothing has no "exposed".
void setExposedFields(json::Value &definition, std::string_view component, const std::vector<std::string> &fields);
// Leaves only the fields of value that maps may change, as the game does
// when it reads a map.
json::Value exposedOnly(const json::Value &definition, std::string_view component, const json::Value &value);

// Reads value into the entity's component, adding it. Only the engine's
// components can be read, since the game's types aren't linked. False for
// any other, or after logging why the value can't be read.
bool readComponent(
    ecs::Registry &registry, ecs::Entity entity, std::string_view component, const json::Value &value,
    std::string_view source);

// Entity definitions read once each, by the path a map places them by: a
// .entity file or one of the game's built-in definitions.
class DefinitionCache {
public:
  DefinitionCache() = default;
  ~DefinitionCache();
  // The watches call back into the cache, so it stays where it is.
  DefinitionCache(const DefinitionCache &) = delete;
  DefinitionCache &operator=(const DefinitionCache &) = delete;

  // Null when the file can't be read, which is logged once.
  const json::Value *find(const Project &project, const std::string &path);
  // Forgets files that changed on disk, so the next find reads them again.
  // True when any did.
  bool forgetChanged();

private:
  struct Entry {
    std::optional<json::Value> definition;
    // Invalid for built-in definitions, which no file holds.
    WatchId watch;
    bool changed = false;
  };

  std::map<std::string, Entry, std::less<>> entries_;
};

} // namespace strafe::editor
