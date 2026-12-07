#include "core/source_folders.h"

#include "strafe/core/json.h"
#include "strafe/core/log.h"
#include "strafe/core/utils.h"

#include <array>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

namespace strafe {

namespace {

struct SourceFolders {
  // The app's folder, with its assets/ and shaders/.
  std::string content;
  // The engine's folder, with its shaders/ and fonts/.
  std::string engine;
};

std::optional<SourceFolders> readSourceFolders(const std::string &path) {
  const std::optional<std::string> text = json::detail::readText(path);
  if (!text) {
    return std::nullopt;
  }
  json::detail::InputDocument document(path);
  if (!document.parse(*text)) {
    return std::nullopt;
  }
  static constexpr std::array<std::string_view, 2> kFields{"content", "engine"};
  SourceFolders folders;
  const bool ok = document.root().forEachMember("the source folders", [&](std::string_view key, json::Reader member) {
    if (key == "content") {
      return member.readString(folders.content);
    }
    if (key == "engine") {
      return member.readString(folders.engine);
    }
    member.unknownName("a source folder", key, kFields);
    return false;
  });
  return ok ? std::optional(folders) : std::nullopt;
}

bool isFolder(const std::string &path) {
  std::error_code error;
  return !path.empty() && std::filesystem::is_directory(path, error);
}

} // namespace

void useSourceFolders() {
  const std::string path = utils::basePath() + kSourceFoldersFile;
  std::error_code error;
  if (!std::filesystem::exists(path, error)) {
    log::info("Content and engine files from the staged copies, since there's no {}", kSourceFoldersFile);
    return;
  }
  const std::optional<SourceFolders> folders = readSourceFolders(path);
  if (!folders) {
    return;
  }
  if (isFolder(folders->content)) {
    utils::setContentRoot(folders->content);
    log::info("Content from {}", folders->content);
  } else {
    log::info("Content from the staged files, since {} is missing", folders->content);
  }
  if (isFolder(folders->engine)) {
    utils::setEngineRoot(folders->engine);
    log::info("Engine files from {}", folders->engine);
  } else {
    log::info("Engine files from the staged copy, since {} is missing", folders->engine);
  }
}

} // namespace strafe
