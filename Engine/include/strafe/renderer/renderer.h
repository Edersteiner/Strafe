#pragma once

#include "strafe/gfx/bindless.h"
#include "strafe/gfx/buffer.h"
#include "strafe/gfx/framering.h"
#include "strafe/gfx/image.h"
#include "strafe/gfx/pipeline_manager.h"
#include "strafe/gfx/uploader.h"
#include "strafe/renderer.h"
#include "strafe/renderer/frame_desc.h"
#include "strafe/renderer/gizmo_batches.h"
#include "strafe/renderer/material.h"
#include "strafe/renderer/mesh.h"
#include "strafe/renderer/mesh_store.h"
#include "strafe/renderer/primitives.h"
#include "strafe/renderer/texture.h"
#include "strafe/renderer/texture_table.h"
#include "strafe/renderer/view_target.h"

#include <volk.h>
#include <vk_mem_alloc.h>

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace strafe::gfx {
class CommandList;
class Device;
class Swapchain;
} // namespace strafe::gfx

namespace strafe::renderer {

class Renderer {
public:
  Renderer() = default;
  ~Renderer() = default;

  Renderer(const Renderer &) = delete;
  Renderer &operator=(const Renderer &) = delete;

  bool initialize(gfx::Device &device, gfx::Swapchain &swapchain, gfx::FrameRing &frame_ring, FileWatcher &watcher);

  // Must run after vkDeviceWaitIdle and before FrameRing::shutdown, which
  // flushes the destruction deferred here.
  void shutdown();

  // Uploads the mesh once. The returned id stays valid until destroyMesh or
  // shutdown.
  std::optional<MeshId> createMesh(std::span<const Vertex> vertices, std::span<const uint32_t> indices) {
    return meshes_.create(vertices, indices);
  }
  // Frees it once no frame in flight draws with it. Draws of it are skipped.
  void destroyMesh(MeshId mesh) { meshes_.destroy(mesh); }
  MeshId primitive(Primitive primitive) { return meshes_.primitive(primitive); }
  // Nothing for an invalid mesh.
  std::optional<MeshBounds> meshBounds(MeshId mesh) const {
    return meshes_.valid(mesh) ? std::optional(meshes_.get(mesh).bounds) : std::nullopt;
  }

  // Uploads the texture once with a full mip chain. The returned id stays
  // valid until destroyTexture or shutdown.
  std::optional<TextureId> createTexture(const TextureData &data, ColorSpace color_space);
  // Frees it once no frame in flight samples it. Materials still naming it
  // sample the default texture.
  void destroyTexture(TextureId texture);

  // 1x1 white, so an untextured draw keeps its plain color.
  TextureId defaultTexture() const { return textures_.defaultTexture(); }

  // Shows source's image under target's id, for every material sampling it,
  // and frees the old image once no frame uses it. source becomes invalid.
  bool replaceTexture(TextureId target, TextureId source);
  // For handing the texture to ImGui. Null for an invalid id.
  VkImageView textureView(TextureId texture) const {
    return textures_.valid(texture) ? textures_.image(texture).view : VK_NULL_HANDLE;
  }

  // Compiles shaders/<name>.slang and builds its pipeline.
  std::optional<gfx::ShaderId> loadShader(std::string_view name);
  // Compiles the shaders whose files changed again, and rebuilds their
  // materials for the new layout. Runs between frames.
  void reloadShaders();
  const gfx::ShaderReflection &shaderReflection(gfx::ShaderId shader) const { return pipelines_.reflection(shader); }
  // Searched first to last for shaders/<name>.slang.
  const std::vector<std::string> &shaderDirectories() const { return pipelines_.shaderDirectories(); }

  std::optional<MaterialId> createMaterial(gfx::ShaderId shader);
  // Starts with the parent's values, and follows the parent's changes to any
  // parameter it doesn't set itself.
  std::optional<MaterialId> createMaterialInstance(MaterialId parent);
  // Frees it at the next beginFrame, so draws already queued still render.
  void destroyMaterial(MaterialId material);
  // Shows source's shader and values under target's id, and its instances
  // follow. source becomes invalid.
  bool replaceMaterial(MaterialId target, MaterialId source) { return materials_.replace(target, source); }
  gfx::ShaderId materialShader(MaterialId material) const { return materials_.shader(material); }

  // Sets one material field by name.
  bool setParam(MaterialId material, std::string_view name, const MaterialParam &value);

  // Clears the frame for the app to fill, keeping the lists' allocations.
  void beginFrame(float time);
  FrameDesc &frame() { return frame_; }

  // Renders every view of the frame into its own target, then composites
  // them into their regions of the swapchain image.
  void render(const gfx::FrameContext &ctx);

  // What the Gizmos facade draws into.
  GizmoBatches &gizmos() { return gizmos_; }

  void setDebugView(DebugView view) { debug_view_ = view; }
  DebugView debugView() const { return debug_view_; }

  using OverlayFn = std::function<void(gfx::CommandList &cmd)>;
  void setOverlay(OverlayFn overlay) { overlay_ = std::move(overlay); }

  // Creates or resizes the target of a view this frame renders offscreen,
  // before the frame does, so the UI can show its image the same frame. The
  // image view reads the sRGB bytes unconverted, see kViewRawFormat. It's null
  // when the target can't be created, and changes whenever the size does.
  VkImageView prepareOffscreenView(ViewId id, ViewSize size);

  // Searched before the directories the renderer started with. Shaders
  // already loaded keep the files they came from.
  void addShaderDirectory(std::string directory);

private:
  static constexpr uint32_t kMaxViews = 4;
  // A view missing from FrameDesc keeps its target this many frames, so
  // toggling splitscreen doesn't recreate images.
  static constexpr uint64_t kViewKeepFrames = 120;

  struct View {
    ViewId id;
    ViewTarget target;
    // Each view needs its own, because the source texture is a parameter.
    MaterialId composite_material;
    uint64_t last_used_frame = 0;
  };

  // A view of this frame, matched to its state.
  struct FrameView {
    const ViewDesc *desc = nullptr;
    // Into views_, stable for the frame because eviction runs first.
    uint32_t view_index = 0;
    // The region in swapchain pixels. Unused for an offscreen view.
    VkRect2D rect{};
    bool offscreen = false;
    VkDeviceAddress frame_data = 0;
  };

  // Finds or creates the view and sizes its target, returning its index in
  // views_. Must run before the material upload, since a new image sets the
  // composite source again.
  std::optional<uint32_t> prepareView(ViewId id, VkExtent2D target_extent);
  void evictUnusedViews();
  void destroyView(View &view);
  void sortDraws(const FrameDesc &desc);
  bool createFrameBuffers();
  bool createPipelines(FileWatcher &watcher);

  // render() records every barrier, the passes only record their draws.
  void recordScene(gfx::CommandList &cmd, const gfx::FrameContext &ctx, const FrameDesc &desc, const FrameView &view);
  void recordComposite(gfx::CommandList &cmd, const gfx::FrameContext &ctx, std::span<const FrameView> views);
  // Into the view's scene pass, after its draws.
  void recordGizmos(gfx::CommandList &cmd, const gfx::FrameContext &ctx, const FrameView &view);
  // Binds the bindless set with the frame's first pipeline, whichever pass
  // that is in.
  void bindShader(gfx::CommandList &cmd, gfx::ShaderId shader);

  gfx::Device *device_ = nullptr;
  gfx::Swapchain *swapchain_ = nullptr;
  gfx::FrameRing *frame_ring_ = nullptr;

  gfx::Uploader uploader_;
  gfx::BindlessSet bindless_;

  FrameDesc frame_;
  TextureTable textures_;
  std::vector<View> views_;
  // Composite materials of evicted views, reused by new ones.
  std::vector<MaterialId> free_composite_materials_;
  // Counts render() calls, for evicting unused views.
  uint64_t frame_count_ = 0;

  // kMaxViews FrameData blocks for each frame in flight, indexed by
  // FrameContext::frame_slot.
  std::array<gfx::Buffer, gfx::FrameRing::kMaxFramesInFlight> frame_buffers_;

  gfx::PipelineManager pipelines_;
  MaterialTable materials_;
  // Indices into FrameDesc::draws in submission order.
  std::vector<uint32_t> draw_order_;

  MeshStore meshes_;

  gfx::ShaderId composite_shader_;
  // Reset by render(), set by bindShader.
  bool bindless_bound_ = false;

  DebugView debug_view_ = DebugView::None;
  gfx::ShaderId wireframe_shader_;
  gfx::ShaderId normals_shader_;
  gfx::ShaderId drawid_shader_;

  GizmoBatches gizmos_;
  // By GizmoBatches::Primitive.
  std::array<gfx::ShaderId, 3> gizmo_shaders_;
  gfx::ShaderId infinite_grid_shader_;

  OverlayFn overlay_;
};

} // namespace strafe::renderer
