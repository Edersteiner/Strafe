#include "resources/loaders/model_loader.h"

#include "resources/importers/gltf_importer.h"
#include "resources/loaders/material_loader.h"
#include "strafe/core/log.h"
#include "strafe/core/reflect.h"
#include "strafe/core/utils.h"
#include "strafe/renderer/primitives.h"
#include "strafe/renderer/renderer.h"
#include "strafe/resources/resource_manager.h"

#include <cstddef>
#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <string_view>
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

std::optional<Model> fromGltf(
    ResourceManager &resources, renderer::Renderer &renderer, const std::string &path,
    renderer::MaterialId default_material) {
  const std::optional<GltfModel> gltf = importGltf(path);
  if (!gltf) {
    return std::nullopt;
  }
  // Images that fail to load leave the material untextured, and are logged.
  std::vector<std::optional<renderer::TextureId>> textures;
  for (const GltfImage &image : gltf->images) {
    if (image.data) {
      textures.push_back(renderer.createTexture(*image.data, renderer::ColorSpace::Srgb));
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
    materials.push_back(
        createLitMaterial(renderer, {.tint = material.base_color, .albedo = albedo, .sampler = material.sampler})
            .value_or(default_material));
  }

  Model model;
  for (const GltfMesh &mesh : gltf->meshes) {
    const std::optional<renderer::MeshId> id = renderer.createMesh(mesh.data.vertices, mesh.data.indices);
    if (!id) {
      log::error("{}: can't create mesh '{}'", path, mesh.name);
      return std::nullopt;
    }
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

} // namespace strafe::resources
