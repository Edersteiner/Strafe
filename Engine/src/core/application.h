#pragma once

#include "console/console_manager.h"
#include "demo/demos.h"
#include "input/input_manager.h"
#include "strafe/app.h"
#include "strafe/core/file_watcher.h"
#include "strafe/core/type_registry.h"
#include "strafe/ecs/component_registry.h"
#include "strafe/ecs/system.h"
#include "strafe/engine.h"
#include "strafe/gfx/device.h"
#include "strafe/gfx/framering.h"
#include "strafe/gfx/swapchain.h"
#include "strafe/renderer/renderer.h"
#include "strafe/resources/resource_manager.h"
#include "strafe/world/world.h"
#include "ui/perf_overlay.h"

#include <SDL3/SDL.h>

#include <cstdint>
#include <filesystem>
#include <string>

namespace strafe {

// The engine's main loop and everything it owns: the window, the GPU and the
// renderer. Private to the engine; apps see it through run() and the
// Console, Engine, Input, Renderer, Resources and World facades.
class Application {
public:
  explicit Application(App &app) : app_(app) {}

  Application(const Application &) = delete;
  Application &operator=(const Application &) = delete;

  bool initialize(const AppConfig &config);
  void run();
  void shutdown();
  // Registers the generated code and writes it out, without a window or GPU.
  // executable is the running program's, as main's argv[0] names it.
  bool dumpReflection(const std::string &path, const AppConfig &config, std::string_view executable);

  SDL_Window &window() { return *window_; }
  bool multiWindow() const { return multi_window_; }
  gfx::Device &device() { return device_; }
  gfx::Swapchain &swapchain() { return swapchain_; }

  renderer::Renderer &renderer() { return renderer_; }

  // Behind Engine.
  const reflect::TypeRegistry &types() const { return types_; }
  const ecs::ComponentRegistry &components() const { return components_; }
  ecs::Schedule &systems() { return systems_; }
  float time() const;
  void quit() { running_ = false; }
  ui::PerfOverlay &perfOverlay() { return perf_overlay_; }
  demo::Demos &demos() { return demos_; }
  uint32_t frameRateLimit() const { return frame_rate_limit_; }
  void setFrameRateLimit(uint32_t frames_per_second);
  FileWatcher &fileWatcher() { return file_watcher_; }

private:
  bool registerGenerated();
  // Points the facades at this application's subsystems, or at nothing.
  void bindFacades();
  void unbindFacades();
  bool initializeVulkan();
  // Gives the event to the console, the UI or the game.
  void dispatchEvent(const SDL_Event &event);
  void render();
  // Waits out what's left of the frame under the frame rate limit.
  void limitFrameRate();

  App &app_;
  // onShutdown only runs for an app whose onInit was called.
  bool app_initialized_ = false;
  bool running_ = false;
  uint64_t start_ticks_ns_ = 0;

  reflect::TypeRegistry types_;
  ecs::ComponentRegistry components_;
  world::World world_;
  ecs::Schedule systems_;
  // The latest frame's, for the render stage's systems.
  float delta_seconds_ = 0.0f;
  console::ConsoleManager console_;
  FileWatcher file_watcher_;
  ui::PerfOverlay perf_overlay_;
  demo::Demos demos_;
  // Frames per second at most, or 0 for no limit.
  uint32_t frame_rate_limit_ = 0;
  // When the next frame may start, on SDL's clock.
  uint64_t next_frame_ns_ = 0;
  // Text from a key that triggered an engine action is dropped so the key
  // that closes the console doesn't type into it.
  bool drop_text_ = false;

  // AppData's, from AppConfig.
  std::filesystem::path data_folder_;

  SDL_Window *window_ = nullptr;
  bool multi_window_ = false;
  int width_ = 0, height_ = 0;

  gfx::Device device_;
  gfx::Swapchain swapchain_;
  gfx::FrameRing frame_ring_;

  input::InputManager input_;
  renderer::Renderer renderer_;
  resources::ResourceManager resources_;
};

} // namespace strafe
