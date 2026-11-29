#pragma once

#include "strafe/core/types/transform.h"

// Turns the entity around the world's up axis.
struct [[component]] Spinner {
  float degrees_per_second = 90.0f;
};

[[system]] void spin(strafe::Transform &transform, const Spinner &spinner, float delta_seconds);

#include "spinner.gen.h"
