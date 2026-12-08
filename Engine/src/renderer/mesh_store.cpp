#include "strafe/renderer/mesh_store.h"

#include <algorithm>

#include "strafe/core/log.h"
#include "strafe/gfx/buffer.h"
#include "strafe/gfx/framering.h"
#include "strafe/gfx/uploader.h"

#include <cstddef>
#include <optional>
#include <span>

namespace strafe::renderer {

void MeshStore::initialize(gfx::Device &device, gfx::FrameRing &frame_ring, gfx::Uploader &uploader) {
  device_ = &device;
  frame_ring_ = &frame_ring;
  uploader_ = &uploader;
}

void MeshStore::shutdown() {
  for (const Mesh &mesh : meshes_) {
    if (mesh.vertex_buffer.handle) {
      deferDestroy(mesh);
    }
  }
  meshes_.clear();
  primitives_ = {};
}

std::optional<MeshId> MeshStore::create(std::span<const Vertex> vertices, std::span<const uint32_t> indices) {
  if (vertices.empty() || indices.empty()) {
    log::error("A mesh needs at least one vertex and one index");
    return std::nullopt;
  }
  // Vertex pulling reads through a raw address without bounds checking, so an
  // out of range index would read past the end of the vertex buffer.
  for (const uint32_t index : indices) {
    if (index >= vertices.size()) {
      log::error("Mesh index {} is out of range for {} vertices", index, vertices.size());
      return std::nullopt;
    }
  }

  const std::span<const std::byte> vertex_bytes = std::as_bytes(vertices);
  const std::span<const std::byte> index_bytes = std::as_bytes(indices);

  // Both live in device local memory and are filled once through the
  // uploader. The vertex buffer is only read through its device address, which
  // createBuffer always adds.
  const std::optional<gfx::Buffer> vertex_buffer = gfx::createBuffer(
      *device_, vertex_bytes.size(), VK_BUFFER_USAGE_TRANSFER_DST_BIT, gfx::BufferMemory::DeviceLocal);
  const std::optional<gfx::Buffer> index_buffer = gfx::createBuffer(
      *device_, index_bytes.size(), VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
      gfx::BufferMemory::DeviceLocal);

  MeshBounds bounds{.min = vertices.front().position, .max = vertices.front().position};
  for (const Vertex &vertex : vertices) {
    bounds.min = {
        std::min(bounds.min.x, vertex.position.x), std::min(bounds.min.y, vertex.position.y),
        std::min(bounds.min.z, vertex.position.z)};
    bounds.max = {
        std::max(bounds.max.x, vertex.position.x), std::max(bounds.max.y, vertex.position.y),
        std::max(bounds.max.z, vertex.position.z)};
  }
  Mesh mesh{.index_count = static_cast<uint32_t>(indices.size()), .bounds = bounds};
  if (vertex_buffer) {
    mesh.vertex_buffer = *vertex_buffer;
  }
  if (index_buffer) {
    mesh.index_buffer = *index_buffer;
  }

  if (!vertex_buffer || !index_buffer || !uploader_->uploadBuffer(mesh.vertex_buffer, vertex_bytes) ||
      !uploader_->uploadBuffer(mesh.index_buffer, index_bytes)) {
    log::error("Failed to create mesh buffers");
    deferDestroy(mesh);
    return std::nullopt;
  }

  meshes_.push_back(mesh);
  return MeshId{.index = static_cast<uint32_t>(meshes_.size() - 1)};
}

void MeshStore::destroy(MeshId id) {
  if (!valid(id)) {
    return;
  }
  for (const std::optional<MeshId> &primitive : primitives_) {
    if (primitive && primitive->index == id.index) {
      log::error("A primitive mesh can't be destroyed");
      return;
    }
  }
  deferDestroy(meshes_[id.index]);
  meshes_[id.index] = {};
}

MeshId MeshStore::primitive(Primitive primitive) {
  std::optional<MeshId> &mesh = primitives_.at(static_cast<size_t>(primitive));
  if (!mesh) {
    const MeshData data = primitiveMeshData(primitive);
    mesh = create(data.vertices, data.indices).value_or(MeshId{});
  }
  return *mesh;
}

void MeshStore::deferDestroy(const Mesh &mesh) {
  frame_ring_->deferDestroy([device = device_, mesh] {
    gfx::destroyBuffer(*device, mesh.vertex_buffer);
    gfx::destroyBuffer(*device, mesh.index_buffer);
  });
}

} // namespace strafe::renderer
