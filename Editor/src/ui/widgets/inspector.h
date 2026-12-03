#pragma once

#include "strafe/core/json_value.h"
#include "strafe/game_data.h"

#include <string_view>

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

struct InspectOptions {
  const json::Value *base = nullptr;
  bool read_only = false;
};

// Edits value as the type named type_name in game_data.types, one row per
// field in a table of names and editors. A record's fields go straight into
// the table, and any other type is a single row labelled by id.
InspectResult inspect(
    const char *id, const gamedata::GameData &game_data, std::string_view type_name, json::Value &value,
    const InspectOptions &options = {});

json::Value emptyValue(const gamedata::GameData &game_data, std::string_view type_name);

} // namespace strafe::editor
