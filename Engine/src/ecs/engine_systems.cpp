#include "ecs/engine_systems.h"

#include "strafe/renderer.h"
#include "strafe/resources.h"

namespace strafe::ecs {

void drawMeshes(const Transform &transform, const MeshRenderer &mesh_renderer) {
  // Null handles, or ones whose loading failed, draw nothing.
  const renderer::MeshId mesh = Resources::get(mesh_renderer.mesh);
  const renderer::MaterialId material = Resources::get(mesh_renderer.material);
  if (mesh.valid() && material.valid()) {
    Renderer::draw({.mesh = mesh, .material = material, .transform = transform});
  }
}

} // namespace strafe::ecs
