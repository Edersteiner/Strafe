#include "collectible.h"

#include "player.h"

#include "strafe/components/core/name.h"
#include "strafe/core/log.h"

#include <algorithm>
#include <vector>

using namespace strafe;

namespace {

constexpr float kPickupReach = 1.8f;

} // namespace

void collect(ecs::Registry &registry) {
  std::vector<ecs::Entity> collected;
  for (auto [player_entity, eyes, player] : registry.query<const Transform, Player>()) {
    for (auto [entity, transform, collectible] : registry.query<const Transform, const Collectible>()) {
      if (length(transform.position - eyes.position) <= kPickupReach &&
          std::ranges::find(collected, entity) == collected.end()) {
        collected.push_back(entity);
        ++player.collected;
        const Name *name = registry.tryGet<Name>(entity);
        log::info("Picked up {}", name ? name->value : "an item");
      }
    }
  }
  for (const ecs::Entity entity : collected) {
    registry.destroy(entity);
  }
}
