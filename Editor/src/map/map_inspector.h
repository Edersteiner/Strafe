#pragma once

namespace strafe::editor {

class MapEditContext;
struct Project;

// The Inspector panel's contents: the selected brush's fields, the fields the
// selected entity's definition exposes, or the map's own without a selection.
void drawMapInspector(MapEditContext &context, const Project &project);

} // namespace strafe::editor
