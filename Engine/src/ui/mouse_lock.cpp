#include "ui/mouse_lock.h"

#include "strafe/core/log.h"
#include "strafe/core/types/vec2.h"
#include "strafe/ui/widgets/scene_view.h"

#include <SDL3/SDL.h>
#include <imgui.h>

#include <cstdint>

namespace strafe::ui {

namespace {

struct MouseLock {
  // In relative mouse mode, or null while unlocked.
  SDL_Window *window = nullptr;
  // Whether lockMouse was called this frame.
  bool requested = false;
  // Motion since this frame began, and over the frame before.
  Vec2 pending;
  Vec2 delta;
};

MouseLock &mouseLock() {
  static MouseLock lock;
  return lock;
}

} // namespace

void lockMouse() {
  MouseLock &lock = mouseLock();
  lock.requested = true;
  // Otherwise the SDL3 backend shows the cursor that relative mode hides.
  ImGui::SetMouseCursor(ImGuiMouseCursor_None);
  if (lock.window != nullptr) {
    return;
  }
  // The SDL3 backend keeps each ImGui viewport's window id here.
  const auto id = static_cast<SDL_WindowID>(reinterpret_cast<intptr_t>(ImGui::GetWindowViewport()->PlatformHandle));
  SDL_Window *window = SDL_GetWindowFromID(id);
  if (window == nullptr || !SDL_SetWindowRelativeMouseMode(window, true)) {
    log::warn("Can't lock the mouse: {}", SDL_GetError());
    return;
  }
  lock.window = window;
  lock.pending = {};
}

Vec2 lockedMouseDelta() { return mouseLock().delta; }

namespace detail {

bool takeLockedMotion(const SDL_Event &event) {
  MouseLock &lock = mouseLock();
  if (lock.window == nullptr || event.type != SDL_EVENT_MOUSE_MOTION) {
    return false;
  }
  lock.pending += Vec2(event.motion.xrel, event.motion.yrel);
  return true;
}

void updateMouseLock() {
  MouseLock &lock = mouseLock();
  lock.delta = lock.pending;
  lock.pending = {};
  if (lock.window != nullptr && !lock.requested) {
    releaseMouseLock();
  }
  lock.requested = false;
}

void releaseMouseLock() {
  MouseLock &lock = mouseLock();
  if (lock.window != nullptr) {
    SDL_SetWindowRelativeMouseMode(lock.window, false);
    lock.window = nullptr;
  }
  lock.delta = {};
}

} // namespace detail

} // namespace strafe::ui
