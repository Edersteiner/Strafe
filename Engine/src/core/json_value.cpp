#include "strafe/core/json_value.h"

#include "strafe/core/json.h"

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>

namespace strafe::json {

const Value *Value::find(std::string_view key) const {
  const auto *object = std::get_if<Object>(&data);
  if (object == nullptr) {
    return nullptr;
  }
  const auto found = std::ranges::find(*object, key, &Member::key);
  return found == object->end() ? nullptr : &found->value;
}

Value *Value::find(std::string_view key) { return const_cast<Value *>(std::as_const(*this).find(key)); }

// Through text, since the reader and writer only work on yyjson documents.
std::optional<Value> toValue(detail::FunctionRef<void(Writer)> write, std::string_view source) {
  detail::OutputDocument output(source);
  write(output.root());
  const std::optional<std::string> text = output.finish();
  if (!text) {
    return std::nullopt;
  }
  detail::InputDocument input(source);
  Value value;
  if (!input.parse(*text) || !json::read(input.root(), value)) {
    return std::nullopt;
  }
  return value;
}

bool readValue(const Value &value, detail::FunctionRef<bool(Reader)> read, std::string_view source) {
  const std::optional<std::string> text = toString(value);
  if (!text) {
    return false;
  }
  detail::InputDocument input(source);
  return input.parse(*text) && read(input.root());
}

// Values nest, and forEachMember and forEachElement call back, so this
// recurses. The depth is the document's, which yyjson has already parsed.
// NOLINTNEXTLINE(misc-no-recursion)
void Serializer<Value>::write(Writer out, const Value &value) {
  std::visit(
      [&](const auto &data) {
        using Data = std::remove_cvref_t<decltype(data)>;
        if constexpr (std::same_as<Data, std::monostate>) {
          out.null();
        } else if constexpr (std::same_as<Data, bool>) {
          out.boolean(data);
        } else if constexpr (std::same_as<Data, int64_t>) {
          out.integer(data);
        } else if constexpr (std::same_as<Data, double>) {
          out.number(data);
        } else if constexpr (std::same_as<Data, std::string>) {
          out.string(data);
        } else if constexpr (std::same_as<Data, Value::Array>) {
          const Writer elements = out.array();
          for (const Value &element : data) {
            write(elements, element);
          }
        } else {
          const Writer members = out.object();
          for (const Value::Member &member : data) {
            write(members.member(member.key), member.value);
          }
        }
      },
      value.data);
}

// NOLINTNEXTLINE(misc-no-recursion): see write.
bool Serializer<Value>::read(Reader in, Value &value) {
  switch (in.type()) {
  case Type::Null:
    value.data = std::monostate{};
    return true;
  case Type::Bool: {
    bool data = false;
    const bool ok = in.readBool(data);
    value.data = data;
    return ok;
  }
  case Type::Integer: {
    int64_t data = 0;
    const bool ok = in.readInt(data, std::numeric_limits<int64_t>::min(), std::numeric_limits<int64_t>::max());
    value.data = data;
    return ok;
  }
  case Type::Number: {
    double data = 0.0;
    const bool ok = in.readNumber(data);
    value.data = data;
    return ok;
  }
  case Type::String: {
    std::string data;
    const bool ok = in.readString(data);
    value.data = std::move(data);
    return ok;
  }
  case Type::Array: {
    Value::Array elements(in.arraySize().value_or(0));
    const bool ok = in.forEachElement([&](size_t index, Reader element) { return read(element, elements[index]); });
    value.data = std::move(elements);
    return ok;
  }
  case Type::Object: {
    Value::Object members;
    const bool ok = in.forEachMember("an object", [&](std::string_view key, Reader member) {
      Value::Member &added = members.emplace_back();
      added.key = key;
      return read(member, added.value);
    });
    value.data = std::move(members);
    return ok;
  }
  }
  return false;
}

} // namespace strafe::json
