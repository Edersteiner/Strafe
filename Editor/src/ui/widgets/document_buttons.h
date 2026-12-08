#pragma once

#include <cstdint>

namespace strafe::editor {

// What a view editing a file can do from its buttons and shortcuts.
enum class DocumentAction : uint8_t { None, Undo, Redo, Save, Reload };

struct DocumentState {
  bool can_undo = false;
  bool can_redo = false;
  bool unsaved = false;
};

// Ctrl+S, Ctrl+Z, and Ctrl+Shift+Z or Ctrl+Y. Only for the selected view, so
// they're its shortcuts alone. Focused text fields take Ctrl+Z first, for
// their own undo.
DocumentAction documentShortcuts();

// Undo, redo, save and reload buttons on one line, ending at the right edge of
// the line the cursor is on. Reloading with unsaved changes asks first.
DocumentAction documentButtons(const DocumentState &state);

enum class DiskChoice : uint8_t { None, Reload, KeepMine };

// "Changed on disk" with Reload and Keep Mine buttons, on the cursor's line,
// for a document whose file another program changed while it had unsaved
// changes.
DiskChoice diskChangeNotice();

} // namespace strafe::editor
