#include "map/tools/select_tool.h"

#include "map/map_edit_context.h"
#include "map/picking.h"

#include "strafe/core/math.h"
#include "strafe/core/types/transform.h"
#include "strafe/ecs/pool.h"
#include "strafe/gizmos.h"
#include "strafe/ui/icons.h"

#include <string_view>

namespace strafe::editor {

namespace {

constexpr float kRotationSnap = radians(15.0f);
constexpr float kScaleSnap = 0.25f;

} // namespace

const char *SelectTool::icon() const { return ui::icon::kSelect; }

void SelectTool::updateViewport(MapEditContext &context, const Project & /*project*/, const ViewportInput &input) {
  MapDocument *document = context.document();
  if (document == nullptr) {
    return;
  }
  // Before picking, so a click on a handle grabs it instead.
  const std::optional<MapItem> &selection = context.selection();
  if (selection && selection->kind == MapItem::Kind::Entity) {
    entityHandles(context, selection->index);
  }
  if (input.clicked && !Gizmos::handleHovered()) {
    context.select(pick(*document, context.scene(), input.ray));
  }
}

void SelectTool::entityHandles(MapEditContext &context, size_t index) {
  const Transform *placed = context.scene().transform(index);
  if (placed == nullptr) {
    return;
  }
  Transform transform = *placed;
  const MapSettings &settings = context.settings();
  const HandleResult result = Gizmos::transformHandle(
      "selection", transform, settings.handle_mode, false,
      {.translation = settings.grid_size, .rotation = kRotationSnap, .scale = kScaleSnap});
  if (result.changed) {
    Placement &placement = context.document()->entities[index];
    const std::string_view component = ecs::componentName<Transform>();
    switch (settings.handle_mode) {
    case HandleMode::Translate:
      setOverride(placement, component, "position", jsonOf(transform.position));
      break;
    case HandleMode::Rotate:
      setOverride(placement, component, "rotation", jsonOf(transform.rotation));
      break;
    case HandleMode::Scale:
      setOverride(placement, component, "scale", jsonOf(transform.scale));
      break;
    }
  }
  context.edited(result.changed, result.finished);
}

} // namespace strafe::editor
