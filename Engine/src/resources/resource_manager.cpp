#include "strafe/resources/resource_manager.h"

#include "resources/loaders/material_loader.h"
#include "resources/loaders/model_loader.h"
#include "resources/loaders/texture_loader.h"
#include "strafe/core/json.h"
#include "strafe/core/log.h"
#include "strafe/core/utils.h"
#include "strafe/renderer/renderer.h"

#include <array>
#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

namespace strafe::resources {

namespace {

std::string normalize(std::string_view path) { return std::filesystem::path(path).lexically_normal().generic_string(); }

} // namespace

void ResourceManager::initialize(renderer::Renderer &renderer, FileWatcher &watcher) {
  renderer_ = &renderer;
  watcher_ = &watcher;
}

void ResourceManager::shutdown() {
  std::apply([this](const auto &...tables) { (unwatch(tables), ...); }, tables_);
  tables_ = {};
  models_.clear();
  free_models_.clear();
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
    // Failures too, so fixing the file loads it.
    watch<Resource>(index);
  }
  const typename Table<Resource>::Slot &slot = resources.slots[found->second];
  return slot.id ? Handle<Resource>{.index = found->second, .generation = slot.generation} : Handle<Resource>{};
}

template <Kind Resource> void ResourceManager::unwatch(const Table<Resource> &resources) {
  for (const typename Table<Resource>::Slot &slot : resources.slots) {
    for (const WatchId watch : slot.watches) {
      watcher_->unwatch(watch);
    }
  }
}

template <Kind Resource> void ResourceManager::watch(uint32_t index) {
  typename Table<Resource>::Slot &slot = mutableTable<Resource>().slots[index];
  for (const WatchId watch : slot.watches) {
    watcher_->unwatch(watch);
  }
  slot.watches.clear();
  const std::string_view path = keyPath(slot.key);
  if (path.starts_with(kBuiltinPrefix)) {
    return;
  }
  std::vector<std::string> files{std::string(path)};
  if constexpr (std::same_as<Resource, Model>) {
    if (slot.id) {
      files.insert(files.end(), (*slot.id)->files.begin(), (*slot.id)->files.end());
    }
  }
  for (const std::string &file : files) {
    slot.watches.push_back(watcher_->watch(
        utils::contentPath(file), [this, index] { mutableTable<Resource>().slots[index].dirty = true; }));
  }
}

void ResourceManager::reloadDirty() {
  reloadTable<Texture>();
  reloadTable<Material>();
  reloadTable<Model>();
}

template <Kind Resource> void ResourceManager::reloadTable() {
  Table<Resource> &resources = mutableTable<Resource>();
  // By index, since loading can add slots.
  for (size_t index = 0; index < resources.slots.size(); ++index) {
    if (!resources.slots[index].dirty) {
      continue;
    }
    resources.slots[index].dirty = false;
    const typename Table<Resource>::Key key = resources.slots[index].key;
    const std::string_view path = keyPath(key);
    std::optional<typename Traits<Resource>::Id> fresh = create(key, Traits<Resource>{});
    typename Table<Resource>::Slot &slot = resources.slots[index];
    if (!fresh) {
      if (slot.id) {
        log::warn("{}: keeps the {} loaded before", path, Traits<Resource>::kName);
      }
      continue;
    }
    if (!slot.id) {
      slot.id = fresh;
      log::info("Loaded {} {}", Traits<Resource>::kName, path);
    } else if (replace(*slot.id, *fresh, Traits<Resource>{})) {
      log::info("Reloaded {} {}", Traits<Resource>::kName, path);
    } else {
      log::warn("{}: keeps the {} loaded before", path, Traits<Resource>::kName);
      continue;
    }
    watch<Resource>(static_cast<uint32_t>(index));
  }
}

std::optional<const Model *> ResourceManager::create(const std::string &path, Traits<Model> /*kind*/) {
  std::optional<Model> model = resources::loadModel(*this, *renderer_, path);
  if (!model) {
    return std::nullopt;
  }
  if (free_models_.empty()) {
    return &models_.emplace_back(std::move(*model));
  }
  Model *reused = free_models_.back();
  free_models_.pop_back();
  *reused = std::move(*model);
  return reused;
}

std::optional<renderer::TextureId> ResourceManager::create(const TextureKey &key, Traits<Texture> /*kind*/) {
  return resources::loadTexture(*renderer_, key);
}

std::optional<renderer::MaterialId> ResourceManager::create(const std::string &path, Traits<Material> /*kind*/) {
  return resources::loadMaterial(*this, *renderer_, path);
}

std::optional<renderer::MaterialId> ResourceManager::createMaterial(std::string_view text, const std::string &path) {
  return resources::createMaterial(*this, *renderer_, text, path);
}

bool ResourceManager::replace(renderer::TextureId target, renderer::TextureId source, Traits<Texture> /*kind*/) {
  return renderer_->replaceTexture(target, source);
}

bool ResourceManager::replace(renderer::MaterialId target, renderer::MaterialId source, Traits<Material> /*kind*/) {
  return renderer_->replaceMaterial(target, source);
}

bool ResourceManager::replace(const Model *target, const Model *source, Traits<Model> /*kind*/) {
  // Every model is one of models_, which aren't const, and handing them out
  // as const keeps games from changing them.
  auto *replaced = const_cast<Model *>(target);
  auto *fresh = const_cast<Model *>(source);
  resources::replaceModel(*renderer_, *replaced, std::move(*fresh));
  *fresh = {};
  free_models_.push_back(fresh);
  return true;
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
