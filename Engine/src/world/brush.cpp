#include "strafe/world/brush.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <iterator>
#include <limits>
#include <map>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace strafe::world {

namespace {

// How far, in metres, a corner may sit outside a face's plane and still count
// as on it.
constexpr float kPlaneTolerance = 1e-3f;
constexpr float kParallel = 1e-8f;

Plane planeOf(const Brush &brush, const BrushFace &face) {
  const Vec3 normal = faceNormal(brush, face);
  return {.normal = normal, .distance = dot(normal, faceCenter(brush, face))};
}

// The axis's direction divided by length, with the length carried into scale.
void renormalize(Vec3 &axis, float &scale) {
  const float size = length(axis);
  if (size > 0.0f) {
    axis /= size;
    scale /= size;
  }
}

// Where transform() and transformVertices() move a point.
Vec3 moved(Vec3 point, Vec3 pivot, const Transform &transform) {
  return transform.position + (transform.rotation * (transform.scale * (point - pivot)));
}

// Points move by p' = A p + t, with A the rotation times the scale. A face
// keeps its texture when each axis becomes A^-T times itself, which is the
// rotation times the axis divided by the scale.
void lockTexture(BrushFace &face, Vec3 pivot, const Transform &transform) {
  const Vec3 shift = moved(Vec3{}, pivot, transform);
  const Vec3 u = transform.rotation * (face.u / transform.scale);
  const Vec3 v = transform.rotation * (face.v / transform.scale);
  face.offset -= Vec2(dot(shift, u) / face.scale.x, dot(shift, v) / face.scale.y);
  face.u = u;
  face.v = v;
  renormalize(face.u, face.scale.x);
  renormalize(face.v, face.scale.y);
}

// A face's texture axis that runs almost along its normal would stretch the
// texture into streaks.
bool axesFit(const BrushFace &face, Vec3 normal) {
  constexpr float kSteep = 0.99f;
  return std::abs(dot(normalize(face.u), normal)) < kSteep && std::abs(dot(normalize(face.v), normal)) < kSteep;
}

// One face of a convex hull: its corners, counterclockwise seen from outside,
// as indices into the hull's points.
struct HullFace {
  Vec3 normal;
  std::vector<uint32_t> corners;
};

// Whether two sets of points on hull planes, sorted, are the same face: they
// share three points that aren't on one line. Different faces of a convex
// solid only share an edge.
bool sameFace(std::span<const uint32_t> a, std::span<const uint32_t> b, std::span<const Vec3> points) {
  std::vector<uint32_t> shared;
  std::ranges::set_intersection(a, b, std::back_inserter(shared));
  if (shared.size() < 3) {
    return false;
  }
  const Vec3 start = points[shared[0]];
  const Vec3 along = normalize(points[shared[1]] - start);
  return std::ranges::any_of(shared | std::views::drop(2), [&](uint32_t index) {
    return length(cross(points[index] - start, along)) > kPlaneTolerance;
  });
}

// The faces of the points' convex hull, or empty when the points are flat or
// one of them isn't a corner. Brushes have a few dozen points at most, so
// trying every three of them for a plane that has all the others behind it
// is quick enough.
//
// Corners of a face that's slightly out of flat give planes that tilt a
// little differently, so planes are matched by the points on them, not by
// how they face. Otherwise one face would come out as several overlapping
// ones.
std::optional<std::vector<HullFace>> convexHull(std::span<const Vec3> points) {
  struct Candidate {
    Vec3 normal;
    // Sorted.
    std::vector<uint32_t> points;
  };
  std::vector<Candidate> candidates;
  const auto count = static_cast<uint32_t>(points.size());
  for (uint32_t a = 0; a < count; ++a) {
    for (uint32_t b = a + 1; b < count; ++b) {
      for (uint32_t c = b + 1; c < count; ++c) {
        Vec3 normal = cross(points[b] - points[a], points[c] - points[a]);
        const float size = length(normal);
        if (size < kParallel) {
          continue;
        }
        normal /= size;
        float distance = dot(normal, points[a]);
        bool above = false;
        bool below = false;
        for (const Vec3 point : points) {
          const float height = dot(normal, point) - distance;
          above = above || height > kPlaneTolerance;
          below = below || height < -kPlaneTolerance;
        }
        if (above && below) {
          continue;
        }
        if (above) {
          normal = -normal;
          distance = -distance;
        }
        Candidate candidate{.normal = normal};
        for (uint32_t index = 0; index < count; ++index) {
          if (std::abs(dot(normal, points[index]) - distance) <= kPlaneTolerance) {
            candidate.points.push_back(index);
          }
        }
        candidates.push_back(std::move(candidate));
      }
    }
  }
  // Joined until no two are the same face, since a join can make a candidate
  // match one it didn't before.
  bool joined = true;
  while (joined) {
    joined = false;
    for (size_t first = 0; first < candidates.size() && !joined; ++first) {
      for (size_t second = first + 1; second < candidates.size() && !joined; ++second) {
        if (sameFace(candidates[first].points, candidates[second].points, points)) {
          std::vector<uint32_t> both;
          std::ranges::set_union(candidates[first].points, candidates[second].points, std::back_inserter(both));
          candidates[first].points = std::move(both);
          candidates.erase(candidates.begin() + static_cast<std::ptrdiff_t>(second));
          joined = true;
        }
      }
    }
  }
  if (candidates.size() < 4) {
    return std::nullopt;
  }

  std::vector<HullFace> faces;
  std::vector<bool> corner(points.size(), false);
  for (const Candidate &plane : candidates) {
    HullFace face{.normal = plane.normal, .corners = plane.points};
    Vec3 center;
    for (const uint32_t index : face.corners) {
      center += points[index];
    }
    center /= static_cast<float>(face.corners.size());
    // Sorted by angle around the normal, which runs counterclockwise seen
    // from outside, since across times down is the normal.
    const Vec3 across = normalize(points[face.corners.front()] - center);
    const Vec3 down = cross(plane.normal, across);
    const auto angle = [&](uint32_t index) {
      const Vec3 offset = points[index] - center;
      return std::atan2(dot(offset, down), dot(offset, across));
    };
    std::ranges::sort(face.corners, {}, angle);
    // Points along an edge or inside the face aren't corners. Each makes
    // the outline turn the wrong way or not at all, so it's dropped until
    // every turn is outward.
    bool dropped = true;
    while (dropped && face.corners.size() > 3) {
      dropped = false;
      for (size_t index = 0; index < face.corners.size(); ++index) {
        const Vec3 before = points[face.corners[(index + face.corners.size() - 1) % face.corners.size()]];
        const Vec3 at = points[face.corners[index]];
        const Vec3 after = points[face.corners[(index + 1) % face.corners.size()]];
        const float outward =
            dot(cross(at - before, after - at), plane.normal) / std::max(length(after - before), kParallel);
        if (outward <= kPlaneTolerance) {
          face.corners.erase(face.corners.begin() + static_cast<std::ptrdiff_t>(index));
          dropped = true;
          break;
        }
      }
    }
    for (const uint32_t index : face.corners) {
      corner[index] = true;
    }
    // From every corner, which a join may have tilted from the first plane.
    Vec3 sum;
    for (size_t index = 0; index < face.corners.size(); ++index) {
      const Vec3 p = points[face.corners[index]];
      const Vec3 q = points[face.corners[(index + 1) % face.corners.size()]];
      sum += Vec3((p.y - q.y) * (p.z + q.z), (p.z - q.z) * (p.x + q.x), (p.x - q.x) * (p.y + q.y));
    }
    if (length(sum) > kParallel) {
      face.normal = normalize(sum);
    }
    faces.push_back(std::move(face));
  }
  if (std::ranges::find(corner, false) != corner.end()) {
    return std::nullopt;
  }
  return faces;
}

} // namespace

namespace {

// How far along u and v a face's corners reach, in metres.
struct FaceSpan {
  Vec2 min{std::numeric_limits<float>::max()};
  Vec2 max{-std::numeric_limits<float>::max()};
};

FaceSpan spanOf(const Brush &brush, const BrushFace &face) {
  FaceSpan span;
  for (const uint32_t corner : face.vertices) {
    if (corner < brush.vertices.size()) {
      const Vec2 at{dot(brush.vertices[corner], face.u), dot(brush.vertices[corner], face.v)};
      span.min = {std::min(span.min.x, at.x), std::min(span.min.y, at.y)};
      span.max = {std::max(span.max.x, at.x), std::max(span.max.y, at.y)};
    }
  }
  return span;
}

} // namespace

TextureAxes worldAxes(Vec3 normal) {
  const Vec3 n{std::abs(normal.x), std::abs(normal.y), std::abs(normal.z)};
  // Right as seen from outside is the normal crossed with down.
  if (n.y >= n.x && n.y >= n.z) {
    return {.u = {normal.y >= 0.0f ? 1.0f : -1.0f, 0.0f, 0.0f}, .v = {0.0f, 0.0f, 1.0f}};
  }
  if (n.x >= n.z) {
    return {.u = {0.0f, 0.0f, normal.x >= 0.0f ? -1.0f : 1.0f}, .v = {0.0f, -1.0f, 0.0f}};
  }
  return {.u = {normal.z >= 0.0f ? 1.0f : -1.0f, 0.0f, 0.0f}, .v = {0.0f, -1.0f, 0.0f}};
}

TextureAxes faceAxes(Vec3 normal) {
  const TextureAxes world = worldAxes(normal);
  // The world's u is never along the normal, since it's across the axis the
  // normal points most along.
  const Vec3 u = normalize(world.u - (normal * dot(world.u, normal)));
  const Vec3 v = normalize(world.v - (normal * dot(world.v, normal)) - (u * dot(world.v, u)));
  return {.u = u, .v = v};
}

Brush boxBrush(Vec3 min, Vec3 max, MaterialHandle material, Vec2 scale) {
  Brush brush;
  // Bit 0 of a corner's index picks its x, bit 1 its y and bit 2 its z.
  for (uint32_t corner = 0; corner < 8; ++corner) {
    brush.vertices.emplace_back(
        (corner & 1U) != 0 ? max.x : min.x, (corner & 2U) != 0 ? max.y : min.y, (corner & 4U) != 0 ? max.z : min.z);
  }
  constexpr std::array<std::array<uint32_t, 4>, 6> kFaces{{
      {1, 3, 7, 5}, // +X
      {0, 4, 6, 2}, // -X
      {2, 6, 7, 3}, // +Y
      {0, 1, 5, 4}, // -Y
      {4, 5, 7, 6}, // +Z
      {0, 2, 3, 1}, // -Z
  }};
  for (const std::array<uint32_t, 4> &corners : kFaces) {
    BrushFace &face = brush.faces.emplace_back();
    face.vertices.assign(corners.begin(), corners.end());
    face.material = material;
    face.scale = scale;
    const TextureAxes axes = worldAxes(faceNormal(brush, face));
    face.u = axes.u;
    face.v = axes.v;
    startAtCorner(brush, face);
  }
  return brush;
}

void startAtCorner(const Brush &brush, BrushFace &face) {
  const FaceSpan span = spanOf(brush, face);
  const Vec2 offset{-span.min.x / face.scale.x, -span.max.y / face.scale.y};
  face.offset = offset - Vec2(std::floor(offset.x), std::floor(offset.y));
}

void fitTexture(const Brush &brush, BrushFace &face) {
  const FaceSpan span = spanOf(brush, face);
  const Vec2 size = span.max - span.min;
  face.scale = {size.x > kPlaneTolerance ? size.x : face.scale.x, size.y > kPlaneTolerance ? size.y : face.scale.y};
  startAtCorner(brush, face);
}

Vec3 faceNormal(const Brush &brush, const BrushFace &face) {
  // Newell's method, which gives the area weighted normal of any polygon
  // without depending on which corners come first.
  Vec3 sum;
  for (size_t index = 0; index < face.vertices.size(); ++index) {
    const uint32_t a = face.vertices[index];
    const uint32_t b = face.vertices[(index + 1) % face.vertices.size()];
    if (a >= brush.vertices.size() || b >= brush.vertices.size()) {
      return {};
    }
    const Vec3 p = brush.vertices[a];
    const Vec3 q = brush.vertices[b];
    sum += Vec3((p.y - q.y) * (p.z + q.z), (p.z - q.z) * (p.x + q.x), (p.x - q.x) * (p.y + q.y));
  }
  const float size = length(sum);
  return size > kParallel ? sum / size : Vec3{};
}

Vec3 faceCenter(const Brush &brush, const BrushFace &face) {
  Vec3 sum;
  size_t count = 0;
  for (const uint32_t index : face.vertices) {
    if (index < brush.vertices.size()) {
      sum += brush.vertices[index];
      ++count;
    }
  }
  return count > 0 ? sum / static_cast<float>(count) : sum;
}

BrushBounds bounds(const Brush &brush) {
  if (brush.vertices.empty()) {
    return {};
  }
  BrushBounds box{.min = brush.vertices.front(), .max = brush.vertices.front()};
  for (const Vec3 vertex : brush.vertices) {
    box.min = {std::min(box.min.x, vertex.x), std::min(box.min.y, vertex.y), std::min(box.min.z, vertex.z)};
    box.max = {std::max(box.max.x, vertex.x), std::max(box.max.y, vertex.y), std::max(box.max.z, vertex.z)};
  }
  return box;
}

Vec2 textureCoordinate(const BrushFace &face, Vec3 point) {
  return {(dot(point, face.u) / face.scale.x) + face.offset.x, (dot(point, face.v) / face.scale.y) + face.offset.y};
}

std::optional<BrushHit> intersect(const Brush &brush, const Ray &ray) {
  // The ray is clipped by each face's plane. It enters the solid where it
  // crosses the last plane it goes in through.
  float enter = -std::numeric_limits<float>::max();
  float exit = std::numeric_limits<float>::max();
  std::optional<size_t> entered;
  for (size_t index = 0; index < brush.faces.size(); ++index) {
    const Plane plane = planeOf(brush, brush.faces[index]);
    const float inside = plane.distance - dot(plane.normal, ray.origin);
    const float approach = dot(plane.normal, ray.direction);
    if (std::abs(approach) < kParallel) {
      if (inside < 0.0f) {
        return std::nullopt;
      }
      continue;
    }
    const float distance = inside / approach;
    if (approach < 0.0f) {
      if (distance > enter) {
        enter = distance;
        entered = index;
      }
    } else {
      exit = std::min(exit, distance);
    }
    if (enter > exit) {
      return std::nullopt;
    }
  }
  if (!entered || enter < 0.0f) {
    return std::nullopt;
  }
  return BrushHit{.distance = enter, .face = *entered};
}

void transform(Brush &brush, Vec3 pivot, const Transform &transform, bool texture_lock) {
  const Vec3 scale = transform.scale;
  if (scale.x == 0.0f || scale.y == 0.0f || scale.z == 0.0f) {
    return;
  }
  std::vector<Vec3> normals;
  normals.reserve(brush.faces.size());
  for (const BrushFace &face : brush.faces) {
    normals.push_back(faceNormal(brush, face));
  }
  for (Vec3 &vertex : brush.vertices) {
    vertex = moved(vertex, pivot, transform);
  }
  // A mirror turns the corners clockwise, so they're put back in order.
  if (scale.x * scale.y * scale.z < 0.0f) {
    for (BrushFace &face : brush.faces) {
      std::ranges::reverse(face.vertices);
    }
  }

  for (size_t index = 0; index < brush.faces.size(); ++index) {
    BrushFace &face = brush.faces[index];
    if (texture_lock) {
      lockTexture(face, pivot, transform);
      continue;
    }
    const Vec3 normal = faceNormal(brush, face);
    if (dot(normal, normals[index]) < 1.0f - 1e-4f) {
      const TextureAxes axes = worldAxes(normal);
      face.u = axes.u;
      face.v = axes.v;
    }
  }
}

std::optional<Reshaped> transformVertices(
    const Brush &brush, std::span<const uint32_t> vertices, Vec3 pivot, const Transform &transform,
    bool texture_lock) {
  const Vec3 scale = transform.scale;
  if (scale.x == 0.0f || scale.y == 0.0f || scale.z == 0.0f) {
    return std::nullopt;
  }
  std::vector<bool> chosen(brush.vertices.size(), false);
  for (const uint32_t index : vertices) {
    if (index < chosen.size()) {
      chosen[index] = true;
    }
  }

  // Vertices that land on one another become the first of them.
  Reshaped reshaped;
  reshaped.vertices.reserve(brush.vertices.size());
  std::vector<bool> all_moved;
  for (size_t index = 0; index < brush.vertices.size(); ++index) {
    const Vec3 point = chosen[index] ? moved(brush.vertices[index], pivot, transform) : brush.vertices[index];
    const auto same = std::ranges::find_if(
        reshaped.brush.vertices, [&](Vec3 kept) { return length(kept - point) <= kPlaneTolerance; });
    if (same != reshaped.brush.vertices.end()) {
      const auto at = static_cast<size_t>(same - reshaped.brush.vertices.begin());
      reshaped.vertices.push_back(static_cast<uint32_t>(at));
      all_moved[at] = all_moved[at] && chosen[index];
      continue;
    }
    reshaped.vertices.push_back(static_cast<uint32_t>(reshaped.brush.vertices.size()));
    reshaped.brush.vertices.push_back(point);
    all_moved.push_back(chosen[index]);
  }
  const std::optional<std::vector<HullFace>> hull = convexHull(reshaped.brush.vertices);
  if (!hull) {
    return std::nullopt;
  }

  // Each new face's source: the old face sharing the most corners with it,
  // then the one facing most the same way.
  std::vector<Vec3> old_normals;
  old_normals.reserve(brush.faces.size());
  for (const BrushFace &face : brush.faces) {
    old_normals.push_back(faceNormal(brush, face));
  }
  std::vector<std::pair<size_t, BrushFace>> faces;
  for (const HullFace &hull_face : *hull) {
    size_t source = 0;
    size_t best_shared = 0;
    float best_facing = -2.0f;
    for (size_t index = 0; index < brush.faces.size(); ++index) {
      size_t shared = 0;
      for (const uint32_t old_corner : brush.faces[index].vertices) {
        const uint32_t now = old_corner < reshaped.vertices.size() ? reshaped.vertices[old_corner] : UINT32_MAX;
        shared += static_cast<size_t>(std::ranges::find(hull_face.corners, now) != hull_face.corners.end());
      }
      const float facing = dot(old_normals[index], hull_face.normal);
      if (shared > best_shared || (shared == best_shared && facing > best_facing)) {
        source = index;
        best_shared = shared;
        best_facing = facing;
      }
    }
    BrushFace face = brush.faces.empty() ? BrushFace{} : brush.faces[source];
    const bool rigid = std::ranges::all_of(hull_face.corners, [&](uint32_t corner) { return all_moved[corner]; });
    // A face with the same corners as before that now faces the other way
    // was pushed through the brush, which the hull would turn inside out.
    if (!brush.faces.empty() && best_shared == face.vertices.size() &&
        best_shared == hull_face.corners.size()) {
      const Vec3 before = rigid ? normalize(transform.rotation * (old_normals[source] / scale)) : old_normals[source];
      if (dot(before, hull_face.normal) <= 0.0f) {
        return std::nullopt;
      }
    }
    face.vertices = hull_face.corners;
    if (texture_lock && rigid) {
      lockTexture(face, pivot, transform);
    } else if (!axesFit(face, hull_face.normal)) {
      const TextureAxes axes = worldAxes(hull_face.normal);
      face.u = axes.u;
      face.v = axes.v;
    }
    faces.emplace_back(source, std::move(face));
  }
  // In the order of their sources, so faces that didn't change keep theirs.
  std::ranges::stable_sort(faces, {}, &std::pair<size_t, BrushFace>::first);
  reshaped.brush.faces.reserve(faces.size());
  for (auto &[source, face] : faces) {
    reshaped.brush.faces.push_back(std::move(face));
  }
  return reshaped;
}

namespace {

// The polygons a split puts on one side, by point index, and their sources.
struct SplitSide {
  std::vector<std::vector<uint32_t>> polygons;
  std::vector<size_t> sources;
};

// The side's polygons as a brush, keeping the points it uses in their order.
SplitPiece pieceOf(
    const Brush &brush, const SplitSide &side, std::span<const Vec3> points, const BrushFace &cap) {
  std::vector<bool> used(points.size(), false);
  for (const std::vector<uint32_t> &polygon : side.polygons) {
    for (const uint32_t point : polygon) {
      used[point] = true;
    }
  }
  SplitPiece piece;
  std::vector<uint32_t> index_of(points.size(), 0);
  for (size_t point = 0; point < points.size(); ++point) {
    if (used[point]) {
      index_of[point] = static_cast<uint32_t>(piece.brush.vertices.size());
      piece.brush.vertices.push_back(points[point]);
    }
  }
  for (size_t index = 0; index < side.polygons.size(); ++index) {
    const size_t source = side.sources[index];
    BrushFace face = source == kCapFace ? cap : brush.faces[source];
    face.vertices.clear();
    for (const uint32_t point : side.polygons[index]) {
      face.vertices.push_back(index_of[point]);
    }
    piece.brush.faces.push_back(std::move(face));
    piece.sources.push_back(source);
  }
  return piece;
}

SplitPiece wholeBrush(const Brush &brush) {
  SplitPiece piece{.brush = brush};
  for (size_t face = 0; face < brush.faces.size(); ++face) {
    piece.sources.push_back(face);
  }
  return piece;
}

} // namespace

BrushSplit split(const Brush &brush, const Plane &plane, const BrushFace &cap) {
  // Distances past the tolerance count, and the rest are on the plane.
  std::vector<float> sides;
  bool in_front = false;
  bool behind = false;
  for (const Vec3 vertex : brush.vertices) {
    const float distance = dot(plane.normal, vertex) - plane.distance;
    sides.push_back(std::abs(distance) <= kPlaneTolerance ? 0.0f : distance);
    in_front = in_front || distance > kPlaneTolerance;
    behind = behind || distance < -kPlaneTolerance;
  }
  if (!behind) {
    return {.front = wholeBrush(brush)};
  }
  if (!in_front) {
    return {.back = wholeBrush(brush)};
  }

  // The brush's corners, then where edges cross the plane, each made once so
  // the faces on both sides of an edge share it.
  std::vector<Vec3> points = brush.vertices;
  std::map<std::pair<uint32_t, uint32_t>, uint32_t> crossings;
  std::vector<uint32_t> on_plane;
  for (uint32_t vertex = 0; vertex < sides.size(); ++vertex) {
    if (sides[vertex] == 0.0f) {
      on_plane.push_back(vertex);
    }
  }
  const auto crossing = [&](uint32_t a, uint32_t b) {
    const std::pair key{std::min(a, b), std::max(a, b)};
    const auto [found, added] = crossings.try_emplace(key, static_cast<uint32_t>(points.size()));
    if (added) {
      // From the lower index, so both faces along the edge get the same point.
      const float t = sides[key.first] / (sides[key.first] - sides[key.second]);
      points.push_back(points[key.first] + ((points[key.second] - points[key.first]) * t));
      on_plane.push_back(found->second);
    }
    return found->second;
  };

  SplitSide front;
  SplitSide back;
  for (size_t face_index = 0; face_index < brush.faces.size(); ++face_index) {
    const std::vector<uint32_t> &corners = brush.faces[face_index].vertices;
    std::vector<uint32_t> front_polygon;
    std::vector<uint32_t> back_polygon;
    for (size_t corner = 0; corner < corners.size(); ++corner) {
      const uint32_t a = corners[corner];
      const uint32_t b = corners[(corner + 1) % corners.size()];
      if (sides[a] >= 0.0f) {
        front_polygon.push_back(a);
      }
      if (sides[a] <= 0.0f) {
        back_polygon.push_back(a);
      }
      if ((sides[a] > 0.0f && sides[b] < 0.0f) || (sides[a] < 0.0f && sides[b] > 0.0f)) {
        const uint32_t point = crossing(a, b);
        front_polygon.push_back(point);
        back_polygon.push_back(point);
      }
    }
    // A face touching the plane along an edge leaves two points on its other
    // side, which aren't a face.
    if (front_polygon.size() >= 3) {
      front.polygons.push_back(std::move(front_polygon));
      front.sources.push_back(face_index);
    }
    if (back_polygon.size() >= 3) {
      back.polygons.push_back(std::move(back_polygon));
      back.sources.push_back(face_index);
    }
  }

  // The cap goes counterclockwise around the normal, which is outward for the
  // back piece. The front piece's runs the other way.
  const Vec3 across = std::abs(plane.normal.x) < 0.9f ? Vec3(1.0f, 0.0f, 0.0f) : Vec3(0.0f, 1.0f, 0.0f);
  const Vec3 a = normalize(cross(across, plane.normal));
  const Vec3 b = cross(plane.normal, a);
  Vec3 center;
  for (const uint32_t point : on_plane) {
    center += points[point];
  }
  center /= static_cast<float>(on_plane.size());
  const auto angle = [&](uint32_t point) {
    const Vec3 offset = points[point] - center;
    return std::atan2(dot(offset, b), dot(offset, a));
  };
  std::ranges::sort(on_plane, [&](uint32_t first, uint32_t second) { return angle(first) < angle(second); });
  back.polygons.push_back(on_plane);
  back.sources.push_back(kCapFace);
  std::ranges::reverse(on_plane);
  front.polygons.push_back(on_plane);
  front.sources.push_back(kCapFace);

  BrushFace front_cap = cap;
  front_cap.u = -cap.u;
  front_cap.offset.x = -cap.offset.x;
  return {.front = pieceOf(brush, front, points, front_cap), .back = pieceOf(brush, back, points, cap)};
}

std::optional<std::string> brushError(const Brush &brush) {
  if (brush.vertices.size() < 4 || brush.faces.size() < 4) {
    return std::format(
        "has {} vertices and {} faces, and a solid needs at least 4 of each", brush.vertices.size(),
        brush.faces.size());
  }
  // Each edge of a closed solid is walked once each way, by the two faces
  // on either side of it.
  std::map<std::pair<uint32_t, uint32_t>, int> edges;
  for (size_t index = 0; index < brush.faces.size(); ++index) {
    const BrushFace &face = brush.faces[index];
    if (face.vertices.size() < 3) {
      return std::format("face {} has {} corners, and needs at least 3", index, face.vertices.size());
    }
    for (const uint32_t vertex : face.vertices) {
      if (vertex >= brush.vertices.size()) {
        return std::format("face {} uses vertex {}, past the brush's {}", index, vertex, brush.vertices.size());
      }
    }
    if (faceNormal(brush, face) == Vec3{}) {
      return std::format("face {} has no area", index);
    }
    if (length(face.u) == 0.0f || length(face.v) == 0.0f || face.scale.x == 0.0f || face.scale.y == 0.0f) {
      return std::format("face {} has a texture axis or scale of zero", index);
    }
    for (size_t corner = 0; corner < face.vertices.size(); ++corner) {
      ++edges[{face.vertices[corner], face.vertices[(corner + 1) % face.vertices.size()]}];
    }
  }
  for (const auto &[edge, count] : edges) {
    const auto back = edges.find({edge.second, edge.first});
    if (count != 1 || back == edges.end() || back->second != 1) {
      return std::format("isn't closed at the edge from vertex {} to {}", edge.first, edge.second);
    }
  }
  for (size_t index = 0; index < brush.faces.size(); ++index) {
    const Plane plane = planeOf(brush, brush.faces[index]);
    for (size_t vertex = 0; vertex < brush.vertices.size(); ++vertex) {
      if (dot(plane.normal, brush.vertices[vertex]) - plane.distance > kPlaneTolerance) {
        return std::format("isn't convex, since vertex {} is outside face {}", vertex, index);
      }
    }
  }
  return std::nullopt;
}

void appendTriangles(const Brush &brush, const BrushFace &face, renderer::MeshData &mesh) {
  const Vec3 normal = faceNormal(brush, face);
  const auto first = static_cast<uint32_t>(mesh.vertices.size());
  for (const uint32_t index : face.vertices) {
    const Vec3 position = brush.vertices[index];
    mesh.vertices.push_back({.position = position, .uv = textureCoordinate(face, position), .normal = normal});
  }
  // A fan from the first corner, which covers any convex polygon.
  for (uint32_t corner = 1; corner + 1 < face.vertices.size(); ++corner) {
    mesh.indices.insert(mesh.indices.end(), {first, first + corner, first + corner + 1});
  }
}

} // namespace strafe::world
