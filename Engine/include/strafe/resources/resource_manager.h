#pragma once

#include "strafe/core/file_watcher.h"
#include "strafe/renderer/material.h"
#include "strafe/renderer/texture.h"
#include "strafe/resources/handle.h"
#include "strafe/resources/model.h"

// A defaulted <=> returns std::strong_ordering, which needs this.
#include <array>
#include <compare> // IWYU pragma: keep
#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace strafe::json {
class Reader;
class Writer;
} // namespace strafe::json

namespace strafe::renderer {
class Renderer;
} // namespace strafe::renderer

namespace strafe::resources {

// Starts the paths of resources the engine makes rather than loads.
inline constexpr std::string_view kBuiltinPrefix = "builtin:";

// A texture is cached per color space, since the GPU image differs.
struct TextureKey {
  std::string path;
  renderer::ColorSpace color_space = renderer::ColorSpace::Srgb;

  auto operator<=>(const TextureKey &) const = default;
};

template <typename Resource> struct Traits;
// kExtensions are the files a kind loads, and kBuiltins the paths it makes,
// for tools that offer a choice of paths.
template <> struct Traits<Model> {
  // Models live in the resource manager, so this points at one there.
  using Id = const Model *;
  using Key = std::string;
  static constexpr std::string_view kName = "model";
  static constexpr std::array<std::string_view, 2> kExtensions{".glb", ".gltf"};
  static constexpr std::array<std::string_view, 3> kBuiltins{"builtin:cube", "builtin:sphere", "builtin:plane"};
};
template <> struct Traits<Texture> {
  using Id = renderer::TextureId;
  using Key = TextureKey;
  static constexpr std::string_view kName = "texture";
  // What stb_image reads.
  static constexpr std::array<std::string_view, 8> kExtensions{".png", ".jpg", ".jpeg", ".tga",
                                                               ".bmp", ".psd", ".gif",  ".hdr"};
  static constexpr std::array<std::string_view, 1> kBuiltins{"builtin:white"};
};
template <> struct Traits<Material> {
  using Id = renderer::MaterialId;
  using Key = std::string;
  static constexpr std::string_view kName = "material";
  static constexpr std::array<std::string_view, 1> kExtensions{".material"};
  static constexpr std::array<std::string_view, 1> kBuiltins{"builtin:default"};
};

template <typename Resource>
concept Kind = requires { typename Traits<Resource>::Id; };

// Loads models, textures and materials by path, once each. Paths are relative
// to the executable. "builtin:cube", "builtin:sphere" and "builtin:plane" are
// the primitive models, "builtin:white" is the default texture, and
// "builtin:default" a plain white lit material.
class ResourceManager {
public:
  template <Kind Resource> struct Table {
    using Key = Traits<Resource>::Key;
    using Id = Traits<Resource>::Id;

    struct Slot {
      Key key;
      uint32_t generation = 1;
      // Empty when loading failed.
      std::optional<Id> id;
      // On its file and any others it was read from. None for a built-in
      // path, which has no file.
      std::vector<WatchId> watches;
      // The file changed, so the resource is loaded again at the next
      // reloadDirty, however many changes there were.
      bool dirty = false;
    };

    std::vector<Slot> slots;
    std::map<Key, uint32_t> by_key;
  };

  ResourceManager() = default;
  ~ResourceManager() = default;

  ResourceManager(const ResourceManager &) = delete;
  ResourceManager &operator=(const ResourceManager &) = delete;

  void initialize(renderer::Renderer &renderer, FileWatcher &watcher);
  // Forgets every resource. The renderer frees their GPU data at its shutdown.
  void shutdown();

  // Loads every resource whose file changed again, keeping its handle and
  // id, so whatever uses it shows the new version. One that fails keeps the
  // version it had. Runs between frames.
  void reloadDirty();

  // The same path gives the same handle. Null after logging why when loading
  // fails, and a path that failed isn't tried again.
  template <Kind Resource> Handle<Resource> load(std::string_view path);
  TextureHandle loadTexture(std::string_view path, renderer::ColorSpace color_space);
  // A material from the text of a .material file, read as its file would be,
  // but not kept as a resource: the caller destroys it.
  std::optional<renderer::MaterialId> createMaterial(std::string_view text, const std::string &path);

  // Invalid for a null handle or one that isn't loaded.
  template <Kind Resource> Traits<Resource>::Id get(Handle<Resource> handle) const {
    const typename Table<Resource>::Slot *slot = find(handle);
    return slot && slot->id ? *slot->id : typename Traits<Resource>::Id{};
  }
  // Empty for a null handle or one that isn't loaded.
  template <Kind Resource> std::string_view path(Handle<Resource> handle) const {
    const typename Table<Resource>::Slot *slot = find(handle);
    return slot ? keyPath(slot->key) : std::string_view{};
  }

  template <Kind Resource> const Table<Resource> &table() const { return std::get<Table<Resource>>(tables_); }

  // A handle in JSON is its path, or null. A texture in linear color space is
  // {"path": "...", "linear": true}.
  template <Kind Resource> void write(json::Writer out, Handle<Resource> handle) const;
  // Loads the path. Fails when loading does.
  template <Kind Resource> bool read(json::Reader in, Handle<Resource> &handle);

private:
  template <Kind Resource> Table<Resource> &mutableTable() { return std::get<Table<Resource>>(tables_); }

  template <Kind Resource> const Table<Resource>::Slot *find(Handle<Resource> handle) const {
    const Table<Resource> &resources = table<Resource>();
    if (!handle.valid() || handle.index >= resources.slots.size()) {
      return nullptr;
    }
    const typename Table<Resource>::Slot &slot = resources.slots[handle.index];
    return slot.generation == handle.generation && slot.id ? &slot : nullptr;
  }

  template <Kind Resource> Handle<Resource> acquire(Traits<Resource>::Key key);
  // Watches the slot's files again, which can change with each load.
  template <Kind Resource> void watch(uint32_t index);
  template <Kind Resource> void unwatch(const Table<Resource> &resources);
  template <Kind Resource> void reloadTable();

  static std::string_view keyPath(const std::string &key) { return key; }
  static std::string_view keyPath(const TextureKey &key) { return key.path; }

  std::optional<const Model *> create(const std::string &path, Traits<Model> kind);
  std::optional<renderer::TextureId> create(const TextureKey &key, Traits<Texture> kind);
  std::optional<renderer::MaterialId> create(const std::string &path, Traits<Material> kind);

  // Puts the freshly loaded source where target is, so target's id stays.
  bool replace(renderer::TextureId target, renderer::TextureId source, Traits<Texture> kind);
  bool replace(renderer::MaterialId target, renderer::MaterialId source, Traits<Material> kind);
  bool replace(const Model *target, const Model *source, Traits<Model> kind);

  renderer::Renderer *renderer_ = nullptr;
  FileWatcher *watcher_ = nullptr;
  std::tuple<Table<Model>, Table<Texture>, Table<Material>> tables_;
  // Never shrinks while running, so a model's address lasts as long as the manager.
  std::deque<Model> models_;
  // Emptied by a reload, for the next model to reuse.
  std::vector<Model *> free_models_;
};

} // namespace strafe::resources
