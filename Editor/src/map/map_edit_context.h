#pragma once

#include "core/document_file.h"
#include "core/entity_definitions.h"
#include "core/undo_history.h"
#include "map/map_document.h"
#include "map/map_scene.h"
#include "ui/widgets/document_buttons.h"

#include "strafe/core/json_value.h"
#include "strafe/gizmos.h"

#include <optional>
#include <string>
#include <vector>

namespace strafe::editor {

struct Project;

// What the tools share from the tool settings bar's general settings.
struct MapSettings {
  // The grid's cell size, which moves and new brushes snap to.
  float grid_size = 1.0f;
  HandleMode handle_mode = HandleMode::Translate;
  // Textures move, turn and stretch with the brushes their faces are on.
  bool texture_lock = true;
};

// What the map view's panels and tools edit and read: the document with its
// undo history, the selection, and the scene spawned from the document.
class MapEditContext {
public:
  // Reads the file, which logs why when it can't.
  explicit MapEditContext(std::string path);

  const std::string &path() const { return path_; }
  // Null when the file can't be read.
  MapDocument *document() { return document_ ? &*document_ : nullptr; }
  const MapDocument *document() const { return document_ ? &*document_ : nullptr; }

  // After a change to the document, or the end of an edit to it. An edit
  // that takes several frames, like a drag, is one undo step once it ends.
  void edited(bool changed, bool finished);
  // Undo, redo, save or reload.
  void apply(DocumentAction action);
  bool save();
  DocumentState documentState() const;
  // Another program changed the file while the document had unsaved
  // changes, so the view offers Reload or Keep Mine.
  bool changedOnDisk() const { return disk_version_.has_value(); }
  void resolveDiskChange(DiskChoice choice);

  // Whole brushes and entities. Empty while parts of brushes are selected.
  const std::vector<MapItem> &selection() const { return items_; }
  bool isSelected(MapItem item) const;
  // Selects only item, or nothing.
  void select(std::optional<MapItem> item);
  // Adds item to the whole items selected, or takes it away when it's
  // already one of them.
  void toggle(MapItem item);
  // Faces, edges and vertices of brushes, which the handles reshape
  // together. Empty while whole items are selected.
  const std::vector<BrushPart> &selectedParts() const { return parts_; }
  // Selects only part, or adds it to the parts selected, or takes it away
  // when it's already one of them.
  void selectPart(BrushPart part, bool toggle);
  void selectParts(std::vector<BrushPart> parts);
  // Steps out: from parts to the brushes they're on, and from whole items to
  // nothing.
  void selectLess();
  // A whole brush selected or one with parts selected, whose parts a click
  // picks.
  bool isOpen(size_t brush) const;
  // Removes the whole items selected.
  void removeSelected();
  // Adds a copy of each whole item selected in the same place, and selects
  // the copies.
  void duplicateSelected();
  // Around a brush, or an entity's mesh or marker. Empty for an entity
  // without a Transform.
  std::optional<OrientedBox> boundsOf(MapItem item) const;

  // Reads the file's new version when another program changed it, and
  // spawns the scene again when the document or a definition changed. Once a
  // frame, before anything reads the document or the scene.
  void update(const Project &project);
  const MapScene &scene() const { return scene_; }
  // Into this frame's views.
  void drawScene() {
    if (document_) {
      scene_.draw(*document_);
    }
  }
  // The scene has been spawned from the document at least once, so it has a
  // placement for each of its entities.
  bool sceneBuilt() const { return scene_built_; }
  // Spawns another document's entities into scene, from the same definitions
  // as the map's, like a preview of one about to be placed.
  void spawn(MapScene &scene, const MapDocument &document, const Project &project) {
    scene.rebuild(document, definitions_, project);
  }
  // The definition a placement places, or null when it can't be read.
  const json::Value *definition(const Project &project, const std::string &path) {
    return definitions_.find(project, path);
  }

  MapSettings &settings() { return settings_; }
  const MapSettings &settings() const { return settings_; }

private:
  // Reads the file again, which forgets unsaved changes and the undo history.
  void load();
  void checkDisk();
  // As an undo step, so the version before stays one undo away.
  void showDiskVersion(MapDocument document);

  std::string path_;
  DocumentFile file_;
  std::optional<MapDocument> document_;
  UndoHistory<MapDocument> history_;
  // The file's version after another program changed it, while the document
  // had unsaved changes, until Reload or Keep Mine.
  std::optional<MapDocument> disk_version_;
  // Drops what's selected that the document doesn't have any more.
  void pruneSelection();

  std::vector<MapItem> items_;
  std::vector<BrushPart> parts_;

  DefinitionCache definitions_;
  MapScene scene_;
  bool scene_stale_ = true;
  bool scene_built_ = false;

  MapSettings settings_;
};

} // namespace strafe::editor
