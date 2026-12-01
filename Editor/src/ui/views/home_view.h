#pragma once

#include "core/folders.h"
#include "core/project.h"
#include "ui/view.h"

#include <imgui.h>

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace strafe::editor {

class EditorApp;

// The open game's main page, which opens with it and stays open.
// Shows a file browser of the game directory.
class HomeView : public View {
public:
  static constexpr std::string_view kKey = "home";

  explicit HomeView(EditorApp &app) : app_(app) {}

  const std::string &key() const override { return key_; }
  std::string title() const override { return "Home"; }
  bool closable() const override { return false; }

  void drawContents() override;

private:
  // Reads the game's folders again, keeping the selection if it still exists.
  void refresh(const Project &project);
  // The breadcrumbs, search box and grid for the selected folder.
  void drawBrowser(const Project &project);
  void drawBreadcrumbs(const Project &project);

  EditorApp &app_;
  std::string key_{kKey};
  // Read when the view first draws, and again on Refresh.
  std::optional<Folder> folders_;
  // A path, not a pointer into folders_, so it survives a refresh.
  std::filesystem::path selected_folder_;

  // What's in listed_folder_, read again when selected_folder_ changes or on Refresh.
  std::vector<FolderEntry> entries_;
  std::filesystem::path listed_folder_;
  std::filesystem::path selected_entry_;
  ImGuiTextFilter search_;
};

} // namespace strafe::editor
