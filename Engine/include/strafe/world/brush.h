#pragma once

#include "strafe/core/math.h"
#include "strafe/renderer/mesh.h"
// Has the Serializer for handles, which the generated JSON code needs.
#include "strafe/resources.h" // IWYU pragma: keep

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace strafe::world {

// One side of a brush, with its own material and the way its texture lies.
struct [[reflect]] BrushFace {
  // Its corners as indices into the brush's vertices, counterclockwise seen
  // from outside.
  std::vector<uint32_t> vertices;
  MaterialHandle material;
  // The world space direction the texture runs across.
  Vec3 u{1.0f, 0.0f, 0.0f};
  // The world space direction the texture runs down.
  Vec3 v{0.0f, -1.0f, 0.0f};
  // In repeats of the texture, across and down.
  Vec2 offset;
  // Metres of world one repeat of the texture covers, across and down.
  Vec2 scale{1.0f};

  bool operator==(const BrushFace &) const = default;
};

// A convex solid of the map's static geometry.
struct [[reflect]] Brush {
  std::vector<Vec3> vertices;
  std::vector<BrushFace> faces;

  bool operator==(const Brush &) const = default;
};

// The directions a face's texture runs along.
struct TextureAxes {
  Vec3 u;
  Vec3 v;
};

struct BrushBounds {
  Vec3 min;
  Vec3 max;

  Vec3 center() const { return (min + max) * 0.5f; }
  Vec3 size() const { return max - min; }
};

// The points p with dot(normal, p) == distance. The normal is normalized.
struct Plane {
  Vec3 normal;
  float distance = 0.0f;
};

// Where a ray enters a brush.
struct BrushHit {
  float distance = 0.0f;
  size_t face = 0;
};

// Lined up with the world's axes, projected along the axis the face points
// most along. Seen from outside, u runs right and v runs down, so textures
// read the right way round. Walls run down as the world goes up, so textures
// stand upright, and floors and ceilings run down towards +Z.
TextureAxes worldAxes(Vec3 normal);
// In the face's own plane, so a sloped face doesn't stretch its texture.
TextureAxes faceAxes(Vec3 normal);

// Moves the face's texture so a repeat starts at its bottom left corner, as
// seen along its u and v axes.
void startAtCorner(const Brush &brush, BrushFace &face);
// Scales the face's texture so one repeat covers it, from its bottom left
// corner. A face too thin along an axis keeps its scale along it.
void fitTexture(const Brush &brush, BrushFace &face);

// An axis aligned box, each face mapped with worldAxes and started at its
// corner, so the box shows whole repeats wherever it is.
Brush boxBrush(Vec3 min, Vec3 max, MaterialHandle material, Vec2 scale = Vec2(1.0f));

// Outward and normalized. Zero for a face without area.
Vec3 faceNormal(const Brush &brush, const BrushFace &face);
// The average of its corners.
Vec3 faceCenter(const Brush &brush, const BrushFace &face);
BrushBounds bounds(const Brush &brush);
Vec2 textureCoordinate(const BrushFace &face, Vec3 point);

// Empty when the ray misses, or starts inside the brush.
std::optional<BrushHit> intersect(const Brush &brush, const Ray &ray);

// Turns, scales and moves the brush, mapping each point p to
// transform.position + rotation * (scale * (p - pivot)). With texture_lock,
// textures move with their faces. Without it they stay where the world puts
// them, and faces that turn are mapped with worldAxes again.
void transform(Brush &brush, Vec3 pivot, const Transform &transform, bool texture_lock);

// A brush after transformVertices, and where its vertices went.
struct Reshaped {
  Brush brush;
  // The index after of each vertex before. Vertices moved onto the same
  // point become one.
  std::vector<uint32_t> vertices;
};

// Moves the chosen vertices as transform() moves points, then rebuilds the
// brush as the convex hull of all its vertices: a face that bends splits into
// flat pieces, and faces that end up in one plane join. Each face takes its
// material and mapping from the face it shares the most corners with, and
// with texture_lock, a face whose corners all moved keeps its texture on it.
// Vertices keep their order, so unmoved ones keep their indices.
//
// Empty when a vertex would stop being a corner, by ending up inside the
// brush or on one of its edges or faces, or when the brush would be flat.
std::optional<Reshaped> transformVertices(
    const Brush &brush, std::span<const uint32_t> vertices, Vec3 pivot, const Transform &transform,
    bool texture_lock);

// Stands for the face along the plane in SplitPiece::sources.
inline constexpr size_t kCapFace = std::numeric_limits<size_t>::max();

// One side of a split brush.
struct SplitPiece {
  Brush brush;
  // For each face, the index of the split brush's face it's part of, or
  // kCapFace for the face along the plane.
  std::vector<size_t> sources;
};

struct BrushSplit {
  // Where the plane's normal points.
  std::optional<SplitPiece> front;
  std::optional<SplitPiece> back;
};

// The brush cut in two by the plane. A side is empty when no corner is past
// the plane on it by more than a millimetre, and the other side is then the
// whole brush. The back piece's face along the plane copies cap, which faces
// along the normal. The front piece's faces the other way, so it copies cap
// with u reversed, which keeps the texture where it is and reading the right
// way round. The other faces keep their materials and mappings, and corners
// keep their order.
BrushSplit split(const Brush &brush, const Plane &plane, const BrushFace &cap);

// Why the brush can't be drawn, or empty when it's fine: a face with fewer
// than three corners or one out of range, a texture axis or scale of zero, or
// a shape that isn't a closed convex solid.
std::optional<std::string> brushError(const Brush &brush);

// The face's triangles in world space, with its normal and texture
// coordinates.
void appendTriangles(const Brush &brush, const BrushFace &face, renderer::MeshData &mesh);

} // namespace strafe::world

#include "strafe/world/brush.gen.h"
