#include "strafe/world/world.h"

#include "strafe/core/log.h"
#include "strafe/core/utils.h"
#include "strafe/renderer.h"
#include "strafe/resources.h"
#include "world/map_loader.h"
#include "world/map_reload.h"

#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace strafe::world {

void World::initialize(const ecs::ComponentRegistry &components, FileWatcher &watcher) {
  components_ = &components;
  watcher_ = &watcher;
}

void World::shutdown() {
  for (const WatchId watch : watches_) {
    watcher_->unwatch(watch);
  }
  watches_.clear();
  entities_.clear();
  map_ = {};
  placements_.clear();
  requested_.reset();
  dirty_ = false;
}

bool World::loadRequested() {
  if (!requested_) {
    if (dirty_) {
      dirty_ = false;
      reload();
    }
    return false;
  }
  const std::string path = std::move(*requested_);
  requested_.reset();
  dirty_ = false;

  std::optional<Loaded> loaded = read(path);
  if (!loaded) {
    log::error("{}: not loaded, keeping {}", path, map_.path.empty() ? "no map" : map_.path);
    return false;
  }
  // Spawning into the cleared registry, rather than swapping in the one the
  // map was read into, keeps ids from before invalid.
  entities_.clear();
  for (Placement &placement : loaded->placements) {
    placement.entity = spawn(entities_, placement.values, placement.definition);
  }
  map_ = std::move(loaded->map);
  placements_ = std::move(loaded->placements);
  watchFiles(map_.path, loaded->definitions);
  log::info("Loaded map {} with {} entities", path, entities_.size());
  return true;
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
  const auto keys = [](const std::vector<Placement> &placements) {
    std::vector<PlacementKey> found;
    found.reserve(placements.size());
    for (const Placement &placement : placements) {
      found.push_back({.text = placement.text, .definition = placement.definition});
    }
    return found;
  };
  const std::vector<std::optional<size_t>> matches = matchPlacements(keys(placements_), keys(loaded->placements));

  std::vector<bool> kept(placements_.size(), false);
  size_t added = 0;
  for (size_t index = 0; index < matches.size(); ++index) {
    Placement &placement = loaded->placements[index];
    const std::optional<size_t> match = matches[index];
    if (!match) {
      placement.entity = spawn(entities_, placement.values, placement.definition);
      ++added;
      continue;
    }
    const Placement &old = placements_[*match];
    kept[*match] = true;
    if (entities_.alive(old.entity)) {
      merge(entities_, old.entity, old.values, placement.values, placement.definition);
      placement.entity = old.entity;
    }
  }
  size_t removed = 0;
  for (size_t index = 0; index < placements_.size(); ++index) {
    if (!kept[index]) {
      ++removed;
      if (entities_.alive(placements_[index].entity)) {
        entities_.destroy(placements_[index].entity);
      }
    }
  }
  map_ = std::move(loaded->map);
  placements_ = std::move(loaded->placements);
  watchFiles(map_.path, loaded->definitions);
  log::info(
      "Reloaded map {}: {} placements kept, {} added, {} removed", map_.path, placements_.size() - added, added,
      removed);
}

void World::watchFiles(const std::string &map, const std::vector<std::string> &definitions) {
  for (const WatchId watch : watches_) {
    watcher_->unwatch(watch);
  }
  watches_.clear();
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
