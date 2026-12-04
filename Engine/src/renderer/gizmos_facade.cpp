#include "strafe/gizmos.h"

#include "renderer/im3d_interop.h"

#include "strafe/core/types/transform.h"
#include "strafe/renderer/gizmo_batches.h"

#include <im3d.h>

namespace strafe {

renderer::GizmoBatches *Gizmos::batches_ = nullptr;

namespace {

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

} // namespace strafe
