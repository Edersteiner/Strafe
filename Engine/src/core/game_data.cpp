#include "core/game_data.h"

#include "strafe/core/json.h"
#include "strafe/core/log.h"
#include "strafe/core/reflect.h"
#include "strafe/core/type_registry.h"
#include "strafe/core/utils.h"
#include "strafe/ecs/component_registry.h"
#include "strafe/ecs/registry.h"
#include "strafe/ecs/system.h"
#include "world/entity_definition.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>

namespace strafe {

namespace {

// Bumped whenever a reader of an older file would misread a newer one.
constexpr int64_t kFormatVersion = 1;

// Lowercase, as [[system(stage = "render")]] spells a stage.
template <reflect::ReflectedEnum Enum> std::string lowerName(Enum value) {
  return utils::toLower(reflect::enumName(value).value_or("?"));
}

void writeHelp(json::Writer object, std::string_view help) {
  if (!help.empty()) {
    object.member("help").string(help);
  }
}

// Types are written by name, so the file reads without knowing how ids are made.
void writeTypeReference(json::Writer out, const reflect::TypeRegistry &types, reflect::TypeId id) {
  if (const reflect::TypeDesc *type = types.find(id)) {
    out.string(type->name);
  } else {
    out.null();
  }
}

void writeStrings(json::Writer out, std::span<const std::string_view> strings) {
  const json::Writer elements = out.array();
  for (const std::string_view string : strings) {
    elements.string(string);
  }
}

void writeType(json::Writer out, const reflect::TypeRegistry &types, const reflect::TypeDesc &type) {
  const json::Writer object = out.object();
  object.member("name").string(type.name);
  object.member("kind").string(lowerName(type.kind));
  object.member("origin").string(lowerName(type.origin));
  writeHelp(object, type.help);
  if (!type.file_extension.empty()) {
    object.member("file_extension").string(type.file_extension);
  }
  switch (type.kind) {
  case reflect::TypeKind::Builtin:
    break;
  case reflect::TypeKind::Record: {
    const json::Writer fields = object.member("fields").array();
    for (const reflect::FieldDesc &field : type.fields) {
      const json::Writer member = fields.object();
      member.member("name").string(field.name);
      writeTypeReference(member.member("type"), types, field.type);
      writeHelp(member, field.help);
    }
    break;
  }
  case reflect::TypeKind::Enum: {
    const json::Writer enumerators = object.member("enumerators").array();
    for (const reflect::EnumeratorDesc &enumerator : type.enumerators) {
      const json::Writer member = enumerators.object();
      member.member("name").string(enumerator.name);
      member.member("value").integer(enumerator.value);
      writeHelp(member, enumerator.help);
    }
    break;
  }
  case reflect::TypeKind::Handle:
    object.member("resource").string(type.resource);
    break;
  case reflect::TypeKind::Array:
    object.member("count").unsignedInteger(type.count);
    [[fallthrough]];
  case reflect::TypeKind::Optional:
  case reflect::TypeKind::Vector:
    writeTypeReference(object.member("element"), types, type.element);
    break;
  }
}

// The values a component starts with when an entity definition adds it.
void writeComponents(json::Writer out, const ecs::ComponentRegistry &components) {
  const json::Writer elements = out.array();
  ecs::Registry scratch;
  const ecs::Entity entity = scratch.create();
  for (const ecs::ComponentDesc &component : components.components()) {
    const json::Writer object = elements.object();
    object.member("name").string(component.name);
    object.member("origin").string(lowerName(component.origin));
    component.write(object.member("default"), scratch.pool(component).getOrAdd(entity));
  }
}

// As a map places them, so the editor reads them like any .entity file.
bool writeBuiltinEntities(json::Writer out) {
  const json::Writer elements = out.array();
  bool ok = true;
  for (const world::BuiltinEntity &builtin : world::builtinEntities()) {
    json::detail::InputDocument document(builtin.path);
    if (!document.parse(builtin.json)) {
      ok = false;
      continue;
    }
    const json::Writer object = elements.object();
    object.member("path").string(builtin.path);
    object.member("definition").copy(document.root());
  }
  return ok;
}

void writeSystems(json::Writer out, const ecs::Schedule &schedule) {
  const json::Writer elements = out.array();
  for (size_t stage = 0; stage < static_cast<size_t>(ecs::Stage::Count); ++stage) {
    for (const ecs::SystemDesc *system : schedule.stage(static_cast<ecs::Stage>(stage))) {
      const json::Writer object = elements.object();
      object.member("name").string(system->name);
      object.member("stage").string(lowerName(system->stage));
      object.member("origin").string(lowerName(system->origin));
      writeHelp(object, system->help);
      object.member("source").string(system->source);
      writeStrings(object.member("before"), system->before);
      writeStrings(object.member("after"), system->after);
      writeStrings(object.member("reads"), system->reads);
      writeStrings(object.member("writes"), system->writes);
    }
  }
}

} // namespace

bool writeGameData(const std::string &path, const GameData &data) {
  json::detail::OutputDocument document(path);
  const json::Writer root = document.root().object();
  root.member("format_version").integer(kFormatVersion);
  root.member("title").string(data.title);
  const json::Writer types = root.member("types").array();
  for (const reflect::TypeDesc &type : data.types.types()) {
    writeType(types, data.types, type);
  }
  writeComponents(root.member("components"), data.components);
  const bool builtins_ok = writeBuiltinEntities(root.member("builtin_entities"));
  writeSystems(root.member("systems"), data.systems);

  const std::optional<std::string> text = document.finish();
  if (!builtins_ok || !text) {
    log::error("{}: not written, since the game data had errors", path);
    return false;
  }
  const std::filesystem::path folder = std::filesystem::path(path).parent_path();
  std::error_code error;
  if (!folder.empty() && !std::filesystem::create_directories(folder, error) && error) {
    log::error("{}: can't create the folder: {}", folder.string(), error.message());
    return false;
  }
  return json::detail::writeText(path, *text);
}

} // namespace strafe
