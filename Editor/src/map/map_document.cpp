#include "map/map_document.h"

#include "strafe/core/json.h"
#include "strafe/core/log.h"
#include "strafe/core/utils.h"
#include "strafe/resources.h"

#include <algorithm>
#include <filesystem>
#include <format>
#include <iterator>
#include <optional>
#include <string>
#include <utility>
#include <variant>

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

namespace {

// The member of an object, added at the end when it's missing.
json::Value &memberOf(json::Value &object, std::string_view key, json::Value initial) {
  if (!std::holds_alternative<json::Value::Object>(object.data)) {
    object.data = json::Value::Object{};
  }
  if (json::Value *found = object.find(key)) {
    return *found;
  }
  auto &members = std::get<json::Value::Object>(object.data);
  members.push_back({.key = std::string(key), .value = std::move(initial)});
  return members.back().value;
}

} // namespace

void setOverride(Placement &placement, std::string_view component, std::string_view field, json::Value value) {
  json::Value &values = memberOf(placement.overrides, component, {json::Value::Object{}});
  memberOf(values, field, {}) = std::move(value);
}

void setOverrides(Placement &placement, std::string_view component, json::Value values) {
  const auto *members = std::get_if<json::Value::Object>(&values.data);
  if (members == nullptr || !members->empty()) {
    memberOf(placement.overrides, component, {}) = std::move(values);
  } else if (auto *components = std::get_if<json::Value::Object>(&placement.overrides.data)) {
    std::erase_if(*components, [&](const json::Value::Member &member) { return member.key == component; });
  }
}

std::string brushLabel(const world::Brush &brush, size_t index) {
  const std::string material = std::filesystem::path(Resources::path(brush.material)).stem().string();
  return material.empty() ? std::format("Brush {}", index + 1) : std::format("Brush {} ({})", index + 1, material);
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
