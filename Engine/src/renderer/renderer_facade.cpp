#include "strafe/renderer.h"

#include "strafe/renderer/renderer.h"

#include <cassert>

namespace strafe {

renderer::Renderer *Renderer::renderer_ = nullptr;

renderer::Renderer &Renderer::instance() {
  assert(renderer_ && "Renderer is only usable from App::onInit until App::onShutdown returns");
  return *renderer_;
}

std::optional<renderer::MeshId>
Renderer::createMesh(std::span<const renderer::Vertex> vertices, std::span<const uint32_t> indices) {
  return instance().createMesh(vertices, indices);
}

void Renderer::destroyMesh(renderer::MeshId mesh) { instance().destroyMesh(mesh); }

renderer::MeshId Renderer::primitive(renderer::Primitive primitive) { return instance().primitive(primitive); }

std::optional<renderer::MeshBounds> Renderer::meshBounds(renderer::MeshId mesh) { return instance().meshBounds(mesh); }

std::optional<renderer::TextureId>
Renderer::createTexture(const renderer::TextureData &data, renderer::ColorSpace color_space) {
  return instance().createTexture(data, color_space);
}

renderer::TextureId Renderer::defaultTexture() { return instance().defaultTexture(); }

std::optional<gfx::ShaderId> Renderer::loadShader(std::string_view name) { return instance().loadShader(name); }

const gfx::ShaderReflection &Renderer::shaderReflection(gfx::ShaderId shader) {
  return instance().shaderReflection(shader);
}

const std::vector<std::string> &Renderer::shaderDirectories() { return instance().shaderDirectories(); }

std::optional<renderer::MaterialId> Renderer::createMaterial(gfx::ShaderId shader) {
  return instance().createMaterial(shader);
}

std::optional<renderer::MaterialId> Renderer::createMaterialInstance(renderer::MaterialId parent) {
  return instance().createMaterialInstance(parent);
}

void Renderer::destroyMaterial(renderer::MaterialId material) { instance().destroyMaterial(material); }

bool Renderer::setParam(renderer::MaterialId material, std::string_view name, const renderer::MaterialParam &value) {
  return instance().setParam(material, name, value);
}

bool Renderer::replaceMaterial(renderer::MaterialId target, renderer::MaterialId source) {
  return instance().replaceMaterial(target, source);
}

renderer::FrameDesc &Renderer::frame() { return instance().frame(); }

void Renderer::draw(const renderer::DrawItem &item) { instance().frame().draws.push_back(item); }

void Renderer::setDebugView(renderer::DebugView view) { instance().setDebugView(view); }

renderer::DebugView Renderer::debugView() { return instance().debugView(); }

} // namespace strafe
