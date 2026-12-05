#pragma once

#include "map/map_edit_context.h"
#include "map/tools/map_tool.h"
#include "ui/fly_camera.h"
#include "ui/view.h"

#include "strafe/renderer/view.h"

#include <imgui.h>

#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace strafe::editor {

class EditorApp;

// Map editor: the panels around a MapEditContext, and the viewport that
// passes its clicks and drags to the active tool.
class MapView : public View {
public:
  MapView(EditorApp &app, std::string path);

  const std::string &key() const override { return key_; }
  std::string title() const override;
  bool unsaved() const override { return context_.documentState().unsaved; }
  bool save() override { return context_.save(); }
  bool hasPanels() const override { return true; }

  void drawPanels(const ImGuiWindowClass &window_class) override;
  void buildDefaultLayout(ImGuiID dockspace) override;

  static std::string keyOf(std::string_view path) { return "map:" + std::string(path); }

private:
  // Moves the camera to look at the selection, or the whole map without one.
  void frameSelected();

  void drawTools(const ImGuiWindowClass &window_class);
  void drawToolSettings(const ImGuiWindowClass &window_class);
  void drawViewport(const ImGuiWindowClass &window_class);
  void drawOutliner(const ImGuiWindowClass &window_class);
  void drawInspector(const ImGuiWindowClass &window_class);
  void drawGizmos() const;

  EditorApp &app_;
  std::string key_;
  MapEditContext context_;

  std::vector<std::unique_ptr<MapTool>> tools_;
  MapTool *tool_ = nullptr;

  renderer::ViewId view_id_;
  FlyCamera camera_;
};

} // namespace strafe::editor
