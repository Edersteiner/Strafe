#pragma once

#include "strafe/ui/theme.h"

#include <imgui.h>

namespace strafe::ui::detail {

// Behind a selected or hovered tree row or tile.
inline ImU32 highlight(bool selected, bool hovered) {
  return selected ? colorU32(Color::Accent, hovered ? 0.30f : 0.22f) : colorU32(Color::Hover);
}

} // namespace strafe::ui::detail
