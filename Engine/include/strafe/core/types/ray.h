#pragma once

#include "strafe/core/types/vec3.h"

namespace strafe {

// A half line from origin, for picking what's under the cursor.
struct Ray {
  Vec3 origin;
  // Normalized.
  Vec3 direction{0.0f, 0.0f, -1.0f};

  Vec3 at(float distance) const { return origin + (direction * distance); }
};

} // namespace strafe
