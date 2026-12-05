#pragma once

#include "strafe/core/json.h"
#include "strafe/core/json_value.h"
#include "strafe/world/map.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace strafe::editor {

// An entity in a map: its definition, with values changed on the fields that
// the definition exposes.
struct [[reflect]] Placement {
  // A .entity file or a built-in definition, like "builtin:directional_light".
  std::string entity;
  // By component, like {"strafe::Transform": {"position": [0, 2, -8]}}.
  json::Value overrides{json::Value::Object{}};
};

// A .map file as the editor changes it. The game reads the same file into
// world::Map and its entities, with its own loader, so this isn't a [[file]]
// type.
struct [[reflect]] MapDocument {
  std::string name;
  std::vector<world::Brush> brushes;
  std::vector<Placement> entities;
};

// A brush or a placement in a map, by its index.
struct MapItem {
  enum class Kind : uint8_t { Brush, Entity };

  Kind kind = Kind::Brush;
  size_t index = 0;

  bool operator==(const MapItem &) const = default;
};

// Sets one field of a component in the placement's overrides, like
// ("strafe::Transform", "position", [0, 2, -8]).
void setOverride(Placement &placement, std::string_view component, std::string_view field, json::Value value);
// Replaces every override of a component. An empty object removes them.
void setOverrides(Placement &placement, std::string_view component, json::Value values);

// "Brush 3 (stone)", after its material.
std::string brushLabel(const world::Brush &brush, size_t index);

// A value as JSON, the way the game writes it.
template <typename T> json::Value jsonOf(const T &value) {
  const std::optional<std::string> text = json::toString(value);
  return text ? json::fromString<json::Value>(*text).value_or(json::Value{}) : json::Value{};
}

// Logs why when the file can't be read.
std::optional<MapDocument> loadMapDocument(std::string_view path);
bool saveMapDocument(std::string_view path, const MapDocument &document);

// Whether the item is still in the document, after an undo or a removal.
bool contains(const MapDocument &document, MapItem item);
// Removes the item. Later items of its kind move down one index.
void remove(MapDocument &document, MapItem item);

} // namespace strafe::editor

#include "map/map_document.gen.h"
