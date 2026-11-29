#pragma once

#include "strafe/renderer/texture.h"

#include <optional>

namespace strafe::resources {

// Decodes a PNG, JPEG, TGA or BMP relative to the executable. Every image is
// expanded to RGBA.
std::optional<renderer::TextureData> importImage(const char *file_path);

} // namespace strafe::resources
