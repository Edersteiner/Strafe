#include "map/map_edit_context.h"

#include "core/project.h"

#include "strafe/core/json.h"
#include "strafe/core/log.h"

#include <string>
#include <utility>

namespace strafe::editor {

MapEditContext::MapEditContext(std::string path) : path_(std::move(path)), file_(path_) { load(); }

void MapEditContext::load() {
  const std::optional<std::string> text = file_.read();
  document_ = text ? json::fromString<MapDocument>(*text, path_) : std::nullopt;
  history_.reset(document_.value_or(MapDocument{}));
  disk_version_ = std::nullopt;
  selection_ = std::nullopt;
  scene_stale_ = true;
}

bool MapEditContext::save() {
  if (!document_) {
    return false;
  }
  const std::optional<std::string> text = json::toString(*document_);
  if (!text || !file_.write(*text)) {
    log::error("{}: couldn't save the map", path_);
    return false;
  }
  history_.saved();
  disk_version_ = std::nullopt;
  log::info("Saved {}", path_);
  return true;
}

void MapEditContext::resolveDiskChange(DiskChoice choice) {
  if (!disk_version_) {
    return;
  }
  if (choice == DiskChoice::Reload) {
    showDiskVersion(std::move(*disk_version_));
  } else if (choice == DiskChoice::KeepMine) {
    disk_version_ = std::nullopt;
  }
}

void MapEditContext::checkDisk() {
  const std::optional<std::string> text = file_.takeChange();
  if (!text) {
    return;
  }
  // A version that can't be read is logged, and the next change tries again.
  std::optional<MapDocument> changed = json::fromString<MapDocument>(*text, path_);
  if (!changed) {
    return;
  }
  if (document_ && history_.unsaved()) {
    disk_version_ = std::move(changed);
    return;
  }
  showDiskVersion(std::move(*changed));
}

void MapEditContext::showDiskVersion(MapDocument document) {
  if (document_) {
    document_ = std::move(document);
    history_.loaded(*document_);
  } else {
    document_ = std::move(document);
    history_.reset(*document_);
  }
  disk_version_ = std::nullopt;
  if (selection_ && !contains(*document_, *selection_)) {
    selection_ = std::nullopt;
  }
  scene_stale_ = true;
  log::info("{} changed on disk, so it was read again", path_);
}

void MapEditContext::edited(bool changed, bool finished) {
  if (document_) {
    history_.edited(*document_, changed, finished);
  }
  scene_stale_ = scene_stale_ || changed;
}

void MapEditContext::apply(DocumentAction action) {
  switch (action) {
  case DocumentAction::Undo:
    scene_stale_ = (document_ && history_.undo(*document_)) || scene_stale_;
    break;
  case DocumentAction::Redo:
    scene_stale_ = (document_ && history_.redo(*document_)) || scene_stale_;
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
  if (selection_ && (!document_ || !contains(*document_, *selection_))) {
    selection_ = std::nullopt;
  }
}

DocumentState MapEditContext::documentState() const {
  return {.can_undo = history_.canUndo(), .can_redo = history_.canRedo(), .unsaved = history_.unsaved()};
}

void MapEditContext::removeSelected() {
  if (!document_ || !selection_) {
    return;
  }
  remove(*document_, *selection_);
  selection_ = std::nullopt;
  edited(true, true);
}

void MapEditContext::duplicateSelected() {
  if (!document_ || !selection_ || !contains(*document_, *selection_)) {
    return;
  }
  MapDocument &document = *document_;
  if (selection_->kind == MapItem::Kind::Brush) {
    document.brushes.push_back(document.brushes[selection_->index]);
    selection_ = MapItem{.kind = MapItem::Kind::Brush, .index = document.brushes.size() - 1};
  } else {
    document.entities.push_back(document.entities[selection_->index]);
    selection_ = MapItem{.kind = MapItem::Kind::Entity, .index = document.entities.size() - 1};
  }
  edited(true, true);
}

std::optional<OrientedBox> MapEditContext::boundsOf(MapItem item) const {
  if (!document_ || !contains(*document_, item)) {
    return std::nullopt;
  }
  if (item.kind == MapItem::Kind::Entity) {
    return scene_built_ ? scene_.bounds(item.index) : std::nullopt;
  }
  const world::Brush &brush = document_->brushes[item.index];
  return OrientedBox{
      .transform = {.position = (brush.min + brush.max) * 0.5f}, .half_size = (brush.max - brush.min) * 0.5f};
}

void MapEditContext::update(const Project &project) {
  checkDisk();
  if (!document_) {
    return;
  }
  scene_stale_ = definitions_.forgetChanged() || scene_stale_;
  if (scene_stale_) {
    scene_.rebuild(*document_, definitions_, project);
    scene_stale_ = false;
    scene_built_ = true;
  }
}

} // namespace strafe::editor
