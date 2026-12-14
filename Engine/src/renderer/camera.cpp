#include "strafe/renderer/camera.h"

#include "core/glm_interop.h"
#include "strafe/core/types/quat.h"

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <optional>
#include <type_traits>
#include <variant>

namespace strafe::renderer {

Mat4 perspective(float fov_y, float aspect, float near_plane, float far_plane) {
  glm::mat4 projection = glm::perspectiveRH_ZO(fov_y, aspect, far_plane, near_plane);
  projection[1][1] *= -1.0f;
  return fromGlm(projection);
}

Mat4 orthographic(float height, float aspect, float near_plane, float far_plane) {
  const float half_height = height / 2.0f;
  const float half_width = half_height * aspect;
  glm::mat4 projection = glm::orthoRH_ZO(-half_width, half_width, -half_height, half_height, far_plane, near_plane);
  projection[1][1] *= -1.0f;
  return fromGlm(projection);
}

void Camera::lookAt(Vec3 target, Vec3 up) { transform.rotation = lookRotation(target - transform.position, up); }

Mat4 viewMatrix(const Camera &camera) {
  return rotation(inverse(camera.transform.rotation)) * translation(-camera.transform.position);
}

Mat4 projectionMatrix(const Projection &projection, float aspect) {
  return std::visit(
      [aspect](const auto &p) {
        using T = std::decay_t<decltype(p)>;
        if constexpr (std::is_same_v<T, Perspective>) {
          return perspective(p.fov_y, aspect, p.near_plane, p.far_plane);
        } else {
          static_assert(std::is_same_v<T, Orthographic>);
          return orthographic(p.height, aspect, p.near_plane, p.far_plane);
        }
      },
      projection);
}

Ray pixelRay(const Camera &camera, Vec2 view_size, Vec2 pixel) {
  const float aspect = view_size.y > 0.0f ? view_size.x / view_size.y : 1.0f;
  // -1 to 1 across the view, with +y up.
  const float x = view_size.x > 0.0f ? ((2.0f * pixel.x) / view_size.x) - 1.0f : 0.0f;
  const float y = view_size.y > 0.0f ? 1.0f - ((2.0f * pixel.y) / view_size.y) : 0.0f;
  const Quat rotation = camera.transform.rotation;
  if (const auto *ortho = std::get_if<Orthographic>(&camera.projection)) {
    const float half_height = ortho->height * 0.5f;
    const Vec3 offset(x * half_height * aspect, y * half_height, 0.0f);
    return {.origin = camera.transform.position + (rotation * offset), .direction = rotation * Vec3(0.0f, 0.0f, -1.0f)};
  }
  const float tan_half = std::tan(std::get<Perspective>(camera.projection).fov_y * 0.5f);
  const Vec3 direction(x * tan_half * aspect, y * tan_half, -1.0f);
  return {.origin = camera.transform.position, .direction = normalize(rotation * direction)};
}

std::optional<Vec2> worldToPixel(const Camera &camera, Vec2 view_size, Vec3 point) {
  const float aspect = view_size.y > 0.0f ? view_size.x / view_size.y : 1.0f;
  const Vec3 local = inverse(camera.transform.rotation) * (point - camera.transform.position);
  Vec2 clip;
  if (const auto *ortho = std::get_if<Orthographic>(&camera.projection)) {
    const float half_height = ortho->height * 0.5f;
    clip = {local.x / (half_height * aspect), local.y / half_height};
  } else {
    if (local.z >= 0.0f) {
      return std::nullopt;
    }
    const float tan_half = std::tan(std::get<Perspective>(camera.projection).fov_y * 0.5f);
    clip = {local.x / (-local.z * tan_half * aspect), local.y / (-local.z * tan_half)};
  }
  return Vec2{(clip.x + 1.0f) * 0.5f * view_size.x, (1.0f - clip.y) * 0.5f * view_size.y};
}

} // namespace strafe::renderer
