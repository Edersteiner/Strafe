#pragma once

#include "core/glm_interop.h"

#include "strafe/core/types/mat4.h"
#include "strafe/core/types/quat.h"
#include "strafe/core/types/vec2.h"
#include "strafe/core/types/vec3.h"
#include "strafe/core/types/vec4.h"
#include "strafe/renderer/camera.h"

#include <glm/gtc/quaternion.hpp>
#include <im3d.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <variant>

namespace strafe::renderer {

inline Im3d::Vec3 toIm3d(Vec3 v) { return {v.x, v.y, v.z}; }
inline Vec3 fromIm3d(const Im3d::Vec3 &v) { return {v.x, v.y, v.z}; }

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

// Both are column-major.
inline Im3d::Mat3 toIm3d(Quat q) {
  const glm::mat3 rotation = glm::mat3_cast(toGlm(normalize(q)));
  Im3d::Mat3 result;
  static_assert(sizeof(result.m) == sizeof(rotation));
  std::memcpy(result.m, &rotation, sizeof(rotation));
  return result;
}

inline Quat quatFromIm3d(const Im3d::Mat3 &m) {
  glm::mat3 rotation;
  std::memcpy(&rotation, m.m, sizeof(rotation));
  return fromGlm(glm::normalize(glm::quat_cast(rotation)));
}

// Where Im3d sizes shapes and handles from.
inline void setView(Im3d::AppData &app, const Camera &camera, Vec2 size) {
  app.m_viewportSize = {size.x, size.y};
  app.m_viewOrigin = toIm3d(camera.transform.position);
  app.m_viewDirection = toIm3d(camera.transform.rotation * Vec3(0.0f, 0.0f, -1.0f));
  app.m_worldUp = {0.0f, 1.0f, 0.0f};
  if (const auto *perspective = std::get_if<Perspective>(&camera.projection)) {
    app.m_projOrtho = false;
    app.m_projScaleY = std::tan(perspective->fov_y * 0.5f) * 2.0f;
  } else {
    app.m_projOrtho = true;
    app.m_projScaleY = std::get<Orthographic>(camera.projection).height;
  }
}

// Points the cursor ray away from the view, so no handle is under it.
inline void pointCursorAway(Im3d::AppData &app) {
  app.m_cursorRayOrigin = app.m_viewOrigin;
  app.m_cursorRayDirection = {-app.m_viewDirection.x, -app.m_viewDirection.y, -app.m_viewDirection.z};
}

// The layer of gizmos drawn without the depth test.
inline Im3d::Id onTopLayer() {
  static const Im3d::Id kId = Im3d::MakeId("strafe::on_top");
  return kId;
}

} // namespace strafe::renderer
