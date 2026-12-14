#pragma once

#include "strafe/renderer/mesh.h"
#include "strafe/resources/handle.h"
#include "strafe/world/brush.h"

#include <span>
#include <vector>

namespace strafe::world {

// Brushes as meshes in world space, one for each material their faces use,
// so a map draws once per material however many brushes it has. Faces
// without a material use "builtin:default".
class BrushMeshes {
public:
  BrushMeshes() = default;
  // Destroys the meshes, so it has to go while the renderer is running.
  ~BrushMeshes() { clear(); }

  BrushMeshes(const BrushMeshes &) = delete;
  BrushMeshes &operator=(const BrushMeshes &) = delete;
  BrushMeshes(BrushMeshes &&other) noexcept : parts_(std::move(other.parts_)) { other.parts_.clear(); }
  BrushMeshes &operator=(BrushMeshes &&other) noexcept;

  // Replaces the meshes with ones for brushes. Brushes with an error are
  // skipped, since brushError is checked when a map loads.
  void build(std::span<const Brush> brushes);
  void clear();
  // Into this frame's views.
  void draw() const;

private:
  struct Part {
    MaterialHandle material;
    renderer::MeshId mesh;
  };

  std::vector<Part> parts_;
};

} // namespace strafe::world
