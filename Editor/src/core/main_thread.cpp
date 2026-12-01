#include "core/main_thread.h"

#include <functional>
#include <mutex>
#include <utility>
#include <vector>

namespace strafe::editor {

namespace {

std::mutex &tasksMutex() {
  static std::mutex mutex;
  return mutex;
}

std::vector<std::function<void()>> &tasks() {
  static std::vector<std::function<void()>> posted;
  return posted;
}

} // namespace

void postToMainThread(std::function<void()> task) {
  const std::lock_guard lock(tasksMutex());
  tasks().push_back(std::move(task));
}

void runPostedTasks() {
  std::vector<std::function<void()>> ready;
  {
    const std::lock_guard lock(tasksMutex());
    ready.swap(tasks());
  }
  // Outside the lock, since a task may post another.
  for (const std::function<void()> &task : ready) {
    task();
  }
}

} // namespace strafe::editor
