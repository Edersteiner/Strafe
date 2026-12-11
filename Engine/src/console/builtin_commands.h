#pragma once

#include "strafe/console/command.h"
#include "strafe/core/log.h"
#include "strafe/ecs/entity.h"
#include "strafe/renderer.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace strafe::console {

// The name of a system, completed from the schedule.
struct SystemName {
  std::string name;
};

template <> struct Argument<SystemName> {
  static constexpr std::string_view kType = "system";
  static constexpr size_t kWords = 1;
  static bool read(ArgumentReader &in, SystemName &value);
  static std::vector<std::string> choices();
};

// The name of a save, completed from those in the app's data folder.
struct SaveName {
  std::string name;
};

template <> struct Argument<SaveName> {
  static constexpr std::string_view kType = "save";
  static constexpr size_t kWords = 1;
  static bool read(ArgumentReader &in, SaveName &value);
  static std::vector<std::string> choices();
};

// The name of a demo, completed from those in the app's data folder.
struct DemoName {
  std::string name;
};

template <> struct Argument<DemoName> {
  static constexpr std::string_view kType = "demo";
  static constexpr size_t kWords = 1;
  static bool read(ArgumentReader &in, DemoName &value);
  static std::vector<std::string> choices();
};

// Lists every command, or explains one.
[[command]] void help(const std::optional<CommandName> &command);

// Removes every line from the console.
[[command]] void clear();

// Prints text.
[[command]] void echo(const RestOfLine &text);

// Quits the game.
[[command]] void quit();

// Shows or sets the lowest level that is logged.
[[command]] void logLevel(std::optional<log::Level> level);

// Shows or sets what the renderer draws instead of the lit scene.
[[command]] void debugView(std::optional<renderer::DebugView> view);

// Shows or hides frames per second and frame time, or toggles them.
[[command]] void perf(std::optional<bool> shown);

// Limits frames per second, 0 for no limit, or shows the limit.
[[command]] void framerate(std::optional<uint32_t> limit);

// Shows or hides the gizmos games and tools draw, or toggles them.
[[command]] void drawGizmos(std::optional<bool> shown);

// Lists the input actions and what they are bound to.
[[command]] void actions();

// Lists the reflected types.
[[command]] void types();

// Lists the entities with their names and components.
[[command]] void entities();

// Destroys an entity and its components.
[[command]] void destroy(ecs::Entity entity);

// Lists the systems of each stage in the order they run.
[[command]] void systems();

// Shows whether a system runs, or turns it on or off.
[[command("system")]] void systemEnabled(const SystemName &name, std::optional<bool> enabled);

// Shows whether changed files are reloaded, or turns it on or off.
[[command]] void hotReload(std::optional<bool> on);

// Reloads every watched file, changed or not.
[[command]] void reload();

// Lists the loaded models, textures and materials by path.
[[command]] void resources();

// Loads a map at the start of the next frame, or shows the loaded one.
[[command]] void map(const std::optional<std::string> &path);

// Saves the world at the start of the next frame, as quick by default.
[[command]] void save(const std::optional<SaveName> &name);

// Replaces the world with a save at the start of the next frame, quick by default.
[[command]] void load(const std::optional<SaveName> &name);

// Records a demo from the start of the next frame until stop.
[[command]] void record(const DemoName &name);

// Plays a demo from the start of the next frame, in time with the clock.
[[command]] void playdemo(const DemoName &name);

// Plays a demo as fast as the game draws, then shows the frames per second.
[[command]] void timedemo(const DemoName &name);

// Ends the recording, writing it, or the demo playing.
[[command]] void stop();

} // namespace strafe::console
