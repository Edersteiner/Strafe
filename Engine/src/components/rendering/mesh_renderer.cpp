#include "strafe/components/rendering/mesh_renderer.h"

#include "strafe/core/log.h"
#include "strafe/renderer.h"

#include <algorithm>
#include <cstddef>
#include <format>
#include <optional>
#include <set>
#include <string>
#include <string_view>

namespace strafe {

namespace {

// The material the model's mesh at index draws with when nothing changes it
// for this entity.
renderer::MaterialId baseMaterial(const MeshRenderer &mesh_renderer, const resources::Model &model, size_t index) {
  const resources::ModelMesh &mesh = model.meshes[index];
  if (const MeshSettings *settings = mesh_renderer.settings(mesh.name)) {
    const renderer::MaterialId material = Resources::get(settings->material);
    if (material.valid()) {
      return material;
    }
  }
  return mesh.material;
}

// Logs settings for meshes the model doesn't have, once for each.
void warnUnknownMeshes(const MeshRenderer &mesh_renderer, const resources::Model &model) {
  static std::set<std::string> warned;
  for (const MeshSettings &settings : mesh_renderer.meshes) {
    if (std::ranges::find(model.meshes, settings.name, &resources::ModelMesh::name) != model.meshes.end()) {
      continue;
    }
    const std::string_view path = Resources::path(mesh_renderer.model);
    if (warned.insert(std::format("{}\n{}", path, settings.name)).second) {
      log::warn("{} has no mesh '{}', so its settings do nothing", path, settings.name);
    }
  }
}

} // namespace

bool MeshRenderer::setParam(std::string_view name, const renderer::MaterialParam &value) {
  const resources::Model *loaded = Resources::get(model);
  if (loaded == nullptr) {
    log::error("setParam(\"{}\") on a MeshRenderer without a loaded model", name);
    return false;
  }
  bool set = true;
  for (size_t mesh = 0; mesh < loaded->meshes.size(); ++mesh) {
    set = setParam(mesh, name, value) && set;
  }
  return set;
}

bool MeshRenderer::setParam(size_t mesh, std::string_view name, const renderer::MaterialParam &value) {
  const resources::Model *loaded = Resources::get(model);
  if (loaded == nullptr || mesh >= loaded->meshes.size()) {
    log::error("setParam(\"{}\") on mesh {} of a MeshRenderer whose model doesn't have it", name, mesh);
    return false;
  }
  const renderer::MaterialId shared = baseMaterial(*this, *loaded, mesh);
  if (!shared.valid()) {
    log::error("setParam(\"{}\") on mesh {} of a MeshRenderer without a loaded material", name, mesh);
    return false;
  }
  if (instances.size() < loaded->meshes.size()) {
    instances.resize(loaded->meshes.size());
  }
  MaterialInstance &instance = instances[mesh];
  // A new material starts a new instance, dropping what was set on the old one.
  const bool created = instance.parent() != shared;
  if (created) {
    instance = MaterialInstance(shared);
  }
  const bool set = instance.valid() && Renderer::setParam(instance.id(), name, value);
  // An instance that differs from its material in nothing only costs a block.
  if (!set && created) {
    instance.reset();
  }
  return set;
}

const MeshSettings *MeshRenderer::settings(std::string_view name) const {
  const auto found = std::ranges::find(meshes, name, &MeshSettings::name);
  return found != meshes.end() ? &*found : nullptr;
}

renderer::MaterialId MeshRenderer::drawMaterial(size_t mesh) const {
  const resources::Model *loaded = Resources::get(model);
  if (loaded == nullptr || mesh >= loaded->meshes.size()) {
    return {};
  }
  const renderer::MaterialId shared = baseMaterial(*this, *loaded, mesh);
  const bool instanced = mesh < instances.size() && instances[mesh].parent() == shared;
  return shared.valid() && instanced ? instances[mesh].id() : shared;
}

Mat4 MeshRenderer::meshTransform(size_t mesh) const {
  const resources::Model *loaded = Resources::get(model);
  if (loaded == nullptr || mesh >= loaded->meshes.size()) {
    return offset.toMatrix();
  }
  const resources::ModelMesh &placed = loaded->meshes[mesh];
  const MeshSettings *changed = settings(placed.name);
  const Mat4 local = offset.toMatrix() * placed.transform;
  return changed != nullptr ? local * changed->offset.toMatrix() : local;
}

std::optional<renderer::MeshBounds> boundsOf(const MeshRenderer &mesh_renderer) {
  const resources::Model *model = Resources::get(mesh_renderer.model);
  if (model == nullptr) {
    return std::nullopt;
  }
  std::optional<renderer::MeshBounds> result;
  for (size_t index = 0; index < model->meshes.size(); ++index) {
    const std::optional<renderer::MeshBounds> bounds = Renderer::meshBounds(model->meshes[index].mesh);
    if (!bounds) {
      continue;
    }
    const Mat4 transform = mesh_renderer.meshTransform(index);
    for (size_t corner = 0; corner < 8; ++corner) {
      const Vec3 local(
          (corner & 1) != 0 ? bounds->max.x : bounds->min.x, (corner & 2) != 0 ? bounds->max.y : bounds->min.y,
          (corner & 4) != 0 ? bounds->max.z : bounds->min.z);
      const Vec3 point = (transform * Vec4(local, 1.0f)).xyz();
      if (!result) {
        result = renderer::MeshBounds{.min = point, .max = point};
      }
      result->min =
          Vec3(std::min(result->min.x, point.x), std::min(result->min.y, point.y), std::min(result->min.z, point.z));
      result->max =
          Vec3(std::max(result->max.x, point.x), std::max(result->max.y, point.y), std::max(result->max.z, point.z));
    }
  }
  return result;
}

void drawMeshes(const Transform &transform, const MeshRenderer &mesh_renderer) {
  // A null model, or one whose loading failed, draws nothing.
  const resources::Model *model = Resources::get(mesh_renderer.model);
  if (model == nullptr) {
    return;
  }
  if (!mesh_renderer.meshes.empty()) {
    warnUnknownMeshes(mesh_renderer, *model);
  }
  const Mat4 entity = transform.toMatrix();
  for (size_t index = 0; index < model->meshes.size(); ++index) {
    const renderer::MaterialId material = mesh_renderer.drawMaterial(index);
    if (material.valid()) {
      Renderer::draw(
          {.mesh = model->meshes[index].mesh,
           .material = material,
           .transform = entity * mesh_renderer.meshTransform(index)});
    }
  }
}

} // namespace strafe
