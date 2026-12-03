#include "resources/loaders/texture_loader.h"

#include "resources/importers/image_importer.h"
#include "strafe/core/log.h"
#include "strafe/renderer/renderer.h"
#include "strafe/resources/resource_manager.h"

#include <optional>
#include <string_view>

namespace strafe::resources {

namespace {
constexpr std::string_view kWhiteTexture = Traits<Texture>::kBuiltins[0];
} // namespace

std::optional<renderer::TextureId> loadTexture(renderer::Renderer &renderer, const TextureKey &key) {
  if (key.path == kWhiteTexture) {
    return renderer.defaultTexture();
  }
  if (key.path.starts_with(kBuiltinPrefix)) {
    log::error("There is no built-in texture '{}'; the only one is '{}'", key.path, kWhiteTexture);
    return std::nullopt;
  }
  const std::optional<renderer::TextureData> data = importImage(key.path.c_str());
  if (!data) {
    return std::nullopt;
  }
  return renderer.createTexture(*data, key.color_space);
}

} // namespace strafe::resources
