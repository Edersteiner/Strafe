#include "map/tools/select_tool.h"

#include "map/brush_gizmos.h"
#include "map/map_edit_context.h"
#include "map/picking.h"

#include "strafe/core/math.h"
#include "strafe/core/types/quat.h"
#include "strafe/core/types/transform.h"
#include "strafe/ecs/pool.h"
#include "strafe/gizmos.h"
#include "strafe/ui/icons.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string_view>
#include <utility>
#include <vector>

namespace strafe::editor {

namespace {

constexpr float kRotationSnap = radians(15.0f);
constexpr float kScaleSnap = 0.25f;

float snapped(float value, float grid) { return grid > 0.0f ? std::round(value / grid) * grid : value; }

// Where whole items' handle sits for what's around center. Moving and
// turning go around the grid point nearest it, which keeps corners on the
// grid, and scaling goes around center itself, so both sides grow alike.
Vec3 pivotAt(Vec3 center, const MapSettings &settings) {
  if (settings.handle_mode == HandleMode::Scale) {
    return center;
  }
  const float grid = settings.grid_size;
  return {snapped(center.x, grid), snapped(center.y, grid), snapped(center.z, grid)};
}

HandleSnap handleSnap(const MapSettings &settings) {
  return {.translation = settings.grid_size, .rotation = kRotationSnap, .scale = kScaleSnap};
}

// Where the handle's transform moves a point that started at point.
Vec3 moved(Vec3 point, Vec3 pivot, const Transform &transform) {
  return transform.position + (transform.rotation * (transform.scale * (point - pivot)));
}

struct Box {
  Vec3 min{std::numeric_limits<float>::max()};
  Vec3 max{-std::numeric_limits<float>::max()};

  void add(Vec3 point) {
    min = {std::min(min.x, point.x), std::min(min.y, point.y), std::min(min.z, point.z)};
    max = {std::max(max.x, point.x), std::max(max.y, point.y), std::max(max.z, point.z)};
  }
  bool empty() const { return min.x > max.x; }
  Vec3 center() const { return (min + max) * 0.5f; }
};

using ReshapedBrush = std::pair<size_t, const world::Reshaped *>;

// The parts as they are after their brushes were reshaped. A face that split
// becomes its pieces, and an edge whose ends met becomes a vertex.
std::vector<BrushPart> partsAfter(
    const std::vector<BrushPart> &parts, const MapDocument &document, const std::vector<ReshapedBrush> &reshaped) {
  std::vector<BrushPart> after;
  const auto add = [&](BrushPart part) {
    if (std::ranges::find(after, part) == after.end()) {
      after.push_back(std::move(part));
    }
  };
  for (const BrushPart &part : parts) {
    const auto found = std::ranges::find(reshaped, part.brush, &ReshapedBrush::first);
    if (found == reshaped.end()) {
      add(part);
      continue;
    }
    const world::Reshaped &shape = *found->second;
    BrushPart now = part;
    for (uint32_t &vertex : now.vertices) {
      vertex = vertex < shape.vertices.size() ? shape.vertices[vertex] : vertex;
    }
    std::ranges::sort(now.vertices);
    const auto repeated = std::ranges::unique(now.vertices);
    now.vertices.erase(repeated.begin(), repeated.end());
    if (now.kind == BrushPart::Kind::Edge && now.vertices.size() == 1) {
      now.kind = BrushPart::Kind::Vertex;
    }
    const world::Brush &brush = document.brushes[part.brush];
    if (now.kind != BrushPart::Kind::Face || faceOf(brush, now)) {
      add(std::move(now));
      continue;
    }
    for (size_t face = 0; face < brush.faces.size(); ++face) {
      const bool piece = std::ranges::all_of(
          brush.faces[face].vertices, [&](uint32_t corner) { return std::ranges::binary_search(now.vertices, corner); });
      if (piece) {
        add(facePart(brush, part.brush, face));
      }
    }
  }
  return after;
}

// The part a click picks, if it picks one rather than a whole item: on a
// brush whose parts are shown, or with shift on any brush while parts are
// selected. An entity in front of a brush is picked over the brush's parts.
std::optional<BrushPart> partToPick(
    const MapEditContext &context, const ViewportInput &input, const std::optional<MapItem> &item, bool adding) {
  if (item && item->kind == MapItem::Kind::Entity) {
    return std::nullopt;
  }
  std::optional<BrushPart> part = pickPart(*context.document(), input);
  const bool adding_parts = adding && !context.selectedParts().empty();
  if (part && (context.isOpen(part->brush) || adding_parts)) {
    return part;
  }
  return std::nullopt;
}

} // namespace

const char *SelectTool::icon() const { return ui::icon::kSelect; }

void SelectTool::drawSettings(MapEditContext &context, const Project & /*project*/) {
  ImGui::Checkbox("Texture lock", &context.settings().texture_lock);
  ImGui::SetItemTooltip("Textures move, turn and stretch with the brushes and faces they're on");
}

void SelectTool::updateViewport(MapEditContext &context, const Project & /*project*/, const ViewportInput &input) {
  if (context.document() == nullptr) {
    return;
  }
  if (!drag_ && ImGui::IsWindowFocused() && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
    context.selectLess();
  }
  // Before picking, so a click on a handle grabs it instead.
  const std::vector<MapItem> &items = context.selection();
  if (!context.selectedParts().empty()) {
    partsHandle(context);
  } else if (items.size() == 1 && items.front().kind == MapItem::Kind::Entity) {
    drag_.reset();
    entityHandle(context, items.front().index);
  } else if (!items.empty()) {
    itemsHandle(context);
  } else {
    drag_.reset();
  }
  showHover(context, input);
  if (input.clicked && !Gizmos::handleHovered()) {
    click(context, input);
  }
}

void SelectTool::click(MapEditContext &context, const ViewportInput &input) const {
  const MapDocument &document = *context.document();
  const std::optional<MapItem> item = pick(document, context.scene(), input.ray);
  const bool adding = ImGui::GetIO().KeyShift;
  if (const std::optional<BrushPart> part = partToPick(context, input, item, adding)) {
    context.selectPart(*part, adding);
  } else if (adding) {
    // Whole items are added to, while no parts are selected.
    if (item && context.selectedParts().empty()) {
      context.toggle(*item);
    }
  } else {
    context.select(item);
  }
}

void SelectTool::showHover(const MapEditContext &context, const ViewportInput &input) {
  if (!input.hovered || input.held || Gizmos::handleHovered()) {
    return;
  }
  const MapDocument &document = *context.document();
  const std::optional<MapItem> item = pick(document, context.scene(), input.ray);
  const bool adding = ImGui::GetIO().KeyShift;
  const std::optional<BrushPart> part = partToPick(context, input, item, adding);
  // With shift, the brush under the cursor shows its edges and vertices, so
  // its parts can be aimed at before they're picked.
  if (adding) {
    std::optional<size_t> brush = part ? std::optional(part->brush) : std::nullopt;
    if (!brush && item && item->kind == MapItem::Kind::Brush) {
      brush = item->index;
    }
    if (brush && !context.isOpen(*brush)) {
      drawOpenBrush(document.brushes[*brush]);
    }
  }
  const std::vector<BrushPart> &selected = context.selectedParts();
  if (part && std::ranges::find(selected, *part) == selected.end()) {
    drawPart(document.brushes[part->brush], *part, kHoveredPart);
  }
}

void SelectTool::entityHandle(MapEditContext &context, size_t index) {
  const Transform *placed = context.scene().transform(index);
  if (placed == nullptr) {
    return;
  }
  Transform transform = *placed;
  const MapSettings &settings = context.settings();
  const HandleResult result =
      Gizmos::transformHandle("selection", transform, settings.handle_mode, false, handleSnap(settings));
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

void SelectTool::itemsHandle(MapEditContext &context) {
  MapDocument &document = *context.document();
  const MapSettings &settings = context.settings();
  // Between drags, the handle follows whatever is selected.
  if (!drag_) {
    Box box;
    for (const MapItem item : context.selection()) {
      if (item.kind == MapItem::Kind::Brush) {
        const world::BrushBounds bounds = world::bounds(document.brushes[item.index]);
        box.add(bounds.min);
        box.add(bounds.max);
      } else if (const Transform *placed = context.scene().transform(item.index)) {
        box.add(placed->position);
      }
    }
    if (box.empty()) {
      return;
    }
    const Vec3 pivot = pivotAt(box.center(), settings);
    drag_ = Drag{.pivot = pivot, .transform = {.position = pivot}};
  }
  Transform transform = drag_->transform;
  const HandleResult result =
      Gizmos::transformHandle("selection", transform, settings.handle_mode, false, handleSnap(settings));
  const bool started = !drag_->brushes.empty() || !drag_->entities.empty();
  if (result.changed) {
    if (!started) {
      for (const MapItem item : context.selection()) {
        if (item.kind == MapItem::Kind::Brush) {
          drag_->brushes.emplace_back(item.index, document.brushes[item.index]);
        } else if (const Transform *placed = context.scene().transform(item.index)) {
          drag_->entities.emplace_back(item.index, *placed);
        }
      }
    }
    drag_->transform = transform;
    const Vec3 pivot = drag_->pivot;
    for (const auto &[index, start] : drag_->brushes) {
      world::Brush brush = start;
      world::transform(brush, pivot, transform, settings.texture_lock);
      document.brushes[index] = std::move(brush);
    }
    const std::string_view component = ecs::componentName<Transform>();
    for (const auto &[index, start] : drag_->entities) {
      Placement &placement = document.entities[index];
      setOverride(placement, component, "position", jsonOf(moved(start.position, pivot, transform)));
      if (settings.handle_mode == HandleMode::Rotate) {
        setOverride(placement, component, "rotation", jsonOf(normalize(transform.rotation * start.rotation)));
      } else if (settings.handle_mode == HandleMode::Scale) {
        setOverride(placement, component, "scale", jsonOf(start.scale * transform.scale));
      }
    }
  }
  if (result.finished || (!result.changed && !started)) {
    drag_.reset();
  }
  context.edited(result.changed, result.finished);
}

void SelectTool::partsHandle(MapEditContext &context) {
  MapDocument &document = *context.document();
  const MapSettings &settings = context.settings();
  // Between drags, the handle sits at the center of every vertex the parts
  // use, each counted once.
  if (!drag_) {
    Vec3 sum;
    size_t count = 0;
    std::vector<std::pair<size_t, uint32_t>> seen;
    for (const BrushPart &part : context.selectedParts()) {
      for (const uint32_t vertex : part.vertices) {
        if (std::ranges::find(seen, std::pair(part.brush, vertex)) == seen.end()) {
          seen.emplace_back(part.brush, vertex);
          sum += document.brushes[part.brush].vertices[vertex];
          ++count;
        }
      }
    }
    if (count == 0) {
      return;
    }
    const Vec3 pivot = sum / static_cast<float>(count);
    drag_ = Drag{.pivot = pivot, .transform = {.position = pivot}};
  }
  // The handle sits on the parts themselves, which needn't be on the grid,
  // so a move snaps how far they go rather than where they end up. Corners
  // on the grid stay on it.
  Transform transform = drag_->transform;
  HandleSnap snap = handleSnap(settings);
  snap.translation = 0.0f;
  const HandleResult result = Gizmos::transformHandle("parts", transform, settings.handle_mode, false, snap);
  const float grid = settings.grid_size;
  const Vec3 step = transform.position - drag_->pivot;
  transform.position = drag_->pivot + Vec3(snapped(step.x, grid), snapped(step.y, grid), snapped(step.z, grid));
  const bool started = !drag_->brushes.empty();
  bool changed = false;
  if (result.changed) {
    if (!started) {
      drag_->parts = context.selectedParts();
      for (const BrushPart &part : drag_->parts) {
        if (std::ranges::find(drag_->brushes, part.brush, &std::pair<size_t, world::Brush>::first) == drag_->brushes.end()) {
          drag_->brushes.emplace_back(part.brush, document.brushes[part.brush]);
        }
      }
    }
    // Every brush or none, so a refused step leaves them all at the last one
    // that worked.
    std::vector<world::Reshaped> shapes;
    for (const auto &[index, start] : drag_->brushes) {
      std::vector<uint32_t> vertices;
      for (const BrushPart &part : drag_->parts) {
        if (part.brush == index) {
          vertices.insert(vertices.end(), part.vertices.begin(), part.vertices.end());
        }
      }
      std::optional<world::Reshaped> shape =
          world::transformVertices(start, vertices, drag_->pivot, transform, settings.texture_lock);
      if (!shape) {
        break;
      }
      shapes.push_back(std::move(*shape));
    }
    if (shapes.size() == drag_->brushes.size()) {
      drag_->transform = transform;
      std::vector<ReshapedBrush> reshaped;
      for (size_t at = 0; at < shapes.size(); ++at) {
        const size_t index = drag_->brushes[at].first;
        document.brushes[index] = shapes[at].brush;
        reshaped.emplace_back(index, &shapes[at]);
      }
      context.selectParts(partsAfter(drag_->parts, document, reshaped));
      changed = true;
    }
  }
  if (result.finished || (!result.changed && !started)) {
    drag_.reset();
  }
  context.edited(changed, result.finished);
}

} // namespace strafe::editor
