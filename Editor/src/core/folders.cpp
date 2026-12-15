#include "core/folders.h"

#include "strafe/core/utils.h"

#include <algorithm>
#include <array>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace strafe::editor {

// The depth is how deeply the game's folders nest, and symlinks are skipped,
// so recursing can't loop.
// NOLINTNEXTLINE(misc-no-recursion)
Folder scanFolders(const std::filesystem::path &root, std::string name) {
  Folder folder{.path = root, .name = std::move(name)};
  std::error_code error;
  for (std::filesystem::directory_iterator it(root, std::filesystem::directory_options::skip_permission_denied, error);
       !error && it != std::filesystem::directory_iterator(); it.increment(error)) {
    const std::filesystem::directory_entry &entry = *it;
    std::string child = entry.path().filename().string();
    if (child.starts_with('.') || entry.is_symlink(error) || !entry.is_directory(error)) {
      continue;
    }
    folder.children.push_back(scanFolders(entry.path(), std::move(child)));
  }
  std::ranges::sort(folder.children, [](const Folder &a, const Folder &b) {
    return utils::toLower(a.name) < utils::toLower(b.name);
  });
  return folder;
}

std::vector<FolderEntry> listFolder(const std::filesystem::path &folder) {
  std::vector<FolderEntry> entries;
  std::error_code error;
  for (std::filesystem::directory_iterator it(
           folder, std::filesystem::directory_options::skip_permission_denied, error);
       !error && it != std::filesystem::directory_iterator(); it.increment(error)) {
    const std::filesystem::directory_entry &entry = *it;
    std::string name = entry.path().filename().string();
    if (name.starts_with('.') || entry.is_symlink(error)) {
      continue;
    }
    entries.push_back({.path = entry.path(), .name = std::move(name), .is_folder = entry.is_directory(error)});
  }
  std::ranges::sort(entries, [](const FolderEntry &a, const FolderEntry &b) {
    if (a.is_folder != b.is_folder) {
      return a.is_folder;
    }
    return utils::toLower(a.name) < utils::toLower(b.name);
  });
  return entries;
}

namespace {

// The engine folders holding files games can load, like its materials.
constexpr std::array<std::string_view, 2> kEngineContent{"materials", "textures"};

// Adds the files under folder with one of the extensions, as paths relative to
// root after prefix.
void addFiles(
    const std::filesystem::path &root, const std::filesystem::path &folder, std::string_view prefix,
    std::span<const std::string_view> extensions, std::vector<std::string> &found) {
  std::error_code error;
  auto entry = std::filesystem::recursive_directory_iterator(
      folder, std::filesystem::directory_options::skip_permission_denied, error);
  for (; !error && entry != std::filesystem::recursive_directory_iterator(); entry.increment(error)) {
    const std::string name = entry->path().filename().string();
    std::error_code type_error;
    if (entry->is_directory(type_error)) {
      if (name.starts_with('.') || name == "build") {
        entry.disable_recursion_pending();
      }
      continue;
    }
    const std::string extension = utils::toLower(entry->path().extension().string());
    if (std::ranges::find(extensions, extension) != extensions.end()) {
      found.push_back(std::string(prefix) + entry->path().lexically_relative(root).generic_string());
    }
  }
}

} // namespace

std::vector<std::string> findFiles(std::span<const std::string_view> extensions) {
  std::vector<std::string> found;
  addFiles(utils::contentRoot(), utils::contentRoot(), "", extensions, found);
  const std::filesystem::path engine = utils::engineRoot();
  for (const std::string_view folder : kEngineContent) {
    addFiles(engine, engine / folder, utils::kEnginePrefix, extensions, found);
  }
  std::ranges::sort(found);
  return found;
}

std::string fileLabel(std::string_view path) {
  const std::filesystem::path file(path);
  const std::filesystem::path folder = file.parent_path().filename();
  return folder.empty() ? file.filename().string() : (folder / file.filename()).generic_string();
}

} // namespace strafe::editor
