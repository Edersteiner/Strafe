#include "document_view.h"

#include "strafe/core/json.h"
#include "strafe/core/log.h"
#include "strafe/ui/widgets/text.h"

#include <imgui.h>

#include <filesystem>
#include <optional>
#include <string>
#include <utility>

namespace strafe::editor {

DocumentView::DocumentView(EditorApp &app, std::string path, std::string key)
    : app_(app), path_(std::move(path)), key_(std::move(key)), file_(path_) {}

std::string DocumentView::title() const { return std::filesystem::path(path_).filename().string(); }

void DocumentView::load() {
  document_ = std::nullopt;
  disk_version_ = std::nullopt;
  if (const std::optional<std::string> text = file_.read()) {
    document_ = json::fromString<json::Value>(*text, path_);
  }
  history_.reset(document_.value_or(json::Value{}));
  documentChanged(true);
}

void DocumentView::checkDisk() {
  const std::optional<std::string> text = file_.takeChange();
  if (!text) {
    return;
  }
  // A version that can't be read is logged, and the next change tries again.
  std::optional<json::Value> changed = json::fromString<json::Value>(*text, path_);
  if (!changed) {
    return;
  }
  if (document_ && history_.unsaved()) {
    disk_version_ = std::move(changed);
    return;
  }
  showDiskVersion(std::move(*changed));
}

void DocumentView::showDiskVersion(json::Value document) {
  if (document_) {
    document_ = std::move(document);
    history_.loaded(*document_);
  } else {
    document_ = std::move(document);
    history_.reset(*document_);
  }
  disk_version_ = std::nullopt;
  documentChanged(false);
  log::info("{} changed on disk, so it was read again", path_);
}

bool DocumentView::save() {
  if (!document_) {
    return false;
  }
  const std::optional<std::string> text = json::toString(*document_);
  if (!text || !file_.write(*text)) {
    log::error("{}: couldn't save it", path_);
    return false;
  }
  history_.saved();
  disk_version_ = std::nullopt;
  log::info("Saved {}", path_);
  return true;
}

void DocumentView::edited(const InspectResult &result) {
  if (!document_) {
    return;
  }
  history_.edited(*document_, result.changed, result.finished);
  if (result.changed) {
    documentChanged(false);
  }
}

void DocumentView::undo() {
  if (document_ && history_.undo(*document_)) {
    documentChanged(false);
  }
}

void DocumentView::redo() {
  if (document_ && history_.redo(*document_)) {
    documentChanged(false);
  }
}

void DocumentView::apply(DocumentAction action) {
  switch (action) {
  case DocumentAction::Undo:
    undo();
    break;
  case DocumentAction::Redo:
    redo();
    break;
  case DocumentAction::Save:
    save();
    break;
  case DocumentAction::Reload:
    load();
    break;
  case DocumentAction::None:
    break;
  }
}

void DocumentView::drawToolbar() {
  const float top = ImGui::GetCursorPosY();
  ui::heading(title(), path_);
  const float below = ImGui::GetCursorPosY();
  // The buttons go at the end of the title's line.
  ImGui::SetCursorPosY(top);
  apply(
      documentButtons({.can_undo = history_.canUndo(), .can_redo = history_.canRedo(), .unsaved = history_.unsaved()}));
  ImGui::SetCursorPosY(below);
  if (disk_version_) {
    switch (diskChangeNotice()) {
    case DiskChoice::Reload:
      showDiskVersion(std::move(*disk_version_));
      break;
    case DiskChoice::KeepMine:
      disk_version_ = std::nullopt;
      break;
    case DiskChoice::None:
      break;
    }
  }
}

} // namespace strafe::editor
