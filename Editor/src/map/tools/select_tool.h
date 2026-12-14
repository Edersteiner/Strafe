#pragma once

#include "map/map_document.h"
#include "map/tools/map_tool.h"

#include "strafe/core/types/transform.h"
#include "strafe/core/types/vec3.h"
#include "strafe/world/brush.h"

#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

namespace strafe::editor {

class MapEditContext;

// Clicking a brush or entity selects it whole. Clicking a selected brush then
// selects the face, edge or vertex under the cursor, and shift clicking one
// adds it. While parts are selected, shift clicking adds parts on any brush,
// or takes away one that's selected. While whole items are, shift clicking
// an entity or an unselected brush adds it, or takes away a selected entity.
// The handles move, turn and scale what's selected, and Escape steps out from
// parts to their brushes, and from those to nothing.
class SelectTool final : public MapTool {
public:
  const char *icon() const override;
  const char *name() const override { return "Select"; }

  bool hasSettings() const override { return true; }
  void drawSettings(MapEditContext &context, const Project &project) override;
  void updateViewport(MapEditContext &context, const Project &project, const ViewportInput &input) override;

private:
  // A drag of the selection's handle. Each frame transforms what's selected
  // as it was when the drag began, so turning and scaling don't build up
  // rounding errors, and a step that would break a brush can be refused.
  struct Drag {
    std::vector<std::pair<size_t, world::Brush>> brushes;
    std::vector<std::pair<size_t, Transform>> entities;
    // The parts selected when the drag began, on the brushes above.
    std::vector<BrushPart> parts;
    Vec3 pivot;
    // Where the handle is, which starts at the pivot.
    Transform transform;
  };

  static void entityHandle(MapEditContext &context, size_t index);
  void itemsHandle(MapEditContext &context);
  void partsHandle(MapEditContext &context);
  void click(MapEditContext &context, const ViewportInput &input) const;
  // The part a click would select or add, drawn lighter.
  static void showHover(const MapEditContext &context, const ViewportInput &input);

  std::optional<Drag> drag_;
};

} // namespace strafe::editor
