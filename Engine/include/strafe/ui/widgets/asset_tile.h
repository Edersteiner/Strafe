#pragma once

#include "strafe/ui/theme.h"

#include <string_view>

namespace strafe::ui {

// One tile of a grid, like a file in an asset browser: a big icon with the
// label centered under it, cut short with an ellipsis when it doesn't fit,
// and the whole label on hover.
struct AssetTile {
  std::string_view label;
  std::string_view icon;
  Color icon_color = Color::TextMuted;
  bool selected = false;
};

struct AssetTileResult {
  bool clicked = false;
  // The second click of a double click, which is also a click.
  bool double_clicked = false;
};

// width is the tile's, and its height follows from it. Lay tiles out with
// ImGui::SameLine between the ones on a row.
AssetTileResult assetTile(const char *id, const AssetTile &tile, float width);

} // namespace strafe::ui
