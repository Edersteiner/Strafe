#include "map/tools/brush_tool.h"

#include "core/folders.h"
#include "map/map_edit_context.h"
#include "map/picking.h"

#include "strafe/core/types/vec4.h"
#include "strafe/gizmos.h"
#include "strafe/resources.h"
#include "strafe/ui/icons.h"
#include "strafe/ui/theme.h"

#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <filesystem>

namespace strafe::editor {

namespace {

constexpr ImVec4 kGhostAccent = ui::color(ui::Color::Accent, 0.7f);
constexpr Vec4 kGhostColor{kGhostAccent.x, kGhostAccent.y, kGhostAccent.z, kGhostAccent.w};
constexpr float kParallel = 1e-6f;
// Metres one repeat of a new face's texture covers.
constexpr float kTextureScale = 2.0f;

float snapped(float value, float grid) { return grid > 0.0f ? std::round(value / grid) * grid : value; }

// Snapped on every axis but normal's, which is along a world axis.
Vec3 snappedAcross(Vec3 point, Vec3 normal, float grid) {
  const Vec3 across = normal * normal;
  const Vec3 snapped_point{snapped(point.x, grid), snapped(point.y, grid), snapped(point.z, grid)};
  return (snapped_point * (Vec3(1.0f) - across)) + (point * across);
}

Vec3 componentMin(Vec3 a, Vec3 b) { return {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)}; }
Vec3 componentMax(Vec3 a, Vec3 b) { return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)}; }

} // namespace

const char *BrushTool::icon() const { return ui::icon::kBrush; }

void BrushTool::drawSettings(MapEditContext & /*context*/, const Project & /*project*/) {
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted("Material");
  ImGui::SameLine();
  ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14.0f);
  const std::string preview = material_.empty() ? "None" : std::filesystem::path(material_).filename().string();
  if (ImGui::BeginCombo("##material", preview.c_str(), ImGuiComboFlags_HeightLarge)) {
    if (ImGui::IsWindowAppearing()) {
      files_ = findFiles(resources::Traits<resources::Material>::kExtensions);
      filter_.Clear();
      ImGui::SetKeyboardFocusHere();
    }
    filter_.Draw("##filter", -FLT_MIN);
    if (ImGui::Selectable("None", material_.empty())) {
      material_.clear();
    }
    for (const std::string &file : files_) {
      if (filter_.PassFilter(file.c_str()) && ImGui::Selectable(file.c_str(), file == material_)) {
        material_ = file;
      }
    }
    ImGui::EndCombo();
  }
  ImGui::SetItemTooltip("%s", material_.empty() ? "The material of a new brush's faces" : material_.c_str());
}

void BrushTool::updateViewport(MapEditContext &context, const Project & /*project*/, const ViewportInput &input) {
  if (context.document() == nullptr) {
    return;
  }
  const float grid = context.settings().grid_size;
  if (stage_ != Stage::Idle && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
    stage_ = Stage::Idle;
    return;
  }

  switch (stage_) {
  case Stage::Idle: {
    if (!input.hovered) {
      return;
    }
    const std::optional<SurfaceHit> hit = hitSurface(*context.document(), input.ray);
    if (!hit) {
      return;
    }
    const Vec3 normal = mainAxis(hit->normal);
    const Vec3 point = snappedAcross(hit->point, normal, grid);
    Gizmos::point(point, {.color = kGhostColor, .thickness = 6.0f});
    if (input.clicked) {
      stage_ = Stage::Spanning;
      normal_ = normal;
      anchor_ = point;
      corner_ = point;
    }
    break;
  }
  case Stage::Spanning: {
    if (const std::optional<Vec3> point = onPlane(input.ray, grid)) {
      corner_ = *point;
    }
    if (!input.held) {
      // The base needs some width on both axes across the normal.
      const Vec3 span = (corner_ - anchor_) * (Vec3(1.0f) - (normal_ * normal_));
      const int sides = (span.x != 0.0f ? 1 : 0) + (span.y != 0.0f ? 1 : 0) + (span.z != 0.0f ? 1 : 0);
      stage_ = sides == 2 ? Stage::Raising : Stage::Idle;
      height_ = grid;
    }
    break;
  }
  case Stage::Raising: {
    // The height is where the ray passes closest to the line rising from the
    // base's center along the normal.
    const Vec3 center = (anchor_ + corner_) * 0.5f;
    const Vec3 to_center = center - input.ray.origin;
    const float along = dot(normal_, input.ray.direction);
    const float denominator = 1.0f - (along * along);
    if (denominator > kParallel) {
      const float distance =
          ((along * dot(input.ray.direction, to_center)) - dot(normal_, to_center)) / denominator;
      const float height = snapped(distance, grid);
      if (height != 0.0f) {
        height_ = height;
      }
    }
    if (input.clicked) {
      add(context);
      stage_ = Stage::Idle;
      return;
    }
    break;
  }
  }
  if (stage_ != Stage::Idle) {
    const world::BrushBounds ghost = box();
    Gizmos::box(ghost.min, ghost.max, {.color = kGhostColor, .thickness = 1.5f});
  }
}

std::optional<Vec3> BrushTool::onPlane(const Ray &ray, float grid) const {
  const float facing = dot(ray.direction, normal_);
  if (std::abs(facing) < kParallel) {
    return std::nullopt;
  }
  const float plane = dot(anchor_, normal_);
  const float distance = (plane - dot(ray.origin, normal_)) / facing;
  if (distance <= 0.0f) {
    return std::nullopt;
  }
  const Vec3 point = snappedAcross(ray.at(distance), normal_, grid);
  // Exactly on the plane, which the ray only reaches up to rounding.
  return point - (normal_ * (dot(point, normal_) - plane));
}

world::BrushBounds BrushTool::box() const {
  const Vec3 top = corner_ + (normal_ * height_);
  return {.min = componentMin(anchor_, top), .max = componentMax(anchor_, top)};
}

void BrushTool::add(MapEditContext &context) {
  MapDocument &document = *context.document();
  const MaterialHandle material =
      material_.empty() ? MaterialHandle{} : Resources::load<resources::Material>(material_);
  const world::BrushBounds bounds = box();
  document.brushes.push_back(world::boxBrush(bounds.min, bounds.max, material, Vec2(kTextureScale)));
  context.select(MapItem{.kind = MapItem::Kind::Brush, .index = document.brushes.size() - 1});
  context.edited(true, true);
}

} // namespace strafe::editor
