#pragma once

#include <functional>

namespace strafe::editor {

// Runs task on the main thread at the start of the next frame. Safe from any
// thread, such as a dialog's.
void postToMainThread(std::function<void()> task);

// Runs everything posted so far. EditorApp::onUpdate calls it once per frame.
void runPostedTasks();

} // namespace strafe::editor
