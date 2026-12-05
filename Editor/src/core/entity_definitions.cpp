#include "core/entity_definitions.h"

#include "core/project.h"

#include "strafe/core/json.h"
#include "strafe/core/types/transform.h"
#include "strafe/core/utils.h"
#include "strafe/ecs/component_registry.h"
#include "strafe/ecs/pool.h"
#include "strafe/ecs/registry.h"
#include "strafe/engine.h"
#include "strafe/game_data.h"

#include <algorithm>
#include <string>
#include <system_error>
#include <utility>
#include <variant>

namespace strafe::editor {

namespace {

constexpr std::string_view kExposed = "exposed";

std::optional<std::filesystem::file_time_type> writeTime(const std::string &path) {
  std::error_code error;
  const std::filesystem::file_time_type time = std::filesystem::last_write_time(utils::contentPath(path), error);
  return error ? std::nullopt : std::optional(time);
}

} // namespace

const json::Value::Object *componentsOf(const json::Value &definition) {
  const json::Value *components = definition.find("components");
  return components != nullptr ? std::get_if<json::Value::Object>(&components->data) : nullptr;
}

json::Value::Object &componentsOf(json::Value &definition) {
  if (!std::holds_alternative<json::Value::Object>(definition.data)) {
    definition.data = json::Value::Object{};
  }
  json::Value *components = definition.find("components");
  if (components == nullptr) {
    auto &members = std::get<json::Value::Object>(definition.data);
    members.push_back({.key = "components", .value = {json::Value::Object{}}});
    components = &members.back().value;
  }
  if (!std::holds_alternative<json::Value::Object>(components->data)) {
    components->data = json::Value::Object{};
  }
  return std::get<json::Value::Object>(components->data);
}

std::string_view shortName(std::string_view component) {
  const size_t colons = component.rfind("::");
  return colons == std::string_view::npos ? component : component.substr(colons + 2);
}

// Values nest as deep as their types do, which the game's own code bounds.
// NOLINTNEXTLINE(misc-no-recursion)
json::Value overlay(const json::Value &under, const json::Value &over) {
  const auto *under_members = std::get_if<json::Value::Object>(&under.data);
  const auto *over_members = std::get_if<json::Value::Object>(&over.data);
  if (under_members == nullptr || over_members == nullptr) {
    return over;
  }
  json::Value result = under;
  auto &members = std::get<json::Value::Object>(result.data);
  for (const json::Value::Member &member : *over_members) {
    if (json::Value *existing = result.find(member.key)) {
      *existing = overlay(*existing, member.value);
    } else {
      members.push_back(member);
    }
  }
  return result;
}

bool alwaysExposed(std::string_view component) { return component == ecs::componentName<Transform>(); }

std::vector<std::string> exposedFields(const json::Value &definition, std::string_view component) {
  std::vector<std::string> fields;
  const json::Value *exposed = definition.find(kExposed);
  const json::Value *listed = exposed != nullptr ? exposed->find(component) : nullptr;
  if (const auto *names = listed != nullptr ? std::get_if<json::Value::Array>(&listed->data) : nullptr) {
    for (const json::Value &name : *names) {
      if (const auto *text = std::get_if<std::string>(&name.data)) {
        fields.push_back(*text);
      }
    }
  }
  return fields;
}

void setExposedFields(json::Value &definition, std::string_view component, const std::vector<std::string> &fields) {
  auto *members = std::get_if<json::Value::Object>(&definition.data);
  if (members == nullptr) {
    return;
  }
  const auto is_exposed = [](const json::Value::Member &member) { return member.key == kExposed; };
  json::Value *exposed = definition.find(kExposed);
  if (exposed == nullptr || !std::holds_alternative<json::Value::Object>(exposed->data)) {
    if (fields.empty()) {
      return;
    }
    std::erase_if(*members, is_exposed);
    members->push_back({.key = std::string(kExposed), .value = {json::Value::Object{}}});
    exposed = &members->back().value;
  }
  auto &components = std::get<json::Value::Object>(exposed->data);
  std::erase_if(components, [&](const json::Value::Member &member) { return member.key == component; });
  if (!fields.empty()) {
    json::Value::Array names;
    for (const std::string &field : fields) {
      names.push_back({field});
    }
    components.push_back({.key = std::string(component), .value = {std::move(names)}});
  }
  if (components.empty()) {
    std::erase_if(*members, is_exposed);
  }
}

json::Value exposedOnly(const json::Value &definition, std::string_view component, const json::Value &value) {
  if (alwaysExposed(component) || !std::holds_alternative<json::Value::Object>(value.data)) {
    return value;
  }
  const std::vector<std::string> exposed = exposedFields(definition, component);
  json::Value only = value;
  std::erase_if(std::get<json::Value::Object>(only.data), [&](const json::Value::Member &member) {
    return std::ranges::find(exposed, member.key) == exposed.end();
  });
  return only;
}

bool readComponent(
    ecs::Registry &registry, ecs::Entity entity, std::string_view component, const json::Value &value,
    std::string_view source) {
  const ecs::ComponentDesc *desc = Engine::components().find(component);
  if (desc == nullptr) {
    return false;
  }
  const std::optional<std::string> text = json::toString(value);
  json::detail::InputDocument document(std::string(source) + ": " + std::string(component));
  return text && document.parse(*text) && desc->read(document.root(), registry.pool(*desc).getOrAdd(entity));
}

const json::Value *DefinitionCache::find(const Project &project, const std::string &path) {
  auto found = entries_.find(path);
  if (found == entries_.end()) {
    Entry entry;
    const auto builtin = std::ranges::find(project.game_data.builtin_entities, path, &gamedata::BuiltinEntity::path);
    if (builtin != project.game_data.builtin_entities.end()) {
      entry.definition = builtin->definition;
    } else {
      entry.write_time = writeTime(path);
      if (const std::optional<std::string> text = json::detail::readText(utils::contentPath(path))) {
        entry.definition = json::fromString<json::Value>(*text, path);
      }
    }
    found = entries_.emplace(path, std::move(entry)).first;
  }
  return found->second.definition ? &*found->second.definition : nullptr;
}

bool DefinitionCache::forgetChanged() {
  const size_t before = entries_.size();
  std::erase_if(entries_, [](const auto &entry) {
    const auto &[path, cached] = entry;
    return cached.write_time && writeTime(path) != cached.write_time;
  });
  return entries_.size() != before;
}

} // namespace strafe::editor
