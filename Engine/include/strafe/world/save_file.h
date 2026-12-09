#pragma once

#include "strafe/core/json.h"
#include "strafe/core/json_value.h"
#include "strafe/ecs/entity.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Written as [index, generation]. Only saves hold entity ids, since they only
// mean something to the registry they came from.
template <> struct strafe::json::Serializer<strafe::ecs::Entity> {
  static void write(Writer out, const ecs::Entity &entity) {
    const Writer elements = out.array();
    elements.unsignedInteger(entity.index);
    elements.unsignedInteger(entity.generation);
  }
  static bool read(Reader in, ecs::Entity &entity) {
    return in.arraySize(2) && in.forEachElement([&](size_t index, Reader element) {
      return json::read(element, index == 0 ? entity.index : entity.generation);
    });
  }
};

namespace strafe::world {

// One entity's component.
struct [[reflect]] SavedComponent {
  ecs::Entity entity;
  json::Value value;
};

// Every component of one type, in the order queries visit them.
struct [[reflect]] SavedPool {
  std::string component;
  std::vector<SavedComponent> components;
};

// An entity the map placed, so hot reload goes on working after a restore.
struct [[reflect]] SavedPlacement {
  std::string text;
  std::string definition;
  // Each component's value as the files gave it, by component name.
  json::Value values;
  ecs::Entity entity;
};

// Bumped whenever a reader of an older file would misread a newer one.
inline constexpr int64_t kSaveFormatVersion = 1;

// The world at the start of a frame. The registry comes back exactly, with
// its ids, free slots and pool orders, so the game goes on as it would have.
// The map's brushes come from its file.
struct [[reflect, file("save")]] SaveFile {
  int64_t format_version = kSaveFormatVersion;
  // Empty when no map was loaded.
  std::string map;
  std::vector<uint32_t> generations;
  std::vector<uint32_t> free_slots;
  std::vector<SavedPool> pools;
  std::vector<SavedPlacement> placements;
};

// Reads a save's text. The version is checked first, so a save from another
// format version fails with that rather than on its first unknown member.
// Empty after logging every problem.
std::optional<SaveFile> parseSave(std::string_view text, std::string_view source);

} // namespace strafe::world

#include "strafe/world/save_file.gen.h"
