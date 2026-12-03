#pragma once

#include "strafe/core/types/vec3.h"
#include "strafe/renderer/camera.h"

namespace strafe::editor {

// A camera that turns around a point, for looking at something in a viewport.
// Left drag orbits, middle drag pans and the wheel zooms.
class OrbitCamera {
public:
  renderer::Camera camera() const;

  // Moves to fit a sphere around center, from the angle it's at.
  void frame(Vec3 center, float radius);

  void handleInput();

private:
  float yaw_ = 0.6f;
  float pitch_ = 0.35f;
  float distance_ = 3.0f;
  Vec3 target_{0.0f, 0.5f, 0.0f};
};

} // namespace strafe::editor
