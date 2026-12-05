#pragma once

#include "map/map_document.h"

#include "strafe/core/types/ray.h"

#include <optional>

namespace strafe::editor {

class MapScene;

// The brush or entity the ray hits first. Entities are hit by the boxes
// around them, so one without a Transform can't be. A box the ray starts in
// is skipped, so the camera can be inside a brush and still pick past it.
std::optional<MapItem> pick(const MapDocument &document, const MapScene &scene, const Ray &ray);

} // namespace strafe::editor
