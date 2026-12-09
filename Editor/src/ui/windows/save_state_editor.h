#pragma once

#include "core/document_file.h"
#include "core/project.h"
#include "core/undo_history.h"
#include "ui/widgets/document_buttons.h"

#include "strafe/ecs/entity.h"
#include "strafe/world/save_file.h"

#include <imgui.h>

#include <cstddef>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace strafe::editor {

// The open game's saves, with the values of every saved component to edit,
// including [[state]] fields too.
class SaveStateEditor {
public:
  void draw(const std::optional<Project> &project);
  // Closes the save while the engine still runs, since its file is watched
  // through it.
  void shutdown() { select({}); }

  bool open = false;

private:
  // One saved entity, and where its components are in the save.
  struct SavedEntity {
    ecs::Entity id;
    std::string name;
    // Each component's pool, and its index in that pool.
    std::vector<std::pair<size_t, size_t>> components;
  };

  void listSaves();
  void select(const std::string &name);
  void load();
  // After save_ was replaced by another version, which may hold other entities.
  void indexEntities();
  void checkDisk();
  void showDiskVersion(world::SaveFile save);
  bool write();
  void apply(DocumentAction action);

  void drawSaveList();
  void drawSave(const Project &project);
  void drawEntityList();
  void drawEntity(const Project &project, world::SaveFile &save, const SavedEntity &entity);

  std::filesystem::path folder_;
  // The saves in folder_ by name, listed again every second.
  std::vector<std::string> names_;
  double listed_at_ = -1.0;

  std::string selected_;
  std::unique_ptr<DocumentFile> file_;
  std::optional<world::SaveFile> save_;
  // The file's version, changed by the game while save_ has unsaved changes.
  std::optional<world::SaveFile> disk_version_;
  UndoHistory<world::SaveFile> history_;
  std::vector<SavedEntity> entities_;
  std::optional<ecs::Entity> selected_entity_;
  ImGuiTextFilter filter_;
};

} // namespace strafe::editor
