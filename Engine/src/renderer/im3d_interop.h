#pragma once

#include "strafe/core/types/mat4.h"
#include "strafe/core/types/vec3.h"
#include "strafe/core/types/vec4.h"

#include <im3d.h>

#include <algorithm>
#include <cstring>

namespace strafe::renderer {

inline Im3d::Vec3 toIm3d(Vec3 v) { return {v.x, v.y, v.z}; }

// Im3d packs each channel into a byte without clamping.
inline Im3d::Color toIm3d(Vec4 color) {
  const auto unit = [](float value) { return std::clamp(value, 0.0f, 1.0f); };
  return {unit(color.x), unit(color.y), unit(color.z), unit(color.w)};
}

// Both are column-major.
inline Im3d::Mat4 toIm3d(const Mat4 &m) {
  Im3d::Mat4 result;
  static_assert(sizeof(result.m) == sizeof(Mat4));
  std::memcpy(result.m, &m, sizeof(Mat4));
  return result;
}

// The layer of gizmos drawn without the depth test.
inline Im3d::Id onTopLayer() {
  static const Im3d::Id kId = Im3d::MakeId("strafe::on_top");
  return kId;
}

} // namespace strafe::renderer
