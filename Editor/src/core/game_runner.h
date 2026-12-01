#pragma once

#include "core/process.h"
#include "core/project.h"

#include <cstdint>
#include <deque>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace strafe::editor {

// One line of what a build or the game printed, or of the runner's own notes.
struct OutputLine {
  enum class Kind : uint8_t { Plain, Note, Warning, Error };

  std::string text;
  Kind kind = Kind::Plain;
};

// Builds the open game with xmake and runs it, one at a time, keeping what
// they print.
class GameRunner {
public:
  enum class State : uint8_t { Idle, Building, Running };
  enum class Event : uint8_t { BuildSucceeded, BuildFailed, GameEnded };

  void build(const Project &project);
  // Builds, then waits for run, which EditorApp calls once it has reloaded the
  // game data the build wrote, since that names the executable.
  void play(const Project &project);
  void run(const std::filesystem::path &executable);
  void stop();

  // Reads output and moves on when a build or the game ends. Once a frame.
  std::optional<Event> update();

  State state() const { return state_; }
  // After BuildSucceeded: whether play asked for the game to run next.
  bool runsAfterBuild() const { return run_after_build_; }
  bool lastBuildFailed() const { return last_build_failed_; }

  const std::deque<OutputLine> &output() const { return output_; }
  void clearOutput() { output_.clear(); }

private:
  void startBuild(const Project &project, bool then_run);
  void addLine(std::string text, OutputLine::Kind kind);
  void addOutput(std::string_view text);

  ChildProcess process_;
  State state_ = State::Idle;
  bool run_after_build_ = false;
  bool last_build_failed_ = false;
  // When the current build or run started, for the note at its end.
  uint64_t started_ms_ = 0;
  std::string name_;
  std::deque<OutputLine> output_;
};

} // namespace strafe::editor
