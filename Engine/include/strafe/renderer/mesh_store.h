#pragma once

#include "strafe/renderer/mesh.h"
#include "strafe/renderer/primitives.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace strafe::gfx {
class Device;
class FrameRing;
class Uploader;
} // namespace strafe::gfx

namespace strafe::renderer {

// Every mesh's GPU buffers.
class MeshStore {
public:
  MeshStore() = default;
  ~MeshStore() = default;

  MeshStore(const MeshStore &) = delete;
  MeshStore &operator=(const MeshStore &) = delete;

  void initialize(gfx::Device &device, gfx::FrameRing &frame_ring, gfx::Uploader &uploader);
  // Destruction goes through the frame ring's deletion queue.
  void shutdown();

  // Uploads the mesh once. The returned id stays valid until destroy or
  // shutdown. Ids are never reused, so a destroyed one stays invalid.
  std::optional<MeshId> create(std::span<const Vertex> vertices, std::span<const uint32_t> indices);
  // Frees the buffers once no frame in flight draws with them. Primitives
  // are shared, so they can't be destroyed.
  void destroy(MeshId id);
  // Created on first use. Invalid if that failed.
  MeshId primitive(Primitive primitive);

  bool valid(MeshId id) const { return id.index < meshes_.size() && meshes_[id.index].vertex_buffer.handle; }
  const Mesh &get(MeshId id) const { return meshes_[id.index]; }

private:
  void deferDestroy(const Mesh &mesh);

  gfx::Device *device_ = nullptr;
  gfx::FrameRing *frame_ring_ = nullptr;
  gfx::Uploader *uploader_ = nullptr;

  std::vector<Mesh> meshes_;
  std::array<std::optional<MeshId>, static_cast<size_t>(Primitive::Count)> primitives_;
};

} // namespace strafe::renderer
