#pragma once

#include "strafe/renderer/mesh.h"

#include <optional>

namespace strafe::resources {

// Reads an OBJ file relative to the executable into vertices and indices.
std::optional<renderer::MeshData> importObj(const char *file_path);

} // namespace strafe::resources
