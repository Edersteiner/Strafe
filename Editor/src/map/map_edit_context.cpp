#include "map/map_edit_context.h"

#include "core/project.h"

#include "strafe/core/json.h"
#include "strafe/core/log.h"

#include <algorithm>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace strafe::editor {

MapEditContext::MapEditContext(std::string path) : path_(std::move(path)), file_(path_) { load(); }

void MapEditContext::load() {
  const std::optional<std::string> text = file_.read();
  document_ = text ? json::fromString<MapDocument>(*text, path_) : std::nullopt;
  history_.reset(document_.value_or(MapDocument{}));
  disk_version_ = std::nullopt;
  items_.clear();
  parts_.clear();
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
  pruneSelection();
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
  pruneSelection();
}

void MapEditContext::pruneSelection() {
  std::erase_if(items_, [&](MapItem item) { return !document_ || !contains(*document_, item); });
  std::erase_if(parts_, [&](const BrushPart &part) { return !document_ || !contains(*document_, part); });
}

bool MapEditContext::isSelected(MapItem item) const { return std::ranges::find(items_, item) != items_.end(); }

void MapEditContext::select(std::optional<MapItem> item) {
  items_.clear();
  parts_.clear();
  if (item) {
    items_.push_back(*item);
  }
}

void MapEditContext::toggle(MapItem item) {
  parts_.clear();
  if (std::erase(items_, item) == 0) {
    items_.push_back(item);
  }
}

void MapEditContext::selectPart(BrushPart part, bool toggle) {
  items_.clear();
  if (!toggle) {
    parts_ = {std::move(part)};
    return;
  }
  if (std::erase(parts_, part) == 0) {
    parts_.push_back(std::move(part));
  }
}

void MapEditContext::selectParts(std::vector<BrushPart> parts) {
  items_.clear();
  parts_ = std::move(parts);
}

void MapEditContext::selectLess() {
  if (parts_.empty()) {
    items_.clear();
    return;
  }
  for (const BrushPart &part : parts_) {
    const MapItem brush{.kind = MapItem::Kind::Brush, .index = part.brush};
    if (!isSelected(brush)) {
      items_.push_back(brush);
    }
  }
  parts_.clear();
}

bool MapEditContext::isOpen(size_t brush) const {
  return isSelected({.kind = MapItem::Kind::Brush, .index = brush}) ||
      std::ranges::any_of(parts_, [&](const BrushPart &part) { return part.brush == brush; });
}

DocumentState MapEditContext::documentState() const {
  return {.can_undo = history_.canUndo(), .can_redo = history_.canRedo(), .unsaved = history_.unsaved()};
}

void MapEditContext::removeSelected() {
  if (!document_ || items_.empty()) {
    return;
  }
  // Last first, since removing one moves the later ones of its kind down.
  std::vector<MapItem> items = items_;
  std::ranges::sort(items, std::greater{}, &MapItem::index);
  for (const MapItem item : items) {
    remove(*document_, item);
  }
  items_.clear();
  edited(true, true);
}

void MapEditContext::duplicateSelected() {
  if (!document_ || items_.empty()) {
    return;
  }
  MapDocument &document = *document_;
  std::vector<MapItem> copies;
  for (const MapItem item : items_) {
    if (!contains(document, item)) {
      continue;
    }
    if (item.kind == MapItem::Kind::Brush) {
      document.brushes.push_back(document.brushes[item.index]);
      copies.push_back({.kind = MapItem::Kind::Brush, .index = document.brushes.size() - 1});
    } else {
      document.entities.push_back(document.entities[item.index]);
      copies.push_back({.kind = MapItem::Kind::Entity, .index = document.entities.size() - 1});
    }
  }
  items_ = std::move(copies);
  edited(true, true);
}

std::optional<OrientedBox> MapEditContext::boundsOf(MapItem item) const {
  if (!document_ || !contains(*document_, item)) {
    return std::nullopt;
  }
  if (item.kind == MapItem::Kind::Entity) {
    return scene_built_ ? scene_.bounds(item.index) : std::nullopt;
  }
  const world::BrushBounds box = world::bounds(document_->brushes[item.index]);
  return OrientedBox{.transform = {.position = box.center()}, .half_size = box.size() * 0.5f};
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
