#pragma once

#include "strafe/resources.h"

#include <string>

namespace strafe {

// What Registry::find and the console know an entity by.
struct [[component]] Name {
  std::string value;
};

// Draws the mesh with the material at the entity's Transform.
struct [[component]] MeshRenderer {
  MeshHandle mesh;
  MaterialHandle material;
};

} // namespace strafe

#include "strafe/ecs/components.gen.h"
