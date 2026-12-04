#pragma once

#include "strafe/core/types/vec2.h"
#include "strafe/renderer/view.h"

#include <imgui.h>

namespace strafe::ui {

// The scene drawn inside the UI, like an editor viewport. The camera renders
// offscreen at the widget's size in pixels, and every draw of the frame shows
// in it. Underneath is an InvisibleButton for every mouse button, so
// ImGui::IsItemHovered, IsItemActive and mouse drags work on it, for camera
// controls. It adds view to this frame's views, so each view.id is drawn once
// a frame, at most four views a frame.
void sceneView(const char *id, const renderer::ViewDesc &view, ImVec2 size);

// Hides the cursor and holds it in place, for a drag in a scene view.
void lockMouse();
// Pixels the locked mouse moved last frame, +y down. Zero while unlocked.
Vec2 lockedMouseDelta();

} // namespace strafe::ui
