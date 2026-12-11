#include "core/project.h"

#include "strafe/core/json.h"
#include "strafe/game_data.h"

#include <algorithm>
#include <filesystem>
#include <string_view>
#include <system_error>

namespace strafe::editor {

// Linear, since a game has tens of types. An index can replace this without
// changing callers.
const gamedata::Type *Project::findType(std::string_view type_name) const {
  const auto found = std::ranges::find(game_data.types, type_name, &gamedata::Type::name);
  return found == game_data.types.end() ? nullptr : &*found;
}

const gamedata::Component *Project::findComponent(std::string_view component_name) const {
  const auto found = std::ranges::find(game_data.components, component_name, &gamedata::Component::name);
  return found == game_data.components.end() ? nullptr : &*found;
}

std::filesystem::path Project::dataPath() const { return root / ".strafe" / "editor.project"; }

bool Project::saveData() const { return json::saveFile(dataPath().string(), data); }

std::string_view Project::previewModel(std::string_view material) const {
  const auto found = std::ranges::find(data.material_previews, material, &MaterialPreview::material);
  return found == data.material_previews.end() ? std::string_view{} : std::string_view(found->model);
}

void Project::setPreviewModel(std::string_view material, std::string_view model) {
  std::vector<MaterialPreview> &previews = data.material_previews;
  const auto found = std::ranges::find(previews, material, &MaterialPreview::material);
  if (model.empty()) {
    if (found == previews.end()) {
      return;
    }
    previews.erase(found);
  } else if (found != previews.end()) {
    if (found->model == model) {
      return;
    }
    found->model = model;
  } else {
    previews.push_back({.material = std::string(material), .model = std::string(model)});
  }
  saveData();
}

std::filesystem::path findXmakeProject(const std::filesystem::path &folder) {
  std::filesystem::path found;
  std::error_code error;
  for (std::filesystem::path current = folder; !current.empty(); current = current.parent_path()) {
    if (std::filesystem::is_regular_file(current / "xmake.lua", error)) {
      found = current;
    }
    if (current == current.parent_path()) {
      break;
    }
  }
  return found;
}

} // namespace strafe::editor
