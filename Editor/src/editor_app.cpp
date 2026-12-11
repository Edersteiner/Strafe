#include "editor_app.h"

#include "core/dialogs.h"
#include "core/main_thread.h"

#include "ui/menubar.h"
#include "ui/widgets/view_tabs.h"

#include "strafe/app_data.h"
#include "strafe/core/json.h"
#include "strafe/core/log.h"
#include "strafe/engine.h"
#include "strafe/game_data.h"
#include "strafe/input.h"

#include "ui/views/home_view.h"
#include "ui/views/start_view.h"
#include <imgui.h>
#include <imgui_internal.h>

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace strafe::editor {

namespace {

ImGuiID dockspaceId(const View &view) { return ImHashStr(view.key().c_str()); }

// Panels of the view with this dockspace can only dock into it.
ImGuiWindowClass panelClass(ImGuiID dockspace) {
  ImGuiWindowClass window_class;
  window_class.ClassId = dockspace;
  window_class.DockingAllowUnclassed = false;
  return window_class;
}

} // namespace

bool EditorApp::onInit() {
  // The editor's own world is empty, so there's nothing to save.
  Input::removeAction(input::kQuickSave);
  Input::removeAction(input::kQuickLoad);
  recent_projects_ = AppData::load<RecentProjects>(RecentProjects::kName).value_or(RecentProjects{});
  openView(std::make_unique<StartView>(*this));
  return true;
}

void EditorApp::onUpdate(float /*delta_seconds*/) {
  runPostedTasks();
  const std::optional<GameRunner::Event> event = runner_.update();
  if (event == GameRunner::Event::BuildSucceeded) {
    // Before running, since the reloaded data names the executable.
    reloadGameData();
    if (runner_.runsAfterBuild() && project_) {
      runner_.run(project_->game_data.executable);
    }
  } else if (event == GameRunner::Event::BuildFailed) {
    build_output_.open = true;
  }
}

void EditorApp::onShutdown() {
  // While the engine runs, since views watch files and free what they made
  // through it.
  views_.clear();
  save_state_editor_.shutdown();
}

void EditorApp::onRender() {
  // Before anything draws, so no view is used after it's gone, and a view
  // closed since the last frame doesn't show for one more.
  std::erase_if(views_, [](const std::unique_ptr<View> &view) { return !view->open; });

  showMenubar(*this);

  // Host window
  const ImGuiViewport *viewport = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(viewport->WorkPos);
  ImGui::SetNextWindowSize(viewport->WorkSize);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0.0f, 0.0f});
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
  constexpr ImGuiWindowFlags kHost = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
      ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoBringToFrontOnFocus |
      ImGuiWindowFlags_NoNavFocus;

  ImGui::Begin("##views", nullptr, kHost);
  ImGui::PopStyleVar(3);

  View *active = nullptr;
  // Draws a selected view into the host, or keeps a hidden one's layout.
  const auto show = [&](View &view, bool selected) {
    const ImGuiID dockspace = dockspaceId(view);
    // Before either DockSpace call, since even the keep alive one creates an
    // empty node, and a new tab isn't selected until its second frame.
    if (view.hasPanels() && ImGui::DockBuilderGetNode(dockspace) == nullptr) {
      view.buildDefaultLayout(dockspace);
    }
    const ImGuiWindowClass window_class = panelClass(dockspace);
    if (!selected) {
      if (view.hasPanels()) {
        // Keeps the hidden view's layout, so its panels stay docked.
        ImGui::DockSpace(dockspace, {0.0f, 0.0f}, ImGuiDockNodeFlags_KeepAliveOnly, &window_class);
      }
    } else if (view.hasPanels()) {
      ImGui::DockSpace(dockspace, {0.0f, 0.0f}, ImGuiDockNodeFlags_None, &window_class);
      active = &view;
    } else {
      // The host has no padding, so the contents get the usual window padding back.
      ImGui::BeginChild("##contents", {0.0f, 0.0f}, ImGuiChildFlags_AlwaysUseWindowPadding);
      view.drawContents();
      ImGui::EndChild();
    }
  };

  if (views_.size() == 1) {
    // A lone view fills the host without a tab bar, so it can't be closed either.
    select_key_.clear();
    show(*views_.front(), true);
  } else if (beginViewTabs("views")) {
    for (const std::unique_ptr<View> &view : views_) {
      const std::string label = view->title() + "###" + view->key();
      ImGuiTabItemFlags flags = view->unsaved() ? ImGuiTabItemFlags_UnsavedDocument : ImGuiTabItemFlags_None;
      if (view->key() == select_key_) {
        flags |= ImGuiTabItemFlags_SetSelected;
        select_key_.clear();
      }
      bool *close = view->closable() ? &view->open : nullptr;
      if (beginViewTab(label.c_str(), close, flags)) {
        show(*view, true);
        endViewTab();
      } else {
        show(*view, false);
      }
      // Its close button, which asks first when there's something to lose.
      if (!view->open && view->unsaved()) {
        view->open = true;
        closing_key_ = view->key();
      }
    }
    endViewTabs();
  }
  ImGui::End();
  drawClosePrompt();

  if (active != nullptr) {
    active->drawPanels(panelClass(dockspaceId(*active)));
  }

  // Extra tools
  game_data_explorer_.draw(project_);
  save_state_editor_.draw(project_);
  editor_log_.draw();
  build_output_.draw(runner_);
}

bool EditorApp::openProject(const std::filesystem::path &path) {
  std::filesystem::path root = std::filesystem::absolute(path).lexically_normal();
  if (!root.has_filename()) {
    root = root.parent_path();
  }
  if (!std::filesystem::exists(root)) {
    log::error("{}: project path does not exist", root.string());
    return false;
  }
  if (!std::filesystem::is_directory(root)) {
    log::error("{}: project path is not a directory", root.string());
    return false;
  }
  const std::string name = root.filename().string();
  const std::filesystem::path game_data = root / ".strafe" / (name + ".gamedata");
  if (!std::filesystem::is_regular_file(game_data)) {
    log::error(
        "{}: has no .strafe/{}.gamedata. Build the game first, or check that it's a Strafe game", root.string(), name);
    return false;
  }
  std::optional<gamedata::GameData> data = gamedata::load(game_data.string());
  if (!data) {
    return false;
  }
  project_ = {.root = root, .xmake_project = findXmakeProject(root), .name = name, .game_data = std::move(*data)};
  if (std::filesystem::is_regular_file(project_->dataPath())) {
    // A file that can't be read is logged, and the editor starts without it.
    project_->data = json::loadFile<ProjectData>(project_->dataPath().string()).value_or(ProjectData{});
  }

  log::info("Opened project {} at {}", name, root.string());
  // The game's assets and shaders load from its folder, as they would next to its executable.
  Engine::setContentRoot(root);
  recent_projects_.remember(root, project_->game_data.title);
  AppData::save(RecentProjects::kName, recent_projects_);

  // One game per session, so the start view isn't needed again.
  closeView(StartView::kKey);
  openView(std::make_unique<HomeView>(*this));

  return true;
}

void EditorApp::forgetRecentProject(std::string_view path) {
  recent_projects_.forget(path);
  AppData::save(RecentProjects::kName, recent_projects_);
}

bool EditorApp::reloadGameData() {
  if (!project_) {
    return false;
  }
  const std::filesystem::path game_data = project_->root / ".strafe" / (project_->name + ".gamedata");
  std::optional<gamedata::GameData> data = gamedata::load(game_data.string());
  if (!data) {
    return false;
  }
  project_->game_data = std::move(*data);
  log::info("Reloaded the game data of {}", project_->name);
  return true;
}

void EditorApp::chooseProject() {
  pickFolder([this](const std::filesystem::path &folder) { openProject(folder); });
}

void EditorApp::drawClosePrompt() {
  // The ### keeps one id, whatever the title says.
  constexpr const char *kPopup = "Unsaved Changes###close";
  if (!closing_key_.empty() && !ImGui::IsPopupOpen(kPopup)) {
    ImGui::OpenPopup(kPopup);
  }
  ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, {0.5f, 0.5f});
  if (!ImGui::BeginPopupModal(kPopup, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
    return;
  }
  const auto view =
      std::ranges::find_if(views_, [&](const std::unique_ptr<View> &other) { return other->key() == closing_key_; });
  const auto finish = [&] {
    closing_key_.clear();
    ImGui::CloseCurrentPopup();
  };
  if (view == views_.end()) {
    finish();
  } else {
    ImGui::Text("Save the changes to %s before closing it?", (*view)->title().c_str());
    ImGui::Spacing();
    if (ImGui::Button("Save")) {
      // A failed save keeps the view open, so nothing is lost.
      if ((*view)->save()) {
        (*view)->open = false;
      }
      finish();
    }
    ImGui::SameLine();
    if (ImGui::Button("Don't Save")) {
      (*view)->open = false;
      finish();
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
      finish();
    }
  }
  ImGui::EndPopup();
}

void EditorApp::closeView(std::string_view key) {
  for (const std::unique_ptr<View> &view : views_) {
    if (view->key() == key) {
      view->open = false;
    }
  }
}

void EditorApp::openView(std::unique_ptr<View> view) {
  std::string key = view->key();
  const auto open =
      std::ranges::find_if(views_, [&](const std::unique_ptr<View> &other) { return other->key() == key; });
  if (open == views_.end()) {
    views_.push_back(std::move(view));
  }
  select_key_ = std::move(key);
}

} // namespace strafe::editor
