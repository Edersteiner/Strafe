#pragma once

#include "map/tools/map_tool.h"

#include <cstddef>

namespace strafe::editor {

// Clicking selects the brush or entity under the cursor, and the selection's
// handles move it.
class SelectTool final : public MapTool {
public:
  const char *icon() const override;
  const char *name() const override { return "Select"; }

  void updateViewport(MapEditContext &context, const Project &project, const ViewportInput &input) override;

private:
  static void entityHandles(MapEditContext &context, size_t index);
};

} // namespace strafe::editor
