#include "strafe/components/rendering/directional_light.h"

#include "strafe/renderer.h"

namespace strafe {

void applyLight(const DirectionalLight &light) {
  Renderer::frame().light = {.direction = light.direction, .color = light.color, .ambient = light.ambient};
}

} // namespace strafe
