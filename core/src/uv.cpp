#include "caligo/uv.hpp"

#include "image_io.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <numeric>
#include <queue>
#include <unordered_map>
#include <unordered_set>

namespace caligo {

namespace {

struct UnionFind {
  std::vector<int> parent;
  explicit UnionFind(int n = 0) : parent(static_cast<size_t>(n)) {
    std::iota(parent.begin(), parent.end(), 0);
  }
  int Find(int x) {
    while (parent[static_cast<size_t>(x)] != x) {
      parent[static_cast<size_t>(x)] = parent[static_cast<size_t>(parent[static_cast<size_t>(x)])];
      x = parent[static_cast<size_t>(x)];
    }
    return x;
  }
  void Unite(int a, int b) {
    a = Find(a);
    b = Find(b);
    if (a != b) parent[static_cast<size_t>(b)] = a;
  }
};

std::string FmtUv(float value) {
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%.2f", static_cast<double>(value));
  return buf;
}

bool IsSeamEdge(const Mesh& mesh, uint64_t key) {
  const EdgeAttribute* attr = FindEdgeAttribute(mesh, key);
  return attr && (attr->flags & kEdgeSeam) != 0;
}

void ClearSeamFlag(Mesh& mesh, uint64_t key) {
  const EdgeAttribute* attr = FindEdgeAttribute(mesh, key);
  if (!attr || !(attr->flags & kEdgeSeam)) return;
  EdgeAttribute copy = *attr;
  copy.flags &= static_cast<uint8_t>(~kEdgeSeam);
  SetEdgeAttribute(mesh, key, copy);
}

uint64_t LocalEdge(int a, int b) { return EdgeKey(a, b); }

size_t CornerIndex(const Mesh& mesh, int face, int vertex) {
  if (face < 0 || face >= mesh.FaceCount()) return 0;
  const Face& f = mesh.faces[static_cast<size_t>(face)];
  const size_t base = CornerOffset(mesh, face);
  for (size_t k = 0; k < f.v.size(); ++k) {
    if (f.v[k] == vertex) return base + k;
  }
  return base;
}

float SignedArea2D(const std::vector<Vec2>& pts) {
  double sum = 0.0;
  for (size_t i = 0; i < pts.size(); ++i) {
    const Vec2& a = pts[i];
    const Vec2& b = pts[(i + 1) % pts.size()];
    sum += static_cast<double>(a.x) * b.y - static_cast<double>(b.x) * a.y;
  }
  return static_cast<float>(sum * 0.5);
}

struct TriLocal {
  int v[3] = {0, 0, 0};
  int face = -1;
};

struct IslandMesh {
  std::vector<int> faces;
  std::vector<int> globalOfLocal;
  std::unordered_map<int, int> localOfGlobal;
  std::vector<TriLocal> tris;

  int Local(int global) {
    auto it = localOfGlobal.find(global);
    if (it != localOfGlobal.end()) return it->second;
    const int id = static_cast<int>(globalOfLocal.size());
    localOfGlobal.emplace(global, id);
    globalOfLocal.push_back(global);
    return id;
  }
};

IslandMesh BuildIslandMesh(const Mesh& mesh, const std::vector<int>& faces) {
  IslandMesh island;
  island.faces = faces;
  for (int f : faces) {
    if (f < 0 || f >= mesh.FaceCount()) continue;
    const Face& face = mesh.faces[static_cast<size_t>(f)];
    for (int v : face.v) island.Local(v);
    const auto tris = TriangulateFace(mesh, f);
    for (const auto& t : tris) {
      TriLocal tri;
      tri.face = f;
      for (int k = 0; k < 3; ++k) tri.v[k] = island.localOfGlobal[t[static_cast<size_t>(k)]];
      if (tri.v[0] == tri.v[1] || tri.v[1] == tri.v[2] || tri.v[0] == tri.v[2]) continue;
      island.tris.push_back(tri);
    }
  }
  return island;
}

void BuildNeighborEdges(const IslandMesh& island,
                        std::vector<std::vector<std::pair<int, int>>>& triEdges,
                        std::unordered_map<uint64_t, std::vector<int>>& edgeTris,
                        std::vector<std::vector<int>>& vertexNeighbors) {
  const int tcount = static_cast<int>(island.tris.size());
  triEdges.assign(static_cast<size_t>(tcount), {});
  vertexNeighbors.assign(island.globalOfLocal.size(), {});
  for (int t = 0; t < tcount; ++t) {
    const TriLocal& tri = island.tris[static_cast<size_t>(t)];
    for (int e = 0; e < 3; ++e) {
      const int a = tri.v[e];
      const int b = tri.v[(e + 1) % 3];
      triEdges[static_cast<size_t>(t)].push_back({a, b});
      edgeTris[LocalEdge(a, b)].push_back(t);
      vertexNeighbors[static_cast<size_t>(a)].push_back(b);
      vertexNeighbors[static_cast<size_t>(b)].push_back(a);
    }
  }
  for (auto& list : vertexNeighbors) {
    std::sort(list.begin(), list.end());
    list.erase(std::unique(list.begin(), list.end()), list.end());
  }
}

void RelaxUV(const IslandMesh& island, std::vector<Vec2>& uv,
             const std::vector<std::vector<int>>& neighbors, int iterations, float factor) {
  if (iterations <= 0) return;
  std::vector<Vec2> next = uv;
  for (int it = 0; it < iterations; ++it) {
    for (size_t v = 0; v < uv.size(); ++v) {
      const auto& nb = neighbors[v];
      if (nb.size() < 2) {
        next[v] = uv[v];
        continue;
      }
      Vec2 avg{0.0f, 0.0f};
      for (int n : nb) {
        avg.x += uv[static_cast<size_t>(n)].x;
        avg.y += uv[static_cast<size_t>(n)].y;
      }
      avg.x /= static_cast<float>(nb.size());
      avg.y /= static_cast<float>(nb.size());
      next[v] = {uv[v].x + (avg.x - uv[v].x) * factor, uv[v].y + (avg.y - uv[v].y) * factor};
    }
    uv.swap(next);
  }
  (void)island;
}

bool FlattenIslandAngle(const Mesh& mesh, const IslandMesh& island, std::vector<Vec2>& uv) {
  const int n = static_cast<int>(island.globalOfLocal.size());
  const int tcount = static_cast<int>(island.tris.size());
  if (n == 0 || tcount == 0) return false;
  auto pos = [&](int local) -> const Vec3& { return mesh.positions[static_cast<size_t>(island.globalOfLocal[static_cast<size_t>(local)])]; };
  auto dist = [&](int a, int b) -> float { return Length(pos(a) - pos(b)); };

  std::vector<std::vector<std::pair<int, int>>> triEdges;
  std::unordered_map<uint64_t, std::vector<int>> edgeTris;
  std::vector<std::vector<int>> neighbors;
  BuildNeighborEdges(island, triEdges, edgeTris, neighbors);

  uv.assign(static_cast<size_t>(n), Vec2{0.0f, 0.0f});
  std::vector<uint8_t> placed(static_cast<size_t>(n), 0);
  std::vector<uint8_t> triPlaced(static_cast<size_t>(tcount), 0);

  const TriLocal& root = island.tris[0];
  const float l01 = std::max(dist(root.v[0], root.v[1]), 1.0e-6f);
  const float l02 = std::max(dist(root.v[0], root.v[2]), 1.0e-6f);
  const float l12 = std::max(dist(root.v[1], root.v[2]), 1.0e-6f);
  const float t = (l02 * l02 + l01 * l01 - l12 * l12) / (2.0f * l01);
  const float h = std::sqrt(std::max(0.0f, l02 * l02 - t * t));
  uv[static_cast<size_t>(root.v[0])] = {0.0f, 0.0f};
  uv[static_cast<size_t>(root.v[1])] = {l01, 0.0f};
  uv[static_cast<size_t>(root.v[2])] = {t, h};
  for (int k = 0; k < 3; ++k) placed[static_cast<size_t>(root.v[k])] = 1;
  triPlaced[0] = 1;
  std::queue<int> queue;
  queue.push(0);

  while (!queue.empty()) {
    const int tcur = queue.front();
    queue.pop();
    const TriLocal& cur = island.tris[static_cast<size_t>(tcur)];
    for (int e = 0; e < 3; ++e) {
      const int a = cur.v[e];
      const int b = cur.v[(e + 1) % 3];
      int c0 = -1;
      for (int k = 0; k < 3; ++k) {
        if (cur.v[k] != a && cur.v[k] != b) c0 = cur.v[k];
      }
      auto it = edgeTris.find(LocalEdge(a, b));
      if (it == edgeTris.end()) continue;
      for (int tnext : it->second) {
        if (triPlaced[static_cast<size_t>(tnext)]) continue;
        const TriLocal& nxt = island.tris[static_cast<size_t>(tnext)];
        int c = -1;
        for (int k = 0; k < 3; ++k) {
          if (nxt.v[k] != a && nxt.v[k] != b) c = nxt.v[k];
        }
        if (c < 0) continue;
        triPlaced[static_cast<size_t>(tnext)] = 1;
        if (!placed[static_cast<size_t>(c)]) {
          const Vec2 ua = uv[static_cast<size_t>(a)];
          const Vec2 ub = uv[static_cast<size_t>(b)];
          const float edgeUv = std::max(std::hypot(ub.x - ua.x, ub.y - ua.y), 1.0e-6f);
          const Vec2 dir{(ub.x - ua.x) / edgeUv, (ub.y - ua.y) / edgeUv};
          const Vec2 perp{-dir.y, dir.x};
          const float lac = std::max(dist(a, c), 1.0e-6f);
          const float lbc = std::max(dist(b, c), 1.0e-6f);
          const float proj = (lac * lac + edgeUv * edgeUv - lbc * lbc) / (2.0f * edgeUv);
          const float hc = std::sqrt(std::max(0.0f, lac * lac - proj * proj));
          const Vec2 base{ua.x + dir.x * proj, ua.y + dir.y * proj};
          const Vec2 candA{base.x + perp.x * hc, base.y + perp.y * hc};
          const Vec2 candB{base.x - perp.x * hc, base.y - perp.y * hc};
          if (c0 >= 0 && placed[static_cast<size_t>(c0)]) {
            const Vec2 ref = uv[static_cast<size_t>(c0)];
            const float dA = std::hypot(candA.x - ref.x, candA.y - ref.y);
            const float dB = std::hypot(candB.x - ref.x, candB.y - ref.y);
            uv[static_cast<size_t>(c)] = dA >= dB ? candA : candB;
          } else {
            // Prefer the side consistent with the surface normal of the new triangle.
            const Vec3 n = Cross(pos(b) - pos(a), pos(c) - pos(a));
            const Vec3 ncur = Cross(pos(b) - pos(a), pos(c0 >= 0 ? c0 : cur.v[0]) - pos(a));
            uv[static_cast<size_t>(c)] = Dot(n, ncur) >= 0.0f ? candA : candB;
          }
          placed[static_cast<size_t>(c)] = 1;
        }
        queue.push(tnext);
      }
      (void)c0;
    }
  }
  // Unplaced vertices (isolated by degenerate triangles) stay at the origin.
  RelaxUV(island, uv, neighbors, 5, 0.45f);
  return true;
}

// Solves the least squares conformal map for one island with conjugate
// gradients on the normal equations and two pinned vertices.
bool FlattenIslandLscm(const Mesh& mesh, const IslandMesh& island, std::vector<Vec2>& uv, bool relax) {
  const int n = static_cast<int>(island.globalOfLocal.size());
  const int tcount = static_cast<int>(island.tris.size());
  if (n < 3 || tcount == 0) {
    uv.assign(static_cast<size_t>(n), Vec2{0.0f, 0.0f});
    return n > 0;
  }
  auto pos = [&](int local) -> const Vec3& { return mesh.positions[static_cast<size_t>(island.globalOfLocal[static_cast<size_t>(local)])]; };

  int pin0 = 0;
  int pin1 = 1;
  float bestDist = -1.0f;
  for (int i = 0; i < n; ++i) {
    const Vec3 pi = pos(i);
    for (int j = i + 1; j < n; ++j) {
      const float d = LengthSq(pi - pos(j));
      if (d > bestDist) {
        bestDist = d;
        pin0 = i;
        pin1 = j;
      }
    }
  }
  const float pinLen = std::sqrt(std::max(bestDist, 1.0e-10f));
  std::vector<int> freeIndex(static_cast<size_t>(n), -1);
  int freeCount = 0;
  for (int i = 0; i < n; ++i) {
    if (i == pin0 || i == pin1) continue;
    freeIndex[static_cast<size_t>(i)] = freeCount++;
  }
  const int m = freeCount * 2;
  const Vec2 pinUv0{0.0f, 0.0f};
  const Vec2 pinUv1{pinLen, 0.0f};
  auto pinnedValue = [&](int var) -> float {
    const int local = var / 2;
    const bool isV = (var % 2) != 0;
    if (local == pin0) return isV ? pinUv0.y : pinUv0.x;
    if (local == pin1) return isV ? pinUv1.y : pinUv1.x;
    return 0.0f;
  };

  std::vector<std::array<int, 6>> eqVars;
  std::vector<std::array<double, 6>> eqCoefs;
  std::vector<double> eqRhs;
  std::vector<std::vector<int>> neighbors;
  neighbors.assign(static_cast<size_t>(n), {});
  auto addNeighbor = [&](int a, int b) {
    neighbors[static_cast<size_t>(a)].push_back(b);
    neighbors[static_cast<size_t>(b)].push_back(a);
  };

  for (const TriLocal& tri : island.tris) {
    const Vec3& p0 = pos(tri.v[0]);
    const Vec3& p1 = pos(tri.v[1]);
    const Vec3& p2 = pos(tri.v[2]);
    const float l01 = Length(p1 - p0);
    const float l02 = Length(p2 - p0);
    const float l12 = Length(p2 - p1);
    if (l01 < 1.0e-8f || l02 < 1.0e-8f || l12 < 1.0e-8f) continue;
    addNeighbor(tri.v[0], tri.v[1]);
    addNeighbor(tri.v[1], tri.v[2]);
    addNeighbor(tri.v[2], tri.v[0]);
    const float x1 = 0.0f, y1 = 0.0f;
    const float x2 = l01, y2 = 0.0f;
    const float t = (l02 * l02 + l01 * l01 - l12 * l12) / (2.0f * l01);
    const float x3 = t;
    const float y3 = std::sqrt(std::max(0.0f, l02 * l02 - t * t));
    const double triArea = 0.5 * static_cast<double>(l01) * static_cast<double>(y3);
    const double weight = std::sqrt(std::max(triArea, 1.0e-12));
    // W_j for j = 0,1,2 following the standard LSCM coefficient layout.
    const double a[3] = {(x3 - x2), (x1 - x3), (x2 - x1)};
    const double b[3] = {(y3 - y2), (y1 - y3), (y2 - y1)};
    const int verts[3] = {tri.v[0], tri.v[1], tri.v[2]};
    for (int real = 0; real < 2; ++real) {
      std::array<int, 6> vars;
      std::array<double, 6> coefs;
      for (int k = 0; k < 6; ++k) {
        vars[k] = -1;
        coefs[k] = 0.0;
      }
      double rhs = 0.0;
      int used = 0;
      for (int j = 0; j < 3; ++j) {
        const double cu = real == 0 ? a[j] : b[j];
        const double cv = real == 0 ? -b[j] : a[j];
        const int fv = freeIndex[static_cast<size_t>(verts[j])];
        const int uVar = fv >= 0 ? fv * 2 : -1;
        const int vVar = fv >= 0 ? fv * 2 + 1 : -1;
        if (uVar >= 0 && std::fabs(cu) > 0.0) {
          vars[static_cast<size_t>(used)] = uVar;
          coefs[static_cast<size_t>(used)] = cu * weight;
          used++;
        } else if (uVar < 0 && std::fabs(cu) > 0.0) {
          rhs -= cu * weight * pinnedValue(verts[j] * 2);
        }
        if (vVar >= 0 && std::fabs(cv) > 0.0) {
          vars[static_cast<size_t>(used)] = vVar;
          coefs[static_cast<size_t>(used)] = cv * weight;
          used++;
        } else if (vVar < 0 && std::fabs(cv) > 0.0) {
          rhs -= cv * weight * pinnedValue(verts[j] * 2 + 1);
        }
      }
      eqVars.push_back(vars);
      eqCoefs.push_back(coefs);
      eqRhs.push_back(rhs);
    }
  }
  for (auto& list : neighbors) {
    std::sort(list.begin(), list.end());
    list.erase(std::unique(list.begin(), list.end()), list.end());
  }
  if (m <= 0) {
    uv.assign(static_cast<size_t>(n), Vec2{0.0f, 0.0f});
    uv[static_cast<size_t>(pin0)] = pinUv0;
    uv[static_cast<size_t>(pin1)] = pinUv1;
    return true;
  }

  auto applyA = [&](const std::vector<double>& x, std::vector<double>& y) {
    y.assign(eqRhs.size(), 0.0);
    for (size_t e = 0; e < eqRhs.size(); ++e) {
      double s = 0.0;
      for (int k = 0; k < 6; ++k) {
        const int var = eqVars[e][static_cast<size_t>(k)];
        if (var >= 0) s += eqCoefs[e][static_cast<size_t>(k)] * x[static_cast<size_t>(var)];
      }
      y[e] = s;
    }
  };
  auto applyAt = [&](const std::vector<double>& y, std::vector<double>& x) {
    x.assign(static_cast<size_t>(m), 0.0);
    for (size_t e = 0; e < eqRhs.size(); ++e) {
      for (int k = 0; k < 6; ++k) {
        const int var = eqVars[e][static_cast<size_t>(k)];
        if (var >= 0) x[static_cast<size_t>(var)] += eqCoefs[e][static_cast<size_t>(k)] * y[e];
      }
    }
  };
  std::vector<double> work;
  std::vector<double> b(m, 0.0);
  for (size_t e = 0; e < eqRhs.size(); ++e) {
    for (int k = 0; k < 6; ++k) {
      const int var = eqVars[e][static_cast<size_t>(k)];
      if (var >= 0) b[static_cast<size_t>(var)] += eqCoefs[e][static_cast<size_t>(k)] * eqRhs[e];
    }
  }
  std::vector<double> x(static_cast<size_t>(m), 0.0);
  std::vector<double> r = b;
  std::vector<double> p = r;
  double rsOld = 0.0;
  for (double v : r) rsOld += v * v;
  const double rsInitial = rsOld;
  const int maxIter = std::max(120, std::min(4000, m * 24));
  std::vector<double> ap(static_cast<size_t>(m), 0.0);
  if (rsOld > 1.0e-20) {
    for (int it = 0; it < maxIter; ++it) {
      applyA(p, work);
      applyAt(work, ap);
      double pAp = 0.0;
      for (int i = 0; i < m; ++i) pAp += p[static_cast<size_t>(i)] * ap[static_cast<size_t>(i)];
      if (pAp <= 1.0e-24) break;
      const double alpha = rsOld / pAp;
      for (int i = 0; i < m; ++i) {
        x[static_cast<size_t>(i)] += alpha * p[static_cast<size_t>(i)];
        r[static_cast<size_t>(i)] -= alpha * ap[static_cast<size_t>(i)];
      }
      double rsNew = 0.0;
      for (double v : r) rsNew += v * v;
      if (rsNew < rsInitial * 1.0e-12) break;
      const double beta = rsNew / rsOld;
      for (int i = 0; i < m; ++i) p[static_cast<size_t>(i)] = r[static_cast<size_t>(i)] + beta * p[static_cast<size_t>(i)];
      rsOld = rsNew;
    }
  }
  uv.assign(static_cast<size_t>(n), Vec2{0.0f, 0.0f});
  uv[static_cast<size_t>(pin0)] = pinUv0;
  uv[static_cast<size_t>(pin1)] = pinUv1;
  for (int i = 0; i < n; ++i) {
    const int fv = freeIndex[static_cast<size_t>(i)];
    if (fv < 0) continue;
    const double u = x[static_cast<size_t>(fv * 2)];
    const double v = x[static_cast<size_t>(fv * 2 + 1)];
    if (!std::isfinite(u) || !std::isfinite(v)) return false;
    uv[static_cast<size_t>(i)] = {static_cast<float>(u), static_cast<float>(v)};
  }
  for (const Vec2& p2 : uv) {
    if (!std::isfinite(p2.x) || !std::isfinite(p2.y)) return false;
  }
  if (relax) RelaxUV(island, uv, neighbors, 4, 0.35f);
  return true;
}

// Centers and scales an island so its UV area equals its 3D surface area,
// keeping relative sizes meaningful before packing.
void NormalizeIslandUV(const Mesh& mesh, const IslandMesh& island, std::vector<Vec2>& uv) {
  if (uv.empty()) return;
  Vec2 mn{std::numeric_limits<float>::max(), std::numeric_limits<float>::max()};
  Vec2 mx{-std::numeric_limits<float>::max(), -std::numeric_limits<float>::max()};
  for (const Vec2& p : uv) {
    mn.x = std::min(mn.x, p.x);
    mn.y = std::min(mn.y, p.y);
    mx.x = std::max(mx.x, p.x);
    mx.y = std::max(mx.y, p.y);
  }
  const Vec2 center{(mn.x + mx.x) * 0.5f, (mn.y + mx.y) * 0.5f};
  for (Vec2& p : uv) {
    p.x -= center.x;
    p.y -= center.y;
  }
  double area3d = 0.0;
  double areaUv = 0.0;
  for (const TriLocal& tri : island.tris) {
    const Vec3& a = mesh.positions[static_cast<size_t>(island.globalOfLocal[static_cast<size_t>(tri.v[0])])];
    const Vec3& b = mesh.positions[static_cast<size_t>(island.globalOfLocal[static_cast<size_t>(tri.v[1])])];
    const Vec3& c = mesh.positions[static_cast<size_t>(island.globalOfLocal[static_cast<size_t>(tri.v[2])])];
    area3d += 0.5 * static_cast<double>(Length(Cross(b - a, c - a)));
    const Vec2& ua = uv[static_cast<size_t>(tri.v[0])];
    const Vec2& ub = uv[static_cast<size_t>(tri.v[1])];
    const Vec2& uc = uv[static_cast<size_t>(tri.v[2])];
    areaUv += 0.5 * std::fabs(static_cast<double>(ub.x - ua.x) * (uc.y - ua.y) -
                              static_cast<double>(ub.y - ua.y) * (uc.x - ua.x));
  }
  if (area3d > 1.0e-12 && areaUv > 1.0e-12) {
    const float s = static_cast<float>(std::sqrt(area3d / areaUv));
    if (std::isfinite(s) && s > 0.0f) {
      for (Vec2& p : uv) {
        p.x *= s;
        p.y *= s;
      }
    }
  }
}

bool PointInTriangle2D(const Vec2& p, const Vec2& a, const Vec2& b, const Vec2& c) {
  const float d1 = (p.x - b.x) * (a.y - b.y) - (a.x - b.x) * (p.y - b.y);
  const float d2 = (p.x - c.x) * (b.y - c.y) - (b.x - c.x) * (p.y - c.y);
  const float d3 = (p.x - a.x) * (c.y - a.y) - (c.x - a.x) * (p.y - a.y);
  const bool hasNeg = d1 < 0.0f || d2 < 0.0f || d3 < 0.0f;
  const bool hasPos = d1 > 0.0f || d2 > 0.0f || d3 > 0.0f;
  return !(hasNeg && hasPos);
}

bool TrianglesOverlap2D(const Vec2 a[3], const Vec2 b[3]) {
  Vec2 axes[6];
  int axisCount = 0;
  auto addAxes = [&](const Vec2 tri[3]) {
    for (int i = 0; i < 3; ++i) {
      const Vec2 e{tri[(i + 1) % 3].x - tri[i].x, tri[(i + 1) % 3].y - tri[i].y};
      const float len = std::hypot(e.x, e.y);
      if (len < 1.0e-9f) continue;
      axes[axisCount++] = Vec2{-e.y / len, e.x / len};
    }
  };
  addAxes(a);
  addAxes(b);
  const float eps = 1.0e-6f;
  for (int ax = 0; ax < axisCount; ++ax) {
    float amin = std::numeric_limits<float>::max(), amax = -amin;
    float bmin = amin, bmax = -amin;
    for (int i = 0; i < 3; ++i) {
      const float pa = a[i].x * axes[ax].x + a[i].y * axes[ax].y;
      const float pb = b[i].x * axes[ax].x + b[i].y * axes[ax].y;
      amin = std::min(amin, pa);
      amax = std::max(amax, pa);
      bmin = std::min(bmin, pb);
      bmax = std::max(bmax, pb);
    }
    if (amax <= bmin + eps || bmax <= amin + eps) return false;
  }
  // Strict interior test protects against degenerate triangles.
  for (int i = 0; i < 3; ++i) {
    if (PointInTriangle2D(a[i], b[0], b[1], b[2])) return true;
    if (PointInTriangle2D(b[i], a[0], a[1], a[2])) return true;
  }
  return false;
}

std::vector<std::array<Vec2, 3>> FaceUVTriangles(const Mesh& mesh, int face) {
  std::vector<std::array<Vec2, 3>> out;
  if (face < 0 || face >= mesh.FaceCount()) return out;
  if (mesh.cornerUV.size() != mesh.CornerCount()) return out;
  const Face& f = mesh.faces[static_cast<size_t>(face)];
  const size_t base = CornerOffset(mesh, face);
  for (const auto& tri : TriangulateFace(mesh, face)) {
    int c[3] = {0, 0, 0};
    for (int k = 0; k < 3; ++k) {
      for (size_t i = 0; i < f.v.size(); ++i) {
        if (f.v[i] == tri[static_cast<size_t>(k)]) {
          c[k] = static_cast<int>(i);
          break;
        }
      }
    }
    out.push_back({mesh.cornerUV[base + static_cast<size_t>(c[0])], mesh.cornerUV[base + static_cast<size_t>(c[1])],
                   mesh.cornerUV[base + static_cast<size_t>(c[2])]});
  }
  return out;
}

struct IslandBox {
  std::vector<size_t> corners;
  Vec2 mn{0.0f, 0.0f};
  Vec2 mx{0.0f, 0.0f};
  float w = 0.0f;
  float h = 0.0f;
  bool rotate = false;
  Vec2 rmn{0.0f, 0.0f};
  Vec2 rmx{0.0f, 0.0f};
};

}  // namespace

void SyncUVLayers(Mesh& mesh) {
  const size_t corners = mesh.CornerCount();
  if (mesh.uvLayers.empty()) {
    UVLayer layer;
    layer.name = "UVMap";
    if (mesh.cornerUV.size() == corners) layer.uv = mesh.cornerUV;
    else mesh.cornerUV.clear();
    mesh.uvLayers.push_back(std::move(layer));
  }
  if (mesh.activeUVLayer < 0 || mesh.activeUVLayer >= static_cast<int>(mesh.uvLayers.size())) {
    mesh.activeUVLayer = 0;
  }
  for (size_t i = 0; i < mesh.uvLayers.size(); ++i) {
    if (mesh.uvLayers[i].name.empty()) mesh.uvLayers[i].name = "UVMap " + std::to_string(i + 1);
  }
  UVLayer& active = mesh.uvLayers[static_cast<size_t>(mesh.activeUVLayer)];
  if (mesh.cornerUV.size() == corners) {
    active.uv = mesh.cornerUV;
  } else if (active.uv.size() == corners) {
    mesh.cornerUV = active.uv;
  } else {
    mesh.cornerUV.clear();
    active.uv.clear();
  }
  for (size_t i = 0; i < mesh.uvLayers.size(); ++i) {
    if (static_cast<int>(i) == mesh.activeUVLayer) continue;
    if (mesh.uvLayers[i].uv.size() != corners) mesh.uvLayers[i].uv.clear();
  }
}

int AddUVLayer(Mesh& mesh, const std::string& name, bool copyCurrent) {
  SyncUVLayers(mesh);
  const size_t corners = mesh.CornerCount();
  UVLayer layer;
  layer.name = name.empty() ? "UVMap " + std::to_string(mesh.uvLayers.size() + 1) : name;
  if (copyCurrent && mesh.cornerUV.size() == corners) layer.uv = mesh.cornerUV;
  else layer.uv.assign(corners, Vec2{0.0f, 0.0f});
  mesh.uvLayers.push_back(std::move(layer));
  const int index = static_cast<int>(mesh.uvLayers.size()) - 1;
  mesh.activeUVLayer = index;
  mesh.cornerUV = mesh.uvLayers.back().uv;
  return index;
}

bool RemoveUVLayer(Mesh& mesh, int index) {
  SyncUVLayers(mesh);
  if (mesh.uvLayers.size() <= 1 || index < 0 || index >= static_cast<int>(mesh.uvLayers.size())) return false;
  mesh.uvLayers.erase(mesh.uvLayers.begin() + index);
  if (mesh.activeUVLayer == index) {
    mesh.activeUVLayer = std::max(0, index - 1);
    mesh.cornerUV = mesh.uvLayers[static_cast<size_t>(mesh.activeUVLayer)].uv;
  } else if (mesh.activeUVLayer > index) {
    mesh.activeUVLayer--;
  }
  SyncUVLayers(mesh);
  return true;
}

bool SetActiveUVLayer(Mesh& mesh, int index) {
  SyncUVLayers(mesh);
  if (index < 0 || index >= static_cast<int>(mesh.uvLayers.size())) return false;
  mesh.activeUVLayer = index;
  mesh.cornerUV = mesh.uvLayers[static_cast<size_t>(index)].uv;
  SyncUVLayers(mesh);
  return true;
}

bool RenameUVLayer(Mesh& mesh, int index, const std::string& name) {
  SyncUVLayers(mesh);
  if (index < 0 || index >= static_cast<int>(mesh.uvLayers.size()) || name.empty()) return false;
  mesh.uvLayers[static_cast<size_t>(index)].name = name;
  return true;
}

UVIslandSet ComputeUVIslands(const Mesh& mesh, bool ignoreSeams) {
  UVIslandSet set;
  const int faces = mesh.FaceCount();
  set.faceIsland.assign(static_cast<size_t>(faces), -1);
  if (faces == 0) return set;
  const Topology topo = BuildTopology(mesh);
  UnionFind uf(faces);
  for (size_t e = 0; e < topo.edges.size(); ++e) {
    if (topo.edgeFaces[e].size() != 2) continue;
    if (!ignoreSeams && IsSeamEdge(mesh, EdgeKey(topo.edges[e].a, topo.edges[e].b))) continue;
    uf.Unite(topo.edgeFaces[e][0], topo.edgeFaces[e][1]);
  }
  std::unordered_map<int, int> islandOfRoot;
  for (int f = 0; f < faces; ++f) {
    const int root = uf.Find(f);
    auto it = islandOfRoot.find(root);
    int island = -1;
    if (it == islandOfRoot.end()) {
      island = static_cast<int>(set.islands.size());
      islandOfRoot.emplace(root, island);
      set.islands.emplace_back();
    } else {
      island = it->second;
    }
    set.faceIsland[static_cast<size_t>(f)] = island;
    set.islands[static_cast<size_t>(island)].push_back(f);
  }
  set.count = static_cast<int>(set.islands.size());
  return set;
}

int CountSeamEdges(const Mesh& mesh) {
  int count = 0;
  for (const EdgeAttribute& attr : mesh.edgeAttributes) {
    if (attr.flags & kEdgeSeam) count++;
  }
  return count;
}

int MarkSharpSeams(Mesh& mesh, float angleDeg) {
  const float limit = std::cos(Clamp(angleDeg, 0.0f, 179.0f) * kPi / 180.0f);
  const Topology topo = BuildTopology(mesh);
  int marked = 0;
  for (size_t e = 0; e < topo.edges.size(); ++e) {
    if (topo.edgeFaces[e].size() != 2) continue;
    const Vec3 n0 = FaceNormal(mesh, topo.edgeFaces[e][0]);
    const Vec3 n1 = FaceNormal(mesh, topo.edgeFaces[e][1]);
    if (Dot(n0, n1) > limit) continue;
    const uint64_t key = EdgeKey(topo.edges[e].a, topo.edges[e].b);
    EdgeAttribute attr;
    if (const EdgeAttribute* existing = FindEdgeAttribute(mesh, key)) attr = *existing;
    attr.key = key;
    if (!(attr.flags & kEdgeSeam)) {
      attr.flags |= kEdgeSeam;
      SetEdgeAttribute(mesh, key, attr);
      marked++;
    }
  }
  return marked;
}

bool UnwrapMeshUV(Mesh& mesh, int mode) {
  SyncUVLayers(mesh);
  const int faces = mesh.FaceCount();
  const size_t corners = mesh.CornerCount();
  if (faces == 0) return false;
  const UVIslandSet islands = ComputeUVIslands(mesh);
  if (islands.count == 0) return false;
  std::vector<Vec2> result(corners, Vec2{0.0f, 0.0f});
  for (const std::vector<int>& islandFaces : islands.islands) {
    const IslandMesh island = BuildIslandMesh(mesh, islandFaces);
    if (island.globalOfLocal.empty()) continue;
    std::vector<Vec2> uv;
    bool ok = false;
    if (mode == 0) {
      ok = FlattenIslandAngle(mesh, island, uv);
    } else {
      ok = FlattenIslandLscm(mesh, island, uv, mode == 2);
      if (!ok) ok = FlattenIslandAngle(mesh, island, uv);
    }
    if (!ok || uv.size() != island.globalOfLocal.size()) continue;
    NormalizeIslandUV(mesh, island, uv);
    for (int f : islandFaces) {
      const Face& face = mesh.faces[static_cast<size_t>(f)];
      const size_t base = CornerOffset(mesh, f);
      for (size_t k = 0; k < face.v.size(); ++k) {
        auto it = island.localOfGlobal.find(face.v[k]);
        if (it != island.localOfGlobal.end()) result[base + k] = uv[static_cast<size_t>(it->second)];
      }
    }
  }
  for (const Vec2& p : result) {
    if (!std::isfinite(p.x) || !std::isfinite(p.y)) return false;
  }
  mesh.cornerUV = std::move(result);
  SyncUVLayers(mesh);
  return true;
}

void ProjectMeshUV(Mesh& mesh, int mode, float scale, int axis) {
  SyncUVLayers(mesh);
  const float safeScale = std::max(scale, 1.0e-5f);
  const Aabb box = MeshBounds(mesh);
  if (!box.valid) return;
  const Vec3 center{(box.min.x + box.max.x) * 0.5f, (box.min.y + box.max.y) * 0.5f, (box.min.z + box.max.z) * 0.5f};
  if (mode == 0) {
    GenerateBoxUVs(mesh, safeScale);
    SyncUVLayers(mesh);
    return;
  }
  axis = ClampInt(axis, 0, 2);
  const int a = axis;
  const int b = (axis + 1) % 3;
  const int c = (axis + 2) % 3;
  const float extent = std::max(box.max[static_cast<size_t>(c)] - box.min[static_cast<size_t>(c)], 1.0e-5f);
  const float radius = std::max({box.max.x - box.min.x, box.max.y - box.min.y, box.max.z - box.min.z}) * 0.5f;
  mesh.cornerUV.clear();
  mesh.cornerUV.reserve(mesh.CornerCount());
  for (int f = 0; f < mesh.FaceCount(); ++f) {
    const Vec3 n = FaceNormal(mesh, f);
    const float cap = std::fabs(n[static_cast<size_t>(a)]);
    for (int v : mesh.faces[static_cast<size_t>(f)].v) {
      if (v < 0 || v >= mesh.VertexCount()) {
        mesh.cornerUV.push_back({0.0f, 0.0f});
        continue;
      }
      const Vec3 p = mesh.positions[static_cast<size_t>(v)] - center;
      Vec2 uv{0.0f, 0.0f};
      if (mode == 1) {
        if (cap > 0.7f) {
          uv = {p[static_cast<size_t>(b)] / safeScale + 0.5f, p[static_cast<size_t>(c)] / safeScale + 0.5f};
        } else {
          const float ang = std::atan2(p[static_cast<size_t>(b)], p[static_cast<size_t>(c)]);
          const float h = (mesh.positions[static_cast<size_t>(v)][static_cast<size_t>(a)] - box.min[static_cast<size_t>(a)]) / extent;
          uv = {ang / (2.0f * kPi) + 0.5f, h};
        }
      } else {
        const float r = std::max(radius, 1.0e-5f);
        const float na = Clamp(p[static_cast<size_t>(a)] / r, -1.0f, 1.0f);
        float ang = 0.0f;
        if (a == 1) ang = std::atan2(p.x, p.z);
        else if (a == 0) ang = std::atan2(p.z, p.y);
        else ang = std::atan2(p.x, p.y);
        uv = {ang / (2.0f * kPi) + 0.5f, 0.5f - std::asin(na) / kPi};
      }
      mesh.cornerUV.push_back(uv);
    }
  }
  SyncUVLayers(mesh);
}

void ProjectMeshUVCamera(Mesh& mesh, const std::vector<Vec3>& worldPositions, const Mat4& viewProj) {
  SyncUVLayers(mesh);
  mesh.cornerUV.clear();
  mesh.cornerUV.reserve(mesh.CornerCount());
  auto projectVertex = [&](int v) -> Vec2 {
    if (v < 0 || v >= static_cast<int>(worldPositions.size())) return {0.0f, 0.0f};
    const Vec3& w = worldPositions[static_cast<size_t>(v)];
    const Vec4 clip = Mat4MulVec4(viewProj, {w.x, w.y, w.z, 1.0f});
    if (std::fabs(clip.w) < 1.0e-6f) return {0.5f, 0.5f};
    const float nx = clip.x / clip.w;
    const float ny = clip.y / clip.w;
    return {nx * 0.5f + 0.5f, ny * 0.5f + 0.5f};
  };
  for (int f = 0; f < mesh.FaceCount(); ++f) {
    for (int v : mesh.faces[static_cast<size_t>(f)].v) mesh.cornerUV.push_back(projectVertex(v));
  }
  SyncUVLayers(mesh);
}

UVPackResult PackMeshUV(Mesh& mesh, float margin, bool allowRotate) {
  UVPackResult result;
  SyncUVLayers(mesh);
  if (mesh.cornerUV.size() != mesh.CornerCount() || mesh.FaceCount() == 0) return result;
  const UVIslandSet islands = ComputeUVIslands(mesh);
  if (islands.count == 0) return result;
  margin = Clamp(margin, 0.0f, 0.2f);
  std::vector<IslandBox> boxes;
  boxes.reserve(static_cast<size_t>(islands.count));
  for (const std::vector<int>& islandFaces : islands.islands) {
    IslandBox box;
    box.mn = {std::numeric_limits<float>::max(), std::numeric_limits<float>::max()};
    box.mx = {-std::numeric_limits<float>::max(), -std::numeric_limits<float>::max()};
    for (int f : islandFaces) {
      const Face& face = mesh.faces[static_cast<size_t>(f)];
      const size_t base = CornerOffset(mesh, f);
      for (size_t k = 0; k < face.v.size(); ++k) {
        box.corners.push_back(base + k);
        const Vec2& p = mesh.cornerUV[base + k];
        box.mn.x = std::min(box.mn.x, p.x);
        box.mn.y = std::min(box.mn.y, p.y);
        box.mx.x = std::max(box.mx.x, p.x);
        box.mx.y = std::max(box.mx.y, p.y);
      }
    }
    if (box.corners.empty()) continue;
    box.w = std::max(box.mx.x - box.mn.x, 1.0e-5f);
    box.h = std::max(box.mx.y - box.mn.y, 1.0e-5f);
    if (allowRotate && box.h > box.w) box.rotate = true;
    box.rmn = {std::numeric_limits<float>::max(), std::numeric_limits<float>::max()};
    box.rmx = {-std::numeric_limits<float>::max(), -std::numeric_limits<float>::max()};
    const Vec2 center{(box.mn.x + box.mx.x) * 0.5f, (box.mn.y + box.mx.y) * 0.5f};
    for (size_t corner : box.corners) {
      const Vec2& p = mesh.cornerUV[corner];
      const Vec2 q = box.rotate ? Vec2{-(p.y - center.y), p.x - center.x} : Vec2{p.x - center.x, p.y - center.y};
      box.rmn.x = std::min(box.rmn.x, q.x);
      box.rmn.y = std::min(box.rmn.y, q.y);
      box.rmx.x = std::max(box.rmx.x, q.x);
      box.rmx.y = std::max(box.rmx.y, q.y);
    }
    boxes.push_back(std::move(box));
  }
  if (boxes.empty()) return result;

  auto fit = [&](float scale, std::vector<Vec2>* positions) -> bool {
    struct Item {
      int index;
      float w;
      float h;
    };
    std::vector<Item> items;
    items.reserve(boxes.size());
    float maxW = 0.0f;
    float maxH = 0.0f;
    for (size_t i = 0; i < boxes.size(); ++i) {
      const float w = std::max(boxes[i].rmx.x - boxes[i].rmn.x, 1.0e-5f) * scale;
      const float h = std::max(boxes[i].rmx.y - boxes[i].rmn.y, 1.0e-5f) * scale;
      items.push_back({static_cast<int>(i), w, h});
      maxW = std::max(maxW, w);
      maxH = std::max(maxH, h);
    }
    if (maxW > 1.0f - 2.0f * margin + 1.0e-5f || maxH > 1.0f - 2.0f * margin + 1.0e-5f) return false;
    std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) {
      if (std::fabs(a.h - b.h) > 1.0e-6f) return a.h > b.h;
      if (std::fabs(a.w - b.w) > 1.0e-6f) return a.w > b.w;
      return a.index < b.index;
    });
    if (positions) positions->assign(boxes.size(), Vec2{0.0f, 0.0f});
    float x = margin;
    float y = margin;
    float rowH = 0.0f;
    for (const Item& item : items) {
      if (x + item.w > 1.0f - margin + 1.0e-5f && x > margin + 1.0e-6f) {
        x = margin;
        y += rowH + margin;
        rowH = 0.0f;
      }
      if (y + item.h > 1.0f - margin + 1.0e-5f) return false;
      if (positions) (*positions)[static_cast<size_t>(item.index)] = {x, y};
      x += item.w + margin;
      rowH = std::max(rowH, item.h);
    }
    return true;
  };

  float maxDim = 0.0f;
  for (const IslandBox& b : boxes) {
    maxDim = std::max({maxDim, b.rmx.x - b.rmn.x, b.rmx.y - b.rmn.y});
  }
  if (!fit(0.0f, nullptr)) return result;
  float lo = 0.0f;
  float hi = 1.0f / std::max(maxDim, 1.0e-5f);
  int grow = 0;
  while (fit(hi, nullptr) && grow < 30) {
    lo = hi;
    hi *= 2.0f;
    grow++;
  }
  // If hi already fails, keep lo = 0. Binary search the largest fitting scale.
  if (lo > hi) lo = 0.0f;
  for (int it = 0; it < 36; ++it) {
    const float mid = (lo + hi) * 0.5f;
    if (fit(mid, nullptr)) lo = mid;
    else hi = mid;
  }
  std::vector<Vec2> positions;
  if (!fit(lo, &positions)) return result;
  for (size_t i = 0; i < boxes.size(); ++i) {
    IslandBox& box = boxes[i];
    const Vec2 center{(box.mn.x + box.mx.x) * 0.5f, (box.mn.y + box.mx.y) * 0.5f};
    for (size_t corner : box.corners) {
      const Vec2& p = mesh.cornerUV[corner];
      const Vec2 q = box.rotate ? Vec2{-(p.y - center.y), p.x - center.x} : Vec2{p.x - center.x, p.y - center.y};
      const Vec2 norm{q.x - box.rmn.x, q.y - box.rmn.y};
      mesh.cornerUV[corner] = {Clamp(positions[i].x + norm.x * lo, 0.0f, 1.0f),
                               Clamp(positions[i].y + norm.y * lo, 0.0f, 1.0f)};
    }
  }
  SyncUVLayers(mesh);
  result.ok = true;
  result.islands = static_cast<int>(boxes.size());
  result.scale = lo;
  return result;
}

UVFaceMetrics MeasureUV(const Mesh& mesh, bool detectOverlap) {
  UVFaceMetrics metrics;
  const int faces = mesh.FaceCount();
  metrics.stretch.assign(static_cast<size_t>(faces), 0.0f);
  metrics.overlap.assign(static_cast<size_t>(faces), 0);
  if (faces == 0 || mesh.cornerUV.size() != mesh.CornerCount()) return metrics;
  std::vector<float> density(static_cast<size_t>(faces), 0.0f);
  std::vector<float> valid;
  valid.reserve(static_cast<size_t>(faces));
  for (int f = 0; f < faces; ++f) {
    const Face& face = mesh.faces[static_cast<size_t>(f)];
    const size_t base = CornerOffset(mesh, f);
    std::vector<Vec2> pts;
    pts.reserve(face.v.size());
    for (size_t k = 0; k < face.v.size(); ++k) pts.push_back(mesh.cornerUV[base + k]);
    const float uvArea = std::fabs(SignedArea2D(pts));
    const float area3d = FaceArea(mesh, f);
    if (area3d > 1.0e-10f && uvArea > 1.0e-12f) {
      density[static_cast<size_t>(f)] = std::sqrt(uvArea / area3d);
    }
    valid.push_back(density[static_cast<size_t>(f)]);
  }
  if (!valid.empty()) {
    std::sort(valid.begin(), valid.end());
    metrics.medianDensity = valid[valid.size() / 2];
  }
  if (metrics.medianDensity > 1.0e-10f) {
    for (int f = 0; f < faces; ++f) {
      const float d = density[static_cast<size_t>(f)] / metrics.medianDensity;
      metrics.stretch[static_cast<size_t>(f)] = std::fabs(d - 1.0f);
    }
  }
  if (!detectOverlap) return metrics;

  struct Item {
    int face;
    float minU;
    float maxU;
    float minV;
    float maxV;
    std::vector<std::array<Vec2, 3>> tris;
  };
  std::vector<Item> items;
  items.reserve(static_cast<size_t>(faces));
  for (int f = 0; f < faces; ++f) {
    auto tris = FaceUVTriangles(mesh, f);
    if (tris.empty()) continue;
    Item item;
    item.face = f;
    item.minU = std::numeric_limits<float>::max();
    item.minV = std::numeric_limits<float>::max();
    item.maxU = -item.minU;
    item.maxV = -item.minV;
    const Face& face = mesh.faces[static_cast<size_t>(f)];
    const size_t base = CornerOffset(mesh, f);
    for (size_t k = 0; k < face.v.size(); ++k) {
      const Vec2& p = mesh.cornerUV[base + k];
      item.minU = std::min(item.minU, p.x);
      item.minV = std::min(item.minV, p.y);
      item.maxU = std::max(item.maxU, p.x);
      item.maxV = std::max(item.maxV, p.y);
    }
    item.tris = std::move(tris);
    items.push_back(std::move(item));
  }
  std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.minU < b.minU; });
  for (size_t i = 0; i < items.size(); ++i) {
    const Item& a = items[i];
    for (size_t j = i + 1; j < items.size(); ++j) {
      const Item& b = items[j];
      if (b.minU >= a.maxU - 1.0e-6f) break;
      if (b.minV >= a.maxV - 1.0e-6f || b.maxV <= a.minV + 1.0e-6f) continue;
      const Face& fa = mesh.faces[static_cast<size_t>(a.face)];
      const Face& fb = mesh.faces[static_cast<size_t>(b.face)];
      bool shareVertex = false;
      for (int va : fa.v) {
        for (int vb : fb.v) {
          if (va == vb) {
            shareVertex = true;
            break;
          }
        }
        if (shareVertex) break;
      }
      if (shareVertex) continue;
      bool hit = false;
      for (const auto& ta : a.tris) {
        for (const auto& tb : b.tris) {
          if (TrianglesOverlap2D(ta.data(), tb.data())) {
            hit = true;
            break;
          }
        }
        if (hit) break;
      }
      if (hit) {
        metrics.overlap[static_cast<size_t>(a.face)] = 1;
        metrics.overlap[static_cast<size_t>(b.face)] = 1;
      }
    }
  }
  return metrics;
}

bool StitchUVSeams(Mesh& mesh, const std::vector<uint64_t>& selectedEdges) {
  if (selectedEdges.empty() || mesh.cornerUV.size() != mesh.CornerCount()) return false;
  const UVIslandSet islands = ComputeUVIslands(mesh);
  const Topology topo = BuildTopology(mesh);
  UnionFind uf(islands.count);
  bool changed = false;
  for (uint64_t key : selectedEdges) {
    const EdgeAttribute* attr = FindEdgeAttribute(mesh, key);
    if (!attr || !(attr->flags & kEdgeSeam)) continue;
    auto it = topo.edgeMap.find(key);
    if (it == topo.edgeMap.end()) continue;
    const int e = it->second;
    if (topo.edgeFaces[static_cast<size_t>(e)].size() != 2) continue;
    const int f0 = topo.edgeFaces[static_cast<size_t>(e)][0];
    const int f1 = topo.edgeFaces[static_cast<size_t>(e)][1];
    const int i0 = islands.faceIsland[static_cast<size_t>(f0)];
    const int i1 = islands.faceIsland[static_cast<size_t>(f1)];
    if (uf.Find(i0) == uf.Find(i1)) continue;
    const int va = static_cast<int>(key >> 32);
    const int vb = static_cast<int>(key & 0xffffffffull);
    const Vec2 s0 = mesh.cornerUV[CornerIndex(mesh, f1, va)];
    const Vec2 s1 = mesh.cornerUV[CornerIndex(mesh, f1, vb)];
    const Vec2 t0 = mesh.cornerUV[CornerIndex(mesh, f0, va)];
    const Vec2 t1 = mesh.cornerUV[CornerIndex(mesh, f0, vb)];
    auto solveRigid = [](const Vec2& a0, const Vec2& a1, const Vec2& b0, const Vec2& b1,
                         double* outCos, double* outSin, double* outTx, double* outTy) -> double {
      const double ax = static_cast<double>(a1.x) - a0.x;
      const double ay = static_cast<double>(a1.y) - a0.y;
      const double bx = static_cast<double>(b1.x) - b0.x;
      const double by = static_cast<double>(b1.y) - b0.y;
      const double alen = std::max(std::sqrt(ax * ax + ay * ay), 1.0e-12);
      const double blen = std::max(std::sqrt(bx * bx + by * by), 1.0e-12);
      const double c = (ax * bx + ay * by) / (alen * blen);
      const double s = (ay * bx - ax * by) / (alen * blen);
      const double tx = static_cast<double>(b0.x) - (c * a0.x - s * a0.y);
      const double ty = static_cast<double>(b0.y) - (s * a0.x + c * a0.y);
      const double r0x = c * a0.x - s * a0.y + tx - b0.x;
      const double r0y = s * a0.x + c * a0.y + ty - b0.y;
      const double r1x = c * a1.x - s * a1.y + tx - b1.x;
      const double r1y = s * a1.x + c * a1.y + ty - b1.y;
      *outCos = c;
      *outSin = s;
      *outTx = tx;
      *outTy = ty;
      return std::sqrt(r0x * r0x + r0y * r0y + r1x * r1x + r1y * r1y);
    };
    double c1, sn1, tx1, ty1, c2, sn2, tx2, ty2;
    const double err1 = solveRigid(s0, s1, t0, t1, &c1, &sn1, &tx1, &ty1);
    const double err2 = solveRigid(s1, s0, t0, t1, &c2, &sn2, &tx2, &ty2);
    const bool useSecond = err2 < err1;
    const double c = useSecond ? c2 : c1;
    const double s = useSecond ? sn2 : sn1;
    const double tx = useSecond ? tx2 : tx1;
    const double ty = useSecond ? ty2 : ty1;
    for (int f : islands.islands[static_cast<size_t>(i1)]) {
      const Face& face = mesh.faces[static_cast<size_t>(f)];
      const size_t base = CornerOffset(mesh, f);
      for (size_t k = 0; k < face.v.size(); ++k) {
        const Vec2& p = mesh.cornerUV[base + k];
        const double nx = c * p.x - s * p.y + tx;
        const double ny = s * p.x + c * p.y + ty;
        mesh.cornerUV[base + k] = {static_cast<float>(nx), static_cast<float>(ny)};
      }
    }
    uf.Unite(i0, i1);
    ClearSeamFlag(mesh, key);
    changed = true;
  }
  if (changed) SyncUVLayers(mesh);
  return changed;
}

bool WeldUVSeams(Mesh& mesh, const std::vector<uint64_t>& selectedEdges) {
  if (selectedEdges.empty() || mesh.cornerUV.size() != mesh.CornerCount()) return false;
  const Topology topo = BuildTopology(mesh);
  bool changed = false;
  for (uint64_t key : selectedEdges) {
    auto it = topo.edgeMap.find(key);
    if (it == topo.edgeMap.end()) continue;
    const int e = it->second;
    if (topo.edgeFaces[static_cast<size_t>(e)].size() != 2) continue;
    const int f0 = topo.edgeFaces[static_cast<size_t>(e)][0];
    const int f1 = topo.edgeFaces[static_cast<size_t>(e)][1];
    const int a = topo.edges[static_cast<size_t>(e)].a;
    const int b = topo.edges[static_cast<size_t>(e)].b;
    for (int v : {a, b}) {
      const size_t c0 = CornerIndex(mesh, f0, v);
      const size_t c1 = CornerIndex(mesh, f1, v);
      const Vec2 avg{(mesh.cornerUV[c0].x + mesh.cornerUV[c1].x) * 0.5f,
                     (mesh.cornerUV[c0].y + mesh.cornerUV[c1].y) * 0.5f};
      auto farFrom = [&](const Vec2& p) {
        const float dx = p.x - avg.x;
        const float dy = p.y - avg.y;
        return dx * dx + dy * dy > 1.0e-12f;
      };
      if (farFrom(mesh.cornerUV[c0]) || farFrom(mesh.cornerUV[c1])) changed = true;
      mesh.cornerUV[c0] = avg;
      mesh.cornerUV[c1] = avg;
    }
    if (IsSeamEdge(mesh, key)) {
      ClearSeamFlag(mesh, key);
      changed = true;
    }
  }
  if (changed) SyncUVLayers(mesh);
  return changed;
}

bool SetUVTexelDensity(Mesh& mesh, float pixelsPerUnit, float textureSize, const std::vector<uint8_t>* faceMask) {
  SyncUVLayers(mesh);
  if (mesh.cornerUV.size() != mesh.CornerCount() || mesh.FaceCount() == 0) return false;
  const float target = std::max(pixelsPerUnit, 1.0e-4f) / std::max(textureSize, 1.0f);
  const UVIslandSet islands = ComputeUVIslands(mesh);
  bool any = false;
  for (const std::vector<int>& islandFaces : islands.islands) {
    bool use = !faceMask || faceMask->empty();
    if (faceMask && !faceMask->empty()) {
      double area3d = 0.0;
      for (int f : islandFaces) {
        if (f >= 0 && f < static_cast<int>(faceMask->size()) && (*faceMask)[static_cast<size_t>(f)]) {
          use = true;
          break;
        }
      }
      (void)area3d;
    }
    if (!use) continue;
    double area3d = 0.0;
    double areaUv = 0.0;
    Vec2 mn{std::numeric_limits<float>::max(), std::numeric_limits<float>::max()};
    Vec2 mx{-std::numeric_limits<float>::max(), -std::numeric_limits<float>::max()};
    std::vector<size_t> corners;
    for (int f : islandFaces) {
      const Face& face = mesh.faces[static_cast<size_t>(f)];
      const size_t base = CornerOffset(mesh, f);
      std::vector<Vec2> pts;
      for (size_t k = 0; k < face.v.size(); ++k) {
        const Vec2& p = mesh.cornerUV[base + k];
        corners.push_back(base + k);
        pts.push_back(p);
        mn.x = std::min(mn.x, p.x);
        mn.y = std::min(mn.y, p.y);
        mx.x = std::max(mx.x, p.x);
        mx.y = std::max(mx.y, p.y);
      }
      area3d += FaceArea(mesh, f);
      areaUv += std::fabs(SignedArea2D(pts));
    }
    if (area3d <= 1.0e-12 || areaUv <= 1.0e-12 || corners.empty()) continue;
    const double density = std::sqrt(areaUv / area3d);
    const float factor = static_cast<float>(target / std::max(density, 1.0e-12));
    if (!std::isfinite(factor) || factor <= 0.0f) continue;
    const Vec2 center{(mn.x + mx.x) * 0.5f, (mn.y + mx.y) * 0.5f};
    for (size_t c : corners) {
      const Vec2& p = mesh.cornerUV[c];
      mesh.cornerUV[c] = {center.x + (p.x - center.x) * factor, center.y + (p.y - center.y) * factor};
    }
    any = true;
  }
  (void)textureSize;
  if (any) SyncUVLayers(mesh);
  return any;
}

bool CopyUVTexelDensity(Mesh& mesh, bool all, const std::vector<uint8_t>* faceMask) {
  SyncUVLayers(mesh);
  if (mesh.cornerUV.size() != mesh.CornerCount() || mesh.FaceCount() == 0) return false;
  const UVIslandSet islands = ComputeUVIslands(mesh);
  if (islands.count == 0) return false;
  const bool useMask = faceMask && !faceMask->empty() && faceMask->size() == mesh.faces.size();
  std::vector<uint8_t> islandSelected(static_cast<size_t>(islands.count), 0);
  if (useMask) {
    for (int f = 0; f < mesh.FaceCount(); ++f) {
      if ((*faceMask)[static_cast<size_t>(f)]) islandSelected[static_cast<size_t>(islands.faceIsland[static_cast<size_t>(f)])] = 1;
    }
  }
  int sourceIsland = 0;
  if (useMask) {
    for (int i = 0; i < islands.count; ++i) {
      if (islandSelected[static_cast<size_t>(i)]) {
        sourceIsland = i;
        break;
      }
    }
  }
  auto islandDensity = [&](int island) -> double {
    double area3d = 0.0;
    double areaUv = 0.0;
    for (int f : islands.islands[static_cast<size_t>(island)]) {
      const Face& face = mesh.faces[static_cast<size_t>(f)];
      const size_t base = CornerOffset(mesh, f);
      std::vector<Vec2> pts;
      for (size_t k = 0; k < face.v.size(); ++k) pts.push_back(mesh.cornerUV[base + k]);
      area3d += FaceArea(mesh, f);
      areaUv += std::fabs(SignedArea2D(pts));
    }
    if (area3d <= 1.0e-12 || areaUv <= 1.0e-12) return 0.0;
    return std::sqrt(areaUv / area3d);
  };
  const double sourceDensity = islandDensity(sourceIsland);
  if (sourceDensity <= 1.0e-12) return false;
  bool changed = false;
  for (int i = 0; i < islands.count; ++i) {
    if (i == sourceIsland) continue;
    if (!all && useMask && !islandSelected[static_cast<size_t>(i)]) continue;
    const double density = islandDensity(i);
    if (density <= 1.0e-12) continue;
    const float factor = static_cast<float>(sourceDensity / density);
    Vec2 mn{std::numeric_limits<float>::max(), std::numeric_limits<float>::max()};
    Vec2 mx{-std::numeric_limits<float>::max(), -std::numeric_limits<float>::max()};
    for (int f : islands.islands[static_cast<size_t>(i)]) {
      const Face& face = mesh.faces[static_cast<size_t>(f)];
      const size_t base = CornerOffset(mesh, f);
      for (size_t k = 0; k < face.v.size(); ++k) {
        const Vec2& p = mesh.cornerUV[base + k];
        mn.x = std::min(mn.x, p.x);
        mn.y = std::min(mn.y, p.y);
        mx.x = std::max(mx.x, p.x);
        mx.y = std::max(mx.y, p.y);
      }
    }
    const Vec2 center{(mn.x + mx.x) * 0.5f, (mn.y + mx.y) * 0.5f};
    for (int f : islands.islands[static_cast<size_t>(i)]) {
      const Face& face = mesh.faces[static_cast<size_t>(f)];
      const size_t base = CornerOffset(mesh, f);
      for (size_t k = 0; k < face.v.size(); ++k) {
        Vec2& p = mesh.cornerUV[base + k];
        p.x = center.x + (p.x - center.x) * factor;
        p.y = center.y + (p.y - center.y) * factor;
      }
    }
    changed = true;
  }
  if (changed) SyncUVLayers(mesh);
  return changed;
}

bool UVTransformFaces(Mesh& mesh, const std::vector<uint8_t>& faceMask, int kind, float value, int axis) {
  SyncUVLayers(mesh);
  if (mesh.cornerUV.size() != mesh.CornerCount() || mesh.FaceCount() == 0) return false;
  const bool useMask = !faceMask.empty() && faceMask.size() == mesh.faces.size();
  std::vector<size_t> corners;
  Vec2 mn{std::numeric_limits<float>::max(), std::numeric_limits<float>::max()};
  Vec2 mx{-std::numeric_limits<float>::max(), -std::numeric_limits<float>::max()};
  for (int f = 0; f < mesh.FaceCount(); ++f) {
    if (useMask && !faceMask[static_cast<size_t>(f)]) continue;
    const Face& face = mesh.faces[static_cast<size_t>(f)];
    const size_t base = CornerOffset(mesh, f);
    for (size_t k = 0; k < face.v.size(); ++k) {
      corners.push_back(base + k);
      const Vec2& p = mesh.cornerUV[base + k];
      mn.x = std::min(mn.x, p.x);
      mn.y = std::min(mn.y, p.y);
      mx.x = std::max(mx.x, p.x);
      mx.y = std::max(mx.y, p.y);
    }
  }
  if (corners.empty()) return false;
  const Vec2 center{(mn.x + mx.x) * 0.5f, (mn.y + mx.y) * 0.5f};
  if (kind == 0) {
    for (size_t c : corners) {
      if (axis == 1) mesh.cornerUV[c].y += value;
      else mesh.cornerUV[c].x += value;
    }
  } else if (kind == 2) {
    const float rad = value * kPi / 180.0f;
    const float cs = std::cos(rad);
    const float sn = std::sin(rad);
    for (size_t c : corners) {
      const Vec2 p = mesh.cornerUV[c] - center;
      mesh.cornerUV[c] = {center.x + p.x * cs - p.y * sn, center.y + p.x * sn + p.y * cs};
    }
  } else if (kind == 3) {
    const float s = value;
    for (size_t c : corners) {
      const Vec2 p = mesh.cornerUV[c] - center;
      mesh.cornerUV[c] = {center.x + p.x * s, center.y + p.y * s};
    }
  } else if (kind == 4) {
    for (size_t c : corners) {
      if (axis == 1) mesh.cornerUV[c].y = center.y - (mesh.cornerUV[c].y - center.y);
      else mesh.cornerUV[c].x = center.x - (mesh.cornerUV[c].x - center.x);
    }
  } else {
    return false;
  }
  SyncUVLayers(mesh);
  return true;
}

bool UVAlignFaces(Mesh& mesh, const std::vector<uint8_t>& faceMask, int axis, int mode) {
  SyncUVLayers(mesh);
  if (mesh.cornerUV.size() != mesh.CornerCount()) return false;
  const UVIslandSet islands = ComputeUVIslands(mesh);
  const bool useMask = !faceMask.empty() && faceMask.size() == mesh.faces.size();
  std::vector<int> chosen;
  for (int i = 0; i < islands.count; ++i) {
    bool any = !useMask;
    if (useMask) {
      for (int f : islands.islands[static_cast<size_t>(i)]) {
        if (faceMask[static_cast<size_t>(f)]) {
          any = true;
          break;
        }
      }
    }
    if (any) chosen.push_back(i);
  }
  if (chosen.empty()) return false;
  struct Box {
    int island;
    float mn;
    float mx;
  };
  std::vector<Box> boxes;
  float globalMin = std::numeric_limits<float>::max();
  float globalMax = -globalMin;
  for (int island : chosen) {
    float mn = std::numeric_limits<float>::max();
    float mx = -mn;
    for (int f : islands.islands[static_cast<size_t>(island)]) {
      const Face& face = mesh.faces[static_cast<size_t>(f)];
      const size_t base = CornerOffset(mesh, f);
      for (size_t k = 0; k < face.v.size(); ++k) {
        const float v = axis == 1 ? mesh.cornerUV[base + k].y : mesh.cornerUV[base + k].x;
        mn = std::min(mn, v);
        mx = std::max(mx, v);
      }
    }
    boxes.push_back({island, mn, mx});
    globalMin = std::min(globalMin, mn);
    globalMax = std::max(globalMax, mx);
  }
  for (const Box& box : boxes) {
    float shift = 0.0f;
    if (mode == 0) shift = globalMin - box.mn;
    else if (mode == 1) shift = (globalMin + globalMax) * 0.5f - (box.mn + box.mx) * 0.5f;
    else shift = globalMax - box.mx;
    if (std::fabs(shift) < 1.0e-9f) continue;
    for (int f : islands.islands[static_cast<size_t>(box.island)]) {
      const Face& face = mesh.faces[static_cast<size_t>(f)];
      const size_t base = CornerOffset(mesh, f);
      for (size_t k = 0; k < face.v.size(); ++k) {
        if (axis == 1) mesh.cornerUV[base + k].y += shift;
        else mesh.cornerUV[base + k].x += shift;
      }
    }
  }
  SyncUVLayers(mesh);
  return true;
}

float UVBoundsWidth(const Mesh& mesh) {
  if (mesh.cornerUV.empty()) return 0.0f;
  float mn = std::numeric_limits<float>::max();
  float mx = -mn;
  for (const Vec2& p : mesh.cornerUV) {
    mn = std::min(mn, p.x);
    mx = std::max(mx, p.x);
  }
  return mx - mn;
}

float UVBoundsHeight(const Mesh& mesh) {
  if (mesh.cornerUV.empty()) return 0.0f;
  float mn = std::numeric_limits<float>::max();
  float mx = -mn;
  for (const Vec2& p : mesh.cornerUV) {
    mn = std::min(mn, p.y);
    mx = std::max(mx, p.y);
  }
  return mx - mn;
}

std::vector<uint8_t> UVFaceMaskFromSelection(const Mesh& mesh, const Selection& sel, SelectionMode mode) {
  std::vector<uint8_t> mask(static_cast<size_t>(mesh.FaceCount()), 0);
  if (mode == SelectionMode::Object) {
    std::fill(mask.begin(), mask.end(), static_cast<uint8_t>(1));
    return mask;
  }
  if (mode == SelectionMode::Face && sel.faces.size() == mesh.faces.size()) {
    for (size_t f = 0; f < mask.size(); ++f) mask[f] = sel.faces[f] ? 1 : 0;
    return mask;
  }
  if (mode == SelectionMode::Vertex && sel.verts.size() == mesh.positions.size()) {
    for (int f = 0; f < mesh.FaceCount(); ++f) {
      for (int v : mesh.faces[static_cast<size_t>(f)].v) {
        if (v >= 0 && v < static_cast<int>(sel.verts.size()) && sel.verts[static_cast<size_t>(v)]) {
          mask[static_cast<size_t>(f)] = 1;
          break;
        }
      }
    }
    return mask;
  }
  if (mode == SelectionMode::Edge && !sel.edges.empty()) {
    for (int f = 0; f < mesh.FaceCount(); ++f) {
      const Face& face = mesh.faces[static_cast<size_t>(f)];
      const size_t n = face.v.size();
      for (size_t i = 0; i < n; ++i) {
        if (sel.edges.count(EdgeKey(face.v[i], face.v[(i + 1) % n])) > 0) {
          mask[static_cast<size_t>(f)] = 1;
          break;
        }
      }
    }
    return mask;
  }
  // Empty edit selection falls back to the whole mesh so UV tab operators
  // still work on the active object.
  if (sel.Empty()) std::fill(mask.begin(), mask.end(), static_cast<uint8_t>(1));
  return mask;
}

bool UVDistributeIslands(Mesh& mesh, const std::vector<uint8_t>& faceMask, int axis) {
  SyncUVLayers(mesh);
  if (mesh.cornerUV.size() != mesh.CornerCount() || mesh.FaceCount() == 0) return false;
  const UVIslandSet islands = ComputeUVIslands(mesh);
  if (islands.count < 3) return false;
  const bool useMask = !faceMask.empty() && faceMask.size() == mesh.faces.size();
  struct Item {
    int island;
    float mn;
    float mx;
    std::vector<size_t> corners;
  };
  std::vector<Item> items;
  for (int i = 0; i < islands.count; ++i) {
    bool use = !useMask;
    if (useMask) {
      for (int f : islands.islands[static_cast<size_t>(i)]) {
        if (faceMask[static_cast<size_t>(f)]) {
          use = true;
          break;
        }
      }
    }
    if (!use) continue;
    Item item;
    item.island = i;
    item.mn = std::numeric_limits<float>::max();
    item.mx = -item.mn;
    for (int f : islands.islands[static_cast<size_t>(i)]) {
      const Face& face = mesh.faces[static_cast<size_t>(f)];
      const size_t base = CornerOffset(mesh, f);
      for (size_t k = 0; k < face.v.size(); ++k) {
        item.corners.push_back(base + k);
        const float value = axis == 1 ? mesh.cornerUV[base + k].y : mesh.cornerUV[base + k].x;
        item.mn = std::min(item.mn, value);
        item.mx = std::max(item.mx, value);
      }
    }
    if (!item.corners.empty()) items.push_back(std::move(item));
  }
  if (items.size() < 3) return false;
  std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) {
    const float ca = (a.mn + a.mx) * 0.5f;
    const float cb = (b.mn + b.mx) * 0.5f;
    return ca < cb;
  });
  float globalMin = std::numeric_limits<float>::max();
  float globalMax = -globalMin;
  double widthSum = 0.0;
  for (const Item& item : items) {
    globalMin = std::min(globalMin, item.mn);
    globalMax = std::max(globalMax, item.mx);
    widthSum += static_cast<double>(item.mx - item.mn);
  }
  const double span = static_cast<double>(globalMax - globalMin);
  if (span <= 1.0e-9) return false;
  double gap = (span - widthSum) / static_cast<double>(items.size() - 1);
  if (gap < 0.0) gap = 0.0;
  double cursor = globalMin;
  for (size_t i = 0; i < items.size(); ++i) {
    const float shift = static_cast<float>(cursor - items[i].mn);
    if (std::fabs(shift) > 1.0e-9f) {
      for (size_t c : items[i].corners) {
        if (axis == 1) mesh.cornerUV[c].y += shift;
        else mesh.cornerUV[c].x += shift;
      }
    }
    cursor += static_cast<double>(items[i].mx - items[i].mn) + gap;
  }
  SyncUVLayers(mesh);
  return true;
}

int UVPickFace(const Mesh& mesh, const Vec2& uv, float tolerance) {
  if (mesh.cornerUV.size() != mesh.CornerCount()) return -1;
  int best = -1;
  float bestDist = std::numeric_limits<float>::max();
  for (int f = 0; f < mesh.FaceCount(); ++f) {
    auto tris = FaceUVTriangles(mesh, f);
    for (const auto& tri : tris) {
      if (PointInTriangle2D(uv, tri[0], tri[1], tri[2])) {
        // Prefer the interior hit; ties keep the lowest face index.
        return f;
      }
      for (int e = 0; e < 3; ++e) {
        const Vec2& a = tri[static_cast<size_t>(e)];
        const Vec2& b = tri[static_cast<size_t>((e + 1) % 3)];
        const float dx = b.x - a.x;
        const float dy = b.y - a.y;
        const float len2 = dx * dx + dy * dy;
        float t = len2 > 1.0e-12f ? ((uv.x - a.x) * dx + (uv.y - a.y) * dy) / len2 : 0.0f;
        t = Clamp(t, 0.0f, 1.0f);
        const float px = a.x + dx * t;
        const float py = a.y + dy * t;
        const float d = std::hypot(uv.x - px, uv.y - py);
        if (d <= tolerance && d < bestDist) {
          bestDist = d;
          best = f;
        }
      }
    }
  }
  return best;
}

bool ExportUVLayout(const Mesh& mesh, const std::string& path, bool png, int imageSize, float lineWidth,
                    bool transparent) {
  if (mesh.cornerUV.size() != mesh.CornerCount() || mesh.FaceCount() == 0) return false;
  const int size = ClampInt(imageSize, 64, 8192);
  const UVIslandSet islands = ComputeUVIslands(mesh, true);
  static const uint8_t palette[8][3] = {
      {244, 162, 97}, {94, 196, 214}, {132, 204, 120}, {230, 208, 110},
      {226, 132, 150}, {162, 148, 226}, {104, 198, 178}, {232, 120, 96}};
  auto islandColor = [&](int f, uint8_t rgb[3]) {
    const int island = (f >= 0 && f < static_cast<int>(islands.faceIsland.size())) ? islands.faceIsland[static_cast<size_t>(f)] : 0;
    const uint8_t* c = palette[static_cast<size_t>(island >= 0 ? island : 0) % 8];
    rgb[0] = c[0];
    rgb[1] = c[1];
    rgb[2] = c[2];
  };
  if (!png) {
    std::ofstream out(path, std::ios::trunc);
    if (!out) return false;
    out << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";
    out << "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"" << size << "\" height=\"" << size
        << "\" viewBox=\"0 0 " << size << " " << size << "\">\n";
    if (!transparent) out << "<rect width=\"100%\" height=\"100%\" fill=\"#141416\"/>\n";
    const float stroke = std::max(lineWidth, 0.25f);
    for (int f = 0; f < mesh.FaceCount(); ++f) {
      uint8_t rgb[3];
      islandColor(f, rgb);
      char hex[16];
      std::snprintf(hex, sizeof(hex), "#%02X%02X%02X", rgb[0], rgb[1], rgb[2]);
      const Face& face = mesh.faces[static_cast<size_t>(f)];
      const size_t base = CornerOffset(mesh, f);
      out << "<polygon fill=\"none\" stroke=\"" << hex << "\" stroke-width=\"" << stroke << "\" points=\"";
      for (size_t k = 0; k < face.v.size(); ++k) {
        const Vec2& p = mesh.cornerUV[base + k];
        if (k > 0) out << " ";
        out << FmtUv(p.x * static_cast<float>(size)) << "," << FmtUv((1.0f - p.y) * static_cast<float>(size));
      }
      out << "\"/>\n";
    }
    out << "</svg>\n";
    return static_cast<bool>(out);
  }
  std::vector<uint8_t> pixels(static_cast<size_t>(size) * static_cast<size_t>(size) * 4, 0);
  if (!transparent) {
    for (size_t i = 0; i < static_cast<size_t>(size) * static_cast<size_t>(size); ++i) {
      pixels[i * 4 + 0] = 20;
      pixels[i * 4 + 1] = 20;
      pixels[i * 4 + 2] = 22;
      pixels[i * 4 + 3] = 255;
    }
  }
  auto plot = [&](int x, int y, const uint8_t rgb[3], float alpha) {
    if (x < 0 || y < 0 || x >= size || y >= size) return;
    uint8_t* px = &pixels[(static_cast<size_t>(y) * static_cast<size_t>(size) + static_cast<size_t>(x)) * 4];
    const float inv = 1.0f - alpha;
    px[0] = static_cast<uint8_t>(px[0] * inv + rgb[0] * alpha);
    px[1] = static_cast<uint8_t>(px[1] * inv + rgb[1] * alpha);
    px[2] = static_cast<uint8_t>(px[2] * inv + rgb[2] * alpha);
    px[3] = static_cast<uint8_t>(std::max<float>(px[3], 255.0f * alpha));
  };
  const float thickness = std::max(lineWidth, 0.5f);
  const float radius = thickness * 0.5f;
  const int stamp = static_cast<int>(std::ceil(radius));
  for (int f = 0; f < mesh.FaceCount(); ++f) {
    uint8_t rgb[3];
    islandColor(f, rgb);
    const Face& face = mesh.faces[static_cast<size_t>(f)];
    const size_t base = CornerOffset(mesh, f);
    for (size_t k = 0; k < face.v.size(); ++k) {
      const Vec2& a = mesh.cornerUV[base + k];
      const Vec2& b = mesh.cornerUV[base + (k + 1) % face.v.size()];
      const float ax = a.x * static_cast<float>(size);
      const float ay = (1.0f - a.y) * static_cast<float>(size);
      const float bx = b.x * static_cast<float>(size);
      const float by = (1.0f - b.y) * static_cast<float>(size);
      const int steps = std::max(1, static_cast<int>(std::ceil(std::hypot(bx - ax, by - ay) * 2.0f)));
      for (int s = 0; s <= steps; ++s) {
        const float t = static_cast<float>(s) / static_cast<float>(steps);
        const float cx = ax + (bx - ax) * t;
        const float cy = ay + (by - ay) * t;
        for (int oy = -stamp; oy <= stamp; ++oy) {
          for (int ox = -stamp; ox <= stamp; ++ox) {
            const float dx = static_cast<float>(static_cast<int>(std::floor(cx)) + ox) + 0.5f - cx;
            const float dy = static_cast<float>(static_cast<int>(std::floor(cy)) + oy) + 0.5f - cy;
            const float dist = std::hypot(dx, dy);
            if (dist <= radius + 0.5f) {
              const float alpha = Clamp(radius + 0.5f - dist, 0.0f, 1.0f);
              plot(static_cast<int>(std::floor(cx)) + ox, static_cast<int>(std::floor(cy)) + oy, rgb, alpha);
            }
          }
        }
      }
    }
  }
  return WritePngFile(path, pixels.data(), size, size);
}

}  // namespace caligo
