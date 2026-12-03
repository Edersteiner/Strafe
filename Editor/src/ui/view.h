#pragma once

#include <imgui.h>

#include <format>
#include <string>
#include <string_view>

namespace strafe::editor {

// One open editor in the main tab bar, such as a map or an entity definition.
//
// A view with one area draws it straight into its tab with drawContents. A view
// with several panels returns true from hasPanels, and gets a dockspace of its
// own for drawPanels to dock into, laid out by buildDefaultLayout.
class View {
public:
  virtual ~View() = default;

  // Unique among open views and stable across sessions, like an asset's path.
  // The dockspace and panel ids come from it, so imgui.ini keeps each layout.
  virtual const std::string &key() const = 0;
  virtual std::string title() const = 0;
  virtual bool unsaved() const { return false; }
  // Writes what's unsaved. False when it couldn't, after logging why.
  virtual bool save() { return true; }
  // Whether its tab has a close button.
  virtual bool closable() const { return true; }

  virtual bool hasPanels() const { return false; }

  // Fills the tab. For views without panels.
  virtual void drawContents() {}

  // The view's windows, only while its tab is selected. For views with panels.
  virtual void drawPanels(const ImGuiWindowClass & /*window_class*/) {}
  // Where the panels go when the view's dockspace has no layout yet.
  virtual void buildDefaultLayout(ImGuiID /*dockspace*/) {}

  bool open = true;

protected:
  // A panel's full window name, unique among all views. DockBuilderDockWindow
  // takes the same name.
  std::string panelName(std::string_view title) const { return std::format("{}###{}/{}", title, key(), title); }

  // Begins one of the view's windows, which can only dock into this view.
  // Always followed by ImGui::End, like ImGui::Begin.
  bool beginPanel(std::string_view title, const ImGuiWindowClass &window_class) const {
    ImGui::SetNextWindowClass(&window_class);
    return ImGui::Begin(panelName(title).c_str());
  }
};

} // namespace strafe::editor
