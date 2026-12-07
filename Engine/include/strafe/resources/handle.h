#pragma once

#include <cstdint>

namespace strafe {

namespace resources {
// What a Handle refers to. Only names, the data lives in the renderer's stores,
// apart from a Model's, which the resource manager keeps.
struct Model;
struct Texture;
struct Material;
} // namespace resources

// Refers to a resource from Resources::load. The default is null. The
// generation tells a handle to a freed slot from one to the slot's new resource.
template <typename Resource> struct Handle {
  uint32_t index = 0;
  uint32_t generation = 0;

  // Not null. Resources::get says whether it is still loaded.
  bool valid() const { return generation != 0; }
  bool operator==(const Handle &) const = default;
};

using ModelHandle = Handle<resources::Model>;
using TextureHandle = Handle<resources::Texture>;
using MaterialHandle = Handle<resources::Material>;

} // namespace strafe
