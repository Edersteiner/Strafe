#pragma once

#include "strafe/core/types/transform.h"
#include "strafe/core/types/vec3.h"
#include "strafe/core/types/vec4.h"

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

private:
  friend class Application;

  // Set by Application while the app runs.
  static renderer::GizmoBatches *batches_;
};

} // namespace strafe
