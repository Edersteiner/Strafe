#pragma once

#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>

struct SDL_Process;

namespace strafe::editor {

// A program the editor runs, like xmake or the game, whose output it reads a
// line at a time without waiting. Its errors come in with its output.
class ChildProcess {
public:
  ChildProcess() = default;
  // Ends a program that's still running.
  ~ChildProcess();
  ChildProcess(const ChildProcess &) = delete;
  ChildProcess &operator=(const ChildProcess &) = delete;

  // Starts args[0], which is looked up on PATH when it has no folder, in
  // working_dir. False with the reason in error when it can't start.
  bool start(std::span<const std::string> args, const std::filesystem::path &working_dir, std::string &error);
  bool running() const { return process_ != nullptr; }

  // Passes on whatever output has arrived, a line at a time, then returns the
  // exit code once the program has ended and all of its output is read. Called
  // once a frame.
  std::optional<int> update(const std::function<void(std::string_view)> &on_line);

  // Asks the program to end, which shows up in update as usual.
  void stop();

private:
  SDL_Process *process_ = nullptr;
  // Output after the last full line.
  std::string partial_;
};

} // namespace strafe::editor
