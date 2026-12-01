#include "core/game_runner.h"

#include "core/process.h"
#include "core/project.h"

#include <SDL3/SDL_timer.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace strafe::editor {

namespace {

// Oldest lines are dropped past this.
constexpr size_t kMaxLines = 10000;

// xmake prints "error:" and "warning:", and the engine's log "ERROR" and "WARN".
OutputLine::Kind kindOf(std::string_view text) {
  if (text.find("error:") != std::string_view::npos || text.find(" ERROR ") != std::string_view::npos) {
    return OutputLine::Kind::Error;
  }
  if (text.find("warning:") != std::string_view::npos || text.find(" WARN ") != std::string_view::npos) {
    return OutputLine::Kind::Warning;
  }
  return OutputLine::Kind::Plain;
}

double secondsSince(uint64_t start_ms) { return static_cast<double>(SDL_GetTicks() - start_ms) / 1000.0; }

} // namespace

void GameRunner::build(const Project &project) { startBuild(project, false); }

void GameRunner::play(const Project &project) { startBuild(project, true); }

void GameRunner::startBuild(const Project &project, bool then_run) {
  if (state_ != State::Idle) {
    return;
  }
  output_.clear();
  name_ = project.name;
  run_after_build_ = then_run;
  // -y answers yes if xmake asks to install packages, since nobody can type here.
  const std::array<std::string, 4> args{"xmake", "build", "-y", project.name};
  addLine(std::format("xmake build -y {}", project.name), OutputLine::Kind::Note);
  if (project.xmake_project.empty()) {
    addLine(std::format("{} isn't inside an xmake project", project.root.string()), OutputLine::Kind::Error);
    last_build_failed_ = true;
    return;
  }
  std::string error;
  // In the root project's folder, since xmake warns when started below it.
  if (!process_.start(args, project.xmake_project, error)) {
    addLine(std::format("Can't start xmake: {}. Is it on PATH?", error), OutputLine::Kind::Error);
    last_build_failed_ = true;
    return;
  }
  started_ms_ = SDL_GetTicks();
  state_ = State::Building;
}

void GameRunner::run(const std::filesystem::path &executable) {
  run_after_build_ = false;
  if (state_ != State::Idle) {
    return;
  }
  if (executable.empty()) {
    addLine("The game data doesn't name the game's executable. Rebuild the game.", OutputLine::Kind::Error);
    return;
  }
  addLine(std::format("Running {}", executable.string()), OutputLine::Kind::Note);
  const std::array<std::string, 1> args{executable.string()};
  std::string error;
  // In its own folder, as xmake run would.
  if (!process_.start(args, executable.parent_path(), error)) {
    addLine(std::format("Can't start {}: {}", name_, error), OutputLine::Kind::Error);
    return;
  }
  started_ms_ = SDL_GetTicks();
  state_ = State::Running;
}

void GameRunner::stop() { process_.stop(); }

std::optional<GameRunner::Event> GameRunner::update() {
  const std::optional<int> exit_code = process_.update([this](std::string_view line) { addOutput(line); });
  if (!exit_code) {
    return std::nullopt;
  }
  const State finished = std::exchange(state_, State::Idle);
  if (finished == State::Building) {
    last_build_failed_ = *exit_code != 0;
    if (last_build_failed_) {
      addLine(std::format("Build failed with exit code {}", *exit_code), OutputLine::Kind::Error);
      run_after_build_ = false;
      return Event::BuildFailed;
    }
    addLine(std::format("Built {} in {:.1f} s", name_, secondsSince(started_ms_)), OutputLine::Kind::Note);
    return Event::BuildSucceeded;
  }
  addLine(
      std::format("{} ended with exit code {} after {:.1f} s", name_, *exit_code, secondsSince(started_ms_)),
      *exit_code == 0 ? OutputLine::Kind::Note : OutputLine::Kind::Error);
  return Event::GameEnded;
}

void GameRunner::addLine(std::string text, OutputLine::Kind kind) {
  output_.push_back({.text = std::move(text), .kind = kind});
  while (output_.size() > kMaxLines) {
    output_.pop_front();
  }
}

void GameRunner::addOutput(std::string_view text) { addLine(std::string(text), kindOf(text)); }

} // namespace strafe::editor
