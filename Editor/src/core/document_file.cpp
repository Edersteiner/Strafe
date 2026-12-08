#include "core/document_file.h"

#include "strafe/core/json.h"
#include "strafe/core/utils.h"
#include "strafe/engine.h"

#include <utility>

namespace strafe::editor {

DocumentFile::DocumentFile(std::string path)
    : path_(std::move(path)), watch_(Engine::watchFile(utils::contentPath(path_), [this] { changed_ = true; })) {}

DocumentFile::~DocumentFile() { Engine::unwatchFile(watch_); }

std::optional<std::string> DocumentFile::read() {
  changed_ = false;
  known_ = json::detail::readText(utils::contentPath(path_));
  return known_;
}

bool DocumentFile::write(std::string_view text) {
  if (!json::detail::writeText(utils::contentPath(path_), text)) {
    return false;
  }
  known_ = std::string(text);
  return true;
}

std::optional<std::string> DocumentFile::takeChange() {
  if (!changed_) {
    return std::nullopt;
  }
  changed_ = false;
  std::optional<std::string> text = json::detail::readText(utils::contentPath(path_));
  if (!text || text == known_) {
    return std::nullopt;
  }
  known_ = text;
  return text;
}

} // namespace strafe::editor
