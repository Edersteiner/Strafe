#pragma once

#include "core/document_file.h"
#include "core/undo_history.h"
#include "ui/view.h"
#include "ui/widgets/document_buttons.h"
#include "ui/widgets/inspector.h"

#include "strafe/core/json_value.h"

#include <optional>
#include <string>

namespace strafe::editor {

class EditorApp;

// A view that edits one JSON file: reading and saving it, undo and redo, and
// noticing when another program changes it. The view itself draws the
// document and reacts to its changes in documentChanged.
class DocumentView : public View {
public:
  DocumentView(EditorApp &app, std::string path, std::string key);

  const std::string &key() const override { return key_; }
  std::string title() const override;
  bool unsaved() const override { return history_.unsaved(); }
  bool save() override;
  bool hasPanels() const override { return true; }

protected:
  // After anything changed the document: an edit, undo, redo, or reading the
  // file. reread is true when the file was read again, rather than edited.
  virtual void documentChanged(bool reread) = 0;

  // Reads the file again, which forgets unsaved changes and the undo history.
  // Called by the view's constructor, since it calls documentChanged.
  void load();
  // Takes the file's new version when another program changed it, or offers
  // to while there are unsaved changes. Once a frame.
  void checkDisk();
  // Keeps the undo history up to date after an edit of the document.
  void edited(const InspectResult &result);
  void apply(DocumentAction action);
  // The file's name with its buttons, and the notice about a change on disk.
  void drawToolbar();

  EditorApp &app_;
  const std::string path_;
  // Empty when the file can't be read.
  std::optional<json::Value> document_;

private:
  // As an undo step, so the version before stays one undo away.
  void showDiskVersion(json::Value document);
  void undo();
  void redo();

  std::string key_;
  DocumentFile file_;
  UndoHistory<json::Value> history_;
  // The file's version after another program changed it, while this had
  // unsaved changes, until Reload or Keep Mine.
  std::optional<json::Value> disk_version_;
};

} // namespace strafe::editor
