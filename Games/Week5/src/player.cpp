#include "player.h"

#include "strafe/input.h"
#include "strafe/renderer.h"
#include "strafe/renderer/camera.h"

#include <algorithm>
#include <cmath>
#include <numbers>

using namespace strafe;

namespace {

constexpr Vec3 kWorldUp(0.0f, 1.0f, 0.0f);
constexpr float kMaxPitch = radians(89.0f);

} // namespace

void aimFromTransform(Player &player, const Transform &transform) {
  const Vec3 forward = transform.rotation * Vec3(0.0f, 0.0f, -1.0f);
  player.yaw = std::atan2(-forward.x, -forward.z);
  player.pitch = std::asin(std::clamp(forward.y, -1.0f, 1.0f));
}

void movePlayer(Transform &transform, Player &player, float delta_seconds) {
  const Vec2 stick = Input::getVector("LookRight", "LookLeft", "LookUp", "LookDown");
  player.yaw -= stick.x * player.stick_turn_speed * delta_seconds;
  player.pitch += stick.y * player.stick_turn_speed * delta_seconds;
  if (Input::isRelativeMouseMode()) {
    const Vec2 mouse = Input::mouseDelta();
    player.yaw -= mouse.x * player.mouse_sensitivity;
    player.pitch -= mouse.y * player.mouse_sensitivity;
  }
  player.pitch = std::clamp(player.pitch, -kMaxPitch, kMaxPitch);
  player.yaw = std::remainder(player.yaw, 2.0f * std::numbers::pi_v<float>);
  transform.rotation =
      Quat::fromAxisAngle(kWorldUp, player.yaw) * Quat::fromAxisAngle(Vec3(1.0f, 0.0f, 0.0f), player.pitch);

  const Vec3 forward = transform.rotation * Vec3(0.0f, 0.0f, -1.0f);
  const Vec3 right = transform.rotation * Vec3(1.0f, 0.0f, 0.0f);
  const Vec2 move = Input::getVector("MoveRight", "MoveLeft", "MoveForward", "MoveBack");
  const float rise = Input::getActionAxisValue("MoveUp") - Input::getActionAxisValue("MoveDown");
  const float speed = player.speed * (Input::isActionPressed("Boost") ? player.boost_multiplier : 1.0f);
  transform.position += (forward * move.y + right * move.x + kWorldUp * rise) * speed * delta_seconds;
}

void playerView(const Transform &transform, const Player & /*player*/) {
  Renderer::frame().camera = {
      .transform = {.position = transform.position, .rotation = transform.rotation},
      .projection = renderer::Perspective{.fov_y = radians(75.0f)}};
}
