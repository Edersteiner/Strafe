#pragma once

#include "strafe/core/math.h"
// Has the Serializer for handles, which the generated JSON code needs.
#include "strafe/resources.h" // IWYU pragma: keep

#include <string>
#include <vector>

namespace strafe::world {

// An axis aligned box of the map's static geometry.
struct [[reflect]] Brush {
  Vec3 min;
  Vec3 max;
  MaterialHandle material;

  // The unit cube scaled and moved onto the box.
  Transform transform() const { return {.position = 0.5f * (min + max), .scale = max - min}; }
};

// What a map holds besides its entities.
struct Map {
  std::string path;
  std::string name;
  std::vector<Brush> brushes;
};

} // namespace strafe::world

#include "strafe/world/map.gen.h"
