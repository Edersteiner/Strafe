#pragma once

#include "strafe/renderer/mesh.h"

#include <optional>
#include <string>

namespace strafe::renderer {
class Renderer;
} // namespace strafe::renderer

namespace strafe::resources {

// An OBJ file, or a primitive by its built-in path like "builtin:cube".
std::optional<renderer::MeshId> loadMesh(renderer::Renderer &renderer, const std::string &path);

} // namespace strafe::resources
