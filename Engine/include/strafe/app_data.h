#pragma once

#include "strafe/core/json.h"
#include "strafe/core/reflect.h"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

namespace strafe {

class Application;

// Files that last between sessions, like saves and settings, in a folder of
// the app's own. Usable from App::onInit until App::onShutdown returns.
class AppData {
public:
  AppData() = delete;

  // AppConfig::organization, then app_id or else title, under
  // %APPDATA% on Windows, ~/Library/Application Support on macOS, and
  // ~/.local/share (or $XDG_DATA_HOME) on Linux. It exists. Empty if the
  // platform has no such folder, which was logged at startup.
  static const std::filesystem::path &folder();

  template <reflect::FileType T> static std::filesystem::path pathOf(std::string_view name) {
    return folder() / (std::string(name) + "." + std::string(reflect::TypeInfo<T>::file_extension));
  }

  template <reflect::FileType T> static std::optional<T> load(std::string_view name) {
    if (folder().empty()) {
      return std::nullopt;
    }
    const std::filesystem::path path = pathOf<T>(name);
    std::error_code error;
    if (!std::filesystem::exists(path, error)) {
      return std::nullopt;
    }
    return json::loadFile<T>(path.string());
  }

  template <reflect::FileType T> static bool save(std::string_view name, const T &value) {
    if (folder().empty()) {
      return false;
    }
    const std::filesystem::path path = pathOf<T>(name);
    const std::optional<std::string> text = json::detail::toString(value, path.string());
    return text && replaceFile(path, *text);
  }

private:
  friend class Application;

  static bool replaceFile(const std::filesystem::path &path, std::string_view text);

  // Set by Application while the app runs.
  static const std::filesystem::path *folder_;
};

} // namespace strafe
