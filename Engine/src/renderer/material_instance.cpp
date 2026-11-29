#include "strafe/renderer/material_instance.h"

#include "strafe/renderer.h"

#include <utility>

namespace strafe {

MaterialInstance::MaterialInstance(renderer::MaterialId parent)
    : id_(Renderer::createMaterialInstance(parent).value_or(renderer::MaterialId{})),
      parent_(id_.valid() ? parent : renderer::MaterialId{}) {}

MaterialInstance::~MaterialInstance() { reset(); }

MaterialInstance::MaterialInstance(MaterialInstance &&other) noexcept
    : id_(std::exchange(other.id_, {})), parent_(std::exchange(other.parent_, {})) {}

MaterialInstance &MaterialInstance::operator=(MaterialInstance &&other) noexcept {
  if (this != &other) {
    reset();
    id_ = std::exchange(other.id_, {});
    parent_ = std::exchange(other.parent_, {});
  }
  return *this;
}

void MaterialInstance::reset() {
  if (id_.valid()) {
    Renderer::destroyMaterial(id_);
  }
  id_ = {};
  parent_ = {};
}

} // namespace strafe
