#include "ui/widgets/file_grid.h"

#include "core/folders.h"

#include "strafe/core/json.h"
#include "strafe/core/json_value.h"
#include "strafe/core/utils.h"
#include "strafe/resources/resource_manager.h"
#include "strafe/ui/icons.h"
#include "strafe/ui/image.h"
#include "strafe/ui/theme.h"

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <array>
#include <cfloat>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace strafe::editor {

namespace {

using json::Value;

constexpr std::string_view kMaterialExtension = ".material";
constexpr std::string_view kWhiteTexture = "builtin:white";
constexpr std::string_view kDefaultMaterial = "builtin:default";
// Parents a material's look is looked for in, so a loop of parents ends.
constexpr int kMaxParents = 16;
constexpr int kColumns = 5;
// Rows of tiles the grid shows before it scrolls.
constexpr float kVisibleRows = 4.5f;

// A file as a tile: the image it shows, multiplied by tint, or a plain tint
// when it has no image but is white.
struct Tile {
  std::string path;
  std::string name;
  std::string folder;
  std::string image;
  ImVec4 tint{1.0f, 1.0f, 1.0f, 1.0f};
  bool plain = false;
};

// Found again whenever a grid opens, so new and edited files show up.
struct GridState {
  std::vector<Tile> tiles;
  ImGuiTextFilter filter;
};

GridState &gridState() {
  static GridState state;
  return state;
}

bool hasExtension(std::string_view path, std::span<const std::string_view> extensions) {
  const std::string extension = utils::toLower(std::filesystem::path(path).extension().string());
  return std::ranges::find(extensions, extension) != extensions.end();
}

bool isImage(std::string_view path) {
  return hasExtension(path, resources::Traits<resources::Texture>::kExtensions);
}

std::optional<float> number(const Value &value) {
  if (const auto *real = std::get_if<double>(&value.data)) {
    return static_cast<float>(*real);
  }
  if (const auto *whole = std::get_if<int64_t>(&value.data)) {
    return static_cast<float>(*whole);
  }
  return std::nullopt;
}

std::optional<ImVec4> colorOf(const Value &value) {
  const auto *array = std::get_if<Value::Array>(&value.data);
  if (array == nullptr || array->size() < 3) {
    return std::nullopt;
  }
  std::array<float, 4> channels{1.0f, 1.0f, 1.0f, 1.0f};
  for (size_t index = 0; index < std::min<size_t>(array->size(), channels.size()); ++index) {
    channels[index] = number((*array)[index]).value_or(1.0f);
  }
  return ImVec4(channels[0], channels[1], channels[2], channels[3]);
}

// A texture parameter's path, written as a path or as an object with one.
const std::string *texturePath(const Value &value) {
  const Value *path = std::holds_alternative<Value::Object>(value.data) ? value.find("path") : &value;
  return path != nullptr ? std::get_if<std::string>(&path->data) : nullptr;
}

// The albedo and tint a material draws with, from it or the nearest parent
// that sets them.
void lookOfMaterial(Tile &tile) {
  std::string path = tile.path;
  bool has_tint = false;
  for (int depth = 0; depth < kMaxParents && !path.empty() && path != kDefaultMaterial; ++depth) {
    const std::optional<std::string> text = json::detail::readText(utils::contentPath(path));
    const std::optional<Value> document = text ? json::fromString<Value>(*text, path) : std::nullopt;
    if (!document) {
      return;
    }
    if (const Value *params = document->find("params")) {
      const Value *albedo = params->find("albedo");
      if (const std::string *image = albedo != nullptr ? texturePath(*albedo) : nullptr;
          image != nullptr && tile.image.empty()) {
        tile.image = *image;
      }
      const Value *tint = params->find("tint");
      if (const std::optional<ImVec4> color = tint != nullptr ? colorOf(*tint) : std::nullopt; color && !has_tint) {
        tile.tint = *color;
        has_tint = true;
      }
    }
    const Value *parent = document->find("parent");
    const auto *parent_path = parent != nullptr ? std::get_if<std::string>(&parent->data) : nullptr;
    path = parent_path != nullptr ? *parent_path : std::string();
  }
}

Tile tileOf(std::string path) {
  Tile tile{.path = std::move(path)};
  if (tile.path.starts_with(resources::kBuiltinPrefix)) {
    tile.name = tile.path.substr(resources::kBuiltinPrefix.size());
    tile.folder = "Built in";
    tile.plain = tile.path == kWhiteTexture || tile.path == kDefaultMaterial;
    return tile;
  }
  const std::filesystem::path file(tile.path);
  tile.name = file.stem().string();
  tile.folder = file.parent_path().generic_string();
  if (isImage(tile.path)) {
    tile.image = tile.path;
  } else if (hasExtension(tile.path, std::array{kMaterialExtension})) {
    lookOfMaterial(tile);
    tile.plain = tile.image.empty();
  }
  return tile;
}

void fillTiles(std::span<const std::string_view> extensions, std::span<const std::string_view> builtins) {
  GridState &state = gridState();
  state.tiles.clear();
  state.tiles.push_back({.name = "None"});
  for (const std::string_view builtin : builtins) {
    state.tiles.push_back(tileOf(std::string(builtin)));
  }
  for (std::string &file : findFiles(extensions)) {
    state.tiles.push_back(tileOf(std::move(file)));
  }
}

// The image's largest rectangle with its shape that fits in the square.
std::pair<ImVec2, ImVec2> fitted(ImVec2 min, float side, ImVec2 size) {
  if (size.x <= 0.0f || size.y <= 0.0f) {
    return {min, {min.x + side, min.y + side}};
  }
  const float scale = side / std::max(size.x, size.y);
  const ImVec2 shown{size.x * scale, size.y * scale};
  const ImVec2 start{min.x + ((side - shown.x) * 0.5f), min.y + ((side - shown.y) * 0.5f)};
  return {start, {start.x + shown.x, start.y + shown.y}};
}

// Draws the tile at the cursor. True when it's clicked.
bool drawTile(const Tile &tile, bool selected, bool appearing, float side) {
  const ImGuiStyle &style = ImGui::GetStyle();
  const float padding = style.FramePadding.y;
  const ImVec2 cell{side + (2.0f * padding), side + ImGui::GetTextLineHeight() + (3.0f * padding)};
  const ImVec2 at = ImGui::GetCursorScreenPos();

  ImGui::PushID(tile.path.c_str());
  const bool clicked = ImGui::Selectable("##tile", selected, ImGuiSelectableFlags_None, cell);
  ImGui::PopID();
  if (selected && appearing) {
    ImGui::SetScrollHereY(0.5f);
  }
  ImGui::SetItemTooltip("%s", tile.path.empty() ? "No file" : tile.path.c_str());

  const ImVec2 image_min{at.x + padding, at.y + padding};
  const ImVec2 image_max{image_min.x + side, image_min.y + side};
  if (!ImGui::IsRectVisible(at, {at.x + cell.x, at.y + cell.y})) {
    return clicked;
  }
  ImDrawList &draw = *ImGui::GetWindowDrawList();
  if (selected) {
    draw.AddRect(
        at, {at.x + cell.x, at.y + cell.y}, ImGui::GetColorU32(ui::color(ui::Color::Accent)), style.FrameRounding, 0,
        2.0f);
  }
  draw.AddRectFilled(image_min, image_max, ImGui::GetColorU32(ImGuiCol_FrameBg));
  if (!tile.image.empty()) {
    const ui::Image image = ui::thumbnail(tile.image);
    if (image.valid()) {
      const auto [min, max] = fitted(image_min, side, image.size);
      draw.AddImage(image.texture, min, max, {0.0f, 0.0f}, {1.0f, 1.0f}, ImGui::GetColorU32(tile.tint));
    }
  } else if (tile.plain) {
    draw.AddRectFilled(image_min, image_max, ImGui::GetColorU32(tile.tint));
  } else if (!tile.path.empty()) {
    const char *icon = ui::icon::kFile;
    const ImVec2 icon_size = ImGui::CalcTextSize(icon);
    draw.AddText(
        {image_min.x + ((side - icon_size.x) * 0.5f), image_min.y + ((side - icon_size.y) * 0.5f)},
        ImGui::GetColorU32(ui::color(ui::Color::TextMuted)), icon);
  }
  const ImVec2 label_min{image_min.x, image_max.y + padding};
  const ImVec2 label_max{image_max.x, label_min.y + ImGui::GetTextLineHeight()};
  ImGui::RenderTextEllipsis(
      &draw, label_min, label_max, label_max.x, tile.name.c_str(), tile.name.c_str() + tile.name.size(), nullptr);
  return clicked;
}

} // namespace

bool showsThumbnails(std::span<const std::string_view> extensions) {
  return std::ranges::any_of(extensions, [](std::string_view extension) {
    return extension == kMaterialExtension ||
           std::ranges::find(resources::Traits<resources::Texture>::kExtensions, extension) !=
               resources::Traits<resources::Texture>::kExtensions.end();
  });
}

std::optional<std::string> fileGridCombo(
    const char *id, const char *preview, std::string_view current, std::span<const std::string_view> extensions,
    std::span<const std::string_view> builtins) {
  const ImGuiStyle &style = ImGui::GetStyle();
  const float side = ImGui::GetFontSize() * 4.5f;
  const float cell_width = side + (2.0f * style.FramePadding.y);
  const float width = (kColumns * cell_width) + ((kColumns - 1) * style.ItemSpacing.x) +
                      (2.0f * style.WindowPadding.x) + style.ScrollbarSize;
  ImGui::SetNextWindowSizeConstraints({width, 0.0f}, {width, FLT_MAX});
  if (!ImGui::BeginCombo(id, preview, ImGuiComboFlags_HeightLargest)) {
    return std::nullopt;
  }
  GridState &state = gridState();
  const bool appearing = ImGui::IsWindowAppearing();
  if (appearing) {
    fillTiles(extensions, builtins);
    state.filter.Clear();
    ImGui::SetKeyboardFocusHere();
  }
  ImGui::SetNextItemWidth(-FLT_MIN);
  state.filter.Draw("##filter");

  std::optional<std::string> chosen;
  const float row_height =
      side + ImGui::GetTextLineHeight() + (3.0f * style.FramePadding.y) + style.ItemSpacing.y;
  if (ImGui::BeginChild("##tiles", {0.0f, row_height * kVisibleRows})) {
    const std::string *folder = nullptr;
    int column = 0;
    for (const Tile &tile : state.tiles) {
      if (!tile.path.empty() && !state.filter.PassFilter(tile.path.c_str())) {
        continue;
      }
      if (folder == nullptr || *folder != tile.folder) {
        folder = &tile.folder;
        column = 0;
        if (!tile.folder.empty()) {
          ImGui::SeparatorText(tile.folder.c_str());
        }
      } else if (column > 0) {
        ImGui::SameLine();
      }
      if (drawTile(tile, tile.path == current, appearing, side)) {
        chosen = tile.path;
      }
      column = (column + 1) % kColumns;
    }
  }
  ImGui::EndChild();
  ImGui::EndCombo();
  return chosen;
}

} // namespace strafe::editor
