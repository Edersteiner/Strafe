#pragma once

#include "strafe/ecs/registry.h"
#include "strafe/world/map.h"

#include <optional>
#include <string>

namespace strafe::ecs {
class ComponentRegistry;
} // namespace strafe::ecs

namespace strafe::world {

// The entities and the map they were loaded from.
class World {
public:
  World() = default;
  ~World() = default;

  World(const World &) = delete;
  World &operator=(const World &) = delete;

  void initialize(const ecs::ComponentRegistry &components);
  // Destroys every entity and forgets the map.
  void shutdown();

  ecs::Registry &entities() { return entities_; }
  const Map &map() const { return map_; }

  // Waits for loadRequested, so the registry never changes in the middle of a
  // system.
  void load(std::string path) { requested_ = std::move(path); }
  // Replaces every entity with the requested map's. Keeps the current map
  // when the new one has any error. True when a map was loaded.
  bool loadRequested();

  void drawBrushes() const;

private:
  const ecs::ComponentRegistry *components_ = nullptr;
  ecs::Registry entities_;
  Map map_;
  std::optional<std::string> requested_;
};

} // namespace strafe::world
