#pragma once

#include "ui/orbit_camera.h"
#include "ui/views/document_view.h"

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
class EntityView : public DocumentView {
public:
  EntityView(EditorApp &app, const std::string &path);

  void drawPanels(const ImGuiWindowClass &window_class) override;
  void buildDefaultLayout(ImGuiID dockspace) override;

  static std::string keyOf(std::string_view path) { return "entity:" + std::string(path); }

protected:
  void documentChanged(bool reread) override;

private:
  // Build preview "world", only engine components can show.
  void buildPreview(bool frame = false);

  void drawViewport(const ImGuiWindowClass &window_class);
  // The preview's bounds and origin.
  void drawGizmos() const;
  void drawComponents(const ImGuiWindowClass &window_class);
  void drawAddComponent(const Project &project, json::Value::Object &components);

  ecs::Registry preview_;
  // The one entity in preview_, invalid while the file can't be read.
  ecs::Entity preview_entity_;
  std::optional<renderer::MeshBounds> preview_bounds_;
  renderer::ViewId view_id_;
  OrbitCamera camera_;
  ImGuiTextFilter add_filter_;
};

} // namespace strafe::editor
