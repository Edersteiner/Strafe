#pragma once

#include "strafe/renderer/material.h"

namespace strafe {

// Owns a material instance and frees it when destroyed. It moves but doesn't
// copy, since two owners would free one instance twice.
class MaterialInstance {
public:
  MaterialInstance() = default;
  // Invalid after logging why when parent is invalid.
  explicit MaterialInstance(renderer::MaterialId parent);
  ~MaterialInstance();

  MaterialInstance(MaterialInstance &&other) noexcept;
  MaterialInstance &operator=(MaterialInstance &&other) noexcept;
  MaterialInstance(const MaterialInstance &) = delete;
  MaterialInstance &operator=(const MaterialInstance &) = delete;

  bool valid() const { return id_.valid(); }
  renderer::MaterialId id() const { return id_; }
  renderer::MaterialId parent() const { return parent_; }

  void reset();

private:
  renderer::MaterialId id_;
  renderer::MaterialId parent_;
};

} // namespace strafe
