#pragma once

#include "strafe/core/json_value.h"
#include "strafe/core/type_registry.h"
#include "strafe/ecs/system.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// What a game is made of, for tools that never link it, such as the editor.
// Every build of a game writes it with --dump-reflection, and the editor reads
// it with gamedata::load.
namespace strafe::gamedata {

// A field of a record type.
struct [[reflect]] Field {
  std::string name;
  // The field's type by name, or empty when the type isn't described.
  std::string type;
  std::string help;
  // The handle field whose resource this names a part of, like "model" for a
  // mesh's name. Looked for in the field's record, then in the records it's in.
  std::string part_of;
  // Changed by the game while it runs, so saves keep it and the editor
  // doesn't offer it.
  bool state = false;
};

// A named value of an enum type.
struct [[reflect]] Enumerator {
  std::string name;
  int64_t value = 0;
  std::string help;
};

// A type the game can read and write. Which members are filled in depends on
// kind, as in reflect::TypeDesc.
struct [[reflect]] Type {
  std::string name;
  reflect::TypeKind kind = reflect::TypeKind::Builtin;
  reflect::Origin origin = reflect::Origin::Engine;
  std::string help;
  // Set for a [[file]] record, without the dot.
  std::string file_extension;
  std::vector<Field> fields;
  std::vector<Enumerator> enumerators;
  // The type an Optional, Vector or Array holds, by name.
  std::string element;
  // How many elements an Array has.
  uint64_t count = 0;
  // The resource kind a Handle refers to, like "model".
  std::string resource;
  // A record as it starts when nothing sets its fields, such as a Transform's
  // scale of one. Null for other kinds.
  json::Value default_value;
};

// A type that entity definitions can add to an entity.
struct [[reflect]] Component {
  // Also the name of its record in GameData::types.
  std::string name;
  reflect::Origin origin = reflect::Origin::Engine;
  // The component as it starts when a definition adds it without values.
  json::Value default_value;
};

// An entity definition that the engine provides, which maps place by path.
struct [[reflect]] BuiltinEntity {
  std::string path;
  // Written like a .entity file.
  json::Value definition;
};

// A system in the order its stage runs them.
struct [[reflect]] System {
  std::string name;
  ecs::Stage stage = ecs::Stage::Update;
  reflect::Origin origin = reflect::Origin::Engine;
  std::string help;
  // "path:line" of its declaration.
  std::string source;
  // Systems of its stage that it runs before or after, by name.
  std::vector<std::string> before;
  std::vector<std::string> after;
  // The components it reads or writes, by name.
  std::vector<std::string> reads;
  std::vector<std::string> writes;
};

// Bumped whenever a reader of an older file would misread a newer one.
inline constexpr int64_t kFormatVersion = 3;

struct [[reflect, file("gamedata")]] GameData {
  int64_t format_version = kFormatVersion;
  std::string title;
  // The game's own executable, which wrote this file, so tools can run it.
  std::string executable;
  // AppData's folder, where the game keeps its saves and settings.
  std::string data_folder;
  std::vector<Type> types;
  std::vector<Component> components;
  std::vector<BuiltinEntity> builtin_entities;
  std::vector<System> systems;
};

// Reads a .gamedata file. The version is checked first, so a file from
// another format version fails with that rather than on its first unknown
// member. Logs every problem and returns nothing if there was one.
std::optional<GameData> load(std::string_view path);

} // namespace strafe::gamedata

#include "strafe/game_data.gen.h"
