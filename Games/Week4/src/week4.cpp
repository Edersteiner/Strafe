#include "week4.h"

#include "strafe/core/log.h"
#include "strafe/core/math.h"
#include "strafe/ecs/components.h"
#include "strafe/ecs/registry.h"
#include "strafe/engine.h"
#include "strafe/input.h"
#include "strafe/renderer.h"
#include "strafe/renderer/camera.h"
#include "strafe/resources.h"
#include "strafe/world.h"

#include <array>
#include <cstdint>
#include <optional>

using namespace strafe;

namespace {

constexpr std::array<const char *, 3> kMapPaths{
    "assets/maps/courtyard.map",
    "assets/maps/corridors.map",
    "assets/maps/shaft.map",
};

constexpr const char *kPlayerModel = "assets/models/suzanne.obj";
constexpr std::array<const char *, 2> kPlayerMaterials{
    "assets/materials/player_1.material",
    "assets/materials/player_2.material",
};

constexpr float kMarkerSize = 0.3f;
constexpr float kMarkerBackOffset = 0.35f;

renderer::Camera cameraFor(const FlyCamera &fly_camera) {
  return {
      .transform = {.position = fly_camera.position, .rotation = fly_camera.rotation()},
      .projection = renderer::Perspective{.fov_y = radians(60.0f), .far_plane = 100.0f}};
}

} // namespace

bool Week4::onInit() {
  FlyCamera::bindActions();

  Input::bind("Quit", {input::Key::Escape});
  Input::bind("CaptureMouse", {input::MouseButton::Left});
  Input::bind("ToggleSplitscreen", {input::Key::Tab, input::GamepadButton::Back});
  Input::bind("NextMap", {input::Key::Right, input::GamepadButton::DpadRight});
  Input::bind("PreviousMap", {input::Key::Left, input::GamepadButton::DpadLeft});
  Input::bind("ReloadMap", {input::Key::R});

  for (size_t i = 0; i < player_materials_.size(); ++i) {
    player_materials_[i] = Resources::load<resources::Material>(kPlayerMaterials[i]);
    if (!player_materials_[i].valid()) {
      return false;
    }
  }
  player_mesh_ = Resources::load<resources::Mesh>(kPlayerModel);

  loadMap(0);
  setMouseCaptured(true);
  return true;
}

void Week4::onUpdate(float delta_seconds) {
  if (Input::isActionJustPressed("Quit")) {
    if (mouse_captured_) {
      setMouseCaptured(false);
    } else {
      Engine::quit();
    }
  } else if (!mouse_captured_ && Input::isActionJustPressed("CaptureMouse")) {
    setMouseCaptured(true);
  }

  // Keyboard and mouse stay with player 0, the first gamepad moves to player 1.
  if (Input::isActionJustPressed("ToggleSplitscreen")) {
    Input::setPlayerCount(Input::playerCount() == 1 ? kPlayerCount : 1);
  }

  if (Input::isActionJustPressed("NextMap")) {
    loadMap((map_index_ + 1) % kMapPaths.size());
  } else if (Input::isActionJustPressed("PreviousMap")) {
    loadMap((map_index_ + kMapPaths.size() - 1) % kMapPaths.size());
  } else if (Input::isActionJustPressed("ReloadMap")) {
    loadMap(map_index_);
  }

  for (uint8_t player = 0; player < Input::playerCount(); ++player) {
    cameras_[player].update(player, delta_seconds, mouse_captured_ && player == 0);
  }

  ecs::Registry &registry = World::entities();
  if (const Transform *goal = registry.tryGet<Transform>(registry.find("Goal"))) {
    // The goal's sphere has a diameter of its scale.
    const float radius = 0.5f * goal->scale.x;
    for (uint8_t player = 0; player < Input::playerCount(); ++player) {
      if (length(cameras_[player].position - goal->position) <= radius) {
        log::info("Player {} reached the goal of '{}'", player + 1, World::mapName());
        loadMap((map_index_ + 1) % kMapPaths.size());
        break;
      }
    }
  }
}

void Week4::onMapLoaded() {
  map_index_ = requested_map_index_;

  ecs::Registry &registry = World::entities();
  const std::vector<ecs::Entity> starts = registry.findAll("PlayerStart");
  if (starts.empty()) {
    log::warn("Map '{}' has no PlayerStart, starting at the origin", World::mapName());
  }
  for (size_t i = 0; i < cameras_.size(); ++i) {
    FlyCamera &camera = cameras_[i];
    const Transform *found = starts.empty() ? nullptr : registry.tryGet<Transform>(starts[i % starts.size()]);
    const Transform start = found ? *found : Transform{};
    camera.position = start.position;
    camera.lookAt(start.position + start.rotation * Vec3(0.0f, 0.0f, -1.0f));
  }
}

void Week4::loadMap(size_t index) {
  requested_map_index_ = index;
  World::load(kMapPaths[index]);
}

void Week4::setMouseCaptured(bool captured) {
  Input::setRelativeMouseMode(captured);
  mouse_captured_ = captured;
}

void Week4::onRender() {
  renderer::FrameDesc &frame = Renderer::frame();
  const uint8_t player_count = Input::playerCount();
  if (player_count == 1) {
    frame.camera = cameraFor(cameras_[0]);
  } else {
    frame.views.push_back({.id = {0}, .camera = cameraFor(cameras_[0]), .region = renderer::ScreenRegion::left()});
    frame.views.push_back({.id = {1}, .camera = cameraFor(cameras_[1]), .region = renderer::ScreenRegion::right()});
  }

  const renderer::MeshId player_mesh = Resources::get(player_mesh_);
  for (uint8_t player = 0; player < player_count && player_mesh.valid(); ++player) {
    const FlyCamera &camera = cameras_[player];
    const Quat rotation = camera.rotation();
    const Quat facing = Quat::fromAxisAngle(Vec3(0.0f, 1.0f, 0.0f), kPi);
    Renderer::draw(
        {.mesh = player_mesh,
         .material = Resources::get(player_materials_[player]),
         .transform = {
             .position = camera.position + rotation * Vec3(0.0f, 0.0f, kMarkerBackOffset),
             .rotation = rotation * facing,
             .scale = Vec3(kMarkerSize)}});
  }
}

void Week4::switchMap(size_t index) { loadMap(index < kMapPaths.size() ? index : (map_index_ + 1) % kMapPaths.size()); }
