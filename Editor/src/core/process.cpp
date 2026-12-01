#include "core/process.h"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_process.h>
#include <SDL3/SDL_properties.h>

#include <array>
#include <cstddef>
#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace strafe::editor {

namespace {

// Terminal colours and cursor movement, which programs like xmake print.
std::string withoutEscapes(std::string_view line) {
  std::string text;
  for (size_t i = 0; i < line.size(); ++i) {
    if (line[i] == '\x1b' && i + 1 < line.size() && line[i + 1] == '[') {
      i += 2;
      while (i < line.size() && (line[i] < 0x40 || line[i] > 0x7e)) {
        ++i;
      }
      continue;
    }
    if (line[i] != '\r') {
      text += line[i];
    }
  }
  return text;
}

} // namespace

ChildProcess::~ChildProcess() {
  if (process_ != nullptr) {
    SDL_KillProcess(process_, true);
    SDL_WaitProcess(process_, true, nullptr);
    SDL_DestroyProcess(process_);
  }
}

bool ChildProcess::start(
    std::span<const std::string> args, const std::filesystem::path &working_dir, std::string &error) {
  std::vector<const char *> argv;
  argv.reserve(args.size() + 1);
  for (const std::string &arg : args) {
    argv.push_back(arg.c_str());
  }
  argv.push_back(nullptr);
  const std::string folder = working_dir.string();

  const SDL_PropertiesID properties = SDL_CreateProperties();
  SDL_SetPointerProperty(properties, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, static_cast<void *>(argv.data()));
  SDL_SetStringProperty(properties, SDL_PROP_PROCESS_CREATE_WORKING_DIRECTORY_STRING, folder.c_str());
  SDL_SetNumberProperty(properties, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_NULL);
  SDL_SetNumberProperty(properties, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
  SDL_SetBooleanProperty(properties, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true);
  process_ = SDL_CreateProcessWithProperties(properties);
  SDL_DestroyProperties(properties);
  if (process_ == nullptr) {
    error = SDL_GetError();
    return false;
  }
  partial_.clear();
  return true;
}

std::optional<int> ChildProcess::update(const std::function<void(std::string_view)> &on_line) {
  if (process_ == nullptr) {
    return std::nullopt;
  }
  SDL_IOStream *output = SDL_GetProcessOutput(process_);
  std::array<char, 4096> buffer{};
  bool ended = output == nullptr;
  while (!ended) {
    const size_t read = SDL_ReadIO(output, buffer.data(), buffer.size());
    if (read == 0) {
      // Nothing more for now, unless the program closed its end.
      ended = SDL_GetIOStatus(output) != SDL_IO_STATUS_NOT_READY;
      if (!ended) {
        return std::nullopt;
      }
      break;
    }
    partial_.append(buffer.data(), read);
    size_t start = 0;
    for (size_t end = partial_.find('\n'); end != std::string::npos; end = partial_.find('\n', start)) {
      on_line(withoutEscapes(std::string_view(partial_).substr(start, end - start)));
      start = end + 1;
    }
    partial_.erase(0, start);
  }
  if (!partial_.empty()) {
    on_line(withoutEscapes(partial_));
    partial_.clear();
  }
  // Its output is closed, so it has ended or is about to.
  int exit_code = -1;
  SDL_WaitProcess(process_, true, &exit_code);
  SDL_DestroyProcess(process_);
  process_ = nullptr;
  return exit_code;
}

void ChildProcess::stop() {
  if (process_ != nullptr) {
    SDL_KillProcess(process_, false);
  }
}

} // namespace strafe::editor
