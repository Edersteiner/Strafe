// Checks the brush geometry in strafe/world/brush.h: xmake run BrushTests
// Prints each failed check and exits with how many failed.

#include "strafe/world/brush.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <source_location>
#include <span>
#include <string>
#include <vector>

using namespace strafe;
using namespace strafe::world;

namespace {

int g_checks = 0;
int g_failures = 0;
const char *g_test = "";

void check(bool ok, const char *what, std::source_location where = std::source_location::current()) {
  ++g_checks;
  if (!ok) {
    ++g_failures;
    std::printf("FAIL %s: %s (line %u)\n", g_test, what, static_cast<unsigned>(where.line()));
  }
}

constexpr float kEpsilon = 1e-4f;

bool near(float a, float b) { return std::abs(a - b) < kEpsilon; }
bool near(Vec2 a, Vec2 b) { return near(a.x, b.x) && near(a.y, b.y); }
bool near(Vec3 a, Vec3 b) { return near(a.x, b.x) && near(a.y, b.y) && near(a.z, b.z); }
bool whole(float x) { return near(x, std::round(x)); }

bool valid(const Brush &brush) {
  const std::optional<std::string> error = brushError(brush);
  if (error) {
    std::printf("     %s: %s\n", g_test, error->c_str());
  }
  return !error;
}

// By the divergence theorem, over each face fanned into triangles.
float volume(const Brush &brush) {
  float sum = 0.0f;
  for (const BrushFace &face : brush.faces) {
    const Vec3 first = brush.vertices[face.vertices[0]];
    for (size_t corner = 1; corner + 1 < face.vertices.size(); ++corner) {
      const Vec3 b = brush.vertices[face.vertices[corner]];
      const Vec3 c = brush.vertices[face.vertices[corner + 1]];
      sum += dot(first, cross(b, c));
    }
  }
  return sum / 6.0f;
}

Brush unitCube() { return boxBrush(Vec3(-1.0f), Vec3(1.0f), {}, Vec2(1.0f)); }

std::optional<uint32_t> vertexAt(const Brush &brush, Vec3 point) {
  for (uint32_t index = 0; index < brush.vertices.size(); ++index) {
    if (near(brush.vertices[index], point)) {
      return index;
    }
  }
  return std::nullopt;
}

// The face whose outward normal is closest to direction.
size_t faceFacing(const Brush &brush, Vec3 direction) {
  size_t best = 0;
  for (size_t face = 1; face < brush.faces.size(); ++face) {
    if (dot(faceNormal(brush, brush.faces[face]), direction) >
        dot(faceNormal(brush, brush.faces[best]), direction)) {
      best = face;
    }
  }
  return best;
}

std::optional<Reshaped> moveVertices(const Brush &brush, const std::vector<Vec3> &from, Vec3 by) {
  std::vector<uint32_t> chosen;
  chosen.reserve(from.size());
  for (const Vec3 point : from) {
    const std::optional<uint32_t> found = vertexAt(brush, point);
    if (!found) {
      check(false, "the vertex to move is on the brush");
      return std::nullopt;
    }
    chosen.push_back(*found);
  }
  return transformVertices(brush, chosen, Vec3{}, {.position = by}, false);
}

// ---------------------------------------------------------------------------

void testBox() {
  g_test = "box";
  const Brush cube = unitCube();
  check(valid(cube), "a box is valid");
  check(cube.faces.size() == 6, "six faces");
  check(near(volume(cube), 8.0f), "volume 8");
}

void testWorldAxes() {
  g_test = "world axes";
  const std::array<Vec3, 6> normals{
      Vec3(1, 0, 0), Vec3(-1, 0, 0), Vec3(0, 1, 0), Vec3(0, -1, 0), Vec3(0, 0, 1), Vec3(0, 0, -1)};
  for (const Vec3 normal : normals) {
    const TextureAxes axes = worldAxes(normal);
    // Up is world up on walls and -Z on floors and ceilings.
    const Vec3 up = std::abs(normal.y) > 0.5f ? Vec3(0, 0, -1) : Vec3(0, 1, 0);
    check(near(axes.u, cross(up, normal)), "u runs right seen from outside");
    check(near(axes.v, -up), "v runs down");
  }
}

void testStartAtCorner() {
  g_test = "start at corner";
  const Brush box = boxBrush({-1, 1, 18}, {1, 3, 19}, {}, Vec2(2.0f));
  for (const BrushFace &face : box.faces) {
    // The bottom left corner is least along u and most along v.
    Vec3 corner = box.vertices[face.vertices[0]];
    for (const uint32_t index : face.vertices) {
      const Vec3 point = box.vertices[index];
      if (dot(point, face.u) < dot(corner, face.u) - kEpsilon ||
          (near(dot(point, face.u), dot(corner, face.u)) && dot(point, face.v) > dot(corner, face.v))) {
        corner = point;
      }
    }
    const Vec2 uv = textureCoordinate(face, corner);
    check(whole(uv.x) && whole(uv.y), "a repeat starts at the bottom left corner");

    BrushFace fitted = face;
    fitted.scale = Vec2(1.0f);
    fitTexture(box, fitted);
    Vec2 low{1e9f};
    Vec2 high{-1e9f};
    for (const uint32_t index : fitted.vertices) {
      const Vec2 at = textureCoordinate(fitted, box.vertices[index]);
      low = {std::min(low.x, at.x), std::min(low.y, at.y)};
      high = {std::max(high.x, at.x), std::max(high.y, at.y)};
    }
    check(near(high - low, Vec2(1.0f)) && whole(low.x) && whole(low.y), "fit covers the face with one repeat");
  }
}

void testTextureLock() {
  g_test = "texture lock";
  const std::array<Transform, 4> transforms{
      Transform{.position = {1.5f, -2.0f, 0.25f}},
      Transform{.rotation = Quat::fromAxisAngle({0, 1, 0}, radians(90.0f))},
      Transform{.scale = {2.0f, 1.0f, 0.5f}},
      Transform{.scale = {-1.0f, 1.0f, 1.0f}},
  };
  const Vec3 pivot{0.5f, 0.0f, -0.5f};
  for (const Transform &change : transforms) {
    const Brush before = unitCube();
    Brush after = before;
    transform(after, pivot, change, true);
    for (size_t face = 0; face < before.faces.size(); ++face) {
      // Mirroring reverses each face's corners, so faces are matched by a corner.
      const BrushFace &old_face = before.faces[face];
      const Vec3 corner = before.vertices[old_face.vertices[0]];
      const Vec3 moved_corner = change.position + (change.rotation * (change.scale * (corner - pivot)));
      for (const BrushFace &new_face : after.faces) {
        const auto found = vertexAt(after, moved_corner);
        if (found && std::ranges::find(new_face.vertices, *found) != new_face.vertices.end() &&
            near(dot(faceNormal(after, new_face), change.rotation * faceNormal(before, old_face)), 1.0f)) {
          check(
              near(textureCoordinate(old_face, corner), textureCoordinate(new_face, moved_corner)),
              "a corner keeps its texture coordinate");
        }
      }
    }
    check(valid(after), "still valid");
  }
}

void testReshape() {
  g_test = "reshape";
  const Brush cube = unitCube();
  const std::vector<Vec3> top{{-1, 1, -1}, {1, 1, -1}, {-1, 1, 1}, {1, 1, 1}};

  check(moveVertices(cube, {}, {}).has_value(), "moving nothing keeps the brush");

  const std::optional<Reshaped> raised = moveVertices(cube, top, {0, 1, 0});
  check(raised && valid(raised->brush) && raised->brush.faces.size() == 6, "raising the top keeps a box");
  check(raised && near(volume(raised->brush), 12.0f), "raised box is 2 x 3 x 2");

  const std::optional<Reshaped> slid = moveVertices(cube, top, {1, 0, 0});
  check(slid && valid(slid->brush) && near(volume(slid->brush), 8.0f), "sliding the top shears the box");

  const std::optional<Reshaped> corner_up = moveVertices(cube, {{1, 1, 1}}, {0, 1, 0});
  check(corner_up && valid(corner_up->brush), "raising one corner is valid");
  check(corner_up && corner_up->brush.faces.size() > 6, "the bent faces split");

  check(!moveVertices(cube, {{1, 1, 1}}, {-1, -1, -1}), "a corner moved inside is refused");
  // Onto the middle of the top's back edge, from (-1, 1, -1) to (1, 1, -1).
  check(!moveVertices(cube, {{1, 1, 1}}, {-1, 0, -2}), "a corner moved onto an edge is refused");
  check(!moveVertices(cube, top, {0, -2, 0}), "flattening is refused");
  check(!moveVertices(cube, top, {0, -3, 0}), "a face pushed through the brush is refused");

  const std::optional<Reshaped> merged = moveVertices(cube, {{1, 1, 1}}, {0, 0, -2});
  check(merged && valid(merged->brush), "a corner dropped onto another merges");
  check(merged && merged->brush.vertices.size() == 7, "seven corners after merging");
}

void testSplitAcross() {
  g_test = "split across";
  Brush cube = unitCube();
  cube.faces[0].offset = {0.25f, 0.5f};
  const Plane plane{.normal = {1, 0, 0}, .distance = 0.3f};
  BrushFace cap;
  cap.u = {0, 0, 1};
  cap.offset = {0.125f, 0.0f};
  cap.scale = Vec2(3.0f);
  const BrushSplit halves = split(cube, plane, cap);
  check(halves.front && halves.back, "both sides");
  if (!halves.front || !halves.back) {
    return;
  }
  const Brush &front = halves.front->brush;
  const Brush &back = halves.back->brush;
  check(valid(front) && valid(back), "both valid");
  check(front.faces.size() == 6 && back.faces.size() == 6, "both are boxes");
  check(near(volume(front), 2.8f) && near(volume(back), 5.2f), "volumes add up");
  check(near(bounds(front).min.x, 0.3f) && near(bounds(back).max.x, 0.3f), "they meet at the plane");

  for (const SplitPiece *piece : {&*halves.front, &*halves.back}) {
    size_t caps = 0;
    for (size_t face = 0; face < piece->brush.faces.size(); ++face) {
      const size_t source = piece->sources[face];
      const BrushFace &made = piece->brush.faces[face];
      if (source == kCapFace) {
        ++caps;
        continue;
      }
      const BrushFace &original = cube.faces[source];
      check(
          made.u == original.u && made.v == original.v && made.offset == original.offset &&
              made.scale == original.scale,
          "a cut face keeps its mapping");
      check(near(faceNormal(piece->brush, made), faceNormal(cube, original)), "a cut face keeps its direction");
    }
    check(caps == 1, "one cap");
  }

  const size_t back_cap = halves.back->sources.size() - 1;
  const size_t front_cap = halves.front->sources.size() - 1;
  check(halves.back->sources[back_cap] == kCapFace, "the back cap is last");
  check(near(faceNormal(back, back.faces[back_cap]), plane.normal), "the back cap faces along the normal");
  check(near(faceNormal(front, front.faces[front_cap]), -plane.normal), "the front cap faces against it");
  check(back.faces[back_cap].u == cap.u && back.faces[back_cap].offset == cap.offset, "the back cap copies cap");
  check(near(front.faces[front_cap].u, -cap.u), "the front cap's u is reversed");
  const Vec3 on_cap{0.3f, 0.2f, 0.7f};
  check(
      near(
          textureCoordinate(back.faces[back_cap], on_cap).x, -textureCoordinate(front.faces[front_cap], on_cap).x),
      "the caps mirror each other");
}

void testSplitDiagonal() {
  g_test = "split diagonal";
  // Through two opposite edges, so four corners lie on the plane.
  const Vec3 normal = normalize(Vec3(1, 1, 0));
  const BrushSplit halves = split(unitCube(), {.normal = normal, .distance = 0.0f}, BrushFace{});
  check(halves.front && halves.back, "both sides");
  if (halves.front && halves.back) {
    check(valid(halves.front->brush) && valid(halves.back->brush), "both valid");
    check(halves.front->brush.faces.size() == 5 && halves.back->brush.faces.size() == 5, "two wedges");
    check(near(volume(halves.front->brush), 4.0f) && near(volume(halves.back->brush), 4.0f), "equal halves");
  }

  // Off center through a corner region, so the cap is a triangle.
  const Vec3 corner_normal = normalize(Vec3(1, 1, 1));
  const BrushSplit corner = split(unitCube(), {.normal = corner_normal, .distance = 1.2f}, BrushFace{});
  check(corner.front && corner.back, "a corner cut has both sides");
  if (corner.front && corner.back) {
    check(valid(corner.front->brush) && valid(corner.back->brush), "both valid");
    check(corner.front->brush.faces.size() == 4, "the cut off corner is a tetrahedron");
    check(corner.back->brush.faces.size() == 7, "the rest has seven faces");
    check(near(volume(corner.front->brush) + volume(corner.back->brush), 8.0f), "volumes add up");
  }
}

void testSplitMisses() {
  g_test = "split misses";
  const Brush cube = unitCube();
  const BrushSplit outside = split(cube, {.normal = {0, 1, 0}, .distance = 5.0f}, BrushFace{});
  check(!outside.front && outside.back && outside.back->brush == cube, "a plane above leaves it all behind");
  const BrushSplit touching = split(cube, {.normal = {0, 1, 0}, .distance = 1.0f}, BrushFace{});
  check(!touching.front && touching.back, "a plane along a face doesn't cut");
  const BrushSplit grazing = split(cube, {.normal = {0, 1, 0}, .distance = 0.9995f}, BrushFace{});
  check(!grazing.front && grazing.back, "a plane within the tolerance doesn't cut");
  const BrushSplit below = split(cube, {.normal = {0, 1, 0}, .distance = -5.0f}, BrushFace{});
  check(below.front && !below.back, "a plane below leaves it all in front");
}

void testSplitTwice() {
  g_test = "split twice";
  // Splitting a piece again keeps both results valid, as cutting will.
  const BrushSplit first = split(unitCube(), {.normal = {1, 0, 0}, .distance = 0.0f}, BrushFace{});
  if (!first.front) {
    check(false, "first split");
    return;
  }
  const BrushSplit second =
      split(first.front->brush, {.normal = normalize(Vec3(0, 1, 1)), .distance = 0.5f}, BrushFace{});
  check(second.front && second.back, "both sides");
  if (second.front && second.back) {
    check(valid(second.front->brush) && valid(second.back->brush), "both valid");
    check(near(volume(second.front->brush) + volume(second.back->brush), 4.0f), "volumes add up");
  }
}

void testNearlyFlatFace() {
  g_test = "nearly flat face";
  // A brush left by many clips, where one face is a fraction of a millimetre
  // out of flat. Its hull came out with the face twice, as a quad and as two
  // triangles over it, so the brush wasn't closed.
  Brush brush;
  // Corners as the clips left them. One is near pi only by chance.
  // NOLINTBEGIN(modernize-use-std-numbers)
  brush.vertices = {
      {4.424063, 2.2833004, -3.0668032},
      {3.6377401, 0.74371254, -1.5987859},
      {4.4100466, 2.2696743, -3.0667183},
      {4.4127407, 2.2833004, -3.069712},
      {3.5111053, 0.86953545, -2.0678945},
      {3.8611293, 1.3927674, -2.45681},
      {3.140604, 0.70045793, -0.27506667},
      {2.8202317, 2.2833004, -1.3002574},
      {3.042136, 0.589457, -0.59016484},
      {2.820232, 0.78396416, -1.3002577},
      {3.2627735, 1.1054215, 0.11587584},
      {3.8426394, 1.0891026, -0.2983138},
      {5.3940887, 2.2833006, -1.4064918},
      {3.6377735, 2.2833004, -0.00912416},
      {5.1304145, 1.9212922, -1.2181531},
      {4.8096304, 1.5075492, -0.98902154},
  };
  // NOLINTEND(modernize-use-std-numbers)
  const std::vector<std::vector<uint32_t>> faces{{3, 0, 2}, {10, 6, 11}, {12, 0, 3, 7, 13}, {9, 4, 1, 8}, {5, 2, 0, 12, 14}, {14, 15, 1, 4, 5}, {6, 8, 1, 15, 11}, {7, 3, 2, 5, 4, 9}, {13, 7, 10}, {9, 8, 6, 10, 7}, {13, 10, 11}, {13, 11, 15}, {14, 12, 13}, {15, 14, 12, 13}, {14, 13, 15}};
  for (const std::vector<uint32_t> &corners : faces) {
    brush.faces.push_back({.vertices = corners});
  }
  const std::optional<Reshaped> rebuilt = transformVertices(brush, {}, Vec3{}, {}, false);
  check(rebuilt && valid(rebuilt->brush), "rebuilding it gives a closed brush");
  check(rebuilt && rebuilt->brush.faces.size() == 13, "the nearly flat face comes out once");
  if (rebuilt) {
    const uint32_t corner = 15;
    const std::optional<Reshaped> moved =
        transformVertices(rebuilt->brush, std::span(&corner, 1), Vec3{}, {.position = {0.0f, 0.0f, 0.05f}}, false);
    check(moved && valid(moved->brush), "moving a corner keeps it closed");
  }
}

} // namespace

// An exception escaping fails the run, which is what a test should do.
// NOLINTNEXTLINE(bugprone-exception-escape)
int main() {
  testBox();
  testWorldAxes();
  testStartAtCorner();
  testTextureLock();
  testReshape();
  testSplitAcross();
  testSplitDiagonal();
  testSplitMisses();
  testSplitTwice();
  testNearlyFlatFace();
  std::printf("%d of %d checks passed\n", g_checks - g_failures, g_checks);
  return g_failures;
}
