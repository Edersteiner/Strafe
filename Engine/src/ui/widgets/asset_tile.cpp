#include "strafe/ui/widgets/asset_tile.h"

#include "strafe/ui/theme.h"
#include "ui/widgets/highlight.h"

#include <imgui.h>
#include <imgui_internal.h>

#include <cfloat>

namespace strafe::ui {

namespace {

// The icon of a tile takes up this much of the tile's width.
constexpr float kTileIconScale = 0.5f;

} // namespace

AssetTileResult assetTile(const char *id, const AssetTile &tile, float width) {
  ImGuiWindow *window = ImGui::GetCurrentWindow();
  const ImGuiStyle &style = ImGui::GetStyle();
  const ImGuiID tile_id = window->GetID(id);
  const float padding = style.FramePadding.x;
  const float icon_size = width * kTileIconScale;
  const float label_height = ImGui::GetTextLineHeight();
  const ImVec2 pos = window->DC.CursorPos;
  const float label_y = pos.y + padding + icon_size + style.ItemInnerSpacing.y;
  const ImRect rect(pos, {pos.x + width, label_y + label_height + padding});

  AssetTileResult result;
  ImGui::ItemSize(rect.GetSize());
  if (!ImGui::ItemAdd(rect, tile_id)) {
    return result;
  }
  bool hovered = false;
  bool held = false;
  if (ImGui::ButtonBehavior(rect, tile_id, &hovered, &held, ImGuiButtonFlags_PressedOnClick)) {
    result.clicked = true;
    result.double_clicked = ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
  }

  ImDrawList *draw_list = window->DrawList;
  if (tile.selected || hovered) {
    draw_list->AddRectFilled(rect.Min, rect.Max, detail::highlight(tile.selected, hovered), style.FrameRounding);
  }
  ImFont *font = ImGui::GetFont();
  const char *icon_end = tile.icon.data() + tile.icon.size();
  const float icon_width = font->CalcTextSizeA(icon_size, FLT_MAX, 0.0f, tile.icon.data(), icon_end).x;
  draw_list->AddText(
      font, icon_size, {pos.x + ((width - icon_width) * 0.5f), pos.y + padding}, colorU32(tile.icon_color),
      tile.icon.data(), icon_end);

  const char *label_end = tile.label.data() + tile.label.size();
  const ImVec2 label_size = ImGui::CalcTextSize(tile.label.data(), label_end);
  const float label_room = width - (2.0f * padding);
  if (label_size.x <= label_room) {
    draw_list->AddText(
        {pos.x + ((width - label_size.x) * 0.5f), label_y}, colorU32(Color::Text), tile.label.data(), label_end);
  } else {
    const float right = pos.x + width - padding;
    ImGui::RenderTextEllipsis(
        draw_list, {pos.x + padding, label_y}, {right, label_y + label_height}, right, tile.label.data(), label_end,
        &label_size);
    if (hovered) {
      ImGui::SetTooltip("%.*s", static_cast<int>(tile.label.size()), tile.label.data());
    }
  }
  return result;
}

} // namespace strafe::ui
