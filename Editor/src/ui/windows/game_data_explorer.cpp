#include "game_data_explorer.h"

#include "strafe/core/json.h"
#include "strafe/core/json_value.h"
#include "strafe/core/reflect.h"
#include "strafe/core/type_registry.h"
#include "strafe/core/utils.h"
#include "strafe/ecs/system.h"
#include "strafe/game_data.h"
#include "strafe/ui/widgets/lists.h"
#include "strafe/ui/widgets/tabs.h"
#include "strafe/ui/widgets/text.h"

#include <imgui.h>

#include <array>
#include <cfloat>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>

namespace strafe::editor {

namespace {

constexpr std::array kOrigins{reflect::Origin::Game, reflect::Origin::Engine};
constexpr std::array kKinds{
    reflect::TypeKind::Record, reflect::TypeKind::Enum,  reflect::TypeKind::Handle,  reflect::TypeKind::Optional,
    reflect::TypeKind::Vector, reflect::TypeKind::Array, reflect::TypeKind::Builtin,
};

} // namespace

void GameDataExplorer::draw(const std::optional<Project> &project) {
  if (!open) {
    return;
  }
  if (ImGui::Begin("Gamedata Explorer", &open)) {
    if (!project) {
      ui::textMuted("No project open");
    } else if (ui::beginTabs("sections")) {
      if (beginTab("Components", Tab::Components)) {
        drawComponents(*project);
        ui::endTab();
      }
      if (beginTab("Types", Tab::Types)) {
        drawTypes(*project);
        ui::endTab();
      }
      if (beginTab("Built-in Entities", Tab::BuiltinEntities)) {
        drawBuiltinEntities(*project);
        ui::endTab();
      }
      if (beginTab("Systems", Tab::Systems)) {
        drawSystems(*project);
        ui::endTab();
      }
      ui::endTabs();
    }
  }
  ImGui::End();
}

bool GameDataExplorer::beginTab(const char *label, Tab tab) {
  ImGuiTabItemFlags flags = ImGuiTabItemFlags_None;
  if (pending_tab_ == tab) {
    flags |= ImGuiTabItemFlags_SetSelected;
    pending_tab_.reset();
  }
  return ui::beginTab(label, flags);
}

void GameDataExplorer::drawComponents(const Project &project) {
  if (ui::beginSidePanel("components")) {
    component_filter_.Draw("##filter", -FLT_MIN);
    for (const reflect::Origin origin : kOrigins) {
      ImGui::SeparatorText(reflect::enumLabel(origin).c_str());
      for (const gamedata::Component &component : project.game_data.components) {
        if (component.origin == origin && component_filter_.PassFilter(component.name.c_str()) &&
            ui::selectableWithNote(component.name.c_str(), "", component.name == selected_component_)) {
          selected_component_ = component.name;
        }
      }
    }
  }
  ui::endSidePanel();

  if (ImGui::BeginChild("component")) {
    const gamedata::Component *component = project.findComponent(selected_component_);
    const gamedata::Type *type = project.findType(selected_component_);
    if (component == nullptr || type == nullptr) {
      ui::textMuted("Select a component");
    } else {
      ui::heading(component->name, "component, " + reflect::lowerEnumLabel(component->origin));
      ui::textHelp(type->help);
      ImGui::Spacing();
      drawRecord(project, *type, component);
    }
  }
  ImGui::EndChild();
}

void GameDataExplorer::drawTypes(const Project &project) {
  if (ui::beginSidePanel("types")) {
    type_filter_.Draw("##filter", -FLT_MIN);
    for (const reflect::Origin origin : kOrigins) {
      ImGui::SeparatorText(reflect::enumLabel(origin).c_str());
      for (const reflect::TypeKind kind : kKinds) {
        for (const gamedata::Type &type : project.game_data.types) {
          if (type.origin == origin && type.kind == kind && type_filter_.PassFilter(type.name.c_str()) &&
              ui::selectableWithNote(
                  type.name.c_str(), reflect::lowerEnumLabel(type.kind), type.name == selected_type_)) {
            selected_type_ = type.name;
          }
        }
      }
    }
  }
  ui::endSidePanel();

  if (ImGui::BeginChild("type")) {
    if (const gamedata::Type *type = project.findType(selected_type_)) {
      drawType(project, *type);
    } else {
      ui::textMuted("Select a type");
    }
  }
  ImGui::EndChild();
}

void GameDataExplorer::drawType(const Project &project, const gamedata::Type &type) {
  ui::heading(type.name, reflect::lowerEnumLabel(type.kind) + ", " + reflect::lowerEnumLabel(type.origin));
  ui::textHelp(type.help);
  if (!type.file_extension.empty()) {
    ui::textMuted("Saved on its own as ." + type.file_extension + " files");
  }
  ImGui::Spacing();

  switch (type.kind) {
  case reflect::TypeKind::Record:
    drawRecord(project, type, project.findComponent(type.name));
    break;
  case reflect::TypeKind::Enum:
    if (ImGui::BeginTable("enumerators", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV)) {
      ImGui::TableSetupColumn("Name");
      ImGui::TableSetupColumn("Value");
      ImGui::TableSetupColumn("Help");
      ImGui::TableHeadersRow();
      for (const gamedata::Enumerator &enumerator : type.enumerators) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(enumerator.name.c_str());
        ImGui::TableNextColumn();
        ImGui::Text("%lld", static_cast<long long>(enumerator.value));
        ImGui::TableNextColumn();
        ui::textHelp(enumerator.help);
      }
      ImGui::EndTable();
    }
    break;
  case reflect::TypeKind::Handle:
    ImGui::Text("Refers to a %s, saved as its path", type.resource.c_str());
    break;
  case reflect::TypeKind::Array:
    ImGui::Text("Holds %llu of", static_cast<unsigned long long>(type.count));
    ImGui::SameLine();
    typeLink(project, type.element);
    break;
  case reflect::TypeKind::Optional:
  case reflect::TypeKind::Vector:
    ImGui::TextUnformatted(type.kind == reflect::TypeKind::Optional ? "Holds one or no" : "Holds any number of");
    ImGui::SameLine();
    typeLink(project, type.element);
    break;
  case reflect::TypeKind::Builtin:
    ui::textMuted("Built into the engine's reflection");
    break;
  }
}

void GameDataExplorer::drawRecord(
    const Project &project, const gamedata::Type &type, const gamedata::Component *component) {
  if (type.fields.empty()) {
    ui::textMuted("No fields");
    return;
  }
  const int columns = component != nullptr ? 4 : 3;
  if (ImGui::BeginTable("fields", columns, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV)) {
    ImGui::TableSetupColumn("Field");
    ImGui::TableSetupColumn("Type");
    if (component != nullptr) {
      ImGui::TableSetupColumn("Default");
    }
    ImGui::TableSetupColumn("Help");
    ImGui::TableHeadersRow();
    for (const gamedata::Field &field : type.fields) {
      ImGui::PushID(field.name.c_str());
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      ImGui::TextUnformatted(field.name.c_str());
      ImGui::TableNextColumn();
      typeLink(project, field.type);
      if (component != nullptr) {
        ImGui::TableNextColumn();
        if (const json::Value *value = component->default_value.find(field.name)) {
          ImGui::TextUnformatted(json::toString(*value).value_or("?").c_str());
        }
      }
      ImGui::TableNextColumn();
      if (field.state) {
        ui::textMuted("State: set by the game while it runs, and kept by saves.");
      }
      ui::textHelp(field.help);
      ImGui::PopID();
    }
    ImGui::EndTable();
  }
}

void GameDataExplorer::typeLink(const Project &project, const std::string &name) {
  if (name.empty()) {
    ui::textMuted("not described");
    return;
  }
  if (project.findType(name) == nullptr) {
    ui::textMuted(name);
  } else if (ImGui::TextLink(name.c_str())) {
    selected_type_ = name;
    pending_tab_ = Tab::Types;
  }
}

void GameDataExplorer::drawBuiltinEntities(const Project &project) {
  if (ui::beginSidePanel("entities")) {
    for (const gamedata::BuiltinEntity &entity : project.game_data.builtin_entities) {
      if (ui::selectableWithNote(entity.path.c_str(), "", entity.path == selected_entity_)) {
        selected_entity_ = entity.path;
      }
    }
  }
  ui::endSidePanel();

  if (ImGui::BeginChild("entity")) {
    const gamedata::BuiltinEntity *selected = nullptr;
    for (const gamedata::BuiltinEntity &entity : project.game_data.builtin_entities) {
      if (entity.path == selected_entity_) {
        selected = &entity;
      }
    }
    const json::Value *components = selected != nullptr ? selected->definition.find("components") : nullptr;
    const auto *members = components != nullptr ? std::get_if<json::Value::Object>(&components->data) : nullptr;
    if (selected == nullptr) {
      ui::textMuted("Select a built-in entity");
    } else {
      ui::heading(selected->path, "built-in entity definition");
      ui::textMuted("Values left out take the component's default.");
      ImGui::Spacing();
      if (members != nullptr &&
          ImGui::BeginTable("components", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV)) {
        ImGui::TableSetupColumn("Component");
        ImGui::TableSetupColumn("Values");
        ImGui::TableHeadersRow();
        for (const json::Value::Member &member : *members) {
          ImGui::PushID(member.key.c_str());
          ImGui::TableNextRow();
          ImGui::TableNextColumn();
          typeLink(project, member.key);
          ImGui::TableNextColumn();
          ImGui::TextUnformatted(json::toString(member.value).value_or("?").c_str());
          ImGui::PopID();
        }
        ImGui::EndTable();
      }
    }
  }
  ImGui::EndChild();
}

void GameDataExplorer::drawSystems(const Project &project) {
  for (const ecs::Stage stage : {ecs::Stage::Update, ecs::Stage::Render}) {
    ImGui::SeparatorText(reflect::enumLabel(stage).c_str());
    ImGui::PushID(static_cast<int>(stage));
    constexpr ImGuiTableFlags kFlags =
        ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable;
    if (ImGui::BeginTable("systems", 6, kFlags)) {
      ImGui::TableSetupColumn("System");
      ImGui::TableSetupColumn("Origin");
      ImGui::TableSetupColumn("Reads");
      ImGui::TableSetupColumn("Writes");
      ImGui::TableSetupColumn("Order");
      ImGui::TableSetupColumn("Source");
      ImGui::TableHeadersRow();
      for (const gamedata::System &system : project.game_data.systems) {
        if (system.stage != stage) {
          continue;
        }
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(system.name.c_str());
        if (!system.help.empty() && ImGui::IsItemHovered()) {
          ImGui::SetTooltip("%s", system.help.c_str());
        }
        ImGui::TableNextColumn();
        ui::textMuted(reflect::lowerEnumLabel(system.origin));
        ImGui::TableNextColumn();
        ImGui::TextUnformatted((system.reads.empty() ? "-" : utils::join(system.reads)).c_str());
        ImGui::TableNextColumn();
        ImGui::TextUnformatted((system.writes.empty() ? "-" : utils::join(system.writes)).c_str());
        ImGui::TableNextColumn();
        std::string order;
        if (!system.after.empty()) {
          order += "after " + utils::join(system.after);
        }
        if (!system.before.empty()) {
          order += (order.empty() ? "before " : "; before ") + utils::join(system.before);
        }
        ui::textMuted(order.empty() ? "-" : order);
        ImGui::TableNextColumn();
        ui::textMuted(system.source);
      }
      ImGui::EndTable();
    }
    ImGui::PopID();
  }
}

} // namespace strafe::editor
