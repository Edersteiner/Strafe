#pragma once

#include <string_view>

namespace strafe::ui {

// A resizable list down the left of a panel, with the details beside it:
//
//   if (ui::beginSidePanel("types")) {
//     ...
//   }
//   ui::endSidePanel();
//   ... details ...
bool beginSidePanel(const char *id, float width = 260.0f);
// Always, like ImGui::EndChild. What follows goes to the right of the list.
void endSidePanel();

// A Selectable with a muted note after its label, like "Player  record".
// True when clicked.
bool selectableWithNote(const char *label, std::string_view note, bool selected);

} // namespace strafe::ui
