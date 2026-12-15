#pragma once

#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace strafe::editor {

// Whether files with these extensions have something to show in a grid:
// images, and materials by their albedo texture.
bool showsThumbnails(std::span<const std::string_view> extensions);

// A combo showing preview that opens a filter and a grid of tiles for None,
// the builtins and the files with one of the extensions. Images show
// themselves, and materials their albedo texture with its tint. The path
// clicked, empty for None.
std::optional<std::string> fileGridCombo(
    const char *id, const char *preview, std::string_view current, std::span<const std::string_view> extensions,
    std::span<const std::string_view> builtins = {});

} // namespace strafe::editor
