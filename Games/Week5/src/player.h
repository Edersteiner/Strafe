#pragma once

#include "strafe/core/math.h"

#include <cstdint>

// The one the input flies around and the camera looks through.
struct [[component]] Player {
  float speed = 5.0f;
  float boost_multiplier = 3.0f;
  float stick_turn_speed = strafe::radians(150.0f);
  float mouse_sensitivity = 0.0025f;

  [[state]] float yaw = 0.0f;
  [[state]] float pitch = 0.0f;
  [[state]] uint32_t collected = 0;
};

void aimFromTransform(Player &player, const strafe::Transform &transform);

// Looks with the mouse or right stick, and flies with the move keys or left
// stick.
[[system]] void movePlayer(strafe::Transform &transform, Player &player, float delta_seconds);

// Looks through the player's eyes.
[[system(stage = "render")]] void playerView(const strafe::Transform &transform, const Player &player);

#include "player.gen.h"
