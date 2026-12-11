#include "strafe/app_data.h"

#include "strafe/core/json.h"
#include "strafe/core/log.h"

#include <algorithm>
#include <cassert>
#include <cctype>
#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace strafe {

const std::filesystem::path *AppData::folder_ = nullptr;

const std::filesystem::path &AppData::folder() {
  assert(folder_ && "AppData is only usable from App::onInit until App::onShutdown returns");
  return *folder_;
}

bool AppData::isValidName(std::string_view name) {
  return !name.empty() && std::ranges::all_of(name, [](char c) {
    return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '-' || c == '_';
  });
}

std::vector<std::string> AppData::names(std::string_view extension) {
  std::vector<std::string> found;
  std::error_code error;
  for (const auto &entry : std::filesystem::directory_iterator(folder(), error)) {
    if (entry.path().extension() == extension) {
      found.push_back(entry.path().stem().string());
    }
  }
  std::ranges::sort(found);
  return found;
}

bool AppData::replaceFile(const std::filesystem::path &path, std::string_view text) {
  std::error_code error;
  std::filesystem::create_directories(path.parent_path(), error);
  if (error) {
    log::error("{}: can't create the folder: {}", path.parent_path().string(), error.message());
    return false;
  }
  std::filesystem::path temporary = path;
  temporary += ".tmp";
  if (!json::detail::writeText(temporary.string(), text)) {
    return false;
  }
  std::filesystem::rename(temporary, path, error);
  if (error) {
    log::error("{}: can't replace it: {}", path.string(), error.message());
    std::filesystem::remove(temporary, error);
    return false;
  }
  return true;
}

} // namespace strafe
