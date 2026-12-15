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

// A small copy of an image file by content path, like
// "engine:textures/prototype/dark/grid.png", for pickers. A few load each
// frame, so it's invalid until its turn comes, and after logging when the
// file can't be loaded. One not drawn for a while is freed.
Image thumbnail(std::string_view path);

} // namespace strafe::ui
