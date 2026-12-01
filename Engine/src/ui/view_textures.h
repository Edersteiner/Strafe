#pragma once

#include "strafe/renderer/view.h"

#include <imgui.h>

namespace strafe::ui::detail {

// The ImGui texture of an offscreen view's target, created or resized to size
// right away, so the frame that asks shows it. Invalid when there's no target.
// The view must be in this frame's views, which render before ImGui draws.
ImTextureID viewTexture(renderer::ViewId id, renderer::ViewSize size);

} // namespace strafe::ui::detail
