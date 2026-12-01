#pragma once

#include "strafe/core/json.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace strafe::json {

// Any JSON value, owned, for data whose shape is only known at runtime, such as
// a game's component values in the editor. Objects keep their members in
// order, so a file read and written again only changes what was edited.
struct Value {
  struct Member;
  using Array = std::vector<Value>;
  using Object = std::vector<Member>;

  // std::monostate is null.
  std::variant<std::monostate, bool, int64_t, double, std::string, Array, Object> data;

  // The member's value, or null when this isn't an object or has no such member.
  const Value *find(std::string_view key) const;
  Value *find(std::string_view key);
};

struct Value::Member {
  std::string key;
  Value value;
};

template <> struct Serializer<Value> {
  static void write(Writer out, const Value &value);
  static bool read(Reader in, Value &value);
};

} // namespace strafe::json
