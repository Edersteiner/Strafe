#pragma once

#include "strafe/core/types/vec3.h"

namespace strafe {

// A rotation. The default is no rotation.
struct Quat {
  float x = 0.0f;
  float y = 0.0f;
  float z = 0.0f;
  float w = 1.0f;

  constexpr Quat() = default;
  constexpr Quat(float x, float y, float z, float w) : x(x), y(y), z(z), w(w) {}

  // Counter-clockwise around the axis when it points towards the viewer.
  // Similair to glm::Rotate.
  static Quat fromAxisAngle(Vec3 axis, float radians);

  // Turns around Z, then X, then Y, so radians reads as (pitch, yaw, roll).
  static Quat fromEuler(Vec3 radians);

  bool operator==(const Quat &) const = default;
};

// Applies b first, then a.
Quat operator*(Quat a, Quat b);
// Rotates v.
Vec3 operator*(Quat q, Vec3 v);

Quat normalize(Quat q);
Quat inverse(Quat q);
// The angles fromEuler takes, with pitch between -pi/2 and pi/2.
Vec3 toEuler(Quat q);
// Takes the shortest path between a and b.
Quat slerp(Quat a, Quat b, float t);
// The rotation that turns -Z towards forward, keeping +Y as close to up as it
// can. Forward and up must not be parallel. A zero forward gives no rotation.
Quat lookRotation(Vec3 forward, Vec3 up);

} // namespace strafe
