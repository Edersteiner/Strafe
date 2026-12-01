#pragma once

#include <filesystem>
#include <string>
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

} // namespace strafe::editor
