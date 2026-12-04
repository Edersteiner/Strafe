#include "strafe/renderer/gizmo_batches.h"

#include "renderer/im3d_interop.h"

#include "strafe/core/log.h"
#include "strafe/core/math.h"
#include "strafe/gfx/buffer.h"
#include "strafe/gfx/device.h"
#include "strafe/gfx/framering.h"

#include <im3d.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <optional>
#include <span>
#include <utility>
#include <variant>

namespace strafe::renderer {

namespace {

// Matches GizmoVertex in shaders/gizmos/common.slang.
static_assert(sizeof(Im3d::VertexData) == 20);

constexpr VkDeviceSize kMinBufferSize = VkDeviceSize{64} * 1024;

// Matches GridParams in shaders/gizmos/infinite_grid.slang (scalar layout).
struct InfiniteGridParams {
  Vec4 color;
  Vec4 major_color;
  float height = 0.0f;
  float cell_size = 1.0f;
  float major_every = 10.0f;
  float fade_distance = 0.0f;
  uint32_t axes = 0;
};

static_assert(sizeof(InfiniteGridParams) == 52);

// The buffer starts with the infinite grid's parameters, and the vertices
// follow, 16 byte aligned.
constexpr VkDeviceSize kVerticesOffset = (sizeof(InfiniteGridParams) + 15) / 16 * 16;

GizmoBatches::Primitive primitiveOf(Im3d::DrawPrimitiveType type) {
  switch (type) {
  case Im3d::DrawPrimitive_Lines:
    return GizmoBatches::Primitive::Lines;
  case Im3d::DrawPrimitive_Points:
    return GizmoBatches::Primitive::Points;
  default:
    return GizmoBatches::Primitive::Triangles;
  }
}

} // namespace

bool GizmoBatches::initialize(gfx::Device &device, gfx::FrameRing &frame_ring) {
  device_ = &device;
  frame_ring_ = &frame_ring;
  for (uint32_t slot = 0; slot < buffers_.size(); ++slot) {
    if (!reserve(slot, kMinBufferSize)) {
      return false;
    }
  }
  return true;
}

void GizmoBatches::shutdown() {
  if (collecting_) {
    Im3d::EndFrame();
    collecting_ = false;
  }
  for (gfx::Buffer &buffer : buffers_) {
    if (buffer.handle != VK_NULL_HANDLE) {
      frame_ring_->deferDestroy([device = device_, buffer] { gfx::destroyBuffer(*device, buffer); });
    }
    buffer = {};
  }
}

void GizmoBatches::beginFrame(float time) {
  if (collecting_) {
    Im3d::EndFrame();
  }

  Im3d::AppData &app = Im3d::GetAppData();
  app.m_deltaTime = std::max(time - last_time_, 0.0f);
  last_time_ = time;
  app.m_viewportSize = {static_cast<float>(main_size_.width), static_cast<float>(main_size_.height)};
  app.m_viewOrigin = toIm3d(main_camera_.transform.position);
  app.m_viewDirection = toIm3d(main_camera_.transform.rotation * Vec3(0.0f, 0.0f, -1.0f));
  app.m_worldUp = {0.0f, 1.0f, 0.0f};
  if (const auto *perspective = std::get_if<Perspective>(&main_camera_.projection)) {
    app.m_projOrtho = false;
    app.m_projScaleY = std::tan(perspective->fov_y * 0.5f) * 2.0f;
  } else {
    app.m_projOrtho = true;
    app.m_projScaleY = std::get<Orthographic>(main_camera_.projection).height;
  }
  Im3d::NewFrame();
  collecting_ = true;
}

void GizmoBatches::endFrame(uint32_t frame_slot) {
  batches_.clear();
  has_infinite_grid_ = false;
  const std::optional<InfiniteGrid> infinite_grid = std::exchange(infinite_grid_, std::nullopt);
  if (!collecting_) {
    return;
  }
  Im3d::EndFrame();
  collecting_ = false;
  if (!shown_) {
    return;
  }

  const std::span<const Im3d::DrawList> lists(Im3d::GetDrawLists(), Im3d::GetDrawListCount());
  uint32_t vertex_count = 0;
  for (const Im3d::DrawList &list : lists) {
    vertex_count += list.m_vertexCount;
  }
  // Before anything is written, since a bigger buffer starts empty.
  if (!reserve(frame_slot, kVerticesOffset + (VkDeviceSize{vertex_count} * sizeof(Im3d::VertexData)))) {
    return;
  }

  if (infinite_grid && infinite_grid->cell_size > 0.0f) {
    const InfiniteGridParams params{
        .color = infinite_grid->color,
        .major_color = infinite_grid->major_color,
        .height = infinite_grid->height,
        .cell_size = infinite_grid->cell_size,
        .major_every = static_cast<float>(std::max(infinite_grid->major_every, 1)),
        .fade_distance = infinite_grid->fade_distance,
        .axes = infinite_grid->axes ? 1U : 0U};
    has_infinite_grid_ = gfx::writeBuffer(*device_, buffers_[frame_slot], std::as_bytes(std::span(&params, 1)));
  }

  uint32_t first_vertex = 0;
  for (const Im3d::DrawList &list : lists) {
    if (list.m_vertexCount == 0) {
      continue;
    }
    const std::span<const Im3d::VertexData> vertices(list.m_vertexData, list.m_vertexCount);
    gfx::writeBuffer(
        *device_, buffers_[frame_slot], std::as_bytes(vertices),
        kVerticesOffset + (VkDeviceSize{first_vertex} * sizeof(Im3d::VertexData)));
    batches_.push_back(
        {.primitive = primitiveOf(list.m_primType),
         .on_top = list.m_layerId == onTopLayer(),
         .first_vertex = first_vertex,
         .vertex_count = list.m_vertexCount});
    first_vertex += list.m_vertexCount;
  }
  // The depth tested gizmos first, so the ones on top cover them.
  std::ranges::stable_partition(batches_, [](const Batch &batch) { return !batch.on_top; });
}

VkDeviceAddress GizmoBatches::vertices(uint32_t frame_slot, uint32_t first_vertex) const {
  return buffers_[frame_slot].address + kVerticesOffset + (VkDeviceSize{first_vertex} * sizeof(Im3d::VertexData));
}

void GizmoBatches::setMainView(const Camera &camera, ViewSize size) {
  main_camera_ = camera;
  main_size_ = size;
}

bool GizmoBatches::reserve(uint32_t frame_slot, VkDeviceSize size) {
  gfx::Buffer &buffer = buffers_[frame_slot];
  if (buffer.handle != VK_NULL_HANDLE && buffer.size >= size) {
    return true;
  }
  // The GPU finished this slot's last frame, so its buffer can go now.
  if (buffer.handle != VK_NULL_HANDLE) {
    gfx::destroyBuffer(*device_, buffer);
    buffer = {};
  }
  const std::optional<gfx::Buffer> created =
      gfx::createBuffer(*device_, std::max(std::bit_ceil(size), kMinBufferSize), 0);
  if (!created) {
    log::error("Can't create a buffer for {} bytes of gizmos", size);
    return false;
  }
  buffer = *created;
  return true;
}

} // namespace strafe::renderer
