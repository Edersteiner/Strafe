#pragma once

#include "strafe/core/types/transform.h"
#include "strafe/renderer/material.h"
#include "strafe/renderer/material_instance.h"
#include "strafe/resources.h" // IWYU pragma: keep

#include <string_view>

namespace strafe {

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

// Draws every MeshRenderer at its entity's Transform.
[[system(stage = "render")]] void drawMeshes(const Transform &transform, const MeshRenderer &mesh_renderer);

} // namespace strafe

#include "strafe/components/rendering/mesh_renderer.gen.h"
