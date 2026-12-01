#include "core/recent_projects.h"

#include <algorithm>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace strafe::editor {

void RecentProjects::remember(const std::filesystem::path &folder, std::string_view title) {
  const std::string path = folder.string();
  forget(path);
  projects.insert(projects.begin(), {.path = path, .title = std::string(title)});
  if (projects.size() > kMax) {
    projects.resize(kMax);
  }
}

void RecentProjects::forget(std::string_view path) {
  std::erase_if(projects, [&](const RecentProject &project) { return project.path == path; });
}

} // namespace strafe::editor
