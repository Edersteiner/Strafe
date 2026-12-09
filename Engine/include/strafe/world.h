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
  // Writes the world to name.save in AppData's folder at the start of the
  // next frame, after any map load. Everything the game keeps in components
  // is saved: [[state]] fields too, but not [[skip]] ones.
  static void saveState(std::string_view name);
  // Replaces the world with a save at the start of the next frame, after any
  // map load, without calling App::onMapLoaded. A save with any error leaves
  // the world as it is.
  static void loadState(std::string_view name);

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
