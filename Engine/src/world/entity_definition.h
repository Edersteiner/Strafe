#pragma once

#include "strafe/core/json.h"
#include "strafe/ecs/entity.h"

#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace strafe::ecs {
struct ComponentDesc;
class ComponentRegistry;
class Registry;
} // namespace strafe::ecs

namespace strafe::world {

// One entity's components, from a .entity file such as
// {"components": {"strafe::Name": {"value": "Goal"}, "strafe::Transform": {}}},
// or a built-in definition such as "builtin:directional_light".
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
  bool applyOverrides(ecs::Registry &registry, ecs::Entity entity, json::Reader overrides) const;

private:
  explicit EntityDefinition(std::string path);

  const ecs::ComponentDesc *component(std::string_view name) const;
  bool read(ecs::Registry &registry, ecs::Entity entity);

  std::string path_;
  json::detail::InputDocument document_;
  std::vector<const ecs::ComponentDesc *> components_;
};

} // namespace strafe::world
