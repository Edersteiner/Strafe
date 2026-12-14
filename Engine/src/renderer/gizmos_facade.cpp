#include "strafe/gizmos.h"

#include "renderer/im3d_interop.h"

#include "strafe/core/types/ray.h"
#include "strafe/core/types/transform.h"
#include "strafe/renderer/camera.h"
#include "strafe/renderer/gizmo_batches.h"

#include <im3d.h>

#include <cmath>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>

namespace strafe {

renderer::GizmoBatches *Gizmos::batches_ = nullptr;

namespace {

// How long an axisHandle's arrow is on screen.
constexpr float kAxisHandlePixels = 40.0f;

// Draws a handle's Im3d calls on top, under its id, and finds whether its
// drag ended.
class HandleScope {
public:
  explicit HandleScope(renderer::GizmoBatches &batches, std::string_view id)
      : id_(Im3d::MakeId(std::string(id).c_str())), was_held_(Im3d::GetActiveId() == id_) {
    batches.handleUsed();
    Im3d::PushLayerId(renderer::onTopLayer());
  }
  ~HandleScope() { Im3d::PopLayerId(); }

  HandleScope(const HandleScope &) = delete;
  HandleScope &operator=(const HandleScope &) = delete;

  Im3d::Id id() const { return id_; }
  // After the handle's calls, which release it when the button is up.
  bool finished() const { return was_held_ && Im3d::GetActiveId() != id_; }

private:
  Im3d::Id id_;
  bool was_held_;
};

// Snaps the coordinates of value that differ from before to multiples of
// snap. Im3d would snap every coordinate, moving the ones a drag leaves alone.
Vec3 snapChanged(Vec3 value, Vec3 before, float snap) {
  if (snap <= 0.0f) {
    return value;
  }
  const auto snapped = [&](float coordinate, float old) {
    return coordinate == old ? coordinate : std::round(coordinate / snap) * snap;
  };
  return {snapped(value.x, before.x), snapped(value.y, before.y), snapped(value.z, before.z)};
}

Im3d::GizmoMode im3dMode(HandleMode mode) {
  switch (mode) {
  case HandleMode::Rotate:
    return Im3d::GizmoMode_Rotation;
  case HandleMode::Scale:
    return Im3d::GizmoMode_Scale;
  case HandleMode::Translate:
    break;
  }
  return Im3d::GizmoMode_Translation;
}

// Segments around circles and spheres. Im3d's own estimate gives too few to
// look round at the sizes tools draw them.
constexpr int kRoundDetail = 48;

// Applies a style to the Im3d calls made while it lives.
class Styled {
public:
  explicit Styled(const GizmoStyle &style) : on_top_(style.on_top) {
    Im3d::PushColor(renderer::toIm3d(style.color));
    Im3d::PushSize(style.thickness);
    if (on_top_) {
      Im3d::PushLayerId(renderer::onTopLayer());
    }
  }
  ~Styled() {
    if (on_top_) {
      Im3d::PopLayerId();
    }
    Im3d::PopSize();
    Im3d::PopColor();
  }

  Styled(const Styled &) = delete;
  Styled &operator=(const Styled &) = delete;

private:
  bool on_top_;
};

} // namespace

bool Gizmos::shown() { return batches_ != nullptr && batches_->shown(); }

void Gizmos::show(bool shown) {
  if (batches_ != nullptr) {
    batches_->show(shown);
  }
}

void Gizmos::line(Vec3 from, Vec3 to, const GizmoStyle &style) {
  if (!shown()) {
    return;
  }
  const Styled styled(style);
  Im3d::BeginLines();
  Im3d::Vertex(renderer::toIm3d(from));
  Im3d::Vertex(renderer::toIm3d(to));
  Im3d::End();
}

void Gizmos::polygon(std::span<const Vec3> corners, const GizmoStyle &style) {
  if (!shown() || corners.size() < 3) {
    return;
  }
  const Styled styled(style);
  Im3d::BeginTriangles();
  for (size_t corner = 1; corner + 1 < corners.size(); ++corner) {
    Im3d::Vertex(renderer::toIm3d(corners[0]));
    Im3d::Vertex(renderer::toIm3d(corners[corner]));
    Im3d::Vertex(renderer::toIm3d(corners[corner + 1]));
  }
  Im3d::End();
}

void Gizmos::arrow(Vec3 from, Vec3 to, const GizmoStyle &style) {
  if (!shown()) {
    return;
  }
  const Styled styled(style);
  Im3d::DrawArrow(renderer::toIm3d(from), renderer::toIm3d(to));
}

void Gizmos::point(Vec3 position, const GizmoStyle &style) {
  if (!shown()) {
    return;
  }
  const Styled styled(style);
  Im3d::BeginPoints();
  Im3d::Vertex(renderer::toIm3d(position));
  Im3d::End();
}

void Gizmos::box(Vec3 min, Vec3 max, const GizmoStyle &style) {
  if (!shown()) {
    return;
  }
  const Styled styled(style);
  Im3d::DrawAlignedBox(renderer::toIm3d(min), renderer::toIm3d(max));
}

void Gizmos::box(const Transform &transform, Vec3 half_size, const GizmoStyle &style) {
  if (!shown()) {
    return;
  }
  const Styled styled(style);
  Im3d::PushMatrix(renderer::toIm3d(transform.toMatrix()));
  Im3d::DrawAlignedBox(renderer::toIm3d(-half_size), renderer::toIm3d(half_size));
  Im3d::PopMatrix();
}

void Gizmos::sphere(Vec3 center, float radius, const GizmoStyle &style) {
  if (!shown()) {
    return;
  }
  const Styled styled(style);
  Im3d::DrawSphere(renderer::toIm3d(center), radius, kRoundDetail);
}

void Gizmos::circle(Vec3 center, Vec3 normal, float radius, const GizmoStyle &style) {
  if (!shown()) {
    return;
  }
  const Styled styled(style);
  Im3d::DrawCircle(renderer::toIm3d(center), renderer::toIm3d(normal), radius, kRoundDetail);
}

void Gizmos::axes(const Transform &transform, float length, const GizmoStyle &style) {
  if (!shown()) {
    return;
  }
  const Styled styled(style);
  const Transform axes{.position = transform.position, .rotation = transform.rotation, .scale = Vec3(length)};
  Im3d::PushMatrix(renderer::toIm3d(axes.toMatrix()));
  Im3d::DrawXyzAxes();
  Im3d::PopMatrix();
}

void Gizmos::infiniteGrid(const InfiniteGrid &grid) {
  if (shown()) {
    batches_->setInfiniteGrid(grid);
  }
}

void Gizmos::grid(Vec3 center, float cell_size, int cells, const GizmoStyle &style) {
  if (!shown() || cells <= 0) {
    return;
  }
  const Styled styled(style);
  const float extent = cell_size * static_cast<float>(cells);
  Im3d::BeginLines();
  for (int i = -cells; i <= cells; ++i) {
    const float offset = cell_size * static_cast<float>(i);
    Im3d::Vertex(renderer::toIm3d(center + Vec3(offset, 0.0f, -extent)));
    Im3d::Vertex(renderer::toIm3d(center + Vec3(offset, 0.0f, extent)));
    Im3d::Vertex(renderer::toIm3d(center + Vec3(-extent, 0.0f, offset)));
    Im3d::Vertex(renderer::toIm3d(center + Vec3(extent, 0.0f, offset)));
  }
  Im3d::End();
}

void Gizmos::setHandleInput(const HandleInput &input) {
  if (!shown()) {
    return;
  }
  Im3d::AppData &app = Im3d::GetAppData();
  renderer::setView(app, input.camera, input.view_size);
  if (input.hovered || Im3d::GetActiveId() != Im3d::Id_Invalid) {
    const Ray ray = renderer::pixelRay(input.camera, input.view_size, input.cursor);
    app.m_cursorRayOrigin = renderer::toIm3d(ray.origin);
    app.m_cursorRayDirection = renderer::toIm3d(ray.direction);
  } else {
    renderer::pointCursorAway(app);
  }
  // Im3d reads it at the start of the next frame.
  app.m_keyDown[Im3d::Action_Select] = input.pressed;
}

HandleResult Gizmos::transformHandle(
    std::string_view id, Transform &transform, HandleMode mode, bool local, const HandleSnap &snap) {
  if (!shown()) {
    return {};
  }
  const HandleScope scope(*batches_, id);
  Im3d::AppData &app = Im3d::GetAppData();
  app.m_snapTranslation = 0.0f;
  app.m_snapRotation = snap.rotation;
  app.m_snapScale = 0.0f;
  Im3d::Context &context = Im3d::GetContext();
  context.m_gizmoMode = im3dMode(mode);
  context.m_gizmoLocal = local;

  Im3d::Vec3 position = renderer::toIm3d(transform.position);
  Im3d::Mat3 rotation = renderer::toIm3d(transform.rotation);
  Im3d::Vec3 scale = renderer::toIm3d(transform.scale);
  const Transform before = transform;
  if (Im3d::Gizmo(scope.id(), &position.x, rotation.m, &scale.x)) {
    switch (mode) {
    case HandleMode::Translate:
      transform.position = snapChanged(renderer::fromIm3d(position), before.position, snap.translation);
      break;
    case HandleMode::Rotate:
      transform.rotation = renderer::quatFromIm3d(rotation);
      break;
    case HandleMode::Scale:
      transform.scale = snapChanged(renderer::fromIm3d(scale), before.scale, snap.scale);
      break;
    }
  }
  const bool changed =
      transform.position != before.position || transform.rotation != before.rotation || transform.scale != before.scale;
  return {.changed = changed, .finished = scope.finished()};
}

HandleResult Gizmos::axisHandle(std::string_view id, Vec3 &position, Vec3 axis, Vec4 color, float snap) {
  if (!shown()) {
    return {};
  }
  const HandleScope scope(*batches_, id);
  Im3d::Context &context = Im3d::GetContext();
  const Vec3 direction = normalize(axis);
  const Im3d::Vec3 origin = renderer::toIm3d(position);
  const float length = context.pixelsToWorldSize(origin, kAxisHandlePixels);
  const float thickness = context.pixelsToWorldSize(origin, context.m_gizmoSizePixels);

  // As Im3d's own handles do it, so the arrow is hovered and held by id.
  context.pushId(scope.id());
  context.m_appId = scope.id();
  const Im3d::Id arrow = Im3d::MakeId("arrow");
  context.pushMatrix(Im3d::Mat4(1.0f));
  context.gizmoAxisTranslation_Draw(
      arrow, origin, renderer::toIm3d(direction), length, thickness, renderer::toIm3d(color));
  Im3d::Vec3 moved = origin;
  const bool held = context.gizmoAxisTranslation_Behavior(
      arrow, origin, renderer::toIm3d(direction), 0.0f, length, thickness, &moved);
  context.popMatrix();
  context.popId();

  const Vec3 before = position;
  if (held) {
    position = snapChanged(renderer::fromIm3d(moved), before, snap);
  }
  return {.changed = position != before, .finished = scope.finished()};
}

bool Gizmos::handleHovered() {
  return shown() && (Im3d::GetHotId() != Im3d::Id_Invalid || Im3d::GetActiveId() != Im3d::Id_Invalid);
}

} // namespace strafe
