#include "strafe/resources/resource_manager.h"

#include "strafe/core/json.h"
#include "strafe/core/log.h"
#include "strafe/core/reflect.h"
#include "strafe/core/utils.h"
#include "strafe/gfx/bindless.h"
#include "strafe/gfx/shader_reflection.h"
#include "strafe/renderer/obj_loader.h"
#include "strafe/renderer/primitives.h"
#include "strafe/renderer/renderer.h"
#include "strafe/renderer/texture_loader.h"

#include <array>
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

constexpr std::string_view kBuiltin = "builtin:";
constexpr std::string_view kWhiteTexture = "builtin:white";
constexpr std::string_view kMaterialExtension = ".material";

std::string normalize(std::string_view path) { return std::filesystem::path(path).lexically_normal().generic_string(); }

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

void ResourceManager::initialize(renderer::Renderer &renderer) { renderer_ = &renderer; }

void ResourceManager::shutdown() {
  tables_ = {};
  renderer_ = nullptr;
}

template <Kind Resource> Handle<Resource> ResourceManager::load(std::string_view path) {
  if constexpr (std::same_as<Resource, Texture>) {
    return acquire<Texture>(TextureKey{.path = normalize(path)});
  } else {
    return acquire<Resource>(normalize(path));
  }
}

TextureHandle ResourceManager::loadTexture(std::string_view path, renderer::ColorSpace color_space) {
  return acquire<Texture>(TextureKey{.path = normalize(path), .color_space = color_space});
}

template <Kind Resource> Handle<Resource> ResourceManager::acquire(Traits<Resource>::Key key) {
  Table<Resource> &resources = mutableTable<Resource>();
  auto found = resources.by_key.find(key);
  if (found == resources.by_key.end()) {
    // Created before the slot is added, since creating one resource can load
    // others, which would move the slots.
    std::optional<typename Traits<Resource>::Id> id = create(key, Traits<Resource>{});
    const auto index = static_cast<uint32_t>(resources.slots.size());
    resources.slots.push_back({.key = key, .id = id});
    found = resources.by_key.emplace(std::move(key), index).first;
  }
  const typename Table<Resource>::Slot &slot = resources.slots[found->second];
  return slot.id ? Handle<Resource>{.index = found->second, .generation = slot.generation} : Handle<Resource>{};
}

std::optional<renderer::MeshId> ResourceManager::create(const std::string &path, Traits<Mesh> /*kind*/) {
  if (path.starts_with(kBuiltin)) {
    std::vector<std::string> names;
    for (size_t i = 0; i < static_cast<size_t>(renderer::Primitive::Count); ++i) {
      const auto primitive = static_cast<renderer::Primitive>(i);
      names.push_back(std::string(kBuiltin) + utils::toLower(reflect::enumName(primitive).value_or("")));
      if (names.back() == path) {
        const renderer::MeshId mesh = renderer_->primitive(primitive);
        return mesh.valid() ? std::optional(mesh) : std::nullopt;
      }
    }
    const std::vector<std::string_view> candidates(names.begin(), names.end());
    const std::optional<std::string_view> closest = utils::closestMatch(path, candidates);
    log::error("There is no built-in mesh '{}'{}", path, closest ? std::format("; did you mean '{}'?", *closest) : "");
    return std::nullopt;
  }
  const std::optional<renderer::MeshData> data = renderer::loadFromObj(path.c_str());
  if (!data) {
    return std::nullopt;
  }
  return renderer_->createMesh(data->vertices, data->indices);
}

std::optional<renderer::TextureId> ResourceManager::create(const TextureKey &key, Traits<Texture> /*kind*/) {
  if (key.path == kWhiteTexture) {
    return renderer_->defaultTexture();
  }
  if (key.path.starts_with(kBuiltin)) {
    log::error("There is no built-in texture '{}'; the only one is '{}'", key.path, kWhiteTexture);
    return std::nullopt;
  }
  const std::optional<renderer::TextureData> data = renderer::loadTexture(key.path.c_str());
  if (!data) {
    return std::nullopt;
  }
  return renderer_->createTexture(*data, key.color_space);
}

// {"shader": "lit", "params": {"tint": [1, 0.5, 0.5, 1], "albedo": "assets/textures/grave.png"}}
std::optional<renderer::MaterialId> ResourceManager::create(const std::string &path, Traits<Material> /*kind*/) {
  if (!path.ends_with(kMaterialExtension)) {
    log::error("{}: a material is a {} file", path, kMaterialExtension);
    return std::nullopt;
  }
  const std::optional<std::string> text = json::detail::readText(utils::basePath() + path);
  if (!text) {
    return std::nullopt;
  }
  json::detail::InputDocument document(path);
  if (!document.parse(*text)) {
    return std::nullopt;
  }
  const json::Reader root = document.root();

  // The shader is read first, since it gives the parameters their types.
  static constexpr std::array<std::string_view, 2> kFields{"shader", "params"};
  std::optional<std::string> shader_name;
  bool ok = root.forEachMember("a material", [&](std::string_view key, json::Reader member) {
    if (key == "shader") {
      return member.readString(shader_name.emplace());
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
  if (!shader_name) {
    root.error("a material needs a \"shader\"");
    return std::nullopt;
  }
  const std::optional<gfx::ShaderId> shader = renderer_->loadShader(*shader_name);
  if (!shader) {
    return std::nullopt;
  }

  const gfx::ShaderReflection &reflection = renderer_->shaderReflection(*shader);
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
      const std::optional<renderer::MaterialParam> param = readParam(value, field->type, *this);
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

  const std::optional<renderer::MaterialId> material = renderer_->createMaterial(*shader);
  if (material) {
    for (const auto &[name, value] : params) {
      renderer_->setParam(*material, name, value);
    }
  }
  return material;
}

template <Kind Resource> void ResourceManager::write(json::Writer out, Handle<Resource> handle) const {
  if (!handle.valid()) {
    out.null();
    return;
  }
  const typename Table<Resource>::Slot *slot = find(handle);
  if (slot == nullptr) {
    out.error(
        std::format("the {} handle {}:{} isn't loaded", Traits<Resource>::kName, handle.index, handle.generation));
    out.null();
    return;
  }
  if constexpr (std::same_as<Resource, Texture>) {
    if (slot->key.color_space == renderer::ColorSpace::Linear) {
      const json::Writer members = out.object();
      members.member("path").string(slot->key.path);
      members.member("linear").boolean(true);
      return;
    }
  }
  out.string(keyPath(slot->key));
}

template <Kind Resource> bool ResourceManager::read(json::Reader in, Handle<Resource> &handle) {
  if (in.isNull()) {
    handle = {};
    return true;
  }
  std::string_view path;
  if constexpr (std::same_as<Resource, Texture>) {
    bool linear = false;
    if (in.isString()) {
      if (!in.readString(path)) {
        return false;
      }
    } else {
      static constexpr std::array<std::string_view, 2> kFields{"path", "linear"};
      bool has_path = false;
      const bool ok = in.forEachMember("a texture", [&](std::string_view key, json::Reader member) {
        if (key == "path") {
          has_path = true;
          return member.readString(path);
        }
        if (key == "linear") {
          return member.readBool(linear);
        }
        member.unknownName("a field of a texture", key, kFields);
        return false;
      });
      if (!ok) {
        return false;
      }
      if (!has_path) {
        in.error("a texture needs a \"path\"");
        return false;
      }
    }
    handle = loadTexture(path, linear ? renderer::ColorSpace::Linear : renderer::ColorSpace::Srgb);
  } else {
    if (!in.readString(path)) {
      return false;
    }
    handle = load<Resource>(path);
  }
  if (!handle.valid()) {
    in.error(std::format("can't load the {} '{}'", Traits<Resource>::kName, path));
    return false;
  }
  return true;
}

template MeshHandle ResourceManager::load<Mesh>(std::string_view path);
template TextureHandle ResourceManager::load<Texture>(std::string_view path);
template MaterialHandle ResourceManager::load<Material>(std::string_view path);
template void ResourceManager::write<Mesh>(json::Writer out, MeshHandle handle) const;
template void ResourceManager::write<Texture>(json::Writer out, TextureHandle handle) const;
template void ResourceManager::write<Material>(json::Writer out, MaterialHandle handle) const;
template bool ResourceManager::read<Mesh>(json::Reader in, MeshHandle &handle);
template bool ResourceManager::read<Texture>(json::Reader in, TextureHandle &handle);
template bool ResourceManager::read<Material>(json::Reader in, MaterialHandle &handle);

} // namespace strafe::resources
