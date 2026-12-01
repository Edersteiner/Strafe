#include "strafe/ui/widgets/tree.h"

#include "strafe/ui/theme.h"
#include "ui/widgets/highlight.h"

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <string_view>
#include <utility>
#include <vector>

namespace strafe::ui {

namespace {

// A tree line ends this far short of a child's highlight.
constexpr float kTreeLineGap = 2.0f;

// One open row's children, whose lines treePop draws once it knows where the
// last child is.
struct TreeLevel {
  // Down from the middle of the open row's icon.
  float line_x = 0.0f;
  float line_top = 0.0f;
  // Where the lines to the children end.
  float child_line_end = 0.0f;
  // How far the children are indented, which treePop takes back.
  float indent = 0.0f;
  std::vector<float> child_ys;
};

std::vector<TreeLevel> &treeLevels() {
  static std::vector<TreeLevel> levels;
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

  std::vector<TreeLevel> &levels = treeLevels();
  if (!levels.empty()) {
    levels.back().child_ys.push_back(pos.y + (height * 0.5f));
  }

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
    levels.push_back(
        {.line_x = pos.x + (icon_width * 0.5f),
         .line_top = pos.y + height - style.FramePadding.y,
         .child_line_end = pos.x + indent - highlight_padding - kTreeLineGap,
         .indent = indent});
    ImGui::Indent(indent);
    ImGui::PushOverrideID(row_id);
  }
  result.open = open;
  return result;
}

void treePop() {
  std::vector<TreeLevel> &levels = treeLevels();
  const TreeLevel level = std::move(levels.back());
  levels.pop_back();
  ImGui::PopID();
  ImGui::Unindent(level.indent);
  if (level.child_ys.empty()) {
    return;
  }

  ImDrawList *draw_list = ImGui::GetWindowDrawList();
  const ImU32 line = ImGui::GetColorU32(ImGuiCol_TreeLines);
  const float thickness = std::max(1.0f, std::round(ImGui::GetStyle().TreeLinesSize));
  const float x = std::floor(level.line_x);
  const float end_x = std::floor(level.child_line_end);
  const float last_y = std::floor(level.child_ys.back());
  // Down to the last child, including the corner pixel it turns off at.
  draw_list->AddRectFilled({x, std::floor(level.line_top)}, {x + thickness, last_y + thickness}, line);
  // One branch to the right of the vertical line for each child.
  for (const float child_y : level.child_ys) {
    const float y = std::floor(child_y);
    draw_list->AddRectFilled({x + thickness, y}, {end_x, y + thickness}, line);
  }
}

} // namespace strafe::ui
