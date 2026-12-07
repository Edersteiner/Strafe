#pragma once

#include "strafe/renderer/texture.h"

#include <cstddef>
#include <optional>
#include <span>
#include <string_view>

namespace strafe::resources {

// Decodes a PNG, JPEG, TGA or BMP relative to the executable. Every image is
// expanded to RGBA.
std::optional<renderer::TextureData> importImage(const char *file_path);
// Decodes an image file's bytes, such as one inside a .glb. name says which
// image in messages.
std::optional<renderer::TextureData> importImage(std::span<const std::byte> bytes, std::string_view name);

} // namespace strafe::resources
