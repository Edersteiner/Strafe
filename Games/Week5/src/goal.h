#pragma once

#include "strafe/ecs/registry.h"

// The way out. It opens once no Collectible is left.
struct [[component]] Goal {
  [[state]] bool open = false;
};

// Lights each closed Goal once no Collectible is left.
[[system(after = "collect")]] void openGoal(strafe::ecs::Registry &registry);

// A player at an open Goal moves on to the next map.
[[system(after = "openGoal")]] void reachGoal(strafe::ecs::Registry &registry);

#include "goal.gen.h"
