#include "spinner.h"

#include "strafe/core/math.h"

using namespace strafe;

void spin(Transform &transform, const Spinner &spinner, float delta_seconds) {
  transform.rotation =
      Quat::fromAxisAngle(Vec3(0.0f, 1.0f, 0.0f), radians(spinner.degrees_per_second) * delta_seconds) *
      transform.rotation;
}
