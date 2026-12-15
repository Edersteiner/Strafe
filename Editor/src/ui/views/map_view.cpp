#include "map_view.h"

#include "core/project.h"
#include "editor_app.h"
#include "map/brush_gizmos.h"
#include "map/map_inspector.h"
#include "map/tools/brush_tool.h"
#include "map/tools/clip_tool.h"
#include "map/tools/entity_tool.h"
#include "map/tools/select_tool.h"

#include "strafe/core/math.h"
#include "strafe/core/types/transform.h"
#include "strafe/core/types/vec3.h"
#include "strafe/core/types/vec4.h"
#include "strafe/gizmos.h"
#include "strafe/ui/icons.h"
#include "strafe/ui/theme.h"
#include "strafe/ui/widgets/buttons.h"
#include "strafe/ui/widgets/scene_view.h"
#include "strafe/ui/widgets/text.h"
#include "strafe/ui/widgets/tree.h"
#include "strafe/world/brush.h"

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace strafe::editor {

namespace {

constexpr Vec4 toVec4(ImVec4 color) { return {color.x, color.y, color.z, color.w}; }

constexpr Vec4 kSelectedColor = toVec4(ui::color(ui::Color::Accent));

// The box of an entity without a mesh, so it can be seen.
constexpr Vec4 kMarkerColor{1.0f, 1.0f, 1.0f, 0.5f};

constexpr std::array kGridSizes{0.125f, 0.25f, 0.5f, 1.0f, 2.0f, 4.0f, 8.0f, 16.0f};

constexpr float kToolbarWidth = 44.0f;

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
    : app_(app), key_(keyOf(path)), context_(std::move(path)), view_id_{ImHashStr(key_.c_str())} {
  tools_.push_back(std::make_unique<SelectTool>());
  tools_.push_back(std::make_unique<BrushTool>());
  tools_.push_back(std::make_unique<ClipTool>());
  tools_.push_back(std::make_unique<EntityTool>());
  tool_ = tools_.front().get();
  frameSelected();
}

std::string MapView::title() const { return std::filesystem::path(context_.path()).filename().string(); }

void MapView::frameSelected() {
  const MapDocument *document = context_.document();
  if (document == nullptr) {
    return;
  }
  // Whole items, or the brushes parts are on.
  std::vector<MapItem> framed = context_.selection();
  for (const BrushPart &part : context_.selectedParts()) {
    framed.push_back({.kind = MapItem::Kind::Brush, .index = part.brush});
  }
  if (!framed.empty()) {
    // Each one's box as a sphere, and a sphere around all of those.
    std::vector<std::pair<Vec3, float>> spheres;
    Vec3 center;
    for (const MapItem item : framed) {
      if (const std::optional<OrientedBox> box = context_.boundsOf(item)) {
        spheres.emplace_back(box->transform.position, length(box->half_size * box->transform.scale));
        center += box->transform.position;
      }
    }
    if (spheres.empty()) {
      return;
    }
    center /= static_cast<float>(spheres.size());
    float radius = 0.0f;
    for (const auto &[position, size] : spheres) {
      radius = std::max(radius, length(position - center) + size);
    }
    camera_.frame(center, radius);
    return;
  }
  if (document->brushes.empty()) {
    return;
  }
  world::BrushBounds all = world::bounds(document->brushes.front());
  for (const world::Brush &brush : document->brushes) {
    const world::BrushBounds box = world::bounds(brush);
    all.min = {std::min(all.min.x, box.min.x), std::min(all.min.y, box.min.y), std::min(all.min.z, box.min.z)};
    all.max = {std::max(all.max.x, box.max.x), std::max(all.max.y, box.max.y), std::max(all.max.z, box.max.z)};
  }
  camera_.frame(all.center(), length(all.size()) * 0.5f);
}

void MapView::drawPanels(const ImGuiWindowClass &window_class) {
  context_.apply(documentShortcuts());
  drawToolSettings(window_class);
  // After every undo and redo, so the panels below draw the scene that
  // matches the document. Their own edits show from the next frame.
  if (const std::optional<Project> &project = app_.project()) {
    context_.update(*project);
  }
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
  const bool visible = beginPanel("Tools", window_class);
  lockBar(ImGuiAxis_X, kToolbarWidth);
  if (visible) {
    for (const std::unique_ptr<MapTool> &tool : tools_) {
      // Centered, since the bar is a fixed width that isn't the button's.
      ImGui::SetCursorPosX(std::round((ImGui::GetWindowWidth() - ui::iconButtonWidth(tool->icon())) * 0.5f));
      if (toggleIconButton(tool->name(), tool->icon(), tool->name(), tool.get() == tool_)) {
        tool_ = tool.get();
      }
    }
  }
  ImGui::End();
}

void MapView::drawToolSettings(const ImGuiWindowClass &window_class) {
  const bool visible = beginPanel("Tool Settings", window_class);
  lockBar(ImGuiAxis_Y, barHeight());
  if (!visible) {
    ImGui::End();
    return;
  }
  const std::optional<Project> &project = app_.project();
  if (project && tool_->hasSettings()) {
    tool_->drawSettings(context_, *project);
    ImGui::SameLine();
    ImGui::SeparatorEx(ImGuiSeparatorFlags_Vertical);
    ImGui::SameLine();
  }

  MapSettings &settings = context_.settings();
  for (const HandleModeButton &button : kHandleModes) {
    if (toggleIconButton(button.tooltip, button.icon, button.tooltip, settings.handle_mode == button.mode)) {
      settings.handle_mode = button.mode;
    }
    ImGui::SameLine(0.0f, 0.0f);
  }
  ImGui::SameLine();
  ImGui::AlignTextToFramePadding();
  ui::textMuted("Grid");
  ImGui::SameLine();
  ImGui::SetNextItemWidth(ImGui::GetFontSize() * 5.0f);
  const std::string current = std::format("{:g}", settings.grid_size);
  if (ImGui::BeginCombo("##grid", current.c_str())) {
    for (const float size : kGridSizes) {
      const std::string label = std::format("{:g}", size);
      if (ImGui::Selectable(label.c_str(), size == settings.grid_size)) {
        settings.grid_size = size;
      }
    }
    ImGui::EndCombo();
  }
  ImGui::SetItemTooltip("The grid's cell size, in units");

  ImGui::SameLine();
  if (context_.changedOnDisk()) {
    ImGui::SeparatorEx(ImGuiSeparatorFlags_Vertical);
    ImGui::SameLine();
    context_.resolveDiskChange(diskChangeNotice());
    ImGui::SameLine();
  }
  context_.apply(documentButtons(context_.documentState()));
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
  const bool clicked = ImGui::IsItemClicked(ImGuiMouseButton_Left);
  camera_.handleInput();
  const bool flying = camera_.flying();
  const ImVec2 mouse = ImGui::GetMousePos();
  const Vec2 view_size{size.x, size.y};
  const Vec2 cursor{mouse.x - origin.x, mouse.y - origin.y};
  Gizmos::setHandleInput(
      {.camera = camera,
       .view_size = view_size,
       .cursor = cursor,
       .hovered = hovered && !flying,
       .pressed = active && ImGui::IsMouseDown(ImGuiMouseButton_Left)});
  const std::optional<Project> &project = app_.project();
  if (context_.document() != nullptr && project) {
    context_.drawScene();
    drawGizmos();
    tool_->updateViewport(
        context_, *project,
        {.camera = camera,
         .view_size = view_size,
         .cursor = cursor,
         .ray = renderer::pixelRay(camera, view_size, cursor),
         .hovered = hovered && !flying,
         .clicked = clicked && !flying,
         .held = active && !flying && ImGui::IsMouseDown(ImGuiMouseButton_Left)});
  }

  // The fly camera has the keys while it flies.
  if (!flying && hovered) {
    if (ImGui::IsKeyPressed(ImGuiKey_F, false)) {
      frameSelected();
    }
    for (const HandleModeButton &button : kHandleModes) {
      if (ImGui::IsKeyPressed(button.key, false)) {
        context_.settings().handle_mode = button.mode;
      }
    }
  }
  if (ImGui::Shortcut(ImGuiKey_Delete)) {
    context_.removeSelected();
  }
  if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_D)) {
    context_.duplicateSelected();
  }

  ImGui::SetCursorScreenPos({origin.x + 12.0f, origin.y + 10.0f});
  if (context_.document() == nullptr) {
    ui::textMuted("This file can't be read, see the editor log");
  } else {
    ImGui::SetCursorScreenPos({origin.x + 12.0f, origin.y + size.y - ImGui::GetTextLineHeight() - 10.0f});
    ui::textMuted("Hold the right button to fly with WASD, Q and E. F frames the selection.");
  }
  ImGui::End();
}

void MapView::drawGizmos() const {
  Gizmos::infiniteGrid({.cell_size = context_.settings().grid_size});
  const MapDocument *document = context_.document();
  if (document == nullptr || !context_.sceneBuilt()) {
    return;
  }
  const MapScene &scene = context_.scene();
  for (size_t index = 0; index < document->entities.size(); ++index) {
    const MapItem item{.kind = MapItem::Kind::Entity, .index = index};
    if (context_.isSelected(item)) {
      continue;
    }
    // Entities without a mesh would be invisible without their box.
    const std::optional<OrientedBox> box = scene.bounds(index);
    if (box && !scene.hasMesh(index)) {
      Gizmos::box(box->transform, box->half_size, {.color = kMarkerColor, .thickness = 1.5f});
    }
  }
  for (const MapItem item : context_.selection()) {
    if (item.kind == MapItem::Kind::Entity) {
      if (const std::optional<OrientedBox> box = context_.boundsOf(item)) {
        Gizmos::box(box->transform, box->half_size, {.color = kSelectedColor, .thickness = 2.0f});
      }
    }
  }
  // Brushes whose parts can be clicked, with their vertices as dots.
  for (size_t index = 0; index < document->brushes.size(); ++index) {
    if (context_.isOpen(index)) {
      drawOpenBrush(document->brushes[index]);
    }
  }
  for (const BrushPart &part : context_.selectedParts()) {
    drawPart(document->brushes[part.brush], part, kSelectedPart);
  }
}

void MapView::drawOutliner(const ImGuiWindowClass &window_class) {
  if (!beginPanel("Outliner", window_class)) {
    ImGui::End();
    return;
  }
  if (context_.document() == nullptr) {
    ui::textMuted("This file can't be read, see the editor log");
    ImGui::End();
    return;
  }
  const MapDocument &document = *context_.document();
  const MapScene &scene = context_.scene();

  // Acted on after the rows, which read the document. Removing and
  // duplicating act on the whole selection, after selecting the item alone
  // when it isn't part of it.
  std::optional<MapItem> clicked;
  bool adding = false;
  std::optional<MapItem> framed;
  std::optional<MapItem> removed;
  std::optional<MapItem> duplicated;
  if (!context_.selection().empty() && ImGui::Shortcut(ImGuiKey_Delete)) {
    removed = context_.selection().front();
  }
  if (!context_.selection().empty() && ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_D)) {
    duplicated = context_.selection().front();
  }
  const auto row = [&](MapItem item, const ui::TreeRow &tree_row) {
    ImGui::PushID(static_cast<int>(item.index));
    if (ui::treeRow("item", tree_row).clicked) {
      clicked = item;
      adding = ImGui::GetIO().KeyShift || ImGui::GetIO().KeyCtrl;
    }
    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
      framed = item;
    }
    if (ImGui::BeginPopupContextItem("menu")) {
      if (ImGui::MenuItem("Duplicate", "Ctrl+D")) {
        duplicated = item;
      }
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
      const world::Brush &brush = document.brushes[index];
      const std::string label = brushLabel(brush, index);
      const ui::Color color = world::brushError(brush) ? ui::Color::Error : ui::Color::Warning;
      row(item,
          {.label = label, .icon = ui::icon::kBrush, .icon_color = color, .selected = context_.isSelected(item)});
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
  if (entity_group.open && context_.sceneBuilt()) {
    for (size_t index = 0; index < document.entities.size(); ++index) {
      const MapItem item{.kind = MapItem::Kind::Entity, .index = index};
      ui::Color color = ui::Color::AccentBright;
      if (!scene.valid(index)) {
        color = ui::Color::Error;
      } else if (scene.transform(index) == nullptr) {
        color = ui::Color::TextMuted;
      }
      row(item,
          {.label = scene.name(index),
           .icon = ui::icon::kEntity,
           .icon_color = color,
           .selected = context_.isSelected(item)});
    }
  }
  if (entity_group.open) {
    ui::treePop();
  }

  if (removed) {
    if (!context_.isSelected(*removed)) {
      context_.select(removed);
    }
    context_.removeSelected();
  }
  if (duplicated) {
    if (!context_.isSelected(*duplicated)) {
      context_.select(duplicated);
    }
    context_.duplicateSelected();
  }
  if (clicked && adding) {
    context_.toggle(*clicked);
  } else if (clicked) {
    context_.select(clicked);
  }
  if (framed) {
    context_.select(framed);
    frameSelected();
  }
  ImGui::End();
}

void MapView::drawInspector(const ImGuiWindowClass &window_class) {
  if (beginPanel("Inspector", window_class)) {
    if (const std::optional<Project> &project = app_.project()) {
      drawMapInspector(context_, *project);
    }
  }
  ImGui::End();
}

} // namespace strafe::editor
