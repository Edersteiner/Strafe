#include "entity_view.h"

#include "core/project.h"
#include "editor_app.h"
#include "ui/widgets/inspector.h"

#include "strafe/components/rendering/mesh_renderer.h"
#include "strafe/core/json.h"
#include "strafe/core/json_value.h"
#include "strafe/core/log.h"
#include "strafe/core/reflect.h"
#include "strafe/core/type_registry.h"
#include "strafe/core/types/transform.h"
#include "strafe/core/types/vec3.h"
#include "strafe/core/utils.h"
#include "strafe/ecs/component_registry.h"
#include "strafe/ecs/pool.h"
#include "strafe/ecs/system.h"
#include "strafe/engine.h"
#include "strafe/game_data.h"
#include "strafe/gizmos.h"
#include "strafe/renderer.h"
#include "strafe/resources.h"
#include "strafe/ui/icons.h"
#include "strafe/ui/theme.h"
#include "strafe/ui/widgets/buttons.h"
#include "strafe/ui/widgets/scene_view.h"
#include "strafe/ui/widgets/text.h"

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cfloat>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace strafe::editor {

namespace {

constexpr const char *kReloadPopup = "reload";

constexpr ImVec4 kBoundsAccent = ui::color(ui::Color::Accent, 0.6f);
constexpr Vec4 kBoundsColor{kBoundsAccent.x, kBoundsAccent.y, kBoundsAccent.z, kBoundsAccent.w};

constexpr float kAxesBoundsFraction = 0.25f;
constexpr float kMinAxesLength = 0.25f;
constexpr float kAxesLength = 0.1f;

const json::Value::Object *componentsOf(const json::Value &definition) {
  const json::Value *components = definition.find("components");
  return components != nullptr ? std::get_if<json::Value::Object>(&components->data) : nullptr;
}

// Adds an empty "components" when there's none, so one can be added.
json::Value::Object &componentsOf(json::Value &definition) {
  if (!std::holds_alternative<json::Value::Object>(definition.data)) {
    definition.data = json::Value::Object{};
  }
  json::Value *components = definition.find("components");
  if (components == nullptr) {
    auto &members = std::get<json::Value::Object>(definition.data);
    members.push_back({.key = "components", .value = {json::Value::Object{}}});
    components = &members.back().value;
  }
  if (!std::holds_alternative<json::Value::Object>(components->data)) {
    components->data = json::Value::Object{};
  }
  return std::get<json::Value::Object>(components->data);
}

// The fields of a component that the definition exposes to maps.
std::vector<std::string> exposedFields(const json::Value &definition, std::string_view component) {
  std::vector<std::string> fields;
  const json::Value *exposed = definition.find("exposed");
  const json::Value *listed = exposed != nullptr ? exposed->find(component) : nullptr;
  if (const auto *names = listed != nullptr ? std::get_if<json::Value::Array>(&listed->data) : nullptr) {
    for (const json::Value &name : *names) {
      if (const auto *text = std::get_if<std::string>(&name.data)) {
        fields.push_back(*text);
      }
    }
  }
  return fields;
}

// Replaces the component's exposed fields, leaving out what's empty so a
// definition that exposes nothing has no "exposed".
void setExposedFields(json::Value &definition, std::string_view component, const std::vector<std::string> &fields) {
  auto *members = std::get_if<json::Value::Object>(&definition.data);
  if (members == nullptr) {
    return;
  }
  json::Value *exposed = definition.find("exposed");
  if (exposed == nullptr || !std::holds_alternative<json::Value::Object>(exposed->data)) {
    if (fields.empty()) {
      return;
    }
    std::erase_if(*members, [](const json::Value::Member &member) { return member.key == "exposed"; });
    members->push_back({.key = "exposed", .value = {json::Value::Object{}}});
    exposed = &members->back().value;
  }
  auto &components = std::get<json::Value::Object>(exposed->data);
  std::erase_if(components, [&](const json::Value::Member &member) { return member.key == component; });
  if (!fields.empty()) {
    json::Value::Array names;
    for (const std::string &field : fields) {
      names.push_back({field});
    }
    components.push_back({.key = std::string(component), .value = {std::move(names)}});
  }
  if (components.empty()) {
    std::erase_if(*members, [](const json::Value::Member &member) { return member.key == "exposed"; });
  }
}

// "strafe::Transform" as "Transform". The file and tooltips keep the full name.
std::string_view shortName(std::string_view name) {
  const size_t colons = name.rfind("::");
  return colons == std::string_view::npos ? name : name.substr(colons + 2);
}

std::string_view originNote(const gamedata::Component *component) {
  if (component == nullptr) {
    return "not in the game data";
  }
  return component->origin == reflect::Origin::Engine ? "engine" : "game, not previewed";
}

} // namespace

EntityView::EntityView(EditorApp &app, std::string path)
    : app_(app), path_(std::move(path)), key_(keyOf(path_)), view_id_{ImHashStr(key_.c_str())} {
  load();
}

std::string EntityView::title() const { return std::filesystem::path(path_).filename().string(); }

void EntityView::load() {
  definition_ = std::nullopt;
  if (const std::optional<std::string> text = json::detail::readText(utils::contentPath(path_))) {
    definition_ = json::fromString<json::Value>(*text, path_);
  }
  revision_ = saved_revision_ = ++next_revision_;
  committed_ = {.definition = definition_.value_or(json::Value{}), .revision = revision_};
  undo_.clear();
  redo_.clear();

  buildPreview(true);
}

bool EntityView::save() {
  if (!definition_) {
    return false;
  }
  const std::optional<std::string> text = json::toString(*definition_);
  if (!text || !json::detail::writeText(utils::contentPath(path_), *text)) {
    log::error("{}: couldn't save the entity definition", path_);
    return false;
  }
  saved_revision_ = revision_;
  log::info("Saved {}", path_);
  return true;
}

void EntityView::buildPreview(bool frame) {
  preview_.clear();
  preview_entity_ = {};
  preview_bounds_ = std::nullopt;
  const json::Value::Object *components = definition_ ? componentsOf(std::as_const(*definition_)) : nullptr;
  if (components == nullptr) {
    return;
  }
  const ecs::Entity entity = preview_.create();
  preview_entity_ = entity;
  for (const json::Value::Member &member : *components) {
    const ecs::ComponentDesc *component = Engine::components().find(member.key);
    if (component == nullptr) {
      continue;
    }
    const std::optional<std::string> text = json::toString(member.value);
    json::detail::InputDocument document(path_ + ": " + member.key);
    if (text && document.parse(*text)) {
      component->read(document.root(), preview_.pool(*component).getOrAdd(entity));
    }
  }
  // Without one, nothing would draw a MeshRenderer.
  if (preview_.tryGet<Transform>(entity) == nullptr) {
    preview_.add<Transform>(entity);
  }
  if (const MeshRenderer *mesh_renderer = preview_.tryGet<MeshRenderer>(entity)) {
    preview_bounds_ = Renderer::meshBounds(Resources::get(mesh_renderer->mesh));
  }
  if (frame && preview_bounds_) {
    const Transform &transform = *preview_.tryGet<Transform>(entity);
    // Rotation is left out, which a sphere around the box doesn't need.
    const Vec3 center = transform.position + (preview_bounds_->center() * transform.scale);
    camera_.frame(center, length(preview_bounds_->size() * transform.scale) * 0.5f);
  }
}

void EntityView::edited(const InspectResult &result) {
  if (result.changed) {
    // One new revision per edit, however many frames it takes.
    if (revision_ == committed_.revision) {
      revision_ = ++next_revision_;
    }
    buildPreview();
  }
  if (result.finished && definition_ && revision_ != committed_.revision) {
    undo_.push_back(std::move(committed_));
    committed_ = {.definition = *definition_, .revision = revision_};
    redo_.clear();
  }
}

void EntityView::undo() {
  if (undo_.empty() || !definition_) {
    return;
  }
  redo_.push_back(std::move(committed_));
  committed_ = std::move(undo_.back());
  undo_.pop_back();
  definition_ = committed_.definition;
  revision_ = committed_.revision;
  buildPreview();
}

void EntityView::redo() {
  if (redo_.empty() || !definition_) {
    return;
  }
  undo_.push_back(std::move(committed_));
  committed_ = std::move(redo_.back());
  redo_.pop_back();
  definition_ = committed_.definition;
  revision_ = committed_.revision;
  buildPreview();
}

void EntityView::drawPanels(const ImGuiWindowClass &window_class) {
  // Only the selected view draws its panels, so these are its shortcuts alone.
  // Focused text fields take Ctrl+Z first, for their own undo.
  constexpr ImGuiInputFlags kGlobal = ImGuiInputFlags_RouteGlobal;
  if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_S, kGlobal)) {
    save();
  }
  if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Z, kGlobal)) {
    undo();
  }
  if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z, kGlobal) ||
      ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Y, kGlobal)) {
    redo();
  }
  drawComponents(window_class);
  drawViewport(window_class);
}

void EntityView::buildDefaultLayout(ImGuiID dockspace) {
  ImGui::DockBuilderRemoveNode(dockspace);
  ImGui::DockBuilderAddNode(dockspace, ImGuiDockNodeFlags_DockSpace);
  ImGui::DockBuilderSetNodeSize(dockspace, ImGui::GetMainViewport()->WorkSize);
  ImGuiID viewport = dockspace;
  const ImGuiID components = ImGui::DockBuilderSplitNode(viewport, ImGuiDir_Left, 0.3f, nullptr, &viewport);
  ImGui::DockBuilderDockWindow(panelName("Components").c_str(), components);
  ImGui::DockBuilderDockWindow(panelName("Viewport").c_str(), viewport);
  ImGui::DockBuilderFinish(dockspace);
}

void EntityView::drawViewport(const ImGuiWindowClass &window_class) {
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0.0f, 0.0f});
  const bool visible = beginPanel("Viewport", window_class);
  ImGui::PopStyleVar();
  if (visible) {
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    ui::sceneView("view", {.id = view_id_, .camera = camera_.camera()}, ImGui::GetContentRegionAvail());
    camera_.handleInput();
    // The engine's render systems draw the preview, the same ones the game runs.
    Engine::systems().run(ecs::Stage::Render, preview_, ImGui::GetIO().DeltaTime);
    drawGizmos();
    if (!preview_bounds_) {
      ImGui::SetCursorScreenPos({origin.x + 12.0f, origin.y + 10.0f});
      ui::textMuted(definition_ ? "Nothing in this definition that the engine draws" : "This file can't be read");
    }
  }
  ImGui::End();
}

void EntityView::drawGizmos() const {
  Gizmos::infiniteGrid();
  const Transform *transform = preview_entity_.valid() ? preview_.tryGet<Transform>(preview_entity_) : nullptr;
  if (transform == nullptr) {
    return;
  }
  if (preview_bounds_) {
    const Vec3 size = preview_bounds_->size() * transform->scale;
    const Transform box{
        .position = transform->position + (transform->rotation * (preview_bounds_->center() * transform->scale)),
        .rotation = transform->rotation,
        .scale = transform->scale};
    Gizmos::box(box, preview_bounds_->size() * 0.5f, {.color = kBoundsColor, .thickness = 1.5f});
  }
  // On top, since the origin is usually inside the mesh.
  Gizmos::axes(*transform, kAxesLength, {.on_top = true});
}

void EntityView::drawToolbar() {
  const ImVec2 start = ImGui::GetCursorPos();
  const float right = start.x + ImGui::GetContentRegionAvail().x;
  ui::heading(title(), path_);
  const ImVec2 below = ImGui::GetCursorPos();

  // The buttons go at the end of the title's line.
  float width = 0.0f;
  for (const char *icon : {ui::icon::kUndo, ui::icon::kRedo, ui::icon::kSave, ui::icon::kRefresh}) {
    width += ui::iconButtonWidth(icon);
  }
  ImGui::SetCursorPos({std::max(start.x, right - width), start.y});
  ImGui::BeginDisabled(undo_.empty());
  if (ui::iconButton("undo", ui::icon::kUndo, "Undo (Ctrl+Z)")) {
    undo();
  }
  ImGui::EndDisabled();
  ImGui::SameLine(0.0f, 0.0f);
  ImGui::BeginDisabled(redo_.empty());
  if (ui::iconButton("redo", ui::icon::kRedo, "Redo (Ctrl+Shift+Z)")) {
    redo();
  }
  ImGui::EndDisabled();
  ImGui::SameLine(0.0f, 0.0f);
  ImGui::BeginDisabled(!unsaved());
  if (ui::iconButton("save", ui::icon::kSave, "Save (Ctrl+S)")) {
    save();
  }
  ImGui::EndDisabled();
  ImGui::SameLine(0.0f, 0.0f);
  if (ui::iconButton("reload", ui::icon::kRefresh, "Read the file again")) {
    if (unsaved()) {
      ImGui::OpenPopup(kReloadPopup);
    } else {
      load();
    }
  }
  if (ImGui::BeginPopup(kReloadPopup)) {
    ImGui::TextUnformatted("Reading the file again loses the unsaved changes.");
    if (ImGui::Button("Discard Changes")) {
      load();
      ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel")) {
      ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
  }
  ImGui::SetCursorPos(below);
}

void EntityView::drawComponents(const ImGuiWindowClass &window_class) {
  if (!beginPanel("Components", window_class)) {
    ImGui::End();
    return;
  }
  drawToolbar();
  ImGui::Spacing();

  const std::optional<Project> &project = app_.project();
  if (!definition_ || !project) {
    ui::textMuted(definition_ ? "No project open" : "This file can't be read, see the editor log");
    ImGui::End();
    return;
  }

  json::Value &definition = *definition_;
  json::Value::Object &components = componentsOf(definition);
  std::optional<std::string> removed;
  // Written after the loop, since adding "exposed" could move components.
  std::optional<std::pair<std::string, std::vector<std::string>>> exposure_change;
  // Reported once everything is written, so the undo step holds all of it.
  InspectResult result;
  for (json::Value::Member &member : components) {
    ImGui::PushID(member.key.c_str());
    const gamedata::Component *known = project->findComponent(member.key);
    const std::string_view name = shortName(member.key);
    const std::string label = std::string(name) + "###header";

    if (known == nullptr) {
      ImGui::PushStyleColor(ImGuiCol_Text, ui::color(ui::Color::Error));
    }
    bool keep = true;
    const bool open = ImGui::CollapsingHeader(label.c_str(), &keep, ImGuiTreeNodeFlags_DefaultOpen);
    if (known == nullptr) {
      ImGui::PopStyleColor();
    }
    ImGui::SetItemTooltip("%s", member.key.c_str());
    // The note goes after the name, clipped before the close button. A framed
    // header's label starts one frame padding past the tree node spacing.
    const ImGuiStyle &style = ImGui::GetStyle();
    const ImVec2 header_min = ImGui::GetItemRectMin();
    const ImVec2 header_max = ImGui::GetItemRectMax();
    const float note_x = header_min.x + ImGui::GetTreeNodeToLabelSpacing() + style.FramePadding.x +
        ImGui::CalcTextSize(name.data(), name.data() + name.size()).x + style.ItemSpacing.x;
    const std::string_view note = originNote(known);
    ImDrawList &draw_list = *ImGui::GetWindowDrawList();
    draw_list.PushClipRect(header_min, {header_max.x - ImGui::GetFrameHeight(), header_max.y}, true);
    draw_list.AddText(
        {note_x, header_min.y + style.FramePadding.y}, ui::colorU32(ui::Color::TextMuted), note.data(),
        note.data() + note.size());
    draw_list.PopClipRect();
    if (!keep) {
      removed = member.key;
    }

    if (open) {
      if (known != nullptr) {
        std::vector<std::string> exposed = exposedFields(definition, member.key);
        // Placing an entity is what a map is for, so it can always move one.
        const Exposure exposure{.fields = &exposed, .all = member.key == ecs::componentName<Transform>()};
        const std::vector<std::string> exposed_before = exposed;
        result |= inspect(
            "values", project->game_data, member.key, member.value,
            {.base = &known->default_value, .exposure = &exposure});
        if (exposed != exposed_before) {
          exposure_change.emplace(member.key, std::move(exposed));
        }
      } else {
        ui::textMuted("The game has no such component, so it fails to read this file.");
        ImGui::PushFont(ui::monoFont(), ui::kMonoFontSize);
        ImGui::TextUnformatted(json::toString(member.value).value_or("?").c_str());
        ImGui::PopFont();
      }
      ImGui::Spacing();
    }
    ImGui::PopID();
  }
  if (removed) {
    std::erase_if(components, [&](const json::Value::Member &member) { return member.key == *removed; });
    setExposedFields(definition, *removed, {});
    result |= InspectResult{.changed = true, .finished = true};
  }
  if (exposure_change) {
    setExposedFields(definition, exposure_change->first, exposure_change->second);
  }
  edited(result);

  ImGui::Spacing();
  drawAddComponent(*project, componentsOf(definition));
  ImGui::End();
}

void EntityView::drawAddComponent(const Project &project, json::Value::Object &components) {
  if (ImGui::Button("Add Component", {-FLT_MIN, 0.0f})) {
    add_filter_.Clear();
    ImGui::OpenPopup("add");
  }
  ImGui::SetNextWindowSizeConstraints({ImGui::GetItemRectSize().x, 0.0f}, {FLT_MAX, 400.0f});
  if (!ImGui::BeginPopup("add")) {
    return;
  }
  if (ImGui::IsWindowAppearing()) {
    ImGui::SetKeyboardFocusHere();
  }
  add_filter_.Draw("##filter", -FLT_MIN);
  for (const reflect::Origin origin : {reflect::Origin::Game, reflect::Origin::Engine}) {
    ImGui::SeparatorText(reflect::enumLabel(origin).c_str());
    for (const gamedata::Component &component : project.game_data.components) {
      const bool present = std::ranges::find(components, component.name, &json::Value::Member::key) != components.end();
      if (component.origin != origin || present || !add_filter_.PassFilter(component.name.c_str())) {
        continue;
      }
      if (ImGui::Selectable(component.name.c_str())) {
        // Empty, so every value starts at the component's default.
        components.push_back({.key = component.name, .value = {json::Value::Object{}}});
        edited({.changed = true, .finished = true});
        ImGui::CloseCurrentPopup();
      }
    }
  }
  ImGui::EndPopup();
}

} // namespace strafe::editor
