#include "world/map_reload.h"

#include "strafe/core/json_value.h"
#include "strafe/ecs/component_registry.h"
#include "strafe/ecs/registry.h"

#include <algorithm>
#include <cstdint>
#include <format>
#include <string>
#include <utility>
#include <variant>

namespace strafe::world {

namespace {

const ComponentValue *find(std::span<const ComponentValue> values, const ecs::ComponentDesc *component) {
  const auto found = std::ranges::find(values, component, &ComponentValue::component);
  return found == values.end() ? nullptr : &*found;
}

// What after changes in before, as JSON to read on top: the members of an
// object that differ, and any other value whole. Values nest as deep as the
// component's fields, so this recurses.
// NOLINTNEXTLINE(misc-no-recursion)
std::optional<json::Value> difference(const json::Value &before, const json::Value &after) {
  if (before == after) {
    return std::nullopt;
  }
  const auto *before_members = std::get_if<json::Value::Object>(&before.data);
  const auto *after_members = std::get_if<json::Value::Object>(&after.data);
  if (before_members == nullptr || after_members == nullptr) {
    return after;
  }
  json::Value::Object changed;
  for (const json::Value::Member &member : *after_members) {
    const json::Value *old = before.find(member.key);
    if (old == nullptr) {
      changed.push_back(member);
    } else if (std::optional<json::Value> inner = difference(*old, member.value)) {
      changed.push_back({.key = member.key, .value = std::move(*inner)});
    }
  }
  if (changed.empty()) {
    return std::nullopt;
  }
  return json::Value{.data = std::move(changed)};
}

bool readInto(ecs::Registry &registry, ecs::Entity entity, const ComponentValue &value, std::string_view source) {
  const ecs::ComponentDesc &component = *value.component;
  return json::readValue(
      value.value, [&](json::Reader in) { return component.read(in, registry.pool(component).getOrAdd(entity)); },
      std::format("{}: {}", source, component.name));
}

} // namespace

std::vector<ComponentValue>
componentValues(const ecs::ComponentRegistry &components, ecs::Registry &registry, ecs::Entity entity) {
  std::vector<ComponentValue> values;
  for (const ecs::ComponentDesc &component : components.components()) {
    ecs::PoolBase *pool = registry.findPool(component.id);
    if (pool == nullptr || !pool->contains(entity)) {
      continue;
    }
    const void *data = pool->get(entity);
    std::optional<json::Value> value =
        json::toValue([&](json::Writer out) { component.write(out, data); }, component.name);
    if (value) {
      values.push_back({.component = &component, .value = std::move(*value)});
    }
  }
  return values;
}

ecs::Entity spawn(ecs::Registry &registry, std::span<const ComponentValue> values, std::string_view source) {
  const ecs::Entity entity = registry.create();
  for (const ComponentValue &value : values) {
    readInto(registry, entity, value, source);
  }
  return entity;
}

bool merge(
    ecs::Registry &registry, ecs::Entity entity, std::span<const ComponentValue> before,
    std::span<const ComponentValue> after, std::string_view source) {
  bool changed = false;
  for (const ComponentValue &value : after) {
    const ComponentValue *old = find(before, value.component);
    if (old == nullptr) {
      readInto(registry, entity, value, source);
      changed = true;
      continue;
    }
    std::optional<json::Value> changes = difference(old->value, value.value);
    if (!changes) {
      continue;
    }
    changed = true;
    if (registry.pool(*value.component).contains(entity)) {
      readInto(registry, entity, {.component = value.component, .value = std::move(*changes)}, source);
    }
  }
  for (const ComponentValue &value : before) {
    if (find(after, value.component) == nullptr) {
      registry.pool(*value.component).remove(entity);
      changed = true;
    }
  }
  return changed;
}

std::vector<std::optional<size_t>>
matchPlacements(std::span<const PlacementKey> before, std::span<const PlacementKey> after) {
  const size_t rows = before.size();
  const size_t columns = after.size();
  // common[i * (columns + 1) + j] is the length of the longest common
  // subsequence of before from i and after from j.
  std::vector<uint32_t> common((rows + 1) * (columns + 1), 0);
  const auto at = [&](size_t i, size_t j) -> uint32_t & { return common[(i * (columns + 1)) + j]; };
  for (size_t i = rows; i-- > 0;) {
    for (size_t j = columns; j-- > 0;) {
      at(i, j) = before[i].text == after[j].text ? at(i + 1, j + 1) + 1 : std::max(at(i + 1, j), at(i, j + 1));
    }
  }

  std::vector<std::optional<size_t>> matches(columns);
  // Pairs the placements of a gap between two matches that place the same
  // definition, in order.
  const auto match_gap = [&](size_t before_start, size_t before_end, size_t after_start, size_t after_end) {
    size_t next = before_start;
    for (size_t j = after_start; j < after_end; ++j) {
      for (size_t i = next; i < before_end; ++i) {
        if (before[i].definition == after[j].definition) {
          matches[j] = i;
          next = i + 1;
          break;
        }
      }
    }
  };

  size_t i = 0;
  size_t j = 0;
  size_t gap_i = 0;
  size_t gap_j = 0;
  while (i < rows && j < columns) {
    if (before[i].text == after[j].text) {
      match_gap(gap_i, i, gap_j, j);
      matches[j] = i;
      gap_i = ++i;
      gap_j = ++j;
    } else if (at(i + 1, j) >= at(i, j + 1)) {
      ++i;
    } else {
      ++j;
    }
  }
  match_gap(gap_i, rows, gap_j, columns);
  return matches;
}

} // namespace strafe::world
