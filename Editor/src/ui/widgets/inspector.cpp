#include "ui/widgets/inspector.h"

#include "core/folders.h"
#include "ui/widgets/file_grid.h"

#include "strafe/core/json.h"
#include "strafe/core/json_value.h"
#include "strafe/core/math.h"
#include "strafe/core/type_registry.h"
#include "strafe/game_data.h"
#include "strafe/resources.h"
#include "strafe/resources/handle.h"
#include "strafe/resources/model.h"
#include "strafe/resources/resource_manager.h"
#include "strafe/ui/icons.h"
#include "strafe/ui/theme.h"
#include "strafe/ui/widgets/buttons.h"
#include "strafe/ui/widgets/text.h"
#include "strafe/ui/widgets/tree.h"

#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_stdlib.h>

#include <algorithm>
#include <array>
#include <cfloat>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <variant>
#include <vector>

namespace strafe::editor {

namespace {

using json::Value;
using reflect::TypeKind;

constexpr ImGuiSliderFlags kDragFlags = ImGuiSliderFlags_None;
constexpr const char *kFloatFormat = "%g";
constexpr float kFloatSpeed = 0.01f;

// A record being shown, with the base it inherits from, so a field inside it
// can find the handle a part_of names.
struct Scope {
  const gamedata::Type *type = nullptr;
  const Value *value = nullptr;
  const Value *base = nullptr;
};

struct Context {
  const gamedata::GameData &game_data;
  // The records being shown, outermost first.
  std::vector<Scope> *scopes = nullptr;
  // See InspectOptions.
  bool show_state = false;
};

// Keeps a record on the context's scopes while its rows are drawn.
class ScopeGuard {
public:
  ScopeGuard(const Context &context, Scope scope) : scopes_(context.scopes) { scopes_->push_back(scope); }
  ~ScopeGuard() { scopes_->pop_back(); }
  ScopeGuard(const ScopeGuard &) = delete;
  ScopeGuard &operator=(const ScopeGuard &) = delete;

private:
  std::vector<Scope> *scopes_;
};

const gamedata::Type *findType(const Context &context, std::string_view name) {
  const auto found = std::ranges::find(context.game_data.types, name, &gamedata::Type::name);
  return found == context.game_data.types.end() ? nullptr : &*found;
}

bool isGroup(const gamedata::Type *type) {
  return type != nullptr &&
      (type->kind == TypeKind::Record || type->kind == TypeKind::Vector || type->kind == TypeKind::Array);
}

double numberOf(const Value &value) {
  if (const auto *number = std::get_if<double>(&value.data)) {
    return *number;
  }
  if (const auto *integer = std::get_if<int64_t>(&value.data)) {
    return static_cast<double>(*integer);
  }
  return 0.0;
}

// The double nearest the float's shortest decimal form, so 0.1f is written as
// 0.1 rather than as every digit of the float.
Value floatValue(float number) {
  std::array<char, 32> text{};
  const std::to_chars_result written = std::to_chars(text.data(), text.data() + text.size(), number);
  double result = 0.0;
  if (std::from_chars(text.data(), written.ptr, result).ec != std::errc{}) {
    result = number;
  }
  return {result};
}

Value floatsValue(std::span<const float> numbers) {
  Value::Array elements;
  for (const float number : numbers) {
    elements.push_back(floatValue(number));
  }
  return {std::move(elements)};
}

// Missing or non-numeric elements read as fallback.
template <size_t N> std::array<float, N> floatsOf(const Value &value, std::array<float, N> fallback = {}) {
  if (const auto *elements = std::get_if<Value::Array>(&value.data)) {
    for (size_t i = 0; i < N && i < elements->size(); ++i) {
      fallback[i] = static_cast<float>(numberOf((*elements)[i]));
    }
  }
  return fallback;
}

void rawJson(const Value &value) {
  ImGui::PushFont(ui::monoFont(), ui::kMonoFontSize);
  ImGui::TextUnformatted(json::toString(value).value_or("?").c_str());
  ImGui::PopFont();
}

// Marks edits made by the last item: every change, and the end of a drag or
// of typing.
InspectResult lastItem(bool changed) { return {.changed = changed, .finished = ImGui::IsItemDeactivatedAfterEdit()}; }

// An edit that ends as it happens, like a click.
InspectResult instant(bool changed) { return {.changed = changed, .finished = changed}; }

// The name side of a row.
struct Label {
  std::string_view text;
  std::string_view help;
  // A field that shows its base, which isn't set in the value.
  bool inherited = false;
  // A field that isn't in its type.
  bool unknown = false;
  // An icon button at the end of the label, like reset or remove.
  const char *button = nullptr;
  std::string_view button_tooltip;
  // Whether maps may change the field, shown as a toggle at the label's start.
  // Unset for no toggle.
  std::optional<bool> exposed;
  // The toggle shows exposed without changing.
  bool exposure_locked = false;
  // Set when the toggle is clicked.
  bool *exposure_clicked = nullptr;
};

// The room recordRows indents its rows by when they have exposure toggles.
float toggleWidth() { return std::max(ui::iconButtonWidth(ui::icon::kEye), ui::iconButtonWidth(ui::icon::kEyeSlash)); }

// The toggle at the start of a field's label for whether maps may change it.
void exposureToggle(const Label &label, bool exposed) {
  std::string_view tooltip = "Maps can't change this. Click to expose it";
  if (label.exposure_locked) {
    tooltip = "Maps can always change this";
  } else if (exposed) {
    tooltip = "Maps can change this. Click to hide it from them";
  }
  ImGui::PushStyleColor(ImGuiCol_Text, ui::color(exposed ? ui::Color::Accent : ui::Color::TextMuted));
  const bool clicked = ui::iconButton("expose", exposed ? ui::icon::kEye : ui::icon::kEyeSlash, tooltip);
  ImGui::PopStyleColor();
  if (clicked && !label.exposure_locked && label.exposure_clicked != nullptr) {
    *label.exposure_clicked = true;
  }
  ImGui::SameLine(0.0f, 0.0f);
}

// Room at the end of every editor for a row's button, kept even on rows
// without one so the editors all end at the same edge.
float buttonRoom() { return ui::iconButtonWidth(ui::icon::kReset) + ImGui::GetStyle().ItemSpacing.x; }

constexpr float kArrowPadding = 2.0f;
constexpr float kLevelIndent = 14.0f;
constexpr float kArrowGap = 3.0f;
constexpr float kNameGap = 6.0f;

// Starts a row with its label and button, and moves to the editor's cell. A
// group is a tree node, open when it returns true, which the caller ends with
// endGroup.
bool beginRow(const Label &label, bool group, bool *button_clicked) {
  ImGui::TableNextRow();
  ImGui::TableSetColumnIndex(0);
  ImGui::AlignTextToFramePadding();
  // In the room before the row, so the label starts where its children's
  // indent does, which tree nodes measure from the row's start.
  if (label.exposed) {
    const float start = ImGui::GetCursorPosX();
    ImGui::SetCursorPosX(start - toggleWidth());
    exposureToggle(label, *label.exposed);
    ImGui::SetCursorPosX(start);
  }
  // A group's line leads to its arrow, and a field's to its name.
  const ImVec2 row = ImGui::GetCursorScreenPos();
  const float height = ImGui::GetFrameHeight();
  const float arrow_x = row.x + kArrowPadding;
  const float name_x = row.x + ImGui::GetFontSize() + (kArrowPadding * 2.0f);
  ui::treeLineToChild(row.y + (height * 0.5f), group ? arrow_x - kArrowGap : name_x - kNameGap);
  // Straight lines like the file tree's, drawn by ui::treeLineToChild, since
  // ImGui's curved ones overlap at this spacing.
  ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_DrawLinesNone;
  flags |= group ? ImGuiTreeNodeFlags_DefaultOpen : ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
  const bool colored = label.inherited || label.unknown;
  if (colored) {
    ImGui::PushStyleColor(ImGuiCol_Text, ui::color(label.unknown ? ui::Color::Error : ui::Color::TextMuted));
  }
  const std::string text(label.text);
  const float room = ImGui::GetContentRegionAvail().x;
  // Tree nodes place their arrow and name by the frame's padding.
  const float padding_y = ImGui::GetStyle().FramePadding.y;
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {kArrowPadding, padding_y});
  const bool open = ImGui::TreeNodeEx("##row", flags, "%s", text.c_str());
  ImGui::PopStyleVar();
  if (colored) {
    ImGui::PopStyleColor();
  }
  if (group && open) {
    // From the middle of the arrow, which ImGui draws at 70% of the font size.
    const float arrow_half = ImGui::GetFontSize() * 0.35f;
    ui::beginTreeLines(arrow_x + arrow_half, row.y + height - padding_y);
  }
  // A clipped name shows in full here.
  const bool clipped = ImGui::CalcTextSize(text.c_str()).x + (name_x - row.x) > room;
  if (clipped || !label.help.empty()) {
    const std::string_view separator = clipped && !label.help.empty() ? "\n" : "";
    ImGui::SetItemTooltip(
        "%s%.*s%.*s", clipped ? text.c_str() : "", static_cast<int>(separator.size()), separator.data(),
        static_cast<int>(label.help.size()), label.help.data());
  }

  ImGui::TableSetColumnIndex(1);
  if (label.button != nullptr) {
    const ImVec2 cell = ImGui::GetCursorPos();
    const float width = ui::iconButtonWidth(label.button);
    ImGui::SetCursorPosX(cell.x + std::max(0.0f, ImGui::GetContentRegionAvail().x - width));
    *button_clicked = ui::iconButton("button", label.button, label.button_tooltip);
    ImGui::SetCursorPos(cell);
  }
  ImGui::SetNextItemWidth(-buttonRoom());
  return group && open;
}

// After the children of a group whose beginRow returned true.
void endGroup() {
  ui::endTreeLines();
  ImGui::TreePop();
}

struct IntegerRange {
  std::string_view name;
  int64_t min;
  int64_t max;
};

template <typename T> constexpr IntegerRange rangeOf(std::string_view name) {
  // Values are int64 in a json::Value, which caps uint64.
  const auto max = static_cast<uint64_t>(std::numeric_limits<T>::max());
  return {
      .name = name,
      .min = static_cast<int64_t>(std::numeric_limits<T>::min()),
      .max = static_cast<int64_t>(std::min<uint64_t>(max, std::numeric_limits<int64_t>::max()))};
}

constexpr std::array kIntegers{
    rangeOf<int8_t>("int8"),   rangeOf<uint8_t>("uint8"),   rangeOf<int16_t>("int16"), rangeOf<uint16_t>("uint16"),
    rangeOf<int32_t>("int32"), rangeOf<uint32_t>("uint32"), rangeOf<int64_t>("int64"), rangeOf<uint64_t>("uint64"),
};

// Pitch, yaw and roll in degrees.
InspectResult editRotation(Value &value) {
  ImGuiStorage &storage = *ImGui::GetStateStorage();
  const ImGuiID editing = ImGui::GetID("##editing");
  const std::array<ImGuiID, 3> angle_ids{ImGui::GetID("##pitch"), ImGui::GetID("##yaw"), ImGui::GetID("##roll")};
  std::array<float, 3> angles{};
  if (storage.GetBool(editing)) {
    for (size_t i = 0; i < angles.size(); ++i) {
      angles[i] = storage.GetFloat(angle_ids[i]);
    }
  } else {
    // Three numbers are already angles in degrees, which is easier to write by hand.
    const auto *elements = std::get_if<Value::Array>(&value.data);
    if (elements != nullptr && elements->size() == 3) {
      angles = floatsOf<3>(value);
    } else {
      const std::array<float, 4> q = floatsOf<4>(value, {0.0f, 0.0f, 0.0f, 1.0f});
      const Vec3 euler = toEuler(Quat(q[0], q[1], q[2], q[3]));
      angles = {degrees(euler.x), degrees(euler.y), degrees(euler.z)};
    }
    // Rounding error that would show as -0.0.
    for (float &angle : angles) {
      if (std::abs(angle) < 1e-3f) {
        angle = 0.0f;
      }
    }
  }
  const bool changed = ImGui::DragFloat3("##rotation", angles.data(), 0.5f, 0.0f, 0.0f, "%.1f°", kDragFlags);
  ImGui::SetItemTooltip("Pitch, yaw and roll, in degrees");
  const InspectResult result = lastItem(changed);
  storage.SetBool(editing, ImGui::IsItemActive());
  for (size_t i = 0; i < angles.size(); ++i) {
    storage.SetFloat(angle_ids[i], angles[i]);
  }
  if (changed) {
    const Quat q = Quat::fromEuler({radians(angles[0]), radians(angles[1]), radians(angles[2])});
    value = floatsValue(std::array{q.x, q.y, q.z, q.w});
  }
  return result;
}

InspectResult editBuiltin(std::string_view name, Value &value) {
  if (name == "bool") {
    bool checked = std::get_if<bool>(&value.data) != nullptr && std::get<bool>(value.data);
    const bool changed = ImGui::Checkbox("##value", &checked);
    if (changed) {
      value = {checked};
    }
    return instant(changed);
  }
  if (const auto range = std::ranges::find(kIntegers, name, &IntegerRange::name); range != kIntegers.end()) {
    auto number = static_cast<int64_t>(numberOf(value));
    const bool changed =
        ImGui::DragScalar("##value", ImGuiDataType_S64, &number, 0.2f, &range->min, &range->max, nullptr, kDragFlags);
    if (changed) {
      value = {std::clamp(number, range->min, range->max)};
    }
    return lastItem(changed);
  }
  if (name == "float") {
    auto number = static_cast<float>(numberOf(value));
    const bool changed = ImGui::DragFloat("##value", &number, kFloatSpeed, 0.0f, 0.0f, kFloatFormat, kDragFlags);
    if (changed) {
      value = floatValue(number);
    }
    return lastItem(changed);
  }
  if (name == "double") {
    double number = numberOf(value);
    const bool changed =
        ImGui::DragScalar("##value", ImGuiDataType_Double, &number, kFloatSpeed, nullptr, nullptr, "%g", kDragFlags);
    if (changed) {
      value = {number};
    }
    return lastItem(changed);
  }
  if (name == "std::string") {
    std::string text = std::get_if<std::string>(&value.data) != nullptr ? std::get<std::string>(value.data) : "";
    const bool changed = ImGui::InputText("##value", &text);
    if (changed) {
      value = {std::move(text)};
    }
    return lastItem(changed);
  }
  const auto vector = [&]<size_t N>(std::array<float, N> numbers) {
    const bool changed = ImGui::DragScalarN(
        "##value", ImGuiDataType_Float, numbers.data(), static_cast<int>(N), kFloatSpeed, nullptr, nullptr,
        kFloatFormat, kDragFlags);
    if (changed) {
      value = floatsValue(numbers);
    }
    return lastItem(changed);
  };
  if (name == "strafe::Vec2") {
    return vector(floatsOf<2>(value));
  }
  if (name == "strafe::Vec3") {
    return vector(floatsOf<3>(value));
  }
  if (name == "strafe::Vec4") {
    return vector(floatsOf<4>(value));
  }
  if (name == "strafe::Quat") {
    return editRotation(value);
  }
  // Mat4 and json::Value have no editor of their own yet.
  rawJson(value);
  return {};
}

// The picker's popup ends its drags outside the item, so an edit ends when
// the item stops being active, rather than at IsItemDeactivatedAfterEdit.
InspectResult editColor(std::string_view type_name, Value &value) {
  constexpr ImGuiColorEditFlags kFlags = ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR;
  bool changed = false;
  if (type_name == "strafe::Vec3") {
    std::array<float, 3> color = floatsOf<3>(value);
    changed = ImGui::ColorEdit3("##value", color.data(), kFlags);
    if (changed) {
      value = floatsValue(color);
    }
  } else if (type_name == "strafe::Vec4") {
    std::array<float, 4> color = floatsOf<4>(value, {0.0f, 0.0f, 0.0f, 1.0f});
    changed = ImGui::ColorEdit4("##value", color.data(), kFlags | ImGuiColorEditFlags_AlphaBar);
    if (changed) {
      value = floatsValue(color);
    }
  } else {
    return editBuiltin(type_name, value);
  }
  ImGuiStorage &storage = *ImGui::GetStateStorage();
  const ImGuiID was_active_id = ImGui::GetID("##was_active");
  const bool active = ImGui::IsItemActive();
  const bool was_active = storage.GetBool(was_active_id);
  storage.SetBool(was_active_id, active);
  return {.changed = changed, .finished = !active && (changed || was_active)};
}

InspectResult editEnum(const gamedata::Type &type, Value &value) {
  const auto *current = std::get_if<std::string>(&value.data);
  const std::string preview = current != nullptr ? *current : "";
  InspectResult result;
  if (ImGui::BeginCombo("##value", preview.c_str())) {
    for (const gamedata::Enumerator &enumerator : type.enumerators) {
      const bool selected = enumerator.name == preview;
      if (ImGui::Selectable(enumerator.name.c_str(), selected)) {
        value = {enumerator.name};
        result = instant(true);
      }
      if (!enumerator.help.empty()) {
        ImGui::SetItemTooltip("%s", enumerator.help.c_str());
      }
      if (selected) {
        ImGui::SetItemDefaultFocus();
      }
    }
    ImGui::EndCombo();
  }
  return result;
}

struct ResourcePaths {
  std::span<const std::string_view> extensions;
  std::span<const std::string_view> builtins;
};

template <typename Resource> ResourcePaths pathsOf() {
  return {resources::Traits<Resource>::kExtensions, resources::Traits<Resource>::kBuiltins};
}

std::optional<ResourcePaths> resourcePaths(std::string_view kind) {
  if (kind == resources::Traits<resources::Model>::kName) {
    return pathsOf<resources::Model>();
  }
  if (kind == resources::Traits<resources::Texture>::kName) {
    return pathsOf<resources::Texture>();
  }
  if (kind == resources::Traits<resources::Material>::kName) {
    return pathsOf<resources::Material>();
  }
  return std::nullopt;
}

// The parts of a resource that a part_of field can name, like a model's meshes.
struct ResourceParts {
  // What one part is called, and more than one, for messages and counts.
  std::string_view noun;
  std::string_view plural;
  std::vector<std::string> names;
};

// Empty for a kind without parts or a path that doesn't load, which is logged.
std::optional<ResourceParts> partsOf(std::string_view kind, const std::string &path) {
  if (kind == resources::Traits<resources::Model>::kName) {
    const resources::Model *model = Resources::get(Resources::load<resources::Model>(path));
    if (model == nullptr) {
      return std::nullopt;
    }
    ResourceParts parts{.noun = "mesh", .plural = "meshes"};
    for (const resources::ModelMesh &mesh : model->meshes) {
      parts.names.push_back(mesh.name);
    }
    return parts;
  }
  return std::nullopt;
}

// The path in a handle's value, which a texture can also keep in a "path".
const std::string *handlePath(const Value &value) {
  const Value *path = std::holds_alternative<Value::Object>(value.data) ? value.find("path") : &value;
  return path != nullptr ? std::get_if<std::string>(&path->data) : nullptr;
}

// What the handle field called name refers to, from the innermost record
// that has such a field, which is where part_of looks.
struct PartSource {
  std::string_view kind;
  std::string path;
};

std::optional<PartSource> partSource(const Context &context, std::string_view name) {
  for (auto scope = context.scopes->rbegin(); scope != context.scopes->rend(); ++scope) {
    const auto field = std::ranges::find(scope->type->fields, name, &gamedata::Field::name);
    if (field == scope->type->fields.end()) {
      continue;
    }
    const gamedata::Type *type = findType(context, field->type);
    if (type == nullptr || type->kind != TypeKind::Handle) {
      return std::nullopt;
    }
    const Value *value = scope->value->find(name);
    if (value == nullptr && scope->base != nullptr) {
      value = scope->base->find(name);
    }
    const std::string *path = value != nullptr ? handlePath(*value) : nullptr;
    if (path == nullptr || path->empty()) {
      return std::nullopt;
    }
    return PartSource{.kind = type->resource, .path = *path};
  }
  return std::nullopt;
}

// A name to choose from the resource's parts. One the resource doesn't have
// shows as an error.
InspectResult editPart(const ResourceParts &parts, const std::string &path, Value &value) {
  const auto *name = std::get_if<std::string>(&value.data);
  const bool empty = name == nullptr || name->empty();
  const bool missing = !empty && std::ranges::find(parts.names, *name) == parts.names.end();
  InspectResult result;
  if (missing) {
    ImGui::PushStyleColor(ImGuiCol_Text, ui::color(ui::Color::Error));
  }
  const bool open = ImGui::BeginCombo("##value", empty ? "None" : name->c_str());
  if (missing) {
    ImGui::PopStyleColor();
    ImGui::SetItemTooltip(
        "%s has no %.*s called %s", path.c_str(), static_cast<int>(parts.noun.size()), parts.noun.data(),
        name->c_str());
  }
  if (open) {
    for (const std::string &part : parts.names) {
      if (ImGui::Selectable(part.c_str(), name != nullptr && *name == part)) {
        value = {part};
        result = instant(true);
      }
    }
    ImGui::EndCombo();
  }
  return result;
}

// A path to choose from the files of its kind. A texture can also be an object
// with a "path", which keeps its other members.
InspectResult editHandle(const gamedata::Type &type, Value &value) {
  Value *path_value = &value;
  if (std::holds_alternative<Value::Object>(value.data)) {
    path_value = value.find("path");
  }
  const auto *path = path_value != nullptr ? std::get_if<std::string>(&path_value->data) : nullptr;
  // A short name fits a narrow column better, and the tooltip has the path.
  const std::string preview = path != nullptr && !path->empty() ? fileLabel(*path) : "None";

  // Found again whenever a picker opens, so new files show up.
  static std::vector<std::string> files;
  static ImGuiTextFilter filter;

  InspectResult result;
  const auto choose = [&](const std::string &chosen) {
    if (chosen.empty()) {
      value = {};
    } else if (path_value != &value && path_value != nullptr) {
      *path_value = {chosen};
    } else {
      value = {chosen};
    }
    result = instant(true);
  };
  const std::optional<ResourcePaths> paths = resourcePaths(type.resource);
  if (paths && showsThumbnails(paths->extensions)) {
    if (std::optional<std::string> chosen = fileGridCombo(
            "##value", preview.c_str(), path != nullptr ? std::string_view(*path) : std::string_view(),
            paths->extensions, paths->builtins)) {
      choose(*chosen);
    }
  } else if (ImGui::BeginCombo("##value", preview.c_str(), ImGuiComboFlags_HeightLarge)) {
    if (ImGui::IsWindowAppearing()) {
      files = paths ? findFiles(paths->extensions) : std::vector<std::string>{};
      filter.Clear();
      ImGui::SetKeyboardFocusHere();
    }
    filter.Draw("##filter", -FLT_MIN);
    if (ImGui::Selectable("None", path == nullptr || path->empty())) {
      choose("");
    }
    const auto option = [&](const std::string &option_path) {
      if (filter.PassFilter(option_path.c_str()) &&
          ImGui::Selectable(option_path.c_str(), path != nullptr && *path == option_path)) {
        choose(option_path);
      }
    };
    if (paths) {
      for (const std::string_view builtin : paths->builtins) {
        option(std::string(builtin));
      }
    }
    if (!files.empty()) {
      ImGui::Separator();
    }
    for (const std::string &file : files) {
      option(file);
    }
    ImGui::EndCombo();
  }
  if (path != nullptr && !path->empty()) {
    ImGui::SetItemTooltip("%s", path->c_str());
  }
  return result;
}

// ---------------------------------------------------------------------------
// Rows

InspectResult valueRows(
    const Context &context, const Label &label, std::string_view type_name, Value &value, const Value *base,
    bool *button_clicked);

// Sets a record's member, keeping members in the order of the type's fields
// so a written file reads like the type.
void setMember(Value &record, const gamedata::Type &type, std::string_view key, Value member) {
  if (Value *existing = record.find(key)) {
    *existing = std::move(member);
    return;
  }
  if (!std::holds_alternative<Value::Object>(record.data)) {
    record.data = Value::Object{};
  }
  const auto order = [&](std::string_view name) {
    return std::ranges::find(type.fields, name, &gamedata::Field::name) - type.fields.begin();
  };
  auto &members = std::get<Value::Object>(record.data);
  const auto position =
      std::ranges::find_if(members, [&](const Value::Member &other) { return order(other.key) > order(key); });
  members.insert(position, {.key = std::string(key), .value = std::move(member)});
}

void eraseMember(Value &record, std::string_view key) {
  if (auto *members = std::get_if<Value::Object>(&record.data)) {
    std::erase_if(*members, [&](const Value::Member &member) { return member.key == key; });
  }
}

bool listed(const std::vector<std::string> *names, std::string_view name) {
  return names == nullptr || std::ranges::find(*names, name) != names->end();
}

// One row per field. With a base, a field value leaves out shows the base's,
// and a record field holds only the fields set inside it, like value does.
// Exposure and exposed_only are InspectOptions', for the top level only. The
// field called hidden gets no row, for a key its row's label already shows,
// and neither do [[state]] fields unless the context shows them.
// NOLINTNEXTLINE(misc-no-recursion): see valueRows.
InspectResult recordRows(
    const Context &context, const gamedata::Type &type, Value &value, const Value *base,
    const Exposure *exposure = nullptr, const std::vector<std::string> *exposed_only = nullptr,
    std::string_view hidden = {}, const std::vector<std::string> *color_fields = nullptr) {
  const ScopeGuard scope(context, {.type = &type, .value = &value, .base = base});
  // Room for each row's exposure toggle, which beginRow draws before the row.
  const float toggle_room = exposure != nullptr ? toggleWidth() : 0.0f;
  ImGui::Indent(toggle_room);
  InspectResult result;
  for (const gamedata::Field &field : type.fields) {
    if (!listed(exposed_only, field.name) || field.name == hidden || (field.state && !context.show_state)) {
      continue;
    }
    ImGui::PushID(field.name.c_str());
    const Value *own = value.find(field.name);
    const Value *inherited = base != nullptr ? base->find(field.name) : nullptr;
    const gamedata::Type *field_type = findType(context, field.type);
    const bool nested = base != nullptr && field_type != nullptr && field_type->kind == TypeKind::Record;

    Value working;
    if (own != nullptr) {
      working = *own;
    } else if (nested) {
      working = {Value::Object{}};
    } else if (inherited != nullptr) {
      working = *inherited;
    } else {
      working = emptyValue(context.game_data, field.type);
    }
    const bool overridden = base != nullptr && own != nullptr;
    bool expose_clicked = false;
    std::optional<bool> exposed;
    if (exposure != nullptr) {
      exposed = exposure->all || std::ranges::find(*exposure->fields, field.name) != exposure->fields->end();
    }
    const Label label{
        .text = field.name,
        .help = field.help,
        .inherited = base != nullptr && own == nullptr,
        .button = overridden ? ui::icon::kReset : nullptr,
        .button_tooltip = "Back to the default",
        .exposed = exposed,
        .exposure_locked = exposure != nullptr && exposure->all,
        .exposure_clicked = &expose_clicked,
    };
    bool reset = false;
    InspectResult edit;
    const std::optional<PartSource> source = field.part_of.empty() ? std::nullopt : partSource(context, field.part_of);
    const std::optional<ResourceParts> parts = source ? partsOf(source->kind, source->path) : std::nullopt;
    if (parts) {
      beginRow(label, false, &reset);
      edit = editPart(*parts, source->path, working);
    } else if (color_fields != nullptr && std::ranges::find(*color_fields, field.name) != color_fields->end()) {
      beginRow(label, false, &reset);
      edit = editColor(field.type, working);
    } else {
      edit = valueRows(context, label, field.type, working, nested ? inherited : nullptr, &reset);
    }
    if (expose_clicked) {
      if (*exposed) {
        std::erase(*exposure->fields, field.name);
      } else {
        exposure->fields->push_back(field.name);
      }
      result |= instant(true);
    }
    if (reset) {
      eraseMember(value, field.name);
      result |= instant(true);
    } else if (edit.changed) {
      const auto *members = std::get_if<Value::Object>(&working.data);
      if (nested && members != nullptr && members->empty()) {
        eraseMember(value, field.name);
      } else {
        setMember(value, type, field.name, std::move(working));
      }
      result |= edit;
    } else {
      result |= edit;
    }
    ImGui::PopID();
  }

  // Members the type doesn't have, such as a field since renamed, which the
  // game fails to read. Or ones left out of exposed_only, which it ignores,
  // or [[state]] ones written by hand. Either way they can only be removed.
  if (const auto *members = std::get_if<Value::Object>(&value.data)) {
    std::optional<std::string> removed;
    for (const Value::Member &member : *members) {
      const auto field = std::ranges::find(type.fields, member.key, &gamedata::Field::name);
      const bool known = field != type.fields.end();
      const bool state = known && field->state && !context.show_state;
      if (known && !state && listed(exposed_only, member.key)) {
        continue;
      }
      ImGui::PushID(member.key.c_str());
      bool remove = false;
      std::string help = "Not a field of " + type.name;
      if (state) {
        help = "Set by the game while it runs. The game starts with this value";
      } else if (known) {
        help = "Not exposed, so the game ignores it";
      }
      const Label label{
          .text = member.key, .help = help, .unknown = !state, .button = ui::icon::kTrash, .button_tooltip = "Remove"};
      beginRow(label, false, &remove);
      rawJson(member.value);
      if (remove) {
        removed = member.key;
      }
      ImGui::PopID();
    }
    if (removed) {
      eraseMember(value, *removed);
      result |= instant(true);
    }
  }
  ImGui::Unindent(toggle_room);
  return result;
}

// A vector of records keyed by a part_of field, whose resource is outside the
// records, like a model's mesh settings. It lists every part of the resource.
struct KeyedParts {
  const gamedata::Type *element = nullptr;
  const gamedata::Field *key = nullptr;
  std::string path;
  ResourceParts parts;
};

std::optional<KeyedParts> keyedParts(const Context &context, const gamedata::Type &type) {
  if (type.kind != TypeKind::Vector) {
    return std::nullopt;
  }
  const gamedata::Type *element = findType(context, type.element);
  if (element == nullptr || element->kind != TypeKind::Record) {
    return std::nullopt;
  }
  const auto key = std::ranges::find_if(element->fields, [](const gamedata::Field &f) { return !f.part_of.empty(); });
  // A handle in the element itself could differ between elements.
  if (key == element->fields.end() ||
      std::ranges::find(element->fields, key->part_of, &gamedata::Field::name) != element->fields.end()) {
    return std::nullopt;
  }
  std::optional<PartSource> source = partSource(context, key->part_of);
  std::optional<ResourceParts> parts = source ? partsOf(source->kind, source->path) : std::nullopt;
  if (!parts) {
    return std::nullopt;
  }
  return KeyedParts{.element = element, .key = &*key, .path = std::move(source->path), .parts = std::move(*parts)};
}

// The element's key, or null when it has none.
const std::string *keyOf(const Value &element, const KeyedParts &keyed) {
  const Value *key = element.find(keyed.key->name);
  return key != nullptr ? std::get_if<std::string>(&key->data) : nullptr;
}

// One row per part. A part without an element shows its type's defaults, and
// editing it adds an element holding the key and what changed. An element left
// with only its key changes nothing, so it's removed. Elements for parts the
// resource doesn't have can only be removed.
// NOLINTNEXTLINE(misc-no-recursion): see valueRows.
InspectResult keyedRows(const Context &context, const KeyedParts &keyed, Value &value) {
  if (!std::holds_alternative<Value::Array>(value.data)) {
    value.data = Value::Array{};
  }
  auto &elements = std::get<Value::Array>(value.data);
  const Value *base = std::holds_alternative<Value::Object>(keyed.element->default_value.data)
      ? &keyed.element->default_value
      : nullptr;
  const auto find = [&](std::string_view part) {
    return std::ranges::find_if(elements, [&](const Value &element) {
      const std::string *key = keyOf(element, keyed);
      return key != nullptr && *key == part;
    });
  };

  InspectResult result;
  for (const std::string &part : keyed.parts.names) {
    ImGui::PushID(part.c_str());
    const auto found = find(part);
    const bool set = found != elements.end();
    Value working = set ? *found : Value{Value::Object{{.key = keyed.key->name, .value = {part}}}};
    bool clear = false;
    const Label label{
        .text = part,
        .inherited = !set,
        .button = set ? ui::icon::kReset : nullptr,
        .button_tooltip = "Back to the default"};
    InspectResult edit;
    if (beginRow(label, true, &clear)) {
      edit = recordRows(context, *keyed.element, working, base, nullptr, nullptr, keyed.key->name);
      endGroup();
    }
    const auto *members = std::get_if<Value::Object>(&working.data);
    const bool only_key = members != nullptr && members->size() == 1 && keyOf(working, keyed) != nullptr;
    if (clear) {
      elements.erase(found);
      result |= instant(true);
    } else if (edit.changed) {
      if (only_key) {
        if (set) {
          elements.erase(found);
        }
      } else if (set) {
        *found = std::move(working);
      } else {
        elements.push_back(std::move(working));
      }
      result |= edit;
    } else {
      result |= edit;
    }
    ImGui::PopID();
  }

  std::optional<size_t> removed;
  for (size_t i = 0; i < elements.size(); ++i) {
    const std::string *key = keyOf(elements[i], keyed);
    if (key != nullptr && std::ranges::find(keyed.parts.names, *key) != keyed.parts.names.end()) {
      continue;
    }
    ImGui::PushID(static_cast<int>(i));
    const std::string text = key != nullptr && !key->empty() ? *key : "[" + std::to_string(i) + "]";
    const std::string help =
        std::format("{} has no {} called this, so these settings do nothing", keyed.path, keyed.parts.noun);
    bool remove = false;
    beginRow(
        {.text = text, .help = help, .unknown = true, .button = ui::icon::kTrash, .button_tooltip = "Remove"}, false,
        &remove);
    rawJson(elements[i]);
    if (remove) {
      removed = i;
    }
    ImGui::PopID();
  }
  if (removed) {
    elements.erase(elements.begin() + static_cast<ptrdiff_t>(*removed));
    result |= instant(true);
  }
  return result;
}

// The rows of a vector's or array's elements. A vector's can be removed.
// NOLINTNEXTLINE(misc-no-recursion): see valueRows.
InspectResult elementRows(const Context &context, const gamedata::Type &type, Value &value) {
  if (std::optional<KeyedParts> keyed = keyedParts(context, type)) {
    return keyedRows(context, *keyed, value);
  }
  if (!std::holds_alternative<Value::Array>(value.data)) {
    value.data = Value::Array{};
  }
  auto &elements = std::get<Value::Array>(value.data);
  const bool fixed = type.kind == TypeKind::Array;
  if (fixed && elements.size() != type.count) {
    elements.resize(type.count, emptyValue(context.game_data, type.element));
  }
  // A record element shows what it leaves out at its type's default.
  const gamedata::Type *element_type = findType(context, type.element);
  const Value *element_base = element_type != nullptr && element_type->kind == TypeKind::Record &&
          std::holds_alternative<Value::Object>(element_type->default_value.data)
      ? &element_type->default_value
      : nullptr;
  InspectResult result;
  std::optional<size_t> removed;
  for (size_t i = 0; i < elements.size(); ++i) {
    ImGui::PushID(static_cast<int>(i));
    // An element with a name, like a mesh's settings, is shown by it.
    const Value *name = elements[i].find("name");
    const auto *named = name != nullptr ? std::get_if<std::string>(&name->data) : nullptr;
    const std::string text = named != nullptr && !named->empty() ? *named : "[" + std::to_string(i) + "]";
    const Label label{.text = text, .button = fixed ? nullptr : ui::icon::kTrash, .button_tooltip = "Remove"};
    bool remove = false;
    result |= valueRows(context, label, type.element, elements[i], element_base, &remove);
    if (remove) {
      removed = i;
    }
    ImGui::PopID();
  }
  if (removed) {
    elements.erase(elements.begin() + static_cast<ptrdiff_t>(*removed));
    result |= instant(true);
  }
  return result;
}

// What goes beside a group's label: a count, and for a vector a button that
// adds an element.
InspectResult groupSummary(const Context &context, const gamedata::Type &type, Value &value) {
  if (type.kind == TypeKind::Record) {
    return {};
  }
  // Every part has a row already, so there's nothing to add.
  if (const std::optional<KeyedParts> keyed = keyedParts(context, type)) {
    const size_t parts = keyed->parts.names.size();
    ui::textMuted(std::format("{} {}", parts, parts == 1 ? keyed->parts.noun : keyed->parts.plural));
    return {};
  }
  const auto *elements = std::get_if<Value::Array>(&value.data);
  const size_t count = elements != nullptr ? elements->size() : 0;
  ui::textMuted(std::to_string(count) + (count == 1 ? " element" : " elements"));
  if (type.kind != TypeKind::Vector) {
    return {};
  }
  ImGui::SameLine();
  if (!ui::iconButton("add", ui::icon::kPlus, "Add an element")) {
    return {};
  }
  if (!std::holds_alternative<Value::Array>(value.data)) {
    value.data = Value::Array{};
  }
  // A record starts empty, showing its type's defaults until a field is set.
  const gamedata::Type *element = findType(context, type.element);
  const bool record = element != nullptr && element->kind == TypeKind::Record;
  std::get<Value::Array>(value.data)
      .push_back(record ? Value{Value::Object{}} : emptyValue(context.game_data, type.element));
  return instant(true);
}

// NOLINTNEXTLINE(misc-no-recursion): see valueRows.
InspectResult groupContents(const Context &context, const gamedata::Type &type, Value &value, const Value *base) {
  return type.kind == TypeKind::Record ? recordRows(context, type, value, base) : elementRows(context, type, value);
}

InspectResult editLeaf(const gamedata::Type *type, std::string_view type_name, Value &value) {
  if (type == nullptr) {
    rawJson(value);
    return {};
  }
  switch (type->kind) {
  case TypeKind::Builtin:
    return editBuiltin(type_name, value);
  case TypeKind::Enum:
    return editEnum(*type, value);
  case TypeKind::Handle:
    return editHandle(*type, value);
  case TypeKind::Record:
  case TypeKind::Optional:
  case TypeKind::Vector:
  case TypeKind::Array:
    break;
  }
  rawJson(value);
  return {};
}

// The rows for one value: a single row, or a group row with a row for each
// part. base is only for records, as in recordRows.
// Values nest as deep as their types do, which the game's own code bounds.
// NOLINTNEXTLINE(misc-no-recursion)
InspectResult valueRows(
    const Context &context, const Label &label, std::string_view type_name, Value &value, const Value *base,
    bool *button_clicked) {
  const gamedata::Type *type = findType(context, type_name);
  if (isGroup(type)) {
    const bool open = beginRow(label, true, button_clicked);
    InspectResult result = groupSummary(context, *type, value);
    if (open) {
      result |= groupContents(context, *type, value, base);
      endGroup();
    }
    return result;
  }
  if (type != nullptr && type->kind == TypeKind::Optional) {
    const gamedata::Type *element = findType(context, type->element);
    const bool group = isGroup(element);
    const bool open = beginRow(label, group, button_clicked);
    bool set = !std::holds_alternative<std::monostate>(value.data);
    InspectResult result;
    if (ImGui::Checkbox("##set", &set)) {
      value = set ? emptyValue(context.game_data, type->element) : Value{};
      result = instant(true);
    }
    ImGui::SetItemTooltip("%s", set ? "Set. Untick to leave it empty" : "Empty. Tick to set it");
    if (set && !group) {
      ImGui::SameLine();
      ImGui::SetNextItemWidth(-buttonRoom());
      result |= editLeaf(element, type->element, value);
    }
    if (open) {
      if (set) {
        result |= groupContents(context, *element, value, nullptr);
      }
      endGroup();
    }
    return result;
  }
  beginRow(label, false, button_clicked);
  return editLeaf(type, type_name, value);
}

} // namespace

InspectResult inspect(
    const char *id, const gamedata::GameData &game_data, std::string_view type_name, Value &value,
    const InspectOptions &options) {
  std::vector<Scope> scopes;
  const Context context{.game_data = game_data, .scopes = &scopes, .show_state = options.show_state};
  const gamedata::Type *type = findType(context, type_name);
  const bool record = type != nullptr && type->kind == TypeKind::Record;
  const auto *members = std::get_if<Value::Object>(&value.data);
  if (record && type->fields.empty() && (members == nullptr || members->empty())) {
    ui::textMuted("Nothing to set");
    return {};
  }

  InspectResult result;
  ImGui::PushID(id);
  ImGui::BeginDisabled(options.read_only);
  // Tree nodes indent their children by this when they open and close.
  ImGui::PushStyleVar(ImGuiStyleVar_IndentSpacing, kLevelIndent);
  constexpr ImGuiTableFlags kFlags = ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable;
  // One table id for every inspector in a window so that they share their separator width.
  const ImGuiID table_id = ImHashStr("strafe::ui::inspect", 0, ImGui::GetCurrentWindow()->ID);
  if (ImGui::BeginTableEx("fields", table_id, 2, kFlags)) {
    ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 0.5f);
    ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 0.5f);
    if (record) {
      result = recordRows(
          context, *type, value, options.base, options.exposure, options.exposed_only, {}, options.color_fields);
    } else {
      bool unused = false;
      result = valueRows(context, Label{.text = id}, type_name, value, nullptr, &unused);
    }
    ImGui::EndTable();
  }
  ImGui::PopStyleVar();
  ImGui::EndDisabled();
  ImGui::PopID();
  return result;
}

// Follows the type's own nesting, like valueRows.
// NOLINTNEXTLINE(misc-no-recursion)
Value emptyValue(const gamedata::GameData &game_data, std::string_view type_name) {
  const Context context{.game_data = game_data};
  const gamedata::Type *type = findType(context, type_name);
  if (type == nullptr) {
    return {};
  }
  switch (type->kind) {
  case TypeKind::Builtin:
    if (type_name == "bool") {
      return {false};
    }
    if (std::ranges::find(kIntegers, type_name, &IntegerRange::name) != kIntegers.end()) {
      return {int64_t{0}};
    }
    if (type_name == "float" || type_name == "double") {
      return {0.0};
    }
    if (type_name == "std::string") {
      return {std::string()};
    }
    if (type_name == "strafe::Vec2") {
      return floatsValue(std::array{0.0f, 0.0f});
    }
    if (type_name == "strafe::Vec3") {
      return floatsValue(std::array{0.0f, 0.0f, 0.0f});
    }
    if (type_name == "strafe::Vec4") {
      return floatsValue(std::array{0.0f, 0.0f, 0.0f, 0.0f});
    }
    if (type_name == "strafe::Quat") {
      return floatsValue(std::array{0.0f, 0.0f, 0.0f, 1.0f});
    }
    if (type_name == "strafe::Mat4") {
      Value::Array columns;
      for (size_t column = 0; column < 4; ++column) {
        std::array<float, 4> numbers{};
        numbers[column] = 1.0f;
        columns.push_back(floatsValue(numbers));
      }
      return {std::move(columns)};
    }
    return {};
  case TypeKind::Record: {
    if (std::holds_alternative<Value::Object>(type->default_value.data)) {
      return type->default_value;
    }
    Value::Object members;
    for (const gamedata::Field &field : type->fields) {
      members.push_back({.key = field.name, .value = emptyValue(game_data, field.type)});
    }
    return {std::move(members)};
  }
  case TypeKind::Enum:
    return type->enumerators.empty() ? Value{} : Value{type->enumerators.front().name};
  case TypeKind::Array:
    return {Value::Array(type->count, emptyValue(game_data, type->element))};
  case TypeKind::Vector:
    return {Value::Array{}};
  case TypeKind::Handle:
  case TypeKind::Optional:
    return {};
  }
  return {};
}

} // namespace strafe::editor
