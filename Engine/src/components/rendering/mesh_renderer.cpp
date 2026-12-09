#include "strafe/components/rendering/mesh_renderer.h"

#include "strafe/core/log.h"
#include "strafe/gfx/shader_reflection.h"
#include "strafe/renderer.h"

#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <optional>
#include <ranges>
#include <set>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>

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

// Each alternative of MaterialParam as its shader declares it, in the
// variant's order.
constexpr std::array kParamTypes{
    gfx::MaterialFieldType::Float,   gfx::MaterialFieldType::Float2,  gfx::MaterialFieldType::Float3,
    gfx::MaterialFieldType::Float4,  gfx::MaterialFieldType::Int,     gfx::MaterialFieldType::UInt,
    gfx::MaterialFieldType::Texture, gfx::MaterialFieldType::Sampler,
};
static_assert(kParamTypes.size() == std::variant_size_v<renderer::MaterialParam>);

template <size_t Index> bool readAlternative(json::Reader in, renderer::MaterialParam &param) {
  using Alternative = std::variant_alternative_t<Index, renderer::MaterialParam>;
  if constexpr (std::same_as<Alternative, renderer::TextureId>) {
    in.error("a texture parameter can't be read, since it names no file");
    return false;
  } else {
    Alternative value{};
    if (!json::read(in, value)) {
      return false;
    }
    param = value;
    return true;
  }
}

template <size_t... Indices>
bool readParam(
    std::string_view type, json::Reader in, renderer::MaterialParam &param, std::index_sequence<Indices...>) {
  bool found = false;
  bool ok = false;
  ((!found && gfx::toString(kParamTypes[Indices]) == type ? (found = true, ok = readAlternative<Indices>(in, param))
                                                          : false),
   ...);
  if (!found) {
    static constexpr std::array kNames{gfx::toString(kParamTypes[Indices])...};
    in.unknownName("a material parameter type", type, kNames);
  }
  return ok;
}

// Logs a texture set by setParam, once for each parameter name.
void warnTextureNotKept(std::string_view name) {
  static std::set<std::string, std::less<>> warned;
  if (warned.insert(std::string(name)).second) {
    log::warn("setParam(\"{}\") with a texture isn't kept by saves, since a texture may have no file", name);
  }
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
  // Overrides from a save may not be on the instances yet.
  updateInstances();
  if (instances.size() < loaded->meshes.size()) {
    instances.resize(loaded->meshes.size());
  }
  MaterialInstance &instance = instances[mesh];
  const bool created = instance.parent() != shared;
  if (created) {
    instance = MaterialInstance(shared);
  }
  if (!instance.valid() || !Renderer::setParam(instance.id(), name, value)) {
    // An instance that differs from its material in nothing only costs a block.
    if (created) {
      instance.reset();
    }
    return false;
  }
  if (std::holds_alternative<renderer::TextureId>(value)) {
    warnTextureNotKept(name);
    return true;
  }
  const auto found = std::ranges::find_if(
      overrides, [&](const MaterialOverride &existing) { return existing.mesh == mesh && existing.name == name; });
  if (found != overrides.end()) {
    found->value = value;
  } else {
    overrides.push_back({.mesh = static_cast<uint32_t>(mesh), .name = std::string(name), .value = value});
  }
  return true;
}

void MeshRenderer::updateInstances() {
  if (overrides.empty()) {
    return;
  }
  const resources::Model *loaded = Resources::get(model);
  if (loaded == nullptr) {
    return;
  }
  if (instances.size() < loaded->meshes.size()) {
    instances.resize(loaded->meshes.size());
  }
  for (size_t mesh = 0; mesh < loaded->meshes.size(); ++mesh) {
    const renderer::MaterialId shared = baseMaterial(*this, *loaded, mesh);
    MaterialInstance &instance = instances[mesh];
    const auto overridden = [&](const MaterialOverride &change) { return change.mesh == mesh; };
    if (!shared.valid() || instance.parent() == shared || std::ranges::none_of(overrides, overridden)) {
      continue;
    }
    instance = MaterialInstance(shared);
    for (const MaterialOverride &change : overrides | std::views::filter(overridden)) {
      if (instance.valid()) {
        Renderer::setParam(instance.id(), change.name, change.value);
      }
    }
  }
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

void drawMeshes(const Transform &transform, MeshRenderer &mesh_renderer) {
  // A null model, or one whose loading failed, draws nothing.
  const resources::Model *model = Resources::get(mesh_renderer.model);
  if (model == nullptr) {
    return;
  }
  mesh_renderer.updateInstances();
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

void strafe::json::Serializer<strafe::renderer::MaterialParam>::write(
    Writer out, const renderer::MaterialParam &param) {
  if (std::holds_alternative<renderer::TextureId>(param)) {
    out.error("a texture parameter can't be written, since it may name no file");
    out.null();
    return;
  }
  const Writer members = out.object();
  const Writer member = members.member(gfx::toString(kParamTypes[param.index()]));
  std::visit(
      [&](const auto &value) {
        if constexpr (!std::same_as<std::remove_cvref_t<decltype(value)>, renderer::TextureId>) {
          json::write(member, value);
        }
      },
      param);
}

bool strafe::json::Serializer<strafe::renderer::MaterialParam>::read(Reader in, renderer::MaterialParam &param) {
  size_t count = 0;
  const bool ok = in.forEachMember("a material parameter", [&](std::string_view type, Reader value) {
    ++count;
    return readParam(type, value, param, std::make_index_sequence<kParamTypes.size()>());
  });
  if (ok && count != 1) {
    in.error(R"(a material parameter is one type and its value, like {"float": 1})");
    return false;
  }
  return ok;
}
