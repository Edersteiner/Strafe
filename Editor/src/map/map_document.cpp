#include "map/map_document.h"

#include "strafe/core/json.h"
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
  const MaterialHandle first = brush.faces.empty() ? MaterialHandle{} : brush.faces.front().material;
  const std::string material = std::filesystem::path(Resources::path(first)).stem().string();
  return material.empty() ? std::format("Brush {}", index + 1) : std::format("Brush {} ({})", index + 1, material);
}

bool contains(const MapDocument &document, MapItem item) {
  const size_t count = item.kind == MapItem::Kind::Brush ? document.brushes.size() : document.entities.size();
  return item.index < count;
}

BrushPart facePart(const world::Brush &brush, size_t brush_index, size_t face) {
  BrushPart part{.kind = BrushPart::Kind::Face, .brush = brush_index, .vertices = brush.faces[face].vertices};
  std::ranges::sort(part.vertices);
  return part;
}

std::optional<size_t> faceOf(const world::Brush &brush, const BrushPart &part) {
  for (size_t index = 0; index < brush.faces.size(); ++index) {
    std::vector<uint32_t> corners = brush.faces[index].vertices;
    std::ranges::sort(corners);
    if (corners == part.vertices) {
      return index;
    }
  }
  return std::nullopt;
}

bool contains(const MapDocument &document, const BrushPart &part) {
  if (part.brush >= document.brushes.size()) {
    return false;
  }
  const world::Brush &brush = document.brushes[part.brush];
  switch (part.kind) {
  case BrushPart::Kind::Face:
    return faceOf(brush, part).has_value();
  case BrushPart::Kind::Edge:
    return part.vertices.size() == 2 && std::ranges::any_of(brush.faces, [&](const world::BrushFace &face) {
             for (size_t corner = 0; corner < face.vertices.size(); ++corner) {
               const uint32_t a = face.vertices[corner];
               const uint32_t b = face.vertices[(corner + 1) % face.vertices.size()];
               if (std::min(a, b) == part.vertices[0] && std::max(a, b) == part.vertices[1]) {
                 return true;
               }
             }
             return false;
           });
  case BrushPart::Kind::Vertex:
    return part.vertices.size() == 1 && part.vertices[0] < brush.vertices.size();
  }
  return false;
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
