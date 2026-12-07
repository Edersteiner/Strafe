#include "strafe/world/world.h"

#include "strafe/core/log.h"
#include "strafe/renderer.h"
#include "strafe/resources.h"
#include "world/map_loader.h"

#include <string>
#include <utility>

namespace strafe::world {

void World::initialize(const ecs::ComponentRegistry &components) { components_ = &components; }

void World::shutdown() {
  entities_.clear();
  map_ = {};
  requested_.reset();
}

bool World::loadRequested() {
  if (!requested_) {
    return false;
  }
  const std::string path = std::move(*requested_);
  requested_.reset();

  // A first load into a throwaway registry finds any error before the current
  // map is touched. Loading again into the cleared registry, rather than
  // swapping in the throwaway one, keeps ids from before invalid.
  {
    ecs::Registry scratch;
    Map map;
    if (!loadMap(path, *components_, scratch, map)) {
      log::error("{}: not loaded, keeping {}", path, map_.path.empty() ? "no map" : map_.path);
      return false;
    }
  }
  entities_.clear();
  const bool loaded = loadMap(path, *components_, entities_, map_);
  log::info("Loaded map {} with {} entities", path, entities_.size());
  return loaded;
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
