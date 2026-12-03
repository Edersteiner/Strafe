#pragma once

#include <string_view>

namespace strafe::ui {

// A button with no frame until hovered, for toolbars and breadcrumbs. True
// when clicked.
bool flatButton(const char *label);

// A flatButton that shows only an icon from strafe/ui/icons.h, with the
// tooltip on hover. True when clicked.
bool iconButton(const char *id, std::string_view icon, std::string_view tooltip);
// How wide an iconButton is, for lining one up against an edge.
float iconButtonWidth(std::string_view icon);

} // namespace strafe::ui
