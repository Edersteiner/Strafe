#pragma once

namespace strafe {

// The strafe.app rule writes this next to a debug binary, naming the folders the
// staged files are copied from.
inline constexpr const char *kSourceFoldersFile = ".strafe-sources.json";

// Moves the content root and the engine root to the source folders the
// binary was built from, so edits to them reach a running app. A folder
// that's missing, such as on another computer, keeps the staged copy.
void useSourceFolders();

} // namespace strafe
