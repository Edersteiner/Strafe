#pragma once

#include "strafe/resources/model.h"

#include <optional>
#include <string>

namespace strafe::renderer {
class Renderer;
} // namespace strafe::renderer

namespace strafe::resources {

class ResourceManager;

// A .glb or .gltf file, whose materials become lit materials, or a primitive
// by its built-in path like "builtin:cube". A mesh without a
// material of its own gets "builtin:default".
std::optional<Model> loadModel(ResourceManager &resources, renderer::Renderer &renderer, const std::string &path);

// Gives target source's meshes, and frees what target made for itself. Its
// materials keep their ids, taking source's values by index, so instances
// made from them keep following them.
void replaceModel(renderer::Renderer &renderer, Model &target, Model source);

} // namespace strafe::resources
