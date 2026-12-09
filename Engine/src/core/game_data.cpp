#include "core/game_data.h"

#include "strafe/core/json.h"
#include "strafe/core/json_value.h"
#include "strafe/core/log.h"
#include "strafe/core/reflect.h"
#include "strafe/core/type_registry.h"
#include "strafe/ecs/component_registry.h"
#include "strafe/ecs/registry.h"
#include "strafe/ecs/system.h"
#include "strafe/game_data.h"
#include "world/entity_definition.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace strafe {

namespace {

// Types are written by name, so the file reads without knowing how ids are made.
std::string typeName(const reflect::TypeRegistry &types, reflect::TypeId id) {
  const reflect::TypeDesc *type = types.find(id);
  return type != nullptr ? std::string(type->name) : std::string();
}

std::vector<std::string> strings(std::span<const std::string_view> views) { return {views.begin(), views.end()}; }

// Writes only take a json::Writer, so defaults go through text on their way
// into a json::Value.
std::optional<json::Value> valueOf(std::string_view name, json::detail::FunctionRef<void(json::Writer)> write) {
  json::detail::OutputDocument document(name);
  write(document.root());
  const std::optional<std::string> text = document.finish();
  return text ? json::fromString<json::Value>(*text, name) : std::nullopt;
}

gamedata::Type describeType(const reflect::TypeRegistry &types, const reflect::TypeDesc &desc) {
  gamedata::Type type{
      .name = std::string(desc.name),
      .kind = desc.kind,
      .origin = desc.origin,
      .help = std::string(desc.help),
      .file_extension = std::string(desc.file_extension),
      .element = typeName(types, desc.element),
      .count = desc.count,
      .resource = std::string(desc.resource),
  };
  if (desc.write_default != nullptr) {
    type.default_value = valueOf(desc.name, desc.write_default).value_or(json::Value{});
  }
  for (const reflect::FieldDesc &field : desc.fields) {
    type.fields.push_back(
        {.name = std::string(field.name),
         .type = typeName(types, field.type),
         .help = std::string(field.help),
         .part_of = std::string(field.part_of),
         .state = field.state});
  }
  for (const reflect::EnumeratorDesc &enumerator : desc.enumerators) {
    type.enumerators.push_back(
        {.name = std::string(enumerator.name), .value = enumerator.value, .help = std::string(enumerator.help)});
  }
  return type;
}

std::optional<json::Value> defaultValue(const ecs::ComponentDesc &component, ecs::Registry &scratch) {
  void *value = scratch.pool(component).getOrAdd(scratch.create());
  return valueOf(component.name, [&](json::Writer out) { component.write(out, value); });
}

} // namespace

gamedata::GameData describeGame(
    std::string_view title, std::string_view executable, const reflect::TypeRegistry &types,
    const ecs::ComponentRegistry &components, const ecs::Schedule &systems) {
  gamedata::GameData data{.title = std::string(title), .executable = std::string(executable)};
  for (const reflect::TypeDesc &type : types.types()) {
    data.types.push_back(describeType(types, type));
  }

  ecs::Registry scratch;
  for (const ecs::ComponentDesc &component : components.components()) {
    data.components.push_back(
        {.name = std::string(component.name),
         .origin = component.origin,
         .default_value = defaultValue(component, scratch).value_or(json::Value{})});
  }

  for (const world::BuiltinEntity &builtin : world::builtinEntities()) {
    data.builtin_entities.push_back(
        {.path = std::string(builtin.path),
         .definition = json::fromString<json::Value>(builtin.json, builtin.path).value_or(json::Value{})});
  }

  for (size_t stage = 0; stage < static_cast<size_t>(ecs::Stage::Count); ++stage) {
    for (const ecs::SystemDesc *system : systems.stage(static_cast<ecs::Stage>(stage))) {
      data.systems.push_back({
          .name = std::string(system->name),
          .stage = system->stage,
          .origin = system->origin,
          .help = std::string(system->help),
          .source = std::string(system->source),
          .before = strings(system->before),
          .after = strings(system->after),
          .reads = strings(system->reads),
          .writes = strings(system->writes),
      });
    }
  }
  return data;
}

namespace gamedata {

std::optional<GameData> load(std::string_view path) {
  if (!json::detail::hasExtension(path, reflect::TypeInfo<GameData>::file_extension, reflect::typeName<GameData>())) {
    return std::nullopt;
  }
  const std::optional<std::string> text = json::detail::readText(path);
  if (!text) {
    return std::nullopt;
  }
  // The version is read on its own first, since a newer file can have members
  // this version's GameData would reject.
  const std::optional<json::Value> value = json::fromString<json::Value>(*text, path);
  if (!value) {
    return std::nullopt;
  }
  const json::Value *version = value->find("format_version");
  const int64_t *number = version != nullptr ? std::get_if<int64_t>(&version->data) : nullptr;
  if (number == nullptr) {
    log::error("{}: has no format_version, so it isn't a .gamedata file", path);
    return std::nullopt;
  }
  if (*number != kFormatVersion) {
    log::error(
        "{}: is format version {}, and this build reads version {}. Rebuild the game and this tool with the same "
        "engine",
        path, *number, kFormatVersion);
    return std::nullopt;
  }
  return json::fromString<GameData>(*text, path);
}

} // namespace gamedata

} // namespace strafe
