#include "map_view.h"

#include "core/project.h"
#include "editor_app.h"

#include "strafe/core/json.h"
#include "strafe/core/log.h"
#include "strafe/core/math.h"
#include "strafe/core/types/transform.h"
#include "strafe/core/types/vec3.h"
#include "strafe/core/types/vec4.h"
#include "strafe/ecs/pool.h"
#include "strafe/gizmos.h"
#include "strafe/resources.h"
#include "strafe/ui/icons.h"
#include "strafe/ui/theme.h"
#include "strafe/ui/widgets/buttons.h"
#include "strafe/ui/widgets/scene_view.h"
#include "strafe/ui/widgets/text.h"
#include "strafe/ui/widgets/tree.h"

#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_stdlib.h>

#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace strafe::editor {

namespace {

constexpr Vec4 toVec4(ImVec4 color) { return {color.x, color.y, color.z, color.w}; }

constexpr Vec4 kSelectedColor = toVec4(ui::color(ui::Color::Accent));
// The box of an entity without a mesh, so it can be seen.
constexpr Vec4 kMarkerColor{1.0f, 1.0f, 1.0f, 0.5f};

constexpr std::array kGridSizes{0.125f, 0.25f, 0.5f, 1.0f, 2.0f, 4.0f, 8.0f, 16.0f};

// How often to look for definition files saved since the scene was spawned.
constexpr double kDefinitionCheckSeconds = 1.0;

constexpr float kToolbarWidth = 44.0f;

constexpr float kRotationSnap = radians(15.0f);
constexpr float kScaleSnap = 0.25f;

struct HandleModeButton {
  HandleMode mode;
  const char *icon;
  const char *tooltip;
  ImGuiKey key;
};

constexpr std::array kHandleModes{
    HandleModeButton{.mode = HandleMode::Translate, .icon = ui::icon::kMove, .tooltip = "Move (W)", .key = ImGuiKey_W},
    HandleModeButton{.mode = HandleMode::Rotate, .icon = ui::icon::kRotate, .tooltip = "Rotate (E)", .key = ImGuiKey_E},
    HandleModeButton{.mode = HandleMode::Scale, .icon = ui::icon::kScale, .tooltip = "Scale (R)", .key = ImGuiKey_R},
};

// An iconButton in the accent color while selected.
bool toggleIconButton(const char *id, const char *icon, const char *tooltip, bool selected) {
  if (selected) {
    ImGui::PushStyleColor(ImGuiCol_Text, ui::color(ui::Color::Accent));
  }
  const bool clicked = ui::iconButton(id, icon, tooltip);
  if (selected) {
    ImGui::PopStyleColor();
  }
  return clicked;
}

// A value as JSON, the way the game writes it.
template <typename T> json::Value jsonOf(const T &value) {
  const std::optional<std::string> text = json::toString(value);
  return text ? json::fromString<json::Value>(*text).value_or(json::Value{}) : json::Value{};
}

std::string brushLabel(const world::Brush &brush, size_t index) {
  const std::string material = std::filesystem::path(Resources::path(brush.material)).stem().string();
  return material.empty() ? std::format("Brush {}", index + 1) : std::format("Brush {} ({})", index + 1, material);
}

// A dock node that holds one window and can't be tabbed, like a toolbar.
float barHeight() { return std::round(ImGui::GetFrameHeight() + (ImGui::GetStyle().WindowPadding.y * 2.0f)); }

// Makes the current window's dock node a bar: thickness across axis, with no
// tab bar and no splitter to resize it. Every frame, since a layout read
// from imgui.ini can have been saved without these.
void lockBar(ImGuiAxis axis, float thickness) {
  ImGuiDockNode *node = ImGui::GetWindowDockNode();
  if (node == nullptr) {
    return;
  }
  const ImGuiDockNodeFlags flags =
      ImGuiDockNodeFlags_NoTabBar | (axis == ImGuiAxis_X ? ImGuiDockNodeFlags_NoResizeX : ImGuiDockNodeFlags_NoResizeY);
  if ((node->LocalFlags & flags) != flags) {
    node->SetLocalFlags(node->LocalFlags | flags);
  }
  if (node->Size[axis] != thickness) {
    ImVec2 size = node->Size;
    size[axis] = thickness;
    ImGui::DockBuilderSetNodeSize(node->ID, size);
  }
}

} // namespace

MapView::MapView(EditorApp &app, std::string path)
    : app_(app), path_(std::move(path)), key_(keyOf(path_)), view_id_{ImHashStr(key_.c_str())} {
  load();
  frameSelected();
}

std::string MapView::title() const { return std::filesystem::path(path_).filename().string(); }

void MapView::load() {
  document_ = loadMapDocument(path_);
  history_.reset(document_.value_or(MapDocument{}));
  selection_ = std::nullopt;
  scene_stale_ = true;
}

bool MapView::save() {
  if (!document_ || !saveMapDocument(path_, *document_)) {
    return false;
  }
  history_.saved();
  log::info("Saved {}", path_);
  return true;
}

void MapView::edited(bool changed, bool finished) {
  if (document_) {
    history_.edited(*document_, changed, finished);
  }
  scene_stale_ = scene_stale_ || changed;
}

void MapView::apply(DocumentAction action) {
  switch (action) {
  case DocumentAction::Undo:
    scene_stale_ = document_ && history_.undo(*document_);
    break;
  case DocumentAction::Redo:
    scene_stale_ = document_ && history_.redo(*document_);
    break;
  case DocumentAction::Save:
    save();
    break;
  case DocumentAction::Reload:
    load();
    break;
  case DocumentAction::None:
    break;
  }
  if (selection_ && (!document_ || !contains(*document_, *selection_))) {
    selection_ = std::nullopt;
  }
}

void MapView::updateScene() {
  const std::optional<Project> &project = app_.project();
  if (!document_ || !project) {
    return;
  }
  const double now = ImGui::GetTime();
  if (now >= next_definition_check_) {
    next_definition_check_ = now + kDefinitionCheckSeconds;
    scene_stale_ = definitions_.forgetChanged() || scene_stale_;
  }
  if (scene_stale_) {
    scene_.rebuild(*document_, definitions_, *project);
    scene_stale_ = false;
    scene_built_ = true;
  }
}

void MapView::removeSelected() {
  if (!document_ || !selection_) {
    return;
  }
  remove(*document_, *selection_);
  selection_ = std::nullopt;
  edited(true, true);
}

std::optional<OrientedBox> MapView::boundsOf(MapItem item) const {
  if (!document_ || !contains(*document_, item)) {
    return std::nullopt;
  }
  if (item.kind == MapItem::Kind::Entity) {
    return scene_built_ ? scene_.bounds(item.index) : std::nullopt;
  }
  const world::Brush &brush = document_->brushes[item.index];
  return OrientedBox{
      .transform = {.position = (brush.min + brush.max) * 0.5f}, .half_size = (brush.max - brush.min) * 0.5f};
}

void MapView::frameSelected() {
  if (!document_) {
    return;
  }
  if (selection_) {
    if (const std::optional<OrientedBox> box = boundsOf(*selection_)) {
      camera_.frame(box->transform.position, length(box->half_size * box->transform.scale));
    }
    return;
  }
  if (document_->brushes.empty()) {
    return;
  }
  Vec3 min = document_->brushes.front().min;
  Vec3 max = document_->brushes.front().max;
  for (const world::Brush &brush : document_->brushes) {
    min = {std::min(min.x, brush.min.x), std::min(min.y, brush.min.y), std::min(min.z, brush.min.z)};
    max = {std::max(max.x, brush.max.x), std::max(max.y, brush.max.y), std::max(max.z, brush.max.z)};
  }
  camera_.frame((min + max) * 0.5f, length(max - min) * 0.5f);
}

void MapView::drawPanels(const ImGuiWindowClass &window_class) {
  apply(documentShortcuts());
  drawToolSettings(window_class);
  // After every undo and redo, so the panels below draw the scene that
  // matches the document. Their own edits show from the next frame.
  updateScene();
  drawTools(window_class);
  drawOutliner(window_class);
  drawInspector(window_class);
  drawViewport(window_class);
}

void MapView::buildDefaultLayout(ImGuiID dockspace) {
  ImGui::DockBuilderRemoveNode(dockspace);
  ImGui::DockBuilderAddNode(dockspace, ImGuiDockNodeFlags_DockSpace);
  const ImVec2 size = ImGui::GetMainViewport()->WorkSize;
  ImGui::DockBuilderSetNodeSize(dockspace, size);

  ImGuiID rest = dockspace;
  const float bar_height = barHeight();
  const ImGuiID settings = ImGui::DockBuilderSplitNode(rest, ImGuiDir_Up, bar_height / size.y, nullptr, &rest);
  const ImGuiID tools = ImGui::DockBuilderSplitNode(rest, ImGuiDir_Left, kToolbarWidth / size.x, nullptr, &rest);
  ImGuiID outliner = ImGui::DockBuilderSplitNode(rest, ImGuiDir_Right, 0.25f, nullptr, &rest);
  const ImGuiID inspector = ImGui::DockBuilderSplitNode(outliner, ImGuiDir_Down, 0.55f, nullptr, &outliner);
  ImGui::DockBuilderSetNodeSize(settings, {size.x, bar_height});
  ImGui::DockBuilderSetNodeSize(tools, {kToolbarWidth, size.y - bar_height});

  ImGui::DockBuilderDockWindow(panelName("Tool Settings").c_str(), settings);
  ImGui::DockBuilderDockWindow(panelName("Tools").c_str(), tools);
  ImGui::DockBuilderDockWindow(panelName("Outliner").c_str(), outliner);
  ImGui::DockBuilderDockWindow(panelName("Inspector").c_str(), inspector);
  ImGui::DockBuilderDockWindow(panelName("Viewport").c_str(), rest);
  ImGui::DockBuilderFinish(dockspace);
}

void MapView::drawTools(const ImGuiWindowClass &window_class) {
  beginPanel("Tools", window_class);
  lockBar(ImGuiAxis_X, kToolbarWidth);
  ImGui::End();
}

void MapView::drawToolSettings(const ImGuiWindowClass &window_class) {
  const bool visible = beginPanel("Tool Settings", window_class);
  lockBar(ImGuiAxis_Y, barHeight());
  if (!visible) {
    ImGui::End();
    return;
  }
  for (const HandleModeButton &button : kHandleModes) {
    if (toggleIconButton(button.tooltip, button.icon, button.tooltip, handle_mode_ == button.mode)) {
      handle_mode_ = button.mode;
    }
    ImGui::SameLine(0.0f, 0.0f);
  }
  ImGui::SameLine();
  ImGui::AlignTextToFramePadding();
  ui::textMuted("Grid");
  ImGui::SameLine();
  ImGui::SetNextItemWidth(ImGui::GetFontSize() * 5.0f);
  const std::string current = std::format("{:g}", grid_size_);
  if (ImGui::BeginCombo("##grid", current.c_str())) {
    for (const float size : kGridSizes) {
      const std::string label = std::format("{:g}", size);
      if (ImGui::Selectable(label.c_str(), size == grid_size_)) {
        grid_size_ = size;
      }
    }
    ImGui::EndCombo();
  }
  ImGui::SetItemTooltip("The grid's cell size, in units");

  ImGui::SameLine();
  apply(
      documentButtons({.can_undo = history_.canUndo(), .can_redo = history_.canRedo(), .unsaved = history_.unsaved()}));
  ImGui::End();
}

void MapView::drawViewport(const ImGuiWindowClass &window_class) {
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0.0f, 0.0f});
  const bool visible = beginPanel("Viewport", window_class);
  ImGui::PopStyleVar();
  if (!visible) {
    ImGui::End();
    return;
  }
  const ImVec2 origin = ImGui::GetCursorScreenPos();
  const ImVec2 size = ImGui::GetContentRegionAvail();
  const renderer::Camera camera = camera_.camera();
  ui::sceneView("view", {.id = view_id_, .camera = camera}, size);
  const bool hovered = ImGui::IsItemHovered();
  const bool active = ImGui::IsItemActive();
  camera_.handleInput();
  const ImVec2 mouse = ImGui::GetMousePos();
  Gizmos::setHandleInput(
      {.camera = camera,
       .view_size = {size.x, size.y},
       .cursor = {mouse.x - origin.x, mouse.y - origin.y},
       .hovered = hovered && !camera_.flying(),
       .pressed = active && ImGui::IsMouseDown(ImGuiMouseButton_Left)});
  if (document_) {
    scene_.draw(*document_);
    drawGizmos();
    drawHandles();
  }

  // The fly camera has the keys while it flies.
  if (!camera_.flying() && hovered) {
    if (ImGui::IsKeyPressed(ImGuiKey_F, false)) {
      frameSelected();
    }
    for (const HandleModeButton &button : kHandleModes) {
      if (ImGui::IsKeyPressed(button.key, false)) {
        handle_mode_ = button.mode;
      }
    }
  }
  if (ImGui::Shortcut(ImGuiKey_Delete)) {
    removeSelected();
  }

  ImGui::SetCursorScreenPos({origin.x + 12.0f, origin.y + 10.0f});
  if (!document_) {
    ui::textMuted("This file can't be read, see the editor log");
  } else {
    ImGui::SetCursorScreenPos({origin.x + 12.0f, origin.y + size.y - ImGui::GetTextLineHeight() - 10.0f});
    ui::textMuted("Hold the right button to fly with WASD, Q and E. F frames the selection.");
  }
  ImGui::End();
}

void MapView::drawGizmos() const {
  Gizmos::infiniteGrid({.cell_size = grid_size_});
  if (!document_ || !scene_built_) {
    return;
  }
  for (size_t index = 0; index < document_->entities.size(); ++index) {
    const MapItem item{.kind = MapItem::Kind::Entity, .index = index};
    if (item == selection_) {
      continue;
    }
    // Entities without a mesh would be invisible without their box.
    const std::optional<OrientedBox> box = scene_.bounds(index);
    if (box && !scene_.hasMesh(index)) {
      Gizmos::box(box->transform, box->half_size, {.color = kMarkerColor, .thickness = 1.5f});
    }
  }
  if (selection_) {
    if (const std::optional<OrientedBox> box = boundsOf(*selection_)) {
      Gizmos::box(box->transform, box->half_size, {.color = kSelectedColor, .thickness = 2.0f});
    }
  }
}

void MapView::drawHandles() {
  if (!document_ || !selection_ || selection_->kind != MapItem::Kind::Entity) {
    return;
  }
  const Transform *placed = scene_.transform(selection_->index);
  if (placed == nullptr) {
    return;
  }
  Transform transform = *placed;
  const HandleResult result = Gizmos::transformHandle(
      "selection", transform, handle_mode_, false,
      {.translation = grid_size_, .rotation = kRotationSnap, .scale = kScaleSnap});
  if (result.changed) {
    Placement &placement = document_->entities[selection_->index];
    const std::string_view component = ecs::componentName<Transform>();
    switch (handle_mode_) {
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
  edited(result.changed, result.finished);
}

void MapView::drawOutliner(const ImGuiWindowClass &window_class) {
  if (!beginPanel("Outliner", window_class)) {
    ImGui::End();
    return;
  }
  if (!document_) {
    ui::textMuted("This file can't be read, see the editor log");
    ImGui::End();
    return;
  }
  const MapDocument &document = *document_;

  // Acted on after the rows, which read the document.
  std::optional<MapItem> clicked;
  std::optional<MapItem> framed;
  std::optional<MapItem> removed;
  if (selection_ && ImGui::Shortcut(ImGuiKey_Delete)) {
    removed = selection_;
  }
  const auto row = [&](MapItem item, const ui::TreeRow &tree_row) {
    ImGui::PushID(static_cast<int>(item.index));
    if (ui::treeRow("item", tree_row).clicked) {
      clicked = item;
    }
    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
      framed = item;
    }
    if (ImGui::BeginPopupContextItem("menu")) {
      if (ImGui::MenuItem("Delete", "Del")) {
        removed = item;
      }
      ImGui::EndPopup();
    }
    ImGui::PopID();
  };

  const std::string brushes = std::format("Brushes ({})", document.brushes.size());
  const ui::TreeRowResult brush_group = ui::treeRow(
      "brushes",
      {.label = brushes,
       .icon = ui::icon::kFolder,
       .open_icon = ui::icon::kFolderOpen,
       .icon_color = ui::Color::Accent,
       .has_children = true,
       .default_open = true});
  if (brush_group.open) {
    for (size_t index = 0; index < document.brushes.size(); ++index) {
      const MapItem item{.kind = MapItem::Kind::Brush, .index = index};
      const std::string label = brushLabel(document.brushes[index], index);
      row(item,
          {.label = label, .icon = ui::icon::kBrush, .icon_color = ui::Color::Warning, .selected = item == selection_});
    }
    ui::treePop();
  }

  const std::string entities = std::format("Entities ({})", document.entities.size());
  const ui::TreeRowResult entity_group = ui::treeRow(
      "entities",
      {.label = entities,
       .icon = ui::icon::kFolder,
       .open_icon = ui::icon::kFolderOpen,
       .icon_color = ui::Color::Accent,
       .has_children = true,
       .default_open = true});
  if (entity_group.open && scene_built_) {
    for (size_t index = 0; index < document.entities.size(); ++index) {
      const MapItem item{.kind = MapItem::Kind::Entity, .index = index};
      ui::Color color = ui::Color::AccentBright;
      if (!scene_.valid(index)) {
        color = ui::Color::Error;
      } else if (scene_.transform(index) == nullptr) {
        color = ui::Color::TextMuted;
      }
      row(item,
          {.label = scene_.name(index), .icon = ui::icon::kCube, .icon_color = color, .selected = item == selection_});
    }
  }
  if (entity_group.open) {
    ui::treePop();
  }

  if (removed) {
    select(removed);
    removeSelected();
  }
  if (clicked) {
    select(clicked);
  }
  if (framed) {
    select(framed);
    frameSelected();
  }
  ImGui::End();
}

void MapView::drawInspector(const ImGuiWindowClass &window_class) {
  if (!beginPanel("Inspector", window_class)) {
    ImGui::End();
    return;
  }
  if (!document_) {
    ImGui::End();
    return;
  }
  MapDocument &document = *document_;
  if (!selection_) {
    ui::heading(title(), path_);
    ImGui::Spacing();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Name");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-FLT_MIN);
    const bool changed = ImGui::InputText("##name", &document.name);
    edited(changed, ImGui::IsItemDeactivatedAfterEdit());
  } else if (selection_->kind == MapItem::Kind::Brush) {
    ui::heading(brushLabel(document.brushes[selection_->index], selection_->index));
  } else {
    const size_t index = selection_->index;
    ui::heading(scene_built_ ? scene_.name(index) : "", document.entities[index].entity);
    if (scene_built_ && scene_.valid(index) && scene_.transform(index) == nullptr) {
      ui::textHelp("It has no Transform, so it has no position. It's still part of the map.");
    }
  }
  ImGui::End();
}

} // namespace strafe::editor
