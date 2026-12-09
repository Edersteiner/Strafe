#pragma once

#include "core/game_runner.h"
#include "core/project.h"
#include "core/recent_projects.h"

#include "ui/view.h"
#include "ui/windows/build_output.h"
#include "ui/windows/editor_log.h"
#include "ui/windows/game_data_explorer.h"
#include "ui/windows/save_state_editor.h"

#include "strafe/app.h"

#include <filesystem>
#include <optional>
#include <string_view>

namespace strafe::editor {

class EditorApp : public App {
public:
  bool onInit() override;
  void onUpdate(float delta_seconds) override;
  void onRender() override;
  void onShutdown() override;

  bool openProject(const std::filesystem::path &path);
  // Asks for a game folder with the system's dialog, then opens it.
  void chooseProject();
  // Reads the open game's .gamedata again, after a build wrote it. Keeps the
  // old data when the new file can't be read.
  bool reloadGameData();

  void openView(std::unique_ptr<View> view);
  // Closes the view with this key, if one is open, at the start of the next frame.
  void closeView(std::string_view key);

  std::optional<Project> &project() { return project_; }

  GameDataExplorer &gameDataExplorer() { return game_data_explorer_; }
  SaveStateEditor &saveStateEditor() { return save_state_editor_; }
  EditorLog &editorLog() { return editor_log_; }
  BuildOutput &buildOutput() { return build_output_; }
  GameRunner &runner() { return runner_; }
  const RecentProjects &recentProjects() const { return recent_projects_; }
  // Drops a folder from the recent projects, like one that no longer exists.
  void forgetRecentProject(std::string_view path);

private:
  // Asks whether to save a view whose tab was closed with unsaved changes.
  void drawClosePrompt();

  EditorLog editor_log_;
  GameDataExplorer game_data_explorer_;
  SaveStateEditor save_state_editor_;
  BuildOutput build_output_;
  GameRunner runner_;

  std::optional<Project> project_;
  RecentProjects recent_projects_;

  std::vector<std::unique_ptr<View>> views_;
  std::string select_key_;
  // The view drawClosePrompt asks about, or empty.
  std::string closing_key_;
};

} // namespace strafe::editor
