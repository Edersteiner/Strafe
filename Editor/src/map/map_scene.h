#pragma once

#include "map/map_document.h"

#include "strafe/core/types/transform.h"
#include "strafe/core/types/vec3.h"
#include "strafe/ecs/registry.h"
#include "strafe/world/brush_meshes.h"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace strafe::editor {

class DefinitionCache;
struct Project;

// A box turned and moved by a transform, like a mesh's bounds on an entity.
struct OrientedBox {
  Transform transform;
  Vec3 half_size;
};

// What a map looks like in the editor: its entities spawned from their
// definitions and overrides, and its brushes. Only the engine's components
// show, since the game isn't linked.
class MapScene {
public:
  // Spawns every placement again, after the document or a definition changed.
  void rebuild(const MapDocument &document, DefinitionCache &definitions, const Project &project);

  // Draws the brushes and entities into this frame's views. Builds meshes
  // again for the brushes that changed since the last draw.
  void draw(const MapDocument &document);

  // Each takes a placement's index in the document. One the scene doesn't
  // have yet, added since it was spawned, reads as empty.

  // The placement's display name: its Name, or else its definition's file name.
  const std::string &name(size_t placement) const;
  // Whether the placement's definition can be read.
  bool valid(size_t placement) const;
  // The placement's Transform, when its definition has one.
  const Transform *transform(size_t placement) const;
  bool hasMesh(size_t placement) const;
  // Around the placement's mesh, or a small box at its origin when it has
  // none. Empty without a Transform, since then it has no place in the map.
  std::optional<OrientedBox> bounds(size_t placement) const;

private:
  struct Spawned {
    ecs::Entity entity;
    std::string name;
    bool valid = false;
  };

  const Spawned *find(size_t placement) const {
    return placement < placements_.size() ? &placements_[placement] : nullptr;
  }

  // A brush as it was last drawn, with its meshes.
  struct BuiltBrush {
    world::Brush brush;
    world::BrushMeshes meshes;
  };

  ecs::Registry entities_;
  // One per brush, in the document's order.
  std::vector<BuiltBrush> brushes_;
  // One per placement, in the document's order.
  std::vector<Spawned> placements_;
};

} // namespace strafe::editor
