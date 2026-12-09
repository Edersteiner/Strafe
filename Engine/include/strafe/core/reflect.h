#pragma once

#include "strafe/core/utils.h"

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>

namespace strafe::reflect {

// Specialized by the generated .gen.h headers for every [[reflect]] type. It
// has no definition, so an unreflected type simply doesn't satisfy Reflected.
template <typename T> struct TypeInfo;

template <typename T>
concept Reflected = requires { TypeInfo<T>::name; };

template <typename T>
concept ReflectedRecord = Reflected<T> && requires { TypeInfo<T>::fields; };

template <typename T>
concept ReflectedEnum = Reflected<T> && std::is_enum_v<T> && requires { TypeInfo<T>::enumerators; };

// A [[file]] record, saved on its own with TypeInfo<T>::file_extension.
template <typename T>
concept FileType = ReflectedRecord<T> && requires { TypeInfo<T>::file_extension; };

// Specialized with the resource kind's name, like "mesh", for a type that
// refers to a loaded resource and is saved as its path. Handle has one in
// strafe/resources.h.
template <typename T> struct HandleTraits;

template <typename T>
concept ResourceHandle = requires { HandleTraits<T>::resource; };

template <typename Class, typename Member> struct Field {
  using ClassType = Class;
  using MemberType = Member;

  std::string_view name;
  Member Class::*pointer;
  // The comment above the field in its header, as one line.
  std::string_view help;
  // From [[part_of("model")]]: the handle field whose resource this string
  // names a part of. Empty for other fields.
  std::string_view part_of;
  // From [[state]]: the game changes it while it runs. Saves keep it, and
  // tools don't offer it for editing.
  bool state = false;

  constexpr Member &get(Class &object) const { return object.*pointer; }
  constexpr const Member &get(const Class &object) const { return object.*pointer; }
};

template <typename Class, typename Member>
constexpr Field<Class, Member> field(
    std::string_view name, Member Class::*pointer, std::string_view help = {}, std::string_view part_of = {},
    bool state = false) {
  return {.name = name, .pointer = pointer, .help = help, .part_of = part_of, .state = state};
}

template <typename Enum> struct Enumerator {
  std::string_view name;
  Enum value;
  // The comment above the enumerator in its header, as one line.
  std::string_view help;
};

template <Reflected T> constexpr std::string_view typeName() { return TypeInfo<T>::name; }

template <ReflectedRecord T> constexpr std::size_t fieldCount() {
  return std::tuple_size_v<std::remove_const_t<decltype(TypeInfo<T>::fields)>>;
}

template <ReflectedRecord T> constexpr auto fieldNames() {
  return std::apply(
      [](const auto &...fields) { return std::array<std::string_view, sizeof...(fields)>{fields.name...}; },
      TypeInfo<T>::fields);
}

// Calls visitor once per field in declaration order, with a Field<T, Member>.
template <ReflectedRecord T, typename Visitor> constexpr void forEachField(Visitor &&visitor) {
  std::apply([&](const auto &...fields) { (visitor(fields), ...); }, TypeInfo<T>::fields);
}

template <ReflectedEnum Enum> constexpr std::optional<std::string_view> enumName(Enum value) {
  for (const Enumerator<Enum> &enumerator : TypeInfo<Enum>::enumerators) {
    if (enumerator.value == value) {
      return enumerator.name;
    }
  }
  return std::nullopt;
}

// The enumerator's name, or "?" for a value without one. Owned, so it can be
// passed on as a C string.
template <ReflectedEnum Enum> std::string enumLabel(Enum value) { return std::string(enumName(value).value_or("?")); }

// Lowercase, as attributes and file formats spell it, like "render".
template <ReflectedEnum Enum> std::string lowerEnumLabel(Enum value) { return utils::toLower(enumLabel(value)); }

template <ReflectedEnum Enum> constexpr auto enumNames() {
  std::array<std::string_view, TypeInfo<Enum>::enumerators.size()> names{};
  for (std::size_t i = 0; i < names.size(); ++i) {
    names[i] = TypeInfo<Enum>::enumerators[i].name;
  }
  return names;
}

template <ReflectedEnum Enum> constexpr std::optional<Enum> enumFromName(std::string_view name) {
  for (const Enumerator<Enum> &enumerator : TypeInfo<Enum>::enumerators) {
    if (enumerator.name == name) {
      return enumerator.value;
    }
  }
  return std::nullopt;
}

} // namespace strafe::reflect
