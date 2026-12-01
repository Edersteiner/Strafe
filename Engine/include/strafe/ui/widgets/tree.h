#pragma once

#include "strafe/ui/theme.h"

#include <string_view>

namespace strafe::ui {

// One row of a tree, drawn by treeRow instead of ImGui::TreeNode: an icon and a
// label, lines from the parent's icon, and a rounded highlight from the icon on.
struct TreeRow {
  std::string_view label;
  // Shown while closed, and always for a row without children.
  std::string_view icon;
  // Shown while open. Empty keeps icon.
  std::string_view open_icon;
  Color icon_color = Color::TextMuted;
  bool has_children = false;
  bool selected = false;
  // Open the first time the row is drawn.
  bool default_open = false;
};

struct TreeRowResult {
  // The row's children come next, followed by treePop.
  bool open = false;
  // Clicked anywhere but the icon, which is how a row is selected.
  bool clicked = false;
};

// A row with children opens and closes from its icon or a double click. Rows
// are scoped by id like ImGui::TreeNode, so two can share a label:
//
//   const ui::TreeRowResult row = ui::treeRow(path.c_str(), {.label = name, ...});
//   if (row.clicked) { select it }
//   if (row.open) {
//     ... children ...
//     ui::treePop();
//   }
TreeRowResult treeRow(const char *id, const TreeRow &row);
// After the children of a row that returned open.
void treePop();

} // namespace strafe::ui
