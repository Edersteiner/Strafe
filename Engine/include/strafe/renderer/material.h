#pragma once

#include "strafe/core/types/vec2.h"
#include "strafe/core/types/vec3.h"
#include "strafe/core/types/vec4.h"
#include "strafe/gfx/bindless.h"
#include "strafe/gfx/buffer.h"
#include "strafe/gfx/framering.h"
#include "strafe/gfx/pipeline_manager.h"
#include "strafe/renderer/texture.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <variant>
#include <vector>

namespace strafe::gfx {
class Device;
} // namespace strafe::gfx

namespace strafe::renderer {

struct MaterialId {
  uint32_t index = UINT32_MAX;

  bool valid() const { return index != UINT32_MAX; }
  bool operator==(const MaterialId &) const = default;
};

// Value from a shader material struct.
using MaterialParam = std::variant<float, Vec2, Vec3, Vec4, int32_t, uint32_t, TextureId, gfx::Sampler>;

// Every material's parameters, each packed into a block with the layout
// reflected from its shader.
class MaterialTable {
public:
  // Turns a texture into its bindless slot when packing.
  using TextureSlotFn = std::function<uint32_t(TextureId)>;

  MaterialTable() = default;
  ~MaterialTable() = default;

  MaterialTable(const MaterialTable &) = delete;
  MaterialTable &operator=(const MaterialTable &) = delete;

  void initialize(
      gfx::Device &device, gfx::FrameRing &frame_ring, const gfx::PipelineManager &pipelines,
      TextureSlotFn texture_slot);
  // Destruction goes through the frame ring's deletion queue.
  void shutdown();

  // Fields start at their Slang initializer, or zero without one. Textures
  // always start as whatever TextureSlotFn returns for an invalid id.
  MaterialId create(gfx::ShaderId shader);
  // Starts with the parent's values, and follows the parent's changes to any
  // parameter it doesn't set itself.
  MaterialId createInstance(MaterialId parent);
  // The id stays usable until the next releaseDestroyed, so draws already
  // queued this frame still render. Its instances keep their current values.
  void destroy(MaterialId id);
  // Frees what destroy marked. Runs between frames, after the last draw that
  // could use them.
  void releaseDestroyed();

  // Fails when material, parameter name or value is invalid.
  bool set(MaterialId id, std::string_view name, const MaterialParam &value);

  bool valid(MaterialId id) const { return id.index < materials_.size() && materials_[id.index].alive; }
  gfx::ShaderId shader(MaterialId id) const;

  // Brings this frame's buffer up to date.
  bool upload(uint32_t frame_slot);

  // The material's block in this frame's buffer, 0 when its shader has none
  VkDeviceAddress address(MaterialId id, uint32_t frame_slot) const;

private:
  static constexpr uint32_t kMaterialAlignment = 16;
  static constexpr uint32_t kFrames = gfx::FrameRing::kMaxFramesInFlight;

  struct Material {
    gfx::ShaderId shader;
    uint32_t offset = 0;
    // Invalid for a material made from a shader.
    MaterialId parent;
    bool alive = true;
    // Only what was set on this material, not what it inherits. Kept so hot
    // reload can re-pack by name into a changed layout.
    std::unordered_map<std::string, MaterialParam> values;
  };

  struct Block {
    uint32_t offset = 0;
    uint32_t size = 0;
  };

  MaterialId add(Material material);
  // Reuses a freed block of the same size, so instances of one shader recycle
  // each other's space.
  uint32_t allocate(uint32_t size);
  void pack(const Material &material, const gfx::MaterialField &field, const MaterialParam &value);
  // Gives the value to every instance below parent that doesn't set it.
  void packChildren(MaterialId parent, const gfx::MaterialField &field, const MaterialParam &value);

  gfx::Device *device_ = nullptr;
  gfx::FrameRing *frame_ring_ = nullptr;
  const gfx::PipelineManager *pipelines_ = nullptr;
  TextureSlotFn texture_slot_;

  std::vector<Material> materials_;
  std::vector<std::byte> data_;
  std::vector<uint32_t> free_slots_;
  std::vector<Block> free_blocks_;
  std::vector<MaterialId> destroyed_;

  std::array<gfx::Buffer, kFrames> buffers_{};
  std::array<bool, kFrames> dirty_{};
};

} // namespace strafe::renderer
