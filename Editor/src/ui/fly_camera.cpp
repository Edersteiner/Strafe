#include "ui/fly_camera.h"

#include "strafe/core/math.h"
#include "strafe/core/types/quat.h"
#include "strafe/core/types/vec2.h"
#include "strafe/core/types/vec3.h"
#include "strafe/renderer/camera.h"
#include "strafe/ui/widgets/scene_view.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>

namespace strafe::editor {

namespace {

constexpr float kFovY = radians(70.0f);
constexpr float kLookSpeed = 0.004f;
constexpr float kMaxPitch = 1.55f;
constexpr float kFastFactor = 4.0f;
constexpr float kSpeedStep = 0.8f;
constexpr float kMinSpeed = 0.5f;
constexpr float kMaxSpeed = 200.0f;
constexpr float kWheelSeconds = 0.15f;
constexpr float kFarPlane = 2000.0f;

} // namespace

renderer::Camera FlyCamera::camera() const {
  renderer::Camera camera;
  camera.transform.position = position_;
  camera.transform.rotation = Quat::fromEuler({pitch_, yaw_, 0.0f});
  camera.projection = renderer::Perspective{.fov_y = kFovY, .far_plane = kFarPlane};
  return camera;
}

Vec3 FlyCamera::forward() const { return Quat::fromEuler({pitch_, yaw_, 0.0f}) * Vec3(0.0f, 0.0f, -1.0f); }

void FlyCamera::frame(Vec3 center, float radius) {
  const Vec3 to_center = center - position_;
  if (length(to_center) > 0.0f) {
    const Vec3 direction = normalize(to_center);
    yaw_ = std::atan2(-direction.x, -direction.z);
    pitch_ = std::clamp(std::asin(direction.y), -kMaxPitch, kMaxPitch);
  }
  // Far enough that the sphere fits the view's height, with a little room.
  const float distance = std::max((radius / std::sin(kFovY * 0.5f)) * 1.15f, 0.5f);
  position_ = center - (forward() * distance);
}

void FlyCamera::handleInput() {
  const ImGuiIO &io = ImGui::GetIO();
  flying_ = ImGui::IsItemActive() && ImGui::IsMouseDown(ImGuiMouseButton_Right);
  if (!flying_) {
    if (ImGui::IsItemHovered() && io.MouseWheel != 0.0f) {
      position_ += forward() * (io.MouseWheel * speed_ * kWheelSeconds);
    }
    return;
  }

  // The first frame's motion reaches ImGui, and the rest the lock's.
  ui::lockMouse();
  const Vec2 look = Vec2(io.MouseDelta.x, io.MouseDelta.y) + ui::lockedMouseDelta();
  yaw_ -= look.x * kLookSpeed;
  pitch_ = std::clamp(pitch_ - (look.y * kLookSpeed), -kMaxPitch, kMaxPitch);
  if (io.MouseWheel != 0.0f) {
    speed_ = std::clamp(speed_ * std::pow(kSpeedStep, -io.MouseWheel), kMinSpeed, kMaxSpeed);
  }

  const Quat rotation = Quat::fromEuler({pitch_, yaw_, 0.0f});
  const Vec3 right = rotation * Vec3(1.0f, 0.0f, 0.0f);
  Vec3 move;
  const auto axis = [](ImGuiKey positive, ImGuiKey negative) {
    return (ImGui::IsKeyDown(positive) ? 1.0f : 0.0f) - (ImGui::IsKeyDown(negative) ? 1.0f : 0.0f);
  };
  move += forward() * axis(ImGuiKey_W, ImGuiKey_S);
  move += right * axis(ImGuiKey_D, ImGuiKey_A);
  move += Vec3(0.0f, 1.0f, 0.0f) * axis(ImGuiKey_E, ImGuiKey_Q);
  const float speed = speed_ * (io.KeyShift ? kFastFactor : 1.0f);
  position_ += normalize(move) * (speed * io.DeltaTime);
}

} // namespace strafe::editor
