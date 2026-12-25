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
  const int vertexCount = mesh.VertexCount();
  const bool maskBrush = brushValue == static_cast<int>(SculptBrush::Mask);
  if (maskBrush && mesh.mask.size() != mesh.positions.size()) {
    mesh.mask.assign(mesh.positions.size(), 0.0f);
  }
  const bool hasMask = !maskBrush && mesh.mask.size() == mesh.positions.size();
  if (brushValue == static_cast<int>(SculptBrush::Grab)) {
    if (LengthSq(delta) < 1.0e-12f) return false;
    bool moved = false;
    for (int v = 0; v < vertexCount; ++v) {
      if (hasMask && mesh.mask[static_cast<size_t>(v)] >= 0.999f) continue;
      const float w = SculptFalloff(Length(mesh.positions[static_cast<size_t>(v)] - center), radius);
      if (w <= 0.0f) continue;
      const float maskScale = hasMask ? Clamp(1.0f - mesh.mask[static_cast<size_t>(v)], 0.0f, 1.0f) : 1.0f;
      mesh.positions[static_cast<size_t>(v)] += delta * (w * maskScale);
      moved = true;
    }
    return moved;
  }
  if (maskBrush) {
    bool moved = false;
    for (int v = 0; v < vertexCount; ++v) {
      const float w = SculptFalloff(Length(mesh.positions[static_cast<size_t>(v)] - center), radius);
      if (w <= 0.0f) continue;
      const float value = Clamp(mesh.mask[static_cast<size_t>(v)] + sign * strength * 0.35f * w, 0.0f, 1.0f);
      if (std::fabs(value - mesh.mask[static_cast<size_t>(v)]) > 1.0e-5f) {
        mesh.mask[static_cast<size_t>(v)] = value;
        moved = true;
      }
    }
    return moved;
  }

  const std::vector<Vec3> normals = ComputeVertexNormals(mesh);
  std::vector<int> neighbors;
  std::vector<int> neighborStart;
  const std::vector<Vec3> base = mesh.positions;
  if (brushValue == static_cast<int>(SculptBrush::Smooth)) {
    const Topology topo = BuildTopology(mesh);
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
  for (int v = 0; v < vertexCount; ++v) {
    if (hasMask && mesh.mask[static_cast<size_t>(v)] >= 0.999f) continue;
    const Vec3 p = base[v];
    const float distSq = LengthSq(p - center);
    if (distSq >= radiusSq) continue;
    const float w = SculptFalloff(std::sqrt(distSq), radius);
    if (w <= 0.0f) continue;
    const float maskScale = hasMask ? Clamp(1.0f - mesh.mask[static_cast<size_t>(v)], 0.0f, 1.0f) : 1.0f;
    const float localStrength = strength * maskScale;
    Vec3 next = p;
    switch (brushValue) {
      case static_cast<int>(SculptBrush::Draw): {
        const Vec3 n = LengthSq(normals[v]) > 0.25f ? normals[v] : normal;
        next = p + n * (sign * localStrength * radius * 0.12f * w);
        break;
      }
      case static_cast<int>(SculptBrush::Inflate): {
        const Vec3 n = LengthSq(normals[v]) > 0.25f ? normals[v] : normal;
        next = p + n * (sign * localStrength * radius * 0.10f * w);
        break;
      }
      case static_cast<int>(SculptBrush::Smooth): {
        const int begin = neighborStart[v];
        const int end = neighborStart[v + 1];
        if (end > begin) {
          Vec3 sum{0.0f, 0.0f, 0.0f};
          for (int i = begin; i < end; ++i) sum += base[neighbors[i]];
          const Vec3 avg = sum / static_cast<float>(end - begin);
          if (subtract) next = p + (p - avg) * (localStrength * 0.25f * w);
          else next = p + (avg - p) * (Clamp(localStrength * 0.65f * w, 0.0f, 1.0f));
        }
        break;
      }
      case static_cast<int>(SculptBrush::Flatten): {
        const float h = Dot(p - center, normal);
        next = p - normal * (h * localStrength * 0.6f * w);
        break;
      }
      case static_cast<int>(SculptBrush::Pinch): {
        const Vec3 toCenter = center - p;
        const Vec3 tangent = toCenter - normal * Dot(toCenter, normal);
        next = p + tangent * (sign * localStrength * 0.35f * w);
        break;
      }
      case static_cast<int>(SculptBrush::Twist): {
        const float angle = sign * localStrength * 0.35f * w;
        next = RotateAroundAxis(p, center, normal, angle);
        break;
      }
      case static_cast<int>(SculptBrush::Clay): {
        const float target = sign * localStrength * radius * 0.15f;
        const float h = Dot(p - center, normal);
        const float limit = radius * 0.15f * localStrength;
        const float deltaH = Clamp(target - h, -limit, limit) * w * 0.6f;
        next = p + normal * deltaH;
        break;
      }
      case static_cast<int>(SculptBrush::Crease): {
        const Vec3 n = LengthSq(normals[v]) > 0.25f ? normals[v] : normal;
        next = p - n * (sign * localStrength * radius * 0.17f * w * w);
        break;
      }
      case static_cast<int>(SculptBrush::Fold): {
        const Vec3 n = LengthSq(normals[v]) > 0.25f ? normals[v] : normal;
        const Vec3 toCenter = center - p;
        const Vec3 tangent = toCenter - n * Dot(toCenter, n);
        next = p + n * (sign * localStrength * radius * 0.14f * w) +
               tangent * (sign * localStrength * 0.30f * w * w);
        break;
      }
      case static_cast<int>(SculptBrush::Stretch): {
        const Vec3 n = LengthSq(normals[v]) > 0.25f ? normals[v] : normal;
        const Vec3 radial = p - center;
        const Vec3 tangent = radial - n * Dot(radial, n);
        next = p + tangent * (sign * localStrength * 0.45f * w);
        break;
      }
      case static_cast<int>(SculptBrush::Pattern): {
        const Vec3 n = LengthSq(normals[v]) > 0.25f ? normals[v] : normal;
        Vec3 tangent = Cross(n, Vec3{0.0f, 1.0f, 0.0f});
        if (LengthSq(tangent) < 1.0e-6f) tangent = Cross(n, Vec3{1.0f, 0.0f, 0.0f});
        tangent = Normalize(tangent);
        const float phase = Dot(p - center, tangent) / std::max(radius, 1.0e-5f) * kPi * 6.0f;
        next = p + n * (sign * localStrength * radius * 0.08f * w * std::sin(phase));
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

namespace {

void ClampGridRange(const SculptAccel& accel, const Vec3& center, float radius, int outMin[3], int outMax[3]) {
  const float pad = radius + accel.cell;
  const float lo[3] = {center.x - pad, center.y - pad, center.z - pad};
  const float hi[3] = {center.x + pad, center.y + pad, center.z + pad};
  const int dims[3] = {accel.nx, accel.ny, accel.nz};
  for (int axis = 0; axis < 3; ++axis) {
    const float g0 = accel.gmin[axis];
    int a = static_cast<int>(std::floor((lo[axis] - g0) / accel.cell));
    int b = static_cast<int>(std::floor((hi[axis] - g0) / accel.cell));
    if (a < 0) a = 0;
    if (b >= dims[axis]) b = dims[axis] - 1;
    if (a > b) {
      outMin[axis] = 0;
      outMax[axis] = -1;
    } else {
      outMin[axis] = a;
      outMax[axis] = b;
    }
  }
}

}  // namespace

void GatherNearbyVertices(const SculptAccel& accel, const Vec3& center, float radius, std::vector<int>& out) {
  out.clear();
  if (!accel.valid || accel.cell <= 1.0e-9f || accel.cellStart.size() < 2) return;
  int lo[3];
  int hi[3];
  ClampGridRange(accel, center, radius, lo, hi);
  if (lo[0] > hi[0] || lo[1] > hi[1] || lo[2] > hi[2]) return;
  for (int z = lo[2]; z <= hi[2]; ++z) {
    for (int y = lo[1]; y <= hi[1]; ++y) {
      const int row = accel.nx * (y + accel.ny * z);
      for (int x = lo[0]; x <= hi[0]; ++x) {
        const int c = row + x;
        if (c < 0 || c + 1 >= static_cast<int>(accel.cellStart.size())) continue;
        for (int k = accel.cellStart[c]; k < accel.cellStart[c + 1]; ++k) out.push_back(accel.cellVerts[k]);
      }
    }
  }
}

namespace {

int CellCoord(float value, float minValue, float cell, int dim) {
  int c = static_cast<int>(std::floor((value - minValue) / cell));
  if (c < 0) c = 0;
  if (c >= dim) c = dim - 1;
  return c;
}

int BuildBvhNode(SculptAccel& accel, const Mesh& mesh, int start, int end, int parent) {
  const int index = static_cast<int>(accel.nodes.size());
  accel.nodes.push_back(SculptBvhNode{});
  SculptBvhNode node;
  node.parent = parent;
  node.start = start;
  node.count = end - start;
  auto triBounds = [&](const SculptTri& t, Vec3& mn, Vec3& mx) {
    const Vec3& a = mesh.positions[t.a];
    const Vec3& b = mesh.positions[t.b];
    const Vec3& c = mesh.positions[t.c];
    mn = MinVec(a, MinVec(b, c));
    mx = MaxVec(a, MaxVec(b, c));
  };
  Vec3 bmin;
  Vec3 bmax;
  Vec3 cmin;
  Vec3 cmax;
  for (int i = start; i < end; ++i) {
    const SculptTri& t = accel.tris[static_cast<size_t>(accel.triOrder[static_cast<size_t>(i)])];
    Vec3 mn;
    Vec3 mx;
    triBounds(t, mn, mx);
    if (i == start) {
      bmin = mn;
      bmax = mx;
      cmin = (mn + mx) * 0.5f;
      cmax = cmin;
    } else {
      bmin = MinVec(bmin, mn);
      bmax = MaxVec(bmax, mx);
      const Vec3 center = (mn + mx) * 0.5f;
      cmin = MinVec(cmin, center);
      cmax = MaxVec(cmax, center);
    }
  }
  node.bmin = bmin;
  node.bmax = bmax;
  if (end - start <= 4) {
    for (int i = start; i < end; ++i) {
      accel.triLeaf[static_cast<size_t>(accel.triOrder[static_cast<size_t>(i)])] = index;
    }
    accel.nodes[static_cast<size_t>(index)] = node;
    return index;
  }
  const Vec3 extent = cmax - cmin;
  int axis = 0;
  if (extent.y > extent.x && extent.y >= extent.z) axis = 1;
  else if (extent.z > extent.x && extent.z > extent.y) axis = 2;
  const int mid = (start + end) / 2;
  std::nth_element(accel.triOrder.begin() + start, accel.triOrder.begin() + mid, accel.triOrder.begin() + end,
                   [&](int lhs, int rhs) {
                     const SculptTri& a = accel.tris[static_cast<size_t>(lhs)];
                     const SculptTri& b = accel.tris[static_cast<size_t>(rhs)];
                     const float ca = (mesh.positions[a.a][axis] + mesh.positions[a.b][axis] + mesh.positions[a.c][axis]);
                     const float cb = (mesh.positions[b.a][axis] + mesh.positions[b.b][axis] + mesh.positions[b.c][axis]);
                     return ca < cb;
                   });
  const int left = BuildBvhNode(accel, mesh, start, mid, index);
  const int right = BuildBvhNode(accel, mesh, mid, end, index);
  node.left = left;
  node.right = right;
  accel.nodes[static_cast<size_t>(index)] = node;
  return index;
}

bool RayBox(const Vec3& origin, const Vec3& invDir, const Vec3& bmin, const Vec3& bmax, float maxT) {
  float t0 = 0.0f;
  float t1 = maxT;
  for (int axis = 0; axis < 3; ++axis) {
    const float o = origin[axis];
    const float d = invDir[axis];
    if (std::fabs(d) < 1.0e-12f) {
      if (o < bmin[axis] || o > bmax[axis]) return false;
      continue;
    }
    float ta = (bmin[axis] - o) * d;
    float tb = (bmax[axis] - o) * d;
    if (ta > tb) std::swap(ta, tb);
    if (ta > t0) t0 = ta;
    if (tb < t1) t1 = tb;
    if (t0 > t1) return false;
  }
  return true;
}

}  // namespace

void BuildSculptAccel(const Mesh& mesh, SculptAccel& accel) {
  const int vertexCount = mesh.VertexCount();
  const int faceCount = mesh.FaceCount();
  accel = SculptAccel{};
  accel.faceStart.assign(static_cast<size_t>(vertexCount) + 1, 0);
  for (const Face& face : mesh.faces) {
    for (int v : face.v) {
      if (v >= 0 && v < vertexCount) accel.faceStart[static_cast<size_t>(v) + 1]++;
    }
  }
  for (int v = 0; v < vertexCount; ++v) {
    accel.faceStart[static_cast<size_t>(v) + 1] += accel.faceStart[static_cast<size_t>(v)];
  }
  accel.vertFaces.resize(accel.faceStart.back());
  std::vector<int> cursor(accel.faceStart.begin(), accel.faceStart.end() - 1);
  for (int f = 0; f < faceCount; ++f) {
    for (int v : mesh.faces[static_cast<size_t>(f)].v) {
      if (v >= 0 && v < vertexCount) accel.vertFaces[static_cast<size_t>(cursor[static_cast<size_t>(v)]++)] = f;
    }
  }

  const Aabb bounds = MeshBounds(mesh);
  if (bounds.valid && vertexCount > 0) {
    accel.gmin = bounds.min;
    accel.gmax = bounds.max;
    const Vec3 ext = bounds.max - bounds.min;
    const float maxExt = std::max(ext.x, std::max(ext.y, ext.z));
    if (maxExt > 1.0e-8f) {
      const int dim = std::max(4, std::min(96, static_cast<int>(std::ceil(std::cbrt(static_cast<double>(vertexCount) / 3.0)))));
      accel.cell = std::max(maxExt / static_cast<float>(dim), maxExt * 1.0e-6f);
      accel.nx = std::max(1, std::min(128, static_cast<int>(std::floor(ext.x / accel.cell)) + 1));
      accel.ny = std::max(1, std::min(128, static_cast<int>(std::floor(ext.y / accel.cell)) + 1));
      accel.nz = std::max(1, std::min(128, static_cast<int>(std::floor(ext.z / accel.cell)) + 1));
      const size_t cells = static_cast<size_t>(accel.nx) * static_cast<size_t>(accel.ny) * static_cast<size_t>(accel.nz);
      accel.cellStart.assign(cells + 1, 0);
      std::vector<int> cellOf(static_cast<size_t>(vertexCount), 0);
      for (int v = 0; v < vertexCount; ++v) {
        const Vec3& p = mesh.positions[static_cast<size_t>(v)];
        const int ix = CellCoord(p.x, accel.gmin.x, accel.cell, accel.nx);
        const int iy = CellCoord(p.y, accel.gmin.y, accel.cell, accel.ny);
        const int iz = CellCoord(p.z, accel.gmin.z, accel.cell, accel.nz);
        const int c = ix + accel.nx * (iy + accel.ny * iz);
        cellOf[static_cast<size_t>(v)] = c;
        accel.cellStart[static_cast<size_t>(c) + 1]++;
      }
      for (size_t c = 0; c < cells; ++c) accel.cellStart[c + 1] += accel.cellStart[c];
      accel.cellVerts.resize(static_cast<size_t>(vertexCount));
      std::vector<int> fill(accel.cellStart.begin(), accel.cellStart.end() - 1);
      for (int v = 0; v < vertexCount; ++v) {
        const int c = cellOf[static_cast<size_t>(v)];
        accel.cellVerts[static_cast<size_t>(fill[static_cast<size_t>(c)]++)] = v;
      }
    }
  }

  accel.faceTriStart.assign(static_cast<size_t>(faceCount) + 1, 0);
  for (int f = 0; f < faceCount; ++f) {
    accel.faceTriStart[static_cast<size_t>(f)] = static_cast<int>(accel.tris.size());
    const auto faceTris = TriangulateFace(mesh, f);
    for (const auto& tri : faceTris) {
      if (tri[0] < 0 || tri[1] < 0 || tri[2] < 0 || tri[0] >= vertexCount || tri[1] >= vertexCount ||
          tri[2] >= vertexCount) {
        continue;
      }
      accel.tris.push_back(SculptTri{tri[0], tri[1], tri[2], f});
    }
  }
  accel.faceTriStart[static_cast<size_t>(faceCount)] = static_cast<int>(accel.tris.size());
  accel.triOrder.resize(accel.tris.size());
  for (int i = 0; i < static_cast<int>(accel.triOrder.size()); ++i) accel.triOrder[static_cast<size_t>(i)] = i;
  accel.triLeaf.assign(accel.tris.size(), -1);
  if (!accel.tris.empty()) {
    accel.nodes.reserve(accel.tris.size() * 2);
    accel.root = BuildBvhNode(accel, mesh, 0, static_cast<int>(accel.tris.size()), -1);
  }
  accel.valid = true;
}

void BuildPickAccel(const Mesh& mesh, SculptAccel& accel) {
  const int vertexCount = mesh.VertexCount();
  const int faceCount = mesh.FaceCount();
  accel = SculptAccel{};
  accel.faceTriStart.assign(static_cast<size_t>(faceCount) + 1, 0);
  for (int f = 0; f < faceCount; ++f) {
    accel.faceTriStart[static_cast<size_t>(f)] = static_cast<int>(accel.tris.size());
    const auto faceTris = TriangulateFace(mesh, f);
    for (const auto& tri : faceTris) {
      if (tri[0] < 0 || tri[1] < 0 || tri[2] < 0 || tri[0] >= vertexCount || tri[1] >= vertexCount ||
          tri[2] >= vertexCount) {
        continue;
      }
      accel.tris.push_back(SculptTri{tri[0], tri[1], tri[2], f});
    }
  }
  accel.faceTriStart[static_cast<size_t>(faceCount)] = static_cast<int>(accel.tris.size());
  accel.triOrder.resize(accel.tris.size());
  for (int i = 0; i < static_cast<int>(accel.triOrder.size()); ++i) accel.triOrder[static_cast<size_t>(i)] = i;
  accel.triLeaf.assign(accel.tris.size(), -1);
  if (!accel.tris.empty()) {
    accel.nodes.reserve(accel.tris.size() * 2);
    accel.root = BuildBvhNode(accel, mesh, 0, static_cast<int>(accel.tris.size()), -1);
  }
  accel.valid = true;
}

int DynamicSubdivideMesh(Mesh& mesh, const Vec3& center, float radius, float maxEdge, int passes) {
  if (mesh.faces.empty() || radius <= 1.0e-6f || maxEdge <= 1.0e-6f || passes <= 0) return 0;
  const float radiusSq = radius * radius;
  const float maxEdgeSq = maxEdge * maxEdge;
  const size_t originalVerts = mesh.positions.size();
  int added = 0;
  bool any = false;
  for (int pass = 0; pass < passes; ++pass) {
    std::vector<Face> nextFaces;
    nextFaces.reserve(mesh.faces.size() + mesh.faces.size() / 4);
    bool passChanged = false;
    for (size_t fi = 0; fi < mesh.faces.size(); ++fi) {
      const Face& face = mesh.faces[fi];
      if (face.v.size() != 3) {
        nextFaces.push_back(face);
        continue;
      }
      const int a = face.v[0];
      const int b = face.v[1];
      const int c = face.v[2];
      if (a < 0 || b < 0 || c < 0 || a >= mesh.VertexCount() || b >= mesh.VertexCount() ||
          c >= mesh.VertexCount()) {
        nextFaces.push_back(face);
        continue;
      }
      const Vec3& pa = mesh.positions[static_cast<size_t>(a)];
      const Vec3& pb = mesh.positions[static_cast<size_t>(b)];
      const Vec3& pc = mesh.positions[static_cast<size_t>(c)];
      const Vec3 centroid = (pa + pb + pc) / 3.0f;
      if (LengthSq(centroid - center) > radiusSq) {
        nextFaces.push_back(face);
        continue;
      }
      const float ab = LengthSq(pb - pa);
      const float bc = LengthSq(pc - pb);
      const float ca = LengthSq(pa - pc);
      int e0 = a;
      int e1 = b;
      int opp = c;
      float longest = ab;
      if (bc > longest) {
        longest = bc;
        e0 = b;
        e1 = c;
        opp = a;
      }
      if (ca > longest) {
        longest = ca;
        e0 = c;
        e1 = a;
        opp = b;
      }
      if (longest <= maxEdgeSq) {
        nextFaces.push_back(face);
        continue;
      }
      const int m = static_cast<int>(mesh.positions.size());
      mesh.positions.push_back((mesh.positions[static_cast<size_t>(e0)] +
                                mesh.positions[static_cast<size_t>(e1)]) * 0.5f);
      if (!mesh.mask.empty() && mesh.mask.size() >= originalVerts) {
        const float ma = mesh.mask[static_cast<size_t>(e0)];
        const float mb = mesh.mask[static_cast<size_t>(e1)];
        mesh.mask.push_back((ma + mb) * 0.5f);
      }
      for (VertexGroup& group : mesh.vertexGroups) {
        if (group.weights.size() < originalVerts) continue;
        const float wa = group.weights[static_cast<size_t>(e0)];
        const float wb = group.weights[static_cast<size_t>(e1)];
        group.weights.push_back((wa + wb) * 0.5f);
      }
      nextFaces.push_back(Face{{e0, m, opp}});
      nextFaces.push_back(Face{{m, e1, opp}});
      passChanged = true;
      any = true;
      added++;
    }
    if (!mesh.faceMaterial.empty() && mesh.faceMaterial.size() == mesh.faces.size()) {
      // Rebuild the material array alongside the new faces in a second pass over the same rules.
      std::vector<uint16_t> nextMat;
      nextMat.reserve(nextFaces.size());
      size_t outIndex = 0;
      for (size_t fi = 0; fi < mesh.faces.size(); ++fi) {
        const Face& face = mesh.faces[fi];
        size_t produced = 1;
        if (face.v.size() == 3) {
          const int a = face.v[0];
          const int b = face.v[1];
          const int c = face.v[2];
          if (a >= 0 && b >= 0 && c >= 0 && a < mesh.VertexCount() && b < mesh.VertexCount() && c < mesh.VertexCount()) {
            const Vec3& pa = mesh.positions[static_cast<size_t>(a)];
            const Vec3& pb = mesh.positions[static_cast<size_t>(b)];
            const Vec3& pc = mesh.positions[static_cast<size_t>(c)];
            const Vec3 centroid = (pa + pb + pc) / 3.0f;
            if (LengthSq(centroid - center) <= radiusSq) {
              const float ab = LengthSq(pb - pa);
              const float bc = LengthSq(pc - pb);
              const float ca = LengthSq(pa - pc);
              if (std::max(ab, std::max(bc, ca)) > maxEdgeSq) produced = 2;
            }
          }
        }
        for (size_t k = 0; k < produced && outIndex < nextFaces.size(); ++k) {
          nextMat.push_back(mesh.faceMaterial[fi]);
          ++outIndex;
        }
      }
      if (nextMat.size() == nextFaces.size()) mesh.faceMaterial.swap(nextMat);
      else mesh.faceMaterial.clear();
    }
    mesh.faces.swap(nextFaces);
    if (!passChanged) break;
  }
  if (!any) return 0;
  mesh.cornerUV.clear();
  mesh.cornerColor.clear();
  mesh.cornerNormal.clear();
  mesh.edgeAttributes.clear();
  SyncMeshAttributes(mesh);
  return added;
}

void RefitSculptAccel(const Mesh& mesh, SculptAccel& accel, const std::vector<int>& movedVerts) {
  if (!accel.valid || accel.root < 0 || movedVerts.empty()) return;
  std::vector<int> dirtyLeaves;
  for (int v : movedVerts) {
    if (v < 0 || v + 1 >= static_cast<int>(accel.faceStart.size())) continue;
    for (int i = accel.faceStart[static_cast<size_t>(v)]; i < accel.faceStart[static_cast<size_t>(v) + 1]; ++i) {
      const int f = accel.vertFaces[static_cast<size_t>(i)];
      if (f < 0 || f + 1 >= static_cast<int>(accel.faceTriStart.size())) continue;
      for (int t = accel.faceTriStart[static_cast<size_t>(f)]; t < accel.faceTriStart[static_cast<size_t>(f) + 1]; ++t) {
        if (t >= 0 && t < static_cast<int>(accel.triLeaf.size())) {
          const int leaf = accel.triLeaf[static_cast<size_t>(t)];
          if (leaf >= 0) dirtyLeaves.push_back(leaf);
        }
      }
    }
  }
  if (dirtyLeaves.empty()) return;
  std::sort(dirtyLeaves.begin(), dirtyLeaves.end());
  dirtyLeaves.erase(std::unique(dirtyLeaves.begin(), dirtyLeaves.end()), dirtyLeaves.end());
  auto triBounds = [&](const SculptTri& t, Vec3& mn, Vec3& mx) {
    const Vec3& a = mesh.positions[static_cast<size_t>(t.a)];
    const Vec3& b = mesh.positions[static_cast<size_t>(t.b)];
    const Vec3& c = mesh.positions[static_cast<size_t>(t.c)];
    mn = MinVec(a, MinVec(b, c));
    mx = MaxVec(a, MaxVec(b, c));
  };
  std::vector<int> parents;
  for (int leaf : dirtyLeaves) {
    SculptBvhNode& node = accel.nodes[static_cast<size_t>(leaf)];
    Vec3 bmin;
    Vec3 bmax;
    for (int i = node.start; i < node.start + node.count; ++i) {
      Vec3 mn;
      Vec3 mx;
      triBounds(accel.tris[static_cast<size_t>(accel.triOrder[static_cast<size_t>(i)])], mn, mx);
      if (i == node.start) {
        bmin = mn;
        bmax = mx;
      } else {
        bmin = MinVec(bmin, mn);
        bmax = MaxVec(bmax, mx);
      }
    }
    if (node.count > 0) {
      node.bmin = bmin;
      node.bmax = bmax;
    }
    int p = node.parent;
    while (p >= 0 && p < static_cast<int>(accel.nodes.size())) {
      parents.push_back(p);
      p = accel.nodes[static_cast<size_t>(p)].parent;
    }
  }
  std::sort(parents.begin(), parents.end());
  parents.erase(std::unique(parents.begin(), parents.end()), parents.end());
  // Recompute internal nodes from deepest to root so children are updated first.
  std::sort(parents.begin(), parents.end(), [&](int a, int b) {
    auto depth = [&](int index) {
      int d = 0;
      int p = index;
      while (p >= 0 && d < 128) {
        p = accel.nodes[static_cast<size_t>(p)].parent;
        ++d;
      }
      return d;
    };
    return depth(a) > depth(b);
  });
  for (int index : parents) {
    SculptBvhNode& node = accel.nodes[static_cast<size_t>(index)];
    if (node.Leaf()) continue;
    if (node.left < 0 || node.right < 0) continue;
    const SculptBvhNode& l = accel.nodes[static_cast<size_t>(node.left)];
    const SculptBvhNode& r = accel.nodes[static_cast<size_t>(node.right)];
    node.bmin = MinVec(l.bmin, r.bmin);
    node.bmax = MaxVec(l.bmax, r.bmax);
  }
}

namespace {

bool RayTriangleSculpt(const Vec3& origin, const Vec3& dir, const Vec3& a, const Vec3& b, const Vec3& c,
                       float* outT) {
  const Vec3 e1 = b - a;
  const Vec3 e2 = c - a;
  const Vec3 p = Cross(dir, e2);
  const float det = Dot(e1, p);
  if (std::fabs(det) < 1.0e-9f) return false;
  const float inv = 1.0f / det;
  const Vec3 tv = origin - a;
  const float u = Dot(tv, p) * inv;
  if (u < -1.0e-5f || u > 1.0f + 1.0e-5f) return false;
  const Vec3 q = Cross(tv, e1);
  const float v = Dot(dir, q) * inv;
  if (v < -1.0e-5f || u + v > 1.0f + 1.0e-5f) return false;
  const float t = Dot(e2, q) * inv;
  if (t <= 1.0e-4f) return false;
  *outT = t;
  return true;
}

}  // namespace

bool RaycastSculptBvh(const Mesh& mesh, const SculptAccel& accel, const Vec3& origin, const Vec3& dir,
                      float* outT, int* outFace) {
  if (!accel.valid || accel.root < 0 || accel.nodes.empty()) return false;
  const Vec3 invDir{std::fabs(dir.x) > 1.0e-12f ? 1.0f / dir.x : 1.0e12f,
                    std::fabs(dir.y) > 1.0e-12f ? 1.0f / dir.y : 1.0e12f,
                    std::fabs(dir.z) > 1.0e-12f ? 1.0f / dir.z : 1.0e12f};
  float bestT = std::numeric_limits<float>::infinity();
  int bestFace = -1;
  std::vector<int> stack;
  stack.reserve(64);
  stack.push_back(accel.root);
  while (!stack.empty()) {
    const int index = stack.back();
    stack.pop_back();
    if (index < 0 || index >= static_cast<int>(accel.nodes.size())) continue;
    const SculptBvhNode& node = accel.nodes[static_cast<size_t>(index)];
    if (!RayBox(origin, invDir, node.bmin, node.bmax, bestT)) continue;
    if (node.Leaf()) {
      for (int i = node.start; i < node.start + node.count; ++i) {
        const int ti = accel.triOrder[static_cast<size_t>(i)];
        if (ti < 0 || ti >= static_cast<int>(accel.tris.size())) continue;
        const SculptTri& tri = accel.tris[static_cast<size_t>(ti)];
        float t = 0.0f;
        if (RayTriangleSculpt(origin, dir, mesh.positions[static_cast<size_t>(tri.a)],
                        mesh.positions[static_cast<size_t>(tri.b)],
                        mesh.positions[static_cast<size_t>(tri.c)], &t) &&
            t < bestT) {
          bestT = t;
          bestFace = tri.face;
        }
      }
    } else {
      stack.push_back(node.left);
      stack.push_back(node.right);
    }
  }
  if (bestFace < 0) return false;
  if (outT) *outT = bestT;
  if (outFace) *outFace = bestFace;
  return true;
}

Vec3 LocalVertexNormal(const Mesh& mesh, const SculptAccel& accel, int vertex) {
  if (vertex < 0 || vertex + 1 >= static_cast<int>(accel.faceStart.size())) return Vec3{0.0f, 0.0f, 0.0f};
  const int vertexCount = mesh.VertexCount();
  Vec3 sum{0.0f, 0.0f, 0.0f};
  for (int i = accel.faceStart[static_cast<size_t>(vertex)]; i < accel.faceStart[static_cast<size_t>(vertex) + 1]; ++i) {
    const int f = accel.vertFaces[static_cast<size_t>(i)];
    if (f < 0 || f >= mesh.FaceCount()) continue;
    const Face& face = mesh.faces[static_cast<size_t>(f)];
    if (face.v.size() < 3) continue;
    int a = face.v[0];
    if (a < 0 || a >= vertexCount) continue;
    const Vec3& pa = mesh.positions[static_cast<size_t>(a)];
    for (size_t k = 1; k + 1 < face.v.size(); ++k) {
      const int b = face.v[k];
      const int c = face.v[k + 1];
      if (b < 0 || c < 0 || b >= vertexCount || c >= vertexCount) continue;
      sum += Cross(mesh.positions[static_cast<size_t>(b)] - pa, mesh.positions[static_cast<size_t>(c)] - pa);
    }
  }
  const float lenSq = LengthSq(sum);
  if (lenSq > 1.0e-14f) return sum / std::sqrt(lenSq);
  return Vec3{0.0f, 0.0f, 0.0f};
}

bool ApplySculptBrushLocal(Mesh& mesh, const SculptAccel& accel, int brush, const Vec3& center,
                           const Vec3& normalIn, float radius, float strengthIn, bool subtract,
                           std::vector<int>* movedOut) {
  if (!accel.valid || mesh.Empty() || radius <= 1.0e-6f) return false;
  const int brushValue = brush;
  if (brushValue == static_cast<int>(SculptBrush::Grab)) return false;
  const float strength = Clamp(strengthIn, 0.0f, 1.0f);
  if (strength <= 1.0e-5f) return false;
  const float sign = subtract ? -1.0f : 1.0f;
  const Vec3 normal = LengthSq(normalIn) > 1.0e-10f ? Normalize(normalIn) : Vec3{0.0f, 1.0f, 0.0f};
  const float radiusSq = radius * radius;
  const int vertexCount = mesh.VertexCount();
  const bool maskBrush = brushValue == static_cast<int>(SculptBrush::Mask);
  if (maskBrush && mesh.mask.size() != mesh.positions.size()) {
    mesh.mask.assign(mesh.positions.size(), 0.0f);
  }
  const bool hasMask = !maskBrush && mesh.mask.size() == mesh.positions.size();

  std::vector<int> candidates;
  GatherNearbyVertices(accel, center, radius, candidates);
  std::vector<int> active;
  std::vector<float> weights;
  active.reserve(candidates.size());
  weights.reserve(candidates.size());
  for (int v : candidates) {
    if (v < 0 || v >= vertexCount) continue;
    if (hasMask && mesh.mask[static_cast<size_t>(v)] >= 0.999f) continue;
    const float distSq = LengthSq(mesh.positions[static_cast<size_t>(v)] - center);
    if (distSq >= radiusSq) continue;
    const float w = SculptFalloff(std::sqrt(distSq), radius);
    if (w <= 0.0f) continue;
    active.push_back(v);
    weights.push_back(w);
  }
  if (active.empty()) return false;

  std::vector<Vec3> normals;
  if (brushValue != static_cast<int>(SculptBrush::Smooth) && brushValue != static_cast<int>(SculptBrush::Mask)) {
    normals.resize(active.size());
    for (size_t i = 0; i < active.size(); ++i) normals[i] = LocalVertexNormal(mesh, accel, active[i]);
  }
  // Smooth neighbors are read from positions captured before any vertex moves.
  std::vector<Vec3> base;
  if (brushValue == static_cast<int>(SculptBrush::Smooth)) {
    base = mesh.positions;
  }
  bool moved = false;
  for (size_t i = 0; i < active.size(); ++i) {
    const int v = active[i];
    const Vec3 p = mesh.positions[static_cast<size_t>(v)];
    const float w = weights[i];
    if (maskBrush) {
      float value = Clamp(mesh.mask[static_cast<size_t>(v)] + sign * strength * 0.35f * w, 0.0f, 1.0f);
      if (std::fabs(value - mesh.mask[static_cast<size_t>(v)]) > 1.0e-5f) {
        mesh.mask[static_cast<size_t>(v)] = value;
        moved = true;
        if (movedOut) movedOut->push_back(v);
      }
      continue;
    }
    const float maskScale = hasMask ? Clamp(1.0f - mesh.mask[static_cast<size_t>(v)], 0.0f, 1.0f) : 1.0f;
    const float localStrength = strength * maskScale;
    Vec3 next = p;
    switch (brushValue) {
      case static_cast<int>(SculptBrush::Draw): {
        const Vec3 n = LengthSq(normals[i]) > 0.25f ? normals[i] : normal;
        next = p + n * (sign * localStrength * radius * 0.12f * w);
        break;
      }
      case static_cast<int>(SculptBrush::Inflate): {
        const Vec3 n = LengthSq(normals[i]) > 0.25f ? normals[i] : normal;
        next = p + n * (sign * localStrength * radius * 0.10f * w);
        break;
      }
      case static_cast<int>(SculptBrush::Smooth): {
        Vec3 sum{0.0f, 0.0f, 0.0f};
        int count = 0;
        if (v >= 0 && v + 1 < static_cast<int>(accel.faceStart.size())) {
          for (int fi = accel.faceStart[static_cast<size_t>(v)]; fi < accel.faceStart[static_cast<size_t>(v) + 1]; ++fi) {
            const int f = accel.vertFaces[static_cast<size_t>(fi)];
            if (f < 0 || f >= mesh.FaceCount()) continue;
            for (int u : mesh.faces[static_cast<size_t>(f)].v) {
              if (u == v || u < 0 || u >= vertexCount) continue;
              sum += base[static_cast<size_t>(u)];
              ++count;
            }
          }
        }
        if (count > 0) {
          const Vec3 avg = sum / static_cast<float>(count);
          if (subtract) next = p + (p - avg) * (localStrength * 0.25f * w);
          else next = p + (avg - p) * (Clamp(localStrength * 0.65f * w, 0.0f, 1.0f));
        }
        break;
      }
      case static_cast<int>(SculptBrush::Flatten): {
        const float h = Dot(p - center, normal);
        next = p - normal * (h * localStrength * 0.6f * w);
        break;
      }
      case static_cast<int>(SculptBrush::Pinch): {
        const Vec3 toCenter = center - p;
        const Vec3 tangent = toCenter - normal * Dot(toCenter, normal);
        next = p + tangent * (sign * localStrength * 0.35f * w);
        break;
      }
      case static_cast<int>(SculptBrush::Twist): {
        const float angle = sign * localStrength * 0.35f * w;
        next = RotateAroundAxis(p, center, normal, angle);
        break;
      }
      case static_cast<int>(SculptBrush::Clay): {
        const float target = sign * localStrength * radius * 0.15f;
        const float h = Dot(p - center, normal);
        const float limit = radius * 0.15f * localStrength;
        const float deltaH = Clamp(target - h, -limit, limit) * w * 0.6f;
        next = p + normal * deltaH;
        break;
      }
      case static_cast<int>(SculptBrush::Crease): {
        const Vec3 n = LengthSq(normals[i]) > 0.25f ? normals[i] : normal;
        next = p - n * (sign * localStrength * radius * 0.17f * w * w);
        break;
      }
      case static_cast<int>(SculptBrush::Fold): {
        const Vec3 n = LengthSq(normals[i]) > 0.25f ? normals[i] : normal;
        const Vec3 toCenter = center - p;
        const Vec3 tangent = toCenter - n * Dot(toCenter, n);
        next = p + n * (sign * localStrength * radius * 0.14f * w) +
               tangent * (sign * localStrength * 0.30f * w * w);
        break;
      }
      case static_cast<int>(SculptBrush::Stretch): {
        const Vec3 n = LengthSq(normals[i]) > 0.25f ? normals[i] : normal;
        const Vec3 radial = p - center;
        const Vec3 tangent = radial - n * Dot(radial, n);
        next = p + tangent * (sign * localStrength * 0.45f * w);
        break;
      }
      case static_cast<int>(SculptBrush::Pattern): {
        const Vec3 n = LengthSq(normals[i]) > 0.25f ? normals[i] : normal;
        Vec3 tangent = Cross(n, Vec3{0.0f, 1.0f, 0.0f});
        if (LengthSq(tangent) < 1.0e-6f) tangent = Cross(n, Vec3{1.0f, 0.0f, 0.0f});
        tangent = Normalize(tangent);
        const float phase = Dot(p - center, tangent) / std::max(radius, 1.0e-5f) * kPi * 6.0f;
        next = p + n * (sign * localStrength * radius * 0.08f * w * std::sin(phase));
        break;
      }
      default:
        break;
    }
    if (LengthSq(next - p) > 1.0e-16f) {
      mesh.positions[static_cast<size_t>(v)] = next;
      moved = true;
      if (movedOut) movedOut->push_back(v);
    }
  }
  return moved;
}

void ApplySculptGrabLocal(Mesh& mesh, const SculptAccel& accel, const std::vector<Vec3>& base,
                          const Vec3& anchor, const Vec3& mirrorAnchor, float radius, const Vec3& delta,
                          const Vec3& mirrorDelta, bool symmetry, std::vector<int>* movedOut) {
  if (!accel.valid || base.size() != mesh.positions.size() || radius <= 1.0e-6f) return;
  const bool hasDelta = LengthSq(delta) > 1.0e-16f;
  const bool hasMirror = symmetry && LengthSq(mirrorDelta) > 1.0e-16f;
  if (!hasDelta && !hasMirror) return;
  std::vector<int> candidates;
  GatherNearbyVertices(accel, anchor, radius, candidates);
  const float radiusSq = radius * radius;
  auto applyAt = [&](const Vec3& center, const Vec3& move, bool allow) {
    if (!allow) return;
    for (int v : candidates) {
      if (v < 0 || v >= mesh.VertexCount()) continue;
      const Vec3& bp = base[static_cast<size_t>(v)];
      const float distSq = LengthSq(bp - center);
      if (distSq >= radiusSq) continue;
      const float t = 1.0f - distSq / radiusSq;
      const float w = t * t;
      if (w <= 0.0f) continue;
      mesh.positions[static_cast<size_t>(v)] = mesh.positions[static_cast<size_t>(v)] + move * w;
      if (movedOut) movedOut->push_back(v);
    }
  };
  applyAt(anchor, delta, hasDelta);
  if (symmetry) {
    std::vector<int> mirrorCandidates;
    GatherNearbyVertices(accel, mirrorAnchor, radius, mirrorCandidates);
    if (hasMirror) {
      for (int v : mirrorCandidates) {
        if (v < 0 || v >= mesh.VertexCount()) continue;
        const Vec3& bp = base[static_cast<size_t>(v)];
        const float distSq = LengthSq(bp - mirrorAnchor);
        if (distSq >= radiusSq) continue;
        const float t = 1.0f - distSq / radiusSq;
        const float w = t * t;
        if (w <= 0.0f) continue;
        mesh.positions[static_cast<size_t>(v)] = mesh.positions[static_cast<size_t>(v)] + mirrorDelta * w;
        if (movedOut) movedOut->push_back(v);
      }
    }
  }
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

Mesh BlockRemeshMesh(const Mesh& mesh, float voxelSize) {
  if (mesh.Empty()) return Mesh{};
  const Aabb bounds = MeshBounds(mesh);
  if (!bounds.valid) return Mesh{};
  std::vector<TriData> tris;
  std::vector<Vec3> vertexNormals(mesh.VertexCount(), Vec3{0.0f, 0.0f, 0.0f});
  std::unordered_map<uint64_t, Vec3> edgeNormals;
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
  constexpr double kMaxCells = 4.5e6;
  for (int attempt = 0; attempt < 64; ++attempt) {
    const double dx = std::ceil(static_cast<double>(extent.x) / cell) + 2.0;
    const double dy = std::ceil(static_cast<double>(extent.y) / cell) + 2.0;
    const double dz = std::ceil(static_cast<double>(extent.z) / cell) + 2.0;
    const double cells = (dx + 1.0) * (dy + 1.0) * (dz + 1.0);
    if (cells <= kMaxCells) {
      nx = std::max(1, static_cast<int>(dx));
      ny = std::max(1, static_cast<int>(dy));
      nz = std::max(1, static_cast<int>(dz));
      break;
    }
    cell *= 1.35f;
  }
  if (nx <= 0 || ny <= 0 || nz <= 0) return Mesh{};
  const size_t totalCells = static_cast<size_t>(nx) * static_cast<size_t>(ny) * static_cast<size_t>(nz);
  if (totalCells == 0 || totalCells > static_cast<size_t>(kMaxCells) + 64) return Mesh{};
  const Vec3 origin = bounds.min - Vec3{cell, cell, cell};
  auto cellIndex = [&](int i, int j, int k) -> size_t {
    return static_cast<size_t>(i) +
           static_cast<size_t>(nx) * (static_cast<size_t>(j) + static_cast<size_t>(ny) * static_cast<size_t>(k));
  };
  const MeshDistanceBvh bvh(std::move(tris));
  std::vector<uint8_t> inside(totalCells, 0);
  for (int k = 0; k < nz; ++k) {
    for (int j = 0; j < ny; ++j) {
      for (int i = 0; i < nx; ++i) {
        const Vec3 center{origin.x + (static_cast<float>(i) + 0.5f) * cell,
                          origin.y + (static_cast<float>(j) + 0.5f) * cell,
                          origin.z + (static_cast<float>(k) + 0.5f) * cell};
        inside[cellIndex(i, j, k)] = bvh.SignedDistance(center, vertexNormals, edgeNormals) < 0.0f ? 1 : 0;
      }
    }
  }
  auto solidAt = [&](int i, int j, int k) -> bool {
    if (i < 0 || j < 0 || k < 0 || i >= nx || j >= ny || k >= nz) return false;
    return inside[cellIndex(i, j, k)] != 0;
  };

  Mesh out;
  const int cx = nx + 1;
  const int cy = ny + 1;
  const int cz = nz + 1;
  const size_t totalCorners = static_cast<size_t>(cx) * static_cast<size_t>(cy) * static_cast<size_t>(cz);
  if (totalCorners > static_cast<size_t>(kMaxCells) + 4096) return Mesh{};
  std::vector<int> cornerVertex(totalCorners, -1);
  auto cornerId = [&](int ci, int cj, int ck) -> int {
    const size_t index = static_cast<size_t>(ci) +
                         static_cast<size_t>(cx) * (static_cast<size_t>(cj) + static_cast<size_t>(cy) * ck);
    int& id = cornerVertex[index];
    if (id < 0) {
      id = static_cast<int>(out.positions.size());
      out.positions.push_back({origin.x + static_cast<float>(ci) * cell, origin.y + static_cast<float>(cj) * cell,
                               origin.z + static_cast<float>(ck) * cell});
    }
    return id;
  };
  auto pushQuad = [&](int i0, int j0, int k0, int i1, int j1, int k1, int i2, int j2, int k2, int i3, int j3,
                      int k3) {
    Face face;
    face.v = {cornerId(i0, j0, k0), cornerId(i1, j1, k1), cornerId(i2, j2, k2), cornerId(i3, j3, k3)};
    out.faces.push_back(std::move(face));
  };
  for (int k = 0; k < nz; ++k) {
    for (int j = 0; j < ny; ++j) {
      for (int i = 0; i < nx; ++i) {
        if (!solidAt(i, j, k)) continue;
        if (!solidAt(i + 1, j, k)) {
          pushQuad(i + 1, j, k, i + 1, j + 1, k, i + 1, j + 1, k + 1, i + 1, j, k + 1);
        }
        if (!solidAt(i - 1, j, k)) {
          pushQuad(i, j, k, i, j, k + 1, i, j + 1, k + 1, i, j + 1, k);
        }
        if (!solidAt(i, j + 1, k)) {
          pushQuad(i, j + 1, k, i, j + 1, k + 1, i + 1, j + 1, k + 1, i + 1, j + 1, k);
        }
        if (!solidAt(i, j - 1, k)) {
          pushQuad(i, j, k, i + 1, j, k, i + 1, j, k + 1, i, j, k + 1);
        }
        if (!solidAt(i, j, k + 1)) {
          pushQuad(i, j, k + 1, i + 1, j, k + 1, i + 1, j + 1, k + 1, i, j + 1, k + 1);
        }
        if (!solidAt(i, j, k - 1)) {
          pushQuad(i, j, k, i, j + 1, k, i + 1, j + 1, k, i + 1, j, k);
        }
      }
    }
  }
  CompactMesh(out);
  return out;
}

}  // namespace caligo
