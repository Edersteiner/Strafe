#pragma once

#include "strafe/gfx/buffer.h"
#include "strafe/gfx/framering.h"
#include "strafe/gizmos.h"
#include "strafe/renderer/camera.h"
#include "strafe/renderer/view.h"

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace strafe::gfx {
class Device;
} // namespace strafe::gfx

namespace strafe::renderer {

// The frame's gizmos, which the Gizmos facade collects with Im3d, ready for
// each view to draw after its scene.
class GizmoBatches {
public:
  enum class Primitive : uint8_t { Triangles, Lines, Points };

  // Vertices of one primitive type, drawn with or without the depth test.
  struct Batch {
    Primitive primitive = Primitive::Triangles;
    bool on_top = false;
    uint32_t first_vertex = 0;
    uint32_t vertex_count = 0;
  };

  bool initialize(gfx::Device &device, gfx::FrameRing &frame_ring);
  // Must run before FrameRing::shutdown, which frees the buffers.
  void shutdown();

  bool shown() const { return shown_; }
  void show(bool shown) { shown_ = shown; }

  // Starts collecting the frame's gizmos. Ends the last frame first when it
  // didn't render, such as while minimized.
  void beginFrame(float time);
  // Ends collecting, and copies the vertices into the frame slot's buffer.
  // Empty while hidden.
  void endFrame(uint32_t frame_slot);

  // The view Im3d sizes shapes for, such as a sphere's detail, next frame.
  // The frame's camera isn't known until the app sets it, so it's always the
  // first view of the frame before.
  void setMainView(const Camera &camera, ViewSize size);

  // Called by every handle, so one that's no longer drawn stops being
  // hovered or held.
  void handleUsed() { handles_used_ = true; }

  // This frame's, replacing any set before.
  void setInfiniteGrid(const InfiniteGrid &grid) { infinite_grid_ = grid; }
  // Whether endFrame wrote an infinite grid's parameters for this frame.
  bool hasInfiniteGrid() const { return has_infinite_grid_; }
  VkDeviceAddress infiniteGridParams(uint32_t frame_slot) const { return buffers_[frame_slot].address; }

  const std::vector<Batch> &batches() const { return batches_; }
  // Where a batch's vertices start in the frame slot's buffer.
  VkDeviceAddress vertices(uint32_t frame_slot, uint32_t first_vertex) const;

private:
  bool reserve(uint32_t frame_slot, VkDeviceSize size);

  gfx::Device *device_ = nullptr;
  gfx::FrameRing *frame_ring_ = nullptr;
  std::array<gfx::Buffer, gfx::FrameRing::kMaxFramesInFlight> buffers_;
  std::vector<Batch> batches_;
  std::optional<InfiniteGrid> infinite_grid_;
  bool has_infinite_grid_ = false;

  bool shown_ = false;
  bool collecting_ = false;
  bool handles_used_ = false;
  float last_time_ = 0.0f;
  Camera main_camera_;
  ViewSize main_size_{.width = 1, .height = 1};
};

} // namespace strafe::renderer
