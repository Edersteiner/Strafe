#include "map/picking.h"

#include "map/map_scene.h"

#include "strafe/core/types/quat.h"
#include "strafe/core/types/vec3.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <variant>
#include <vector>

namespace strafe::editor {

namespace {

constexpr float kParallel = 1e-8f;
// How near the cursor, in pixels, a vertex or edge is picked from at most.
constexpr float kVertexPickPixels = 20.0f;
constexpr float kEdgePickPixels = 16.0f;
// The share of the way from a face's outline to its middle that edges and
// vertices reach into it, and the least they reach however small it shows.
constexpr float kFaceShare = 0.4f;
constexpr float kMinimumReach = 4.0f;
// A cursor near an edge picks the vertex at an end instead when it's within
// this share of the edge's length from it, up to this many pixels.
constexpr float kEdgeEndShare = 0.3f;
constexpr float kVertexAlongEdgePixels = 24.0f;
// How far behind a surface, in metres, a vertex or edge can be and still
// count as on it.
constexpr float kPickDepthSlack = 0.01f;
// How far back an orthographic camera's sight lines start, in metres.
constexpr float kOrthographicReach = 1000.0f;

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

struct SegmentDistance {
  float pixels = 0.0f;
  // From 0 at the segment's start to 1 at its end.
  float along = 0.0f;
};

// From point to the nearest point of the segment from a to b.
SegmentDistance distanceToSegment(Vec2 point, Vec2 a, Vec2 b) {
  const Vec2 span = b - a;
  const float squared = dot(span, span);
  const float along = squared > 0.0f ? std::clamp(dot(point - a, span) / squared, 0.0f, 1.0f) : 0.0f;
  return {.pixels = length(a + (span * along) - point), .along = along};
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
    const std::optional<world::BrushHit> hit = world::intersect(document.brushes[index], ray);
    consider({.kind = MapItem::Kind::Brush, .index = index}, hit ? std::optional(hit->distance) : std::nullopt);
  }
  for (size_t index = 0; index < document.entities.size(); ++index) {
    if (const std::optional<OrientedBox> box = scene.bounds(index)) {
      consider({.kind = MapItem::Kind::Entity, .index = index}, enterBox(ray, *box));
    }
  }
  return nearest;
}

Vec3 mainAxis(Vec3 normal) {
  const Vec3 size{std::abs(normal.x), std::abs(normal.y), std::abs(normal.z)};
  if (size.y >= size.x && size.y >= size.z) {
    return {0.0f, normal.y < 0.0f ? -1.0f : 1.0f, 0.0f};
  }
  if (size.x >= size.z) {
    return {normal.x < 0.0f ? -1.0f : 1.0f, 0.0f, 0.0f};
  }
  return {0.0f, 0.0f, normal.z < 0.0f ? -1.0f : 1.0f};
}

std::optional<BrushPart> pickPart(const MapDocument &document, const ViewportInput &input) {
  const Ray &ray = input.ray;
  std::optional<FaceRef> hit_face;
  float hit_distance = std::numeric_limits<float>::max();
  for (size_t index = 0; index < document.brushes.size(); ++index) {
    const std::optional<world::BrushHit> hit = world::intersect(document.brushes[index], ray);
    if (hit && hit->distance < hit_distance) {
      hit_face = FaceRef{.brush = index, .face = hit->face};
      hit_distance = hit->distance;
    }
  }

  const bool orthographic = std::holds_alternative<renderer::Orthographic>(input.camera.projection);
  const Vec3 forward = input.camera.transform.rotation * Vec3(0.0f, 0.0f, -1.0f);
  // Toward the camera from a point, which a face it's on faces when visible.
  const auto to_camera = [&](Vec3 point) { return orthographic ? -forward : input.camera.transform.position - point; };
  // No brush between the camera and the point, along the ray to it.
  const auto in_sight = [&](Vec3 point) {
    const Ray sight = orthographic ? Ray{.origin = point - (forward * kOrthographicReach), .direction = forward}
                                   : Ray{.origin = input.camera.transform.position,
                                         .direction = normalize(point - input.camera.transform.position)};
    const float reach = length(point - sight.origin) - kPickDepthSlack;
    return std::ranges::none_of(document.brushes, [&](const world::Brush &brush) {
      const std::optional<world::BrushHit> hit = world::intersect(brush, sight);
      return hit && hit->distance < reach;
    });
  };
  const auto pixel = [&](Vec3 point) { return renderer::worldToPixel(input.camera, input.view_size, point); };

  // The face under the cursor keeps its middle: edges and vertices only
  // reach part of the way in from its outline, however small it shows.
  float edge_reach = kEdgePickPixels;
  float vertex_reach = kVertexPickPixels;
  if (hit_face) {
    const world::Brush &brush = document.brushes[hit_face->brush];
    const world::BrushFace &face = brush.faces[hit_face->face];
    if (const std::optional<Vec2> middle = pixel(world::faceCenter(brush, face))) {
      float room = std::numeric_limits<float>::max();
      for (size_t corner = 0; corner < face.vertices.size(); ++corner) {
        const std::optional<Vec2> from = pixel(brush.vertices[face.vertices[corner]]);
        const std::optional<Vec2> to = pixel(brush.vertices[face.vertices[(corner + 1) % face.vertices.size()]]);
        if (from && to) {
          room = std::min(room, distanceToSegment(*middle, *from, *to).pixels);
        }
      }
      edge_reach = std::clamp(room * kFaceShare, kMinimumReach, kEdgePickPixels);
      vertex_reach = std::clamp(room * kFaceShare, kMinimumReach, kVertexPickPixels);
    }
  }

  std::optional<BrushPart> vertex;
  float vertex_pixels = vertex_reach;
  std::optional<BrushPart> edge;
  // How far along the picked edge the cursor is, in pixels from each end,
  // and the edge's length on screen.
  float edge_pixels = edge_reach;
  float from_start = 0.0f;
  float edge_length = 0.0f;
  for (size_t index = 0; index < document.brushes.size(); ++index) {
    const world::Brush &brush = document.brushes[index];
    if (world::brushError(brush)) {
      continue;
    }
    std::vector<bool> seen_vertex(brush.vertices.size(), false);
    for (const world::BrushFace &face : brush.faces) {
      const Vec3 normal = world::faceNormal(brush, face);
      if (dot(normal, to_camera(world::faceCenter(brush, face))) <= 0.0f) {
        continue;
      }
      for (size_t corner = 0; corner < face.vertices.size(); ++corner) {
        const uint32_t a = face.vertices[corner];
        const uint32_t b = face.vertices[(corner + 1) % face.vertices.size()];
        const std::optional<Vec2> from = pixel(brush.vertices[a]);
        const std::optional<Vec2> to = pixel(brush.vertices[b]);
        if (!seen_vertex[a] && from) {
          seen_vertex[a] = true;
          const float pixels = length(*from - input.cursor);
          if (pixels < vertex_pixels && in_sight(brush.vertices[a])) {
            vertex = BrushPart{.kind = BrushPart::Kind::Vertex, .brush = index, .vertices = {a}};
            vertex_pixels = pixels;
          }
        }
        if (!from || !to) {
          continue;
        }
        const SegmentDistance near = distanceToSegment(input.cursor, *from, *to);
        // Roughly where the nearest point is along the edge in the world.
        const Vec3 point = brush.vertices[a] + ((brush.vertices[b] - brush.vertices[a]) * near.along);
        if (near.pixels < edge_pixels && in_sight(point)) {
          edge = BrushPart{.kind = BrushPart::Kind::Edge, .brush = index, .vertices = {a, b}};
          edge_pixels = near.pixels;
          edge_length = length(*to - *from);
          from_start = near.along * edge_length;
        }
      }
    }
  }
  if (vertex) {
    return vertex;
  }
  if (edge) {
    // Near an end of the edge, the vertex there is the likelier aim.
    const float end_zone = std::min(kVertexAlongEdgePixels, edge_length * kEdgeEndShare);
    if (from_start <= end_zone || edge_length - from_start <= end_zone) {
      const uint32_t end = from_start <= end_zone ? edge->vertices[0] : edge->vertices[1];
      return BrushPart{.kind = BrushPart::Kind::Vertex, .brush = edge->brush, .vertices = {end}};
    }
    std::ranges::sort(edge->vertices);
    return edge;
  }
  if (hit_face) {
    return facePart(document.brushes[hit_face->brush], hit_face->brush, hit_face->face);
  }
  return std::nullopt;
}

std::optional<SurfaceHit> hitSurface(const MapDocument &document, const Ray &ray) {
  std::optional<SurfaceHit> nearest;
  float nearest_distance = std::numeric_limits<float>::max();
  for (const world::Brush &brush : document.brushes) {
    const std::optional<world::BrushHit> hit = world::intersect(brush, ray);
    if (hit && hit->distance < nearest_distance) {
      nearest = SurfaceHit{.point = ray.at(hit->distance), .normal = world::faceNormal(brush, brush.faces[hit->face])};
      nearest_distance = hit->distance;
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
