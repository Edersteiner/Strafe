#include "strafe/ui/widgets/scene_view.h"

#include "strafe/renderer.h"
#include "strafe/renderer/frame_desc.h"
#include "strafe/renderer/view.h"
#include "ui/view_textures.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace strafe::ui {

void sceneView(const char *id, const renderer::ViewDesc &view, ImVec2 size) {
  size = {std::max(size.x, 1.0f), std::max(size.y, 1.0f)};
  // The window's own scale, since a window dragged out of the main one can be
  // on another display.
  const ImVec2 scale = ImGui::GetWindowViewport()->FramebufferScale;
  const renderer::ViewSize pixels{
      .width = static_cast<uint32_t>(std::round(size.x * scale.x)),
      .height = static_cast<uint32_t>(std::round(size.y * scale.y))};

  renderer::ViewDesc offscreen = view;
  offscreen.offscreen = pixels;
  Renderer::frame().views.push_back(offscreen);
  const ImTextureID texture = detail::viewTexture(view.id, pixels);

  const ImVec2 min = ImGui::GetCursorScreenPos();
  constexpr ImGuiButtonFlags kButtons =
      ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle;
  ImGui::InvisibleButton(id, size, kButtons);
  if (texture != ImTextureID_Invalid) {
    ImGui::GetWindowDrawList()->AddImage(texture, min, {min.x + size.x, min.y + size.y});
  }
}

} // namespace strafe::ui
