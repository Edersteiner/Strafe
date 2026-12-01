#pragma once

#include "strafe/core/log.h"

#include <imgui.h>

#include <array>
#include <cstddef>
#include <deque>
#include <mutex>
#include <string>

namespace strafe::editor {

// The editor's own log
class EditorLog {
public:
  EditorLog();
  ~EditorLog();
  // The log holds this window's address until the destructor removes it.
  EditorLog(const EditorLog &) = delete;
  EditorLog &operator=(const EditorLog &) = delete;

  // Takes in new lines even while closed, so the history is complete.
  void draw();

  bool open = false;

private:
  struct Line {
    log::Level level = log::Level::Info;
    // From log::print, so it has no level or location.
    bool plain = false;
    double seconds = 0.0;
    // "file:line", empty for plain lines.
    std::string location;
    std::string text;
  };

  // Every level that has lines, and plain output after them.
  static constexpr size_t kFilters = static_cast<size_t>(log::Level::Off) + 1;

  // Runs on whichever thread logged, while the log holds its lock, so it only
  // copies the line into pending_.
  static void onLog(void *user, const log::Record &record);
  // Moves pending_ into lines_. Main thread only.
  void collect();
  bool shows(const Line &line) const;
  void copyShown() const;

  std::mutex pending_mutex_;
  std::deque<Line> pending_;
  std::deque<Line> lines_;

  // By level, with plain output last.
  std::array<bool, kFilters> shown_{true, true, true, true, true, true};
  ImGuiTextFilter filter_;
};

} // namespace strafe::editor
