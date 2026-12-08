#include "strafe/renderer/material.h"

#include "strafe/core/log.h"
#include "strafe/core/utils.h"
#include "strafe/gfx/device.h"

#include <algorithm>
#include <cassert>
#include <cstring>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace strafe::renderer {

namespace {

gfx::MaterialFieldType fieldType(const MaterialParam &value) {
  return std::visit(
      [](const auto &v) {
        using T = std::decay_t<decltype(v)>;
        if constexpr (std::is_same_v<T, float>) {
          return gfx::MaterialFieldType::Float;
        } else if constexpr (std::is_same_v<T, Vec2>) {
          return gfx::MaterialFieldType::Float2;
        } else if constexpr (std::is_same_v<T, Vec3>) {
          return gfx::MaterialFieldType::Float3;
        } else if constexpr (std::is_same_v<T, Vec4>) {
          return gfx::MaterialFieldType::Float4;
        } else if constexpr (std::is_same_v<T, int32_t>) {
          return gfx::MaterialFieldType::Int;
        } else if constexpr (std::is_same_v<T, uint32_t>) {
          return gfx::MaterialFieldType::UInt;
        } else if constexpr (std::is_same_v<T, TextureId>) {
          return gfx::MaterialFieldType::Texture;
        } else {
          static_assert(std::is_same_v<T, gfx::Sampler>);
          return gfx::MaterialFieldType::Sampler;
        }
      },
      value);
}

uint32_t alignUp(uint32_t value, uint32_t alignment) { return (value + alignment - 1) / alignment * alignment; }

} // namespace

void MaterialTable::initialize(
    gfx::Device &device, gfx::FrameRing &frame_ring, const gfx::PipelineManager &pipelines,
    TextureSlotFn texture_slot) {
  device_ = &device;
  frame_ring_ = &frame_ring;
  pipelines_ = &pipelines;
  texture_slot_ = std::move(texture_slot);
}

void MaterialTable::shutdown() {
  if (!device_) {
    return;
  }
  for (gfx::Buffer &buffer : buffers_) {
    if (buffer.handle) {
      frame_ring_->deferDestroy([device = device_, buffer] { gfx::destroyBuffer(*device, buffer); });
    }
    buffer = {};
  }
  materials_.clear();
  data_.clear();
  free_slots_.clear();
  free_blocks_.clear();
  destroyed_.clear();
  device_ = nullptr;
}

MaterialId MaterialTable::create(gfx::ShaderId shader) {
  const gfx::MaterialLayout &layout = pipelines_->reflection(shader).material;

  const Material material{.shader = shader, .offset = allocate(layout.size), .size = layout.size};
  packDefaults(material);
  return add(material);
}

void MaterialTable::packDefaults(const Material &material) {
  const gfx::MaterialLayout &layout = pipelines_->reflection(material.shader).material;
  // A reused block holds the last material's bytes, and fields without an
  // initializer start at zero.
  std::memset(data_.data() + material.offset, 0, layout.size);
  for (const gfx::MaterialField &field : layout.fields) {
    if (field.type == gfx::MaterialFieldType::Texture) {
      // Slot 0 isn't necessarily the white texture, so textures are packed
      // explicitly, and a Slang initializer can't name a loaded texture.
      pack(material, field, TextureId{});
    } else if (!field.default_value.empty()) {
      std::memcpy(
          data_.data() + material.offset + field.offset, field.default_value.data(), field.default_value.size());
    }
  }
}

MaterialId MaterialTable::createInstance(MaterialId parent) {
  assert(valid(parent) && "Invalid parent MaterialId");
  const gfx::ShaderId shader = materials_[parent.index].shader;
  const uint32_t size = materials_[parent.index].size;
  const uint32_t offset = allocate(size);
  std::memcpy(data_.data() + offset, data_.data() + materials_[parent.index].offset, size);
  return add({.shader = shader, .offset = offset, .size = size, .parent = parent});
}

void MaterialTable::destroy(MaterialId id) {
  if (!valid(id)) {
    log::error("destroy on an invalid material");
    return;
  }
  if (std::ranges::find(destroyed_, id) == destroyed_.end()) {
    destroyed_.push_back(id);
  }
}

void MaterialTable::releaseDestroyed() {
  for (const MaterialId id : destroyed_) {
    Material &material = materials_[id.index];
    // Its instances take over what they inherited from it, so their blocks
    // and their values stay the same.
    for (Material &child : materials_) {
      if (child.alive && child.parent == id) {
        for (const auto &[name, value] : material.values) {
          child.values.try_emplace(name, value);
        }
        child.parent = material.parent;
      }
    }
    free(material);
    material = Material{.alive = false};
    free_slots_.push_back(id.index);
  }
  destroyed_.clear();
}

MaterialId MaterialTable::add(Material material) {
  dirty_.fill(true);
  if (!free_slots_.empty()) {
    const uint32_t index = free_slots_.back();
    free_slots_.pop_back();
    materials_[index] = std::move(material);
    return MaterialId{.index = index};
  }
  materials_.push_back(std::move(material));
  return MaterialId{.index = static_cast<uint32_t>(materials_.size() - 1)};
}

uint32_t MaterialTable::allocate(uint32_t size) {
  const auto reused = std::ranges::find(free_blocks_, size, &Block::size);
  if (reused != free_blocks_.end()) {
    const uint32_t offset = reused->offset;
    free_blocks_.erase(reused);
    return offset;
  }
  const uint32_t offset = alignUp(static_cast<uint32_t>(data_.size()), kMaterialAlignment);
  data_.resize(offset + size, std::byte{0});
  return offset;
}

void MaterialTable::free(const Material &material) {
  if (material.size > 0) {
    free_blocks_.push_back({.offset = material.offset, .size = material.size});
  }
}

bool MaterialTable::set(MaterialId id, std::string_view name, const MaterialParam &value) {
  if (!valid(id)) {
    log::error("setParam(\"{}\") on an invalid material", name);
    return false;
  }
  Material &material = materials_[id.index];
  const gfx::ShaderReflection &reflection = pipelines_->reflection(material.shader);

  const gfx::MaterialField *field = reflection.material.find(name);
  if (!field) {
    if (reflection.material_type.empty()) {
      log::error("setParam(\"{}\"): shader {} has no [Material]", name, reflection.name);
    } else {
      log::error(
          "setParam(\"{}\"): {} in shader {} has no field {}", name, reflection.material_type, reflection.name, name);
    }
    return false;
  }
  if (fieldType(value) != field->type) {
    log::error(
        "setParam(\"{}\"): {}.{} is a {}, but the value is a {}", name, reflection.material_type, name,
        gfx::toString(field->type), gfx::toString(fieldType(value)));
    return false;
  }

  material.values.insert_or_assign(std::string(name), value);
  pack(material, *field, value);
  packChildren(id, *field, value);
  dirty_.fill(true);
  return true;
}

void MaterialTable::textureChanged(TextureId texture) {
  for (Material &material : materials_) {
    if (!material.alive) {
      continue;
    }
    for (const auto &[name, value] : material.values) {
      const TextureId *set = std::get_if<TextureId>(&value);
      if (set && *set == texture) {
        material.dirty = true;
      }
    }
  }
}

void MaterialTable::shaderChanged(gfx::ShaderId shader) {
  std::vector<std::string> lost;
  for (Material &material : materials_) {
    if (material.alive && material.shader.index == shader.index) {
      retarget(material, shader, lost);
    }
  }
  warnLost(shader, lost);
}

bool MaterialTable::replace(MaterialId target, MaterialId source) {
  if (!valid(target) || !valid(source) || target == source) {
    log::error("replace needs two different valid materials");
    return false;
  }
  // A new parent that is an instance of target would make a loop.
  for (MaterialId above = materials_[source.index].parent; above.valid(); above = materials_[above.index].parent) {
    if (above == target) {
      log::error("A material can't become an instance of its own instance");
      destroy(source);
      return false;
    }
  }
  Material &replaced = materials_[target.index];
  Material &fresh = materials_[source.index];
  // The GPU reads each frame's copy of the table, so the old block can be
  // reused right away.
  free(replaced);
  replaced.shader = fresh.shader;
  replaced.offset = fresh.offset;
  replaced.size = fresh.size;
  replaced.parent = fresh.parent;
  replaced.values = std::move(fresh.values);
  // Nothing drew with source, so its slot is free now. Its block is target's.
  fresh = Material{.alive = false};
  free_slots_.push_back(source.index);

  // Instances share their parent's shader, which may have changed.
  std::vector<std::string> lost;
  std::vector<MaterialId> pending{target};
  while (!pending.empty()) {
    const MaterialId current = pending.back();
    pending.pop_back();
    for (uint32_t index = 0; index < materials_.size(); ++index) {
      if (materials_[index].alive && materials_[index].parent == current) {
        retarget(materials_[index], replaced.shader, lost);
        pending.push_back(MaterialId{.index = index});
      }
    }
  }
  warnLost(replaced.shader, lost);
  dirty_.fill(true);
  return true;
}

void MaterialTable::retarget(Material &material, gfx::ShaderId shader, std::vector<std::string> &lost) {
  const gfx::MaterialLayout &layout = pipelines_->reflection(shader).material;
  if (material.size != layout.size) {
    free(material);
    material.offset = allocate(layout.size);
    material.size = layout.size;
  }
  material.shader = shader;
  material.dirty = true;
  for (const auto &[name, value] : material.values) {
    const gfx::MaterialField *field = layout.find(name);
    if ((!field || field->type != fieldType(value)) && std::ranges::find(lost, name) == lost.end()) {
      lost.push_back(name);
    }
  }
}

void MaterialTable::warnLost(gfx::ShaderId shader, const std::vector<std::string> &lost) const {
  if (lost.empty()) {
    return;
  }
  const gfx::ShaderReflection &reflection = pipelines_->reflection(shader);
  log::warn(
      "Shader {}: materials set {}, which {} doesn't have as that type, so it's ignored", reflection.name,
      utils::join(lost), reflection.material_type.empty() ? "it" : reflection.material_type);
}

void MaterialTable::rebuildDirty() {
  // A material rebuilt from a dirty parent is rebuilt with it, so only the
  // top of each dirty family starts a walk.
  std::vector<MaterialId> pending;
  for (uint32_t index = 0; index < materials_.size(); ++index) {
    const Material &material = materials_[index];
    if (!material.alive || !material.dirty) {
      continue;
    }
    bool parent_dirty = false;
    for (MaterialId parent = material.parent; parent.valid(); parent = materials_[parent.index].parent) {
      parent_dirty = parent_dirty || materials_[parent.index].dirty;
    }
    if (!parent_dirty) {
      pending.push_back(MaterialId{.index = index});
    }
  }
  if (pending.empty()) {
    return;
  }
  while (!pending.empty()) {
    const MaterialId current = pending.back();
    pending.pop_back();
    rebuild(materials_[current.index]);
    materials_[current.index].dirty = false;
    for (uint32_t index = 0; index < materials_.size(); ++index) {
      if (materials_[index].alive && materials_[index].parent == current) {
        pending.push_back(MaterialId{.index = index});
      }
    }
  }
  dirty_.fill(true);
}

void MaterialTable::rebuild(const Material &material) {
  const gfx::MaterialLayout &layout = pipelines_->reflection(material.shader).material;
  if (material.parent.valid()) {
    std::memcpy(data_.data() + material.offset, data_.data() + materials_[material.parent.index].offset, material.size);
  } else {
    packDefaults(material);
  }
  for (const auto &[name, value] : material.values) {
    const gfx::MaterialField *field = layout.find(name);
    if (field && field->type == fieldType(value)) {
      pack(material, *field, value);
    }
  }
}

void MaterialTable::packChildren(MaterialId parent, const gfx::MaterialField &field, const MaterialParam &value) {
  std::vector<MaterialId> pending{parent};
  while (!pending.empty()) {
    const MaterialId current = pending.back();
    pending.pop_back();
    for (uint32_t index = 0; index < materials_.size(); ++index) {
      const Material &child = materials_[index];
      if (child.alive && child.parent == current && !child.values.contains(field.name)) {
        pack(child, field, value);
        pending.push_back(MaterialId{.index = index});
      }
    }
  }
}

void MaterialTable::pack(const Material &material, const gfx::MaterialField &field, const MaterialParam &value) {
  std::byte *dst = data_.data() + material.offset + field.offset;
  std::visit(
      [&](const auto &v) {
        using T = std::decay_t<decltype(v)>;
        if constexpr (std::is_same_v<T, TextureId>) {
          const uint32_t slot = texture_slot_(v);
          std::memcpy(dst, &slot, sizeof(slot));
        } else if constexpr (std::is_same_v<T, gfx::Sampler>) {
          const auto index = static_cast<uint32_t>(v);
          std::memcpy(dst, &index, sizeof(index));
        } else {
          std::memcpy(dst, &v, sizeof(v));
        }
      },
      value);
}

gfx::ShaderId MaterialTable::shader(MaterialId id) const {
  assert(valid(id) && "Invalid MaterialId");
  return materials_[id.index].shader;
}

bool MaterialTable::upload(uint32_t frame_slot) {
  assert(frame_slot < kFrames);
  rebuildDirty();
  if (!dirty_[frame_slot] || data_.empty()) {
    return true;
  }

  gfx::Buffer &buffer = buffers_[frame_slot];
  if (buffer.size < data_.size()) {
    // Doubles in size, to avoid reallocating each frame.
    if (buffer.handle) {
      frame_ring_->deferDestroy([device = device_, old = buffer] { gfx::destroyBuffer(*device, old); });
      buffer = {};
    }
    const VkDeviceSize size = std::max<VkDeviceSize>(data_.size() * 2, VkDeviceSize{1024});
    const std::optional<gfx::Buffer> created = gfx::createBuffer(*device_, size, 0);
    if (!created) {
      log::error("Failed to grow the material buffer to {} bytes", size);
      return false;
    }
    buffer = *created;
  }

  // The whole table, which is fine while materials are few and rarely change.
  if (!gfx::writeBuffer(*device_, buffer, data_)) {
    return false;
  }
  dirty_[frame_slot] = false;
  return true;
}

VkDeviceAddress MaterialTable::address(MaterialId id, uint32_t frame_slot) const {
  assert(valid(id) && "Invalid MaterialId");
  const Material &material = materials_[id.index];
  if (material.size == 0) {
    return 0;
  }
  return buffers_[frame_slot].address + material.offset;
}

} // namespace strafe::renderer
