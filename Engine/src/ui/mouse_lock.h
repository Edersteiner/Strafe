#pragma once

union SDL_Event;

// The other half of ui::lockMouse, for the ImGui integration.
namespace strafe::ui::detail {

// True for mouse motion while the mouse is locked, which goes to
// lockedMouseDelta instead of ImGui.
bool takeLockedMotion(const SDL_Event &event);
// At the start of each UI frame, before ImGui's.
void updateMouseLock();
// Leaves relative mouse mode, before the windows go away.
void releaseMouseLock();

} // namespace strafe::ui::detail
