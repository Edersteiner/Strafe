#include "world/map_loader.h"

#include "strafe/core/json.h"
#include "strafe/core/json_value.h"
#include "strafe/core/log.h"
#include "strafe/core/utils.h"
#include "strafe/ecs/registry.h"
#include "world/entity_definition.h"

#include <array>
#include <format>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace strafe::world {

namespace {

constexpr std::string_view kMapExtension = ".map";

// Each definition is read once per map. Null for one that failed.
using DefinitionCache = std::map<std::string, std::unique_ptr<EntityDefinition>, std::less<>>;

EntityDefinition *
loadDefinition(DefinitionCache &definitions, const std::string &path, const ecs::ComponentRegistry &components) {
  auto found = definitions.find(path);
  if (found == definitions.end()) {
    found = definitions.emplace(path, EntityDefinition::load(path, components)).first;
  }
  return found->second.get();
}

bool placeEntity(
    json::Reader placement, DefinitionCache &definitions, const ecs::ComponentRegistry &components,
    ecs::Registry &registry, PlacedEntity &placed) {
  // The definition is read first, since overrides can only name its components.
  static constexpr std::array<std::string_view, 2> kFields{"entity", "overrides"};
  EntityDefinition *definition = nullptr;
  bool has_entity = false;
  bool ok = placement.forEachMember("a placement", [&](std::string_view key, json::Reader member) {
    if (key == "entity") {
      has_entity = true;
      std::string &path = placed.definition;
      if (!member.readString(path)) {
        return false;
      }
      definition = loadDefinition(definitions, path, components);
      if (definition == nullptr) {
        member.error(std::format("can't load the entity '{}'", path));
        return false;
      }
      return true;
    }
    if (key == "overrides") {
      return true;
    }
    member.unknownName("a field of a placement", key, kFields);
    return false;
  });
  if (!ok) {
    return false;
  }
  if (!has_entity) {
    placement.error(R"(a placement needs an "entity")");
    return false;
  }

  json::Value text;
  if (!json::read(placement, text)) {
    return false;
  }
  placed.text = json::toString(text).value_or("");
  placed.entity = definition->spawn(registry);
  return placement.forEachMember("a placement", [&](std::string_view key, json::Reader member) {
    return key != "overrides" || definition->applyOverrides(registry, placed.entity, member);
  });
}

} // namespace

bool loadMap(
    const std::string &path, const ecs::ComponentRegistry &components, ecs::Registry &registry, Map &map,
    std::vector<PlacedEntity> &placed, std::vector<std::string> &definitions) {
  if (!path.ends_with(kMapExtension)) {
    log::error("{}: a map is a {} file", path, kMapExtension);
    return false;
  }
  const std::optional<std::string> text = json::detail::readText(utils::contentPath(path));
  if (!text) {
    return false;
  }
  json::detail::InputDocument document(path);
  if (!document.parse(*text)) {
    return false;
  }

  map = {.path = path};
  placed.clear();
  DefinitionCache cache;
  static constexpr std::array<std::string_view, 3> kFields{"name", "brushes", "entities"};
  const bool ok = document.root().forEachMember("a map", [&](std::string_view key, json::Reader member) {
    if (key == "name") {
      return member.readString(map.name);
    }
    if (key == "brushes") {
      return json::read(member, map.brushes);
    }
    if (key == "entities") {
      return member.forEachElement([&](size_t /*index*/, json::Reader placement) {
        return placeEntity(placement, cache, components, registry, placed.emplace_back());
      });
    }
    member.unknownName("a field of a map", key, kFields);
    return false;
  });
  bool brushes_ok = true;
  for (size_t index = 0; index < map.brushes.size(); ++index) {
    if (const std::optional<std::string> error = brushError(map.brushes[index])) {
      log::error("{}: brush {} {}", path, index + 1, *error);
      brushes_ok = false;
    }
  }
  definitions.clear();
  for (const auto &[definition, loaded] : cache) {
    definitions.push_back(definition);
  }
  return ok && brushes_ok;
}

} // namespace strafe::world
