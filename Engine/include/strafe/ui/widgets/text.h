#pragma once

#include <string_view>

namespace strafe::ui {

// In the theme's muted color, for notes and secondary details.
void textMuted(std::string_view text);
// Muted and wrapped at the window's edge, like a type's help. Draws nothing
// for empty text.
void textHelp(std::string_view text);
// A bold title, with a muted line under it unless subtitle is empty.
void heading(std::string_view title, std::string_view subtitle = {});

} // namespace strafe::ui
