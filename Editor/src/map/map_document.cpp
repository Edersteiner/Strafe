#include "map/map_document.h"

#include "strafe/core/json.h"
#include "strafe/core/log.h"
#include "strafe/core/utils.h"

#include <iterator>
#include <optional>
#include <string>

namespace strafe::editor {

std::optional<MapDocument> loadMapDocument(std::string_view path) {
  const std::optional<std::string> text = json::detail::readText(utils::contentPath(path));
  return text ? json::fromString<MapDocument>(*text, path) : std::nullopt;
}

bool saveMapDocument(std::string_view path, const MapDocument &document) {
  const std::optional<std::string> text = json::toString(document);
  if (!text || !json::detail::writeText(utils::contentPath(path), *text)) {
    log::error("{}: couldn't save the map", path);
    return false;
  }
  return true;
}

bool contains(const MapDocument &document, MapItem item) {
  const size_t count = item.kind == MapItem::Kind::Brush ? document.brushes.size() : document.entities.size();
  return item.index < count;
}

void remove(MapDocument &document, MapItem item) {
  if (!contains(document, item)) {
    return;
  }
  const auto offset = static_cast<std::ptrdiff_t>(item.index);
  if (item.kind == MapItem::Kind::Brush) {
    document.brushes.erase(std::next(document.brushes.begin(), offset));
  } else {
    document.entities.erase(std::next(document.entities.begin(), offset));
  }
}

} // namespace strafe::editor
