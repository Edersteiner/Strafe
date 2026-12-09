#include "world/save_state.h"

#include "strafe/core/log.h"
#include "strafe/ecs/component_registry.h"
#include "strafe/ecs/registry.h"

#include <cstdint>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>

namespace strafe::world {

std::optional<std::vector<SavedPool>> savePools(const ecs::ComponentRegistry &components, ecs::Registry &registry) {
  std::vector<SavedPool> pools;
  bool ok = true;
  for (const std::unique_ptr<ecs::PoolBase> &pool : registry.pools()) {
    const ecs::ComponentDesc *component = components.find(pool->id());
    if (component == nullptr) {
      if (pool->size() > 0) {
        log::warn("{} isn't a [[component]], so saves leave it out", pool->name());
      }
      continue;
    }
    SavedPool &saved = pools.emplace_back(SavedPool{.component = std::string(component->name)});
    saved.components.reserve(pool->size());
    for (const ecs::Entity entity : pool->entities()) {
      const void *data = pool->get(entity);
      std::optional<json::Value> value =
          json::toValue([&](json::Writer out) { component->write(out, data); }, component->name);
      if (value) {
        saved.components.push_back({.entity = entity, .value = std::move(*value)});
      }
      ok = value.has_value() && ok;
    }
  }
  if (!ok) {
    return std::nullopt;
  }
  return pools;
}

bool restoreRegistry(
    const ecs::ComponentRegistry &components, const SaveFile &save, ecs::Registry &registry, std::string_view source) {
  if (!registry.restoreSlots({.generations = save.generations, .free = save.free_slots})) {
    return false;
  }
  bool ok = true;
  for (const SavedPool &pool : save.pools) {
    const ecs::ComponentDesc *component = components.find(pool.component);
    if (component == nullptr) {
      log::error("{}: there is no component {}", source, pool.component);
      ok = false;
      continue;
    }
    // Added in the saved order, which is the order queries visit them in.
    ecs::PoolBase &restored = registry.pool(*component);
    for (const SavedComponent &saved : pool.components) {
      if (!registry.alive(saved.entity) || restored.contains(saved.entity)) {
        log::error(
            "{}: {} of entity {} {}", source, pool.component, saved.entity,
            registry.alive(saved.entity) ? "appears twice" : "isn't alive");
        ok = false;
        continue;
      }
      void *data = restored.getOrAdd(saved.entity);
      ok = json::readValue(
               saved.value, [&](json::Reader in) { return component->read(in, data); },
               std::format("{} (entity {}) {}", source, saved.entity, pool.component)) &&
          ok;
    }
  }
  return ok;
}

std::optional<SaveFile> parseSave(std::string_view text, std::string_view source) {
  const std::optional<json::Value> value = json::fromString<json::Value>(text, source);
  if (!value) {
    return std::nullopt;
  }
  const json::Value *version = value->find("format_version");
  const auto *number = version != nullptr ? std::get_if<int64_t>(&version->data) : nullptr;
  if (number == nullptr || *number != kSaveFormatVersion) {
    log::error(
        "{}: is format version {}, and this build reads {}", source,
        number != nullptr ? std::to_string(*number) : "unknown", kSaveFormatVersion);
    return std::nullopt;
  }
  SaveFile save;
  if (!json::readValue(*value, [&](json::Reader in) { return json::read(in, save); }, source)) {
    return std::nullopt;
  }
  return save;
}

json::Value valuesObject(std::span<const ComponentValue> values) {
  json::Value::Object members;
  members.reserve(values.size());
  for (const ComponentValue &value : values) {
    members.push_back({.key = std::string(value.component->name), .value = value.value});
  }
  return {.data = std::move(members)};
}

std::optional<std::vector<ComponentValue>>
valuesFromObject(const ecs::ComponentRegistry &components, const json::Value &object, std::string_view source) {
  const auto *members = std::get_if<json::Value::Object>(&object.data);
  if (members == nullptr) {
    log::error("{}: a placement's values aren't an object", source);
    return std::nullopt;
  }
  std::vector<ComponentValue> values;
  values.reserve(members->size());
  for (const json::Value::Member &member : *members) {
    const ecs::ComponentDesc *component = components.find(member.key);
    if (component == nullptr) {
      log::error("{}: there is no component {}", source, member.key);
      return std::nullopt;
    }
    values.push_back({.component = component, .value = member.value});
  }
  return values;
}

} // namespace strafe::world
