#include "resources/loaders/material_loader.h"

#include "strafe/core/json.h"
#include "strafe/core/log.h"
#include "strafe/core/utils.h"
#include "strafe/gfx/bindless.h"
#include "strafe/gfx/shader_reflection.h"
#include "strafe/renderer/renderer.h"
#include "strafe/resources/resource_manager.h"

#include <array>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace strafe::resources {

namespace {

constexpr std::string_view kMaterialExtension = Traits<Material>::kExtensions[0];
constexpr std::string_view kDefaultMaterial = Traits<Material>::kBuiltins[0];
constexpr std::string_view kLitShader = "lit";

template <typename T> std::optional<renderer::MaterialParam> readValue(json::Reader in) {
  T value{};
  if (!json::read(in, value)) {
    return std::nullopt;
  }
  return renderer::MaterialParam(value);
}

std::optional<renderer::MaterialParam>
readParam(json::Reader in, gfx::MaterialFieldType type, ResourceManager &resources) {
  switch (type) {
  case gfx::MaterialFieldType::Float:
    return readValue<float>(in);
  case gfx::MaterialFieldType::Float2:
    return readValue<Vec2>(in);
  case gfx::MaterialFieldType::Float3:
    return readValue<Vec3>(in);
  case gfx::MaterialFieldType::Float4:
    return readValue<Vec4>(in);
  case gfx::MaterialFieldType::Int:
    return readValue<int32_t>(in);
  case gfx::MaterialFieldType::UInt:
    return readValue<uint32_t>(in);
  case gfx::MaterialFieldType::Sampler:
    return readValue<gfx::Sampler>(in);
  case gfx::MaterialFieldType::Texture: {
    TextureHandle texture;
    if (!resources.read(in, texture)) {
      return std::nullopt;
    }
    return renderer::MaterialParam(resources.get(texture));
  }
  }
  return std::nullopt;
}

} // namespace

std::optional<renderer::MaterialId> createLitMaterial(renderer::Renderer &renderer, const LitMaterial &lit) {
  const std::optional<gfx::ShaderId> shader = renderer.loadShader(kLitShader);
  if (!shader) {
    return std::nullopt;
  }
  const std::optional<renderer::MaterialId> material = renderer.createMaterial(*shader);
  if (material) {
    renderer.setParam(*material, "tint", lit.tint);
    renderer.setParam(*material, "albedo", lit.albedo.value_or(renderer.defaultTexture()));
    renderer.setParam(*material, "sampler", lit.sampler);
  }
  return material;
}

std::optional<renderer::MaterialId>
loadMaterial(ResourceManager &resources, renderer::Renderer &renderer, const std::string &path) {
  if (path == kDefaultMaterial) {
    return createLitMaterial(renderer, {});
  }
  if (path.starts_with(kBuiltinPrefix)) {
    log::error("There is no built-in material '{}'; the only one is '{}'", path, kDefaultMaterial);
    return std::nullopt;
  }
  if (!path.ends_with(kMaterialExtension)) {
    log::error("{}: a material is a {} file", path, kMaterialExtension);
    return std::nullopt;
  }
  const std::optional<std::string> text = json::detail::readText(utils::contentPath(path));
  if (!text) {
    return std::nullopt;
  }
  return createMaterial(resources, renderer, *text, path);
}

std::optional<renderer::MaterialId> createMaterial(
    ResourceManager &resources, renderer::Renderer &renderer, std::string_view text, const std::string &path) {
  json::detail::InputDocument document(path);
  if (!document.parse(text)) {
    return std::nullopt;
  }
  const json::Reader root = document.root();

  // The shader or parent is read first, since it gives the parameters their
  // types.
  static constexpr std::array<std::string_view, 3> kFields{"shader", "parent", "params"};
  std::optional<std::string> shader_name;
  std::optional<renderer::MaterialId> parent;
  bool ok = root.forEachMember("a material", [&](std::string_view key, json::Reader member) {
    if (key == "shader") {
      return member.readString(shader_name.emplace());
    }
    if (key == "parent") {
      MaterialHandle handle;
      if (!resources.read(member, handle)) {
        return false;
      }
      parent = resources.get(handle);
      return true;
    }
    if (key == "params") {
      return true;
    }
    member.unknownName("a field of a material", key, kFields);
    return false;
  });
  if (!ok) {
    return std::nullopt;
  }
  if (shader_name.has_value() == parent.has_value()) {
    root.error(R"(a material needs either a "shader" or a "parent")");
    return std::nullopt;
  }
  const std::optional<gfx::ShaderId> shader =
      parent ? renderer.materialShader(*parent) : renderer.loadShader(*shader_name);
  if (!shader) {
    return std::nullopt;
  }

  const gfx::ShaderReflection &reflection = renderer.shaderReflection(*shader);
  std::vector<std::string_view> names;
  names.reserve(reflection.material.fields.size());
  for (const gfx::MaterialField &field : reflection.material.fields) {
    names.push_back(field.name);
  }
  const std::string what = std::format("a parameter of {}", reflection.name);
  std::vector<std::pair<std::string, renderer::MaterialParam>> params;
  ok = root.forEachMember("a material", [&](std::string_view key, json::Reader member) {
    if (key != "params") {
      return true;
    }
    return member.forEachMember("the parameters", [&](std::string_view name, json::Reader value) {
      const gfx::MaterialField *field = reflection.material.find(name);
      if (field == nullptr) {
        value.unknownName(what, name, names);
        return false;
      }
      const std::optional<renderer::MaterialParam> param = readParam(value, field->type, resources);
      if (!param) {
        return false;
      }
      params.emplace_back(name, *param);
      return true;
    });
  });
  if (!ok) {
    return std::nullopt;
  }

  const std::optional<renderer::MaterialId> material =
      parent ? renderer.createMaterialInstance(*parent) : renderer.createMaterial(*shader);
  if (material) {
    for (const auto &[name, value] : params) {
      renderer.setParam(*material, name, value);
    }
  }
  return material;
}

} // namespace strafe::resources
