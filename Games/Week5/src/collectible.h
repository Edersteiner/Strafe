#pragma once

#include "strafe/ecs/registry.h"

// Picked up, and destroyed, when a player comes close.
struct [[component]] Collectible {};

// Any Collectible within reach of a player is destroyed and counted.
[[system(after = "movePlayer")]] void collect(strafe::ecs::Registry &registry);

#include "collectible.gen.h"
