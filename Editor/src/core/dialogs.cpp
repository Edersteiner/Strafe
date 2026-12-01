#include "core/dialogs.h"

#include "core/main_thread.h"
#include "strafe/core/log.h"

#include <SDL3/SDL_dialog.h>
#include <SDL3/SDL_error.h>

#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <utility>

namespace strafe::editor {

namespace {

struct FolderRequest {
  std::function<void(const std::filesystem::path &)> on_chosen;
};

} // namespace

void pickFolder(std::function<void(const std::filesystem::path &)> on_chosen) {
  auto request = std::make_unique<FolderRequest>(std::move(on_chosen));
  SDL_ShowOpenFolderDialog(
      [](void *userdata, const char *const *filelist, int /*filter*/) {
        const std::unique_ptr<FolderRequest> request(static_cast<FolderRequest *>(userdata));
        if (filelist == nullptr) {
          postToMainThread([error = std::string(SDL_GetError())] { log::error("Can't show the dialog: {}", error); });
        } else if (filelist[0] != nullptr) {
          postToMainThread([on_chosen = std::move(request->on_chosen), folder = std::filesystem::path(filelist[0])] {
            on_chosen(folder);
          });
        }
      },
      request.release(), nullptr, nullptr, false);
}

} // namespace strafe::editor
