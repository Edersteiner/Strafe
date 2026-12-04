#pragma once

#include "strafe/core/types/vec3.h"
#include "strafe/renderer/camera.h"

namespace strafe::editor {

// A camera that flies around a viewport with first person controls.
class FlyCamera {
public:
  renderer::Camera camera() const;

  // Turns to look at a sphere around center from where the camera is, and
  // moves until it fits the view.
  void frame(Vec3 center, float radius);

  // For the sceneView just drawn, as the last item.
  void handleInput();
  // Whether the right button is held to look around, so the viewport's keys
  // are the camera's.
  bool flying() const { return flying_; }

private:
  Vec3 forward() const;

  Vec3 position_{0.0f, 6.0f, 12.0f};
  float yaw_ = 0.0f;
  float pitch_ = -0.4f;
  // Units per second.
  float speed_ = 8.0f;
  bool flying_ = false;
};

} // namespace strafe::editor
