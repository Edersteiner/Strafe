#include "material_view.h"

#include "core/folders.h"
#include "core/project.h"
#include "editor_app.h"
#include "ui/widgets/document_buttons.h"
#include "ui/widgets/inspector.h"

#include "strafe/components/rendering/mesh_renderer.h"
#include "strafe/core/json.h"
#include "strafe/core/json_value.h"
#include "strafe/core/reflect.h"
#include "strafe/core/types/vec3.h"
#include "strafe/core/file_watcher.h"
#include "strafe/core/utils.h"
#include "strafe/engine.h"
#include "strafe/game_data.h"
#include "strafe/gfx/bindless.h"
#include "strafe/gfx/shader_reflection.h"
#include "strafe/renderer.h"
#include "strafe/resources.h"
#include "strafe/resources/model.h"
#include "strafe/resources/resource_manager.h"
#include "strafe/ui/theme.h"
#include "strafe/ui/widgets/scene_view.h"
#include "strafe/ui/widgets/text.h"

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <array>
#include <cfloat>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace strafe::editor {

namespace {

using json::Value;

constexpr std::string_view kDefaultModel = "builtin:sphere";

struct Primitive {
  const char *label;
  std::string_view path;
};

constexpr std::array<Primitive, 3> kPrimitives{{
    {.label = "Sphere", .path = "builtin:sphere"},
    {.label = "Cube", .path = "builtin:cube"},
    {.label = "Plane", .path = "builtin:plane"},
}};

constexpr std::string_view kDefaultMaterial = resources::Traits<resources::Material>::kBuiltins[0];
constexpr std::string_view kTextureType = "strafe::Handle<texture>";
constexpr float kBarPadding = 6.0f;
constexpr float kModelComboWidth = 220.0f;

const std::string *stringMember(const Value &value, std::string_view key) {
  const Value *member = value.find(key);
  return member != nullptr ? std::get_if<std::string>(&member->data) : nullptr;
}

// Keeps "shader" and "parent" first, where a material file starts.
void setMember(Value &object, std::string_view key, Value member) {
  if (Value *existing = object.find(key)) {
    *existing = std::move(member);
    return;
  }
  auto &members = std::get<Value::Object>(object.data);
  const bool first = key == "shader" || key == "parent";
  members.insert(first ? members.begin() : members.end(), {.key = std::string(key), .value = std::move(member)});
}

void eraseMember(Value &object, std::string_view key) {
  if (auto *members = std::get_if<Value::Object>(&object.data)) {
    std::erase_if(*members, [&](const Value::Member &member) { return member.key == key; });
  }
}

// A material file's JSON. The built-in default is a lit material that sets
// what the shader's defaults already are.
std::optional<Value> readMaterialFile(const std::string &path) {
  if (path == kDefaultMaterial) {
    return Value{Value::Object{{.key = "shader", .value = {std::string("lit")}}}};
  }
  const std::optional<std::string> text = json::detail::readText(utils::contentPath(path));
  return text ? json::fromString<Value>(*text, path) : std::nullopt;
}

// The parents of a material, nearest first, up to the one that names the
// shader they all draw with.
struct Parents {
  // Every parent named, including one that can't be read.
  std::vector<std::string> paths;
  std::vector<std::pair<std::string, Value>> files;
  std::optional<std::string> shader;
  // Why there's no shader.
  std::string error;
};

Parents readParents(const Value &document, std::string_view self) {
  Parents parents;
  std::vector<std::string> seen{std::string(self)};
  const Value *current = &document;
  while (true) {
    if (const std::string *shader = stringMember(*current, "shader")) {
      parents.shader = *shader;
      return parents;
    }
    const std::string *parent = stringMember(*current, "parent");
    if (parent == nullptr || parent->empty()) {
      parents.error = current == &document ? "Choose a shader or a parent"
                                           : std::format("{} has no shader or parent", seen.back());
      return parents;
    }
    if (std::ranges::find(seen, *parent) != seen.end()) {
      parents.error = std::format("The parents loop back to {}", *parent);
      return parents;
    }
    seen.push_back(*parent);
    parents.paths.push_back(*parent);
    std::optional<Value> file = readMaterialFile(*parent);
    if (!file) {
      parents.error = std::format("{} can't be read, see the editor log", *parent);
      return parents;
    }
    parents.files.emplace_back(*parent, std::move(*file));
    current = &parents.files.back().second;
  }
}

// A material can't be the parent of one of its own parents.
bool inheritsFrom(const std::string &path, std::string_view ancestor) {
  const std::optional<Value> file = readMaterialFile(path);
  if (!file) {
    return false;
  }
  const Parents parents = readParents(*file, path);
  return std::ranges::any_of(parents.files, [&](const auto &parent) { return parent.first == ancestor; });
}

std::string_view paramTypeName(gfx::MaterialFieldType type) {
  switch (type) {
  case gfx::MaterialFieldType::Float:
    return "float";
  case gfx::MaterialFieldType::Float2:
    return "strafe::Vec2";
  case gfx::MaterialFieldType::Float3:
    return "strafe::Vec3";
  case gfx::MaterialFieldType::Float4:
    return "strafe::Vec4";
  case gfx::MaterialFieldType::Int:
    return "int32";
  case gfx::MaterialFieldType::UInt:
    return "uint32";
  case gfx::MaterialFieldType::Texture:
    return kTextureType;
  case gfx::MaterialFieldType::Sampler:
    return reflect::typeName<gfx::Sampler>();
  }
  return "float";
}

// The types the inspector needs to edit every kind of parameter.
std::vector<gamedata::Type> paramFieldTypes() {
  std::vector<gamedata::Type> types;
  for (const std::string_view name : {"float", "int32", "uint32", "strafe::Vec2", "strafe::Vec3", "strafe::Vec4"}) {
    types.push_back({.name = std::string(name)});
  }
  gamedata::Type sampler{.name = std::string(reflect::typeName<gfx::Sampler>()), .kind = reflect::TypeKind::Enum};
  for (const reflect::Enumerator<gfx::Sampler> &enumerator : reflect::TypeInfo<gfx::Sampler>::enumerators) {
    sampler.enumerators.push_back(
        {.name = std::string(enumerator.name),
         .value = static_cast<int64_t>(enumerator.value),
         .help = std::string(enumerator.help)});
  }
  types.push_back(std::move(sampler));
  types.push_back(
      {.name = std::string(kTextureType),
       .kind = reflect::TypeKind::Handle,
       .resource = std::string(resources::Traits<resources::Texture>::kName)});
  return types;
}

template <typename T> T readBytes(const std::vector<std::byte> &bytes, size_t index) {
  T value{};
  if ((index + 1) * sizeof(T) <= bytes.size()) {
    std::memcpy(&value, bytes.data() + (index * sizeof(T)), sizeof(T));
  }
  return value;
}

Value floatsValue(const std::vector<std::byte> &bytes, size_t count) {
  Value::Array elements;
  for (size_t i = 0; i < count; ++i) {
    elements.push_back({static_cast<double>(readBytes<float>(bytes, i))});
  }
  return {std::move(elements)};
}

// The shader's initializer for the field, as JSON. A texture without one
// draws with the white texture.
Value defaultParam(const gfx::MaterialField &field) {
  const std::vector<std::byte> &bytes = field.default_value;
  switch (field.type) {
  case gfx::MaterialFieldType::Float:
    return {static_cast<double>(readBytes<float>(bytes, 0))};
  case gfx::MaterialFieldType::Float2:
    return floatsValue(bytes, 2);
  case gfx::MaterialFieldType::Float3:
    return floatsValue(bytes, 3);
  case gfx::MaterialFieldType::Float4:
    return floatsValue(bytes, 4);
  case gfx::MaterialFieldType::Int:
    return {static_cast<int64_t>(readBytes<int32_t>(bytes, 0))};
  case gfx::MaterialFieldType::UInt:
    return {static_cast<int64_t>(readBytes<uint32_t>(bytes, 0))};
  case gfx::MaterialFieldType::Texture:
    return {std::string(resources::Traits<resources::Texture>::kBuiltins[0])};
  case gfx::MaterialFieldType::Sampler:
    return {reflect::enumLabel(static_cast<gfx::Sampler>(readBytes<uint32_t>(bytes, 0)))};
  }
  return {};
}

// Shaders in the shader folders that draw meshes with material parameters,
// by name. A shader whose file names no [Material] isn't compiled to check.
std::vector<std::string> materialShaders() {
  std::vector<std::string> names;
  std::vector<std::string> seen;
  for (const std::string &folder : Renderer::shaderDirectories()) {
    std::error_code error;
    for (std::filesystem::directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) {
      const std::filesystem::path &file = it->path();
      std::string name = file.stem().string();
      if (file.extension() != ".slang" || std::ranges::find(seen, name) != seen.end()) {
        continue;
      }
      // The first folder that has a name is the one loadShader uses.
      seen.push_back(name);
      std::ifstream stream(file);
      const std::string text{std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
      if (text.find("Material(") == std::string::npos) {
        continue;
      }
      const std::optional<gfx::ShaderId> shader = Renderer::loadShader(name);
      if (!shader) {
        continue;
      }
      const gfx::ShaderReflection &reflection = Renderer::shaderReflection(*shader);
      if (!reflection.material_type.empty() && reflection.pass == "forward") {
        names.push_back(std::move(name));
      }
    }
  }
  std::ranges::sort(names);
  return names;
}

std::string fileName(std::string_view path) { return std::filesystem::path(path).filename().string(); }

// A label cell of the source table, with its tooltip.
void sourceLabel(const char *text, const char *help) {
  ImGui::TableNextRow();
  ImGui::TableSetColumnIndex(0);
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(text);
  ImGui::SetItemTooltip("%s", help);
  ImGui::TableSetColumnIndex(1);
  ImGui::SetNextItemWidth(-FLT_MIN);
}

} // namespace

MaterialView::MaterialView(EditorApp &app, const std::string &path)
    : DocumentView(app, path, keyOf(path)), view_id_{ImHashStr(key().c_str())} {
  const std::optional<Project> &project = app_.project();
  const std::string_view model = project ? project->previewModel(path_) : std::string_view{};
  preview_mesh_.model = Resources::load<resources::Model>(model.empty() ? kDefaultModel : model);
  if (!preview_mesh_.model.valid()) {
    preview_mesh_.model = Resources::load<resources::Model>(kDefaultModel);
  }
  load();
}

MaterialView::~MaterialView() {
  unwatchParents();
  if (preview_material_) {
    Renderer::destroyMaterial(*preview_material_);
  }
}

void MaterialView::documentChanged(bool reread) {
  readSource();
  rebuildPreview();
  if (reread) {
    frameCamera();
  }
}

void MaterialView::readSource() {
  unwatchParents();
  layout_ = {};
  shader_ = std::nullopt;
  source_error_.clear();
  param_types_ = {};
  params_type_.clear();
  color_fields_.clear();
  inherited_ = {Value::Object{}};
  if (!document_) {
    source_error_ = "This file can't be read, see the editor log";
    return;
  }
  if (!std::holds_alternative<Value::Object>(document_->data)) {
    source_error_ = "This file isn't a JSON object";
    return;
  }
  const Parents parents = readParents(*document_, path_);
  for (const std::string &parent : parents.paths) {
    if (!parent.starts_with(resources::kBuiltinPrefix)) {
      parent_watches_.push_back(Engine::watchFile(utils::contentPath(parent), [this] { source_changed_ = true; }));
    }
  }
  if (!parents.shader) {
    source_error_ = parents.error;
    return;
  }
  const std::optional<gfx::ShaderId> shader = Renderer::loadShader(*parents.shader);
  if (!shader) {
    source_error_ = std::format("The shader {} doesn't load, see the editor log", *parents.shader);
    return;
  }
  const gfx::ShaderReflection &reflection = Renderer::shaderReflection(*shader);
  if (reflection.material_type.empty()) {
    source_error_ = std::format("The shader {} has no material parameters", *parents.shader);
    return;
  }
  shader_ = shader;
  layout_ = reflection.material;

  gamedata::Type params{.name = reflection.material_type, .kind = reflect::TypeKind::Record};
  for (const gfx::MaterialField &field : reflection.material.fields) {
    params.fields.push_back({.name = field.name, .type = std::string(paramTypeName(field.type))});
    if (field.color) {
      color_fields_.push_back(field.name);
    }
    setMember(inherited_, field.name, defaultParam(field));
  }
  params_type_ = params.name;
  param_types_.types = paramFieldTypes();
  param_types_.types.push_back(std::move(params));

  // The farthest parent first, so nearer ones set over it.
  for (auto parent = parents.files.rbegin(); parent != parents.files.rend(); ++parent) {
    const Value *values = parent->second.find("params");
    const auto *members = values != nullptr ? std::get_if<Value::Object>(&values->data) : nullptr;
    if (members == nullptr) {
      continue;
    }
    for (const Value::Member &member : *members) {
      if (reflection.material.find(member.key) != nullptr) {
        setMember(inherited_, member.key, member.value);
      }
    }
  }
}

void MaterialView::rebuildPreview() {
  preview_stale_ = true;
  if (!document_ || !shader_) {
    return;
  }
  // A parameter the shader doesn't have fails the load, which the panel
  // already shows, so it isn't logged again with every edit.
  const gfx::ShaderReflection &reflection = Renderer::shaderReflection(*shader_);
  if (const Value *params = document_->find("params")) {
    if (const auto *members = std::get_if<Value::Object>(&params->data)) {
      for (const Value::Member &member : *members) {
        if (reflection.material.find(member.key) == nullptr) {
          return;
        }
      }
    }
  }
  const std::optional<std::string> text = json::toString(*document_);
  const std::optional<renderer::MaterialId> fresh = text ? Resources::createMaterial(*text, path_) : std::nullopt;
  if (!fresh) {
    return;
  }
  if (!preview_material_) {
    preview_material_ = fresh;
  } else if (!Renderer::replaceMaterial(*preview_material_, *fresh)) {
    return;
  }
  preview_stale_ = false;
}

void MaterialView::setPreviewModel(std::string_view model) {
  const std::string_view path = model.empty() ? kDefaultModel : model;
  const ModelHandle handle = Resources::load<resources::Model>(path);
  if (!handle.valid()) {
    return;
  }
  preview_mesh_.model = handle;
  if (std::optional<Project> &project = app_.project()) {
    project->setPreviewModel(path_, path == kDefaultModel ? std::string_view{} : path);
  }
  frameCamera();
}

void MaterialView::frameCamera() {
  if (const std::optional<renderer::MeshBounds> bounds = boundsOf(preview_mesh_)) {
    camera_.frame(bounds->center(), length(bounds->size()) * 0.5f);
  }
}

void MaterialView::unwatchParents() {
  for (const WatchId watch : parent_watches_) {
    Engine::unwatchFile(watch);
  }
  parent_watches_.clear();
}

void MaterialView::drawPanels(const ImGuiWindowClass &window_class) {
  // A parent's file or the shader changed. The shader reloads before the frame
  // draws, so its new layout is ready here.
  if (source_changed_ || (shader_ && Renderer::shaderReflection(*shader_).material != layout_)) {
    source_changed_ = false;
    readSource();
    rebuildPreview();
  }
  checkDisk();
  apply(documentShortcuts());
  drawMaterial(window_class);
  drawViewport(window_class);
}

void MaterialView::buildDefaultLayout(ImGuiID dockspace) {
  ImGui::DockBuilderRemoveNode(dockspace);
  ImGui::DockBuilderAddNode(dockspace, ImGuiDockNodeFlags_DockSpace);
  ImGui::DockBuilderSetNodeSize(dockspace, ImGui::GetMainViewport()->WorkSize);
  ImGuiID viewport = dockspace;
  const ImGuiID material = ImGui::DockBuilderSplitNode(viewport, ImGuiDir_Left, 0.3f, nullptr, &viewport);
  ImGui::DockBuilderDockWindow(panelName("Material").c_str(), material);
  ImGui::DockBuilderDockWindow(panelName("Viewport").c_str(), viewport);
  ImGui::DockBuilderFinish(dockspace);
}

void MaterialView::drawMaterial(const ImGuiWindowClass &window_class) {
  if (!beginPanel("Material", window_class)) {
    ImGui::End();
    return;
  }
  drawToolbar();
  ImGui::Spacing();
  if (!document_ || !std::holds_alternative<Value::Object>(document_->data)) {
    ui::textMuted(source_error_);
    ImGui::End();
    return;
  }

  drawSource();
  ImGui::Spacing();
  ImGui::SeparatorText("Parameters");
  if (!shader_) {
    ui::textMuted(source_error_);
  } else {
    const Value *params = document_->find("params");
    Value working = params != nullptr ? *params : Value{Value::Object{}};
    const InspectResult result = inspect(
        "params", param_types_, params_type_, working, {.base = &inherited_, .color_fields = &color_fields_});
    if (result.changed) {
      const auto *members = std::get_if<Value::Object>(&working.data);
      if (members != nullptr && members->empty()) {
        eraseMember(*document_, "params");
      } else {
        setMember(*document_, "params", std::move(working));
      }
    }
    edited(result);
  }
  if (shader_ && preview_stale_) {
    ImGui::Spacing();
    ImGui::PushStyleColor(ImGuiCol_Text, ui::color(ui::Color::Warning));
    ImGui::TextWrapped("The preview shows the last version that loaded. See the editor log for why this one doesn't.");
    ImGui::PopStyleColor();
  }
  ImGui::End();
}

void MaterialView::drawSource() {
  constexpr ImGuiTableFlags kFlags = ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable;
  if (!ImGui::BeginTable("source", 2, kFlags)) {
    return;
  }
  ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 0.5f);
  ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 0.5f);
  sourceLabel("shader", "Draws the material and gives it its parameters. Choosing one drops the parent.");
  drawShaderCombo(stringMember(*document_, "shader"));
  sourceLabel("parent", "The material this one starts from, following its changes. Choosing one drops the shader.");
  drawParentCombo(stringMember(*document_, "parent"));
  ImGui::EndTable();
}

void MaterialView::drawShaderCombo(const std::string *shader) {
  // A parent's shader shows muted, since this file doesn't choose it.
  std::string preview = "None";
  const bool own = shader != nullptr;
  if (own) {
    preview = *shader;
  } else if (shader_) {
    preview = Renderer::shaderReflection(*shader_).name;
  }
  if (!own) {
    ImGui::PushStyleColor(ImGuiCol_Text, ui::color(ui::Color::TextMuted));
  }
  const bool open = ImGui::BeginCombo("##shader", preview.c_str());
  if (!own) {
    ImGui::PopStyleColor();
  }
  if (!open) {
    return;
  }
  if (ImGui::IsWindowAppearing()) {
    shader_names_ = materialShaders();
  }
  if (shader_names_.empty()) {
    ui::textMuted("No shader has material parameters");
  }
  for (const std::string &name : shader_names_) {
    if (ImGui::Selectable(name.c_str(), own && *shader == name)) {
      setMember(*document_, "shader", {name});
      eraseMember(*document_, "parent");
      edited({.changed = true, .finished = true});
      // The members just changed, so shader no longer points into them.
      break;
    }
  }
  ImGui::EndCombo();
}

void MaterialView::drawParentCombo(const std::string *parent) {
  const bool set = parent != nullptr && !parent->empty();
  const std::string preview = set ? fileName(*parent) : "None";
  const bool open = ImGui::BeginCombo("##parent", preview.c_str(), ImGuiComboFlags_HeightLarge);
  if (set) {
    ImGui::SetItemTooltip("%s", parent->c_str());
  }
  if (!open) {
    return;
  }
  if (ImGui::IsWindowAppearing()) {
    picker_files_.assign(
        resources::Traits<resources::Material>::kBuiltins.begin(),
        resources::Traits<resources::Material>::kBuiltins.end());
    for (std::string &file : findFiles(resources::Traits<resources::Material>::kExtensions)) {
      if (file != path_ && !inheritsFrom(file, path_)) {
        picker_files_.push_back(std::move(file));
      }
    }
    picker_filter_.Clear();
    ImGui::SetKeyboardFocusHere();
  }
  picker_filter_.Draw("##filter", -FLT_MIN);
  for (const std::string &file : picker_files_) {
    if (!picker_filter_.PassFilter(file.c_str())) {
      continue;
    }
    if (ImGui::Selectable(file.c_str(), set && *parent == file)) {
      setMember(*document_, "parent", {file});
      eraseMember(*document_, "shader");
      edited({.changed = true, .finished = true});
      break;
    }
  }
  ImGui::EndCombo();
}

void MaterialView::drawViewport(const ImGuiWindowClass &window_class) {
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0.0f, 0.0f});
  const bool visible = beginPanel("Viewport", window_class);
  ImGui::PopStyleVar();
  if (visible) {
    drawPreviewBar();
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    ui::sceneView("view", {.id = view_id_, .camera = camera_.camera()}, ImGui::GetContentRegionAvail());
    camera_.handleInput();
    const resources::Model *model = Resources::get(preview_mesh_.model);
    if (preview_material_ && model != nullptr) {
      for (size_t index = 0; index < model->meshes.size(); ++index) {
        Renderer::draw(
            {.mesh = model->meshes[index].mesh,
             .material = *preview_material_,
             .transform = preview_mesh_.meshTransform(index)});
      }
    }
    if (!preview_material_) {
      ImGui::SetCursorScreenPos({origin.x + 12.0f, origin.y + 10.0f});
      ui::textMuted(shader_ ? "This material doesn't load, see the editor log" : source_error_.c_str());
    }
  }
  ImGui::End();
}

void MaterialView::drawPreviewBar() {
  const std::string_view current = Resources::path(preview_mesh_.model);
  // A fixed height, since the line after the last item adds item spacing.
  const ImVec2 start = ImGui::GetCursorPos();
  ImGui::SetCursorPos({start.x + kBarPadding, start.y + kBarPadding});
  bool primitive = false;
  for (const Primitive &option : kPrimitives) {
    const bool selected = current == option.path;
    primitive = primitive || selected;
    if (selected) {
      ImGui::PushStyleColor(ImGuiCol_Button, ui::color(ui::Color::Accent, 0.6f));
    }
    if (ImGui::Button(option.label)) {
      setPreviewModel(option.path);
    }
    if (selected) {
      ImGui::PopStyleColor();
    }
    ImGui::SameLine();
  }

  const std::string preview = primitive ? "Model..." : fileName(current);
  ImGui::SetNextItemWidth(kModelComboWidth);
  if (!primitive) {
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ui::color(ui::Color::Accent, 0.6f));
  }
  const bool open = ImGui::BeginCombo("##model", preview.c_str(), ImGuiComboFlags_HeightLarge);
  if (!primitive) {
    ImGui::PopStyleColor();
    ImGui::SetItemTooltip("%.*s", static_cast<int>(current.size()), current.data());
  }
  if (open) {
    if (ImGui::IsWindowAppearing()) {
      picker_files_ = findFiles(resources::Traits<resources::Model>::kExtensions);
      picker_filter_.Clear();
      ImGui::SetKeyboardFocusHere();
    }
    picker_filter_.Draw("##filter", -FLT_MIN);
    if (picker_files_.empty()) {
      ui::textMuted("No models in this game");
    }
    for (const std::string &file : picker_files_) {
      if (picker_filter_.PassFilter(file.c_str()) && ImGui::Selectable(file.c_str(), file == current)) {
        setPreviewModel(file);
      }
    }
    ImGui::EndCombo();
  }
  ImGui::SetCursorPos({start.x, start.y + ImGui::GetFrameHeight() + (kBarPadding * 2.0f)});
}

} // namespace strafe::editor
