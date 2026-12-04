#pragma once

#include "strafe/core/json.h"
#include "strafe/ecs/entity.h"

#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace strafe::ecs {
struct ComponentDesc;
class ComponentRegistry;
class Registry;
} // namespace strafe::ecs

namespace strafe::world {

struct BuiltinEntity {
  std::string_view path;
  // The definition, like the text of a .entity file.
  std::string_view json;
};

// The engine's entity definitions, which maps place by path like .entity files.
std::span<const BuiltinEntity> builtinEntities();

// One entity's components, from a .entity file such as
// {"components": {"strafe::Name": {"value": "Goal"}, "strafe::Transform": {}},
//  "exposed": {"strafe::Name": ["value"]}},
// or a built-in definition such as "builtin:directional_light". "exposed"
// lists the fields of each component that maps may change. Transform's are
// always exposed, since placing an entity is what a map is for.
class EntityDefinition {
public:
  // Null after logging why. Every value is read once here, so spawning a
  // loaded definition can't fail.
  static std::unique_ptr<EntityDefinition> load(const std::string &path, const ecs::ComponentRegistry &components);

  ~EntityDefinition();
  EntityDefinition(const EntityDefinition &) = delete;
  EntityDefinition &operator=(const EntityDefinition &) = delete;

  // A new entity with the definition's components and an EntitySource.
  ecs::Entity spawn(ecs::Registry &registry);
  // Reads new values into components the definition gave entity. Fails for
  // any other component, since a map only changes what its definitions have.
  // Fields that aren't exposed are skipped with a warning.
  bool applyOverrides(ecs::Registry &registry, ecs::Entity entity, json::Reader overrides) const;

  bool exposes(const ecs::ComponentDesc &component, std::string_view field) const;

private:
  // The fields of one component that maps may change.
  struct Exposed {
    const ecs::ComponentDesc *component = nullptr;
    // Views into document_.
    std::vector<std::string_view> fields;
  };

  explicit EntityDefinition(std::string path);

  const ecs::ComponentDesc *component(std::string_view name) const;
  bool readExposed(json::Reader exposed);
  bool read(ecs::Registry &registry, ecs::Entity entity);
  // Reads overrides without the fields named in hidden.
  bool readWithout(
      const ecs::ComponentDesc &component, json::Reader overrides, std::span<const std::string_view> hidden,
      void *value) const;

  std::string path_;
  json::detail::InputDocument document_;
  std::vector<const ecs::ComponentDesc *> components_;
  std::vector<Exposed> exposed_;
};

} // namespace strafe::world
