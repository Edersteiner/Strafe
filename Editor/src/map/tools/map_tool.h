#pragma once

#include "strafe/core/types/ray.h"
#include "strafe/core/types/vec2.h"
#include "strafe/renderer/camera.h"

namespace strafe::editor {

class MapEditContext;
struct Project;

// The viewport as tools see it this frame.
struct ViewportInput {
  renderer::Camera camera;
  // In pixels.
  Vec2 view_size;
  // In pixels from the view's top left.
  Vec2 cursor;
  // Through the cursor.
  Ray ray;
  // The cursor is over the viewport, and the camera isn't flying.
  bool hovered = false;
  // The left button was pressed in the viewport this frame.
  bool clicked = false;
  // The left button is held, after a press in the viewport.
  bool held = false;
};

// One of the map view's tools, picked from its toolbar. The active tool
// handles the viewport's clicks and drags, and its settings start the tool
// settings bar.
class MapTool {
public:
  virtual ~MapTool() = default;

  virtual const char *icon() const = 0;
  // Also the toolbar button's tooltip.
  virtual const char *name() const = 0;

  // Whether drawSettings draws anything, so a separator goes after it.
  virtual bool hasSettings() const { return false; }
  // On one line in the tool settings bar.
  virtual void drawSettings(MapEditContext & /*context*/, const Project & /*project*/) {}

  // After the scene is drawn, for the tool's handles, gizmos and clicks.
  virtual void updateViewport(MapEditContext &context, const Project &project, const ViewportInput &input) = 0;
};

} // namespace strafe::editor
