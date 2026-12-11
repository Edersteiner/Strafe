#pragma once

#include "strafe/core/file_watcher.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>

namespace strafe {

class Application;

namespace ecs {
class ComponentRegistry;
class Schedule;
} // namespace ecs

namespace reflect {
class TypeRegistry;
} // namespace reflect

// The running engine itself. Usable from App::onInit until App::onShutdown
// returns, like Input and Renderer.
class Engine {
public:
  Engine() = delete;

  // Every [[reflect]] type of the engine and the app, by name or id.
  static const reflect::TypeRegistry &types();
  // Every [[component]] of the engine and the app, by name or id.
  static const ecs::ComponentRegistry &components();
  // Every [[system]], in the order each stage runs them.
  static ecs::Schedule &systems();

  // Frames per second and frame time in the top right corner.
  static bool perfOverlayShown();
  static void showPerfOverlay(bool shown);

  // Loads the game's files from folder from now on: assets by the same
  // relative paths, and shaders from its shaders/ before the engine's. For a
  // tool like the editor, which works on a game in another folder. Anything
  // loaded before keeps the files it came from.
  static void setContentRoot(const std::filesystem::path &folder);

  // Calls on_change at the start of a frame once the file has changed, while
  // hot reload is on. The path is used as given, so a game's file goes
  // through utils::contentPath.
  static WatchId watchFile(const std::filesystem::path &file, FileWatcher::ChangeFn on_change);
  static void unwatchFile(WatchId id);
  // Whether watched files are checked for changes. AppConfig::hot_reload
  // sets it at startup.
  static bool hotReload();
  static void setHotReload(bool on);
  // Calls back for every watched file at the start of the next frame, even
  // while hot reload is off. Returns how many there are.
  static size_t reloadAll();

  // Demos, as .demo files in AppData's folder. A recording holds the world
  // when it starts and each frame's game input and delta seconds after. Each
  // takes effect at the start of the next frame and ends the demo before it.
  static void recordDemo(std::string name);
  // Plays a demo in time with the clock, from its world, until it ends or
  // stopDemo. The game reads the demo's input instead of the player's.
  static void playDemo(std::string name);
  // Plays a demo as fast as the game draws, then logs the frames per second.
  static void timeDemo(std::string name);
  // Ends a recording, writing it, or the demo playing.
  static void stopDemo();
  static bool recordingDemo();
  static bool playingDemo();

  // Frames per second at most, or 0 for no limit.
  static uint32_t frameRateLimit();
  static void setFrameRateLimit(uint32_t frames_per_second);

  // Seconds since the engine started.
  static float time();

  // Ends the main loop after the current frame.
  static void quit();

private:
  friend class Application;

  static Application &application();

  // Set by Application while the app runs.
  static Application *application_;
};

} // namespace strafe
