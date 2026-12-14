#include "strafe/world/brush_meshes.h"

#include "strafe/renderer.h"
#include "strafe/resources.h"

#include <algorithm>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace strafe::world {

BrushMeshes &BrushMeshes::operator=(BrushMeshes &&other) noexcept {
  if (this != &other) {
    clear();
    parts_ = std::move(other.parts_);
    other.parts_.clear();
  }
  return *this;
}

void BrushMeshes::build(std::span<const Brush> brushes) {
  clear();
  if (brushes.empty()) {
    return;
  }
  const MaterialHandle fallback = Resources::load<resources::Material>("builtin:default");
  // By material, in the order each is first used.
  std::vector<std::pair<MaterialHandle, renderer::MeshData>> groups;
  for (const Brush &brush : brushes) {
    if (brushError(brush)) {
      continue;
    }
    for (const BrushFace &face : brush.faces) {
      const MaterialHandle material = face.material.valid() ? face.material : fallback;
      auto group = std::ranges::find(groups, material, &std::pair<MaterialHandle, renderer::MeshData>::first);
      if (group == groups.end()) {
        group = groups.insert(groups.end(), {material, {}});
      }
      appendTriangles(brush, face, group->second);
    }
  }
  for (const auto &[material, data] : groups) {
    if (const std::optional<renderer::MeshId> mesh = Renderer::createMesh(data.vertices, data.indices)) {
      parts_.push_back({.material = material, .mesh = *mesh});
    }
  }
}

void BrushMeshes::clear() {
  for (const Part &part : parts_) {
    Renderer::destroyMesh(part.mesh);
  }
  parts_.clear();
}

void BrushMeshes::draw() const {
  for (const Part &part : parts_) {
    const renderer::MaterialId material = Resources::get(part.material);
    if (material.valid()) {
      Renderer::draw({.mesh = part.mesh, .material = material, .transform = {}});
    }
  }
}

} // namespace strafe::world
