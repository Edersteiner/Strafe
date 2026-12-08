#include "strafe/core/file_watcher.h"

#include <system_error>
#include <utility>

namespace strafe {

WatchId FileWatcher::watch(const std::filesystem::path &file, ChangeFn on_change) {
  uint32_t index = 0;
  if (free_.empty()) {
    index = static_cast<uint32_t>(watches_.size());
    watches_.emplace_back();
  } else {
    index = free_.back();
    free_.pop_back();
  }
  Watch &watch = watches_[index];
  watch.file = file;
  watch.on_change = std::move(on_change);
  watch.stamp = stampOf(file);
  watch.settling = false;
  watch.forced = false;
  watch.alive = true;
  ++count_;
  return {.index = index, .generation = watch.generation};
}

void FileWatcher::unwatch(WatchId id) {
  if (id.index >= watches_.size()) {
    return;
  }
  Watch &watch = watches_[id.index];
  if (!watch.alive || watch.generation != id.generation) {
    return;
  }
  watch.alive = false;
  watch.on_change = nullptr;
  ++watch.generation;
  free_.push_back(id.index);
  --count_;
}

void FileWatcher::changeAll() {
  for (Watch &watch : watches_) {
    watch.forced = watch.alive;
  }
}

void FileWatcher::poll() {
  const auto now = std::chrono::steady_clock::now();
  const bool look = enabled_ && now - last_check_ >= kInterval;
  if (look) {
    last_check_ = now;
  }

  // Collected first, since a callback can watch more files, which moves the
  // watches, or unwatch the one that's running.
  std::vector<WatchId> changed;
  for (uint32_t i = 0; i < watches_.size(); ++i) {
    Watch &watch = watches_[i];
    if (!watch.alive) {
      continue;
    }
    const bool settled = look && check(watch);
    if (settled || watch.forced) {
      watch.forced = false;
      changed.push_back({.index = i, .generation = watch.generation});
    }
  }

  for (const WatchId id : changed) {
    const Watch &watch = watches_[id.index];
    if (watch.alive && watch.generation == id.generation) {
      const ChangeFn on_change = watch.on_change;
      on_change();
    }
  }
}

std::optional<FileWatcher::Stamp> FileWatcher::stampOf(const std::filesystem::path &file) {
  std::error_code error;
  const std::filesystem::file_time_type time = std::filesystem::last_write_time(file, error);
  if (error) {
    return std::nullopt;
  }
  const uintmax_t size = std::filesystem::file_size(file, error);
  if (error) {
    return std::nullopt;
  }
  return Stamp{.time = time, .size = size};
}

bool FileWatcher::check(Watch &watch) {
  const std::optional<Stamp> stamp = stampOf(watch.file);
  if (stamp != watch.stamp) {
    watch.stamp = stamp;
    watch.settling = true;
    return false;
  }
  // A file that's gone may be mid save, so it waits until it's back.
  if (watch.settling && watch.stamp) {
    watch.settling = false;
    return true;
  }
  return false;
}

} // namespace strafe
