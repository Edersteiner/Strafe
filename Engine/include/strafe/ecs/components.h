#pragma once

#include "strafe/core/types/vec3.h"
#include "strafe/renderer/material.h"
#include "strafe/renderer/material_instance.h"
// Has the Serializer for handles, which the generated JSON code needs.
#include "strafe/resources.h" // IWYU pragma: keep

#include <string>
#include <string_view>

namespace strafe {

// What Registry::find and the console know an entity by.
struct [[component]] Name {
  std::string value;
};

// Draws the mesh with the material at the entity's Transform.
struct [[component]] MeshRenderer {
  MeshHandle mesh;
  MaterialHandle material;
  // This entity's own copy of material, made by the first setParam. Not
  // saved, since it only lives while the game runs.
  [[skip]] MaterialInstance instance;

  // Changes the material of this entity alone. Fails when material isn't
  // loaded or the parameter is wrong.
  bool setParam(std::string_view name, const renderer::MaterialParam &value);
  // The instance when it was made from material, otherwise material itself.
  renderer::MaterialId drawMaterial() const;
};

// Light from one direction, like the sun, and the ambient light everywhere.
struct [[component]] DirectionalLight {
  Vec3 direction{-0.4f, -1.0f, -0.6f};
  Vec3 color{1.0f};
  Vec3 ambient{0.12f, 0.13f, 0.16f};
};

// The entity definition a map placed the entity from.
struct [[component]] EntitySource {
  std::string path;
};

} // namespace strafe

#include "strafe/ecs/components.gen.h"
