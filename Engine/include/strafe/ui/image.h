#pragma once

#include <imgui.h>

#include <string_view>

namespace strafe::ui {

// An image ImGui can draw, with its size in pixels.
struct Image {
  ImTextureID texture = ImTextureID_Invalid;
  ImVec2 size;

  bool valid() const { return texture != ImTextureID_Invalid; }
};

// An image file in the engine's folder, like "images/strafe.png", loaded the
// first time it's asked for and kept until shutdown. Invalid after logging
// when it can't be loaded, and not tried again.
Image engineImage(std::string_view relative_path);

} // namespace strafe::ui
