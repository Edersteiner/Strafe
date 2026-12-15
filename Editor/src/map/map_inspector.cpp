#include "map/map_inspector.h"

#include "core/entity_definitions.h"
#include "core/project.h"
#include "map/map_edit_context.h"
#include "ui/widgets/inspector.h"

#include "strafe/core/json.h"
#include "strafe/core/math.h"
#include "strafe/game_data.h"
#include "strafe/resources.h"
#include "strafe/ui/theme.h"
#include "strafe/ui/widgets/text.h"
#include "strafe/world/brush.h"

#include <imgui.h>
#include <imgui_stdlib.h>

#include <array>
#include <cfloat>
#include <cmath>
#include <filesystem>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace strafe::editor {

namespace {

constexpr std::string_view kMaterialType = "strafe::Handle<material>";
constexpr std::string_view kFaceType = "Brush face";
constexpr std::string_view kBrushType = "Brush";

void inspectMap(MapEditContext &context, MapDocument &document) {
  ui::heading(std::filesystem::path(context.path()).filename().string(), context.path());
  ImGui::Spacing();
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted("Name");
  ImGui::SameLine();
  ImGui::SetNextItemWidth(-FLT_MIN);
  const bool changed = ImGui::InputText("##name", &document.name);
  context.edited(changed, ImGui::IsItemDeactivatedAfterEdit());
}

// What the brush and face inspectors edit, which isn't how faces are stored:
// a face's texture axes show as its rotation.
const gamedata::GameData &faceTypes() {
  static const gamedata::GameData kTypes = [] {
    gamedata::GameData types;
    for (const std::string_view name : {"float", "strafe::Vec2"}) {
      types.types.push_back({.name = std::string(name)});
    }
    types.types.push_back(
        {.name = std::string(kMaterialType),
         .kind = reflect::TypeKind::Handle,
         .resource = std::string(resources::Traits<resources::Material>::kName)});
    const gamedata::Field material{.name = "material", .type = std::string(kMaterialType)};
    types.types.push_back(
        {.name = std::string(kFaceType),
         .kind = reflect::TypeKind::Record,
         .fields = {
             material,
             {.name = "offset", .type = "strafe::Vec2", .help = "In repeats of the texture, across and down."},
             {.name = "scale",
              .type = "strafe::Vec2",
              .help = "Metres of world one repeat of the texture covers, across and down."},
             {.name = "rotation",
              .type = "float",
              .help = "Degrees the texture is turned around the face, from lined up with the world."},
         }});
    types.types.push_back({.name = std::string(kBrushType), .kind = reflect::TypeKind::Record, .fields = {material}});
    return types;
  }();
  return kTypes;
}

template <typename T> std::optional<T> valueAs(const json::Value &value) {
  const std::optional<std::string> text = json::toString(value);
  return text ? json::fromString<T>(*text) : std::nullopt;
}

json::Value materialValue(MaterialHandle material) {
  const std::string_view path = Resources::path(material);
  return path.empty() ? json::Value{} : json::Value{std::string(path)};
}

MaterialHandle materialOf(const json::Value *value) {
  const auto *path = value != nullptr ? std::get_if<std::string>(&value->data) : nullptr;
  return path != nullptr ? Resources::load<resources::Material>(*path) : MaterialHandle{};
}

// Degrees from the world's u axis to the face's, around the face's normal.
float rotationOf(const world::Brush &brush, const world::BrushFace &face) {
  const Vec3 normal = world::faceNormal(brush, face);
  const Vec3 from = world::worldAxes(normal).u;
  const Vec3 world_u = from - (normal * dot(from, normal));
  const Vec3 face_u = face.u - (normal * dot(face.u, normal));
  const float angle = degrees(std::atan2(dot(cross(world_u, face_u), normal), dot(world_u, face_u)));
  // Turning leaves rounding errors, which would show as 89.99999.
  return std::round(angle * 1000.0f) / 1000.0f;
}

void showBrushError(const world::Brush &brush) {
  if (const std::optional<std::string> error = world::brushError(brush)) {
    ImGui::PushStyleColor(ImGuiCol_Text, ui::color(ui::Color::Error));
    ImGui::TextWrapped("This brush %s, so it isn't drawn.", error->c_str());
    ImGui::PopStyleColor();
  }
}

// The texture buttons, each done to every face on its own. True when one was
// pressed.
bool textureActions(MapDocument &document, std::span<const FaceRef> faces) {
  bool pressed = false;
  const auto button = [&](const char *label, const char *tooltip, const auto &apply) {
    if (ImGui::Button(label)) {
      for (const FaceRef ref : faces) {
        world::Brush &brush = document.brushes[ref.brush];
        apply(brush, brush.faces[ref.face]);
      }
      pressed = true;
    }
    ImGui::SetItemTooltip("%s", tooltip);
  };
  const auto align = [](world::TextureAxes (*axes)(Vec3)) {
    return [axes](const world::Brush &brush, world::BrushFace &face) {
      const world::TextureAxes aligned = axes(world::faceNormal(brush, face));
      face.u = aligned.u;
      face.v = aligned.v;
    };
  };
  button(
      "Align to world", "Projects each face's texture along the world axis the face points most along",
      align(world::worldAxes));
  ImGui::SameLine();
  button("Align to face", "Lays each texture flat on its face, so slopes don't stretch it", align(world::faceAxes));
  button("Fit", "Scales each face's texture so one repeat covers the face", world::fitTexture);
  ImGui::SameLine();
  button(
      "Start at corner", "Moves each face's texture so a repeat starts at the face's bottom left corner",
      world::startAtCorner);
  return pressed;
}

// Every face of the brushes.
std::vector<FaceRef> facesOf(const MapDocument &document, std::span<const size_t> brushes) {
  std::vector<FaceRef> faces;
  for (const size_t brush : brushes) {
    for (size_t face = 0; face < document.brushes[brush].faces.size(); ++face) {
      faces.push_back({.brush = brush, .face = face});
    }
  }
  return faces;
}

// One material for every face of the brushes, showing the first face's.
void inspectBrushMaterial(MapEditContext &context, MapDocument &document, const std::vector<size_t> &brushes) {
  const world::Brush &shown = document.brushes[brushes.front()];
  const MaterialHandle first = shown.faces.empty() ? MaterialHandle{} : shown.faces.front().material;
  json::Value value{json::Value::Object{{.key = "material", .value = materialValue(first)}}};
  const InspectResult result = inspect("brush", faceTypes(), kBrushType, value);
  if (result.changed) {
    const MaterialHandle material = materialOf(value.find("material"));
    for (const size_t index : brushes) {
      for (world::BrushFace &face : document.brushes[index].faces) {
        face.material = material;
      }
    }
  }
  context.edited(result.changed, result.finished);
}

void inspectBrush(MapEditContext &context, MapDocument &document, size_t index) {
  const world::Brush &brush = document.brushes[index];
  ui::heading(brushLabel(brush, index));
  ImGui::Spacing();
  inspectBrushMaterial(context, document, {index});
  ImGui::Spacing();
  const std::array brushes{index};
  if (textureActions(document, facesOf(document, brushes))) {
    context.edited(true, true);
  }

  ImGui::Spacing();
  const Vec3 size = world::bounds(brush).size();
  ui::textMuted(std::format("{} faces, {:g} x {:g} x {:g}", brush.faces.size(), size.x, size.y, size.z));
  showBrushError(brush);
  ui::textHelp(
      "The material and the texture buttons apply to every face. Click a face, edge or vertex of the brush in the "
      "viewport to select it, and shift click to add more.");
}

// Several whole items, with one material for the brushes among them.
void inspectItems(MapEditContext &context, MapDocument &document) {
  std::vector<size_t> brushes;
  size_t entities = 0;
  for (const MapItem item : context.selection()) {
    if (item.kind == MapItem::Kind::Brush) {
      brushes.push_back(item.index);
    } else {
      ++entities;
    }
  }
  const auto count = [](size_t number, std::string_view one, std::string_view many) {
    return std::format("{} {}", number, number == 1 ? one : many);
  };
  std::string what = brushes.empty() ? "" : count(brushes.size(), "brush", "brushes");
  if (entities > 0) {
    what += (what.empty() ? "" : " and ") + count(entities, "entity", "entities");
  }
  ui::heading(std::format("{} selected", context.selection().size()), what);
  ImGui::Spacing();
  if (!brushes.empty()) {
    inspectBrushMaterial(context, document, brushes);
    ImGui::Spacing();
    if (textureActions(document, facesOf(document, brushes))) {
      context.edited(true, true);
    }
    ImGui::Spacing();
  }
  ui::textHelp(
      "The handles move, turn and scale them together. Shift click to add more, and shift click one in the "
      "outliner to take it away.");
}

// Shows the first face's values, and writes what changes to every face.
void inspectFaces(MapEditContext &context, MapDocument &document, const std::vector<FaceRef> &faces) {
  const FaceRef shown = faces.front();
  const world::Brush &shown_brush = document.brushes[shown.brush];
  const world::BrushFace &shown_face = shown_brush.faces[shown.face];
  if (faces.size() == 1) {
    ui::heading(std::format("Face {}", shown.face + 1), brushLabel(shown_brush, shown.brush));
  } else {
    ui::heading(std::format("{} faces", faces.size()), "Showing the first one selected");
  }
  ImGui::Spacing();

  const json::Value before{json::Value::Object{
      {.key = "material", .value = materialValue(shown_face.material)},
      {.key = "offset", .value = jsonOf(shown_face.offset)},
      {.key = "scale", .value = jsonOf(shown_face.scale)},
      {.key = "rotation", .value = jsonOf(rotationOf(shown_brush, shown_face))},
  }};
  json::Value value = before;
  InspectResult result = inspect("faces", faceTypes(), kFaceType, value);
  const auto changed = [&](std::string_view key) { return *value.find(key) != *before.find(key); };
  const auto each = [&](const auto &apply) {
    for (const FaceRef ref : faces) {
      world::Brush &brush = document.brushes[ref.brush];
      apply(brush, brush.faces[ref.face]);
    }
  };
  if (result.changed) {
    if (changed("material")) {
      const MaterialHandle material = materialOf(value.find("material"));
      each([&](world::Brush &, world::BrushFace &face) { face.material = material; });
    }
    if (changed("offset")) {
      const std::optional<Vec2> offset = valueAs<Vec2>(*value.find("offset"));
      each([&](world::Brush &, world::BrushFace &face) { face.offset = offset.value_or(face.offset); });
    }
    // A scale of zero would squash the texture into a line.
    const std::optional<Vec2> scale = changed("scale") ? valueAs<Vec2>(*value.find("scale")) : std::nullopt;
    if (scale && scale->x != 0.0f && scale->y != 0.0f) {
      each([&](world::Brush &, world::BrushFace &face) { face.scale = *scale; });
    }
    const std::optional<float> rotation = changed("rotation") ? valueAs<float>(*value.find("rotation")) : std::nullopt;
    if (rotation) {
      // Each face turns by as much as the shown one, which keeps the
      // differences between them.
      const float turn = radians(*rotation - rotationOf(shown_brush, shown_face));
      each([&](world::Brush &brush, world::BrushFace &face) {
        const Quat spin = Quat::fromAxisAngle(world::faceNormal(brush, face), turn);
        face.u = spin * face.u;
        face.v = spin * face.v;
      });
    }
  }

  ImGui::Spacing();
  if (textureActions(document, faces)) {
    result |= {.changed = true, .finished = true};
  }
  context.edited(result.changed, result.finished);

  showBrushError(shown_brush);
}

// "2 faces, 1 edge and 3 vertices".
std::string partsText(const std::vector<BrushPart> &parts) {
  size_t counts[3] = {};
  for (const BrushPart &part : parts) {
    ++counts[static_cast<size_t>(part.kind)];
  }
  constexpr std::string_view kOne[] = {"face", "edge", "vertex"};
  constexpr std::string_view kMany[] = {"faces", "edges", "vertices"};
  std::vector<std::string> named;
  for (size_t kind = 0; kind < 3; ++kind) {
    if (counts[kind] > 0) {
      named.push_back(std::format("{} {}", counts[kind], counts[kind] == 1 ? kOne[kind] : kMany[kind]));
    }
  }
  std::string text;
  for (size_t index = 0; index < named.size(); ++index) {
    text += index == 0 ? "" : (index + 1 == named.size() ? " and " : ", ");
    text += named[index];
  }
  return text;
}

// The faces among the parts in the face inspector, and what else is selected.
void inspectParts(MapEditContext &context, MapDocument &document) {
  const std::vector<BrushPart> &parts = context.selectedParts();
  std::vector<FaceRef> faces;
  for (const BrushPart &part : parts) {
    if (part.kind != BrushPart::Kind::Face) {
      continue;
    }
    if (const std::optional<size_t> face = faceOf(document.brushes[part.brush], part)) {
      faces.push_back({.brush = part.brush, .face = *face});
    }
  }
  if (faces.size() == parts.size()) {
    inspectFaces(context, document, faces);
  } else {
    ui::heading(partsText(parts), faces.empty() ? "" : "Showing the faces' textures");
    ImGui::Spacing();
    if (!faces.empty()) {
      inspectFaces(context, document, faces);
    }
    // Where the handles start, at the center of the vertices.
    Vec3 sum;
    size_t count = 0;
    for (const BrushPart &part : parts) {
      for (const uint32_t vertex : part.vertices) {
        sum += document.brushes[part.brush].vertices[vertex];
        ++count;
      }
    }
    if (faces.empty() && count > 0) {
      const Vec3 center = sum / static_cast<float>(count);
      ui::textMuted(std::format("Around {:g}, {:g}, {:g}", center.x, center.y, center.z));
    }
  }
  ImGui::Spacing();
  ui::textHelp(
      "The handles move, turn and scale the selected parts, and their brushes reshape around them. Shift click "
      "parts on any brush to add them, and Escape selects their brushes.");
}

// A header for each of the definition's components that exposes fields, with
// the definition's values as the base that overrides go over.
void inspectEntity(MapEditContext &context, const Project &project, Placement &placement, size_t index) {
  const MapScene &scene = context.scene();
  ui::heading(scene.name(index), placement.entity);
  ImGui::Spacing();
  const json::Value *definition = context.definition(project, placement.entity);
  const json::Value::Object *components = definition != nullptr ? componentsOf(*definition) : nullptr;
  if (components == nullptr) {
    ui::textMuted("Its definition can't be read, see the editor log");
    return;
  }
  if (scene.transform(index) == nullptr) {
    ui::textHelp("This entity has no transform.");
  }

  // Reported once every component is written, so the undo step holds all of it.
  InspectResult result;
  bool exposes_any = false;
  for (const json::Value::Member &member : *components) {
    const gamedata::Component *known = project.findComponent(member.key);
    const bool all = alwaysExposed(member.key);
    const std::vector<std::string> exposed = all ? std::vector<std::string>{} : exposedFields(*definition, member.key);
    if (known == nullptr || (!all && exposed.empty())) {
      continue;
    }
    exposes_any = true;
    ImGui::PushID(member.key.c_str());
    const std::string label = std::string(shortName(member.key)) + "###header";
    const bool open = ImGui::CollapsingHeader(label.c_str(), ImGuiTreeNodeFlags_DefaultOpen);
    ImGui::SetItemTooltip("%s", member.key.c_str());
    if (open) {
      const json::Value base = overlay(known->default_value, member.value);
      const json::Value *own = placement.overrides.find(member.key);
      json::Value values = own != nullptr ? *own : json::Value{json::Value::Object{}};
      const InspectResult edit = inspect(
          "values", project.game_data, member.key, values, {.base = &base, .exposed_only = all ? nullptr : &exposed});
      if (edit.changed) {
        setOverrides(placement, member.key, std::move(values));
      }
      result |= edit;
      ImGui::Spacing();
    }
    ImGui::PopID();
  }
  if (!exposes_any) {
    ui::textMuted("Its definition exposes nothing for a map to change.");
  }
  context.edited(result.changed, result.finished);
}

} // namespace

void drawMapInspector(MapEditContext &context, const Project &project) {
  MapDocument *document = context.document();
  if (document == nullptr) {
    return;
  }
  const std::vector<MapItem> &selection = context.selection();
  if (!context.selectedParts().empty()) {
    inspectParts(context, *document);
  } else if (selection.empty()) {
    inspectMap(context, *document);
  } else if (selection.size() > 1) {
    inspectItems(context, *document);
  } else if (selection.front().kind == MapItem::Kind::Brush) {
    inspectBrush(context, *document, selection.front().index);
  } else {
    inspectEntity(context, project, document->entities[selection.front().index], selection.front().index);
  }
}

} // namespace strafe::editor
