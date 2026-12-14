#pragma once

#include "map/map_document.h"

#include "strafe/core/types/vec4.h"
#include "strafe/gizmos.h"
#include "strafe/world/brush.h"

namespace strafe::editor {

// How a brush part is drawn, with sizes in pixels.
struct PartLook {
  Vec4 color{1.0f};
  float line = 2.0f;
  // A vertex's dot, across.
  float dot = 10.0f;
  // A face's fill, as a fraction of the color's alpha. Zero leaves it open.
  float fill = 0.0f;
};

// Parts that are selected, and the part a click would select.
inline constexpr PartLook kSelectedPart{.color = {1.0f, 0.55f, 0.1f, 1.0f}, .line = 5.0f, .dot = 16.0f, .fill = 0.18f};
inline constexpr PartLook kHoveredPart{.color = {1.0f, 0.9f, 0.3f, 1.0f}, .line = 4.0f, .dot = 14.0f, .fill = 0.1f};

// Each edge of the face.
void outlineFace(const world::Brush &brush, const world::BrushFace &face, const GizmoStyle &style);
// A brush whose parts can be clicked: its edges, and a dot on each vertex.
void drawOpenBrush(const world::Brush &brush);
// A face filled and outlined, an edge's line or a vertex's dot, drawn over
// everything so it shows from behind its brush.
void drawPart(const world::Brush &brush, const BrushPart &part, const PartLook &look);

} // namespace strafe::editor
