#include "caligo/ops.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <queue>
#include <tuple>
#include <unordered_map>
#include <unordered_set>

namespace caligo {
namespace {

void CollectSelectedVerts(const Mesh& mesh, const Selection& sel, SelectionMode mode,
                          std::vector<int>& out) {
  const int vertexCount = mesh.VertexCount();
  std::vector<uint8_t> mark(static_cast<size_t>(vertexCount), 0);
  if (mode == SelectionMode::Vertex) {
    for (int v = 0; v < vertexCount && v < static_cast<int>(sel.verts.size()); ++v) {
      if (sel.verts[v]) mark[static_cast<size_t>(v)] = 1;
    }
  } else if (mode == SelectionMode::Edge) {
    const Topology topo = BuildTopology(mesh);
    for (const Edge& e : topo.edges) {
      if (sel.edges.count(EdgeKey(e.a, e.b))) {
        if (e.a >= 0 && e.a < vertexCount) mark[static_cast<size_t>(e.a)] = 1;
        if (e.b >= 0 && e.b < vertexCount) mark[static_cast<size_t>(e.b)] = 1;
      }
    }
  } else if (mode == SelectionMode::Face) {
    for (int f = 0; f < mesh.FaceCount() && f < static_cast<int>(sel.faces.size()); ++f) {
      if (!sel.faces[f]) continue;
      for (int v : mesh.faces[static_cast<size_t>(f)].v) {
        if (v >= 0 && v < vertexCount) mark[static_cast<size_t>(v)] = 1;
      }
    }
  }
  for (int v = 0; v < vertexCount; ++v) {
    if (mark[static_cast<size_t>(v)]) out.push_back(v);
  }
}

Vec3 FaceNewellNormal(const Mesh& mesh, const Face& face) {
  Vec3 n{0.0f, 0.0f, 0.0f};
  const int count = static_cast<int>(face.v.size());
  for (int i = 0; i < count; ++i) {
    const Vec3& a = mesh.positions[static_cast<size_t>(face.v[static_cast<size_t>(i)])];
    const Vec3& b = mesh.positions[static_cast<size_t>(face.v[static_cast<size_t>((i + 1) % count)])];
    n.x += (a.y - b.y) * (a.z + b.z);
    n.y += (a.z - b.z) * (a.x + b.x);
    n.z += (a.x - b.x) * (a.y + b.y);
  }
  return n;
}

bool CollectEdgeLoop(const Mesh& mesh, const Selection& sel, std::vector<int>& loop) {
  loop.clear();
  const Topology topo = BuildTopology(mesh);
  std::vector<std::pair<int, int>> edges;
  for (const Edge& e : topo.edges) {
    if (sel.edges.count(EdgeKey(e.a, e.b))) edges.push_back({e.a, e.b});
  }
  if (edges.size() < 3) return false;
  std::unordered_map<int, std::vector<int>> adj;
  for (const auto& e : edges) {
    adj[e.first].push_back(e.second);
    adj[e.second].push_back(e.first);
  }
  for (const auto& kv : adj) {
    if (kv.second.size() != 2) return false;
  }
  const int start = edges.front().first;
  int prev = -1;
  int cur = start;
  std::unordered_set<int> used;
  while (true) {
    loop.push_back(cur);
    used.insert(cur);
    int next = -1;
    for (int nb : adj[cur]) {
      if (nb != prev) {
        next = nb;
        break;
      }
    }
    if (next < 0) return false;
    prev = cur;
    cur = next;
    if (cur == start) break;
    if (used.count(cur) || loop.size() > edges.size()) return false;
  }
  return loop.size() == edges.size();
}

struct KnifeHullPoint {
  float x = 0.0f;
  float y = 0.0f;
  int index = 0;
};

float Cross2(const KnifeHullPoint& o, const KnifeHullPoint& a, const KnifeHullPoint& b) {
  return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x);
}

}  // namespace

bool ExtrudeFacesAlong(Mesh& mesh, Selection& sel, const Vec3& offset, float normalScale) {
  if (sel.faces.size() != mesh.faces.size()) sel.Resize(mesh);
  std::vector<int> selected;
  for (int f = 0; f < mesh.FaceCount(); ++f) {
    if (sel.faces[f]) selected.push_back(f);
  }
  if (selected.empty()) return false;
  Vec3 regionNormal{0.0f, 0.0f, 0.0f};
  for (int f : selected) regionNormal += FaceNormal(mesh, f) * FaceArea(mesh, f);
  regionNormal = Normalize(regionNormal);
  const Vec3 lift = offset + regionNormal * normalScale;
  std::unordered_map<uint64_t, int> edgeCount;
  for (int f : selected) {
    const auto& verts = mesh.faces[f].v;
    const int n = static_cast<int>(verts.size());
    for (int i = 0; i < n; ++i) edgeCount[EdgeKey(verts[i], verts[(i + 1) % n])]++;
  }
  std::unordered_map<int, int> vmap;
  auto newVert = [&](int v) -> int {
    auto it = vmap.find(v);
    if (it != vmap.end()) return it->second;
    const int id = mesh.VertexCount();
    mesh.positions.push_back(mesh.positions[v] + lift);
    vmap.emplace(v, id);
    return id;
  };
  std::vector<Face> newSelected;
  newSelected.reserve(selected.size());
  for (int f : selected) {
    Face nf;
    for (int v : mesh.faces[f].v) nf.v.push_back(newVert(v));
    newSelected.push_back(std::move(nf));
  }
  std::vector<Face> sides;
  for (int f : selected) {
    const auto& verts = mesh.faces[f].v;
    const int n = static_cast<int>(verts.size());
    for (int i = 0; i < n; ++i) {
      const int a = verts[i];
      const int b = verts[(i + 1) % n];
      if (edgeCount[EdgeKey(a, b)] != 1) continue;
      sides.push_back({{a, b, newVert(b), newVert(a)}});
    }
  }
  for (size_t k = 0; k < selected.size(); ++k) mesh.faces[selected[k]] = newSelected[k];
  for (Face& side : sides) mesh.faces.push_back(std::move(side));
  sel.Resize(mesh);
  for (int f : selected) sel.faces[f] = 1;
  return true;
}

bool ExtrudeFacesIndividualAlong(Mesh& mesh, Selection& sel, const Vec3& offset, float normalScale) {
  if (sel.faces.size() != mesh.faces.size()) sel.Resize(mesh);
  std::vector<int> selected;
  for (int f = 0; f < mesh.FaceCount(); ++f) {
    if (sel.faces[f]) selected.push_back(f);
  }
  if (selected.empty()) return false;
  std::vector<Face> sides;
  for (int f : selected) {
    const Face original = mesh.faces[f];
    const int n = static_cast<int>(original.v.size());
    if (n < 3) continue;
    const Vec3 normal = FaceNormal(mesh, f);
    const Vec3 lift = offset + normal * normalScale;
    std::vector<int> ring(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) {
      ring[i] = mesh.VertexCount();
      mesh.positions.push_back(mesh.positions[original.v[i]] + lift);
    }
    for (int i = 0; i < n; ++i) {
      const int a = original.v[i];
      const int b = original.v[(i + 1) % n];
      sides.push_back({{a, b, ring[(i + 1) % n], ring[i]}});
    }
    mesh.faces[f] = Face{ring};
  }
  for (Face& side : sides) mesh.faces.push_back(std::move(side));
  sel.Resize(mesh);
  for (int f : selected) sel.faces[f] = 1;
  return true;
}

bool InsetFacesDepth(Mesh& mesh, Selection& sel, float amount, float depth, bool region) {
  const bool ok = region ? InsetRegionFaces(mesh, sel, amount) : InsetFaces(mesh, sel, amount);
  if (!ok) return false;
  if (std::fabs(depth) <= 1.0e-6f) return true;
  std::vector<int> selected;
  for (int f = 0; f < mesh.FaceCount() && f < static_cast<int>(sel.faces.size()); ++f) {
    if (sel.faces[f]) selected.push_back(f);
  }
  if (selected.empty()) return true;
  const int vertCount = mesh.VertexCount();
  std::vector<uint8_t> moved(static_cast<size_t>(vertCount), 0);
  if (region) {
    Vec3 normal{0.0f, 0.0f, 0.0f};
    for (int f : selected) normal += FaceNormal(mesh, f) * FaceArea(mesh, f);
    normal = Normalize(normal);
    if (LengthSq(normal) < 1.0e-12f) normal = Vec3{0.0f, 1.0f, 0.0f};
    for (int f : selected) {
      for (int v : mesh.faces[static_cast<size_t>(f)].v) {
        if (v < 0 || v >= vertCount || moved[static_cast<size_t>(v)]) continue;
        moved[static_cast<size_t>(v)] = 1;
        mesh.positions[static_cast<size_t>(v)] += normal * depth;
      }
    }
  } else {
    for (int f : selected) {
      const Vec3 normal = FaceNormal(mesh, f);
      for (int v : mesh.faces[static_cast<size_t>(f)].v) {
        if (v < 0 || v >= vertCount || moved[static_cast<size_t>(v)]) continue;
        moved[static_cast<size_t>(v)] = 1;
        mesh.positions[static_cast<size_t>(v)] += normal * depth;
      }
    }
  }
  return true;
}

bool SpinFacesEx(Mesh& mesh, Selection& sel, const Vec3& axisDir, const Vec3& pivot, float angleDeg, int steps,
                 bool duplicate, bool mergeEnds) {
  if (sel.faces.size() != mesh.faces.size()) sel.Resize(mesh);
  if (LengthSq(axisDir) < 1.0e-12f) return false;
  const Vec3 axis = Normalize(axisDir);
  steps = ClampInt(steps, 1, 96);
  const float total = Clamp(angleDeg, -360.0f, 360.0f) * kPi / 180.0f;
  if (std::fabs(total) < 1.0e-4f) return false;
  std::vector<int> selected;
  for (int f = 0; f < mesh.FaceCount(); ++f) {
    if (sel.faces[f]) selected.push_back(f);
  }
  if (selected.empty()) return false;
  const bool fullTurn = std::fabs(std::fabs(angleDeg) - 360.0f) < 0.01f;
  auto rotatePoint = [&](const Vec3& p, float angle) {
    const Vec3 v = p - pivot;
    const float c = std::cos(angle);
    const float s = std::sin(angle);
    return pivot + v * c + Cross(axis, v) * s + axis * (Dot(axis, v) * (1.0f - c));
  };
  std::vector<Face> added;
  std::vector<int> capFaces;
  for (int f : selected) {
    const Face profile = mesh.faces[f];
    const int n = static_cast<int>(profile.v.size());
    if (n < 3) continue;
    std::vector<int> startRing = profile.v;
    if (duplicate) {
      startRing.resize(static_cast<size_t>(n));
      for (int i = 0; i < n; ++i) {
        startRing[i] = mesh.VertexCount();
        mesh.positions.push_back(mesh.positions[static_cast<size_t>(profile.v[static_cast<size_t>(i)])]);
      }
      Face startCap;
      for (int i = n - 1; i >= 0; --i) startCap.v.push_back(startRing[static_cast<size_t>(i)]);
      added.push_back(std::move(startCap));
    }
    std::vector<int> prev = startRing;
    for (int k = 1; k <= steps; ++k) {
      const float angle = total * static_cast<float>(k) / static_cast<float>(steps);
      std::vector<int> cur(static_cast<size_t>(n));
      if (fullTurn && mergeEnds && k == steps) {
        cur = startRing;
      } else {
        for (int i = 0; i < n; ++i) {
          cur[static_cast<size_t>(i)] = mesh.VertexCount();
          mesh.positions.push_back(rotatePoint(mesh.positions[static_cast<size_t>(profile.v[static_cast<size_t>(i)])], angle));
        }
      }
      for (int i = 0; i < n; ++i) {
        const int j = (i + 1) % n;
        added.push_back({{prev[static_cast<size_t>(i)], prev[static_cast<size_t>(j)],
                          cur[static_cast<size_t>(j)], cur[static_cast<size_t>(i)]}});
      }
      if (k == steps && (!fullTurn || !mergeEnds)) {
        Face cap;
        for (int i = n - 1; i >= 0; --i) cap.v.push_back(cur[static_cast<size_t>(i)]);
        capFaces.push_back(static_cast<int>(added.size()));
        added.push_back(std::move(cap));
      }
      prev = std::move(cur);
    }
  }
  if (added.empty()) return false;
  const int firstAdded = mesh.FaceCount();
  for (Face& face : added) mesh.faces.push_back(std::move(face));
  if (fullTurn && mergeEnds) {
    WeldVertices(mesh, 1.0e-4f);
    CompactMesh(mesh);
  }
  sel.Resize(mesh);
  if (!capFaces.empty() && !(fullTurn && mergeEnds)) {
    for (int local : capFaces) {
      const int index = firstAdded + local;
      if (index >= 0 && index < static_cast<int>(sel.faces.size())) sel.faces[static_cast<size_t>(index)] = 1;
    }
  }
  return true;
}

bool BisectMeshEx(Mesh& mesh, Selection& sel, const Vec3& planePoint, const Vec3& planeNormal, bool fill,
                  int keepSide) {
  if (mesh.faces.empty() || LengthSq(planeNormal) < 1.0e-12f) return false;
  keepSide = ClampInt(keepSide, 0, 2);
  const Vec3 n = Normalize(planeNormal);
  const float eps = 1.0e-5f;
  std::unordered_map<uint64_t, int> cutVertex;
  auto cutOnEdge = [&](int a, int b) -> int {
    const uint64_t key = EdgeKey(a, b);
    auto it = cutVertex.find(key);
    if (it != cutVertex.end()) return it->second;
    const Vec3& pa = mesh.positions[static_cast<size_t>(a)];
    const Vec3& pb = mesh.positions[static_cast<size_t>(b)];
    const float da = Dot(n, pa - planePoint);
    const float db = Dot(n, pb - planePoint);
    float t = 0.5f;
    if (std::fabs(db - da) > 1.0e-12f) t = Clamp(-da / (db - da), 0.0f, 1.0f);
    const int idx = mesh.VertexCount();
    mesh.positions.push_back(Lerp(pa, pb, t));
    cutVertex.emplace(key, idx);
    return idx;
  };
  std::vector<Face> keptFaces;
  keptFaces.reserve(mesh.faces.size() + 8);
  std::vector<std::pair<int, int>> cutSegments;
  bool cut = false;
  auto keepFaceBySide = [&](int posCount, int negCount) {
    if (keepSide == 0) return true;
    if (posCount == 0 && negCount == 0) return true;
    if (keepSide == 1) return posCount > 0 || negCount == 0;
    return negCount > 0 || posCount == 0;
  };
  for (int f = 0; f < mesh.FaceCount(); ++f) {
    const Face face = mesh.faces[static_cast<size_t>(f)];
    const int count = static_cast<int>(face.v.size());
    if (count < 3) continue;
    std::vector<float> d(static_cast<size_t>(count));
    int posCount = 0;
    int negCount = 0;
    for (int i = 0; i < count; ++i) {
      d[static_cast<size_t>(i)] = Dot(n, mesh.positions[static_cast<size_t>(face.v[static_cast<size_t>(i)])] - planePoint);
      if (d[static_cast<size_t>(i)] > eps) posCount++;
      else if (d[static_cast<size_t>(i)] < -eps) negCount++;
    }
    if (posCount == 0 || negCount == 0) {
      if (keepFaceBySide(posCount, negCount)) keptFaces.push_back(face);
      continue;
    }
    cut = true;
    Face posFace;
    Face negFace;
    std::vector<int> faceCuts;
    for (int i = 0; i < count; ++i) {
      const int j = (i + 1) % count;
      const int vi = face.v[static_cast<size_t>(i)];
      const float di = d[static_cast<size_t>(i)];
      const float dj = d[static_cast<size_t>(j)];
      if (di >= -eps) posFace.v.push_back(vi);
      if (di <= eps) negFace.v.push_back(vi);
      if ((di > eps && dj < -eps) || (di < -eps && dj > eps)) {
        const int c = cutOnEdge(vi, face.v[static_cast<size_t>(j)]);
        posFace.v.push_back(c);
        negFace.v.push_back(c);
        faceCuts.push_back(c);
      }
    }
    if (faceCuts.size() >= 2) cutSegments.push_back({faceCuts[0], faceCuts[1]});
    if (keepSide == 0 || keepSide == 1) {
      if (posFace.v.size() >= 3) keptFaces.push_back(std::move(posFace));
    }
    if (keepSide == 0 || keepSide == 2) {
      if (negFace.v.size() >= 3) keptFaces.push_back(std::move(negFace));
    }
  }
  if (!cut) return false;

  if (fill && !cutSegments.empty()) {
    if (keepSide == 0) {
      // Duplicate the cut ring for the negative half so each shell owns its cap.
      std::unordered_map<int, int> dup;
      std::vector<int> extra;
      auto duplicate = [&](int v) {
        auto it = dup.find(v);
        if (it != dup.end()) return it->second;
        const int id = mesh.VertexCount();
        mesh.positions.push_back(mesh.positions[static_cast<size_t>(v)]);
        dup.emplace(v, id);
        extra.push_back(v);
        return id;
      };
      for (auto& seg : cutSegments) {
        seg.first = duplicate(seg.first);
        seg.second = duplicate(seg.second);
      }
      // The negative faces were appended after positive faces for each split face;
      // assign duplicated vertices to faces whose normal points to the negative side.
      for (Face& face : keptFaces) {
        if (face.v.size() < 3) continue;
        Vec3 c{0.0f, 0.0f, 0.0f};
        for (int v : face.v) c += mesh.positions[static_cast<size_t>(v)];
        c = c / static_cast<float>(face.v.size());
        if (Dot(n, c - planePoint) >= -eps) continue;
        for (int& v : face.v) {
          auto it = dup.find(v);
          if (it != dup.end()) v = it->second;
        }
      }
    }
    std::unordered_map<int, std::vector<int>> adj;
    for (const auto& seg : cutSegments) {
      adj[seg.first].push_back(seg.second);
      adj[seg.second].push_back(seg.first);
    }
    std::unordered_set<int> visited;
    for (const auto& kv : adj) {
      if (visited.count(kv.first)) continue;
      std::vector<int> loop;
      int start = kv.first;
      int prev = -1;
      int cur = start;
      int guard = 0;
      bool valid = true;
      while (guard++ < 10000) {
        loop.push_back(cur);
        visited.insert(cur);
        int next = -1;
        for (int nb : adj[cur]) {
          if (nb != prev) {
            next = nb;
            break;
          }
        }
        if (next < 0) {
          valid = false;
          break;
        }
        prev = cur;
        cur = next;
        if (cur == start) break;
        if (visited.count(cur)) {
          valid = false;
          break;
        }
      }
      if (!valid || loop.size() < 3) continue;
      Face cap;
      cap.v = loop;
      const Vec3 capNormal = FaceNewellNormal(mesh, cap);
      const Vec3 wanted = (keepSide == 2 || (keepSide == 0 && Dot(capNormal, n) > 0.0f)) ? -n : n;
      if (Dot(capNormal, wanted) < 0.0f) std::reverse(cap.v.begin(), cap.v.end());
      keptFaces.push_back(std::move(cap));
      if (keepSide == 0) {
        // The second shell cap uses the duplicated cut vertices facing the opposite way.
        // Find them through the kept faces that reference the duplicates.
        std::unordered_map<int, int> inverse;
        for (const auto& kv2 : adj) {
          (void)kv2;
        }
        // Build the matching duplicated ring by coordinate lookup around the cut ring.
        std::unordered_map<int, int> dupOfOriginal;
        for (int v : loop) dupOfOriginal[v] = v;
        // Coordinates identify the duplicated ring vertices when available.
        std::unordered_map<uint64_t, int> byPos;
        auto posKey = [](const Vec3& p) {
          const uint64_t ix = static_cast<uint64_t>(static_cast<uint32_t>(std::llround(p.x * 10000.0f)));
          const uint64_t iy = static_cast<uint64_t>(static_cast<uint32_t>(std::llround(p.y * 10000.0f)));
          const uint64_t iz = static_cast<uint64_t>(static_cast<uint32_t>(std::llround(p.z * 10000.0f)));
          return (ix * 73856093ull) ^ (iy * 19349663ull) ^ (iz * 83492791ull);
        };
        for (Face& face : keptFaces) {
          for (int v : face.v) byPos[posKey(mesh.positions[static_cast<size_t>(v)])] = v;
        }
        Face opposite;
        bool ok = true;
        for (auto it = cap.v.rbegin(); it != cap.v.rend(); ++it) {
          auto found = byPos.find(posKey(mesh.positions[static_cast<size_t>(*it)]));
          if (found == byPos.end() || found->second == *it) {
            ok = false;
            break;
          }
          opposite.v.push_back(found->second);
        }
        if (ok && opposite.v.size() >= 3) keptFaces.push_back(std::move(opposite));
      }
    }
  }
  mesh.faces.swap(keptFaces);
  WeldVertices(mesh, 1.0e-5f);
  CompactMesh(mesh);
  sel.Resize(mesh);
  return true;
}

bool SlideSelection(Mesh& mesh, Selection& sel, SelectionMode mode, float factor) {
  factor = Clamp(factor, -0.95f, 0.95f);
  if (std::fabs(factor) < 1.0e-5f) return false;
  std::vector<int> selected;
  CollectSelectedVerts(mesh, sel, mode, selected);
  if (selected.empty()) return false;
  const Topology topo = BuildTopology(mesh);
  if (mode == SelectionMode::Edge) {
    for (const Edge& e : topo.edges) {
      if (!sel.edges.count(EdgeKey(e.a, e.b))) continue;
      if (e.a >= mesh.VertexCount() || e.b >= mesh.VertexCount()) continue;
      selected.push_back(e.a);
      selected.push_back(e.b);
    }
    std::sort(selected.begin(), selected.end());
    selected.erase(std::unique(selected.begin(), selected.end()), selected.end());
  }
  std::vector<Vec3> next(mesh.positions.size());
  std::vector<uint8_t> moved(mesh.positions.size(), 0);
  if (mode == SelectionMode::Edge) {
    for (const Edge& e : topo.edges) {
      if (!sel.edges.count(EdgeKey(e.a, e.b))) continue;
      const int pair[2] = {e.a, e.b};
      for (int k = 0; k < 2; ++k) {
        const int v = pair[k];
        const int other = pair[1 - k];
        if (v < 0 || v >= mesh.VertexCount()) continue;
        Vec3 sum{0.0f, 0.0f, 0.0f};
        int count = 0;
        for (int nb : topo.vertexEdges[v]) {
          const Edge& ne = topo.edges[nb];
          const int nv = ne.a == v ? ne.b : ne.a;
          if (nv == other || nv < 0 || nv >= mesh.VertexCount()) continue;
          sum += mesh.positions[static_cast<size_t>(nv)];
          ++count;
        }
        if (count == 0) continue;
        const Vec3 dir = sum / static_cast<float>(count) - mesh.positions[static_cast<size_t>(v)];
        if (LengthSq(dir) > 1.0e-14f) {
          next[static_cast<size_t>(v)] = mesh.positions[static_cast<size_t>(v)] + dir * factor;
          moved[static_cast<size_t>(v)] = 1;
        }
      }
    }
  } else {
    for (int v : selected) {
      if (v < 0 || v >= mesh.VertexCount()) continue;
      float bestLen = 0.0f;
      int bestNb = -1;
      for (int ei : topo.vertexEdges[v]) {
        const Edge& e = topo.edges[ei];
        const int nb = e.a == v ? e.b : e.a;
        if (nb < 0 || nb >= mesh.VertexCount()) continue;
        const float len = LengthSq(mesh.positions[static_cast<size_t>(nb)] - mesh.positions[static_cast<size_t>(v)]);
        if (len > bestLen) {
          bestLen = len;
          bestNb = nb;
        }
      }
      if (bestNb < 0) continue;
      next[static_cast<size_t>(v)] = mesh.positions[static_cast<size_t>(v)] +
                                     (mesh.positions[static_cast<size_t>(bestNb)] - mesh.positions[static_cast<size_t>(v)]) * factor;
      moved[static_cast<size_t>(v)] = 1;
    }
  }
  bool any = false;
  for (size_t i = 0; i < mesh.positions.size(); ++i) {
    if (moved[i]) {
      mesh.positions[i] = next[i];
      any = true;
    }
  }
  return any;
}

bool LoopCutAtEdgeEx(Mesh& mesh, Selection& sel, uint64_t edgeKey, int cuts, float slide, bool selectRing) {
  Topology topo = BuildTopology(mesh);
  const int startEdge = topo.FindEdge(static_cast<int>(edgeKey >> 32), static_cast<int>(edgeKey & 0xffffffffu));
  if (startEdge < 0) return false;
  cuts = ClampInt(cuts, 1, 16);
  slide = Clamp(slide, -0.95f, 0.95f);
  std::unordered_set<int> ringEdges;
  std::unordered_set<int> ringFaces;
  std::queue<int> q;
  ringEdges.insert(startEdge);
  q.push(startEdge);
  while (!q.empty()) {
    const int e = q.front();
    q.pop();
    for (int f : topo.edgeFaces[static_cast<size_t>(e)]) {
      if (mesh.faces[static_cast<size_t>(f)].v.size() != 4) continue;
      const auto& fe = topo.faceEdges[static_cast<size_t>(f)];
      int corner = -1;
      for (int i = 0; i < 4; ++i) {
        if (fe[static_cast<size_t>(i)] == e) {
          corner = i;
          break;
        }
      }
      if (corner < 0) continue;
      ringFaces.insert(f);
      const int opp = fe[static_cast<size_t>((corner + 2) % 4)];
      if (ringEdges.insert(opp).second) q.push(opp);
    }
  }
  if (ringFaces.empty()) return false;
  std::vector<float> fractions(static_cast<size_t>(cuts));
  const float span = 1.0f / static_cast<float>(cuts + 1);
  for (int k = 0; k < cuts; ++k) {
    const float base = static_cast<float>(k + 1) * span;
    fractions[static_cast<size_t>(k)] = Clamp(base + slide * span * 0.9f, 0.02f, 0.98f);
  }
  std::unordered_map<int, std::vector<int>> split;
  for (int e : ringEdges) {
    const Edge& ed = topo.edges[static_cast<size_t>(e)];
    const Vec3& pa = mesh.positions[static_cast<size_t>(ed.a)];
    const Vec3& pb = mesh.positions[static_cast<size_t>(ed.b)];
    std::vector<int> ids;
    ids.reserve(static_cast<size_t>(cuts));
    for (int k = 0; k < cuts; ++k) {
      ids.push_back(mesh.VertexCount());
      mesh.positions.push_back(Lerp(pa, pb, fractions[static_cast<size_t>(k)]));
    }
    split[e] = std::move(ids);
  }
  std::unordered_set<uint64_t> newEdges;
  std::unordered_set<uint64_t> ringEdgeOut;
  const std::vector<int> faceList(ringFaces.begin(), ringFaces.end());
  for (int f : faceList) {
    const Face original = mesh.faces[static_cast<size_t>(f)];
    const auto& fe = topo.faceEdges[static_cast<size_t>(f)];
    int i = -1;
    for (int k = 0; k < 4; ++k) {
      if (ringEdges.count(fe[static_cast<size_t>(k)])) {
        i = k;
        break;
      }
    }
    if (i < 0) continue;
    const int j = (i + 2) % 4;
    const int eA = fe[static_cast<size_t>(i)];
    const int eB = fe[static_cast<size_t>(j)];
    if (!ringEdges.count(eB)) continue;
    auto buildSide = [&](int edgeIndex, int cornerA, int cornerB) {
      const Edge& e = topo.edges[static_cast<size_t>(edgeIndex)];
      const int va = original.v[static_cast<size_t>(cornerA)];
      const int vb = original.v[static_cast<size_t>(cornerB)];
      std::vector<std::pair<float, int>> pts;
      pts.reserve(static_cast<size_t>(cuts));
      const std::vector<int>& ids = split[edgeIndex];
      for (int k = 0; k < cuts; ++k) {
        const float t = fractions[static_cast<size_t>(k)];
        const bool forward = e.a == va && e.b == vb;
        float p = forward ? t : 1.0f - t;
        pts.push_back({p, ids[static_cast<size_t>(k)]});
      }
      std::sort(pts.begin(), pts.end(), [](const auto& lhs, const auto& rhs) { return lhs.first < rhs.first; });
      std::vector<int> ordered;
      ordered.reserve(pts.size());
      for (const auto& pt : pts) ordered.push_back(pt.second);
      (void)cornerB;
      return ordered;
    };
    // Rotate so the chosen ring edge is edge zero.
    const int rot[4] = {(i + 0) % 4, (i + 1) % 4, (i + 2) % 4, (i + 3) % 4};
    const int c0 = original.v[static_cast<size_t>(rot[0])];
    const int c1 = original.v[static_cast<size_t>(rot[1])];
    const int c2 = original.v[static_cast<size_t>(rot[2])];
    const int c3 = original.v[static_cast<size_t>(rot[3])];
    std::vector<int> sideA = buildSide(eA, rot[0], rot[1]);
    std::vector<int> sideBFromC2 = buildSide(eB, rot[2], rot[3]);
    // sideBFromC2 is ordered from c2 toward c3, so reverse it to run from c3 toward c2.
    std::reverse(sideBFromC2.begin(), sideBFromC2.end());
    std::vector<int> sideB = sideBFromC2;
    std::vector<Face> strips;
    Face first;
    first.v = {c0, sideA[0], sideB[0], c3};
    strips.push_back(first);
    for (int k = 1; k < cuts; ++k) {
      strips.push_back({{sideA[static_cast<size_t>(k - 1)], sideA[static_cast<size_t>(k)],
                         sideB[static_cast<size_t>(k)], sideB[static_cast<size_t>(k - 1)]}});
    }
    strips.push_back({{sideA[static_cast<size_t>(cuts - 1)], c1, c2, sideB[static_cast<size_t>(cuts - 1)]}});
    for (int k = 0; k < cuts; ++k) newEdges.insert(EdgeKey(sideA[static_cast<size_t>(k)], sideB[static_cast<size_t>(k)]));
    auto addRing = [&](int a, int b) { ringEdgeOut.insert(EdgeKey(a, b)); };
    addRing(c0, sideA[0]);
    addRing(c3, sideB[0]);
    for (int k = 1; k < cuts; ++k) {
      addRing(sideA[static_cast<size_t>(k - 1)], sideA[static_cast<size_t>(k)]);
      addRing(sideB[static_cast<size_t>(k - 1)], sideB[static_cast<size_t>(k)]);
    }
    addRing(sideA[static_cast<size_t>(cuts - 1)], c1);
    addRing(sideB[static_cast<size_t>(cuts - 1)], c2);
    mesh.faces[static_cast<size_t>(f)] = strips[0];
    for (size_t s = 1; s < strips.size(); ++s) mesh.faces.push_back(std::move(strips[s]));
  }
  sel.Resize(mesh);
  sel.edges = selectRing ? std::move(ringEdgeOut) : std::move(newEdges);
  return true;
}

bool GridFillSelected(Mesh& mesh, Selection& sel) {
  std::vector<int> loop;
  if (!CollectEdgeLoop(mesh, sel, loop)) return false;
  const int n = static_cast<int>(loop.size());
  if (n < 4 || n % 2 != 0) return false;
  const int perRail = n / 2;
  std::vector<int> railA(static_cast<size_t>(perRail));
  std::vector<int> railB(static_cast<size_t>(perRail));
  for (int k = 0; k < perRail; ++k) railA[static_cast<size_t>(k)] = loop[static_cast<size_t>(k)];
  for (int k = 0; k < perRail; ++k) railB[static_cast<size_t>(k)] = loop[static_cast<size_t>(n - 1 - k)];
  std::vector<int> sorted = loop;
  std::sort(sorted.begin(), sorted.end());
  for (const Face& existing : mesh.faces) {
    if (static_cast<int>(existing.v.size()) != n) continue;
    std::vector<int> other = existing.v;
    std::sort(other.begin(), other.end());
    if (other == sorted) return false;
  }
  std::vector<Face> added;
  for (int k = 0; k + 1 < perRail; ++k) {
    added.push_back({{railA[static_cast<size_t>(k)], railA[static_cast<size_t>(k + 1)],
                      railB[static_cast<size_t>(k + 1)], railB[static_cast<size_t>(k)]}});
  }
  if (added.empty()) return false;
  sel.Resize(mesh);
  for (Face& face : added) {
    const int index = mesh.FaceCount();
    mesh.faces.push_back(std::move(face));
    if (index < static_cast<int>(sel.faces.size())) sel.faces[static_cast<size_t>(index)] = 1;
  }
  return true;
}

bool BridgeSelectedFacesEx(Mesh& mesh, Selection& sel, int segments, bool twist) {
  if (sel.faces.size() != mesh.faces.size()) sel.Resize(mesh);
  std::vector<int> selected;
  for (int f = 0; f < mesh.FaceCount(); ++f) {
    if (sel.faces[f]) selected.push_back(f);
  }
  if (selected.size() != 2) return false;
  segments = ClampInt(segments, 1, 16);
  const int fa = selected[0];
  const int fb = selected[1];
  const Face a = mesh.faces[static_cast<size_t>(fa)];
  const Face b = mesh.faces[static_cast<size_t>(fb)];
  const int n = static_cast<int>(a.v.size());
  if (n < 3 || static_cast<int>(b.v.size()) != n) return false;
  for (int va : a.v) {
    for (int vb : b.v) {
      if (va == vb) return false;
    }
  }
  auto pa = [&](int i) { return mesh.positions[static_cast<size_t>(a.v[static_cast<size_t>(i)])]; };
  float bestCost = 1.0e30f;
  int bestStart = 0;
  int bestDir = 1;
  for (int start = 0; start < n; ++start) {
    for (int dir : {1, -1}) {
      float cost = 0.0f;
      for (int i = 0; i < n; ++i) {
        const int j = ((start + dir * i) % n + n) % n;
        cost += LengthSq(pa(i) - mesh.positions[static_cast<size_t>(b.v[static_cast<size_t>(j)])]);
      }
      if (cost < bestCost) {
        bestCost = cost;
        bestStart = start;
        bestDir = dir;
      }
    }
  }
  std::vector<int> bAligned(static_cast<size_t>(n));
  for (int i = 0; i < n; ++i) {
    int j = ((bestStart + bestDir * i) % n + n) % n;
    if (twist) j = (j + 1) % n;
    bAligned[static_cast<size_t>(i)] = b.v[static_cast<size_t>(j)];
  }
  std::vector<std::vector<int>> rings(static_cast<size_t>(segments + 1));
  rings[0] = a.v;
  rings[static_cast<size_t>(segments)] = bAligned;
  for (int s = 1; s < segments; ++s) {
    const float t = static_cast<float>(s) / static_cast<float>(segments);
    rings[static_cast<size_t>(s)].resize(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) {
      const int id = mesh.VertexCount();
      mesh.positions.push_back(Lerp(mesh.positions[static_cast<size_t>(a.v[static_cast<size_t>(i)])],
                                    mesh.positions[static_cast<size_t>(bAligned[static_cast<size_t>(i)])], t));
      rings[static_cast<size_t>(s)][static_cast<size_t>(i)] = id;
    }
  }
  std::vector<Face> quads;
  for (int s = 0; s < segments; ++s) {
    for (int i = 0; i < n; ++i) {
      const int j = (i + 1) % n;
      quads.push_back({{rings[static_cast<size_t>(s)][static_cast<size_t>(i)],
                        rings[static_cast<size_t>(s)][static_cast<size_t>(j)],
                        rings[static_cast<size_t>(s + 1)][static_cast<size_t>(j)],
                        rings[static_cast<size_t>(s + 1)][static_cast<size_t>(i)]}});
    }
  }
  Vec3 centerA{0.0f, 0.0f, 0.0f};
  Vec3 centerB{0.0f, 0.0f, 0.0f};
  for (int v : a.v) centerA += mesh.positions[static_cast<size_t>(v)];
  for (int v : b.v) centerB += mesh.positions[static_cast<size_t>(v)];
  centerA = centerA / static_cast<float>(n);
  centerB = centerB / static_cast<float>(n);
  const Vec3 axis = centerB - centerA;
  float radialScore = 0.0f;
  for (const Face& q : quads) {
    Vec3 qn{0.0f, 0.0f, 0.0f};
    const int qnCount = static_cast<int>(q.v.size());
    for (int i = 0; i < qnCount; ++i) {
      const Vec3& a = mesh.positions[static_cast<size_t>(q.v[static_cast<size_t>(i)])];
      const Vec3& b = mesh.positions[static_cast<size_t>(q.v[static_cast<size_t>((i + 1) % qnCount)])];
      qn += Cross(a, b);
    }
    Vec3 qc{0.0f, 0.0f, 0.0f};
    for (int v : q.v) qc += mesh.positions[static_cast<size_t>(v)];
    qc = qc / static_cast<float>(q.v.size());
    Vec3 radial = qc - centerA;
    if (LengthSq(axis) > 1.0e-12f) {
      const float t = Dot(radial, axis) / LengthSq(axis);
      radial = radial - axis * t;
    }
    radialScore += Dot(qn, radial);
  }
  if (radialScore < 0.0f) {
    for (Face& q : quads) std::reverse(q.v.begin(), q.v.end());
  }
  std::vector<Face> kept;
  kept.reserve(mesh.faces.size() + quads.size());
  for (int f = 0; f < mesh.FaceCount(); ++f) {
    if (f == fa || f == fb) continue;
    kept.push_back(mesh.faces[static_cast<size_t>(f)]);
  }
  const int firstNew = static_cast<int>(kept.size());
  for (Face& q : quads) kept.push_back(std::move(q));
  mesh.faces.swap(kept);
  sel.Resize(mesh);
  for (int i = 0; i < static_cast<int>(quads.size()); ++i) {
    const int index = firstNew + i;
    if (index < static_cast<int>(sel.faces.size())) sel.faces[static_cast<size_t>(index)] = 1;
  }
  return true;
}

bool BridgeEdgeLoops(Mesh& mesh, Selection& sel, int segments, bool twist) {
  const Topology topo = BuildTopology(mesh);
  segments = ClampInt(segments, 1, 16);
  std::vector<int> selectedEdges;
  for (int e = 0; e < static_cast<int>(topo.edges.size()); ++e) {
    if (sel.edges.count(EdgeKey(topo.edges[static_cast<size_t>(e)].a, topo.edges[static_cast<size_t>(e)].b))) {
      selectedEdges.push_back(e);
    }
  }
  if (selectedEdges.size() < 6) return false;
  std::unordered_map<int, std::vector<int>> adj;
  std::unordered_set<int> verts;
  for (int e : selectedEdges) {
    const Edge& ed = topo.edges[static_cast<size_t>(e)];
    adj[ed.a].push_back(ed.b);
    adj[ed.b].push_back(ed.a);
    verts.insert(ed.a);
    verts.insert(ed.b);
  }
  for (const auto& kv : adj) {
    if (kv.second.size() != 2) return false;
  }
  std::vector<std::vector<int>> loops;
  std::unordered_set<int> visited;
  for (int start : verts) {
    if (visited.count(start)) continue;
    std::vector<int> loop;
    int prev = -1;
    int cur = start;
    int guard = 0;
    bool valid = true;
    while (guard++ < 100000) {
      loop.push_back(cur);
      visited.insert(cur);
      const auto& nb = adj[cur];
      int next = nb[0] == prev ? nb[1] : nb[0];
      prev = cur;
      cur = next;
      if (cur == start) break;
      if (visited.count(cur)) {
        valid = false;
        break;
      }
    }
    if (!valid || loop.size() < 3) return false;
    loops.push_back(std::move(loop));
  }
  if (loops.size() != 2) return false;
  if (loops[0].size() != loops[1].size()) return false;
  const int n = static_cast<int>(loops[0].size());
  std::vector<int> ringB = loops[1];
  if (twist) {
    std::rotate(ringB.begin(), ringB.begin() + 1, ringB.end());
  }
  std::vector<std::vector<int>> rings(static_cast<size_t>(segments + 1));
  rings[0] = loops[0];
  rings[static_cast<size_t>(segments)] = ringB;
  for (int s = 1; s < segments; ++s) {
    const float t = static_cast<float>(s) / static_cast<float>(segments);
    rings[static_cast<size_t>(s)].resize(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) {
      const int id = mesh.VertexCount();
      mesh.positions.push_back(Lerp(mesh.positions[static_cast<size_t>(loops[0][static_cast<size_t>(i)])],
                                    mesh.positions[static_cast<size_t>(ringB[static_cast<size_t>(i)])], t));
      rings[static_cast<size_t>(s)][static_cast<size_t>(i)] = id;
    }
  }
  std::vector<Face> added;
  for (int s = 0; s < segments; ++s) {
    for (int i = 0; i < n; ++i) {
      const int j = (i + 1) % n;
      added.push_back({{rings[static_cast<size_t>(s)][static_cast<size_t>(i)],
                        rings[static_cast<size_t>(s)][static_cast<size_t>(j)],
                        rings[static_cast<size_t>(s + 1)][static_cast<size_t>(j)],
                        rings[static_cast<size_t>(s + 1)][static_cast<size_t>(i)]}});
    }
  }
  sel.Resize(mesh);
  for (Face& face : added) {
    const int index = mesh.FaceCount();
    mesh.faces.push_back(std::move(face));
    if (index < static_cast<int>(sel.faces.size())) sel.faces[static_cast<size_t>(index)] = 1;
  }
  return true;
}

bool TransformSelectedVertices(Mesh& mesh, Selection& sel, SelectionMode mode, int op, int axis, float factor) {
  std::vector<int> selected;
  CollectSelectedVerts(mesh, sel, mode, selected);
  if (selected.empty()) return false;
  axis = ClampInt(axis, 0, 2);
  Vec3 center{0.0f, 0.0f, 0.0f};
  for (int v : selected) center += mesh.positions[static_cast<size_t>(v)];
  center = center / static_cast<float>(selected.size());
  if (op == 0) {
    float radius = 0.0f;
    for (int v : selected) radius += Length(mesh.positions[static_cast<size_t>(v)] - center);
    radius /= static_cast<float>(selected.size());
    const float t = Clamp(factor, 0.0f, 1.0f);
    for (int v : selected) {
      const Vec3 d = mesh.positions[static_cast<size_t>(v)] - center;
      const float len = Length(d);
      if (len < 1.0e-8f) continue;
      const float target = len + (radius - len) * t;
      mesh.positions[static_cast<size_t>(v)] = center + d * (target / len);
    }
    return true;
  }
  if (op == 1) {
    const int proj = (axis + 1) % 3;
    for (int v : selected) {
      Vec3& p = mesh.positions[static_cast<size_t>(v)];
      const float c = axis == 0 ? center.x : (axis == 1 ? center.y : center.z);
      const float q = proj == 0 ? p.x : (proj == 1 ? p.y : p.z);
      const float cq = proj == 0 ? center.x : (proj == 1 ? center.y : center.z);
      const float shift = factor * (q - cq);
      if (axis == 0) p.x += shift;
      else if (axis == 1) p.y += shift;
      else p.z += shift;
      (void)c;
    }
    return true;
  }
  if (op == 2) {
    const float t = Clamp(factor, 0.0f, 1.0f);
    const float c = axis == 0 ? center.x : (axis == 1 ? center.y : center.z);
    for (int v : selected) {
      Vec3& p = mesh.positions[static_cast<size_t>(v)];
      if (axis == 0) p.x = p.x + (c - p.x) * t;
      else if (axis == 1) p.y = p.y + (c - p.y) * t;
      else p.z = p.z + (c - p.z) * t;
    }
    return true;
  }
  if (op == 3) {
    auto hashFloat = [](uint32_t x) {
      x ^= x >> 16;
      x *= 0x7feb352du;
      x ^= x >> 15;
      x *= 0x846ca68bu;
      x ^= x >> 16;
      return (static_cast<float>(x & 0xffffu) / 32767.5f) - 1.0f;
    };
    for (int v : selected) {
      const uint32_t base = static_cast<uint32_t>(v + 1) * 2654435761u;
      const Vec3 offset{hashFloat(base + 17u), hashFloat(base + 101u), hashFloat(base + 211u)};
      mesh.positions[static_cast<size_t>(v)] += offset * factor;
    }
    return true;
  }
  if (op == 4) {
    const Topology topo = BuildTopology(mesh);
    const float t = Clamp(factor, 0.0f, 1.0f);
    std::vector<Vec3> next = mesh.positions;
    for (int v : selected) {
      Vec3 sum{0.0f, 0.0f, 0.0f};
      int count = 0;
      for (int ei : topo.vertexEdges[static_cast<size_t>(v)]) {
        const Edge& e = topo.edges[static_cast<size_t>(ei)];
        const int nb = e.a == v ? e.b : e.a;
        if (nb >= 0 && nb < mesh.VertexCount()) {
          sum += mesh.positions[static_cast<size_t>(nb)];
          ++count;
        }
      }
      if (count == 0) continue;
      next[static_cast<size_t>(v)] = mesh.positions[static_cast<size_t>(v)] +
                                     (sum / static_cast<float>(count) - mesh.positions[static_cast<size_t>(v)]) * t;
    }
    mesh.positions.swap(next);
    return true;
  }
  return false;
}

bool RipSelection(Mesh& mesh, Selection& sel, SelectionMode mode, const Vec3& direction, float factor, bool fill) {
  std::vector<int> selected;
  CollectSelectedVerts(mesh, sel, mode, selected);
  if (selected.empty()) return false;
  Vec3 dir = direction;
  if (LengthSq(dir) < 1.0e-12f) {
    Vec3 normal{0.0f, 0.0f, 0.0f};
    for (int f = 0; f < mesh.FaceCount(); ++f) {
      bool touches = false;
      for (int v : mesh.faces[static_cast<size_t>(f)].v) {
        if (std::find(selected.begin(), selected.end(), v) != selected.end()) {
          touches = true;
          break;
        }
      }
      if (touches) normal += FaceNormal(mesh, f) * FaceArea(mesh, f);
    }
    dir = LengthSq(normal) > 1.0e-12f ? Normalize(normal) : Vec3{1.0f, 0.0f, 0.0f};
  } else {
    dir = Normalize(dir);
  }
  const Vec3 offset = dir * factor;
  std::unordered_map<int, int> dup;
  for (int v : selected) {
    const int id = mesh.VertexCount();
    mesh.positions.push_back(mesh.positions[static_cast<size_t>(v)] + offset);
    dup.emplace(v, id);
  }
  // Choose a consistent assignment: faces whose centroid points along the rip direction use copies.
  for (Face& face : mesh.faces) {
    Vec3 c{0.0f, 0.0f, 0.0f};
    for (int v : face.v) c += mesh.positions[static_cast<size_t>(v)];
    c = c / static_cast<float>(std::max<size_t>(1, face.v.size()));
    bool useCopy = false;
    for (int v : face.v) {
      auto it = dup.find(v);
      if (it != dup.end()) {
        if (Dot(c - mesh.positions[static_cast<size_t>(v)], dir) > 0.0f || mode == SelectionMode::Edge) {
          useCopy = true;
        }
        break;
      }
    }
    if (!useCopy) continue;
    for (int& v : face.v) {
      auto it = dup.find(v);
      if (it != dup.end()) v = it->second;
    }
  }
  if (fill) {
    std::vector<Face> bridges;
    if (mode == SelectionMode::Edge) {
      const Topology topo = BuildTopology(mesh);
      for (const Edge& e : topo.edges) {
        if (!sel.edges.count(EdgeKey(e.a, e.b))) continue;
        auto ia = dup.find(e.a);
        auto ib = dup.find(e.b);
        if (ia == dup.end() || ib == dup.end()) continue;
        bridges.push_back({{e.a, e.b, ib->second, ia->second}});
      }
    }
    for (Face& face : bridges) mesh.faces.push_back(std::move(face));
  }
  sel.Resize(mesh);
  for (const auto& kv : dup) {
    if (kv.second >= 0 && kv.second < static_cast<int>(sel.verts.size())) sel.verts[static_cast<size_t>(kv.second)] = 1;
  }
  return true;
}

bool SplitSelectionGeometry(Mesh& mesh, Selection& sel, SelectionMode mode) {
  if (mode == SelectionMode::Face) return DuplicateSelectedFaces(mesh, sel);
  if (mode == SelectionMode::Object) return false;
  std::vector<int> selected;
  CollectSelectedVerts(mesh, sel, mode, selected);
  if (selected.empty()) return false;
  std::unordered_map<int, int> dup;
  for (int v : selected) {
    const int id = mesh.VertexCount();
    mesh.positions.push_back(mesh.positions[static_cast<size_t>(v)]);
    dup.emplace(v, id);
  }
  std::vector<int> touchingFaces;
  for (int f = 0; f < mesh.FaceCount(); ++f) {
    bool touches = false;
    for (int v : mesh.faces[static_cast<size_t>(f)].v) {
      if (dup.count(v)) {
        touches = true;
        break;
      }
    }
    if (touches) touchingFaces.push_back(f);
  }
  for (size_t k = 0; k < touchingFaces.size(); ++k) {
    if ((k % 2) == 0 && touchingFaces.size() > 1) continue;
    Face& face = mesh.faces[static_cast<size_t>(touchingFaces[k])];
    for (int& v : face.v) {
      auto it = dup.find(v);
      if (it != dup.end()) v = it->second;
    }
  }
  CompactMesh(mesh);
  sel.Resize(mesh);
  return true;
}

bool SplitBySelectedEdges(Mesh& mesh, Selection& sel) {
  if (sel.edges.empty()) return false;
  const Topology topo = BuildTopology(mesh);
  std::unordered_map<int, int> dup;
  std::vector<std::unordered_map<int, int>> faceRemap(mesh.faces.size());
  auto duplicate = [&](int v) {
    auto it = dup.find(v);
    if (it != dup.end()) return it->second;
    const int id = mesh.VertexCount();
    mesh.positions.push_back(mesh.positions[static_cast<size_t>(v)]);
    dup.emplace(v, id);
    return id;
  };
  bool any = false;
  for (int e = 0; e < static_cast<int>(topo.edges.size()); ++e) {
    const Edge& ed = topo.edges[static_cast<size_t>(e)];
    if (!sel.edges.count(EdgeKey(ed.a, ed.b))) continue;
    if (topo.edgeFaces[static_cast<size_t>(e)].size() != 2) continue;
    const int f0 = topo.edgeFaces[static_cast<size_t>(e)][0];
    const int f1 = topo.edgeFaces[static_cast<size_t>(e)][1];
    faceRemap[static_cast<size_t>(f1)][ed.a] = duplicate(ed.a);
    faceRemap[static_cast<size_t>(f1)][ed.b] = duplicate(ed.b);
    (void)f0;
    any = true;
  }
  if (!any) return false;
  for (size_t f = 0; f < mesh.faces.size(); ++f) {
    for (int& v : mesh.faces[f].v) {
      auto it = faceRemap[f].find(v);
      if (it != faceRemap[f].end()) v = it->second;
    }
  }
  const int vertsBefore = mesh.VertexCount();
  CompactMesh(mesh);
  sel.Resize(mesh);
  if (mesh.VertexCount() <= vertsBefore) {
    for (int v = 0; v < mesh.VertexCount(); ++v) sel.verts[static_cast<size_t>(v)] = 1;
  }
  return true;
}

bool WeldSelected(Mesh& mesh, Selection& sel, SelectionMode mode, bool toCenter) {
  std::vector<int> selected;
  CollectSelectedVerts(mesh, sel, mode, selected);
  if (selected.size() < 2) return false;
  int target = selected.front();
  Vec3 center{0.0f, 0.0f, 0.0f};
  for (int v : selected) center += mesh.positions[static_cast<size_t>(v)];
  center = center / static_cast<float>(selected.size());
  if (toCenter) mesh.positions[static_cast<size_t>(target)] = center;
  for (int v : selected) {
    if (v != target) mesh.positions[static_cast<size_t>(v)] = mesh.positions[static_cast<size_t>(target)];
  }
  std::unordered_set<int> set(selected.begin(), selected.end());
  for (Face& face : mesh.faces) {
    for (int& v : face.v) {
      if (set.count(v)) v = target;
    }
  }
  CompactMesh(mesh);
  sel.Resize(mesh);
  int found = -1;
  if (target >= 0 && target < mesh.VertexCount()) found = target;
  if (found >= 0 && found < static_cast<int>(sel.verts.size())) sel.verts[static_cast<size_t>(found)] = 1;
  return true;
}

int RemoveDegenerateGeometry(Mesh& mesh, Selection& sel, float tolerance) {
  const float areaEps = std::max(1.0e-12f, tolerance * tolerance);
  std::vector<Face> kept;
  kept.reserve(mesh.faces.size());
  int removed = 0;
  for (const Face& face : mesh.faces) {
    bool bad = face.v.size() < 3;
    std::unordered_set<int> seen;
    for (size_t i = 0; i < face.v.size() && !bad; ++i) {
      const int v = face.v[i];
      if (v < 0 || v >= mesh.VertexCount()) bad = true;
      else if (!seen.insert(v).second) bad = true;
      else if (v == face.v[(i + 1) % face.v.size()]) bad = true;
    }
    if (!bad) {
      Vec3 n{0.0f, 0.0f, 0.0f};
      for (size_t i = 0; i < face.v.size(); ++i) {
        const Vec3& a = mesh.positions[static_cast<size_t>(face.v[i])];
        const Vec3& b = mesh.positions[static_cast<size_t>(face.v[(i + 1) % face.v.size()])];
        n += Cross(a, b);
      }
      if (LengthSq(n) * 0.25f <= areaEps) bad = true;
    }
    if (bad) {
      ++removed;
      continue;
    }
    kept.push_back(face);
  }
  if (removed == 0) return 0;
  mesh.faces.swap(kept);
  CompactMesh(mesh);
  sel.Resize(mesh);
  return removed;
}

bool SelectSimilar(Mesh& mesh, Selection& sel, SelectionMode mode, int criterion, float threshold) {
  if (sel.faces.size() != mesh.faces.size() || sel.verts.size() != mesh.positions.size()) return false;
  bool any = false;
  if (mode == SelectionMode::Face) {
    int ref = -1;
    for (int f = 0; f < mesh.FaceCount(); ++f) {
      if (sel.faces[f]) {
        ref = f;
        break;
      }
    }
    if (ref < 0) return false;
    const int refSides = static_cast<int>(mesh.faces[static_cast<size_t>(ref)].v.size());
    const Vec3 refNormal = FaceNormal(mesh, ref);
    const float refArea = FaceArea(mesh, ref);
    const float dotLimit = std::cos(Clamp(threshold, 0.0f, 180.0f) * kPi / 180.0f);
    for (int f = 0; f < mesh.FaceCount(); ++f) {
      bool match = false;
      if (criterion == 0) match = static_cast<int>(mesh.faces[static_cast<size_t>(f)].v.size()) == refSides;
      else if (criterion == 1) match = Dot(FaceNormal(mesh, f), refNormal) >= dotLimit - 1.0e-5f;
      else if (criterion == 3) {
        const float area = FaceArea(mesh, f);
        const float rel = std::max(1.0e-4f, threshold <= 1.0f ? threshold : threshold / 100.0f);
        match = std::fabs(area - refArea) <= rel * std::max(refArea, 1.0e-8f);
      }
      if (match) {
        sel.faces[f] = 1;
        any = true;
      }
    }
  } else if (mode == SelectionMode::Edge) {
    const Topology topo = BuildTopology(mesh);
    int ref = -1;
    for (int e = 0; e < static_cast<int>(topo.edges.size()); ++e) {
      if (sel.edges.count(EdgeKey(topo.edges[static_cast<size_t>(e)].a, topo.edges[static_cast<size_t>(e)].b))) {
        ref = e;
        break;
      }
    }
    if (ref < 0) return false;
    auto edgeLen = [&](int e) {
      return Length(mesh.positions[static_cast<size_t>(topo.edges[static_cast<size_t>(e)].a)] -
                    mesh.positions[static_cast<size_t>(topo.edges[static_cast<size_t>(e)].b)]);
    };
    const float refLen = edgeLen(ref);
    auto edgeAngle = [&](int e) {
      if (topo.edgeFaces[static_cast<size_t>(e)].size() != 2) return 180.0f;
      const float d = Clamp(Dot(FaceNormal(mesh, topo.edgeFaces[static_cast<size_t>(e)][0]),
                                FaceNormal(mesh, topo.edgeFaces[static_cast<size_t>(e)][1])), -1.0f, 1.0f);
      return std::acos(d) * 180.0f / kPi;
    };
    const float refAngle = edgeAngle(ref);
    const float rel = std::max(1.0e-4f, threshold <= 1.0f ? threshold : threshold / 100.0f);
    for (int e = 0; e < static_cast<int>(topo.edges.size()); ++e) {
      bool match = false;
      if (criterion == 2) match = std::fabs(edgeLen(e) - refLen) <= rel * std::max(refLen, 1.0e-8f);
      else if (criterion == 4) match = std::fabs(edgeAngle(e) - refAngle) <= threshold;
      if (match) {
        sel.edges.insert(EdgeKey(topo.edges[static_cast<size_t>(e)].a, topo.edges[static_cast<size_t>(e)].b));
        any = true;
      }
    }
  }
  return any;
}

bool SelectBoundary(Mesh& mesh, Selection& sel, SelectionMode mode) {
  const Topology topo = BuildTopology(mesh);
  std::vector<int> boundaryEdges;
  for (int e = 0; e < static_cast<int>(topo.edges.size()); ++e) {
    if (topo.edgeFaces[static_cast<size_t>(e)].size() == 1) boundaryEdges.push_back(e);
  }
  if (boundaryEdges.empty()) return false;
  if (sel.faces.size() != mesh.faces.size()) sel.Resize(mesh);
  if (mode == SelectionMode::Edge) {
    for (int e : boundaryEdges) {
      const Edge& ed = topo.edges[static_cast<size_t>(e)];
      sel.edges.insert(EdgeKey(ed.a, ed.b));
    }
  } else if (mode == SelectionMode::Vertex) {
    for (int e : boundaryEdges) {
      const Edge& ed = topo.edges[static_cast<size_t>(e)];
      if (ed.a < static_cast<int>(sel.verts.size())) sel.verts[static_cast<size_t>(ed.a)] = 1;
      if (ed.b < static_cast<int>(sel.verts.size())) sel.verts[static_cast<size_t>(ed.b)] = 1;
    }
  } else if (mode == SelectionMode::Face) {
    for (int e : boundaryEdges) {
      for (int f : topo.edgeFaces[static_cast<size_t>(e)]) {
        if (f < static_cast<int>(sel.faces.size())) sel.faces[static_cast<size_t>(f)] = 1;
      }
    }
  } else {
    return false;
  }
  return true;
}

bool SelectNonManifold(Mesh& mesh, Selection& sel, SelectionMode mode) {
  const Topology topo = BuildTopology(mesh);
  std::vector<int> badEdges;
  for (int e = 0; e < static_cast<int>(topo.edges.size()); ++e) {
    const size_t count = topo.edgeFaces[static_cast<size_t>(e)].size();
    if (count != 2) badEdges.push_back(e);
  }
  if (badEdges.empty()) return false;
  if (sel.faces.size() != mesh.faces.size() || sel.verts.size() != mesh.positions.size()) sel.Resize(mesh);
  if (mode == SelectionMode::Edge) {
    for (int e : badEdges) {
      const Edge& ed = topo.edges[static_cast<size_t>(e)];
      sel.edges.insert(EdgeKey(ed.a, ed.b));
    }
  } else if (mode == SelectionMode::Vertex) {
    for (int e : badEdges) {
      const Edge& ed = topo.edges[static_cast<size_t>(e)];
      if (ed.a < static_cast<int>(sel.verts.size())) sel.verts[static_cast<size_t>(ed.a)] = 1;
      if (ed.b < static_cast<int>(sel.verts.size())) sel.verts[static_cast<size_t>(ed.b)] = 1;
    }
  } else if (mode == SelectionMode::Face) {
    for (int e : badEdges) {
      for (int f : topo.edgeFaces[static_cast<size_t>(e)]) {
        if (f < static_cast<int>(sel.faces.size())) sel.faces[static_cast<size_t>(f)] = 1;
      }
    }
  } else {
    return false;
  }
  return true;
}

bool SelectFacesBySideCount(Mesh& mesh, Selection& sel, int sides) {
  if (sel.faces.size() != mesh.faces.size()) sel.Resize(mesh);
  bool any = false;
  for (int f = 0; f < mesh.FaceCount(); ++f) {
    if (static_cast<int>(mesh.faces[static_cast<size_t>(f)].v.size()) == sides) {
      sel.faces[static_cast<size_t>(f)] = 1;
      any = true;
    }
  }
  return any;
}

bool SelectShortestPath(Mesh& mesh, Selection& sel, SelectionMode mode) {
  std::vector<int> selected;
  CollectSelectedVerts(mesh, sel, mode, selected);
  if (selected.size() < 2) return false;
  const int start = selected[0];
  const int goal = selected[1];
  if (start == goal) return false;
  const Topology topo = BuildTopology(mesh);
  const int n = mesh.VertexCount();
  if (start < 0 || goal < 0 || start >= n || goal >= n) return false;
  const float inf = std::numeric_limits<float>::infinity();
  std::vector<float> dist(static_cast<size_t>(n), inf);
  std::vector<int> prev(static_cast<size_t>(n), -1);
  using Item = std::pair<float, int>;
  std::priority_queue<Item, std::vector<Item>, std::greater<Item>> pq;
  dist[static_cast<size_t>(start)] = 0.0f;
  pq.push({0.0f, start});
  while (!pq.empty()) {
    const auto [d, v] = pq.top();
    pq.pop();
    if (d > dist[static_cast<size_t>(v)] + 1.0e-6f) continue;
    if (v == goal) break;
    for (int ei : topo.vertexEdges[static_cast<size_t>(v)]) {
      const Edge& e = topo.edges[static_cast<size_t>(ei)];
      const int nb = e.a == v ? e.b : e.a;
      if (nb < 0 || nb >= n) continue;
      const float w = Length(mesh.positions[static_cast<size_t>(v)] - mesh.positions[static_cast<size_t>(nb)]);
      const float nd = d + w;
      if (nd < dist[static_cast<size_t>(nb)]) {
        dist[static_cast<size_t>(nb)] = nd;
        prev[static_cast<size_t>(nb)] = v;
        pq.push({nd, nb});
      }
    }
  }
  if (!std::isfinite(dist[static_cast<size_t>(goal)])) return false;
  std::vector<int> path;
  for (int cur = goal; cur >= 0; cur = prev[static_cast<size_t>(cur)]) {
    path.push_back(cur);
    if (cur == start) break;
  }
  if (path.empty() || path.back() != start) return false;
  if (sel.verts.size() != mesh.positions.size() || sel.faces.size() != mesh.faces.size()) sel.Resize(mesh);
  for (int v : path) {
    if (v >= 0 && v < static_cast<int>(sel.verts.size())) sel.verts[static_cast<size_t>(v)] = 1;
  }
  for (size_t i = 0; i + 1 < path.size(); ++i) {
    sel.edges.insert(EdgeKey(path[i], path[i + 1]));
  }
  return true;
}

bool KnifeCutMesh(Mesh& mesh, Selection& sel, const std::vector<Vec3>& points, const Vec3& viewDir) {
  if (points.size() < 2 || LengthSq(viewDir) < 1.0e-12f) return false;
  const Vec3 view = Normalize(viewDir);
  bool any = false;
  for (size_t i = 0; i + 1 < points.size(); ++i) {
    const Vec3 seg = points[i + 1] - points[i];
    Vec3 normal = Cross(seg, view);
    if (LengthSq(normal) < 1.0e-12f) continue;
    normal = Normalize(normal);
    if (BisectMeshEx(mesh, sel, points[i], normal, false, 0)) any = true;
  }
  return any;
}

bool KnifeProjectMesh(Mesh& mesh, Selection& sel, const Mesh& cutter, const Vec3& viewDir) {
  if (cutter.VertexCount() < 3 || LengthSq(viewDir) < 1.0e-12f) return false;
  const Vec3 w = Normalize(viewDir);
  const Vec3 ref = std::fabs(w.x) < 0.9f ? Vec3{1.0f, 0.0f, 0.0f} : Vec3{0.0f, 1.0f, 0.0f};
  const Vec3 u = Normalize(Cross(ref, w));
  const Vec3 v = Cross(w, u);
  std::vector<KnifeHullPoint> pts;
  pts.reserve(static_cast<size_t>(cutter.VertexCount()));
  for (int i = 0; i < cutter.VertexCount(); ++i) {
    const Vec3& p = cutter.positions[static_cast<size_t>(i)];
    KnifeHullPoint hp;
    hp.x = Dot(p, u);
    hp.y = Dot(p, v);
    hp.index = i;
    pts.push_back(hp);
  }
  std::sort(pts.begin(), pts.end(), [](const KnifeHullPoint& a, const KnifeHullPoint& b) {
    return a.x < b.x || (a.x == b.x && a.y < b.y);
  });
  std::vector<KnifeHullPoint> hull;
  for (const KnifeHullPoint& p : pts) {
    while (hull.size() >= 2 && Cross2(hull[hull.size() - 2], hull.back(), p) <= 0.0f) hull.pop_back();
    hull.push_back(p);
  }
  const size_t lower = hull.size();
  for (int i = static_cast<int>(pts.size()) - 2; i >= 0; --i) {
    const KnifeHullPoint& p = pts[static_cast<size_t>(i)];
    while (hull.size() > lower && Cross2(hull[hull.size() - 2], hull.back(), p) <= 0.0f) hull.pop_back();
    hull.push_back(p);
  }
  if (hull.size() > 1) hull.pop_back();
  if (hull.size() < 3) return false;
  bool any = false;
  for (size_t i = 0; i < hull.size(); ++i) {
    const Vec3& a = cutter.positions[static_cast<size_t>(hull[i].index)];
    const Vec3& b = cutter.positions[static_cast<size_t>(hull[(i + 1) % hull.size()].index)];
    Vec3 normal = Cross(b - a, w);
    if (LengthSq(normal) < 1.0e-12f) continue;
    normal = Normalize(normal);
    if (BisectMeshEx(mesh, sel, a, normal, false, 0)) any = true;
  }
  return any;
}

}  // namespace caligo
