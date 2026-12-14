#pragma once

#include "map/tools/map_tool.h"

#include "strafe/core/types/ray.h"
#include "strafe/core/types/vec3.h"
#include "strafe/world/brush.h"

#include <imgui.h>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace strafe::editor {

class MapEditContext;

// Draws a box brush: dragging on a brush or the grid spans its base, then
// moving the mouse raises it and a click adds it. Escape cancels.
class BrushTool final : public MapTool {
public:
  const char *icon() const override;
  const char *name() const override { return "Draw Brush"; }

  bool hasSettings() const override { return true; }
  void drawSettings(MapEditContext &context, const Project &project) override;
  void updateViewport(MapEditContext &context, const Project &project, const ViewportInput &input) override;

private:
  enum class Stage : uint8_t { Idle, Spanning, Raising };

  // Where the ray meets the plane the base is drawn on, snapped to the grid
  // across it.
  std::optional<Vec3> onPlane(const Ray &ray, float grid) const;
  world::BrushBounds box() const;
  void add(MapEditContext &context);

  Stage stage_ = Stage::Idle;
  // The plane the base is drawn on faces along this world axis.
  Vec3 normal_;
  // Opposite corners of the base, on the plane.
  Vec3 anchor_;
  Vec3 corner_;
  // How far the box rises from its base, along the normal. Never zero.
  float height_ = 0.0f;

  // By the path faces take it by. Empty leaves new faces without one.
  std::string material_;
  // The picker's .material files, found again each time it opens.
  std::vector<std::string> files_;
  ImGuiTextFilter filter_;
};

} // namespace strafe::editor
