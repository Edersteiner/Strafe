#include "strafe/ui/imgui_impl.h"

#include "core/application.h"
#include "strafe/renderer/renderer.h"

#include "strafe/core/log.h"
#include "strafe/gfx/command_list.h"
#include "strafe/gfx/framering.h"
#include "strafe/gfx/vk_check.h"
#include "resources/importers/image_importer.h"
#include "strafe/core/utils.h"
#include "strafe/ui/image.h"
#include "strafe/ui/theme.h"
#include "ui/mouse_lock.h"
#include "ui/view_textures.h"

#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_vulkan.h>
#include <stb_image.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <fstream>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace strafe::ui {

namespace {
static void checkVkResult(VkResult err) { VK_CHECK(err); }

// An offscreen view's target, registered with the ImGui backend.
struct ViewTexture {
  VkImageView image_view = VK_NULL_HANDLE;
  VkDescriptorSet set = VK_NULL_HANDLE;
  uint64_t last_used_frame = 0;
};

// A registration a frame in flight may still draw with.
struct RetiredTexture {
  VkDescriptorSet set = VK_NULL_HANDLE;
  uint64_t free_after_frame = 0;
};

// Kept shorter than the renderer keeps an unused view's target, so a
// registration never outlives the image it points at.
constexpr uint64_t kViewTextureKeepFrames = 60;

// A file's small copy for pickers. Tried says it was loaded or failed, so a
// file that can't load isn't tried every frame.
struct Thumbnail {
  Image image;
  VkDescriptorSet set = VK_NULL_HANDLE;
  std::optional<renderer::TextureId> texture;
  uint64_t last_used_frame = 0;
  bool tried = false;
};

// Pixels along a thumbnail's longer side.
constexpr uint32_t kThumbnailSize = 128;
// Decoding a full image takes milliseconds, so a picker full of new files
// fills in over a few frames instead of stalling one.
constexpr int kThumbnailLoadsPerFrame = 4;
constexpr uint64_t kThumbnailKeepFrames = 600;
// Past this many, the least recently drawn one makes room for a new one.
constexpr size_t kMaxThumbnails = 256;

// The font atlas's, and room for the views shown in ImGui: a few a frame, and
// the registrations a resize retired until frames in flight are done with them.
// Then the thumbnails, with as many again for those retired.
constexpr uint32_t kDescriptorPoolSize =
    IMGUI_IMPL_VULKAN_MINIMUM_SAMPLED_IMAGE_POOL_SIZE + 64 + (2 * static_cast<uint32_t>(kMaxThumbnails));

struct ViewTextures {
  renderer::Renderer *renderer = nullptr;
  std::unordered_map<uint32_t, ViewTexture> views;
  std::unordered_map<std::string, Thumbnail> thumbnails;
  std::vector<RetiredTexture> retired;
  uint64_t frame = 0;
  int thumbnail_loads = 0;
};

ViewTextures &viewTextures() {
  static ViewTextures textures;
  return textures;
}

void retire(VkDescriptorSet set) {
  ViewTextures &textures = viewTextures();
  textures.retired.push_back({.set = set, .free_after_frame = textures.frame + gfx::FrameRing::kMaxFramesInFlight});
}

void forgetThumbnail(Thumbnail &thumbnail) {
  if (thumbnail.set != VK_NULL_HANDLE) {
    retire(thumbnail.set);
  }
  if (thumbnail.texture) {
    viewTextures().renderer->destroyTexture(*thumbnail.texture);
  }
}

// Once a frame: frees what no frame in flight can use any more, and retires
// views and thumbnails nothing asked for lately.
void updateViewTextures() {
  ViewTextures &textures = viewTextures();
  ++textures.frame;
  textures.thumbnail_loads = 0;
  std::erase_if(textures.thumbnails, [&](auto &entry) {
    const bool unused = textures.frame - entry.second.last_used_frame > kThumbnailKeepFrames;
    if (unused) {
      forgetThumbnail(entry.second);
    }
    return unused;
  });
  std::erase_if(textures.views, [&](const auto &entry) {
    const bool unused = textures.frame - entry.second.last_used_frame > kViewTextureKeepFrames;
    if (unused) {
      retire(entry.second.set);
    }
    return unused;
  });
  std::erase_if(textures.retired, [&](const RetiredTexture &texture) {
    const bool done = textures.frame > texture.free_after_frame;
    if (done) {
      ImGui_ImplVulkan_RemoveTexture(texture.set);
    }
    return done;
  });
}

// With the GPU idle, before the backend goes. The renderer frees the textures.
void freeViewTextures() {
  ViewTextures &textures = viewTextures();
  for (const auto &[id, texture] : textures.views) {
    ImGui_ImplVulkan_RemoveTexture(texture.set);
  }
  for (const auto &[path, thumbnail] : textures.thumbnails) {
    if (thumbnail.set != VK_NULL_HANDLE) {
      ImGui_ImplVulkan_RemoveTexture(thumbnail.set);
    }
  }
  for (const RetiredTexture &texture : textures.retired) {
    ImGui_ImplVulkan_RemoveTexture(texture.set);
  }
  textures = {};
}

struct EngineImage {
  Image image;
  VkDescriptorSet set = VK_NULL_HANDLE;
};

// Images from the engine's folder by path, failed ones included so they're
// only tried once.
std::unordered_map<std::string, EngineImage> &engineImages() {
  static std::unordered_map<std::string, EngineImage> images;
  return images;
}

std::optional<EngineImage> loadEngineImage(const std::string &relative_path) {
  const std::string path = utils::engineRoot() + relative_path;
  std::ifstream file(path, std::ios::binary);
  if (!file) {
    log::error("Can't read the image {}", path);
    return std::nullopt;
  }
  const std::vector<char> bytes{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
  const std::optional<renderer::TextureData> data =
      resources::importImage(std::as_bytes(std::span(bytes)), relative_path);
  if (!data) {
    return std::nullopt;
  }
  // Linear, so ImGui gets the file's bytes as they are. It draws in the same
  // space as its own colors and the font atlas, which it treats as plain values.
  renderer::Renderer &renderer = *viewTextures().renderer;
  const std::optional<renderer::TextureId> texture = renderer.createTexture(*data, renderer::ColorSpace::Linear);
  if (!texture) {
    return std::nullopt;
  }
  const VkDescriptorSet set =
      ImGui_ImplVulkan_AddTexture(renderer.textureView(*texture), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
  return EngineImage{
      .image =
          {.texture = reinterpret_cast<ImTextureID>(set),
           .size = {static_cast<float>(data->width), static_cast<float>(data->height)}},
      .set = set,
  };
}

// The image averaged down so its longer side is at most kThumbnailSize.
renderer::TextureData shrunk(const stbi_uc *pixels, uint32_t width, uint32_t height) {
  constexpr uint32_t kChannels = 4;
  const uint32_t longer = std::max(width, height);
  const uint32_t out_width = longer > kThumbnailSize ? std::max(1U, width * kThumbnailSize / longer) : width;
  const uint32_t out_height = longer > kThumbnailSize ? std::max(1U, height * kThumbnailSize / longer) : height;
  renderer::TextureData data{.width = out_width, .height = out_height};
  data.rgba.resize(static_cast<size_t>(out_width) * out_height * kChannels);
  for (uint32_t y = 0; y < out_height; ++y) {
    const uint32_t y0 = y * height / out_height;
    const uint32_t y1 = std::max(y0 + 1, (y + 1) * height / out_height);
    for (uint32_t x = 0; x < out_width; ++x) {
      const uint32_t x0 = x * width / out_width;
      const uint32_t x1 = std::max(x0 + 1, (x + 1) * width / out_width);
      std::array<uint32_t, kChannels> sum{};
      for (uint32_t sy = y0; sy < y1; ++sy) {
        for (uint32_t sx = x0; sx < x1; ++sx) {
          const stbi_uc *pixel = pixels + ((static_cast<size_t>(sy) * width + sx) * kChannels);
          for (uint32_t c = 0; c < kChannels; ++c) {
            sum[c] += pixel[c];
          }
        }
      }
      const uint32_t count = (y1 - y0) * (x1 - x0);
      std::byte *out = data.rgba.data() + ((static_cast<size_t>(y) * out_width + x) * kChannels);
      for (uint32_t c = 0; c < kChannels; ++c) {
        out[c] = static_cast<std::byte>(sum[c] / count);
      }
    }
  }
  return data;
}

void loadThumbnail(const std::string &path, Thumbnail &thumbnail) {
  thumbnail.tried = true;
  int width = 0;
  int height = 0;
  int file_channels = 0;
  const std::string file = utils::contentPath(path);
  const std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels(
      stbi_load(file.c_str(), &width, &height, &file_channels, 4), &stbi_image_free);
  if (!pixels) {
    log::error("Can't show {}: {}", path, stbi_failure_reason());
    return;
  }
  const renderer::TextureData data =
      shrunk(pixels.get(), static_cast<uint32_t>(width), static_cast<uint32_t>(height));
  // Linear for the same reason as engine images: ImGui draws the file's bytes.
  renderer::Renderer &renderer = *viewTextures().renderer;
  thumbnail.texture = renderer.createTexture(data, renderer::ColorSpace::Linear);
  if (!thumbnail.texture) {
    return;
  }
  thumbnail.set =
      ImGui_ImplVulkan_AddTexture(renderer.textureView(*thumbnail.texture), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
  thumbnail.image = {
      .texture = reinterpret_cast<ImTextureID>(thumbnail.set),
      .size = {static_cast<float>(data.width), static_cast<float>(data.height)}};
}

// Frees the least recently drawn thumbnail not drawn this frame, if any.
void makeRoomForThumbnail() {
  ViewTextures &textures = viewTextures();
  auto oldest = textures.thumbnails.end();
  for (auto it = textures.thumbnails.begin(); it != textures.thumbnails.end(); ++it) {
    if (it->second.last_used_frame != textures.frame &&
        (oldest == textures.thumbnails.end() || it->second.last_used_frame < oldest->second.last_used_frame)) {
      oldest = it;
    }
  }
  if (oldest != textures.thumbnails.end()) {
    forgetThumbnail(oldest->second);
    textures.thumbnails.erase(oldest);
  }
}

// With the GPU idle, before the backend goes. The renderer frees the textures.
void freeEngineImages() {
  for (const auto &[path, image] : engineImages()) {
    if (image.set != VK_NULL_HANDLE) {
      ImGui_ImplVulkan_RemoveTexture(image.set);
    }
  }
  engineImages().clear();
}

} // namespace

Image engineImage(std::string_view relative_path) {
  std::unordered_map<std::string, EngineImage> &images = engineImages();
  const std::string key(relative_path);
  auto found = images.find(key);
  if (found == images.end()) {
    found = images.emplace(key, loadEngineImage(key).value_or(EngineImage{})).first;
  }
  return found->second.image;
}

Image thumbnail(std::string_view path) {
  ViewTextures &textures = viewTextures();
  const std::string key(path);
  auto found = textures.thumbnails.find(key);
  if (found == textures.thumbnails.end()) {
    if (textures.thumbnail_loads >= kThumbnailLoadsPerFrame) {
      return {};
    }
    if (textures.thumbnails.size() >= kMaxThumbnails) {
      makeRoomForThumbnail();
      if (textures.thumbnails.size() >= kMaxThumbnails) {
        return {};
      }
    }
    ++textures.thumbnail_loads;
    found = textures.thumbnails.emplace(key, Thumbnail{}).first;
    loadThumbnail(key, found->second);
  }
  found->second.last_used_frame = textures.frame;
  return found->second.image;
}

namespace detail {

ImTextureID viewTexture(renderer::ViewId id, renderer::ViewSize size) {
  ViewTextures &textures = viewTextures();
  const VkImageView image_view = textures.renderer->prepareOffscreenView(id, size);
  if (image_view == VK_NULL_HANDLE) {
    return ImTextureID_Invalid;
  }
  ViewTexture &texture = textures.views[id.value];
  texture.last_used_frame = textures.frame;
  // A resize makes a new image while the old one is still alive, so the view
  // handle changes and a frame in flight can keep drawing with the old one.
  if (texture.image_view != image_view) {
    if (texture.set != VK_NULL_HANDLE) {
      retire(texture.set);
    }
    texture.set = ImGui_ImplVulkan_AddTexture(image_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    texture.image_view = image_view;
  }
  return reinterpret_cast<ImTextureID>(texture.set);
}

} // namespace detail

void initializeImgui(Application &app) {
  const renderer::Renderer &renderer = app.renderer();

  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGuiIO &io = ImGui::GetIO();
  io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
  io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
  if (app.multiWindow()) {
    io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;
  }

  float dpi_scale = SDL_GetWindowDisplayScale(&app.window());
  if (dpi_scale <= 0.0f) {
    dpi_scale = 1.0f;
  }
  applyTheme(dpi_scale);
  if (app.multiWindow()) {
    ImGuiStyle &style = ImGui::GetStyle();
    style.WindowRounding = 0.0f;
    style.Colors[ImGuiCol_WindowBg].w = 1.0f;
  }

  const VkFormat color_format = app.swapchain().format();

  ImGui_ImplSDL3_InitForVulkan(&app.window());
  ImGui_ImplVulkan_InitInfo init_info = {
      .ApiVersion = app.device().apiVersion(),
      .Instance = app.device().instance(),
      .PhysicalDevice = app.device().physicalDevice(),
      .Device = app.device().logicalDevice(),
      .QueueFamily = app.device().graphicsQueueFamily(),
      .Queue = app.device().graphicsQueue(),
      .DescriptorPool = nullptr,
      .DescriptorPoolSize = kDescriptorPoolSize,
      .MinImageCount = 2,
      .ImageCount = app.swapchain().imageCount(),
      .PipelineCache = nullptr, // No pipeline cache yet
      .PipelineInfoMain =
          {.MSAASamples = VK_SAMPLE_COUNT_1_BIT,
           .PipelineRenderingCreateInfo =
               {
                   .sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
                   .colorAttachmentCount = 1,
                   .pColorAttachmentFormats = &color_format,
               }},
      .UseDynamicRendering = true,
      .Allocator = nullptr,
      .CheckVkResultFn = checkVkResult};
  ImGui_ImplVulkan_Init(&init_info);
  viewTextures().renderer = &app.renderer();
  if (app.multiWindow() && (io.BackendFlags & ImGuiBackendFlags_PlatformHasViewports) == 0) {
    log::warn(
        "ImGui windows stay inside the main window, since the {} video driver can't place windows",
        SDL_GetCurrentVideoDriver());
  }

  app.renderer().setOverlay([](gfx::CommandList &cmd) {
    if (ImDrawData *draw_data = ImGui::GetDrawData()) {
      ImGui_ImplVulkan_RenderDrawData(draw_data, cmd.handle());
    }
  });
} // namespace strafe::ui

bool processImguiEvent(const SDL_Event &event) {
  if (detail::takeLockedMotion(event)) {
    return true;
  }
  ImGui_ImplSDL3_ProcessEvent(&event);

  // Both flags describe the previous frame, which is how ImGui intends them to be used.
  const ImGuiIO &io = ImGui::GetIO();
  switch (event.type) {
  case SDL_EVENT_MOUSE_MOTION:
  case SDL_EVENT_MOUSE_WHEEL:
  case SDL_EVENT_MOUSE_BUTTON_DOWN:
    return io.WantCaptureMouse;
  case SDL_EVENT_KEY_DOWN:
  case SDL_EVENT_TEXT_INPUT:
    return io.WantCaptureKeyboard;
  default:
    return false;
  }
}

bool wantsText() { return ImGui::GetIO().WantTextInput; }

void beginRenderImgui(bool input_captured) {
  // NoMouseCursorChange stops the SDL3 backend from showing the cursor that
  // relative mouse mode hides.
  constexpr ImGuiConfigFlags kCapturedFlags =
      ImGuiConfigFlags_NoMouse | ImGuiConfigFlags_NoKeyboard | ImGuiConfigFlags_NoMouseCursorChange;
  ImGuiIO &io = ImGui::GetIO();
  if (input_captured) {
    io.ConfigFlags |= kCapturedFlags;
  } else {
    io.ConfigFlags &= ~kCapturedFlags;
  }

  detail::updateMouseLock();
  updateViewTextures();
  ImGui_ImplVulkan_NewFrame();
  ImGui_ImplSDL3_NewFrame();
  ImGui::NewFrame();
}

void endRenderImgui() { ImGui::Render(); }

void renderImguiWindows() {
  if ((ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_ViewportsEnable) != 0) {
    ImGui::UpdatePlatformWindows();
    ImGui::RenderPlatformWindowsDefault();
  }
}

void shutdownImgui() {
  detail::releaseMouseLock();
  freeViewTextures();
  freeEngineImages();
  ImGui_ImplVulkan_Shutdown();
  ImGui_ImplSDL3_Shutdown();
  ImGui::DestroyContext();
}

} // namespace strafe::ui
