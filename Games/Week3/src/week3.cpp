#include "week3.h"

#include "strafe/core/math.h"
#include "strafe/input.h"
#include "strafe/renderer.h"
#include "strafe/renderer/camera.h"
#include "strafe/resources.h"

#include <cmath>
#include <optional>
#include <string_view>

using namespace strafe;

namespace {

constexpr Vec3 kCameraTarget(0.0f, 0.0f, 2.0f);
constexpr float kNearPlane = 0.1f;
constexpr float kFarPlane = 100.0f;
constexpr float kOrthographicHeight = 6.0f;

void cycleDebugView() {
  using strafe::renderer::DebugView;
  const DebugView current = Renderer::debugView();
  const auto next = static_cast<DebugView>((static_cast<int>(current) + 1) % static_cast<int>(DebugView::Count));
  Renderer::setDebugView(next);
}

void drawObj(std::string_view path, MaterialHandle material_handle, const Transform &transform) {
  const renderer::MeshId mesh = Resources::get(Resources::load<resources::Mesh>(path));
  const renderer::MaterialId material = Resources::get(material_handle);
  if (mesh.valid() && material.valid()) {
    Renderer::draw({.mesh = mesh, .material = material, .transform = transform});
  }
}

} // namespace

bool Week3::onInit() {
  Input::bind("ToggleProjection", {input::Key::P, input::GamepadButton::North});
  Input::bind("CycleDebugView", {input::Key::D, input::GamepadButton::West});

  redead_material_ = Resources::load<resources::Material>("assets/materials/redead.material");
  grave_material_ = Resources::load<resources::Material>("assets/materials/grave.material");
  link_material_ = Resources::load<resources::Material>("assets/materials/link.material");
  poe_material_ = Resources::load<resources::Material>("assets/materials/poe.material");
  poe_collector_material_ = Resources::load<resources::Material>("assets/materials/poe_collector.material");
  suzanne_material_ = Resources::load<resources::Material>("assets/materials/suzanne.material");
  return true;
}

void Week3::onUpdate(float delta_seconds) {
  time_ += delta_seconds;

  if (Input::isActionJustPressed("ToggleProjection")) {
    perspective_ = !perspective_;
  }
  if (Input::isActionJustPressed("CycleDebugView")) {
    cycleDebugView();
  }
}

void Week3::onRender() {
  renderer::FrameDesc &frame = Renderer::frame();
  renderer::Camera &camera = frame.camera;
  camera.transform.position = Vec3(5.0f * std::sin(time_ * 0.25f), 2.5f, 5.0f * std::cos(time_ * 0.25f));
  camera.lookAt(kCameraTarget);
  camera.projection = perspective_
      ? renderer::Projection{renderer::Perspective{
            .fov_y = radians(60.0f), .near_plane = kNearPlane, .far_plane = kFarPlane}}
      : renderer::Projection{
            renderer::Orthographic{.height = kOrthographicHeight, .near_plane = kNearPlane, .far_plane = kFarPlane}};

  const Vec3 light_position(0.0f, 2.5f, 0.0f);
  const Vec3 light_target(5.0f * std::sin(time_ * 2.5f), 0.0f, 5.0f * std::cos(time_ * 2.5f));
  frame.light.direction = normalize(light_target - light_position);

  frame.light.ambient = Vec3(0.1f, 0.01f, 0.01f);
  frame.light.color = Vec3(0.95f, 0.2f, 0.5f);

  drawObj(
      "assets/models/redead.obj", redead_material_,
      {.position = Vec3(-3.0f, -1.0f, 0.0f),
       .rotation = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, radians(45.0f)),
       .scale = Vec3(0.015f)});
  drawObj(
      "assets/models/redead.obj", redead_material_,
      {.position = Vec3(3.0f, -1.0f, 0.0f),
       .rotation = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, radians(-45.0f)),
       .scale = Vec3(0.015f)});

  drawObj("assets/models/HeartPieceGrave.obj", grave_material_, {.position = {0.0f, 0.0f, 10.0f}, .scale = Vec3(5.0f)});

  drawObj(
      "assets/models/link_v2.obj", link_material_,
      {.position = {0.0f, -1.9f, 2.0f},
       .rotation = Quat::fromAxisAngle({0.0f, -1.0f, 0.0f}, radians(45.0f)),
       .scale = Vec3(0.5f)});

  const Vec3 poe_axis(0.1f * std::sin(time_), 1.0f, 0.1f * std::sin(time_ * 4.0f));
  drawObj(
      "assets/models/poe.obj", poe_material_,
      {.position = {5.0f, 0.5f * std::sin(time_ * 2.0f), 5.0f},
       .rotation = Quat::fromAxisAngle(poe_axis, radians(240.0f))});

  drawObj(
      "assets/models/poe_collector_sitting.obj", poe_collector_material_,
      {.position = {0.0f, -1.3f, -1.0f}, .scale = Vec3(0.02f)});

  drawObj(
      "assets/models/suzanne.obj", suzanne_material_,
      {.position = {-3.0f, 2.2f, 20.0f}, .rotation = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, radians(180.0f))});
}
