#include "strafe/world/world.h"

#include "strafe/app_data.h"
#include "strafe/core/json.h"
#include "strafe/core/log.h"
#include "strafe/core/utils.h"
#include "strafe/renderer.h"
#include "strafe/resources.h"
#include "strafe/world/save_file.h"
#include "world/map_loader.h"
#include "world/map_reload.h"
#include "world/save_state.h"

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace strafe::world {

namespace {

bool validSaveName(std::string_view name) {
  if (!AppData::isValidName(name)) {
    log::error("'{}' can't name a save, which takes letters, digits, - and _", name);
    return false;
  }
  return true;
}

std::optional<SaveFile> readSaveFile(const std::string &path) {
  std::error_code error;
  if (!std::filesystem::exists(path, error)) {
    log::error("There is no save {}", path);
    return std::nullopt;
  }
  const std::optional<std::string> text = json::detail::readText(path);
  return text ? parseSave(*text, path) : std::nullopt;
}

} // namespace

void World::initialize(const ecs::ComponentRegistry &components, FileWatcher &watcher) {
  components_ = &components;
  watcher_ = &watcher;
}

void World::shutdown() {
  unwatchFiles();
  entities_.clear();
  map_ = {};
  placements_.clear();
  requested_.reset();
  state_requests_.clear();
  dirty_ = false;
}

World::Requests World::loadRequested() {
  Requests done;
  if (requested_) {
    const std::string path = std::move(*requested_);
    requested_.reset();
    dirty_ = false;
    std::optional<Loaded> read_map = read(path);
    if (read_map) {
      // Spawning into the cleared registry, rather than swapping in the one
      // the map was read into, keeps ids from before invalid.
      entities_.clear();
      for (Placement &placement : read_map->placements) {
        placement.entity = spawn(entities_, placement.values, placement.definition);
      }
      map_ = std::move(read_map->map);
      placements_ = std::move(read_map->placements);
      watchFiles(map_.path, read_map->definitions);
      log::info("Loaded map {} with {} entities", path, entities_.size());
      done.map_loaded = true;
    } else {
      log::error("{}: not loaded, keeping {}", path, map_.path.empty() ? "no map" : map_.path);
    }
  } else if (dirty_ && !reloads_held_) {
    dirty_ = false;
    reload();
  }
  // After the map, so a save holds the map just loaded.
  for (const StateRequest &request : std::exchange(state_requests_, {})) {
    if (request.save) {
      writeSave(request.name);
    } else {
      done.save_loaded = readSave(request.name) || done.save_loaded;
    }
  }
  return done;
}

void World::saveState(std::string name) {
  if (validSaveName(name)) {
    state_requests_.push_back({.save = true, .name = std::move(name)});
  }
}

void World::loadState(std::string name) {
  if (validSaveName(name)) {
    state_requests_.push_back({.save = false, .name = std::move(name)});
  }
}

std::optional<World::Loaded> World::read(const std::string &path) const {
  // Into a throwaway registry, which finds any error before the current map
  // is touched, and gives each placement's values as the files have them.
  ecs::Registry scratch;
  Loaded loaded;
  std::vector<PlacedEntity> placed;
  if (!loadMap(path, *components_, scratch, loaded.map, placed, loaded.definitions)) {
    return std::nullopt;
  }
  for (PlacedEntity &entity : placed) {
    loaded.placements.push_back({
        .text = std::move(entity.text),
        .definition = std::move(entity.definition),
        .values = componentValues(*components_, scratch, entity.entity),
    });
  }
  return loaded;
}

void World::reload() {
  std::optional<Loaded> loaded = read(map_.path);
  if (!loaded) {
    log::error("{}: not reloaded, keeping it as it was", map_.path);
    return;
  }
  const Changes changes = update(std::move(*loaded));
  log::info(
      "Reloaded map {}: {} placements kept, {} added, {} removed", map_.path, changes.kept, changes.added,
      changes.removed);
}

World::Changes World::update(Loaded loaded) {
  const auto keys = [](const std::vector<Placement> &placements) {
    std::vector<PlacementKey> found;
    found.reserve(placements.size());
    for (const Placement &placement : placements) {
      found.push_back({.text = placement.text, .definition = placement.definition});
    }
    return found;
  };
  const std::vector<std::optional<size_t>> matches = matchPlacements(keys(placements_), keys(loaded.placements));

  Changes changes;
  std::vector<bool> kept(placements_.size(), false);
  for (size_t index = 0; index < matches.size(); ++index) {
    Placement &placement = loaded.placements[index];
    const std::optional<size_t> match = matches[index];
    if (!match) {
      placement.entity = spawn(entities_, placement.values, placement.definition);
      ++changes.added;
      continue;
    }
    const Placement &old = placements_[*match];
    kept[*match] = true;
    ++changes.kept;
    if (entities_.alive(old.entity)) {
      placement.entity = old.entity;
      if (merge(entities_, old.entity, old.values, placement.values, placement.definition)) {
        ++changes.changed;
      }
    }
  }
  for (size_t index = 0; index < placements_.size(); ++index) {
    if (!kept[index]) {
      ++changes.removed;
      if (entities_.alive(placements_[index].entity)) {
        entities_.destroy(placements_[index].entity);
      }
    }
  }
  map_ = std::move(loaded.map);
  placements_ = std::move(loaded.placements);
  watchFiles(map_.path, loaded.definitions);
  return changes;
}

std::optional<SaveFile> World::makeSave() {
  std::optional<std::vector<SavedPool>> pools = savePools(*components_, entities_);
  if (!pools) {
    return std::nullopt;
  }
  ecs::Registry::Slots slots = entities_.slots();
  SaveFile save{
      .map = map_.path,
      .generations = std::move(slots.generations),
      .free_slots = std::move(slots.free),
      .pools = std::move(*pools),
  };
  save.placements.reserve(placements_.size());
  for (const Placement &placement : placements_) {
    save.placements.push_back({
        .text = placement.text,
        .definition = placement.definition,
        .values = valuesObject(placement.values),
        .entity = placement.entity,
    });
  }
  return save;
}

void World::writeSave(const std::string &name) {
  if (AppData::folder().empty()) {
    log::error("Can't save {}, since the app has no data folder", name);
    return;
  }
  const std::string path = AppData::pathOf<SaveFile>(name).string();
  const std::optional<SaveFile> save = makeSave();
  if (!save || !AppData::save(name, *save)) {
    log::error("{}: not saved", path);
    return;
  }
  log::info("Saved {} entities to {}", entities_.size(), path);
}

bool World::readSave(const std::string &name) {
  if (AppData::folder().empty()) {
    log::error("Can't load {}, since the app has no data folder", name);
    return false;
  }
  const std::string path = AppData::pathOf<SaveFile>(name).string();
  std::optional<SaveFile> save = readSaveFile(path);
  if (!save || !restore(std::move(*save), path)) {
    return false;
  }
  log::info("Loaded {} with {} entities", path, entities_.size());
  return true;
}

bool World::restore(SaveFile save, const std::string &source) {
  // The map as its files are now, which the save is brought up to date with.
  std::optional<Loaded> loaded;
  if (!save.map.empty()) {
    loaded = read(save.map);
    if (!loaded) {
      log::error("{}: not loaded, since its map {} has errors", source, save.map);
      return false;
    }
  }
  // Into a registry of its own, so an error leaves the world untouched.
  ecs::Registry restored;
  bool ok = restoreRegistry(*components_, save, restored, source);
  std::vector<Placement> placements;
  placements.reserve(save.placements.size());
  for (SavedPlacement &saved : save.placements) {
    std::optional<std::vector<ComponentValue>> values = valuesFromObject(*components_, saved.values, source);
    if (!values) {
      ok = false;
      continue;
    }
    placements.push_back({
        .text = std::move(saved.text),
        .definition = std::move(saved.definition),
        .values = std::move(*values),
        .entity = saved.entity,
    });
  }
  if (!ok) {
    log::error("{}: not loaded, keeping the world as it is", source);
    return false;
  }

  entities_.swap(restored);
  placements_ = std::move(placements);
  dirty_ = false;
  if (loaded) {
    const Changes changes = update(std::move(*loaded));
    if (changes.changed + changes.added + changes.removed > 0) {
      log::info(
          "{}: the map's files changed since the save, so its placements were brought up to date: {} changed, {} "
          "added, {} removed",
          source, changes.changed, changes.added, changes.removed);
    }
  } else {
    map_ = {};
    placements_.clear();
    unwatchFiles();
  }
  return true;
}

void World::watchFiles(const std::string &map, const std::vector<std::string> &definitions) {
  unwatchFiles();
  std::vector<std::string> files{map};
  for (const std::string &definition : definitions) {
    if (!definition.starts_with(resources::kBuiltinPrefix)) {
      files.push_back(definition);
    }
  }
  for (const std::string &file : files) {
    watches_.push_back(watcher_->watch(utils::contentPath(file), [this] { dirty_ = true; }));
  }
}

void World::unwatchFiles() {
  for (const WatchId watch : watches_) {
    watcher_->unwatch(watch);
  }
  watches_.clear();
}

void World::drawBrushes() const {
  const renderer::MeshId cube = Renderer::primitive(renderer::Primitive::Cube);
  for (const Brush &brush : map_.brushes) {
    const renderer::MaterialId material = Resources::get(brush.material);
    if (material.valid()) {
      Renderer::draw({.mesh = cube, .material = material, .transform = brush.transform().toMatrix()});
    }
  }
}

} // namespace strafe::world
