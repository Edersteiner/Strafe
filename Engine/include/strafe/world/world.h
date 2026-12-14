#pragma once

#include "strafe/core/file_watcher.h"
#include "strafe/core/json_value.h"
#include "strafe/ecs/registry.h"
#include "strafe/world/brush_meshes.h"
#include "strafe/world/map.h"
#include "strafe/world/save_file.h"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace strafe::ecs {
class ComponentRegistry;
struct ComponentDesc;
} // namespace strafe::ecs

namespace strafe::world {

// A component's value as a map's files give it, with every field.
struct ComponentValue {
  const ecs::ComponentDesc *component = nullptr;
  json::Value value;
};

// The save that quick save and quick load use.
inline constexpr std::string_view kQuickSave = "quick";

// The entities and the map they were loaded from.
class World {
public:
  World() = default;
  ~World() = default;

  World(const World &) = delete;
  World &operator=(const World &) = delete;

  void initialize(const ecs::ComponentRegistry &components, FileWatcher &watcher);
  // Destroys every entity and forgets the map.
  void shutdown();

  ecs::Registry &entities() { return entities_; }
  const Map &map() const { return map_; }

  // What loadRequested did.
  struct Requests {
    bool map_loaded = false;
    bool save_loaded = false;
  };

  // Waits for loadRequested, so the registry never changes in the middle of a
  // system.
  void load(std::string path) { requested_ = std::move(path); }
  // Replaces every entity with the requested map's. Keeps the current map
  // when the new one has any error.
  //
  // Without a request, brings the map up to date with its files when they
  // changed, keeping what the game did: only what the files changed is
  // written onto the entities, placements added or removed spawn or destroy
  // theirs, and entities the game destroyed stay destroyed. That isn't a new
  // map, so map_loaded stays false.
  //
  // Then saves and loads the states asked for.
  Requests loadRequested();

  // Writes the world as name.save in the app's data folder, or replaces it
  // from there, at the next loadRequested after any map it loads. A save
  // with any error leaves the world as it is. Names are letters, digits, -
  // and _.
  void saveState(std::string name);
  void loadState(std::string name);

  // The world as a save holds it. Empty after logging a value JSON can't hold.
  std::optional<SaveFile> makeSave();
  // Replaces the world with save right away, brought up to date with the
  // map's files. source names it in messages. False after logging every
  // error, with the world as it was.
  bool restore(SaveFile save, const std::string &source);

  // While held, changes to the map's files wait, and apply at the first
  // loadRequested after. A demo holds them, since it doesn't record them.
  void holdReloads(bool held) { reloads_held_ = held; }

  void drawBrushes() const;

private:
  // One entity the map placed.
  struct Placement {
    // As the map has it, to find the same placement after the map changes.
    std::string text;
    std::string definition;
    // As the files give them, to tell what a change to the files changes.
    std::vector<ComponentValue> values;
    // Invalid once the game destroys it.
    ecs::Entity entity;
  };

  // The map's file and what it was read from, ready to spawn.
  struct Loaded {
    Map map;
    std::vector<Placement> placements;
    std::vector<std::string> definitions;
  };

  // What update did to the placements.
  struct Changes {
    size_t kept = 0;
    size_t added = 0;
    size_t removed = 0;
    // Kept ones whose values in the files changed.
    size_t changed = 0;
  };

  struct StateRequest {
    bool save = false;
    std::string name;
  };

  // Every error is logged, and the current entities stay as they are.
  std::optional<Loaded> read(const std::string &path) const;
  void reload();
  // Brings the entities up to date with loaded, the map as its files are
  // now, keeping what the game did.
  Changes update(Loaded loaded);
  // Replaces the map, and builds its brushes' meshes.
  void setMap(Map map);
  void writeSave(const std::string &name);
  // True when the world was replaced.
  bool readSave(const std::string &name);
  // The map's file and its definitions', each change of which reloads it.
  void watchFiles(const std::string &map, const std::vector<std::string> &definitions);
  void unwatchFiles();

  const ecs::ComponentRegistry *components_ = nullptr;
  FileWatcher *watcher_ = nullptr;
  ecs::Registry entities_;
  Map map_;
  BrushMeshes brush_meshes_;
  std::vector<Placement> placements_;
  std::vector<WatchId> watches_;
  std::optional<std::string> requested_;
  // In the order they were asked for.
  std::vector<StateRequest> state_requests_;
  // A file of the map changed, so it's brought up to date at the next
  // loadRequested, however many changed.
  bool dirty_ = false;
  bool reloads_held_ = false;
};

} // namespace strafe::world
