#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace strafe::editor {

// A game the editor opened before.
struct [[reflect]] RecentProject {
  // The game's folder.
  std::string path;
  // Its title when it was last opened, shown before it's opened again.
  std::string title;
};

// The games the editor opened, newest first. Kept in AppData between
// sessions, as recent.projects.
struct [[reflect, file("projects")]] RecentProjects {
  static constexpr std::string_view kName = "recent";
  // Older ones are forgotten past this.
  static constexpr size_t kMax = 8;

  std::vector<RecentProject> projects;

  // Moves folder to the front, adding it when it's new.
  void remember(const std::filesystem::path &folder, std::string_view title);
  void forget(std::string_view path);
};

} // namespace strafe::editor

#include "core/recent_projects.gen.h"
