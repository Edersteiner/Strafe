#pragma once

#include "strafe/core/types/transform.h"
#include "strafe/core/types/vec2.h"
#include "strafe/core/types/vec3.h"
#include "strafe/core/types/vec4.h"
#include "strafe/renderer/camera.h"

#include <cstdint>
#include <span>
#include <string_view>

namespace strafe {
class Application;
} // namespace strafe

namespace strafe::renderer {
class GizmoBatches;
} // namespace strafe::renderer

namespace strafe {

struct GizmoStyle {
  Vec4 color{1.0f};
  float thickness = 2.0f;
  bool on_top = false;
};

// A grid on a horizontal plane around each view's camera.
struct InfiniteGrid {
  float height = 0.0f;
  float cell_size = 1.0f;
  int major_every = 10;
  Vec4 color{1.0f, 1.0f, 1.0f, 0.08f};
  Vec4 major_color{1.0f, 1.0f, 1.0f, 0.2f};
  float fade_distance = 60.0f;
  bool axes = true;
};

enum class HandleMode : uint8_t { Translate, Rotate, Scale };

// The view the handles are used in, and the mouse in it.
struct HandleInput {
  renderer::Camera camera;
  // In pixels.
  Vec2 view_size;
  // In pixels from the view's top left.
  Vec2 cursor;
  // The mouse is over the view, so a handle under it can be grabbed. A drag
  // that leaves the view goes on.
  bool hovered = false;
  // The main button is held in the view.
  bool pressed = false;
};

// Multiples dragged handles snap to. Zero doesn't snap. Only what a drag
// changes snaps, like the one coordinate an arrow moves along.
struct HandleSnap {
  // In world units, along the world's axes.
  float translation = 0.0f;
  // In radians.
  float rotation = 0.0f;
  float scale = 0.0f;
};

struct HandleResult {
  // The handle changed its value this frame.
  bool changed = false;
  // A drag ended this frame, when the button was released.
  bool finished = false;
};

// Shapes drawn over the scene for one frame, for debugging and editor tools.
// Every view shows them. Usable from App::onInit until App::onShutdown
// returns, on the main thread.
//
// While they're hidden, every call returns straight away. The draw_gizmos
// console command shows and hides them, and AppConfig::draw_gizmos sets
// whether they start shown.
class Gizmos {
public:
  Gizmos() = delete;

  static bool shown();
  static void show(bool shown);

  static void line(Vec3 from, Vec3 to, const GizmoStyle &style = {});
  // A line with a cone at the end, pointing at to.
  static void arrow(Vec3 from, Vec3 to, const GizmoStyle &style = {});
  static void point(Vec3 position, const GizmoStyle &style = {});
  // Filled, as a fan from the first corner, so it suits convex polygons. The
  // style's thickness is ignored.
  static void polygon(std::span<const Vec3> corners, const GizmoStyle &style = {});
  // Lined up with the world's axes.
  static void box(Vec3 min, Vec3 max, const GizmoStyle &style = {});
  // Around the transform's origin, turned and scaled with it.
  static void box(const Transform &transform, Vec3 half_size, const GizmoStyle &style = {});
  // Three circles around the center, one around each axis.
  static void sphere(Vec3 center, float radius, const GizmoStyle &style = {});
  // Facing along normal.
  static void circle(Vec3 center, Vec3 normal, float radius, const GizmoStyle &style = {});
  // The transform's X, Y and Z axes in red, green and blue, length long. The
  // style's color and the transform's scale are ignored.
  static void axes(const Transform &transform, float length = 1.0f, const GizmoStyle &style = {});
  // Lines on the XZ plane through center, cells wide in each direction.
  static void grid(Vec3 center, float cell_size, int cells, const GizmoStyle &style = {});
  // One per frame, so a later call replaces an earlier one. Depth tested, and
  // drawn under the other gizmos.
  static void infiniteGrid(const InfiniteGrid &grid = {});

  // Handles are gizmos the mouse drags to change a value, drawn on top. Each
  // has an id, unique among the frame's handles, that keeps it held from one
  // frame to the next. The button takes a frame to reach them, so a press
  // grabs a handle the frame after.
  //
  // Sets the view and mouse for this frame's handles, before any of them.
  static void setHandleInput(const HandleInput &input);
  // Arrows, rings or boxes at the transform's position that move, turn or
  // scale it, along its own axes when local or the world's otherwise. Scale
  // is always along its own.
  static HandleResult
  transformHandle(std::string_view id, Transform &transform, HandleMode mode, bool local, const HandleSnap &snap = {});
  // An arrow from position along axis that drags position along it. Snaps
  // the coordinates it changes, so it suits the world's axes.
  static HandleResult axisHandle(std::string_view id, Vec3 &position, Vec3 axis, Vec4 color, float snap = 0.0f);
  // A handle is under the mouse or held, so a click is for it rather than
  // what's behind it.
  static bool handleHovered();

private:
  friend class Application;

  // Set by Application while the app runs.
  static renderer::GizmoBatches *batches_;
};

} // namespace strafe
