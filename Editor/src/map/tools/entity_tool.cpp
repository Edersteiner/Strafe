#include "map/tools/entity_tool.h"

#include "core/folders.h"
#include "core/project.h"
#include "map/map_edit_context.h"
#include "map/picking.h"

#include "strafe/core/types/transform.h"
#include "strafe/core/types/vec4.h"
#include "strafe/ecs/pool.h"
#include "strafe/game_data.h"
#include "strafe/gizmos.h"
#include "strafe/ui/icons.h"
#include "strafe/ui/theme.h"
#include "strafe/ui/widgets/text.h"

#include <imgui.h>

#include <array>
#include <cfloat>
#include <cmath>
#include <string_view>

namespace strafe::editor {

namespace {

constexpr std::array<std::string_view, 1> kEntityExtensions{".entity"};

constexpr ImVec4 kGhostAccent = ui::color(ui::Color::Accent, 0.7f);
// The box where a click would place the entity.
constexpr Vec4 kGhostColor{kGhostAccent.x, kGhostAccent.y, kGhostAccent.z, kGhostAccent.w};

float snapped(float value, float grid) { return grid > 0.0f ? std::round(value / grid) * grid : value; }

// Where the entity's origin goes for its box to rest against the hit surface.
Vec3 restingPosition(const SurfaceHit &hit, const Transform &own, const OrientedBox &box, float grid) {
  // How far the turned box reaches from its center along each world axis.
  Vec3 reach;
  for (const Vec3 axis : {Vec3(1.0f, 0.0f, 0.0f), Vec3(0.0f, 1.0f, 0.0f), Vec3(0.0f, 0.0f, 1.0f)}) {
    const Vec3 side = box.transform.rotation * (axis * box.half_size * box.transform.scale);
    reach += Vec3(std::abs(side.x), std::abs(side.y), std::abs(side.z));
  }
  const Vec3 center_offset = box.transform.position - own.position;
  const Vec3 normal = mainAxis(hit.normal);
  const Vec3 along{snapped(hit.point.x, grid), snapped(hit.point.y, grid), snapped(hit.point.z, grid)};
  const Vec3 against = hit.point + (normal * reach) - center_offset;
  // One on the normal's axis and zero on the others.
  const Vec3 across = normal * normal;
  return (along * (Vec3(1.0f) - across)) + (against * across);
}

} // namespace

const char *EntityTool::icon() const { return ui::icon::kPlace; }

void EntityTool::drawSettings(MapEditContext & /*context*/, const Project &project) {
  ImGui::AlignTextToFramePadding();
  ui::textMuted("Entity");
  ImGui::SameLine();
  ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14.0f);
  const char *preview = entity_.empty() ? "Choose one to place" : entity_.c_str();
  if (ImGui::BeginCombo("##entity", preview, ImGuiComboFlags_HeightLarge)) {
    if (ImGui::IsWindowAppearing()) {
      files_ = findFiles(kEntityExtensions);
      filter_.Clear();
      ImGui::SetKeyboardFocusHere();
    }
    filter_.Draw("##filter", -FLT_MIN);
    const auto option = [&](const std::string &path) {
      if (filter_.PassFilter(path.c_str()) && ImGui::Selectable(path.c_str(), path == entity_)) {
        entity_ = path;
      }
    };
    for (const gamedata::BuiltinEntity &builtin : project.game_data.builtin_entities) {
      option(builtin.path);
    }
    if (!files_.empty()) {
      ImGui::Separator();
    }
    for (const std::string &file : files_) {
      option(file);
    }
    ImGui::EndCombo();
  }
  ImGui::SetItemTooltip("The entity definition a click places");
}

void EntityTool::updatePreview(MapEditContext &context, const Project &project) {
  if (previewed_ == entity_) {
    return;
  }
  preview_document_.entities = {Placement{.entity = entity_}};
  context.spawn(preview_, preview_document_, project);
  previewed_ = entity_;
}

void EntityTool::updateViewport(MapEditContext &context, const Project &project, const ViewportInput &input) {
  const MapDocument *document = context.document();
  if (document == nullptr || entity_.empty() || !input.hovered) {
    return;
  }
  updatePreview(context, project);
  if (!preview_.valid(0)) {
    return;
  }
  const Transform *own = preview_.transform(0);
  if (own == nullptr) {
    if (input.clicked) {
      place(context, std::nullopt);
    }
    return;
  }

  const std::optional<SurfaceHit> hit = hitSurface(*document, input.ray);
  const std::optional<OrientedBox> box = preview_.bounds(0);
  if (!hit || !box) {
    return;
  }
  const Vec3 position = restingPosition(*hit, *own, *box, context.settings().grid_size);
  Transform ghost = box->transform;
  ghost.position += position - own->position;
  Gizmos::box(ghost, box->half_size, {.color = kGhostColor, .thickness = 1.5f});
  if (input.clicked) {
    place(context, position);
  }
}

void EntityTool::place(MapEditContext &context, std::optional<Vec3> position) const {
  MapDocument &document = *context.document();
  Placement &placement = document.entities.emplace_back(Placement{.entity = entity_});
  if (position) {
    setOverride(placement, ecs::componentName<Transform>(), "position", jsonOf(*position));
  }
  context.select(MapItem{.kind = MapItem::Kind::Entity, .index = document.entities.size() - 1});
  context.edited(true, true);
}

} // namespace strafe::editor
