#include "strafe/components/rendering/mesh_renderer.h"

#include "strafe/core/log.h"
#include "strafe/renderer.h"

namespace strafe {

bool MeshRenderer::setParam(std::string_view name, const renderer::MaterialParam &value) {
  const renderer::MaterialId shared = Resources::get(material);
  if (!shared.valid()) {
    log::error("setParam(\"{}\") on a MeshRenderer without a loaded material", name);
    return false;
  }
  // A new material handle starts a new instance, dropping what was set on the
  // old one.
  const bool created = instance.parent() != shared;
  if (created) {
    instance = MaterialInstance(shared);
  }
  const bool set = instance.valid() && Renderer::setParam(instance.id(), name, value);
  // An instance that differs from material in nothing only costs a block.
  if (!set && created) {
    instance.reset();
  }
  return set;
}

renderer::MaterialId MeshRenderer::drawMaterial() const {
  const renderer::MaterialId shared = Resources::get(material);
  return shared.valid() && instance.parent() == shared ? instance.id() : shared;
}

void drawMeshes(const Transform &transform, const MeshRenderer &mesh_renderer) {
  // Null handles, or ones whose loading failed, draw nothing.
  const renderer::MeshId mesh = Resources::get(mesh_renderer.mesh);
  const renderer::MaterialId material = mesh_renderer.drawMaterial();
  if (mesh.valid() && material.valid()) {
    Renderer::draw({.mesh = mesh, .material = material, .transform = transform.toMatrix()});
  }
}

} // namespace strafe
