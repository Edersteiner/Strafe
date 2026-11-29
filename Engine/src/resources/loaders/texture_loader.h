#pragma once

#include "strafe/renderer/texture.h"

#include <optional>

namespace strafe::renderer {
class Renderer;
} // namespace strafe::renderer

namespace strafe::resources {

struct TextureKey;

// An image file in the key's color space, or "builtin:white".
std::optional<renderer::TextureId> loadTexture(renderer::Renderer &renderer, const TextureKey &key);

} // namespace strafe::resources
