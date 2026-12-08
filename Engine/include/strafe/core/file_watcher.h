#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <vector>

namespace strafe {

struct WatchId {
  uint32_t index = UINT32_MAX;
  uint32_t generation = 0;

  bool valid() const { return index != UINT32_MAX; }
  bool operator==(const WatchId &) const = default;
};

// Calls back when a file changes, by checking its modification time and size
// every poll. Polling only the files that were loaded needs no threads or
// platform code, and finds a file by its path even when an editor saves by
// replacing it.
class FileWatcher {
public:
  using ChangeFn = std::function<void()>;

  // How often poll looks at the files.
  static constexpr std::chrono::milliseconds kInterval{250};

  // on_change runs in poll once the file has stopped changing, so a file
  // written in parts is only read whole. A file that doesn't exist yet
  // counts as changed when it appears.
  WatchId watch(const std::filesystem::path &file, ChangeFn on_change);
  // Does nothing for an invalid or stale id.
  void unwatch(WatchId id);

  // Off stops looking at the files, but changes made meanwhile are noticed
  // once it's on again.
  void setEnabled(bool enabled) { enabled_ = enabled; }
  bool enabled() const { return enabled_; }

  // Calls back for every file at the next poll, as though each had changed,
  // even while off.
  void changeAll();

  // Runs the callbacks of files that changed. Callbacks may watch and unwatch.
  void poll();

  size_t count() const { return count_; }

private:
  // What tells one version of a file from another. Empty while it's missing.
  struct Stamp {
    std::filesystem::file_time_type time;
    uintmax_t size = 0;

    bool operator==(const Stamp &) const = default;
  };

  struct Watch {
    std::filesystem::path file;
    ChangeFn on_change;
    std::optional<Stamp> stamp;
    // Changed since the last call back, waiting for one poll without changes.
    bool settling = false;
    bool forced = false;
    uint32_t generation = 1;
    bool alive = false;
  };

  static std::optional<Stamp> stampOf(const std::filesystem::path &file);
  // Whether the watch should call back now.
  static bool check(Watch &watch);

  std::vector<Watch> watches_;
  std::vector<uint32_t> free_;
  size_t count_ = 0;
  bool enabled_ = true;
  std::chrono::steady_clock::time_point last_check_;
};

} // namespace strafe
