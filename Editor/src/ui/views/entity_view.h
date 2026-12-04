#pragma once

#include "ui/orbit_camera.h"
#include "ui/view.h"
#include "ui/widgets/inspector.h"

#include "strafe/core/json_value.h"
#include "strafe/ecs/registry.h"
#include "strafe/renderer/mesh.h"
#include "strafe/renderer/view.h"

#include <imgui.h>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace strafe::editor {

class EditorApp;
struct Project;

// Entity definition editor
class EntityView : public View {
public:
  EntityView(EditorApp &app, std::string path);

  const std::string &key() const override { return key_; }
  std::string title() const override;
  bool unsaved() const override { return revision_ != saved_revision_; }
  bool save() override;
  bool hasPanels() const override { return true; }

  void drawPanels(const ImGuiWindowClass &window_class) override;
  void buildDefaultLayout(ImGuiID dockspace) override;

  static std::string keyOf(std::string_view path) { return "entity:" + std::string(path); }

private:
  // The definition at one point in its undo history.
  struct Snapshot {
    json::Value definition;
    uint64_t revision = 0;
  };

  // Reads the file again, which forgets unsaved changes and the undo history.
  void load();
  // Build preview "world", only engine components can show.
  void buildPreview(bool frame = false);
  // Keeps the undo history and the preview up to date after an edit.
  void edited(const InspectResult &result);
  void undo();
  void redo();

  void drawViewport(const ImGuiWindowClass &window_class);
  // The preview's bounds and origin.
  void drawGizmos() const;
  void drawComponents(const ImGuiWindowClass &window_class);
  void drawToolbar();
  void drawAddComponent(const Project &project, json::Value::Object &components);

  EditorApp &app_;
  std::string path_;
  std::string key_;
  // Empty when the file can't be read, which load logged.
  std::optional<json::Value> definition_;

  // revision_ names the definition as it is. An edit gives it a new one, and
  // undo and redo bring back the one they restore, so unsaved compares it
  // with the revision that was saved.
  uint64_t revision_ = 0;
  uint64_t saved_revision_ = 0;
  uint64_t next_revision_ = 0;
  // The definition after the last edit that ended, which the next one undoes to.
  Snapshot committed_;
  std::vector<Snapshot> undo_;
  std::vector<Snapshot> redo_;

  ecs::Registry preview_;
  // The one entity in preview_, invalid while the file can't be read.
  ecs::Entity preview_entity_;
  std::optional<renderer::MeshBounds> preview_bounds_;
  renderer::ViewId view_id_;
  OrbitCamera camera_;
  ImGuiTextFilter add_filter_;
};

} // namespace strafe::editor
