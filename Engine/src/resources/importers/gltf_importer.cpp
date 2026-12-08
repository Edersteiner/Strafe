#include "resources/importers/gltf_importer.h"

#include "resources/importers/image_importer.h"
#include "strafe/core/log.h"
#include "strafe/core/types/vec2.h"
#include "strafe/core/types/vec3.h"
#include "strafe/core/utils.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#define CGLTF_IMPLEMENTATION
#include <cgltf.h>

namespace strafe::resources {

namespace {

using Data = std::unique_ptr<cgltf_data, decltype(&cgltf_free)>;

// glTF models face +Z and the engine's face -Z, so this turns them half way
// round Y. A turn keeps the winding, which a mirror wouldn't.
constexpr Mat4 kGltfToEngine{
    .columns = {
        Vec4(-1.0f, 0.0f, 0.0f, 0.0f), Vec4(0.0f, 1.0f, 0.0f, 0.0f), Vec4(0.0f, 0.0f, -1.0f, 0.0f),
        Vec4(0.0f, 0.0f, 0.0f, 1.0f)}};

std::string_view describe(cgltf_result result) {
  switch (result) {
  case cgltf_result_success:
    return "success";
  case cgltf_result_data_too_short:
    return "the data is too short";
  case cgltf_result_unknown_format:
    return "it isn't glTF";
  case cgltf_result_invalid_json:
    return "the JSON is invalid";
  case cgltf_result_invalid_gltf:
    return "it breaks the glTF spec";
  case cgltf_result_invalid_options:
    return "the options are invalid";
  case cgltf_result_file_not_found:
    return "a file it needs wasn't found";
  case cgltf_result_io_error:
    return "it couldn't be read";
  case cgltf_result_out_of_memory:
    return "there isn't enough memory";
  case cgltf_result_legacy_gltf:
    return "it's glTF 1.0, and only 2.0 is read";
  case cgltf_result_max_enum:
    break;
  }
  return "of an unknown error";
}

Mat4 matrixOf(const std::array<cgltf_float, 16> &values) {
  Mat4 matrix;
  for (int column = 0; column < 4; ++column) {
    const size_t first = static_cast<size_t>(column) * 4;
    matrix[column] = Vec4(values[first], values[first + 1], values[first + 2], values[first + 3]);
  }
  return matrix;
}

// Every float of the accessor, or nothing when it isn't components wide.
std::optional<std::vector<float>> floatsOf(const cgltf_accessor &accessor, size_t components) {
  if (cgltf_num_components(accessor.type) != components) {
    return std::nullopt;
  }
  std::vector<float> floats(accessor.count * components);
  if (cgltf_accessor_unpack_floats(&accessor, floats.data(), floats.size()) != floats.size()) {
    return std::nullopt;
  }
  return floats;
}

// Gives each triangle its own corners with the face's normal, which glTF asks
// for when a primitive has no normals.
void flatten(renderer::MeshData &mesh) {
  std::vector<renderer::Vertex> corners;
  corners.reserve(mesh.indices.size());
  for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
    renderer::Vertex a = mesh.vertices[mesh.indices[i]];
    renderer::Vertex b = mesh.vertices[mesh.indices[i + 1]];
    renderer::Vertex c = mesh.vertices[mesh.indices[i + 2]];
    const Vec3 normal = normalize(cross(b.position - a.position, c.position - a.position));
    a.normal = b.normal = c.normal = normal;
    corners.insert(corners.end(), {a, b, c});
  }
  mesh.vertices = std::move(corners);
  mesh.indices.resize(mesh.vertices.size());
  for (size_t i = 0; i < mesh.indices.size(); ++i) {
    mesh.indices[i] = static_cast<uint32_t>(i);
  }
}

// The primitive's vertices and indices, or nothing after logging why not.
std::optional<renderer::MeshData> meshOf(const cgltf_primitive &primitive, std::string_view where) {
  const cgltf_accessor *positions = nullptr;
  const cgltf_accessor *normals = nullptr;
  const cgltf_accessor *uvs = nullptr;
  for (const cgltf_attribute &attribute : std::span(primitive.attributes, primitive.attributes_count)) {
    if (attribute.type == cgltf_attribute_type_position) {
      positions = attribute.data;
    } else if (attribute.type == cgltf_attribute_type_normal) {
      normals = attribute.data;
    } else if (attribute.type == cgltf_attribute_type_texcoord && attribute.index == 0) {
      uvs = attribute.data;
    }
  }
  if (positions == nullptr) {
    log::error("{}: has no positions", where);
    return std::nullopt;
  }
  const std::optional<std::vector<float>> position_floats = floatsOf(*positions, 3);
  const std::optional<std::vector<float>> normal_floats =
      normals != nullptr ? floatsOf(*normals, 3) : std::optional<std::vector<float>>();
  const std::optional<std::vector<float>> uv_floats =
      uvs != nullptr ? floatsOf(*uvs, 2) : std::optional<std::vector<float>>();
  if (!position_floats || (normals != nullptr && !normal_floats) || (uvs != nullptr && !uv_floats)) {
    log::error("{}: can't read its vertices", where);
    return std::nullopt;
  }

  const size_t count = positions->count;
  renderer::MeshData mesh;
  mesh.vertices.resize(count);
  for (size_t i = 0; i < count; ++i) {
    renderer::Vertex &vertex = mesh.vertices[i];
    vertex.position = Vec3((*position_floats)[i * 3], (*position_floats)[(i * 3) + 1], (*position_floats)[(i * 3) + 2]);
    if (normal_floats && i < normals->count) {
      vertex.normal = Vec3((*normal_floats)[i * 3], (*normal_floats)[(i * 3) + 1], (*normal_floats)[(i * 3) + 2]);
    }
    if (uv_floats && i < uvs->count) {
      vertex.uv = Vec2((*uv_floats)[i * 2], (*uv_floats)[(i * 2) + 1]);
    }
  }

  if (primitive.indices != nullptr) {
    mesh.indices.resize(primitive.indices->count);
    for (size_t i = 0; i < mesh.indices.size(); ++i) {
      const cgltf_size index = cgltf_accessor_read_index(primitive.indices, i);
      if (index >= count) {
        log::error("{}: index {} is past its {} vertices", where, index, count);
        return std::nullopt;
      }
      mesh.indices[i] = static_cast<uint32_t>(index);
    }
  } else {
    mesh.indices.resize(count);
    for (size_t i = 0; i < count; ++i) {
      mesh.indices[i] = static_cast<uint32_t>(i);
    }
  }
  if (mesh.indices.size() % 3 != 0) {
    log::error("{}: has {} indices, which isn't whole triangles", where, mesh.indices.size());
    return std::nullopt;
  }
  if (normals == nullptr) {
    flatten(mesh);
  }
  return mesh;
}

gfx::Sampler samplerOf(const cgltf_sampler *sampler) {
  if (sampler == nullptr) {
    return gfx::Sampler::LinearRepeat;
  }
  const bool nearest = sampler->mag_filter == cgltf_filter_type_nearest;
  const bool clamp =
      sampler->wrap_s == cgltf_wrap_mode_clamp_to_edge && sampler->wrap_t == cgltf_wrap_mode_clamp_to_edge;
  if (nearest) {
    return clamp ? gfx::Sampler::NearestClamp : gfx::Sampler::NearestRepeat;
  }
  return clamp ? gfx::Sampler::LinearClamp : gfx::Sampler::LinearRepeat;
}

std::optional<GltfImage> imageOf(const cgltf_image &image, const std::string &path, size_t index) {
  const std::string name =
      std::format("{}#{}", path, image.name != nullptr ? std::string(image.name) : std::format("image{}", index));
  if (image.buffer_view != nullptr) {
    const auto *bytes = reinterpret_cast<const std::byte *>(cgltf_buffer_view_data(image.buffer_view));
    std::optional<renderer::TextureData> data = importImage(std::span(bytes, image.buffer_view->size), name);
    return data ? std::optional(GltfImage{.data = std::move(data)}) : std::nullopt;
  }
  if (image.uri == nullptr || std::string_view(image.uri).starts_with("data:")) {
    log::error("{}: only images in the file or beside it are read", name);
    return std::nullopt;
  }
  std::string uri = image.uri;
  uri.resize(cgltf_decode_uri(uri.data()));
  const std::filesystem::path beside = std::filesystem::path(path).parent_path() / uri;
  return GltfImage{.path = beside.lexically_normal().generic_string()};
}

GltfMaterial materialOf(const cgltf_data &data, const cgltf_material &material) {
  GltfMaterial result;
  if (!material.has_pbr_metallic_roughness) {
    return result;
  }
  const cgltf_pbr_metallic_roughness &pbr = material.pbr_metallic_roughness;
  result.base_color =
      Vec4(pbr.base_color_factor[0], pbr.base_color_factor[1], pbr.base_color_factor[2], pbr.base_color_factor[3]);
  if (const cgltf_texture *texture = pbr.base_color_texture.texture) {
    if (texture->image != nullptr) {
      result.image = cgltf_image_index(&data, texture->image);
    }
    result.sampler = samplerOf(texture->sampler);
  }
  return result;
}

// The node's name, or its mesh's, made unique among names.
std::string
meshName(const cgltf_node &node, const cgltf_primitive &primitive, size_t index, std::set<std::string> &names) {
  std::string base = node.name != nullptr ? node.name : (node.mesh->name != nullptr ? node.mesh->name : "mesh");
  if (node.mesh->primitives_count > 1) {
    const bool named = primitive.material != nullptr && primitive.material->name != nullptr;
    base += " " + (named ? std::string(primitive.material->name) : std::to_string(index + 1));
  }
  std::string name = base;
  for (int copy = 2; names.contains(name); ++copy) {
    name = std::format("{} {}", base, copy);
  }
  names.insert(name);
  return name;
}

// The nodes of the default scene, or every root node when there is none.
std::vector<const cgltf_node *> rootNodes(const cgltf_data &data) {
  std::vector<const cgltf_node *> roots;
  const cgltf_scene *scene = data.scene != nullptr ? data.scene : (data.scenes_count > 0 ? data.scenes : nullptr);
  if (scene != nullptr) {
    roots.assign(scene->nodes, scene->nodes + scene->nodes_count);
  } else {
    for (const cgltf_node &node : std::span(data.nodes, data.nodes_count)) {
      if (node.parent == nullptr) {
        roots.push_back(&node);
      }
    }
  }
  return roots;
}

} // namespace

std::optional<GltfModel> importGltf(const std::string &path) {
  const std::string file = utils::contentPath(path);
  const cgltf_options options{};
  cgltf_data *parsed = nullptr;
  cgltf_result result = cgltf_parse_file(&options, file.c_str(), &parsed);
  const Data data(parsed, &cgltf_free);
  if (result == cgltf_result_success) {
    result = cgltf_load_buffers(&options, data.get(), file.c_str());
  }
  if (result == cgltf_result_success) {
    result = cgltf_validate(data.get());
  }
  if (result != cgltf_result_success) {
    log::error("{}: can't load the model, since {}", path, describe(result));
    return std::nullopt;
  }

  GltfModel model;
  for (const cgltf_buffer &buffer : std::span(data->buffers, data->buffers_count)) {
    // A .glb's own buffer has no uri, and a data: uri is inside the file.
    if (buffer.uri != nullptr && !std::string_view(buffer.uri).starts_with("data:")) {
      std::string uri = buffer.uri;
      uri.resize(cgltf_decode_uri(uri.data()));
      model.buffer_files.push_back(
          (std::filesystem::path(path).parent_path() / uri).lexically_normal().generic_string());
    }
  }
  for (size_t i = 0; i < data->images_count; ++i) {
    std::optional<GltfImage> image = imageOf(data->images[i], path, i);
    model.images.push_back(image ? std::move(*image) : GltfImage{});
  }
  for (const cgltf_material &material : std::span(data->materials, data->materials_count)) {
    model.materials.push_back(materialOf(*data, material));
  }

  std::set<std::string> names;
  // A stack rather than recursion, since files can nest nodes deeply.
  std::vector<const cgltf_node *> nodes = rootNodes(*data);
  std::ranges::reverse(nodes);
  while (!nodes.empty()) {
    const cgltf_node &node = *nodes.back();
    nodes.pop_back();
    for (size_t child = node.children_count; child > 0; --child) {
      nodes.push_back(node.children[child - 1]);
    }
    if (node.mesh == nullptr) {
      continue;
    }
    std::array<cgltf_float, 16> world{};
    cgltf_node_transform_world(&node, world.data());
    const Mat4 transform = kGltfToEngine * matrixOf(world);
    for (size_t i = 0; i < node.mesh->primitives_count; ++i) {
      const cgltf_primitive &primitive = node.mesh->primitives[i];
      const std::string name = meshName(node, primitive, i, names);
      const std::string where = std::format("{}: mesh '{}'", path, name);
      if (primitive.type != cgltf_primitive_type_triangles) {
        log::warn("{}: only triangles are drawn, so it's left out", where);
        continue;
      }
      std::optional<renderer::MeshData> mesh = meshOf(primitive, where);
      if (!mesh) {
        return std::nullopt;
      }
      model.meshes.push_back({
          .name = name,
          .data = std::move(*mesh),
          .transform = transform,
          .material = primitive.material != nullptr
              ? std::optional(cgltf_material_index(data.get(), primitive.material))
              : std::nullopt,
      });
    }
  }
  if (model.meshes.empty()) {
    log::error("{}: has no meshes to draw", path);
    return std::nullopt;
  }
  return model;
}

} // namespace strafe::resources
