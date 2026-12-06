#pragma once

#include "map/map_document.h"
#include "map/map_scene.h"
#include "map/tools/map_tool.h"

#include "strafe/core/types/vec3.h"

#include <imgui.h>

#include <optional>
#include <string>
#include <vector>

namespace strafe::editor {

// Clicking places the chosen entity definition on the brush or grid.
class EntityTool final : public MapTool {
public:
  const char *icon() const override;
  const char *name() const override { return "Place Entity"; }

  bool hasSettings() const override { return true; }
  void drawSettings(MapEditContext &context, const Project &project) override;
  void updateViewport(MapEditContext &context, const Project &project, const ViewportInput &input) override;

private:
  // Spawns the chosen definition on its own, for its size and its origin.
  void updatePreview(MapEditContext &context, const Project &project);
  // Adds a placement of the chosen definition, at position when it has one.
  void place(MapEditContext &context, std::optional<Vec3> position) const;

  // By the path placements take it by. Empty until one is chosen.
  std::string entity_;

  MapDocument preview_document_;
  MapScene preview_;
  // The entity preview_ holds.
  std::string previewed_;

  // The picker's .entity files, found again each time it opens.
  std::vector<std::string> files_;
  ImGuiTextFilter filter_;
};

} // namespace strafe::editor
