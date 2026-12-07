#include "strafe/ui/widgets/tree.h"

#include "strafe/ui/theme.h"
#include "ui/widgets/highlight.h"

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <string_view>
#include <vector>

namespace strafe::ui {

namespace {

// A tree line ends this far short of a child's highlight.
constexpr float kTreeLineGap = 2.0f;

// One open treeRow's children, indented by indent until treePop.
struct TreeLevel {
  float indent = 0.0f;
};

std::vector<TreeLevel> &treeLevels() {
  static std::vector<TreeLevel> levels;
  return levels;
}

// One open row's line, drawn down to each child as it comes.
struct LineLevel {
  float x = 0.0f;
  // Where the next stretch of the line starts, under the row or the last child.
  float next_y = 0.0f;
};

std::vector<LineLevel> &lineLevels() {
  static std::vector<LineLevel> levels;
  return levels;
}

} // namespace

TreeRowResult treeRow(const char *id, const TreeRow &row) {
  ImGuiWindow *window = ImGui::GetCurrentWindow();
  const ImGuiStyle &style = ImGui::GetStyle();
  const ImGuiID row_id = window->GetID(id);
  ImGuiStorage *storage = window->DC.StateStorage;
  bool open = row.has_children && storage->GetBool(row_id, row.default_open);

  const std::string_view icon = open && !row.open_icon.empty() ? row.open_icon : row.icon;
  const ImVec2 pos = window->DC.CursorPos;
  const float height = ImGui::GetFrameHeight();
  const float icon_width = ImGui::CalcTextSize(icon.data(), icon.data() + icon.size()).x;
  const float highlight_padding = style.FramePadding.x * 0.5f;
  const ImRect row_rect({pos.x - highlight_padding, pos.y}, {window->WorkRect.Max.x, pos.y + height});
  const ImRect icon_rect({pos.x - highlight_padding, pos.y}, {pos.x + icon_width + highlight_padding, pos.y + height});

  treeLineToChild(pos.y + (height * 0.5f), pos.x - highlight_padding - kTreeLineGap);

  TreeRowResult result;
  ImGui::ItemSize({row_rect.GetWidth(), height});
  if (ImGui::ItemAdd(row_rect, row_id)) {
    bool hovered = false;
    bool held = false;
    if (ImGui::ButtonBehavior(row_rect, row_id, &hovered, &held, ImGuiButtonFlags_PressedOnClick)) {
      const bool on_icon = icon_rect.Contains(ImGui::GetIO().MousePos);
      if (row.has_children && (on_icon || ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))) {
        open = !open;
        storage->SetBool(row_id, open);
      }
      result.clicked = !on_icon;
    }

    ImDrawList *draw_list = window->DrawList;
    if (row.selected || hovered) {
      draw_list->AddRectFilled(
          row_rect.Min, row_rect.Max, detail::highlight(row.selected, hovered), style.FrameRounding);
    }
    const float text_y = pos.y + style.FramePadding.y;
    // open may have just changed, so the icon is looked up again.
    const std::string_view shown = open && !row.open_icon.empty() ? row.open_icon : row.icon;
    draw_list->AddText({pos.x, text_y}, colorU32(row.icon_color), shown.data(), shown.data() + shown.size());
    draw_list->AddText(
        {pos.x + icon_width + style.ItemInnerSpacing.x, text_y}, colorU32(Color::Text), row.label.data(),
        row.label.data() + row.label.size());
  }

  if (open) {
    // Children's icons go under this row's label, as in most file trees.
    const float indent = icon_width + style.ItemInnerSpacing.x;
    treeLevels().push_back({.indent = indent});
    beginTreeLines(pos.x + (icon_width * 0.5f), pos.y + height - style.FramePadding.y);
    ImGui::Indent(indent);
    ImGui::PushOverrideID(row_id);
  }
  result.open = open;
  return result;
}

void treePop() {
  std::vector<TreeLevel> &levels = treeLevels();
  const float indent = levels.back().indent;
  levels.pop_back();
  endTreeLines();
  ImGui::PopID();
  ImGui::Unindent(indent);
}

void beginTreeLines(float x, float top) { lineLevels().push_back({.x = std::floor(x), .next_y = std::floor(top)}); }

void treeLineToChild(float y, float end_x) {
  std::vector<LineLevel> &levels = lineLevels();
  if (levels.empty()) {
    return;
  }
  LineLevel &level = levels.back();
  ImDrawList *draw_list = ImGui::GetWindowDrawList();
  const ImU32 line = ImGui::GetColorU32(ImGuiCol_TreeLines);
  const float thickness = std::max(1.0f, std::round(ImGui::GetStyle().TreeLinesSize));
  const float child_y = std::floor(y);
  // Down to the child, including the corner pixel its branch turns off at.
  // Stretches meet without overlapping, since the color is see-through.
  draw_list->AddRectFilled({level.x, level.next_y}, {level.x + thickness, child_y + thickness}, line);
  draw_list->AddRectFilled({level.x + thickness, child_y}, {std::floor(end_x), child_y + thickness}, line);
  level.next_y = child_y + thickness;
}

void endTreeLines() { lineLevels().pop_back(); }

} // namespace strafe::ui
