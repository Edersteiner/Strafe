#pragma once

#include "strafe/core/types/vec4.h"
#include "strafe/gfx/bindless.h"
#include "strafe/renderer/material.h"
#include "strafe/renderer/texture.h"

#include <optional>
#include <string>
#include <string_view>

namespace strafe::renderer {
class Renderer;
} // namespace strafe::renderer

namespace strafe::resources {

class ResourceManager;

// The parameters of the engine's lit shader, for materials made in code, like
// a model's own.
struct LitMaterial {
  Vec4 tint{1.0f};
  // The default white texture when unset.
  std::optional<renderer::TextureId> albedo;
  gfx::Sampler sampler = gfx::Sampler::LinearRepeat;
};

std::optional<renderer::MaterialId> createLitMaterial(renderer::Renderer &renderer, const LitMaterial &lit);

// "builtin:default", a plain white lit material, or a .material file, {"shader": "lit", "params": {"tint": [1, 0.5,
// 0.5, 1]}}, or an instance of another, {"parent": "base.material", "params": {...}}. Each parameter is read as the
// type the shader gives it, and its textures and parent are loaded through resources.
std::optional<renderer::MaterialId>
loadMaterial(ResourceManager &resources, renderer::Renderer &renderer, const std::string &path);

// A material from the text of a .material file, as loadMaterial reads it. path
// names the text in messages.
std::optional<renderer::MaterialId> createMaterial(
    ResourceManager &resources, renderer::Renderer &renderer, std::string_view text, const std::string &path);

} // namespace strafe::resources
