#pragma once

#include "strafe/core/json.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace strafe::json {

// Any JSON value, owned, for data whose shape is only known at runtime, such as
// a game's component values in the editor. Objects keep their members in
// order, so a file read and written again only changes what was edited.
// Copying one copies the values inside it, so copies recurse.
// NOLINTNEXTLINE(misc-no-recursion)
struct Value {
  struct Member;
  using Array = std::vector<Value>;
  using Object = std::vector<Member>;

  // std::monostate is null.
  std::variant<std::monostate, bool, int64_t, double, std::string, Array, Object> data;

  // The member's value, or null when this isn't an object or has no such member.
  const Value *find(std::string_view key) const;
  Value *find(std::string_view key);

  // Objects are equal with their members in the same order. Values nest, so
  // comparing them recurses.
  // NOLINTNEXTLINE(misc-no-recursion)
  bool operator==(const Value &) const = default;
};

// NOLINTNEXTLINE(misc-no-recursion)
struct Value::Member {
  std::string key;
  Value value;

  // NOLINTNEXTLINE(misc-no-recursion)
  bool operator==(const Member &) const = default;
};

// What write writes, as a Value. Empty after logging when writing fails.
std::optional<Value> toValue(detail::FunctionRef<void(Writer)> write, std::string_view source);
// Gives read a reader of value. source names it in error messages.
bool readValue(const Value &value, detail::FunctionRef<bool(Reader)> read, std::string_view source);

template <> struct Serializer<Value> {
  static void write(Writer out, const Value &value);
  static bool read(Reader in, Value &value);
};

} // namespace strafe::json
