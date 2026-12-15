#pragma once

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace strafe::utils {

std::string basePath();

// Where the game's own files are, like assets/ and shaders/: basePath(),
// unless an app such as the editor moves it with Engine::setContentRoot. Ends
// with a separator.
const std::string &contentRoot();
void setContentRoot(std::string root);
// A path relative to the content root, like "assets/models/crate.glb", or
// with kEnginePrefix relative to the engine root, like
// "engine:materials/prototype/dark/grid.material".
std::string contentPath(std::string_view relative_path);

// Where the engine's own files are, like shaders/ and fonts/: the engine/
// folder staged next to the executable. Ends with a separator.
const std::string &engineRoot();
void setEngineRoot(std::string root);
// Starts a content path that names one of the engine's own files.
inline constexpr std::string_view kEnginePrefix = "engine:";

std::vector<std::string_view> split(std::string_view s, char delim = ' ');

// ASCII only.
std::string toLower(std::string_view text);

// The parts with separator between each, like "a, b, c".
std::string join(std::span<const std::string> parts, std::string_view separator = ", ");

// The candidate name is most likely a typo of, ignoring case, if any is close.
std::optional<std::string_view> closestMatch(std::string_view name, std::span<const std::string_view> candidates);

} // namespace strafe::utils
