#pragma once

#include "strafe/core/file_watcher.h"

#include <optional>
#include <string>
#include <string_view>

namespace strafe::editor {

// The file a view edits, which tells when another program, or git, changes
// it. The editor's own saves aren't changes, since the file then holds the
// text it remembers.
class DocumentFile {
public:
  // A path relative to the content root, like "assets/maps/keep.map", or an
  // absolute one, like a save's in the game's data folder.
  explicit DocumentFile(std::string path);
  ~DocumentFile();

  DocumentFile(const DocumentFile &) = delete;
  DocumentFile &operator=(const DocumentFile &) = delete;

  const std::string &path() const { return path_; }

  // Empty when the file can't be read, which is logged.
  std::optional<std::string> read();
  bool write(std::string_view text);

  // The file's new text, once for each change since the last read, write or
  // change.
  std::optional<std::string> takeChange();

private:
  std::string path_;
  // Where path_ is on disk.
  std::string file_;
  WatchId watch_;
  // What the file held when the editor last read or wrote it.
  std::optional<std::string> known_;
  bool changed_ = false;
};

} // namespace strafe::editor
