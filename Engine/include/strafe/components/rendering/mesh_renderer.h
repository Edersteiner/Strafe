#pragma once

#include "strafe/core/types/transform.h"
#include "strafe/renderer/material.h"
#include "strafe/renderer/material_instance.h"
#include "strafe/renderer/mesh.h"
#include "strafe/resources.h" // IWYU pragma: keep

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace strafe {

// Changes to one mesh of a MeshRenderer's model.
struct [[reflect]] MeshSettings {
  // The mesh's name in the model.
  [[part_of("model")]] std::string name;
  // Drawn with instead of the model's own material. Null keeps that.
  MaterialHandle material;
  // On top of the mesh's place in the model.
  Transform offset;
};

// Draws every mesh of the model at the entity's Transform.
struct [[component]] MeshRenderer {
  ModelHandle model;
  // Places the model relative to the entity.
  Transform offset;
  // For meshes of the model by name. Meshes without one draw as the model has them.
  std::vector<MeshSettings> meshes;
  // This entity's own copies of its meshes' materials, by the model's mesh
  // index, made by the first setParam. Not saved, since they only live while
  // the game runs.
  [[skip]] std::vector<MaterialInstance> instances;

  // Changes every mesh's material for this entity alone. Fails when the
  // model isn't loaded or a parameter is wrong.
  bool setParam(std::string_view name, const renderer::MaterialParam &value);
  // Changes one mesh's material, by its index in the model.
  bool setParam(size_t mesh, std::string_view name, const renderer::MaterialParam &value);

  // The settings for the model's mesh called name, if there are any.
  const MeshSettings *settings(std::string_view name) const;
  // What the model's mesh at index draws with: its instance when it was made
  // from that mesh's material, otherwise the material itself.
  renderer::MaterialId drawMaterial(size_t mesh) const;
  // From the model's mesh at index to the entity's space.
  Mat4 meshTransform(size_t mesh) const;
};

// The box around every mesh in the entity's space. Empty without a loaded model.
std::optional<renderer::MeshBounds> boundsOf(const MeshRenderer &mesh_renderer);

// Draws every MeshRenderer at its entity's Transform.
[[system(stage = "render")]] void drawMeshes(const Transform &transform, const MeshRenderer &mesh_renderer);

} // namespace strafe

#include "strafe/components/rendering/mesh_renderer.gen.h"
