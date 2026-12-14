#pragma once

#include "strafe/gfx/pipeline_manager.h"
#include "strafe/renderer/frame_desc.h"
#include "strafe/renderer/material.h"
#include "strafe/renderer/mesh.h"
#include "strafe/renderer/primitives.h"
#include "strafe/renderer/texture.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace strafe {
class Application;
} // namespace strafe

namespace strafe::renderer {

class Renderer;

enum class [[reflect]] DebugView : std::int8_t { None, Wireframe, Normals, DrawId, Count [[skip]] };

} // namespace strafe::renderer

namespace strafe {

// Loads what the game draws and collects the frame's draws. Usable from
// App::onInit until App::onShutdown returns.
class Renderer {
public:
  Renderer() = delete;

  // Uploads the mesh once. The returned id stays valid until destroyMesh or
  // shutdown.
  static std::optional<renderer::MeshId>
  createMesh(std::span<const renderer::Vertex> vertices, std::span<const uint32_t> indices);
  // Frees it once no frame in flight draws it. Primitives can't be destroyed.
  static void destroyMesh(renderer::MeshId mesh);
  static renderer::MeshId primitive(renderer::Primitive primitive);
  // The box around the mesh's vertices. Nothing for an invalid mesh.
  static std::optional<renderer::MeshBounds> meshBounds(renderer::MeshId mesh);

  // Uploads the texture once with a full mip chain. The returned id stays
  // valid until shutdown.
  static std::optional<renderer::TextureId>
  createTexture(const renderer::TextureData &data, renderer::ColorSpace color_space);
  // 1x1 white, so an untextured draw keeps its plain color.
  static renderer::TextureId defaultTexture();

  // Compiles shaders/<name>.slang and builds its pipeline.
  static std::optional<gfx::ShaderId> loadShader(std::string_view name);
  static const gfx::ShaderReflection &shaderReflection(gfx::ShaderId shader);
  // The folders loadShader looks in, first to last.
  static const std::vector<std::string> &shaderDirectories();
  static std::optional<renderer::MaterialId> createMaterial(gfx::ShaderId shader);
  // Starts with the parent's values, and follows the parent's changes to any
  // parameter it doesn't set itself. MaterialInstance owns one for you.
  static std::optional<renderer::MaterialId> createMaterialInstance(renderer::MaterialId parent);
  // Frees it at the start of the next frame, so draws already queued still
  // render.
  static void destroyMaterial(renderer::MaterialId material);
  // Sets one material field by name.
  static bool setParam(renderer::MaterialId material, std::string_view name, const renderer::MaterialParam &value);
  // Shows source's shader and values under target's id, and target's
  // instances follow. source becomes invalid. Fails when source is an
  // instance of target, destroying source.
  static bool replaceMaterial(renderer::MaterialId target, renderer::MaterialId source);

  // The frame being built, for its camera, views and light. Starts each frame
  // default constructed with no draws, before App::onUpdate.
  static renderer::FrameDesc &frame();
  static void draw(const renderer::DrawItem &item);

  static void setDebugView(renderer::DebugView view);
  static renderer::DebugView debugView();

private:
  friend class Application;

  static renderer::Renderer &instance();

  // Set by Application while the app runs.
  static renderer::Renderer *renderer_;
};

} // namespace strafe

#include "strafe/renderer.gen.h"
