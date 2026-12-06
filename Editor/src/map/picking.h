#pragma once

#include "map/map_document.h"

#include "strafe/core/types/ray.h"
#include "strafe/core/types/vec3.h"

#include <optional>

namespace strafe::editor {

class MapScene;

// The brush or entity the ray hits first. Entities are hit by the boxes
// around them, so one without a Transform can't be. A box the ray starts in
// is skipped, so the camera can be inside a brush and still pick past it.
std::optional<MapItem> pick(const MapDocument &document, const MapScene &scene, const Ray &ray);

// A point on a surface, and the way the surface faces there.
struct SurfaceHit {
  Vec3 point;
  // Along one of the world's axes.
  Vec3 normal;
};

// Where the ray first meets a brush, or the grid's plane at height 0.
std::optional<SurfaceHit> hitSurface(const MapDocument &document, const Ray &ray);

} // namespace strafe::editor
