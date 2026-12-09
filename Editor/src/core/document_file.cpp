#include "core/document_file.h"

#include "strafe/core/json.h"
#include "strafe/core/utils.h"
#include "strafe/engine.h"

#include <filesystem>
#include <string>
#include <utility>

namespace strafe::editor {

namespace {

std::string onDisk(const std::string &path) {
  return std::filesystem::path(path).is_absolute() ? path : utils::contentPath(path);
}

} // namespace

DocumentFile::DocumentFile(std::string path)
    : path_(std::move(path)), file_(onDisk(path_)), watch_(Engine::watchFile(file_, [this] { changed_ = true; })) {}

DocumentFile::~DocumentFile() { Engine::unwatchFile(watch_); }

std::optional<std::string> DocumentFile::read() {
  changed_ = false;
  known_ = json::detail::readText(file_);
  return known_;
}

bool DocumentFile::write(std::string_view text) {
  if (!json::detail::writeText(file_, text)) {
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
  std::optional<std::string> text = json::detail::readText(file_);
  if (!text || text == known_) {
    return std::nullopt;
  }
  known_ = text;
  return text;
}

} // namespace strafe::editor
