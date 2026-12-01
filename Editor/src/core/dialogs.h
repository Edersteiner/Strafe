#pragma once

#include <filesystem>
#include <functional>

namespace strafe::editor {

// Shows the system's folder dialog. on_chosen runs on the main thread, in a
// later frame, and only if a folder was picked.
void pickFolder(std::function<void(const std::filesystem::path &)> on_chosen);

} // namespace strafe::editor
