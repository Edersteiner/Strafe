#pragma once

#include "strafe/core/json.h"
#include "strafe/core/types/transform.h"
#include "strafe/renderer/material.h"
#include "strafe/renderer/material_instance.h"
#include "strafe/renderer/mesh.h"
#include "strafe/resources.h" // IWYU pragma: keep

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Written with its shader type, like {"float4": [1, 0.5, 0.5, 1]}. A texture
// can't be written, since it may have been made in code with no file to load
// it from.
template <> struct strafe::json::Serializer<strafe::renderer::MaterialParam> {
  static void write(Writer out, const renderer::MaterialParam &param);
  static bool read(Reader in, renderer::MaterialParam &param);
};

namespace strafe {

// A material parameter that setParam changed on one mesh, for one entity.
struct [[reflect]] MaterialOverride {
  // The mesh's index in the model.
  uint32_t mesh = 0;
  std::string name;
  renderer::MaterialParam value;
};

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
  // What setParam changed, so saves keep it. Texture parameters aren't kept.
  [[state]] std::vector<MaterialOverride> overrides;
  // This entity's own copies of its meshes' materials, by the model's mesh
  // index, made from overrides. They only live while the game runs, so a
  // loaded save makes them again.
  [[skip]] std::vector<MaterialInstance> instances;

  // Changes every mesh's material for this entity alone. Fails when the
  // model isn't loaded or a parameter is wrong. The change stays when a
  // mesh's material changes, and applies to the new one.
  bool setParam(std::string_view name, const renderer::MaterialParam &value);
  // Changes one mesh's material, by its index in the model.
  bool setParam(size_t mesh, std::string_view name, const renderer::MaterialParam &value);
  // Makes the instance of each mesh that overrides changes, when it's
  // missing or was made from a material the mesh no longer draws with.
  void updateInstances();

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

// Draws every MeshRenderer at its entity's Transform, after making any
// instances its overrides need.
[[system(stage = "render")]] void drawMeshes(const Transform &transform, MeshRenderer &mesh_renderer);

} // namespace strafe

#include "strafe/components/rendering/mesh_renderer.gen.h"
