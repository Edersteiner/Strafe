#pragma once

#include "strafe/core/json_value.h"
#include "strafe/core/math.h"
#include "strafe/core/reflect.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace strafe::reflect {

// Types that aren't [[reflect]] but are common enough as fields that runtime
// code needs to recognize them. Specialized below with each type's name.
template <typename T> struct BuiltinType;

#define STRAFE_BUILTIN_TYPE(Type, Name)                                                                                \
  template <> struct BuiltinType<Type> {                                                                               \
    static constexpr std::string_view name = Name;                                                                     \
  }

STRAFE_BUILTIN_TYPE(bool, "bool");
STRAFE_BUILTIN_TYPE(int8_t, "int8");
STRAFE_BUILTIN_TYPE(uint8_t, "uint8");
STRAFE_BUILTIN_TYPE(int16_t, "int16");
STRAFE_BUILTIN_TYPE(uint16_t, "uint16");
STRAFE_BUILTIN_TYPE(int32_t, "int32");
STRAFE_BUILTIN_TYPE(uint32_t, "uint32");
STRAFE_BUILTIN_TYPE(int64_t, "int64");
STRAFE_BUILTIN_TYPE(uint64_t, "uint64");
STRAFE_BUILTIN_TYPE(float, "float");
STRAFE_BUILTIN_TYPE(double, "double");
STRAFE_BUILTIN_TYPE(std::string, "std::string");
STRAFE_BUILTIN_TYPE(Vec2, "strafe::Vec2");
STRAFE_BUILTIN_TYPE(Vec3, "strafe::Vec3");
STRAFE_BUILTIN_TYPE(Vec4, "strafe::Vec4");
STRAFE_BUILTIN_TYPE(Quat, "strafe::Quat");
STRAFE_BUILTIN_TYPE(Mat4, "strafe::Mat4");
// Any JSON, for values whose shape is only known at runtime.
STRAFE_BUILTIN_TYPE(json::Value, "strafe::json::Value");

#undef STRAFE_BUILTIN_TYPE

template <typename T>
concept Builtin = requires { BuiltinType<T>::name; };

// Whether the engine or the game registered a type, component or system.
enum class [[reflect]] Origin : uint8_t { Engine, Game };

// What a TypeDesc describes, which says which of its members are filled in.
enum class [[reflect]] TypeKind : uint8_t { Builtin, Record, Enum, Handle, Optional, Vector, Array };

namespace detail {

// The standard containers JSON reads and writes, described by their element.
template <typename T> struct Container;
template <typename T> struct Container<std::optional<T>> {
  using Element = T;
  static constexpr TypeKind kKind = TypeKind::Optional;
  static constexpr std::string_view kPrefix = "std::optional<";
};
template <typename T, typename Allocator> struct Container<std::vector<T, Allocator>> {
  using Element = T;
  static constexpr TypeKind kKind = TypeKind::Vector;
  static constexpr std::string_view kPrefix = "std::vector<";
};
template <typename T, size_t N> struct Container<std::array<T, N>> {
  using Element = T;
  static constexpr TypeKind kKind = TypeKind::Array;
  static constexpr std::string_view kPrefix = "std::array<";
  static constexpr size_t kCount = N;
};

template <typename T>
concept StandardContainer = requires { typename Container<T>::Element; };

// FNV-1a, fed the name piece by piece so a container's name never has to be
// built at compile time.
struct NameHasher {
  uint64_t hash = 0xcbf29ce484222325ULL;

  constexpr void operator()(std::string_view text) {
    for (const char c : text) {
      hash ^= static_cast<unsigned char>(c);
      hash *= 0x100000001b3ULL;
    }
  }
};

template <typename Out> constexpr void writeNumber(Out &out, size_t number) {
  std::array<char, 20> digits{};
  size_t start = digits.size();
  do {
    digits[--start] = static_cast<char>('0' + number % 10);
    number /= 10;
  } while (number != 0);
  out(std::string_view(digits.data() + start, digits.size() - start));
}

} // namespace detail

// Reflected and builtin types, handles, and standard containers of those.
template <typename T> inline constexpr bool kDescribed = Reflected<T> || Builtin<T> || ResourceHandle<T>;
template <detail::StandardContainer T>
inline constexpr bool kDescribed<T> = kDescribed<typename detail::Container<T>::Element>;

// Passes the qualified name to out in pieces. A handle is named after its
// resource kind, like "strafe::Handle<mesh>".
template <typename T, typename Out>
  requires kDescribed<T>
constexpr void writeTypeName(Out &out) {
  if constexpr (Reflected<T>) {
    out(TypeInfo<T>::name);
  } else if constexpr (Builtin<T>) {
    out(BuiltinType<T>::name);
  } else if constexpr (ResourceHandle<T>) {
    out("strafe::Handle<");
    out(HandleTraits<T>::resource);
    out(">");
  } else {
    using Container = detail::Container<T>;
    out(Container::kPrefix);
    writeTypeName<typename Container::Element>(out);
    if constexpr (Container::kKind == TypeKind::Array) {
      out(", ");
      detail::writeNumber(out, Container::kCount);
    }
    out(">");
  }
}

template <typename T>
  requires kDescribed<T>
std::string qualifiedTypeName() {
  std::string name;
  const auto append = [&](std::string_view piece) { name += piece; };
  writeTypeName<T>(append);
  return name;
}

// Identifies a type by a hash of its qualified name. It is the same in
// every target and on every platform.
struct TypeId {
  uint64_t value = 0;

  constexpr bool valid() const { return value != 0; }
  constexpr bool operator==(const TypeId &) const = default;
};

constexpr TypeId hashTypeName(std::string_view name) {
  detail::NameHasher hasher;
  hasher(name);
  return {hasher.hash};
}

// Invalid for types that aren't described, see kDescribed.
template <typename T> constexpr TypeId typeId() {
  if constexpr (kDescribed<T>) {
    detail::NameHasher hasher;
    writeTypeName<T>(hasher);
    return {hasher.hash};
  } else {
    return {};
  }
}

struct FieldDesc {
  std::string_view name;
  // Invalid when the field's type isn't described, see kDescribed.
  TypeId type;
  // The comment above the field in its header, as one line.
  std::string_view help;
  // The handle field whose resource this names a part of, see reflect::Field.
  std::string_view part_of;
  // Changed by the game while it runs, see reflect::Field.
  bool state = false;
  // The field inside an object of the owning type.
  void *(*address)(void *object) = nullptr;
};

struct EnumeratorDesc {
  std::string_view name;
  int64_t value = 0;
  std::string_view help;
};

// Everything known about a type at runtime, for code that only has a name or
// an id, such as an inspector or a file loader.
struct TypeDesc {
  std::string_view name;
  TypeId id;
  TypeKind kind = TypeKind::Builtin;
  // A handle or container type belongs to whoever's field used it first.
  Origin origin = Origin::Engine;
  size_t size = 0;
  size_t alignment = 0;
  // The comment above a reflected type in its header, as one line.
  std::string_view help;
  // Empty unless the type is [[file]].
  std::string_view file_extension;
  std::vector<FieldDesc> fields;
  std::vector<EnumeratorDesc> enumerators;
  // What an Optional, Vector or Array holds.
  TypeId element;
  // How many elements an Array has.
  size_t count = 0;
  // The resource kind a Handle refers to, like "model".
  std::string_view resource;
  // Writes a default constructed value, for a record that has one.
  void (*write_default)(json::Writer out) = nullptr;

  const FieldDesc *findField(std::string_view field_name) const;
};

class TypeRegistry {
public:
  TypeRegistry() = default;
  TypeRegistry(const TypeRegistry &) = delete;
  TypeRegistry &operator=(const TypeRegistry &) = delete;

  template <typename T>
    requires Reflected<T> || Builtin<T>
  void add();

  // Adds every BuiltinType above.
  void addBuiltins();
  // Given to every type added after this call.
  void setOrigin(Origin origin) { origin_ = origin; }

  const TypeDesc *find(std::string_view name) const;
  const TypeDesc *find(TypeId id) const;
  template <typename T> const TypeDesc *find() const { return find(typeId<T>()); }

  // In registration order. Elements never move, so pointers into it stay valid.
  const std::deque<TypeDesc> &types() const { return types_; }

  // True once a registration clashed, which the registry has already logged.
  bool failed() const { return failed_; }

private:
  // Lets the name index be searched with a string_view.
  struct NameHash {
    using is_transparent = void; // NOLINT(readability-identifier-naming): the standard library's name.
    size_t operator()(std::string_view name) const { return std::hash<std::string_view>{}(name); }
  };

  template <typename T, size_t Index> static FieldDesc fieldDesc();
  // Adds a handle or container type the first time a field uses it. Reflected
  // and builtin types are left to their own registration.
  template <typename T> void addFieldType();
  void insert(TypeDesc desc);

  std::deque<TypeDesc> types_;
  // The names of handle and container types, which only exist at runtime.
  std::deque<std::string> composite_names_;
  std::unordered_map<std::string, const TypeDesc *, NameHash, std::equal_to<>> by_name_;
  std::unordered_map<uint64_t, const TypeDesc *> by_id_;
  Origin origin_ = Origin::Engine;
  bool failed_ = false;
};

template <typename T, size_t Index> FieldDesc TypeRegistry::fieldDesc() {
  using FieldType = std::remove_cvref_t<decltype(std::get<Index>(TypeInfo<T>::fields))>;
  return {
      .name = std::get<Index>(TypeInfo<T>::fields).name,
      .type = typeId<typename FieldType::MemberType>(),
      .help = std::get<Index>(TypeInfo<T>::fields).help,
      .part_of = std::get<Index>(TypeInfo<T>::fields).part_of,
      .state = std::get<Index>(TypeInfo<T>::fields).state,
      .address = [](void *object) -> void * {
        return &(static_cast<T *>(object)->*std::get<Index>(TypeInfo<T>::fields).pointer);
      }};
}

template <typename T> void TypeRegistry::addFieldType() {
  if constexpr (kDescribed<T> && !Reflected<T> && !Builtin<T>) {
    if (find(typeId<T>()) != nullptr) {
      return;
    }
    TypeDesc desc{.id = typeId<T>(), .size = sizeof(T), .alignment = alignof(T)};
    desc.name = composite_names_.emplace_back(qualifiedTypeName<T>());
    if constexpr (ResourceHandle<T>) {
      desc.kind = TypeKind::Handle;
      desc.resource = HandleTraits<T>::resource;
    } else {
      using Container = detail::Container<T>;
      addFieldType<typename Container::Element>();
      desc.kind = Container::kKind;
      desc.element = typeId<typename Container::Element>();
      if constexpr (Container::kKind == TypeKind::Array) {
        desc.count = Container::kCount;
      }
    }
    insert(std::move(desc));
  }
}

template <typename T>
  requires Reflected<T> || Builtin<T>
void TypeRegistry::add() {
  TypeDesc desc{.id = typeId<T>(), .size = sizeof(T), .alignment = alignof(T)};
  if constexpr (ReflectedRecord<T>) {
    desc.name = TypeInfo<T>::name;
    desc.kind = TypeKind::Record;
    desc.help = TypeInfo<T>::help;
    if constexpr (std::default_initializable<T>) {
      desc.write_default = [](json::Writer out) { json::write(out, T{}); };
    }
    if constexpr (FileType<T>) {
      desc.file_extension = TypeInfo<T>::file_extension;
    }
    [&]<size_t... Indices>(std::index_sequence<Indices...>) {
      (addFieldType<typename std::remove_cvref_t<decltype(std::get<Indices>(TypeInfo<T>::fields))>::MemberType>(), ...);
      (desc.fields.push_back(fieldDesc<T, Indices>()), ...);
    }(std::make_index_sequence<fieldCount<T>()>());
  } else if constexpr (ReflectedEnum<T>) {
    desc.name = TypeInfo<T>::name;
    desc.kind = TypeKind::Enum;
    desc.help = TypeInfo<T>::help;
    for (const Enumerator<T> &enumerator : TypeInfo<T>::enumerators) {
      desc.enumerators.push_back(
          {.name = enumerator.name, .value = static_cast<int64_t>(enumerator.value), .help = enumerator.help});
    }
  } else {
    desc.name = BuiltinType<T>::name;
  }
  insert(std::move(desc));
}

} // namespace strafe::reflect

namespace strafe::generated {

// Defined by the codegen for each target. Application calls the engine's,
// then the app's, at startup. Every app defines registerAppTypes, empty when
// it has nothing reflected.
void registerEngineTypes(reflect::TypeRegistry &registry);
void registerAppTypes(reflect::TypeRegistry &registry);

} // namespace strafe::generated

#include "strafe/core/type_registry.gen.h"
