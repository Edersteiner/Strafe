#pragma once

#include "strafe/core/types/mat4.h"
#include "strafe/core/types/vec4.h"
#include "strafe/gfx/bindless.h"
#include "strafe/renderer/mesh.h"
#include "strafe/renderer/texture.h"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace strafe::resources {

// An image a glTF material uses: a file of its own, or one inside the model's.
struct GltfImage {
  // Relative to the content root. Empty for an image inside the model's file.
  std::string path;
  // Decoded, for an image inside the model's file.
  std::optional<renderer::TextureData> data;
};

// What the engine's lit shader can show of a glTF material.
struct GltfMaterial {
  Vec4 base_color{1.0f};
  // Into GltfModel::images.
  std::optional<size_t> image;
  gfx::Sampler sampler = gfx::Sampler::LinearRepeat;
};

struct GltfMesh {
  // Unique within the model.
  std::string name;
  renderer::MeshData data;
  // From the mesh's space to the model's, in the engine's axes.
  Mat4 transform;
  // Into GltfModel::materials.
  std::optional<size_t> material;
};

struct GltfModel {
  std::vector<GltfMesh> meshes;
  std::vector<GltfMaterial> materials;
  std::vector<GltfImage> images;
  // The buffer files beside a .gltf, relative to the content root.
  std::vector<std::string> buffer_files;
};

// Reads a .gltf or .glb file relative to the content root. Every triangle
// primitive in the default scene is one mesh, placed by its node. glTF models
// face +Z, so the model is turned to face the engine's forward, -Z.
std::optional<GltfModel> importGltf(const std::string &path);

} // namespace strafe::resources
