#pragma once

#include "strafe/core/types/vec3.h"

namespace strafe {

// Light from one direction, like the sun, and the ambient light everywhere.
struct [[component]] DirectionalLight {
  Vec3 direction{-0.4f, -1.0f, -0.6f};
  Vec3 color{1.0f};
  Vec3 ambient{0.12f, 0.13f, 0.16f};
};

// Lights the frame with the DirectionalLight. App::onRender can still change it.
[[system(stage = "render")]] void applyLight(const DirectionalLight &light);

} // namespace strafe

#include "strafe/components/rendering/directional_light.gen.h"
