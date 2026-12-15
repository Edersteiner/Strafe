#include "map/tools/clip_tool.h"

#include "map/map_edit_context.h"
#include "map/picking.h"

#include "strafe/core/types/vec4.h"
#include "strafe/gizmos.h"
#include "strafe/ui/icons.h"
#include "strafe/ui/theme.h"

#include <imgui.h>

#include <cmath>
#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

namespace strafe::editor {

namespace {

constexpr float kParallel = 1e-6f;
// Shorter lines don't say which way the plane runs.
constexpr float kShortestLine = 1e-3f;

constexpr Vec4 colorOf(ui::Color color, float alpha) {
  const ImVec4 value = ui::color(color, alpha);
  return {value.x, value.y, value.z, value.w};
}

constexpr Vec4 kLineColor = colorOf(ui::Color::Accent, 1.0f);
constexpr Vec4 kKeptColor = colorOf(ui::Color::AccentBright, 1.0f);
constexpr Vec4 kDroppedColor = colorOf(ui::Color::Error, 0.7f);
constexpr Vec4 kCapColor = colorOf(ui::Color::Accent, 0.25f);

float snapped(float value, float grid) { return grid > 0.0f ? std::round(value / grid) * grid : value; }

// Snapped to the grid, then moved back onto the plane along its normal.
Vec3 snappedOnPlane(Vec3 point, Vec3 normal, Vec3 on_plane, float grid) {
  const Vec3 snapped_point{snapped(point.x, grid), snapped(point.y, grid), snapped(point.z, grid)};
  return snapped_point - (normal * dot(snapped_point - on_plane, normal));
}

void drawEdges(const world::Brush &brush, const Vec4 &color) {
  for (const world::BrushFace &face : brush.faces) {
    for (size_t corner = 0; corner < face.vertices.size(); ++corner) {
      const uint32_t a = face.vertices[corner];
      const uint32_t b = face.vertices[(corner + 1) % face.vertices.size()];
      if (a < b) {
        Gizmos::line(brush.vertices[a], brush.vertices[b], {.color = color, .thickness = 2.0f, .on_top = true});
      }
    }
  }
}

// Gives each face along the plane a texture projected along the world and
// started at its corner, like a new brush's.
void mapCaps(world::SplitPiece &piece) {
  for (size_t face = 0; face < piece.brush.faces.size(); ++face) {
    if (piece.sources[face] == world::kCapFace) {
      world::BrushFace &cap = piece.brush.faces[face];
      const world::TextureAxes axes = world::worldAxes(world::faceNormal(piece.brush, cap));
      cap.u = axes.u;
      cap.v = axes.v;
      world::startAtCorner(piece.brush, cap);
    }
  }
}

} // namespace

const char *ClipTool::icon() const { return ui::icon::kClip; }

void ClipTool::drawSettings(MapEditContext & /*context*/, const Project & /*project*/) {
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted("Keep");
  ImGui::SameLine();
  int keep = static_cast<int>(keep_);
  ImGui::RadioButton("A", &keep, static_cast<int>(Keep::Front));
  ImGui::SameLine();
  ImGui::RadioButton("B", &keep, static_cast<int>(Keep::Back));
  ImGui::SameLine();
  ImGui::RadioButton("Both", &keep, static_cast<int>(Keep::Both));
  keep_ = static_cast<Keep>(keep);
  ImGui::SetItemTooltip("Tab changes which side is kept");
  ImGui::SameLine();
  const char *hint = stage_ == Stage::Idle      ? "Click a face or the grid to start the line"
                     : stage_ == Stage::Placing ? "Click the line's other end"
                                                : "Enter clips, Tab changes the side kept, Escape cancels";
  ImGui::TextDisabled("%s", hint);
}

void ClipTool::updateViewport(MapEditContext &context, const Project & /*project*/, const ViewportInput &input) {
  if (context.document() == nullptr) {
    return;
  }
  const MapDocument &document = *context.document();
  const float grid = context.settings().grid_size;
  const bool keys = ImGui::IsWindowFocused() && !ImGui::GetIO().WantTextInput;
  if (stage_ != Stage::Idle && keys && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
    stage_ = Stage::Idle;
    return;
  }
  if (stage_ == Stage::Ready && keys) {
    if (ImGui::IsKeyPressed(ImGuiKey_Tab, false)) {
      keep_ = keep_ == Keep::Front ? Keep::Back : keep_ == Keep::Back ? Keep::Both : Keep::Front;
    }
    if (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false)) {
      apply(context);
      stage_ = Stage::Idle;
      return;
    }
  }
  // A click while a line is set starts another.
  if (stage_ == Stage::Ready && input.clicked) {
    stage_ = Stage::Idle;
  }

  switch (stage_) {
  case Stage::Idle: {
    if (!input.hovered) {
      break;
    }
    std::optional<Surface> surface;
    float nearest = 0.0f;
    for (size_t index = 0; index < document.brushes.size(); ++index) {
      const world::Brush &brush = document.brushes[index];
      const std::optional<world::BrushHit> hit = world::intersect(brush, input.ray);
      if (hit && (!surface || hit->distance < nearest)) {
        nearest = hit->distance;
        surface = Surface{
            .point = input.ray.at(hit->distance),
            .normal = world::faceNormal(brush, brush.faces[hit->face]),
            .brush = index,
            .face = hit->face};
      }
    }
    if (!surface) {
      if (const std::optional<SurfaceHit> ground = hitSurface(document, input.ray)) {
        surface = Surface{.point = ground->point, .normal = ground->normal};
      }
    }
    if (!surface) {
      break;
    }
    surface->point = snappedOnPlane(surface->point, surface->normal, surface->point, grid);
    Gizmos::point(surface->point, {.color = kLineColor, .thickness = 6.0f, .on_top = true});
    if (input.clicked) {
      start_ = *surface;
      end_ = start_.point;
      stage_ = Stage::Placing;
    }
    break;
  }
  case Stage::Placing: {
    const float facing = dot(input.ray.direction, start_.normal);
    if (input.hovered && std::abs(facing) > kParallel) {
      const float distance = dot(start_.point - input.ray.origin, start_.normal) / facing;
      if (distance > 0.0f) {
        end_ = snappedOnPlane(input.ray.at(distance), start_.normal, start_.point, grid);
      }
    }
    if (input.clicked && plane()) {
      stage_ = Stage::Ready;
    }
    break;
  }
  case Stage::Ready:
    break;
  }
  if (stage_ != Stage::Idle) {
    Gizmos::point(start_.point, {.color = kLineColor, .thickness = 6.0f, .on_top = true});
    Gizmos::point(end_, {.color = kLineColor, .thickness = 6.0f, .on_top = true});
    Gizmos::line(start_.point, end_, {.color = kLineColor, .thickness = 2.0f, .on_top = true});
    drawPreview(context);
  }
}

std::optional<world::Plane> ClipTool::plane() const {
  const Vec3 line = end_ - start_.point;
  if (length(line) < kShortestLine) {
    return std::nullopt;
  }
  const Vec3 across = cross(line, start_.normal);
  const float size = length(across);
  if (size < kParallel) {
    return std::nullopt;
  }
  const Vec3 normal = across / size;
  return world::Plane{.normal = normal, .distance = dot(normal, start_.point)};
}

std::vector<size_t> ClipTool::targets(const MapEditContext &context) const {
  std::vector<size_t> brushes;
  for (const MapItem &item : context.selection()) {
    if (item.kind == MapItem::Kind::Brush) {
      brushes.push_back(item.index);
    }
  }
  if (brushes.empty() && start_.brush && *start_.brush < context.document()->brushes.size()) {
    brushes.push_back(*start_.brush);
  }
  return brushes;
}

world::BrushFace ClipTool::capFor(const MapDocument &document, const world::Brush &brush) const {
  world::BrushFace cap;
  // The face clicked, or else the brush's own first face, lends its look.
  if (start_.brush && *start_.brush < document.brushes.size() &&
      start_.face < document.brushes[*start_.brush].faces.size()) {
    cap = document.brushes[*start_.brush].faces[start_.face];
  } else if (!brush.faces.empty()) {
    cap = brush.faces.front();
  }
  cap.vertices.clear();
  return cap;
}

void ClipTool::apply(MapEditContext &context) {
  const std::optional<world::Plane> cut = plane();
  if (!cut) {
    return;
  }
  MapDocument &document = *context.document();
  std::vector<MapItem> changed;
  for (const size_t index : targets(context)) {
    world::BrushSplit halves = world::split(document.brushes[index], *cut, capFor(document, document.brushes[index]));
    // A brush the plane misses stays as it is.
    if (!halves.front || !halves.back) {
      continue;
    }
    mapCaps(*halves.front);
    mapCaps(*halves.back);
    switch (keep_) {
    case Keep::Front:
      document.brushes[index] = std::move(halves.front->brush);
      break;
    case Keep::Back:
      document.brushes[index] = std::move(halves.back->brush);
      break;
    case Keep::Both:
      document.brushes[index] = std::move(halves.front->brush);
      document.brushes.push_back(std::move(halves.back->brush));
      changed.push_back({.kind = MapItem::Kind::Brush, .index = document.brushes.size() - 1});
      break;
    }
    changed.push_back({.kind = MapItem::Kind::Brush, .index = index});
  }
  if (changed.empty()) {
    return;
  }
  context.select(changed.front());
  for (size_t item = 1; item < changed.size(); ++item) {
    context.toggle(changed[item]);
  }
  context.edited(true, true);
}

void ClipTool::drawPreview(const MapEditContext &context) const {
  const std::optional<world::Plane> cut = plane();
  if (!cut) {
    return;
  }
  const MapDocument &document = *context.document();
  for (const size_t index : targets(context)) {
    const world::Brush &brush = document.brushes[index];
    const world::BrushSplit halves = world::split(brush, *cut, world::BrushFace{});
    if (!halves.front || !halves.back) {
      continue;
    }
    drawEdges(halves.front->brush, keep_ == Keep::Back ? kDroppedColor : kKeptColor);
    drawEdges(halves.back->brush, keep_ == Keep::Front ? kDroppedColor : kKeptColor);
    // The back piece's cap is its last face.
    const world::Brush &back = halves.back->brush;
    std::vector<Vec3> corners;
    for (const uint32_t corner : back.faces.back().vertices) {
      corners.push_back(back.vertices[corner]);
    }
    Gizmos::polygon(corners, {.color = kCapColor, .on_top = true});
  }
}

} // namespace strafe::editor
