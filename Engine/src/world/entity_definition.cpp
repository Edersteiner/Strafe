#include "world/entity_definition.h"

#include "strafe/components/world/entity_source.h"
#include "strafe/core/json_value.h"
#include "strafe/core/log.h"
#include "strafe/core/types/transform.h"
#include "strafe/core/utils.h"
#include "strafe/ecs/component_registry.h"
#include "strafe/ecs/registry.h"
#include "strafe/resources/resource_manager.h"

#include <algorithm>
#include <array>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace strafe::world {

namespace {

constexpr std::string_view kEntityExtension = ".entity";

constexpr std::array kBuiltinEntities{
    BuiltinEntity{
        .path = "builtin:directional_light",
        .json = R"({"components": {"strafe::Name": {"value": "DirectionalLight"}, "strafe::DirectionalLight": {}},)"
                R"("exposed": {"strafe::DirectionalLight": ["direction", "color", "ambient"]}})"},
};

std::optional<std::string> definitionText(const std::string &path) {
  if (path.starts_with(resources::kBuiltinPrefix)) {
    const auto *found = std::ranges::find(kBuiltinEntities, path, &BuiltinEntity::path);
    if (found == kBuiltinEntities.end()) {
      std::string paths;
      for (const BuiltinEntity &builtin : kBuiltinEntities) {
        paths += std::format("{}{}", paths.empty() ? "" : ", ", builtin.path);
      }
      log::error("{}: there is no such built-in entity; expected one of {}", path, paths);
      return std::nullopt;
    }
    return std::string(found->json);
  }
  if (!path.ends_with(kEntityExtension)) {
    log::error("{}: an entity definition is a {} file", path, kEntityExtension);
    return std::nullopt;
  }
  return json::detail::readText(utils::contentPath(path));
}

} // namespace

std::span<const BuiltinEntity> builtinEntities() { return kBuiltinEntities; }

EntityDefinition::EntityDefinition(std::string path) : path_(std::move(path)), document_(path_) {}

EntityDefinition::~EntityDefinition() = default;

std::unique_ptr<EntityDefinition>
EntityDefinition::load(const std::string &path, const ecs::ComponentRegistry &components) {
  const std::optional<std::string> text = definitionText(path);
  if (!text) {
    return nullptr;
  }
  std::unique_ptr<EntityDefinition> definition(new EntityDefinition(path));
  if (!definition->document_.parse(*text)) {
    return nullptr;
  }

  std::vector<std::string_view> names;
  for (const ecs::ComponentDesc &desc : components.components()) {
    names.push_back(desc.name);
  }
  // The components come first, since "exposed" can only name those.
  static constexpr std::array<std::string_view, 2> kFields{"components", "exposed"};
  bool ok = definition->document_.root().forEachMember(
      "an entity definition", [&](std::string_view key, json::Reader member) {
        if (key == "exposed") {
          return true;
        }
        if (key != "components") {
          member.unknownName("a field of an entity definition", key, kFields);
          return false;
        }
        return member.forEachMember("the components", [&](std::string_view name, json::Reader value) {
          const ecs::ComponentDesc *desc = components.find(name);
          if (desc == nullptr) {
            value.unknownName("a component", name, names);
            return false;
          }
          definition->components_.push_back(desc);
          return true;
        });
      });
  ok = ok &&
      definition->document_.root().forEachMember(
          "an entity definition", [&](std::string_view key, json::Reader member) {
            return key != "exposed" || definition->readExposed(member);
          });
  if (!ok) {
    return nullptr;
  }

  // Reading the values into a throwaway entity reports their errors once,
  // rather than once per placement.
  ecs::Registry scratch;
  if (!definition->read(scratch, scratch.create())) {
    return nullptr;
  }
  return definition;
}

ecs::Entity EntityDefinition::spawn(ecs::Registry &registry) {
  const ecs::Entity entity = registry.create();
  read(registry, entity);
  registry.add<EntitySource>(entity, {.path = path_});
  return entity;
}

bool EntityDefinition::applyOverrides(ecs::Registry &registry, ecs::Entity entity, json::Reader overrides) const {
  std::vector<std::string_view> names;
  names.reserve(components_.size());
  for (const ecs::ComponentDesc *desc : components_) {
    names.push_back(desc->name);
  }
  const std::string what = std::format("a component of {}", path_);
  return overrides.forEachMember("the overrides", [&](std::string_view name, json::Reader value) {
    const ecs::ComponentDesc *desc = component(name);
    if (desc == nullptr) {
      value.unknownName(what, name, names);
      return false;
    }
    std::vector<std::string_view> hidden;
    const bool is_object = value.forEachMember(desc->name, [&](std::string_view field, json::Reader /*member*/) {
      if (!exposes(*desc, field)) {
        hidden.push_back(field);
      }
      return true;
    });
    if (!is_object) {
      return false;
    }
    void *component = registry.pool(*desc).get(entity);
    if (hidden.empty()) {
      return desc->read(value, component);
    }
    for (const std::string_view field : hidden) {
      log::warn("{}: {}.{} isn't exposed, so a map can't change it. Ignoring it", path_, desc->name, field);
    }
    return readWithout(*desc, value, hidden, component);
  });
}

bool EntityDefinition::exposes(const ecs::ComponentDesc &component, std::string_view field) const {
  if (component.id == ecs::componentId<Transform>()) {
    return true;
  }
  const auto found = std::ranges::find(exposed_, &component, &Exposed::component);
  return found != exposed_.end() && std::ranges::find(found->fields, field) != found->fields.end();
}

const ecs::ComponentDesc *EntityDefinition::component(std::string_view name) const {
  const auto found =
      std::ranges::find_if(components_, [&](const ecs::ComponentDesc *desc) { return desc->name == name; });
  return found == components_.end() ? nullptr : *found;
}

bool EntityDefinition::readExposed(json::Reader exposed) {
  std::vector<std::string_view> names;
  names.reserve(components_.size());
  for (const ecs::ComponentDesc *desc : components_) {
    names.push_back(desc->name);
  }
  const std::string what = std::format("a component of {}", path_);
  return exposed.forEachMember("the exposed fields", [&](std::string_view name, json::Reader fields) {
    const ecs::ComponentDesc *desc = component(name);
    if (desc == nullptr) {
      fields.unknownName(what, name, names);
      return false;
    }
    Exposed &entry = exposed_.emplace_back(Exposed{.component = desc});
    return fields.forEachElement([&](size_t /*index*/, json::Reader field) {
      std::string_view field_name;
      if (!field.readString(field_name)) {
        return false;
      }
      entry.fields.push_back(field_name);
      return true;
    });
  });
}

bool EntityDefinition::read(ecs::Registry &registry, ecs::Entity entity) {
  return document_.root().forEachMember("an entity definition", [&](std::string_view key, json::Reader member) {
    if (key != "components") {
      return true;
    }
    return member.forEachMember("the components", [&](std::string_view name, json::Reader value) {
      const ecs::ComponentDesc &desc = *component(name);
      return desc.read(value, registry.pool(desc).getOrAdd(entity));
    });
  });
}

bool EntityDefinition::readWithout(
    const ecs::ComponentDesc &component, json::Reader overrides, std::span<const std::string_view> hidden,
    void *value) const {
  json::Value copy;
  if (!json::read(overrides, copy)) {
    return false;
  }
  auto &members = std::get<json::Value::Object>(copy.data);
  std::erase_if(members, [&](const json::Value::Member &member) {
    return std::ranges::find(hidden, member.key) != hidden.end();
  });
  const std::optional<std::string> text = json::toString(copy);
  json::detail::InputDocument document(path_ + ": " + std::string(component.name));
  return text && document.parse(*text) && component.read(document.root(), value);
}

} // namespace strafe::world
