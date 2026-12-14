#pragma once

#include "strafe/world/brush.h"

#include <string>
#include <vector>

namespace strafe::world {

// What a map holds besides its entities.
struct Map {
  std::string path;
  std::string name;
  std::vector<Brush> brushes;
};

} // namespace strafe::world
