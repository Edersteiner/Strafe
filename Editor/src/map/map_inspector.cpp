#include "map/map_inspector.h"

#include "core/entity_definitions.h"
#include "core/project.h"
#include "map/map_edit_context.h"
#include "ui/widgets/inspector.h"

#include "strafe/core/json.h"
#include "strafe/game_data.h"
#include "strafe/ui/widgets/text.h"

#include <imgui.h>
#include <imgui_stdlib.h>

#include <cfloat>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace strafe::editor {

namespace {

void inspectMap(MapEditContext &context, MapDocument &document) {
  ui::heading(std::filesystem::path(context.path()).filename().string(), context.path());
  ImGui::Spacing();
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted("Name");
  ImGui::SameLine();
  ImGui::SetNextItemWidth(-FLT_MIN);
  const bool changed = ImGui::InputText("##name", &document.name);
  context.edited(changed, ImGui::IsItemDeactivatedAfterEdit());
}

void inspectBrush(MapEditContext &context, const Project &project, world::Brush &brush, size_t index) {
  ui::heading(brushLabel(brush, index));
  ImGui::Spacing();
  json::Value value = jsonOf(brush);
  const InspectResult result = inspect("brush", project.game_data, reflect::typeName<world::Brush>(), value);
  if (result.changed) {
    const std::optional<std::string> text = json::toString(value);
    if (std::optional<world::Brush> read = text ? json::fromString<world::Brush>(*text) : std::nullopt) {
      brush = *read;
    }
  }
  context.edited(result.changed, result.finished);
}

// A header for each of the definition's components that exposes fields, with
// the definition's values as the base that overrides go over.
void inspectEntity(MapEditContext &context, const Project &project, Placement &placement, size_t index) {
  const MapScene &scene = context.scene();
  ui::heading(scene.name(index), placement.entity);
  ImGui::Spacing();
  const json::Value *definition = context.definition(project, placement.entity);
  const json::Value::Object *components = definition != nullptr ? componentsOf(*definition) : nullptr;
  if (components == nullptr) {
    ui::textMuted("Its definition can't be read, see the editor log");
    return;
  }
  if (scene.transform(index) == nullptr) {
    ui::textHelp("This entity has no transform.");
  }

  // Reported once every component is written, so the undo step holds all of it.
  InspectResult result;
  bool exposes_any = false;
  for (const json::Value::Member &member : *components) {
    const gamedata::Component *known = project.findComponent(member.key);
    const bool all = alwaysExposed(member.key);
    const std::vector<std::string> exposed = all ? std::vector<std::string>{} : exposedFields(*definition, member.key);
    if (known == nullptr || (!all && exposed.empty())) {
      continue;
    }
    exposes_any = true;
    ImGui::PushID(member.key.c_str());
    const std::string label = std::string(shortName(member.key)) + "###header";
    const bool open = ImGui::CollapsingHeader(label.c_str(), ImGuiTreeNodeFlags_DefaultOpen);
    ImGui::SetItemTooltip("%s", member.key.c_str());
    if (open) {
      const json::Value base = overlay(known->default_value, member.value);
      const json::Value *own = placement.overrides.find(member.key);
      json::Value values = own != nullptr ? *own : json::Value{json::Value::Object{}};
      const InspectResult edit = inspect(
          "values", project.game_data, member.key, values, {.base = &base, .exposed_only = all ? nullptr : &exposed});
      if (edit.changed) {
        setOverrides(placement, member.key, std::move(values));
      }
      result |= edit;
      ImGui::Spacing();
    }
    ImGui::PopID();
  }
  if (!exposes_any) {
    ui::textMuted("Its definition exposes nothing for a map to change.");
  }
  context.edited(result.changed, result.finished);
}

} // namespace

void drawMapInspector(MapEditContext &context, const Project &project) {
  MapDocument *document = context.document();
  if (document == nullptr) {
    return;
  }
  const std::optional<MapItem> &selection = context.selection();
  if (!selection || !contains(*document, *selection)) {
    inspectMap(context, *document);
  } else if (selection->kind == MapItem::Kind::Brush) {
    inspectBrush(context, project, document->brushes[selection->index], selection->index);
  } else {
    inspectEntity(context, project, document->entities[selection->index], selection->index);
  }
}

} // namespace strafe::editor
