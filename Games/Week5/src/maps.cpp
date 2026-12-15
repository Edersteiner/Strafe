#include "maps.h"

#include "strafe/world.h"

#include <algorithm>
#include <array>
#include <string_view>

using namespace strafe;

namespace {

constexpr std::array<std::string_view, 3> kMaps{
    "assets/maps/keep.map",
    "assets/maps/crypt.map",
    "assets/maps/forge.map",
};

size_t currentIndex() {
  const auto *found = std::ranges::find(kMaps, World::mapPath());
  return found == kMaps.end() ? 0 : static_cast<size_t>(found - kMaps.begin());
}

} // namespace

void loadMap(size_t index) { World::load(kMaps[index % kMaps.size()]); }

void loadNextMap() { loadMap(currentIndex() + 1); }

void loadPreviousMap() { loadMap(currentIndex() + kMaps.size() - 1); }

void reloadMap() { loadMap(currentIndex()); }
