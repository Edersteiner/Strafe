#include "strafe/resources/resource_manager.h"

#include "resources/loaders/material_loader.h"
#include "resources/loaders/model_loader.h"
#include "resources/loaders/texture_loader.h"
#include "strafe/core/json.h"

#include <array>
#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace strafe::resources {

namespace {

std::string normalize(std::string_view path) { return std::filesystem::path(path).lexically_normal().generic_string(); }

} // namespace

void ResourceManager::initialize(renderer::Renderer &renderer) { renderer_ = &renderer; }

void ResourceManager::shutdown() {
  tables_ = {};
  models_.clear();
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
    // The empty slot goes in first, so a resource that loads itself through
    // others, like a material its own grandparent, finds it and fails.
    // Creating can add slots, so the new one is reached by index.
    const auto index = static_cast<uint32_t>(resources.slots.size());
    resources.slots.push_back({.key = key});
    found = resources.by_key.emplace(key, index).first;
    resources.slots[index].id = create(key, Traits<Resource>{});
  }
  const typename Table<Resource>::Slot &slot = resources.slots[found->second];
  return slot.id ? Handle<Resource>{.index = found->second, .generation = slot.generation} : Handle<Resource>{};
}

std::optional<const Model *> ResourceManager::create(const std::string &path, Traits<Model> /*kind*/) {
  std::optional<Model> model = resources::loadModel(*this, *renderer_, path);
  if (!model) {
    return std::nullopt;
  }
  return &models_.emplace_back(std::move(*model));
}

std::optional<renderer::TextureId> ResourceManager::create(const TextureKey &key, Traits<Texture> /*kind*/) {
  return resources::loadTexture(*renderer_, key);
}

std::optional<renderer::MaterialId> ResourceManager::create(const std::string &path, Traits<Material> /*kind*/) {
  return resources::loadMaterial(*this, *renderer_, path);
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

template ModelHandle ResourceManager::load<Model>(std::string_view path);
template TextureHandle ResourceManager::load<Texture>(std::string_view path);
template MaterialHandle ResourceManager::load<Material>(std::string_view path);
template void ResourceManager::write<Model>(json::Writer out, ModelHandle handle) const;
template void ResourceManager::write<Texture>(json::Writer out, TextureHandle handle) const;
template void ResourceManager::write<Material>(json::Writer out, MaterialHandle handle) const;
template bool ResourceManager::read<Model>(json::Reader in, ModelHandle &handle);
template bool ResourceManager::read<Texture>(json::Reader in, TextureHandle &handle);
template bool ResourceManager::read<Material>(json::Reader in, MaterialHandle &handle);

} // namespace strafe::resources
