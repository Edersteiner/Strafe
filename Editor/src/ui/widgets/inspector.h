#pragma once

#include "strafe/core/json_value.h"
#include "strafe/game_data.h"

#include <string>
#include <string_view>
#include <vector>

namespace strafe::editor {

// What an inspect call did
struct InspectResult {
  // The value is different from before the call.
  bool changed = false;
  // An edit ended this frame, such as a released drag or a ticked checkbox.
  // Each edit ends once, so one undo step per ending undoes one edit.
  bool finished = false;

  InspectResult &operator|=(const InspectResult &other) {
    changed = changed || other.changed;
    finished = finished || other.finished;
    return *this;
  }
};

// Which fields of a record maps may change, toggled from each field's row.
struct Exposure {
  // The exposed fields by name.
  std::vector<std::string> *fields = nullptr;
  // Every field is exposed, which the toggles show without changing.
  bool all = false;
};

struct InspectOptions {
  const json::Value *base = nullptr;
  bool read_only = false;
  // Only for a record. Null hides the toggles.
  const Exposure *exposure = nullptr;
  // Only for a record: the only fields that show, the ones a definition
  // exposes to maps. Others set in the value show as errors that can be
  // removed, since the game ignores them. Null shows every field.
  const std::vector<std::string> *exposed_only = nullptr;
  // Shows [[state]] fields too, which files placing entities leave to the game.
  bool show_state = false;
  // Only for a record: its Vec3 and Vec4 fields edited with a color picker.
  const std::vector<std::string> *color_fields = nullptr;
};

// Edits value as the type named type_name in game_data.types, one row per
// field in a table of names and editors. A record's fields go straight into
// the table, and any other type is a single row labelled by id.
InspectResult inspect(
    const char *id, const gamedata::GameData &game_data, std::string_view type_name, json::Value &value,
    const InspectOptions &options = {});

json::Value emptyValue(const gamedata::GameData &game_data, std::string_view type_name);

} // namespace strafe::editor
