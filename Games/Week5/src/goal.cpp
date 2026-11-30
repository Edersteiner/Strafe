#include "goal.h"

#include "collectible.h"
#include "maps.h"
#include "player.h"

#include "strafe/components/rendering/mesh_renderer.h"
#include "strafe/core/log.h"

using namespace strafe;

namespace {

constexpr float kGoalReach = 1.8f;
constexpr Vec4 kOpenGoalTint(3.0f, 2.4f, 1.4f, 1.0f);

} // namespace

void openGoal(ecs::Registry &registry) {
  if (registry.count<Collectible>() > 0) {
    return;
  }
  for (auto [entity, goal, renderer] : registry.query<Goal, MeshRenderer>()) {
    if (!goal.open) {
      goal.open = true;
      renderer.setParam("tint", kOpenGoalTint);
      log::info("The way out is open");
    }
  }
}

void reachGoal(ecs::Registry &registry) {
  for (auto [player_entity, eyes, player] : registry.query<const Transform, const Player>()) {
    for (auto [entity, transform, goal] : registry.query<const Transform, const Goal>()) {
      if (goal.open && length(transform.position - eyes.position) <= kGoalReach) {
        log::info("Reached the way out with {} collected", player.collected);
        loadNextMap();
        return;
      }
    }
  }
}
