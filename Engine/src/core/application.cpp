#include "application.h"

#include "core/game_data.h"
#include "core/source_folders.h"
#include "strafe/app_data.h"
#include "strafe/console.h"
#include "strafe/core/json.h"
#include "strafe/core/log.h"
#include "strafe/core/utils.h"
#include "strafe/gfx/vk_check.h"
#include "strafe/gizmos.h"
#include "strafe/input.h"
#include "strafe/renderer.h"
#include "strafe/resources.h"
#include "strafe/ui/imgui_impl.h"
#include "strafe/world.h"

#include <cassert>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace strafe {

namespace {

std::filesystem::path dataFolder(const AppConfig &config) {
  const std::string &name = config.app_id.empty() ? config.title : config.app_id;
  char *path = SDL_GetPrefPath(config.organization.c_str(), name.c_str());
  if (path == nullptr) {
    log::error("There's no folder for the app's data, so AppData can't load or save: {}", SDL_GetError());
    return {};
  }
  std::filesystem::path folder = path;
  SDL_free(path);
  return folder;
}

} // namespace

bool Application::initialize(const AppConfig &config) {
  data_folder_ = dataFolder(config);
  start_ticks_ns_ = SDL_GetTicksNS();
  // Before anything loads, so every file comes from the same place.
  if (config.source_folders) {
    useSourceFolders();
  }
  file_watcher_.setEnabled(config.hot_reload);
  console_.initialize(input_);

  if (!registerGenerated()) {
    return false;
  }
  demos_.initialize(config.title, input_, world_);
  setFrameRateLimit(config.frame_rate_limit);

  if (!config.app_id.empty()) {
    SDL_SetHint(SDL_HINT_APP_ID, config.app_id.c_str());
  }
  multi_window_ = config.multi_window;
#ifdef SDL_PLATFORM_LINUX
  // A normal priority hint, so SDL_VIDEO_DRIVER in the environment still wins.
  if (multi_window_) {
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "x11,wayland");
  }
#endif
  if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
    log::error("Failed to initialise SDL Subsystems: {}", SDL_GetError());
    return false;
  }

  window_ =
      SDL_CreateWindow(config.title.c_str(), config.width, config.height, SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE);
  if (!window_) {
    log::error("Failed to create window: {}", SDL_GetError());
    return false;
  }
  SDL_GetWindowSizeInPixels(window_, &width_, &height_);
  // SDL reads the app id for each window it creates, and every window made
  // after the main one is ImGui's, so window manager rules can match those.
  if (multi_window_ && !config.app_id.empty()) {
    SDL_SetHint(SDL_HINT_APP_ID, (config.app_id + "-imgui").c_str());
  }

  // Gamepads are optional, so the game still runs on keyboard and mouse.
  if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
    log::warn("Gamepads unavailable: {}", SDL_GetError());
  }
  input_.initialize(window_);

  if (!initializeVulkan()) {
    log::error("Failed to initialize Vulkan");
    return false;
  }

  ui::initializeImgui(*this);
  renderer_.gizmos().show(config.draw_gizmos);

  bindFacades();
  // Before onInit, so the game can change the engine's actions there.
  Input::bind(input::kToggleConsole, {input::Key::Grave});
  Input::bind(input::kQuickSave, {input::Key::F5});
  Input::bind(input::kQuickLoad, {input::Key::F9});
  app_initialized_ = true;
  if (!app_.onInit()) {
    log::error("The app failed to initialize");
    return false;
  }
  return true;
}

bool Application::registerGenerated() {
  types_.addBuiltins();
  // The engine's first, so a game type that clashes with one is the one reported.
  generated::registerEngineTypes(types_);
  types_.setOrigin(reflect::Origin::Game);
  generated::registerAppTypes(types_);
  if (types_.failed()) {
    log::error("Failed to register reflected types");
    return false;
  }
  log::debug("Registered {} types", types_.types().size());

  console_.commands().setApp(app_);
  generated::registerEngineCommands(console_.commands());
  generated::registerAppCommands(console_.commands());

  generated::registerEngineComponents(components_);
  components_.setOrigin(reflect::Origin::Game);
  generated::registerAppComponents(components_);
  world_.initialize(components_, file_watcher_);

  generated::registerEngineSystems(systems_);
  systems_.setOrigin(reflect::Origin::Game);
  generated::registerAppSystems(systems_);
  if (!systems_.finalize()) {
    log::error("Failed to order the systems");
    return false;
  }
  return true;
}

bool Application::dumpReflection(const std::string &path, const AppConfig &config, std::string_view executable) {
  if (!registerGenerated()) {
    return false;
  }
  const std::filesystem::path folder = std::filesystem::path(path).parent_path();
  std::error_code error;
  if (!folder.empty() && !std::filesystem::create_directories(folder, error) && error) {
    log::error("{}: can't create the folder: {}", folder.string(), error.message());
    return false;
  }
  // argv[0] can be relative to wherever the game was started from, but the
  // executable is always in the base path.
  const std::string executable_path =
      (std::filesystem::path(utils::basePath()) / std::filesystem::path(executable).filename()).string();
  gamedata::GameData data = describeGame(config.title, executable_path, types_, components_, systems_);
  data.data_folder = dataFolder(config).string();
  return json::saveFile(path, data);
}

void Application::bindFacades() {
  Console::manager_ = &console_;
  Engine::application_ = this;
  Gizmos::batches_ = &renderer_.gizmos();
  Input::manager_ = &input_;
  Renderer::renderer_ = &renderer_;
  Resources::manager_ = &resources_;
  World::world_ = &world_;
  AppData::folder_ = &data_folder_;
}

void Application::unbindFacades() {
  Console::manager_ = nullptr;
  Engine::application_ = nullptr;
  Gizmos::batches_ = nullptr;
  Input::manager_ = nullptr;
  Renderer::renderer_ = nullptr;
  Resources::manager_ = nullptr;
  World::world_ = nullptr;
  AppData::folder_ = nullptr;
}

bool Application::initializeVulkan() {
  if (!device_.initialize(window_, swapchain_.format())) {
    log::error("Failed to initialize the GPU device");
    return false;
  }
  if (!swapchain_.initialize(
          device_, VkExtent2D{.width = static_cast<uint32_t>(width_), .height = static_cast<uint32_t>(height_)})) {
    log::error("Failed to create swapchain");
    return false;
  }
  if (!frame_ring_.initialize(device_)) {
    log::error("Failed to initialize frame ring");
    return false;
  }
  if (!renderer_.initialize(device_, swapchain_, frame_ring_, file_watcher_)) {
    log::error("Failed to initialize renderer");
    return false;
  }
  resources_.initialize(renderer_, file_watcher_);
  return true;
}

void Application::run() {
  running_ = true;
  uint64_t last_ticks_ns = SDL_GetTicksNS();
  while (running_) {
    input_.beginFrame();
    SDL_Event event{0};
    while (SDL_PollEvent(&event)) {
      if (event.type == SDL_EVENT_QUIT) {
        running_ = false;
        break;
      }
      // Other windows are ImGui's, so only it sees their events. Closing the
      // main window quits even while they're open, when SDL sends no QUIT.
      SDL_Window *from = SDL_GetWindowFromEvent(&event);
      if (from != nullptr && from != window_) {
        ui::processImguiEvent(event);
        continue;
      }
      if (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
        running_ = false;
        break;
      }
      if (event.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) {
        SDL_GetWindowSizeInPixels(window_, &width_, &height_);
        swapchain_.markForRecreate();
        continue;
      }
      dispatchEvent(event);
    }
    if (!running_) {
      break;
    }
    input_.update();
    if (input_.isEngineActionJustPressed(input::kToggleConsole)) {
      console_.setOpen(!console_.isOpen());
    }
    if (input_.isEngineActionJustPressed(input::kQuickSave)) {
      world_.saveState(std::string(world::kQuickSave));
    }
    if (input_.isEngineActionJustPressed(input::kQuickLoad)) {
      world_.loadState(std::string(world::kQuickSave));
    }
    renderer_.beginFrame(time());
    console_.update();
    // After the console, so a reload command takes effect this frame.
    file_watcher_.poll();
    // Shaders first, since a reloaded material reads its shader's layout.
    renderer_.reloadShaders();
    resources_.reloadDirty();

    const uint64_t now_ns = SDL_GetTicksNS();
    delta_seconds_ = static_cast<float>(now_ns - last_ticks_ns) / 1'000'000'000.0f;
    last_ticks_ns = now_ns;
    perf_overlay_.record(delta_seconds_);
    // Once a frame, or while a demo plays, once for each recorded frame the
    // clock has reached, each after the world's requests as when recorded.
    demos_.beginFrame();
    do {
      const world::World::Requests loaded = world_.loadRequested();
      if (loaded.map_loaded) {
        app_.onMapLoaded();
      }
      // A demo holds input only, so it can't replay a world loaded by command.
      if ((loaded.map_loaded || loaded.save_loaded) && (demos_.recording() || demos_.playing())) {
        log::warn("A {} was loaded, so the demo stops", loaded.save_loaded ? "save" : "map");
        demos_.stop();
      }
      const std::optional<float> update_seconds = demos_.update(delta_seconds_);
      if (!update_seconds) {
        break;
      }
      app_.onUpdate(*update_seconds);
      systems_.run(ecs::Stage::Update, world_.entities(), *update_seconds);
    } while (demos_.playing());

    demos_.beginRender();
    render();
    demos_.endRender();
    limitFrameRate();
  }
}

void Application::setFrameRateLimit(uint32_t frames_per_second) {
  frame_rate_limit_ = frames_per_second;
  next_frame_ns_ = 0;
}

void Application::limitFrameRate() {
  if (frame_rate_limit_ == 0) {
    return;
  }
  const uint64_t period_ns = 1'000'000'000ULL / frame_rate_limit_;
  const uint64_t now_ns = SDL_GetTicksNS();
  // Deadlines a whole period apart keep the average rate when a frame wakes
  // late. One that fell more than a frame behind starts over from now, so a
  // slow frame isn't followed by a burst of fast ones.
  next_frame_ns_ += period_ns;
  if (next_frame_ns_ + period_ns < now_ns) {
    next_frame_ns_ = now_ns;
  }
  if (next_frame_ns_ > now_ns) {
    SDL_DelayPrecise(next_frame_ns_ - now_ns);
  }
}

void Application::dispatchEvent(const SDL_Event &event) {
  // The console's own input field must not swallow the key that closes it. In
  // any other field, that key types as usual.
  if ((console_.isOpen() || !ui::wantsText()) && input_.pressesEngineAction(event)) {
    drop_text_ = true;
    input_.handleEvents(event);
    return;
  }
  if (event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP) {
    drop_text_ = false;
  } else if (event.type == SDL_EVENT_TEXT_INPUT && drop_text_) {
    return;
  }
  if (!ui::processImguiEvent(event)) {
    input_.handleEvents(event);
  }
}

void Application::render() {
  if (swapchain_.requireRecreate() &&
      !swapchain_.recreate(
          VkExtent2D{.width = static_cast<uint32_t>(width_), .height = static_cast<uint32_t>(height_)})) {
    log::error("Cannot recreate swapchain!");
    running_ = false;
    return;
  }

  // Minimized, or the swapchain is out of date until the next resize.
  std::optional<gfx::FrameContext> frame = frame_ring_.beginFrame(swapchain_);
  if (!frame) {
    return;
  }

  ui::beginRenderImgui(input_.isMouseCaptured());

  world_.drawBrushes();
  systems_.run(ecs::Stage::Render, world_.entities(), delta_seconds_);
  app_.onRender();
  perf_overlay_.draw();
  demos_.drawOverlay();
  console_.draw();

  ui::endRenderImgui();

  renderer_.render(*frame);
  frame_ring_.endFrame(*frame, swapchain_);
  // After the main window's frame, on the same queue and thread.
  ui::renderImguiWindows();
}

void Application::shutdown() {
  if (device_.logicalDevice()) {
    VK_CHECK(vkDeviceWaitIdle(device_.logicalDevice()));
  }

  // Before the renderer, so the app can still use its ids.
  if (app_initialized_) {
    app_.onShutdown();
  }
  // While the world and its facades are still there to save from.
  demos_.shutdown();
  // Components hold handles and free their material instances through the
  // facades, so they go first, then the resources, then the renderer.
  world_.shutdown();
  unbindFacades();
  resources_.shutdown();

  ui::shutdownImgui();

  // The renderer defers destruction into the ring, so it shuts down first.
  renderer_.shutdown();
  frame_ring_.shutdown();
  swapchain_.shutdown();
  device_.shutdown();

  input_.shutdown();
  if (window_) {
    SDL_DestroyWindow(window_);
    window_ = nullptr;
  }
  SDL_Quit();
  console_.shutdown();
}

float Application::time() const { return static_cast<float>(SDL_GetTicksNS() - start_ticks_ns_) / 1'000'000'000.0f; }

Application *Engine::application_ = nullptr;

Application &Engine::application() {
  assert(application_ && "Engine is only usable from App::onInit until App::onShutdown returns");
  return *application_;
}

const reflect::TypeRegistry &Engine::types() { return application().types(); }
const ecs::ComponentRegistry &Engine::components() { return application().components(); }
ecs::Schedule &Engine::systems() { return application().systems(); }
bool Engine::perfOverlayShown() { return application().perfOverlay().shown; }
void Engine::showPerfOverlay(bool shown) { application().perfOverlay().shown = shown; }
void Engine::recordDemo(std::string name) { application().demos().record(std::move(name)); }
void Engine::playDemo(std::string name) { application().demos().play(std::move(name), false); }
void Engine::timeDemo(std::string name) { application().demos().play(std::move(name), true); }
void Engine::stopDemo() { application().demos().stop(); }
bool Engine::recordingDemo() { return application().demos().recording(); }
bool Engine::playingDemo() { return application().demos().playing(); }
uint32_t Engine::frameRateLimit() { return application().frameRateLimit(); }
void Engine::setFrameRateLimit(uint32_t frames_per_second) { application().setFrameRateLimit(frames_per_second); }
float Engine::time() { return application().time(); }
void Engine::quit() { application().quit(); }
WatchId Engine::watchFile(const std::filesystem::path &file, FileWatcher::ChangeFn on_change) {
  return application().fileWatcher().watch(file, std::move(on_change));
}
void Engine::unwatchFile(WatchId id) { application().fileWatcher().unwatch(id); }
bool Engine::hotReload() { return application().fileWatcher().enabled(); }
void Engine::setHotReload(bool on) { application().fileWatcher().setEnabled(on); }
size_t Engine::reloadAll() {
  FileWatcher &watcher = application().fileWatcher();
  watcher.changeAll();
  return watcher.count();
}

void Engine::setContentRoot(const std::filesystem::path &folder) {
  utils::setContentRoot(folder.string());
  application().renderer().addShaderDirectory((folder / "shaders").string());
}

int run(int argc, char **argv, App &app, const AppConfig &config) {
  const std::vector<std::string_view> arguments(argv + 1, argv + argc);
  if (!arguments.empty() && arguments[0] == "--dump-reflection") {
    if (arguments.size() != 2) {
      log::error("Usage: --dump-reflection <path>");
      return 1;
    }
    Application application(app);
    return application.dumpReflection(std::string(arguments[1]), config, argv[0]) ? 0 : 1;
  }
  for (const std::string_view argument : arguments) {
    log::warn("Ignoring the unknown argument '{}'", argument);
  }

  Application application(app);
  const bool initialized = application.initialize(config);
  if (initialized) {
    application.run();
  }
  application.shutdown();
  return initialized ? 0 : 1;
}

} // namespace strafe
