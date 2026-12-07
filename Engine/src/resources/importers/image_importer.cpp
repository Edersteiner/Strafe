#include "resources/importers/image_importer.h"

#include "strafe/core/log.h"
#include "strafe/core/utils.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <span>
#include <string>
#include <string_view>

#include <stb_image.h>

namespace strafe::resources {

namespace {

constexpr int kChannels = 4;

using Pixels = std::unique_ptr<stbi_uc, decltype(&stbi_image_free)>;

renderer::TextureData textureOf(const Pixels &pixels, int width, int height) {
  renderer::TextureData texture{.width = static_cast<uint32_t>(width), .height = static_cast<uint32_t>(height)};
  texture.rgba.resize(static_cast<std::size_t>(width) * height * kChannels);
  std::memcpy(texture.rgba.data(), pixels.get(), texture.rgba.size());
  return texture;
}

} // namespace

std::optional<renderer::TextureData> importImage(const char *file_path) {
  const std::string path = utils::contentPath(file_path);
  int width = 0;
  int height = 0;
  int file_channels = 0;
  // Freed by stbi_image_free however this function returns.
  const Pixels pixels(stbi_load(path.c_str(), &width, &height, &file_channels, kChannels), &stbi_image_free);
  if (!pixels) {
    log::error("Failed to load texture {}: {}", path, stbi_failure_reason());
    return std::nullopt;
  }
  log::info("Loaded {}: {}x{}, {} channels in file", file_path, width, height, file_channels);
  return textureOf(pixels, width, height);
}

std::optional<renderer::TextureData> importImage(std::span<const std::byte> bytes, std::string_view name) {
  int width = 0;
  int height = 0;
  int file_channels = 0;
  const Pixels pixels(
      stbi_load_from_memory(
          reinterpret_cast<const stbi_uc *>(bytes.data()), static_cast<int>(bytes.size()), &width, &height,
          &file_channels, kChannels),
      &stbi_image_free);
  if (!pixels) {
    log::error("Failed to load texture {}: {}", name, stbi_failure_reason());
    return std::nullopt;
  }
  log::info("Loaded {}: {}x{}, {} channels in file", name, width, height, file_channels);
  return textureOf(pixels, width, height);
}

} // namespace strafe::resources
