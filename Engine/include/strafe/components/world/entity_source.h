#pragma once

#include <string>

namespace strafe {

// The entity definition a map placed the entity from.
struct [[component]] EntitySource {
  std::string path;
};

} // namespace strafe

#include "strafe/components/world/entity_source.gen.h"
