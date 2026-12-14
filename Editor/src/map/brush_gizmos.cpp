#include "map/brush_gizmos.h"

#include "strafe/gizmos.h"
#include "strafe/ui/theme.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace strafe::editor {

namespace {

constexpr Vec4 toVec4(ImVec4 color) { return {color.x, color.y, color.z, color.w}; }

constexpr GizmoStyle kOpenEdges{.color = toVec4(ui::color(ui::Color::Accent)), .thickness = 2.0f};
constexpr GizmoStyle kOpenVertices{.color = {0.95f, 0.95f, 1.0f, 1.0f}, .thickness = 10.0f};

} // namespace

void outlineFace(const world::Brush &brush, const world::BrushFace &face, const GizmoStyle &style) {
  for (size_t corner = 0; corner < face.vertices.size(); ++corner) {
    const uint32_t from = face.vertices[corner];
    const uint32_t to = face.vertices[(corner + 1) % face.vertices.size()];
    if (from < brush.vertices.size() && to < brush.vertices.size()) {
      Gizmos::line(brush.vertices[from], brush.vertices[to], style);
    }
  }
}

void drawOpenBrush(const world::Brush &brush) {
  for (const world::BrushFace &face : brush.faces) {
    outlineFace(brush, face, kOpenEdges);
  }
  for (const Vec3 vertex : brush.vertices) {
    Gizmos::point(vertex, kOpenVertices);
  }
}

void drawPart(const world::Brush &brush, const BrushPart &part, const PartLook &look) {
  for (const uint32_t vertex : part.vertices) {
    if (vertex >= brush.vertices.size()) {
      return;
    }
  }
  const GizmoStyle line{.color = look.color, .thickness = look.line, .on_top = true};
  switch (part.kind) {
  case BrushPart::Kind::Face: {
    const std::optional<size_t> face = faceOf(brush, part);
    if (!face) {
      return;
    }
    if (look.fill > 0.0f) {
      std::vector<Vec3> corners;
      for (const uint32_t corner : brush.faces[*face].vertices) {
        corners.push_back(brush.vertices[corner]);
      }
      Vec4 fill = look.color;
      fill.w *= look.fill;
      Gizmos::polygon(corners, {.color = fill, .on_top = true});
    }
    outlineFace(brush, brush.faces[*face], line);
    break;
  }
  case BrushPart::Kind::Edge:
    Gizmos::line(brush.vertices[part.vertices[0]], brush.vertices[part.vertices[1]], line);
    break;
  case BrushPart::Kind::Vertex:
    Gizmos::point(brush.vertices[part.vertices[0]], {.color = look.color, .thickness = look.dot, .on_top = true});
    break;
  }
}

} // namespace strafe::editor
