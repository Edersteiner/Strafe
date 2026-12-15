#pragma once

#include "map/map_document.h"
#include "map/tools/map_tool.h"

#include "strafe/core/types/vec3.h"
#include "strafe/world/brush.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace strafe::editor {

class MapEditContext;

// Cuts brushes in two along a plane. Two clicks on a face or the grid set a
// line, and the plane passes through it, standing straight out of the
// surface. The whole brushes selected are cut, or else the brush clicked.
// Enter applies, Tab changes which side is kept, and Escape cancels.
class ClipTool final : public MapTool {
public:
  const char *icon() const override;
  const char *name() const override { return "Clip Brushes"; }

  bool hasSettings() const override { return true; }
  void drawSettings(MapEditContext &context, const Project &project) override;
  void updateViewport(MapEditContext &context, const Project &project, const ViewportInput &input) override;

private:
  enum class Stage : uint8_t { Idle, Placing, Ready };
  enum class Keep : uint8_t { Front, Back, Both };

  // The surface the line is drawn on, and where it was clicked.
  struct Surface {
    Vec3 point;
    // Outward and normalized.
    Vec3 normal;
    // The brush and face clicked, or empty for the grid.
    std::optional<size_t> brush;
    size_t face = 0;
  };

  std::optional<world::Plane> plane() const;
  // The whole brushes selected, or else the brush clicked, by index.
  std::vector<size_t> targets(const MapEditContext &context) const;
  // The face each new piece gets along the plane.
  world::BrushFace capFor(const MapDocument &document, const world::Brush &brush) const;
  void apply(MapEditContext &context);
  void drawPreview(const MapEditContext &context) const;

  Stage stage_ = Stage::Idle;
  Keep keep_ = Keep::Both;
  Surface start_;
  Vec3 end_;
};

} // namespace strafe::editor
