#pragma once

#include "core/entity_definitions.h"
#include "core/undo_history.h"
#include "map/map_document.h"
#include "map/map_scene.h"
#include "ui/fly_camera.h"
#include "ui/view.h"
#include "ui/widgets/document_buttons.h"

#include "strafe/gizmos.h"
#include "strafe/renderer/view.h"

#include <imgui.h>

#include <optional>
#include <string>
#include <string_view>

namespace strafe::editor {

class EditorApp;

// Map editor
class MapView : public View {
public:
  MapView(EditorApp &app, std::string path);

  const std::string &key() const override { return key_; }
  std::string title() const override;
  bool unsaved() const override { return history_.unsaved(); }
  bool save() override;
  bool hasPanels() const override { return true; }

  void drawPanels(const ImGuiWindowClass &window_class) override;
  void buildDefaultLayout(ImGuiID dockspace) override;

  static std::string keyOf(std::string_view path) { return "map:" + std::string(path); }

private:
  // Reads the file again, which forgets unsaved changes and the undo history.
  void load();
  // After the document changed, or an edit to it ended.
  void edited(bool changed, bool finished);
  void apply(DocumentAction action);
  // Spawns the entities again when the document or a definition changed.
  void updateScene();

  void select(std::optional<MapItem> item) { selection_ = item; }
  void removeSelected();
  // Moves the camera to look at the selection, or the whole map without one.
  void frameSelected();
  std::optional<OrientedBox> boundsOf(MapItem item) const;

  void drawTools(const ImGuiWindowClass &window_class);
  void drawToolSettings(const ImGuiWindowClass &window_class);
  void drawViewport(const ImGuiWindowClass &window_class);
  void drawOutliner(const ImGuiWindowClass &window_class);
  void drawInspector(const ImGuiWindowClass &window_class);
  void drawGizmos() const;
  // The selection's handles, which edit it.
  void drawHandles();

  EditorApp &app_;
  std::string path_;
  std::string key_;
  // Empty when the file can't be read, which load logged.
  std::optional<MapDocument> document_;
  UndoHistory<MapDocument> history_;
  std::optional<MapItem> selection_;

  DefinitionCache definitions_;
  MapScene scene_;
  // The document changed since the scene was spawned.
  bool scene_stale_ = true;
  // The scene has been spawned from the document at least once, so it has
  // a placement for each of its entities, or more after a removal this frame.
  bool scene_built_ = false;
  // When to look for changed definition files next, in ImGui time.
  double next_definition_check_ = 0.0;

  renderer::ViewId view_id_;
  FlyCamera camera_;
  float grid_size_ = 1.0f;
  HandleMode handle_mode_ = HandleMode::Translate;
};

} // namespace strafe::editor
