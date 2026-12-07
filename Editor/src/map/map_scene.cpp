#include "map/map_scene.h"

#include "core/entity_definitions.h"
#include "core/project.h"

#include "strafe/components/core/name.h"
#include "strafe/components/rendering/mesh_renderer.h"
#include "strafe/ecs/system.h"
#include "strafe/engine.h"
#include "strafe/renderer.h"
#include "strafe/resources.h"

#include <imgui.h>

#include <filesystem>

namespace strafe::editor {

namespace {

// Half the size of the box around an entity without a mesh.
constexpr float kMarkerHalfSize = 0.15f;

} // namespace

void MapScene::rebuild(const MapDocument &document, DefinitionCache &definitions, const Project &project) {
  entities_.clear();
  placements_.clear();
  placements_.reserve(document.entities.size());
  for (const Placement &placement : document.entities) {
    Spawned &spawned = placements_.emplace_back();
    spawned.entity = entities_.create();
    spawned.name = std::filesystem::path(placement.entity).stem().string();
    const json::Value *definition = definitions.find(project, placement.entity);
    const json::Value::Object *components = definition != nullptr ? componentsOf(*definition) : nullptr;
    if (components == nullptr) {
      continue;
    }
    spawned.valid = true;
    for (const json::Value::Member &member : *components) {
      if (!readComponent(entities_, spawned.entity, member.key, member.value, placement.entity)) {
        continue;
      }
      if (const json::Value *changed = placement.overrides.find(member.key)) {
        readComponent(
            entities_, spawned.entity, member.key, exposedOnly(*definition, member.key, *changed), placement.entity);
      }
    }
    if (const Name *name = entities_.tryGet<Name>(spawned.entity); name != nullptr && !name->value.empty()) {
      spawned.name = name->value;
    }
  }
}

void MapScene::draw(const MapDocument &document) {
  const renderer::MeshId cube = Renderer::primitive(renderer::Primitive::Cube);
  for (const world::Brush &brush : document.brushes) {
    const renderer::MaterialId material = Resources::get(brush.material);
    if (material.valid()) {
      Renderer::draw({.mesh = cube, .material = material, .transform = brush.transform().toMatrix()});
    }
  }
  // The engine's render systems, the same ones the game runs.
  Engine::systems().run(ecs::Stage::Render, entities_, ImGui::GetIO().DeltaTime);
}

const std::string &MapScene::name(size_t placement) const {
  static const std::string kNone;
  const Spawned *spawned = find(placement);
  return spawned != nullptr ? spawned->name : kNone;
}

bool MapScene::valid(size_t placement) const {
  const Spawned *spawned = find(placement);
  return spawned != nullptr && spawned->valid;
}

const Transform *MapScene::transform(size_t placement) const {
  const Spawned *spawned = find(placement);
  return spawned != nullptr ? entities_.tryGet<Transform>(spawned->entity) : nullptr;
}

bool MapScene::hasMesh(size_t placement) const {
  const Spawned *spawned = find(placement);
  return spawned != nullptr && entities_.tryGet<MeshRenderer>(spawned->entity) != nullptr;
}

std::optional<OrientedBox> MapScene::bounds(size_t placement) const {
  const Transform *placed = transform(placement);
  if (placed == nullptr) {
    return std::nullopt;
  }
  const auto *mesh_renderer = entities_.tryGet<MeshRenderer>(find(placement)->entity);
  const std::optional<renderer::MeshBounds> mesh =
      mesh_renderer != nullptr ? Renderer::meshBounds(Resources::get(mesh_renderer->mesh)) : std::nullopt;
  if (!mesh) {
    return OrientedBox{
        .transform = {.position = placed->position, .rotation = placed->rotation}, .half_size = Vec3(kMarkerHalfSize)};
  }
  return OrientedBox{
      .transform =
          {.position = placed->position + (placed->rotation * (mesh->center() * placed->scale)),
           .rotation = placed->rotation,
           .scale = placed->scale},
      .half_size = mesh->size() * 0.5f};
}

} // namespace strafe::editor
