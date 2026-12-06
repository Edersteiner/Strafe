#include "map/picking.h"

#include "map/map_scene.h"

#include "strafe/core/types/quat.h"
#include "strafe/core/types/vec3.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>

namespace strafe::editor {

namespace {

constexpr float kParallel = 1e-8f;

struct BoxEntry {
  // In lengths of the direction.
  float distance = 0.0f;
  // Of the face entered, along one of the box's axes.
  Vec3 normal;
};

// Where the line from origin along direction enters the box. Empty when it
// misses, or starts inside.
std::optional<BoxEntry> enterBox(Vec3 origin, Vec3 direction, Vec3 min, Vec3 max) {
  const std::array starts{origin.x, origin.y, origin.z};
  const std::array steps{direction.x, direction.y, direction.z};
  const std::array lows{min.x, min.y, min.z};
  const std::array highs{max.x, max.y, max.z};
  float enter = 0.0f;
  float exit = std::numeric_limits<float>::max();
  std::array<float, 3> normal{};
  bool inside = true;
  for (size_t axis = 0; axis < 3; ++axis) {
    inside = inside && starts[axis] > lows[axis] && starts[axis] < highs[axis];
    if (std::abs(steps[axis]) < kParallel) {
      if (starts[axis] < lows[axis] || starts[axis] > highs[axis]) {
        return std::nullopt;
      }
      continue;
    }
    float near = (lows[axis] - starts[axis]) / steps[axis];
    float far = (highs[axis] - starts[axis]) / steps[axis];
    if (near > far) {
      std::swap(near, far);
    }
    if (near > enter) {
      enter = near;
      normal = {};
      normal[axis] = steps[axis] > 0.0f ? -1.0f : 1.0f;
    }
    exit = std::min(exit, far);
    if (enter > exit) {
      return std::nullopt;
    }
  }
  if (inside) {
    return std::nullopt;
  }
  return BoxEntry{.distance = enter, .normal = {normal[0], normal[1], normal[2]}};
}

// The ray is moved into the box's own space without normalizing its
// direction, so a distance along it is the same in both.
std::optional<float> enterBox(const Ray &ray, const OrientedBox &box) {
  const Vec3 scale = box.transform.scale;
  if (scale.x == 0.0f || scale.y == 0.0f || scale.z == 0.0f) {
    return std::nullopt;
  }
  const Quat unrotate = inverse(box.transform.rotation);
  const Vec3 origin = (unrotate * (ray.origin - box.transform.position)) / scale;
  const Vec3 direction = (unrotate * ray.direction) / scale;
  const std::optional<BoxEntry> entry = enterBox(origin, direction, -box.half_size, box.half_size);
  return entry ? std::optional(entry->distance) : std::nullopt;
}

} // namespace

std::optional<MapItem> pick(const MapDocument &document, const MapScene &scene, const Ray &ray) {
  std::optional<MapItem> nearest;
  float nearest_distance = std::numeric_limits<float>::max();
  const auto consider = [&](MapItem item, std::optional<float> distance) {
    if (distance && *distance < nearest_distance) {
      nearest = item;
      nearest_distance = *distance;
    }
  };
  for (size_t index = 0; index < document.brushes.size(); ++index) {
    const world::Brush &brush = document.brushes[index];
    const std::optional<BoxEntry> entry = enterBox(ray.origin, ray.direction, brush.min, brush.max);
    consider({.kind = MapItem::Kind::Brush, .index = index}, entry ? std::optional(entry->distance) : std::nullopt);
  }
  for (size_t index = 0; index < document.entities.size(); ++index) {
    if (const std::optional<OrientedBox> box = scene.bounds(index)) {
      consider({.kind = MapItem::Kind::Entity, .index = index}, enterBox(ray, *box));
    }
  }
  return nearest;
}

std::optional<SurfaceHit> hitSurface(const MapDocument &document, const Ray &ray) {
  std::optional<SurfaceHit> nearest;
  float nearest_distance = std::numeric_limits<float>::max();
  for (const world::Brush &brush : document.brushes) {
    const std::optional<BoxEntry> entry = enterBox(ray.origin, ray.direction, brush.min, brush.max);
    if (entry && entry->distance < nearest_distance) {
      nearest = SurfaceHit{.point = ray.at(entry->distance), .normal = entry->normal};
      nearest_distance = entry->distance;
    }
  }
  // The grid's plane, from whichever side the ray starts on.
  if (std::abs(ray.direction.y) >= kParallel) {
    const float distance = -ray.origin.y / ray.direction.y;
    if (distance > 0.0f && distance < nearest_distance) {
      nearest = SurfaceHit{.point = ray.at(distance), .normal = {0.0f, ray.origin.y >= 0.0f ? 1.0f : -1.0f, 0.0f}};
    }
  }
  return nearest;
}

} // namespace strafe::editor
