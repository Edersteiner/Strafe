#include "home_view.h"

#include "editor_app.h"

#include "core/folders.h"
#include "core/main_thread.h"
#include "ui/views/entity_view.h"
#include "ui/views/map_view.h"
#include "ui/views/material_view.h"

#include "strafe/core/utils.h"
#include "strafe/ui/icons.h"
#include "strafe/ui/theme.h"
#include "strafe/ui/widgets/asset_tile.h"
#include "strafe/ui/widgets/buttons.h"
#include "strafe/ui/widgets/lists.h"
#include "strafe/ui/widgets/text.h"
#include "strafe/ui/widgets/tree.h"

#include <imgui.h>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace strafe::editor {

namespace {

constexpr float kFolderPanelWidth = 260.0f;
constexpr float kTileWidth = 96.0f;
constexpr float kSearchWidth = 220.0f;

struct FileKind {
  const char *icon;
  ui::Color color;
};

// How an entry looks in the grid, by what it is.
FileKind kindOf(const FolderEntry &entry) {
  if (entry.is_folder) {
    return {.icon = ui::icon::kFolder, .color = ui::Color::Accent};
  }
  const std::string extension = utils::toLower(entry.path.extension().string());
  if (extension == ".map") {
    return {.icon = ui::icon::kMap, .color = ui::Color::Warning};
  }
  if (extension == ".entity") {
    return {.icon = ui::icon::kEntity, .color = ui::Color::AccentBright};
  }
  if (extension == ".material") {
    return {.icon = ui::icon::kPalette, .color = ui::Color::Info};
  }
  if (extension == ".png" || extension == ".jpg" || extension == ".jpeg" || extension == ".tga" ||
      extension == ".bmp") {
    return {.icon = ui::icon::kImage, .color = ui::Color::Info};
  }
  if (extension == ".gltf" || extension == ".glb") {
    return {.icon = ui::icon::kMesh, .color = ui::Color::Info};
  }
  if (extension == ".slang" || extension == ".h" || extension == ".cpp" || extension == ".lua") {
    return {.icon = ui::icon::kCode, .color = ui::Color::TextMuted};
  }
  if (extension == ".txt" || extension == ".md") {
    return {.icon = ui::icon::kFileText, .color = ui::Color::TextMuted};
  }
  return {.icon = ui::icon::kFile, .color = ui::Color::TextMuted};
}

// Muted and centered in what's left of the window, for an empty grid.
void centeredNote(std::string_view text) {
  const ImVec2 size = ImGui::CalcTextSize(text.data(), text.data() + text.size());
  const ImVec2 available = ImGui::GetContentRegionAvail();
  const ImVec2 cursor = ImGui::GetCursorPos();
  ImGui::SetCursorPos(
      {cursor.x + std::max(0.0f, (available.x - size.x) * 0.5f),
       cursor.y + std::max(0.0f, (available.y - size.y) * 0.4f)});
  ui::textMuted(text);
}

// The depth is how deeply the game's folders nest, so recursing is fine here.
// NOLINTNEXTLINE(misc-no-recursion)
void drawFolder(const Folder &folder, std::filesystem::path &selected, bool is_root) {
  const bool has_children = !folder.children.empty();
  const ui::TreeRowResult row = ui::treeRow(
      folder.path.string().c_str(),
      {.label = folder.name,
       .icon = has_children ? ui::icon::kFolder : ui::icon::kFolderSimple,
       .open_icon = ui::icon::kFolderOpen,
       .icon_color = ui::Color::Accent,
       .has_children = has_children,
       .selected = folder.path == selected,
       .default_open = is_root});
  if (row.clicked) {
    selected = folder.path;
  }
  if (row.open) {
    for (const Folder &child : folder.children) {
      drawFolder(child, selected, false);
    }
    ui::treePop();
  }
}

} // namespace

void HomeView::refresh(const Project &project) {
  folders_ = scanFolders(project.root, project.name);
  // Lists the selected folder again too.
  listed_folder_.clear();
  std::error_code error;
  if (selected_folder_.empty() || !std::filesystem::is_directory(selected_folder_, error)) {
    selected_folder_ = project.root;
  }
}

void HomeView::drawContents() {
  const std::optional<Project> &project = app_.project();
  if (!project) {
    return;
  }
  if (!folders_) {
    refresh(*project);
  }

  if (ui::beginSidePanel("folders", kFolderPanelWidth)) {
    ImGui::AlignTextToFramePadding();
    ui::textMuted("Folders");
    // Right-aligned: the button is its icon plus the iconButton's padding.
    const float button_width = ImGui::CalcTextSize(ui::icon::kRefresh).x + 8.0f;
    ImGui::SameLine();
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - button_width);
    if (ui::iconButton("refresh", ui::icon::kRefresh, "Read the folders again")) {
      refresh(*project);
    }
    ImGui::Spacing();
    drawFolder(*folders_, selected_folder_, true);
  }
  ui::endSidePanel();

  if (ImGui::BeginChild("browser")) {
    drawBrowser(*project);
  }
  ImGui::EndChild();
}

void HomeView::drawBrowser(const Project &project) {
  if (listed_folder_ != selected_folder_) {
    entries_ = listFolder(selected_folder_);
    listed_folder_ = selected_folder_;
    selected_entry_.clear();
  }

  drawBreadcrumbs(project);
  ImGui::SameLine();
  ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, ImGui::GetContentRegionAvail().x - kSearchWidth));
  ImGui::SetNextItemWidth(kSearchWidth);
  const std::string hint = std::string(ui::icon::kSearch) + "  Search";
  if (ImGui::InputTextWithHint("##search", hint.c_str(), search_.InputBuf, IM_ARRAYSIZE(search_.InputBuf))) {
    search_.Build();
  }
  ImGui::Spacing();

  if (ImGui::BeginChild("grid")) {
    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const int columns =
        std::max(1, static_cast<int>((ImGui::GetContentRegionAvail().x + spacing) / (kTileWidth + spacing)));
    int shown = 0;
    std::optional<std::filesystem::path> open_folder;
    for (const FolderEntry &entry : entries_) {
      if (!search_.PassFilter(entry.name.c_str())) {
        continue;
      }
      if (shown % columns != 0) {
        ImGui::SameLine(0.0f, spacing);
      }
      ++shown;
      const FileKind kind = kindOf(entry);
      const ui::AssetTileResult tile = ui::assetTile(
          entry.path.string().c_str(),
          {.label = entry.name, .icon = kind.icon, .icon_color = kind.color, .selected = entry.path == selected_entry_},
          kTileWidth);
      if (tile.clicked) {
        selected_entry_ = entry.path;
      }
      if (tile.double_clicked && entry.is_folder) {
        open_folder = entry.path;
      } else if (tile.double_clicked && entry.path.extension() == ".entity") {
        // Next frame, since opening a view changes the views being drawn now.
        std::string path = entry.path.lexically_relative(project.root).generic_string();
        postToMainThread(
            [&app = app_, path = std::move(path)] { app.openView(std::make_unique<EntityView>(app, path)); });
      } else if (tile.double_clicked && entry.path.extension() == ".material") {
        std::string path = entry.path.lexically_relative(project.root).generic_string();
        postToMainThread(
            [&app = app_, path = std::move(path)] { app.openView(std::make_unique<MaterialView>(app, path)); });
      } else if (tile.double_clicked && entry.path.extension() == ".map") {
        std::string path = entry.path.lexically_relative(project.root).generic_string();
        postToMainThread([&app = app_, path = std::move(path)] { app.openView(std::make_unique<MapView>(app, path)); });
      }
    }
    if (shown == 0) {
      centeredNote(entries_.empty() ? "This folder is empty" : "Nothing here matches the search");
    }
    // After the loop, which reads entries_. The next frame lists the new folder.
    if (open_folder) {
      selected_folder_ = *open_folder;
    }
  }
  ImGui::EndChild();
}

void HomeView::drawBreadcrumbs(const Project &project) {
  // From the game's folder down to the selected one, each with where it leads.
  std::vector<std::pair<std::string, std::filesystem::path>> parts{{project.name, project.root}};
  const std::filesystem::path relative = selected_folder_.lexically_relative(project.root);
  if (relative != ".") {
    std::filesystem::path path = project.root;
    for (const std::filesystem::path &part : relative) {
      path /= part;
      parts.emplace_back(part.string(), path);
    }
  }
  for (size_t i = 0; i < parts.size(); ++i) {
    if (i > 0) {
      ImGui::SameLine(0.0f, 0.0f);
      ImGui::AlignTextToFramePadding();
      ui::textMuted(ui::icon::kCaretRight);
      ImGui::SameLine(0.0f, 0.0f);
    }
    ImGui::PushID(static_cast<int>(i));
    const bool current = i + 1 == parts.size();
    if (current) {
      ImGui::PushFont(ui::boldFont(), 0.0f);
    }
    if (ui::flatButton(parts[i].first.c_str()) && !current) {
      selected_folder_ = parts[i].second;
    }
    if (current) {
      ImGui::PopFont();
    }
    ImGui::PopID();
  }
}

} // namespace strafe::editor
