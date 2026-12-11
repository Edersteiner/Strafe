#pragma once

#include "strafe/core/json.h"
#include "strafe/renderer/texture.h"
#include "strafe/resources/handle.h"
#include "strafe/resources/resource_manager.h"

#include <optional>
#include <string>
#include <string_view>

namespace strafe {

class Application;

// Loads models, textures and materials by path, once each. Usable from
// App::onInit until App::onShutdown returns, like Engine and Renderer.
//
//   const ModelHandle model = Resources::load<resources::Model>("assets/models/suzanne.glb");
class Resources {
public:
  Resources() = delete;

  // The same path gives the same handle. Null after logging why when loading
  // fails. See ResourceManager for the built-in paths.
  template <resources::Kind Resource> static Handle<Resource> load(std::string_view path) {
    return manager().load<Resource>(path);
  }
  static TextureHandle loadTexture(std::string_view path, renderer::ColorSpace color_space) {
    return manager().loadTexture(path, color_space);
  }
  // A material from the text of a .material file, as its file would load, for
  // a preview of unsaved changes. The caller destroys it with
  // Renderer::destroyMaterial. path names the text in messages.
  static std::optional<renderer::MaterialId> createMaterial(std::string_view text, const std::string &path) {
    return manager().createMaterial(text, path);
  }

  // What the renderer draws with. Invalid for a null handle.
  template <resources::Kind Resource> static resources::Traits<Resource>::Id get(Handle<Resource> handle) {
    return manager().get(handle);
  }
  template <resources::Kind Resource> static std::string_view path(Handle<Resource> handle) {
    return manager().path(handle);
  }

  // Every path loaded so far, including the ones that failed.
  template <resources::Kind Resource> static const resources::ResourceManager::Table<Resource> &table() {
    return manager().table<Resource>();
  }

  // A null handle is written without the manager, so default values can be
  // written before the engine starts.
  template <resources::Kind Resource> static void write(json::Writer out, Handle<Resource> handle) {
    if (!handle.valid()) {
      out.null();
      return;
    }
    manager().write(out, handle);
  }
  template <resources::Kind Resource> static bool read(json::Reader in, Handle<Resource> &handle) {
    return manager().read(in, handle);
  }

private:
  friend class Application;

  static resources::ResourceManager &manager();

  // Set by Application while the app runs.
  static resources::ResourceManager *manager_;
};

} // namespace strafe

namespace strafe::json {

// A handle is written as its path, and reading one loads the path.
template <resources::Kind Resource> struct Serializer<Handle<Resource>> {
  static void write(Writer out, const Handle<Resource> &handle) { Resources::write(out, handle); }
  static bool read(Reader in, Handle<Resource> &handle) { return Resources::read(in, handle); }
};

} // namespace strafe::json

namespace strafe::reflect {

template <resources::Kind Resource> struct HandleTraits<Handle<Resource>> {
  static constexpr std::string_view resource = resources::Traits<Resource>::kName;
};

} // namespace strafe::reflect
