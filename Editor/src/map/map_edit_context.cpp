#include "map/map_edit_context.h"

#include "core/project.h"

#include "strafe/core/log.h"

#include <imgui.h>

#include <string>
#include <utility>

namespace strafe::editor {

namespace {

// How often to look for definition files saved since the scene was spawned.
constexpr double kDefinitionCheckSeconds = 1.0;

} // namespace

MapEditContext::MapEditContext(std::string path) : path_(std::move(path)) { load(); }

void MapEditContext::load() {
  document_ = loadMapDocument(path_);
  history_.reset(document_.value_or(MapDocument{}));
  selection_ = std::nullopt;
  scene_stale_ = true;
}

bool MapEditContext::save() {
  if (!document_ || !saveMapDocument(path_, *document_)) {
    return false;
  }
  history_.saved();
  log::info("Saved {}", path_);
  return true;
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

void MapEditContext::updateScene(const Project &project) {
  if (!document_) {
    return;
  }
  const double now = ImGui::GetTime();
  if (now >= next_definition_check_) {
    next_definition_check_ = now + kDefinitionCheckSeconds;
    scene_stale_ = definitions_.forgetChanged() || scene_stale_;
  }
  if (scene_stale_) {
    scene_.rebuild(*document_, definitions_, project);
    scene_stale_ = false;
    scene_built_ = true;
  }
}

} // namespace strafe::editor
