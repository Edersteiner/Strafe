#include "resources/loaders/model_loader.h"

#include "resources/importers/gltf_importer.h"
#include "resources/loaders/material_loader.h"
#include "strafe/core/log.h"
#include "strafe/core/reflect.h"
#include "strafe/core/utils.h"
#include "strafe/renderer/primitives.h"
#include "strafe/renderer/renderer.h"
#include "strafe/resources/resource_manager.h"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace strafe::resources {

namespace {

constexpr std::string_view kDefaultMaterial = Traits<Material>::kBuiltins[0];

static_assert(
    Traits<Model>::kBuiltins.size() == static_cast<size_t>(renderer::Primitive::Count),
    "Every primitive has a built-in path");

// A primitive by its built-in path, like "builtin:cube", as a model of its one
// mesh, named like the primitive.
std::optional<Model>
builtinModel(renderer::Renderer &renderer, const std::string &path, renderer::MaterialId material) {
  std::vector<std::string_view> paths;
  for (size_t i = 0; i < static_cast<size_t>(renderer::Primitive::Count); ++i) {
    const auto primitive = static_cast<renderer::Primitive>(i);
    const std::string name = utils::toLower(reflect::enumName(primitive).value_or(""));
    paths.push_back(Traits<Model>::kBuiltins[i]);
    if (std::string(kBuiltinPrefix) + name == path) {
      const renderer::MeshId mesh = renderer.primitive(primitive);
      if (!mesh.valid()) {
        return std::nullopt;
      }
      return Model{.meshes = {{.name = name, .mesh = mesh, .material = material}}};
    }
  }
  const std::optional<std::string_view> closest = utils::closestMatch(path, paths);
  log::error("There is no built-in model '{}'{}", path, closest ? std::format("; did you mean '{}'?", *closest) : "");
  return std::nullopt;
}

// Frees what the model made for itself, once no frame in flight uses it.
void freeOwned(renderer::Renderer &renderer, const Model &model) {
  for (const renderer::MeshId mesh : model.own_meshes) {
    renderer.destroyMesh(mesh);
  }
  for (const renderer::MaterialId material : model.own_materials) {
    renderer.destroyMaterial(material);
  }
  for (const renderer::TextureId texture : model.own_textures) {
    renderer.destroyTexture(texture);
  }
}

std::optional<Model> fromGltf(
    ResourceManager &resources, renderer::Renderer &renderer, const std::string &path,
    renderer::MaterialId default_material) {
  const std::optional<GltfModel> gltf = importGltf(path);
  if (!gltf) {
    return std::nullopt;
  }
  Model model{.files = gltf->buffer_files};
  // Images that fail to load leave the material untextured, and are logged.
  std::vector<std::optional<renderer::TextureId>> textures;
  for (const GltfImage &image : gltf->images) {
    if (image.data) {
      const std::optional<renderer::TextureId> texture =
          renderer.createTexture(*image.data, renderer::ColorSpace::Srgb);
      if (texture) {
        model.own_textures.push_back(*texture);
      }
      textures.push_back(texture);
    } else if (!image.path.empty()) {
      const renderer::TextureId texture = resources.get(resources.loadTexture(image.path, renderer::ColorSpace::Srgb));
      textures.push_back(texture.valid() ? std::optional(texture) : std::nullopt);
    } else {
      textures.emplace_back();
    }
  }
  std::vector<renderer::MaterialId> materials;
  for (const GltfMaterial &material : gltf->materials) {
    const std::optional<renderer::TextureId> albedo = material.image ? textures[*material.image] : std::nullopt;
    const std::optional<renderer::MaterialId> lit =
        createLitMaterial(renderer, {.tint = material.base_color, .albedo = albedo, .sampler = material.sampler});
    if (lit) {
      model.own_materials.push_back(*lit);
    }
    materials.push_back(lit.value_or(default_material));
  }

  for (const GltfMesh &mesh : gltf->meshes) {
    const std::optional<renderer::MeshId> id = renderer.createMesh(mesh.data.vertices, mesh.data.indices);
    if (!id) {
      log::error("{}: can't create mesh '{}'", path, mesh.name);
      freeOwned(renderer, model);
      return std::nullopt;
    }
    model.own_meshes.push_back(*id);
    model.meshes.push_back({
        .name = mesh.name,
        .mesh = *id,
        .transform = mesh.transform,
        .material = mesh.material ? materials[*mesh.material] : default_material,
    });
  }
  return model;
}

} // namespace

std::optional<Model> loadModel(ResourceManager &resources, renderer::Renderer &renderer, const std::string &path) {
  const renderer::MaterialId default_material = resources.get(resources.load<Material>(kDefaultMaterial));
  if (path.starts_with(kBuiltinPrefix)) {
    return builtinModel(renderer, path, default_material);
  }
  const std::string extension = std::filesystem::path(path).extension().string();
  if (extension == ".glb" || extension == ".gltf") {
    return fromGltf(resources, renderer, path, default_material);
  }
  log::error("{}: a model is a .glb or .gltf file", path);
  return std::nullopt;
}

void replaceModel(renderer::Renderer &renderer, Model &target, Model source) {
  // Each of source's materials moves into the old id at its index, and its
  // meshes are pointed at that id.
  const size_t kept = std::min(target.own_materials.size(), source.own_materials.size());
  for (size_t i = 0; i < kept; ++i) {
    const renderer::MaterialId old_id = target.own_materials[i];
    const renderer::MaterialId new_id = source.own_materials[i];
    if (!renderer.replaceMaterial(old_id, new_id)) {
      continue;
    }
    for (ModelMesh &mesh : source.meshes) {
      if (mesh.material == new_id) {
        mesh.material = old_id;
      }
    }
    source.own_materials[i] = old_id;
  }
  target.own_materials.erase(target.own_materials.begin(), target.own_materials.begin() + static_cast<ptrdiff_t>(kept));
  freeOwned(renderer, target);
  target = std::move(source);
}

} // namespace strafe::resources
