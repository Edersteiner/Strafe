#pragma once

#include "strafe/renderer/material.h"

#include <optional>
#include <string>

namespace strafe::renderer {
class Renderer;
} // namespace strafe::renderer

namespace strafe::resources {

class ResourceManager;

// A .material file, {"shader": "lit", "params": {"tint": [1, 0.5, 0.5, 1]}}.
// Each parameter is read as the type the shader gives it, and its textures
// are loaded through resources.
std::optional<renderer::MaterialId>
loadMaterial(ResourceManager &resources, renderer::Renderer &renderer, const std::string &path);

} // namespace strafe::resources
