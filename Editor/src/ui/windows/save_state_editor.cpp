#include "save_state_editor.h"

#include "ui/widgets/inspector.h"

#include "strafe/components/core/name.h"
#include "strafe/core/json.h"
#include "strafe/core/json_value.h"
#include "strafe/core/log.h"
#include "strafe/ecs/pool.h"
#include "strafe/ui/theme.h"
#include "strafe/ui/widgets/lists.h"
#include "strafe/ui/widgets/text.h"

#include <algorithm>
#include <cfloat>
#include <format>
#include <string_view>
#include <system_error>
#include <variant>

namespace strafe::editor {

namespace {

constexpr double kListInterval = 1.0;

std::string_view shortName(std::string_view component) {
  const size_t colon = component.rfind("::");
  return colon == std::string_view::npos ? component : component.substr(colon + 2);
}

} // namespace

void SaveStateEditor::draw(const std::optional<Project> &project) {
  if (!open) {
    return;
  }
  ImGui::SetNextWindowSize({900.0f, 560.0f}, ImGuiCond_FirstUseEver);
  if (!ImGui::Begin("Save State Editor", &open)) {
    ImGui::End();
    return;
  }
  const std::filesystem::path folder =
      project ? std::filesystem::path(project->game_data.data_folder) : std::filesystem::path();
  if (folder != folder_) {
    folder_ = folder;
    names_.clear();
    listed_at_ = -1.0;
    select({});
  }
  if (!project) {
    ui::textMuted("No project open");
  } else if (folder_.empty()) {
    ui::textMuted("The game data names no data folder. Building the game again writes it.");
  } else {
    if (listed_at_ < 0.0 || ImGui::GetTime() - listed_at_ > kListInterval) {
      listSaves();
    }
    checkDisk();
    drawSaveList();
    ImGui::BeginChild("save");
    drawSave(*project);
    ImGui::EndChild();
  }
  ImGui::End();
}

void SaveStateEditor::listSaves() {
  listed_at_ = ImGui::GetTime();
  names_.clear();
  std::error_code error;
  for (const auto &entry : std::filesystem::directory_iterator(folder_, error)) {
    if (entry.path().extension() == ".save") {
      names_.push_back(entry.path().stem().string());
    }
  }
  std::ranges::sort(names_);
}

void SaveStateEditor::select(const std::string &name) {
  selected_ = name;
  file_.reset();
  save_.reset();
  disk_version_.reset();
  entities_.clear();
  selected_entity_.reset();
  if (!name.empty()) {
    file_ = std::make_unique<DocumentFile>((folder_ / (name + ".save")).string());
    load();
  }
}

void SaveStateEditor::load() {
  disk_version_.reset();
  const std::optional<std::string> text = file_->read();
  save_ = text ? world::parseSave(*text, file_->path()) : std::nullopt;
  if (save_) {
    history_.reset(*save_);
  }
  indexEntities();
}

void SaveStateEditor::indexEntities() {
  entities_.clear();
  if (!save_) {
    return;
  }
  const std::string_view name_component = ecs::componentName<Name>();
  for (size_t pool = 0; pool < save_->pools.size(); ++pool) {
    const world::SavedPool &saved = save_->pools[pool];
    for (size_t index = 0; index < saved.components.size(); ++index) {
      const world::SavedComponent &component = saved.components[index];
      auto found = std::ranges::find(entities_, component.entity, &SavedEntity::id);
      if (found == entities_.end()) {
        entities_.push_back({.id = component.entity});
        found = entities_.end() - 1;
      }
      found->components.emplace_back(pool, index);
      if (saved.component == name_component) {
        const json::Value *value = component.value.find("value");
        const auto *text = value != nullptr ? std::get_if<std::string>(&value->data) : nullptr;
        found->name = text != nullptr ? *text : "";
      }
    }
  }
  std::ranges::sort(entities_, {}, [](const SavedEntity &entity) { return entity.id.index; });
}

void SaveStateEditor::checkDisk() {
  if (!file_) {
    return;
  }
  const std::optional<std::string> text = file_->takeChange();
  if (!text) {
    return;
  }
  // A version that can't be read is logged, and the next change tries again.
  std::optional<world::SaveFile> changed = world::parseSave(*text, file_->path());
  if (!changed) {
    return;
  }
  if (save_ && history_.unsaved()) {
    disk_version_ = std::move(changed);
    return;
  }
  showDiskVersion(std::move(*changed));
}

void SaveStateEditor::showDiskVersion(world::SaveFile save) {
  if (save_) {
    history_.loaded(save);
  } else {
    history_.reset(save);
  }
  save_ = std::move(save);
  disk_version_.reset();
  indexEntities();
  log::info("{} changed on disk, so it was read again", file_->path());
}

bool SaveStateEditor::write() {
  if (!save_) {
    return false;
  }
  const std::optional<std::string> text = json::detail::toString(*save_, file_->path());
  if (!text || !file_->write(*text)) {
    log::error("{}: couldn't save it", file_->path());
    return false;
  }
  history_.saved();
  disk_version_.reset();
  return true;
}

void SaveStateEditor::apply(DocumentAction action) {
  switch (action) {
  case DocumentAction::Undo:
    if (save_ && history_.undo(*save_)) {
      indexEntities();
    }
    break;
  case DocumentAction::Redo:
    if (save_ && history_.redo(*save_)) {
      indexEntities();
    }
    break;
  case DocumentAction::Save:
    write();
    break;
  case DocumentAction::Reload:
    load();
    break;
  case DocumentAction::None:
    break;
  }
}

void SaveStateEditor::drawSaveList() {
  if (ui::beginSidePanel("saves", 180.0f)) {
    if (names_.empty()) {
      ui::textMuted("No saves yet");
    }
    for (const std::string &name : names_) {
      if (ImGui::Selectable(name.c_str(), name == selected_) && name != selected_) {
        select(name);
      }
    }
  }
  ui::endSidePanel();
}

void SaveStateEditor::drawSave(const Project &project) {
  if (!file_) {
    ui::textMuted("Pick a save");
    return;
  }
  const float top = ImGui::GetCursorPosY();
  ui::heading(selected_, file_->path());
  const float below = ImGui::GetCursorPosY();
  // The buttons go at the end of the title's line.
  ImGui::SetCursorPosY(top);
  apply(documentButtons({
      .can_undo = history_.canUndo(),
      .can_redo = history_.canRedo(),
      .unsaved = save_ && history_.unsaved(),
  }));
  ImGui::SetCursorPosY(below);
  if (disk_version_) {
    switch (diskChangeNotice()) {
    case DiskChoice::Reload:
      showDiskVersion(std::move(*disk_version_));
      break;
    case DiskChoice::KeepMine:
      disk_version_.reset();
      break;
    case DiskChoice::None:
      break;
    }
  }
  if (!save_) {
    ui::textMuted("This save can't be read, see the editor log");
    return;
  }
  world::SaveFile &save = *save_;
  ui::textMuted(
      std::format(
          "{} entities on {}. The game reads it at its next load.", entities_.size(),
          save.map.empty() ? "no map" : save.map));
  ImGui::Spacing();

  drawEntityList();
  ImGui::BeginChild("components");
  const auto found =
      selected_entity_ ? std::ranges::find(entities_, *selected_entity_, &SavedEntity::id) : entities_.end();
  if (found == entities_.end()) {
    ui::textMuted("Pick an entity");
  } else {
    drawEntity(project, save, *found);
  }
  ImGui::EndChild();
}

void SaveStateEditor::drawEntityList() {
  if (ui::beginSidePanel("entities", 220.0f)) {
    filter_.Draw("##filter", -FLT_MIN);
    for (const SavedEntity &entity : entities_) {
      const std::string label = entity.name.empty() ? "Entity" : entity.name;
      if (!filter_.PassFilter(label.c_str())) {
        continue;
      }
      ImGui::PushID(static_cast<int>(entity.id.index));
      if (ui::selectableWithNote(label.c_str(), std::format("{}", entity.id), entity.id == selected_entity_)) {
        selected_entity_ = entity.id;
      }
      ImGui::PopID();
    }
  }
  ui::endSidePanel();
}

void SaveStateEditor::drawEntity(const Project &project, world::SaveFile &save, const SavedEntity &entity) {
  InspectResult result;
  for (const auto &[pool, index] : entity.components) {
    world::SavedPool &saved = save.pools[pool];
    json::Value &value = saved.components[index].value;
    ImGui::PushID(saved.component.c_str());
    const std::string label = std::string(shortName(saved.component)) + "###header";
    if (ImGui::CollapsingHeader(label.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
      ImGui::SetItemTooltip("%s", saved.component.c_str());
      if (project.findComponent(saved.component) != nullptr) {
        result |= inspect("values", project.game_data, saved.component, value, {.show_state = true});
      } else {
        ui::textMuted("The game has no such component, so it fails to load this save.");
        ImGui::PushFont(ui::monoFont(), ui::kMonoFontSize);
        ImGui::TextUnformatted(json::toString(value).value_or("?").c_str());
        ImGui::PopFont();
      }
      ImGui::Spacing();
    }
    ImGui::PopID();
  }
  history_.edited(save, result.changed, result.finished);
}

} // namespace strafe::editor
