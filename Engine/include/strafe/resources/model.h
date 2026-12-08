#pragma once

#include "strafe/core/types/mat4.h"
#include "strafe/renderer/material.h"
#include "strafe/renderer/mesh.h"

#include <string>
#include <vector>

namespace strafe::resources {

// One mesh of a model, with its own material and place in the model.
struct ModelMesh {
  // Unique within its model, so settings can name the mesh they're for.
  std::string name;
  renderer::MeshId mesh;
  // From the mesh's space to the model's.
  Mat4 transform;
  // The model's own material for the mesh.
  renderer::MaterialId material;
};

// What a model file or a built-in model like "builtin:cube" holds: meshes,
// each placed in the model with a material of its own.
struct Model {
  std::vector<ModelMesh> meshes;
  // What the model made for itself, freed with it. Primitives and the
  // resources it loaded by path are shared, so they aren't here.
  std::vector<renderer::MeshId> own_meshes;
  std::vector<renderer::MaterialId> own_materials;
  std::vector<renderer::TextureId> own_textures;
  // Files it was read from besides its own, like a .gltf's buffers.
  std::vector<std::string> files;
};

} // namespace strafe::resources
