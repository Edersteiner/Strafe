#pragma once

#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace strafe::editor {

// A folder and the folders inside it, read from disk once, so drawing a tree
// of them doesn't touch the file system every frame.
struct Folder {
  std::filesystem::path path;
  std::string name;
  // Sorted by name, ignoring case.
  std::vector<Folder> children;
};

// One thing directly inside a folder, from listFolder.
struct FolderEntry {
  std::filesystem::path path;
  std::string name;
  bool is_folder = false;
};

// What's directly inside folder: its folders first, then its files, each
// sorted by name ignoring case. Hidden ones and symlinks are left out, as in
// scanFolders.
std::vector<FolderEntry> listFolder(const std::filesystem::path &folder);

// Every folder under root, without hidden ones (a leading dot, like .strafe)
// or symlinks, which could loop. Folders that can't be read are left empty.
Folder scanFolders(const std::filesystem::path &root, std::string name);

// Files under the content root with one of the extensions, like ".entity",
// as sorted paths relative to it, then the engine's own, like
// "engine:materials/prototype/dark/grid.material". Hidden folders and build/
// are left out, since games don't load from them.
std::vector<std::string> findFiles(std::span<const std::string_view> extensions);

// A file's name with the folder it's in, like "dark/grid.material", short
// enough for a picker while telling apart files that share a name.
std::string fileLabel(std::string_view path);

} // namespace strafe::editor
