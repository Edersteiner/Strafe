#include "ui/orbit_camera.h"

#include "strafe/core/math.h"
#include "strafe/core/types/vec3.h"
#include "strafe/renderer/camera.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>

namespace strafe::editor {

namespace {

constexpr float kFovY = radians(55.0f);
constexpr float kOrbitSpeed = 0.01f; // Radians per pixel.
constexpr float kZoomStep = 0.9f;    // Distance kept per wheel notch.
// Just short of straight up and down, where the view would flip.
constexpr float kMaxPitch = 1.55f;
constexpr float kMinDistance = 0.05f;
constexpr float kMaxDistance = 500.0f;

} // namespace

renderer::Camera OrbitCamera::camera() const {
  const Vec3 offset(
      distance_ * std::cos(pitch_) * std::sin(yaw_), distance_ * std::sin(pitch_),
      distance_ * std::cos(pitch_) * std::cos(yaw_));
  renderer::Camera camera;
  camera.transform.position = target_ + offset;
  camera.lookAt(target_);
  // The far plane follows the distance, so zooming out never clips.
  camera.projection = renderer::Perspective{.fov_y = kFovY, .far_plane = std::max(100.0f, distance_ * 4.0f)};
  return camera;
}

void OrbitCamera::frame(Vec3 center, float radius) {
  target_ = center;
  // Far enough that the sphere fits the view's height, with a little room.
  distance_ = std::clamp((radius / std::sin(kFovY * 0.5f)) * 1.15f, kMinDistance, kMaxDistance);
}

void OrbitCamera::handleInput() {
  const ImGuiIO &io = ImGui::GetIO();
  if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
    yaw_ -= io.MouseDelta.x * kOrbitSpeed;
    pitch_ = std::clamp(pitch_ + (io.MouseDelta.y * kOrbitSpeed), -kMaxPitch, kMaxPitch);
  }
  if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Middle)) {
    const renderer::Camera current = camera();
    const Vec3 right = current.transform.rotation * Vec3(1.0f, 0.0f, 0.0f);
    const Vec3 up = current.transform.rotation * Vec3(0.0f, 1.0f, 0.0f);
    // Pans by about the same amount on screen whatever the distance.
    const float scale = distance_ * 0.002f;
    target_ = target_ - (right * (io.MouseDelta.x * scale)) + (up * (io.MouseDelta.y * scale));
  }
  if (ImGui::IsItemHovered() && io.MouseWheel != 0.0f) {
    distance_ = std::clamp(distance_ * std::pow(kZoomStep, io.MouseWheel), kMinDistance, kMaxDistance);
  }
}

} // namespace strafe::editor
