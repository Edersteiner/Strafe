#pragma once

#include "core/document_file.h"
#include "core/undo_history.h"
#include "ui/orbit_camera.h"
#include "ui/view.h"
#include "ui/widgets/document_buttons.h"
#include "ui/widgets/inspector.h"

#include "strafe/core/json_value.h"
#include "strafe/ecs/registry.h"
#include "strafe/renderer/mesh.h"
#include "strafe/renderer/view.h"

#include <imgui.h>

#include <optional>
#include <string>

namespace strafe::editor {

class EditorApp;
struct Project;

// Entity definition editor
class EntityView : public View {
public:
  EntityView(EditorApp &app, std::string path);

  const std::string &key() const override { return key_; }
  std::string title() const override;
  bool unsaved() const override { return history_.unsaved(); }
  bool save() override;
  bool hasPanels() const override { return true; }

  void drawPanels(const ImGuiWindowClass &window_class) override;
  void buildDefaultLayout(ImGuiID dockspace) override;

  static std::string keyOf(std::string_view path) { return "entity:" + std::string(path); }

private:
  // Reads the file again, which forgets unsaved changes and the undo history.
  void load();
  // Shows the file's new version when another program changed it, or offers
  // to while there are unsaved changes.
  void checkDisk();
  // As an undo step, so the version before stays one undo away.
  void showDiskVersion(json::Value definition);
  // Build preview "world", only engine components can show.
  void buildPreview(bool frame = false);
  // Keeps the undo history and the preview up to date after an edit.
  void edited(const InspectResult &result);
  void undo();
  void redo();
  void apply(DocumentAction action);

  void drawViewport(const ImGuiWindowClass &window_class);
  // The preview's bounds and origin.
  void drawGizmos() const;
  void drawComponents(const ImGuiWindowClass &window_class);
  void drawToolbar();
  void drawAddComponent(const Project &project, json::Value::Object &components);

  EditorApp &app_;
  std::string path_;
  std::string key_;
  DocumentFile file_;
  // Empty when the file can't be read
  std::optional<json::Value> definition_;

  UndoHistory<json::Value> history_;
  // The file's version after another program changed it, while this had
  // unsaved changes, until Reload or Keep Mine.
  std::optional<json::Value> disk_version_;

  ecs::Registry preview_;
  // The one entity in preview_, invalid while the file can't be read.
  ecs::Entity preview_entity_;
  std::optional<renderer::MeshBounds> preview_bounds_;
  renderer::ViewId view_id_;
  OrbitCamera camera_;
  ImGuiTextFilter add_filter_;
};

} // namespace strafe::editor
