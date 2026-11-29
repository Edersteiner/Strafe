#pragma once

#include <string_view>

namespace strafe {

class Application;

namespace ecs {
class Registry;
} // namespace ecs

namespace world {
class World;
} // namespace world

// What the game takes place in. Usable from App::onInit until App::onShutdown
// returns, like Engine, Input and Renderer.
class World {
public:
  World() = delete;

  // The entities and their components.
  static ecs::Registry &entities();

  // Replaces every entity with the map's at the start of the next frame, then
  // calls App::onMapLoaded. A map with any error leaves the current one.
  static void load(std::string_view path);
  // The loaded map's, empty before one loads.
  static std::string_view mapName();
  static std::string_view mapPath();

private:
  friend class Application;

  static world::World &instance();

  // Set by Application while the app runs.
  static world::World *world_;
};

} // namespace strafe
