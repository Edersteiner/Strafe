#include "strafe/app_data.h"

#include "strafe/core/json.h"
#include "strafe/core/log.h"

#include <cassert>
#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>

namespace strafe {

const std::filesystem::path *AppData::folder_ = nullptr;

const std::filesystem::path &AppData::folder() {
  assert(folder_ && "AppData is only usable from App::onInit until App::onShutdown returns");
  return *folder_;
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
