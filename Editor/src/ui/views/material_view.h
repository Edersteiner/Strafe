#pragma once

#include "ui/orbit_camera.h"
#include "ui/views/document_view.h"

#include "strafe/components/rendering/mesh_renderer.h"
#include "strafe/core/file_watcher.h"
#include "strafe/core/json_value.h"
#include "strafe/game_data.h"
#include "strafe/gfx/pipeline_manager.h"
#include "strafe/gfx/shader_reflection.h"
#include "strafe/renderer/material.h"
#include "strafe/renderer/view.h"

#include <imgui.h>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace strafe::editor {

class EditorApp;

// Material editor: the shader or parent, the parameters, and a preview of
// the unsaved material on a mesh.
class MaterialView : public DocumentView {
public:
  MaterialView(EditorApp &app, const std::string &path);
  ~MaterialView() override;

  MaterialView(const MaterialView &) = delete;
  MaterialView &operator=(const MaterialView &) = delete;

  void drawPanels(const ImGuiWindowClass &window_class) override;
  void buildDefaultLayout(ImGuiID dockspace) override;

  static std::string keyOf(std::string_view path) { return "material:" + std::string(path); }

protected:
  void documentChanged(bool reread) override;

private:
  // Finds the shader through the document or its parents' files, and what the
  // parameters inherit, as the inspector's types and base.
  void readSource();
  // Builds the material as the document stands, keeping the last one that
  // loaded when it can't.
  void rebuildPreview();
  // A model path, or empty for the sphere. Remembered for the material.
  void setPreviewModel(std::string_view model);
  void frameCamera();
  void unwatchParents();

  void drawMaterial(const ImGuiWindowClass &window_class);
  void drawSource();
  void drawShaderCombo(const std::string *shader);
  void drawParentCombo(const std::string *parent);
  void drawViewport(const ImGuiWindowClass &window_class);
  void drawPreviewBar();

  // Set while the document names a shader that compiles, its own or a parent's.
  std::optional<gfx::ShaderId> shader_;
  // The shader's parameters when they were read, to notice a reload change them.
  gfx::MaterialLayout layout_;
  // On every parent's file, which source_changed_ follows.
  std::vector<WatchId> parent_watches_;
  bool source_changed_ = false;
  // Why there's no shader, shown instead of the parameters.
  std::string source_error_;
  // The parameters as a record type, with what its fields name.
  gamedata::GameData param_types_;
  std::string params_type_;
  std::vector<std::string> color_fields_;
  // What each parameter is when the document doesn't set it: the parents'
  // values, then the shader's defaults.
  json::Value inherited_;

  std::optional<renderer::MaterialId> preview_material_;
  // The document can't be built, so the preview shows the last version that could.
  bool preview_stale_ = false;
  // Only for its model and the meshes' places in it.
  MeshRenderer preview_mesh_;
  renderer::ViewId view_id_;
  OrbitCamera camera_;

  // Found when a picker opens, so new files show up.
  std::vector<std::string> shader_names_;
  std::vector<std::string> picker_files_;
  ImGuiTextFilter picker_filter_;
};

} // namespace strafe::editor
