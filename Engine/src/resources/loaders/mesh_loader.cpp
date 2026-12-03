#include "resources/loaders/mesh_loader.h"

#include "resources/importers/obj_importer.h"
#include "strafe/core/log.h"
#include "strafe/core/reflect.h"
#include "strafe/core/utils.h"
#include "strafe/renderer/primitives.h"
#include "strafe/renderer/renderer.h"
#include "strafe/resources/resource_manager.h"

#include <cstddef>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace strafe::resources {

static_assert(
    Traits<Mesh>::kBuiltins.size() == static_cast<size_t>(renderer::Primitive::Count),
    "Every primitive has a built-in path");

std::optional<renderer::MeshId> loadMesh(renderer::Renderer &renderer, const std::string &path) {
  if (path.starts_with(kBuiltinPrefix)) {
    std::vector<std::string> names;
    for (size_t i = 0; i < static_cast<size_t>(renderer::Primitive::Count); ++i) {
      const auto primitive = static_cast<renderer::Primitive>(i);
      names.push_back(std::string(kBuiltinPrefix) + utils::toLower(reflect::enumName(primitive).value_or("")));
      if (names.back() == path) {
        const renderer::MeshId mesh = renderer.primitive(primitive);
        return mesh.valid() ? std::optional(mesh) : std::nullopt;
      }
    }
    const std::vector<std::string_view> candidates(names.begin(), names.end());
    const std::optional<std::string_view> closest = utils::closestMatch(path, candidates);
    log::error("There is no built-in mesh '{}'{}", path, closest ? std::format("; did you mean '{}'?", *closest) : "");
    return std::nullopt;
  }
  const std::optional<renderer::MeshData> data = importObj(path.c_str());
  if (!data) {
    return std::nullopt;
  }
  return renderer.createMesh(data->vertices, data->indices);
}

} // namespace strafe::resources
