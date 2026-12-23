#include "caligo/sculpt.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <unordered_map>
#include <utility>

namespace caligo {

namespace {

float SculptFalloff(float distance, float radius) {
  if (radius <= 1.0e-7f || distance >= radius) return 0.0f;
  const float t = 1.0f - (distance / radius) * (distance / radius);
  return t * t;
}

Vec3 RotateAroundAxis(const Vec3& p, const Vec3& origin, const Vec3& axis, float angle) {
  const Vec3 v = p - origin;
  const float c = std::cos(angle);
  const float s = std::sin(angle);
  const Vec3 rotated = v * c + Cross(axis, v) * s + axis * (Dot(axis, v) * (1.0f - c));
  return origin + rotated;
}

struct TriData {
  Vec3 a;
  Vec3 b;
  Vec3 c;
  Vec3 normal;
  int v[3] = {0, 0, 0};
};

struct BvhNode {
  Vec3 bmin;
  Vec3 bmax;
  int left = -1;
  int right = -1;
  int start = 0;
  int count = 0;

  bool Leaf() const { return left < 0; }
};

float ClosestPointOnTriangle(const Vec3& p, const TriData& t, int* feature) {
  const Vec3& a = t.a;
  const Vec3& b = t.b;
  const Vec3& c = t.c;
  const Vec3 ab = b - a;
  const Vec3 ac = c - a;
  const Vec3 ap = p - a;
  const float d1 = Dot(ab, ap);
  const float d2 = Dot(ac, ap);
  if (d1 <= 0.0f && d2 <= 0.0f) {
    if (feature) *feature = 0;
    return LengthSq(p - a);
  }
  const Vec3 bp = p - b;
  const float d3 = Dot(ab, bp);
  const float d4 = Dot(ac, bp);
  if (d3 >= 0.0f && d4 <= d3) {
    if (feature) *feature = 1;
    return LengthSq(p - b);
  }
  const float vc = d1 * d4 - d3 * d2;
  if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f) {
    const float denom = d1 - d3;
    const float v = denom > 1.0e-12f ? d1 / denom : 0.0f;
    if (feature) *feature = 3;
    return LengthSq(p - (a + ab * v));
  }
  const Vec3 cp = p - c;
  const float d5 = Dot(ab, cp);
  const float d6 = Dot(ac, cp);
  if (d6 >= 0.0f && d5 <= d6) {
    if (feature) *feature = 2;
    return LengthSq(p - c);
  }
  const float vb = d5 * d2 - d1 * d6;
  if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f) {
    const float denom = d2 - d6;
    const float w = denom > 1.0e-12f ? d2 / denom : 0.0f;
    if (feature) *feature = 5;
    return LengthSq(p - (a + ac * w));
  }
  const float va = d3 * d6 - d5 * d4;
  if (va <= 0.0f && (d4 - d3) >= 0.0f && (d5 - d6) >= 0.0f) {
    const float denom = (d4 - d3) + (d5 - d6);
    const float w = denom > 1.0e-12f ? (d4 - d3) / denom : 0.0f;
    if (feature) *feature = 4;
    return LengthSq(p - (b + (c - b) * w));
  }
  const float denom = va + vb + vc;
  if (denom <= 1.0e-12f) {
    if (feature) *feature = 6;
    return LengthSq(p - a);
  }
  const float inv = 1.0f / denom;
  const float v = vb * inv;
  const float w = vc * inv;
  if (feature) *feature = 6;
  return LengthSq(p - (a + ab * v + ac * w));
}

class MeshDistanceBvh {
 public:
  explicit MeshDistanceBvh(std::vector<TriData> triangles) : tris_(std::move(triangles)) {
    order_.resize(tris_.size());
    for (int i = 0; i < static_cast<int>(tris_.size()); ++i) order_[i] = i;
    if (!tris_.empty()) root_ = BuildNode(0, static_cast<int>(tris_.size()));
  }

  float SignedDistance(const Vec3& p, const std::vector<Vec3>& vertexNormals,
                       const std::unordered_map<uint64_t, Vec3>& edgeNormals) const {
    if (root_ < 0) return 1.0f;
    float bestSq = std::numeric_limits<float>::infinity();
    int bestTri = -1;
    int bestFeature = 6;
    Closestrec(root_, p, bestSq, bestTri, bestFeature);
    if (bestTri < 0) return 1.0f;
    const TriData& tri = tris_[bestTri];
    Vec3 pseudo = tri.normal;
    switch (bestFeature) {
      case 0: pseudo = vertexNormals[tri.v[0]]; break;
      case 1: pseudo = vertexNormals[tri.v[1]]; break;
      case 2: pseudo = vertexNormals[tri.v[2]]; break;
      case 3: {
        auto it = edgeNormals.find(EdgeKey(tri.v[0], tri.v[1]));
        if (it != edgeNormals.end()) pseudo = it->second;
        break;
      }
      case 4: {
        auto it = edgeNormals.find(EdgeKey(tri.v[1], tri.v[2]));
        if (it != edgeNormals.end()) pseudo = it->second;
        break;
      }
      case 5: {
        auto it = edgeNormals.find(EdgeKey(tri.v[2], tri.v[0]));
        if (it != edgeNormals.end()) pseudo = it->second;
        break;
      }
      default: break;
    }
    if (LengthSq(pseudo) < 1.0e-12f) pseudo = tri.normal;
    Vec3 closest;
    float dist = 0.0f;
    ClosestPointOnTriangleWithPoint(p, tri, bestSq, &closest);
    dist = std::sqrt(bestSq);
    if (dist < 1.0e-7f) return 0.0f;
    const float sign = Dot(p - closest, pseudo) >= 0.0f ? 1.0f : -1.0f;
    return sign * dist;
  }

 private:
  static float DistSqPointBox(const Vec3& p, const Vec3& bmin, const Vec3& bmax) {
    float dx = 0.0f;
    float dy = 0.0f;
    float dz = 0.0f;
    if (p.x < bmin.x) dx = p.x - bmin.x;
    else if (p.x > bmax.x) dx = p.x - bmax.x;
    if (p.y < bmin.y) dy = p.y - bmin.y;
    else if (p.y > bmax.y) dy = p.y - bmax.y;
    if (p.z < bmin.z) dz = p.z - bmin.z;
    else if (p.z > bmax.z) dz = p.z - bmax.z;
    return dx * dx + dy * dy + dz * dz;
  }

  int BuildNode(int start, int end) {
    const int index = static_cast<int>(nodes_.size());
    nodes_.push_back(BvhNode{});
    BvhNode node;
    node.start = start;
    node.count = end - start;
    Vec3 bmin = tris_[order_[start]].a;
    Vec3 bmax = bmin;
    Vec3 centroidMin = tris_[order_[start]].a;
    Vec3 centroidMax = centroidMin;
    for (int i = start; i < end; ++i) {
      const TriData& t = tris_[order_[i]];
      bmin = MinVec(bmin, MinVec(t.a, MinVec(t.b, t.c)));
      bmax = MaxVec(bmax, MaxVec(t.a, MaxVec(t.b, t.c)));
      const Vec3 centroid = (t.a + t.b + t.c) / 3.0f;
      centroidMin = MinVec(centroidMin, centroid);
      centroidMax = MaxVec(centroidMax, centroid);
    }
    node.bmin = bmin;
    node.bmax = bmax;
    if (end - start <= 4) {
      nodes_[index] = node;
      return index;
    }
    const Vec3 extent = centroidMax - centroidMin;
    int axis = 0;
    if (extent.y > extent.x && extent.y >= extent.z) axis = 1;
    else if (extent.z > extent.x && extent.z > extent.y) axis = 2;
    const int mid = (start + end) / 2;
    std::nth_element(order_.begin() + start, order_.begin() + mid, order_.begin() + end,
                     [&](int lhs, int rhs) {
                       const TriData& a = tris_[lhs];
                       const TriData& b = tris_[rhs];
                       const float ca = (a.a[axis] + a.b[axis] + a.c[axis]) / 3.0f;
                       const float cb = (b.a[axis] + b.b[axis] + b.c[axis]) / 3.0f;
                       return ca < cb;
                     });
    const int left = BuildNode(start, mid);
    const int right = BuildNode(mid, end);
    node.left = left;
    node.right = right;
    nodes_[index] = node;
    return index;
  }

  void ClosestPointOnTriangleWithPoint(const Vec3& p, const TriData& t, float bestSq, Vec3* out) const {
    // bestSq already stores the squared distance computed by ClosestPointOnTriangle.
    // Recompute the point with the same region logic so the query only pays for
    // the winning triangle once.
    const Vec3 ab = t.b - t.a;
    const Vec3 ac = t.c - t.a;
    const Vec3 ap = p - t.a;
    const float d1 = Dot(ab, ap);
    const float d2 = Dot(ac, ap);
    if (d1 <= 0.0f && d2 <= 0.0f) {
      *out = t.a;
      return;
    }
    const Vec3 bp = p - t.b;
    const float d3 = Dot(ab, bp);
    const float d4 = Dot(ac, bp);
    if (d3 >= 0.0f && d4 <= d3) {
      *out = t.b;
      return;
    }
    const float vc = d1 * d4 - d3 * d2;
    if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f) {
      const float denom = d1 - d3;
      *out = t.a + ab * (denom > 1.0e-12f ? d1 / denom : 0.0f);
      return;
    }
    const Vec3 cp = p - t.c;
    const float d5 = Dot(ab, cp);
    const float d6 = Dot(ac, cp);
    if (d6 >= 0.0f && d5 <= d6) {
      *out = t.c;
      return;
    }
    const float vb = d5 * d2 - d1 * d6;
    if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f) {
      const float denom = d2 - d6;
      *out = t.a + ac * (denom > 1.0e-12f ? d2 / denom : 0.0f);
      return;
    }
    const float va = d3 * d6 - d5 * d4;
    if (va <= 0.0f && (d4 - d3) >= 0.0f && (d5 - d6) >= 0.0f) {
      const float denom = (d4 - d3) + (d5 - d6);
      *out = t.b + (t.c - t.b) * (denom > 1.0e-12f ? (d4 - d3) / denom : 0.0f);
      return;
    }
    const float denom = va + vb + vc;
    if (denom <= 1.0e-12f) {
      *out = t.a;
      return;
    }
    const float v = vb / denom;
    const float w = vc / denom;
    *out = t.a + ab * v + ac * w;
    (void)bestSq;
  }

  void Closestrec(int nodeIndex, const Vec3& p, float& bestSq, int& bestTri, int& bestFeature) const {
    const BvhNode& node = nodes_[nodeIndex];
    if (DistSqPointBox(p, node.bmin, node.bmax) >= bestSq) return;
    if (node.Leaf()) {
      for (int i = node.start; i < node.start + node.count; ++i) {
        const int triIndex = order_[i];
        int feature = 6;
        const float sq = ClosestPointOnTriangle(p, tris_[triIndex], &feature);
        if (sq < bestSq) {
          bestSq = sq;
          bestTri = triIndex;
          bestFeature = feature;
        }
      }
      return;
    }
    const float dl = DistSqPointBox(p, nodes_[node.left].bmin, nodes_[node.left].bmax);
    const float dr = DistSqPointBox(p, nodes_[node.right].bmin, nodes_[node.right].bmax);
    if (dl < dr) {
      Closestrec(node.left, p, bestSq, bestTri, bestFeature);
      Closestrec(node.right, p, bestSq, bestTri, bestFeature);
    } else {
      Closestrec(node.right, p, bestSq, bestTri, bestFeature);
      Closestrec(node.left, p, bestSq, bestTri, bestFeature);
    }
  }

  std::vector<TriData> tris_;
  std::vector<int> order_;
  std::vector<BvhNode> nodes_;
  int root_ = -1;
};

}  // namespace

std::vector<Vec3> ComputeVertexNormals(const Mesh& mesh) {
  std::vector<Vec3> normals(mesh.positions.size(), Vec3{0.0f, 0.0f, 0.0f});
  const int vertCount = mesh.VertexCount();
  for (int f = 0; f < mesh.FaceCount(); ++f) {
    const auto tris = TriangulateFace(mesh, f);
    for (const auto& tri : tris) {
      const int a = tri[0];
      const int b = tri[1];
      const int c = tri[2];
      if (a < 0 || b < 0 || c < 0 || a >= vertCount || b >= vertCount || c >= vertCount) continue;
      const Vec3 n = Cross(mesh.positions[b] - mesh.positions[a], mesh.positions[c] - mesh.positions[a]);
      normals[a] += n;
      normals[b] += n;
      normals[c] += n;
    }
  }
  for (Vec3& n : normals) {
    const float lenSq = LengthSq(n);
    if (lenSq > 1.0e-14f) n = n / std::sqrt(lenSq);
    else n = Vec3{0.0f, 0.0f, 0.0f};
  }
  return normals;
}

bool ApplySculptBrush(Mesh& mesh, int brush, const Vec3& center, const Vec3& normalIn, float radius,
                      float strengthIn, bool subtract, const Vec3& delta) {
  if (mesh.Empty() || radius <= 1.0e-6f) return false;
  const float strength = Clamp(strengthIn, 0.0f, 1.0f);
  if (strength <= 1.0e-5f) return false;
  const float sign = subtract ? -1.0f : 1.0f;
  const Vec3 normal = LengthSq(normalIn) > 1.0e-10f ? Normalize(normalIn) : Vec3{0.0f, 1.0f, 0.0f};
  const float radiusSq = radius * radius;
  const int brushValue = brush;
  if (brushValue == static_cast<int>(SculptBrush::Grab)) {
    if (LengthSq(delta) < 1.0e-12f) return false;
    bool moved = false;
    for (Vec3& p : mesh.positions) {
      const float w = SculptFalloff(Length(p - center), radius);
      if (w <= 0.0f) continue;
      p += delta * w;
      moved = true;
    }
    return moved;
  }

  const std::vector<Vec3> normals = ComputeVertexNormals(mesh);
  std::vector<int> neighbors;
  std::vector<int> neighborStart;
  const std::vector<Vec3> base = mesh.positions;
  if (brushValue == static_cast<int>(SculptBrush::Smooth)) {
    const Topology topo = BuildTopology(mesh);
    // Build per-vertex adjacency compactly.
    std::vector<int> counts(mesh.VertexCount(), 0);
    for (const Edge& e : topo.edges) {
      if (e.a >= 0 && e.b >= 0 && e.a < mesh.VertexCount() && e.b < mesh.VertexCount()) {
        counts[e.a]++;
        counts[e.b]++;
      }
    }
    neighborStart.assign(mesh.VertexCount() + 1, 0);
    for (int v = 0; v < mesh.VertexCount(); ++v) neighborStart[v + 1] = neighborStart[v] + counts[v];
    neighbors.resize(neighborStart.back());
    std::vector<int> cursor(neighborStart.begin(), neighborStart.end() - 1);
    for (const Edge& e : topo.edges) {
      if (e.a < 0 || e.b < 0 || e.a >= mesh.VertexCount() || e.b >= mesh.VertexCount()) continue;
      neighbors[cursor[e.a]++] = e.b;
      neighbors[cursor[e.b]++] = e.a;
    }
  }

  bool moved = false;
  for (int v = 0; v < mesh.VertexCount(); ++v) {
    const Vec3 p = base[v];
    const float distSq = LengthSq(p - center);
    if (distSq >= radiusSq) continue;
    const float w = SculptFalloff(std::sqrt(distSq), radius);
    if (w <= 0.0f) continue;
    Vec3 next = p;
    switch (brushValue) {
      case static_cast<int>(SculptBrush::Draw): {
        const Vec3 n = LengthSq(normals[v]) > 0.25f ? normals[v] : normal;
        next = p + n * (sign * strength * radius * 0.12f * w);
        break;
      }
      case static_cast<int>(SculptBrush::Inflate): {
        const Vec3 n = LengthSq(normals[v]) > 0.25f ? normals[v] : normal;
        next = p + n * (sign * strength * radius * 0.10f * w);
        break;
      }
      case static_cast<int>(SculptBrush::Smooth): {
        const int begin = neighborStart[v];
        const int end = neighborStart[v + 1];
        if (end > begin) {
          Vec3 sum{0.0f, 0.0f, 0.0f};
          for (int i = begin; i < end; ++i) sum += base[neighbors[i]];
          const Vec3 avg = sum / static_cast<float>(end - begin);
          if (subtract) next = p + (p - avg) * (strength * 0.25f * w);
          else next = p + (avg - p) * (Clamp(strength * 0.65f * w, 0.0f, 1.0f));
        }
        break;
      }
      case static_cast<int>(SculptBrush::Flatten): {
        const float h = Dot(p - center, normal);
        next = p - normal * (h * strength * 0.6f * w);
        break;
      }
      case static_cast<int>(SculptBrush::Pinch): {
        const Vec3 toCenter = center - p;
        const Vec3 tangent = toCenter - normal * Dot(toCenter, normal);
        next = p + tangent * (sign * strength * 0.35f * w);
        break;
      }
      case static_cast<int>(SculptBrush::Twist): {
        const float angle = sign * strength * 0.35f * w;
        next = RotateAroundAxis(p, center, normal, angle);
        break;
      }
      case static_cast<int>(SculptBrush::Clay): {
        const float target = sign * strength * radius * 0.15f;
        const float h = Dot(p - center, normal);
        const float limit = radius * 0.15f * strength;
        const float deltaH = Clamp(target - h, -limit, limit) * w * 0.6f;
        next = p + normal * deltaH;
        break;
      }
      default:
        break;
    }
    if (LengthSq(next - p) > 1.0e-16f) {
      mesh.positions[v] = next;
      moved = true;
    }
  }
  return moved;
}

Mesh VoxelRemeshMesh(const Mesh& mesh, float voxelSize) {
  if (mesh.Empty()) return Mesh{};
  const Aabb bounds = MeshBounds(mesh);
  if (!bounds.valid) return Mesh{};
  std::vector<TriData> tris;
  std::vector<Vec3> vertexNormals(mesh.VertexCount(), Vec3{0.0f, 0.0f, 0.0f});
  std::unordered_map<uint64_t, Vec3> edgeNormals;
  Topology topo;
  (void)topo;
  for (int f = 0; f < mesh.FaceCount(); ++f) {
    const auto faceTris = TriangulateFace(mesh, f);
    for (const auto& tri : faceTris) {
      const int ia = tri[0];
      const int ib = tri[1];
      const int ic = tri[2];
      if (ia < 0 || ib < 0 || ic < 0 || ia >= mesh.VertexCount() || ib >= mesh.VertexCount() ||
          ic >= mesh.VertexCount())
        continue;
      TriData t;
      t.a = mesh.positions[ia];
      t.b = mesh.positions[ib];
      t.c = mesh.positions[ic];
      t.v[0] = ia;
      t.v[1] = ib;
      t.v[2] = ic;
      const Vec3 cross = Cross(t.b - t.a, t.c - t.a);
      const float area2 = Length(cross);
      if (area2 < 1.0e-10f) continue;
      t.normal = cross / area2;
      const Vec3& a = t.a;
      const Vec3& b = t.b;
      const Vec3& c = t.c;
      const Vec3 ab = Normalize(b - a);
      const Vec3 ac = Normalize(c - a);
      const Vec3 ba = -ab;
      const Vec3 bc = Normalize(c - b);
      const Vec3 ca = -ac;
      const Vec3 cb = -bc;
      const float angA = std::acos(Clamp(Dot(ab, ac), -1.0f, 1.0f));
      const float angB = std::acos(Clamp(Dot(ba, bc), -1.0f, 1.0f));
      const float angC = std::acos(Clamp(Dot(ca, cb), -1.0f, 1.0f));
      vertexNormals[ia] += t.normal * angA;
      vertexNormals[ib] += t.normal * angB;
      vertexNormals[ic] += t.normal * angC;
      edgeNormals[EdgeKey(ia, ib)] += t.normal;
      edgeNormals[EdgeKey(ib, ic)] += t.normal;
      edgeNormals[EdgeKey(ic, ia)] += t.normal;
      tris.push_back(t);
    }
  }
  if (tris.empty()) return Mesh{};
  for (Vec3& n : vertexNormals) {
    if (LengthSq(n) > 1.0e-12f) n = Normalize(n);
  }
  for (auto& entry : edgeNormals) {
    if (LengthSq(entry.second) > 1.0e-12f) entry.second = Normalize(entry.second);
  }

  const Vec3 extent = bounds.max - bounds.min;
  float cell = voxelSize;
  if (!(cell > 1.0e-5f)) cell = std::max(extent.x, std::max(extent.y, extent.z)) * 0.05f;
  if (!(cell > 1.0e-5f)) cell = 0.05f;
  int nx = 0;
  int ny = 0;
  int nz = 0;
  constexpr double kMaxCorners = 9.0e6;
  for (int attempt = 0; attempt < 12; ++attempt) {
    nx = std::max(1, static_cast<int>(std::ceil(extent.x / cell)) + 2);
    ny = std::max(1, static_cast<int>(std::ceil(extent.y / cell)) + 2);
    nz = std::max(1, static_cast<int>(std::ceil(extent.z / cell)) + 2);
    const double corners = static_cast<double>(nx + 1) * (ny + 1) * (nz + 1);
    if (corners <= kMaxCorners) break;
    cell *= 1.35f;
  }
  const Vec3 origin = bounds.min - Vec3{cell, cell, cell};
  const int nx1 = nx + 1;
  const int ny1 = ny + 1;
  const int nz1 = nz + 1;
  const size_t total = static_cast<size_t>(nx1) * static_cast<size_t>(ny1) * static_cast<size_t>(nz1);
  if (total > static_cast<size_t>(kMaxCorners) + 16) return Mesh{};
  std::vector<float> field(total);
  const MeshDistanceBvh bvh(std::move(tris));
  auto gridIndex = [&](int i, int j, int k) -> size_t {
    return static_cast<size_t>(i) + static_cast<size_t>(nx1) * (static_cast<size_t>(j) + static_cast<size_t>(ny1) * static_cast<size_t>(k));
  };
  for (int k = 0; k < nz1; ++k) {
    for (int j = 0; j < ny1; ++j) {
      for (int i = 0; i < nx1; ++i) {
        const Vec3 p{origin.x + static_cast<float>(i) * cell, origin.y + static_cast<float>(j) * cell,
                     origin.z + static_cast<float>(k) * cell};
        field[gridIndex(i, j, k)] = bvh.SignedDistance(p, vertexNormals, edgeNormals);
      }
    }
  }

  Mesh out;
  std::vector<int> cellVertex(static_cast<size_t>(nx) * ny * nz, -1);
  auto cellIndex = [&](int i, int j, int k) -> size_t {
    return static_cast<size_t>(i) + static_cast<size_t>(nx) * (static_cast<size_t>(j) + static_cast<size_t>(ny) * static_cast<size_t>(k));
  };
  static const int kOffsets[8][3] = {{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0},
                                     {0, 0, 1}, {1, 0, 1}, {1, 1, 1}, {0, 1, 1}};
  static const int kEdges[12][2] = {{0, 1}, {1, 2}, {2, 3}, {3, 0}, {4, 5}, {5, 6},
                                    {6, 7}, {7, 4}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
  for (int k = 0; k < nz; ++k) {
    for (int j = 0; j < ny; ++j) {
      for (int i = 0; i < nx; ++i) {
        float values[8];
        Vec3 corners[8];
        bool hasInside = false;
        bool hasOutside = false;
        for (int c = 0; c < 8; ++c) {
          const int ci = i + kOffsets[c][0];
          const int cj = j + kOffsets[c][1];
          const int ck = k + kOffsets[c][2];
          values[c] = field[gridIndex(ci, cj, ck)];
          corners[c] = Vec3{origin.x + static_cast<float>(ci) * cell, origin.y + static_cast<float>(cj) * cell,
                            origin.z + static_cast<float>(ck) * cell};
          if (values[c] < 0.0f) hasInside = true;
          else hasOutside = true;
        }
        if (!hasInside || !hasOutside) continue;
        Vec3 sum{0.0f, 0.0f, 0.0f};
        int crossings = 0;
        for (const auto& edge : kEdges) {
          const int a = edge[0];
          const int b = edge[1];
          const bool inA = values[a] < 0.0f;
          const bool inB = values[b] < 0.0f;
          if (inA == inB) continue;
          const float denom = values[a] - values[b];
          const float t = std::fabs(denom) > 1.0e-12f ? values[a] / denom : 0.5f;
          sum += corners[a] + (corners[b] - corners[a]) * Clamp(t, 0.0f, 1.0f);
          ++crossings;
        }
        if (crossings == 0) continue;
        cellVertex[cellIndex(i, j, k)] = out.VertexCount();
        out.positions.push_back(sum / static_cast<float>(crossings));
      }
    }
  }

  auto addQuad = [&](int c0, int c1, int c2, int c3, bool flip) {
    if (c0 < 0 || c1 < 0 || c2 < 0 || c3 < 0) return;
    Face face;
    if (flip) face.v = {c3, c2, c1, c0};
    else face.v = {c0, c1, c2, c3};
    out.faces.push_back(std::move(face));
  };

  // X edges.
  for (int k = 1; k < nz; ++k) {
    for (int j = 1; j < ny; ++j) {
      for (int i = 0; i < nx; ++i) {
        const float a = field[gridIndex(i, j, k)];
        const float b = field[gridIndex(i + 1, j, k)];
        if ((a < 0.0f) == (b < 0.0f)) continue;
        addQuad(static_cast<int>(cellVertex[cellIndex(i, j - 1, k - 1)]),
                static_cast<int>(cellVertex[cellIndex(i, j, k - 1)]),
                static_cast<int>(cellVertex[cellIndex(i, j, k)]),
                static_cast<int>(cellVertex[cellIndex(i, j - 1, k)]), !(a < 0.0f));
      }
    }
  }
  // Y edges.
  for (int k = 1; k < nz; ++k) {
    for (int j = 0; j < ny; ++j) {
      for (int i = 1; i < nx; ++i) {
        const float a = field[gridIndex(i, j, k)];
        const float b = field[gridIndex(i, j + 1, k)];
        if ((a < 0.0f) == (b < 0.0f)) continue;
        addQuad(static_cast<int>(cellVertex[cellIndex(i - 1, j, k - 1)]),
                static_cast<int>(cellVertex[cellIndex(i - 1, j, k)]),
                static_cast<int>(cellVertex[cellIndex(i, j, k)]),
                static_cast<int>(cellVertex[cellIndex(i, j, k - 1)]), !(a < 0.0f));
      }
    }
  }
  // Z edges.
  for (int k = 0; k < nz; ++k) {
    for (int j = 1; j < ny; ++j) {
      for (int i = 1; i < nx; ++i) {
        const float a = field[gridIndex(i, j, k)];
        const float b = field[gridIndex(i, j, k + 1)];
        if ((a < 0.0f) == (b < 0.0f)) continue;
        addQuad(static_cast<int>(cellVertex[cellIndex(i - 1, j - 1, k)]),
                static_cast<int>(cellVertex[cellIndex(i, j - 1, k)]),
                static_cast<int>(cellVertex[cellIndex(i, j, k)]),
                static_cast<int>(cellVertex[cellIndex(i - 1, j, k)]), !(a < 0.0f));
      }
    }
  }
  CompactMesh(out);
  return out;
}

}  // namespace caligo
