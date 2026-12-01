#pragma once

#include "core/game_runner.h"

namespace strafe::editor {

// What the last build and run printed. Opens by itself when a build fails.
class BuildOutput {
public:
  void draw(GameRunner &runner);

  bool open = false;
};

} // namespace strafe::editor
