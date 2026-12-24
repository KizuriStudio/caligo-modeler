#include "caligo/ops.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <tuple>
#include <queue>
#include <unordered_map>
#include <unordered_set>

namespace caligo {

void Selection::Resize(const Mesh& mesh) {
  verts.assign(mesh.positions.size(), 0);
  faces.assign(mesh.faces.size(), 0);
  edges.clear();
}

void Selection::Clear() {
  std::fill(verts.begin(), verts.end(), static_cast<uint8_t>(0));
  std::fill(faces.begin(), faces.end(), static_cast<uint8_t>(0));
  edges.clear();
}

bool Selection::Empty() const {
  for (uint8_t v : verts) {
    if (v) return false;
  }
  for (uint8_t f : faces) {
    if (f) return false;
  }
  return edges.empty();
}

int Selection::VertexCount() const {
  int n = 0;
  for (uint8_t v : verts) n += v ? 1 : 0;
  return n;
}

int Selection::FaceCount() const {
  int n = 0;
  for (uint8_t f : faces) n += f ? 1 : 0;
  return n;
}

bool ExtrudeFaces(Mesh& mesh, Selection& sel, float distance) {
  if (sel.faces.size() != mesh.faces.size()) sel.Resize(mesh);
  std::vector<int> selected;
  for (int f = 0; f < static_cast<int>(mesh.faces.size()); ++f) {
    if (sel.faces[f]) selected.push_back(f);
  }
  if (selected.empty()) return false;

  Vec3 regionNormal{0.0f, 0.0f, 0.0f};
  for (int f : selected) regionNormal += FaceNormal(mesh, f) * FaceArea(mesh, f);
  regionNormal = Normalize(regionNormal);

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
    const int id = static_cast<int>(mesh.positions.size());
    mesh.positions.push_back(mesh.positions[v] + regionNormal * distance);
    vmap.emplace(v, id);
    return id;
  };

  std::vector<Face> newSelected;
  newSelected.reserve(selected.size());
  for (int f : selected) {
    Face nf;
    for (int v : mesh.faces[f].v) nf.v.push_back(newVert(v));
    newSelected.push_back(nf);
  }

  std::vector<Face> sides;
  for (int f : selected) {
    const auto& verts = mesh.faces[f].v;
    const int n = static_cast<int>(verts.size());
    for (int i = 0; i < n; ++i) {
      const int a = verts[i];
      const int b = verts[(i + 1) % n];
      if (edgeCount[EdgeKey(a, b)] != 1) continue;
      const int na = newVert(a);
      const int nb = newVert(b);
      sides.push_back({{a, b, nb, na}});
    }
  }

  for (size_t k = 0; k < selected.size(); ++k) mesh.faces[selected[k]] = newSelected[k];
  for (Face& side : sides) mesh.faces.push_back(side);

  sel.Resize(mesh);
  for (int f : selected) sel.faces[f] = 1;
  return true;
}

bool ExtrudeFacesIndividual(Mesh& mesh, Selection& sel, float distance) {
  if (sel.faces.size() != mesh.faces.size()) sel.Resize(mesh);
  std::vector<int> selected;
  for (int f = 0; f < static_cast<int>(mesh.faces.size()); ++f) {
    if (sel.faces[f]) selected.push_back(f);
  }
  if (selected.empty()) return false;
  std::vector<Face> sides;
  for (int f : selected) {
    const Face original = mesh.faces[f];
    const int n = static_cast<int>(original.v.size());
    if (n < 3) continue;
    const Vec3 normal = FaceNormal(mesh, f);
    std::vector<int> ring(n);
    for (int i = 0; i < n; ++i) {
      ring[i] = static_cast<int>(mesh.positions.size());
      mesh.positions.push_back(mesh.positions[original.v[i]] + normal * distance);
    }
    for (int i = 0; i < n; ++i) {
      const int a = original.v[i];
      const int b = original.v[(i + 1) % n];
      const int na = ring[i];
      const int nb = ring[(i + 1) % n];
      sides.push_back({{a, b, nb, na}});
    }
    mesh.faces[f] = Face{ring};
  }
  for (Face& side : sides) mesh.faces.push_back(std::move(side));
  sel.Resize(mesh);
  for (int f : selected) sel.faces[f] = 1;
  return true;
}

bool ExtrudeEdges(Mesh& mesh, Selection& sel, float distance) {
  if (sel.edges.empty()) return false;
  Topology t = BuildTopology(mesh);
  std::vector<int> selectedEdges;
  for (int e = 0; e < static_cast<int>(t.edges.size()); ++e) {
    if (sel.edges.count(EdgeKey(t.edges[e].a, t.edges[e].b))) selectedEdges.push_back(e);
  }
  if (selectedEdges.empty()) return false;

  std::unordered_map<int, Vec3> accumulated;
  for (int e : selectedEdges) {
    Vec3 n{0.0f, 0.0f, 0.0f};
    for (int f : t.edgeFaces[e]) n += FaceNormal(mesh, f);
    if (LengthSq(n) < 1.0e-12f) n = {0.0f, 1.0f, 0.0f};
    n = Normalize(n);
    accumulated[t.edges[e].a] += n;
    accumulated[t.edges[e].b] += n;
  }
  std::unordered_map<int, int> newVert;
  for (const auto& [v, n] : accumulated) {
    const int id = static_cast<int>(mesh.positions.size());
    mesh.positions.push_back(mesh.positions[v] + Normalize(n) * distance);
    newVert[v] = id;
  }

  std::unordered_set<uint64_t> newEdges;
  std::vector<Face> added;
  for (int e : selectedEdges) {
    int a = t.edges[e].a;
    int b = t.edges[e].b;
    // Orient a -> b along the winding of an adjacent face when possible.
    bool oriented = false;
    if (!t.edgeFaces[e].empty()) {
      const auto& verts = mesh.faces[t.edgeFaces[e][0]].v;
      const int n = static_cast<int>(verts.size());
      for (int i = 0; i < n; ++i) {
        if (verts[i] == a && verts[(i + 1) % n] == b) {
          oriented = true;
          break;
        }
        if (verts[i] == b && verts[(i + 1) % n] == a) {
          std::swap(a, b);
          oriented = true;
          break;
        }
      }
    }
    (void)oriented;
    const int na = newVert[a];
    const int nb = newVert[b];
    added.push_back({{a, b, nb, na}});
    newEdges.insert(EdgeKey(na, nb));
  }
  for (Face& f : added) mesh.faces.push_back(f);
  sel.Resize(mesh);
  sel.edges = std::move(newEdges);
  return true;
}

bool InsetFaces(Mesh& mesh, Selection& sel, float amount) {
  if (sel.faces.size() != mesh.faces.size()) sel.Resize(mesh);
  if (amount <= 1.0e-5f) return false;
  std::vector<int> selected;
  for (int f = 0; f < static_cast<int>(mesh.faces.size()); ++f) {
    if (sel.faces[f]) selected.push_back(f);
  }
  if (selected.empty()) return false;

  std::vector<Face> rings;
  for (int f : selected) {
    const auto& verts = mesh.faces[f].v;
    const int n = static_cast<int>(verts.size());
    if (n < 3) continue;
    const Vec3 c = FaceCentroid(mesh, f);
    float radius = 0.0f;
    for (int v : verts) radius += Length(mesh.positions[v] - c);
    radius /= static_cast<float>(n);
    if (radius < 1.0e-6f) continue;
    const float t = Clamp(amount / radius, 0.02f, 0.85f);
    std::vector<int> inner(n);
    for (int i = 0; i < n; ++i) {
      inner[i] = static_cast<int>(mesh.positions.size());
      mesh.positions.push_back(c + (mesh.positions[verts[i]] - c) * (1.0f - t));
    }
    Face innerFace;
    for (int i = 0; i < n; ++i) {
      rings.push_back({{verts[i], verts[(i + 1) % n], inner[(i + 1) % n], inner[i]}});
      innerFace.v.push_back(inner[i]);
    }
    mesh.faces[f] = innerFace;
  }
  for (Face& ring : rings) mesh.faces.push_back(ring);
  sel.Resize(mesh);
  for (int f : selected) sel.faces[f] = 1;
  return true;
}

bool InsetRegionFaces(Mesh& mesh, Selection& sel, float amount) {
  if (sel.faces.size() != mesh.faces.size()) sel.Resize(mesh);
  if (amount <= 1.0e-5f) return false;
  std::vector<int> selected;
  for (int f = 0; f < static_cast<int>(mesh.faces.size()); ++f) {
    if (sel.faces[f]) selected.push_back(f);
  }
  if (selected.empty()) return false;

  struct BoundaryEdge {
    int face;
    int a;
    int b;
  };
  std::unordered_map<uint64_t, int> edgeUse;
  for (int f : selected) {
    const auto& verts = mesh.faces[f].v;
    const int n = static_cast<int>(verts.size());
    for (int i = 0; i < n; ++i) edgeUse[EdgeKey(verts[i], verts[(i + 1) % n])]++;
  }
  std::vector<BoundaryEdge> boundary;
  std::unordered_map<int, Vec3> inward;
  for (int f : selected) {
    const auto& verts = mesh.faces[f].v;
    const int n = static_cast<int>(verts.size());
    if (n < 3) continue;
    const Vec3 nrm = FaceNormal(mesh, f);
    const Vec3 center = FaceCentroid(mesh, f);
    for (int i = 0; i < n; ++i) {
      const int a = verts[i];
      const int b = verts[(i + 1) % n];
      if (edgeUse[EdgeKey(a, b)] != 1) continue;
      boundary.push_back({f, a, b});
      const Vec3 pa = mesh.positions[a];
      const Vec3 pb = mesh.positions[b];
      const Vec3 edge = pb - pa;
      if (LengthSq(edge) < 1.0e-12f) continue;
      Vec3 dir = Cross(nrm, edge);
      if (LengthSq(dir) < 1.0e-12f) continue;
      dir = Normalize(dir);
      if (Dot(dir, center - (pa + pb) * 0.5f) < 0.0f) dir = -dir;
      inward[a] += dir;
      inward[b] += dir;
    }
  }
  if (boundary.empty()) return false;

  std::unordered_map<int, int> split;
  std::unordered_map<int, float> spacing;
  std::unordered_map<int, float> extent;
  for (const BoundaryEdge& be : boundary) {
    const float len = Length(mesh.positions[be.b] - mesh.positions[be.a]);
    spacing[be.a] += len;
    spacing[be.b] += len;
    extent[be.a] += 1.0f;
    extent[be.b] += 1.0f;
  }
  for (const auto& [v, acc] : inward) {
    Vec3 dir = acc;
    if (LengthSq(dir) < 1.0e-12f) dir = {0.0f, 1.0f, 0.0f};
    dir = Normalize(dir);
    const float avgEdge = spacing[v] / std::max(1.0f, extent[v]);
    const float offset = std::min(amount, 0.45f * avgEdge);
    split[v] = static_cast<int>(mesh.positions.size());
    mesh.positions.push_back(mesh.positions[v] + dir * offset);
  }
  for (int f : selected) {
    for (int& v : mesh.faces[f].v) {
      auto it = split.find(v);
      if (it != split.end()) v = it->second;
    }
  }
  std::vector<Face> rings;
  rings.reserve(boundary.size());
  for (const BoundaryEdge& be : boundary) {
    rings.push_back({{be.a, be.b, split[be.b], split[be.a]}});
  }
  for (Face& ring : rings) mesh.faces.push_back(std::move(ring));
  sel.Resize(mesh);
  for (int f : selected) sel.faces[f] = 1;
  return true;
}

bool SpinFaces(Mesh& mesh, Selection& sel, int axis, float angleDeg, int steps) {
  if (sel.faces.size() != mesh.faces.size()) sel.Resize(mesh);
  axis = ClampInt(axis, 0, 2);
  steps = ClampInt(steps, 1, 96);
  const float total = Clamp(angleDeg, -360.0f, 360.0f) * kPi / 180.0f;
  if (std::fabs(total) < 1.0e-4f) return false;
  std::vector<int> selected;
  for (int f = 0; f < static_cast<int>(mesh.faces.size()); ++f) {
    if (sel.faces[f]) selected.push_back(f);
  }
  if (selected.empty()) return false;
  auto rotatePoint = [&](const Vec3& p, float angle) {
    const float c = std::cos(angle);
    const float s = std::sin(angle);
    if (axis == 0) return Vec3{p.x, p.y * c - p.z * s, p.y * s + p.z * c};
    if (axis == 1) return Vec3{p.x * c + p.z * s, p.y, -p.x * s + p.z * c};
    return Vec3{p.x * c - p.y * s, p.x * s + p.y * c, p.z};
  };
  std::vector<Face> added;
  std::vector<int> finalFaces;
  const bool fullTurn = std::fabs(std::fabs(angleDeg) - 360.0f) < 0.01f;
  for (int f : selected) {
    const Face profile = mesh.faces[f];
    const int n = static_cast<int>(profile.v.size());
    if (n < 3) continue;
    std::vector<int> prev = profile.v;
    for (int k = 1; k <= steps; ++k) {
      const float angle = total * static_cast<float>(k) / static_cast<float>(steps);
      std::vector<int> cur(n);
      if (fullTurn && k == steps) {
        cur = profile.v;
      } else {
        for (int i = 0; i < n; ++i) {
          cur[i] = static_cast<int>(mesh.positions.size());
          mesh.positions.push_back(rotatePoint(mesh.positions[profile.v[i]], angle));
        }
      }
      for (int i = 0; i < n; ++i) {
        const int j = (i + 1) % n;
        added.push_back({{prev[i], prev[j], cur[j], cur[i]}});
      }
      if (k == steps && !fullTurn) {
        Face cap;
        for (int i = n - 1; i >= 0; --i) cap.v.push_back(cur[i]);
        finalFaces.push_back(static_cast<int>(mesh.faces.size()));
        mesh.faces.push_back(cap);
      }
      prev = cur;
    }
  }
  if (added.empty()) return false;
  for (Face& face : added) mesh.faces.push_back(std::move(face));
  const size_t faceCountBefore = mesh.faces.size();
  WeldVertices(mesh, 1.0e-4f);
  CompactMesh(mesh);
  sel.Resize(mesh);
  if (!finalFaces.empty() && mesh.faces.size() == faceCountBefore) {
    for (int f : finalFaces) {
      if (f >= 0 && f < static_cast<int>(sel.faces.size())) sel.faces[f] = 1;
    }
  }
  return true;
}

bool BridgeSelectedFaces(Mesh& mesh, Selection& sel) {
  if (sel.faces.size() != mesh.faces.size()) sel.Resize(mesh);
  std::vector<int> selected;
  for (int f = 0; f < static_cast<int>(mesh.faces.size()); ++f) {
    if (sel.faces[f]) selected.push_back(f);
  }
  if (selected.size() != 2) return false;
  const int fa = selected[0];
  const int fb = selected[1];
  const Face a = mesh.faces[fa];
  const Face b = mesh.faces[fb];
  const int n = static_cast<int>(a.v.size());
  if (n < 3 || static_cast<int>(b.v.size()) != n) return false;
  for (int va : a.v) {
    for (int vb : b.v) {
      if (va == vb) return false;
    }
  }
  auto pa = [&](int i) { return mesh.positions[a.v[i]]; };
  float bestCost = 1.0e30f;
  int bestStart = 0;
  int bestDir = 1;
  for (int start = 0; start < n; ++start) {
    for (int dir : {1, -1}) {
      float cost = 0.0f;
      for (int i = 0; i < n; ++i) {
        const int j = ((start + dir * i) % n + n) % n;
        cost += LengthSq(pa(i) - mesh.positions[b.v[j]]);
      }
      if (cost < bestCost) {
        bestCost = cost;
        bestStart = start;
        bestDir = dir;
      }
    }
  }
  std::vector<int> bAligned(n);
  for (int i = 0; i < n; ++i) {
    const int j = ((bestStart + bestDir * i) % n + n) % n;
    bAligned[i] = b.v[j];
  }
  Vec3 centerA{0.0f, 0.0f, 0.0f};
  Vec3 centerB{0.0f, 0.0f, 0.0f};
  for (int v : a.v) centerA += mesh.positions[v];
  for (int v : b.v) centerB += mesh.positions[v];
  centerA = centerA / static_cast<float>(n);
  centerB = centerB / static_cast<float>(n);
  const Vec3 axis = centerB - centerA;
  std::vector<Face> quads;
  quads.reserve(n);
  for (int i = 0; i < n; ++i) {
    const int j = (i + 1) % n;
    quads.push_back({{a.v[i], a.v[j], bAligned[j], bAligned[i]}});
  }
  const float axisLenSq = LengthSq(axis);
  float radialScore = 0.0f;
  for (const Face& q : quads) {
    const Vec3 qn = Cross(mesh.positions[q.v[1]] - mesh.positions[q.v[0]], mesh.positions[q.v[3]] - mesh.positions[q.v[0]]);
    Vec3 qc{0.0f, 0.0f, 0.0f};
    for (int v : q.v) qc += mesh.positions[v];
    qc = qc / static_cast<float>(q.v.size());
    Vec3 radial = qc - centerA;
    if (axisLenSq > 1.0e-12f) {
      const float t = Dot(radial, axis) / axisLenSq;
      radial = radial - axis * t;
    }
    radialScore += Dot(qn, radial);
  }
  if (radialScore < 0.0f) {
    for (Face& q : quads) std::reverse(q.v.begin(), q.v.end());
  }
  mesh.faces.erase(mesh.faces.begin() + fb);
  mesh.faces.erase(mesh.faces.begin() + fa);
  sel.Resize(mesh);
  for (Face& q : quads) {
    sel.faces[mesh.faces.size()] = 1;
    mesh.faces.push_back(std::move(q));
  }
  return true;
}

bool BisectMesh(Mesh& mesh, Selection& sel, const Vec3& planePoint, const Vec3& planeNormal) {
  if (mesh.faces.empty() || LengthSq(planeNormal) < 1.0e-12f) return false;
  const Vec3 n = Normalize(planeNormal);
  const float eps = 1.0e-5f;
  std::unordered_map<uint64_t, int> cutVertex;
  auto cutOnEdge = [&](int a, int b) -> int {
    const uint64_t key = EdgeKey(a, b);
    auto it = cutVertex.find(key);
    if (it != cutVertex.end()) return it->second;
    const Vec3& pa = mesh.positions[a];
    const Vec3& pb = mesh.positions[b];
    const float da = Dot(n, pa - planePoint);
    const float db = Dot(n, pb - planePoint);
    float t = 0.5f;
    if (std::fabs(db - da) > 1.0e-12f) t = Clamp(-da / (db - da), 0.0f, 1.0f);
    const int idx = static_cast<int>(mesh.positions.size());
    mesh.positions.push_back(Lerp(pa, pb, t));
    cutVertex.emplace(key, idx);
    return idx;
  };
  const int originalFaceCount = mesh.FaceCount();
  std::vector<Face> extraFaces;
  bool cut = false;
  for (int f = 0; f < originalFaceCount; ++f) {
    const Face face = mesh.faces[f];
    const int count = static_cast<int>(face.v.size());
    if (count < 3) continue;
    std::vector<float> d(count);
    int posCount = 0;
    int negCount = 0;
    for (int i = 0; i < count; ++i) {
      d[i] = Dot(n, mesh.positions[face.v[i]] - planePoint);
      if (d[i] > eps) posCount++;
      else if (d[i] < -eps) negCount++;
    }
    if (posCount == 0 || negCount == 0) continue;
    cut = true;
    Face posFace;
    Face negFace;
    for (int i = 0; i < count; ++i) {
      const int j = (i + 1) % count;
      const int vi = face.v[i];
      const float di = d[i];
      const float dj = d[j];
      if (di >= -eps) posFace.v.push_back(vi);
      if (di <= eps) negFace.v.push_back(vi);
      if ((di > eps && dj < -eps) || (di < -eps && dj > eps)) {
        const int c = cutOnEdge(vi, face.v[j]);
        posFace.v.push_back(c);
        negFace.v.push_back(c);
      }
    }
    if (posFace.v.size() >= 3) mesh.faces[f] = posFace;
    if (negFace.v.size() >= 3) extraFaces.push_back(negFace);
  }
  if (!cut) return false;
  for (Face& face : extraFaces) mesh.faces.push_back(std::move(face));
  WeldVertices(mesh, 1.0e-5f);
  CompactMesh(mesh);
  sel.Resize(mesh);
  return true;
}

bool RecalculateNormals(Mesh& mesh) {
  const int nf = static_cast<int>(mesh.faces.size());
  if (nf == 0) return false;
  const Topology topo = BuildTopology(mesh);
  std::vector<int> flip(nf, -1);
  std::vector<std::vector<std::pair<int, bool>>> adj(nf);
  for (int e = 0; e < static_cast<int>(topo.edges.size()); ++e) {
    if (topo.edgeFaces[e].size() != 2) continue;
    const int f0 = topo.edgeFaces[e][0];
    const int f1 = topo.edgeFaces[e][1];
    const int a = topo.edges[e].a;
    const int b = topo.edges[e].b;
    auto directed = [&](int f) {
      const auto& v = mesh.faces[f].v;
      const int n = static_cast<int>(v.size());
      for (int i = 0; i < n; ++i) {
        if (v[i] == a && v[(i + 1) % n] == b) return true;
        if (v[i] == b && v[(i + 1) % n] == a) return false;
      }
      return false;
    };
    const bool same = directed(f0) == directed(f1);
    adj[f0].push_back({f1, same});
    adj[f1].push_back({f0, same});
  }
  bool changed = false;
  for (int start = 0; start < nf; ++start) {
    if (flip[start] >= 0) continue;
    flip[start] = 0;
    std::queue<int> q;
    q.push(start);
    while (!q.empty()) {
      const int f = q.front();
      q.pop();
      for (const auto& [g, same] : adj[f]) {
        if (flip[g] >= 0) continue;
        flip[g] = same ? (1 - flip[f]) : flip[f];
        q.push(g);
      }
    }
  }
  for (int f = 0; f < nf; ++f) {
    if (flip[f] == 1) {
      std::reverse(mesh.faces[f].v.begin(), mesh.faces[f].v.end());
      changed = true;
    }
  }
  // Pick the outward orientation using signed volume when possible.
  double volume = 0.0;
  Vec3 center{0.0f, 0.0f, 0.0f};
  for (const Vec3& p : mesh.positions) center += p;
  if (!mesh.positions.empty()) center = center / static_cast<float>(mesh.positions.size());
  double outward = 0.0;
  for (int f = 0; f < nf; ++f) {
    const Face& face = mesh.faces[f];
    if (face.v.size() < 3) continue;
    const Vec3& a = mesh.positions[face.v[0]];
    for (size_t i = 1; i + 1 < face.v.size(); ++i) {
      const Vec3& b = mesh.positions[face.v[i]];
      const Vec3& c = mesh.positions[face.v[i + 1]];
      volume += static_cast<double>(Dot(a, Cross(b, c))) / 6.0;
    }
    outward += static_cast<double>(Dot(FaceNormal(mesh, f), FaceCentroid(mesh, f) - center));
  }
  const bool invert = std::fabs(volume) > 1.0e-7 ? volume < 0.0 : outward < 0.0;
  if (invert) {
    for (Face& face : mesh.faces) std::reverse(face.v.begin(), face.v.end());
    changed = true;
  }
  return changed;
}

bool BevelSelectedEdges(Mesh& mesh, Selection& sel, float width, int segments, bool selectionOnly,
                        float profile, float percent, float angleLimitDeg) {
  if (width <= 1.0e-5f || mesh.faces.empty()) return false;
  segments = ClampInt(segments, 1, 12);
  profile = Clamp(profile, 0.0f, 1.0f);
  Topology t = BuildTopology(mesh);
  const int nf = static_cast<int>(mesh.faces.size());
  const int ne = static_cast<int>(t.edges.size());
  if (percent > 0.0f) {
    double totalLength = 0.0;
    int count = 0;
    for (int e = 0; e < ne; ++e) {
      if (t.edgeFaces[e].size() != 2) continue;
      totalLength += static_cast<double>(Length(mesh.positions[t.edges[e].a] - mesh.positions[t.edges[e].b]));
      ++count;
    }
    if (count > 0) width = static_cast<float>(totalLength / count) * (percent / 100.0f);
    if (width <= 1.0e-5f) return false;
  }
  auto angleAllowed = [&](int e) {
    if (angleLimitDeg <= 1.0e-4f) return true;
    if (t.edgeFaces[e].size() != 2) return false;
    const Vec3 n0 = FaceNormal(mesh, t.edgeFaces[e][0]);
    const Vec3 n1 = FaceNormal(mesh, t.edgeFaces[e][1]);
    const float dot = Clamp(Dot(n0, n1), -1.0f, 1.0f);
    const float deg = std::acos(dot) * 180.0f / kPi;
    return deg >= angleLimitDeg - 1.0e-3f;
  };
  std::vector<uint8_t> beveled(ne, 0);
  std::unordered_map<uint64_t, int> edgeIndex;
  edgeIndex.reserve(t.edges.size() * 2);
  for (int e = 0; e < ne; ++e) {
    edgeIndex.emplace(EdgeKey(t.edges[e].a, t.edges[e].b), e);
    if (t.edgeFaces[e].size() == 2 && angleAllowed(e)) beveled[e] = selectionOnly ? 0 : 1;
  }
  if (selectionOnly) {
    if (!sel.edges.empty()) {
      for (int e = 0; e < ne; ++e) {
        if (t.edgeFaces[e].size() != 2 || !angleAllowed(e)) continue;
        if (sel.edges.count(EdgeKey(t.edges[e].a, t.edges[e].b))) beveled[e] = 1;
      }
    } else if (sel.faces.size() == mesh.faces.size()) {
      for (int e = 0; e < ne; ++e) {
        if (t.edgeFaces[e].size() != 2 || !angleAllowed(e)) continue;
        const bool f0 = sel.faces[t.edgeFaces[e][0]] != 0;
        const bool f1 = sel.faces[t.edgeFaces[e][1]] != 0;
        if (f0 != f1) beveled[e] = 1;
      }
    }
    bool any = false;
    for (uint8_t b : beveled) {
      if (b) {
        any = true;
        break;
      }
    }
    if (!any) {
      for (int e = 0; e < ne; ++e) {
        if (t.edgeFaces[e].size() == 2 && angleAllowed(e)) beveled[e] = 1;
      }
    }
  }

  Mesh out;
  out.positions = mesh.positions;
  std::vector<std::vector<int>> cornerVert(nf);
  std::map<std::tuple<int, int, int>, int> cornerCache;
  for (int f = 0; f < nf; ++f) {
    const auto& verts = mesh.faces[f].v;
    const int n = static_cast<int>(verts.size());
    cornerVert[f].resize(n);
    for (int i = 0; i < n; ++i) {
      const int v = verts[i];
      const int prev = verts[(i + n - 1) % n];
      const int next = verts[(i + 1) % n];
      auto ep = edgeIndex.find(EdgeKey(v, prev));
      auto en = edgeIndex.find(EdgeKey(v, next));
      if (ep == edgeIndex.end() || en == edgeIndex.end()) {
        cornerVert[f][i] = v;
        continue;
      }
      const int ePrev = ep->second;
      const int eNext = en->second;
      const bool movePrev = beveled[eNext] != 0;
      const bool moveNext = beveled[ePrev] != 0;
      if (!movePrev && !moveNext) {
        cornerVert[f][i] = v;
        continue;
      }
      int ea = movePrev ? ePrev : -1;
      int eb = moveNext ? eNext : -1;
      if (ea > eb) std::swap(ea, eb);
      const auto key = std::make_tuple(v, ea, eb);
      auto it = cornerCache.find(key);
      if (it != cornerCache.end()) {
        cornerVert[f][i] = it->second;
        continue;
      }
      Vec3 p = mesh.positions[v];
      if (movePrev) {
        const Vec3 dp = mesh.positions[prev] - mesh.positions[v];
        const float lp = Length(dp);
        if (lp > 1.0e-8f) p += dp * (std::min(width, 0.45f * lp) / lp);
      }
      if (moveNext) {
        const Vec3 dn = mesh.positions[next] - mesh.positions[v];
        const float ln = Length(dn);
        if (ln > 1.0e-8f) p += dn * (std::min(width, 0.45f * ln) / ln);
      }
      const int idx = static_cast<int>(out.positions.size());
      out.positions.push_back(p);
      cornerCache.emplace(key, idx);
      cornerVert[f][i] = idx;
    }
  }
  std::vector<std::vector<int>> vertBeveledEdges(mesh.positions.size());
  for (int e = 0; e < ne; ++e) {
    if (!beveled[e]) continue;
    vertBeveledEdges[t.edges[e].a].push_back(e);
    vertBeveledEdges[t.edges[e].b].push_back(e);
  }
  // At a vertex where the bevel ends (exactly one beveled edge), faces that do not touch that edge
  // have their corner replaced by the two rail points, in boundary order.
  std::unordered_map<uint64_t, int> railOnEdge;
  for (int v = 0; v < static_cast<int>(mesh.positions.size()); ++v) {
    if (vertBeveledEdges[v].size() != 1) continue;
    const int e = vertBeveledEdges[v][0];
    const int other = t.edges[e].a == v ? t.edges[e].b : t.edges[e].a;
    for (int f : t.edgeFaces[e]) {
      const auto& fv = mesh.faces[f].v;
      const int n = static_cast<int>(fv.size());
      for (int i = 0; i < n; ++i) {
        if (fv[i] != v) continue;
        const int prev = fv[(i + n - 1) % n];
        const int next = fv[(i + 1) % n];
        const int neighbor = prev == other ? next : prev;
        railOnEdge.emplace(EdgeKey(v, neighbor), cornerVert[f][i]);
        break;
      }
    }
  }
  std::vector<std::vector<std::vector<int>>> cornerList(nf);
  for (int f = 0; f < nf; ++f) {
    const auto& verts = mesh.faces[f].v;
    const int n = static_cast<int>(verts.size());
    cornerList[f].resize(n);
    for (int i = 0; i < n; ++i) {
      const int v = verts[i];
      cornerList[f][i].push_back(cornerVert[f][i]);
      if (vertBeveledEdges[v].size() != 1) continue;
      const int e = vertBeveledEdges[v][0];
      if (t.edgeFaces[e][0] == f || t.edgeFaces[e][1] == f) continue;
      const int prev = verts[(i + n - 1) % n];
      const int next = verts[(i + 1) % n];
      auto ip = railOnEdge.find(EdgeKey(v, prev));
      auto in = railOnEdge.find(EdgeKey(v, next));
      const int pPrev = ip != railOnEdge.end() ? ip->second : v;
      const int pNext = in != railOnEdge.end() ? in->second : v;
      cornerList[f][i].clear();
      cornerList[f][i].push_back(pPrev);
      if (pNext != pPrev) cornerList[f][i].push_back(pNext);
    }
  }
  for (int f = 0; f < nf; ++f) {
    Face face;
    for (const auto& corner : cornerList[f]) {
      for (int id : corner) face.v.push_back(id);
    }
    out.faces.push_back(std::move(face));
  }

  std::unordered_map<int, std::vector<int>> vertexChain;
  for (int e = 0; e < ne; ++e) {
    if (!beveled[e]) continue;
    if (t.edgeFaces[e].size() != 2) continue;
    int f = t.edgeFaces[e][0];
    int g = t.edgeFaces[e][1];
    const int a = t.edges[e].a;
    const int b = t.edges[e].b;
    int fi = -1;
    int gi = -1;
    {
      const auto& fv = mesh.faces[f].v;
      const int n = static_cast<int>(fv.size());
      for (int i = 0; i < n; ++i) {
        if (fv[i] == a && fv[(i + 1) % n] == b) {
          fi = i;
          break;
        }
      }
    }
    if (fi < 0) {
      std::swap(f, g);
      const auto& fv = mesh.faces[f].v;
      const int n = static_cast<int>(fv.size());
      for (int i = 0; i < n; ++i) {
        if (fv[i] == a && fv[(i + 1) % n] == b) {
          fi = i;
          break;
        }
      }
    }
    {
      const auto& gv = mesh.faces[g].v;
      const int n = static_cast<int>(gv.size());
      for (int i = 0; i < n; ++i) {
        if (gv[i] == b && gv[(i + 1) % n] == a) {
          gi = i;
          break;
        }
      }
    }
    if (fi < 0 || gi < 0) continue;
    const int fn = static_cast<int>(mesh.faces[f].v.size());
    const int gn = static_cast<int>(mesh.faces[g].v.size());
    const int aF = cornerVert[f][fi];
    const int bF = cornerVert[f][(fi + 1) % fn];
    const int bG = cornerVert[g][gi];
    const int aG = cornerVert[g][(gi + 1) % gn];
    if (segments <= 1) {
      out.faces.push_back({{aF, aG, bG, bF}});
      continue;
    }
    const Vec3 nf2 = FaceNormal(mesh, f);
    const Vec3 ng2 = FaceNormal(mesh, g);
    Vec3 outward = nf2 + ng2;
    if (LengthSq(outward) > 1.0e-10f) outward = Normalize(outward);
    const float bulge = 0.2071f * width;
    std::vector<int> ringA(segments + 1);
    std::vector<int> ringB(segments + 1);
    ringA[0] = aF;
    ringA[segments] = aG;
    ringB[0] = bF;
    ringB[segments] = bG;
    for (int s = 1; s < segments; ++s) {
      const float tt = static_cast<float>(s) / static_cast<float>(segments);
      const float off = bulge * std::sin(kPi * tt) * (profile * 2.0f);
      const Vec3 pa = Lerp(out.positions[aF], out.positions[aG], tt) + outward * off;
      const Vec3 pb = Lerp(out.positions[bF], out.positions[bG], tt) + outward * off;
      ringA[s] = static_cast<int>(out.positions.size());
      out.positions.push_back(pa);
      ringB[s] = static_cast<int>(out.positions.size());
      out.positions.push_back(pb);
    }
    for (int s = 1; s < segments; ++s) {
      vertexChain[a].push_back(ringA[s]);
      vertexChain[b].push_back(ringB[s]);
    }
    for (int s = 0; s < segments; ++s) {
      out.faces.push_back({{ringA[s], ringA[s + 1], ringB[s + 1], ringB[s]}});
    }
  }

  // Corner polygons at each beveled vertex.
  for (int v = 0; v < static_cast<int>(mesh.positions.size()); ++v) {
    const auto& incident = t.vertexFaces[v];
    if (incident.size() < 3) continue;
    std::vector<int> pts;
    std::unordered_set<int> seen;
    auto addPoint = [&](int p) {
      if (seen.insert(p).second) pts.push_back(p);
    };
    Vec3 vertexNormal{0.0f, 0.0f, 0.0f};
    for (int f : incident) {
      vertexNormal += FaceNormal(mesh, f);
      const auto& fv = mesh.faces[f].v;
      for (int i = 0; i < static_cast<int>(fv.size()); ++i) {
        if (fv[i] == v) {
          for (int id : cornerList[f][i]) addPoint(id);
          break;
        }
      }
    }
    auto chain = vertexChain.find(v);
    if (chain != vertexChain.end()) {
      for (int p : chain->second) addPoint(p);
    }
    if (pts.size() < 3) continue;
    if (LengthSq(vertexNormal) < 1.0e-12f) continue;
    vertexNormal = Normalize(vertexNormal);
    Vec3 center{0.0f, 0.0f, 0.0f};
    for (int p : pts) center += out.positions[p];
    center = center / static_cast<float>(pts.size());
    const Vec3 ref = std::fabs(vertexNormal.x) < 0.9f ? Vec3{1.0f, 0.0f, 0.0f} : Vec3{0.0f, 0.0f, 1.0f};
    const Vec3 u = Normalize(Cross(vertexNormal, ref));
    const Vec3 w = Cross(vertexNormal, u);
    std::vector<std::pair<float, int>> ordered;
    ordered.reserve(pts.size());
    for (int p : pts) {
      const Vec3 d = out.positions[p] - center;
      ordered.push_back({std::atan2(Dot(d, w), Dot(d, u)), p});
    }
    std::sort(ordered.begin(), ordered.end(),
              [](const auto& lhs, const auto& rhs) { return lhs.first < rhs.first; });
    Face hole;
    for (const auto& [angle, p] : ordered) {
      (void)angle;
      hole.v.push_back(p);
    }
    Vec3 nrm{0.0f, 0.0f, 0.0f};
    const int hn = static_cast<int>(hole.v.size());
    for (int i = 0; i < hn; ++i) {
      const Vec3& p0 = out.positions[hole.v[i]];
      const Vec3& p1 = out.positions[hole.v[(i + 1) % hn]];
      nrm.x += (p0.y - p1.y) * (p0.z + p1.z);
      nrm.y += (p0.z - p1.z) * (p0.x + p1.x);
      nrm.z += (p0.x - p1.x) * (p0.y + p1.y);
    }
    if (Dot(nrm, vertexNormal) < 0.0f) std::reverse(hole.v.begin(), hole.v.end());
    if (hole.v.size() > 4) {
      const int centerIndex = static_cast<int>(out.positions.size());
      out.positions.push_back(center);
      const int hn2 = static_cast<int>(hole.v.size());
      for (int i = 0; i < hn2; ++i) {
        out.faces.push_back({{centerIndex, hole.v[i], hole.v[(i + 1) % hn2]}});
      }
    } else {
      out.faces.push_back(hole);
    }
  }
  CompactMesh(out);
  mesh = std::move(out);
  sel.Resize(mesh);
  return true;
}

bool BevelAllEdges(Mesh& mesh, Selection& sel, float width, int segments) {
  return BevelSelectedEdges(mesh, sel, width, segments, false);
}

bool SubdivideSelectedFaces(Mesh& mesh, Selection& sel) {
  if (sel.faces.size() != mesh.faces.size()) sel.Resize(mesh);
  std::vector<int> selected;
  for (int f = 0; f < static_cast<int>(mesh.faces.size()); ++f) {
    if (sel.faces[f]) selected.push_back(f);
  }
  if (selected.empty()) return false;
  Topology t = BuildTopology(mesh);
  std::unordered_map<uint64_t, int> midpoints;
  auto midpoint = [&](int a, int b) -> int {
    const uint64_t key = EdgeKey(a, b);
    auto it = midpoints.find(key);
    if (it != midpoints.end()) return it->second;
    const int id = static_cast<int>(mesh.positions.size());
    mesh.positions.push_back((mesh.positions[a] + mesh.positions[b]) * 0.5f);
    midpoints.emplace(key, id);
    return id;
  };
  std::vector<int> newFaces;
  std::vector<Face> appended;
  for (int f : selected) {
    const Face original = mesh.faces[f];
    const int n = static_cast<int>(original.v.size());
    if (n < 3) continue;
    const int center = static_cast<int>(mesh.positions.size());
    mesh.positions.push_back(FaceCentroid(mesh, f));
    std::vector<Face> quads;
    quads.reserve(n);
    for (int i = 0; i < n; ++i) {
      const int a = original.v[i];
      const int b = original.v[(i + 1) % n];
      const int prev = original.v[(i + n - 1) % n];
      const int mNext = midpoint(a, b);
      const int mPrev = midpoint(prev, a);
      quads.push_back({{a, mNext, center, mPrev}});
    }
    mesh.faces[f] = quads[0];
    newFaces.push_back(f);
    for (int k = 1; k < n; ++k) {
      const int index = static_cast<int>(mesh.faces.size());
      mesh.faces.push_back(quads[k]);
      newFaces.push_back(index);
    }
  }
  (void)t;
  sel.Resize(mesh);
  for (int f : newFaces) {
    if (f >= 0 && f < static_cast<int>(sel.faces.size())) sel.faces[f] = 1;
  }
  return !newFaces.empty();
}

bool DuplicateSelectedFaces(Mesh& mesh, Selection& sel) {
  if (sel.faces.size() != mesh.faces.size()) sel.Resize(mesh);
  std::vector<int> selected;
  for (int f = 0; f < static_cast<int>(mesh.faces.size()); ++f) {
    if (sel.faces[f]) selected.push_back(f);
  }
  if (selected.empty()) return false;
  std::unordered_map<int, int> vmap;
  auto copyVert = [&](int v) -> int {
    auto it = vmap.find(v);
    if (it != vmap.end()) return it->second;
    const int id = static_cast<int>(mesh.positions.size());
    mesh.positions.push_back(mesh.positions[v]);
    vmap.emplace(v, id);
    return id;
  };
  std::vector<int> newFaces;
  for (int f : selected) {
    Face nf;
    for (int v : mesh.faces[f].v) nf.v.push_back(copyVert(v));
    newFaces.push_back(static_cast<int>(mesh.faces.size()));
    mesh.faces.push_back(nf);
  }
  sel.Resize(mesh);
  for (int f : newFaces) sel.faces[f] = 1;
  return true;
}

bool DissolveSelectedFaces(Mesh& mesh, Selection& sel) {
  if (sel.faces.size() != mesh.faces.size()) sel.Resize(mesh);
  std::vector<int> selected;
  for (int f = 0; f < static_cast<int>(mesh.faces.size()); ++f) {
    if (sel.faces[f]) selected.push_back(f);
  }
  if (selected.size() < 2) return false;
  std::unordered_map<uint64_t, int> count;
  for (int f : selected) {
    const auto& verts = mesh.faces[f].v;
    const int n = static_cast<int>(verts.size());
    for (int i = 0; i < n; ++i) count[EdgeKey(verts[i], verts[(i + 1) % n])]++;
  }
  std::unordered_map<int, int> next;
  for (int f : selected) {
    const auto& verts = mesh.faces[f].v;
    const int n = static_cast<int>(verts.size());
    for (int i = 0; i < n; ++i) {
      const int a = verts[i];
      const int b = verts[(i + 1) % n];
      if (count[EdgeKey(a, b)] == 1) next[a] = b;
    }
  }
  std::vector<Face> loops;
  std::unordered_set<int> visited;
  for (const auto& [start, _] : next) {
    if (visited.count(start)) continue;
    Face loop;
    int cur = start;
    int guard = 0;
    while (guard++ < 100000) {
      if (visited.count(cur)) break;
      visited.insert(cur);
      loop.v.push_back(cur);
      auto it = next.find(cur);
      if (it == next.end()) break;
      cur = it->second;
      if (cur == start) break;
    }
    if (loop.v.size() >= 3) loops.push_back(loop);
  }
  if (loops.empty()) return false;
  std::unordered_set<int> removed(selected.begin(), selected.end());
  std::vector<Face> kept;
  kept.reserve(mesh.faces.size());
  for (int f = 0; f < static_cast<int>(mesh.faces.size()); ++f) {
    if (!removed.count(f)) kept.push_back(mesh.faces[f]);
  }
  const int firstNew = static_cast<int>(kept.size());
  for (Face& loop : loops) kept.push_back(loop);
  mesh.faces.swap(kept);
  CompactMesh(mesh);
  sel.Resize(mesh);
  for (int f = firstNew; f < firstNew + static_cast<int>(loops.size()); ++f) {
    if (f < static_cast<int>(sel.faces.size())) sel.faces[f] = 1;
  }
  return true;
}

bool LoopCutAtEdge(Mesh& mesh, Selection& sel, uint64_t edgeKey, float t) {
  Topology topo = BuildTopology(mesh);
  const int startEdge = topo.FindEdge(static_cast<int>(edgeKey >> 32), static_cast<int>(edgeKey & 0xffffffffu));
  if (startEdge < 0) return false;
  t = Clamp(t, 0.05f, 0.95f);
  std::unordered_set<int> ringEdges;
  std::unordered_set<int> ringFaces;
  std::queue<int> queue;
  ringEdges.insert(startEdge);
  queue.push(startEdge);
  while (!queue.empty()) {
    const int e = queue.front();
    queue.pop();
    for (int f : topo.edgeFaces[e]) {
      if (mesh.faces[f].v.size() != 4) continue;
      const auto& fe = topo.faceEdges[f];
      int corner = -1;
      for (int i = 0; i < 4; ++i) {
        if (fe[i] == e) {
          corner = i;
          break;
        }
      }
      if (corner < 0) continue;
      ringFaces.insert(f);
      const int opp = fe[(corner + 2) % 4];
      if (ringEdges.insert(opp).second) queue.push(opp);
    }
  }
  if (ringFaces.empty()) return false;

  std::unordered_map<int, int> split;
  for (int e : ringEdges) {
    const int a = topo.edges[e].a;
    const int b = topo.edges[e].b;
    const int id = static_cast<int>(mesh.positions.size());
    mesh.positions.push_back(Lerp(mesh.positions[a], mesh.positions[b], t));
    split[e] = id;
  }

  std::unordered_set<uint64_t> newEdges;
  for (int f : ringFaces) {
    const Face original = mesh.faces[f];
    const auto& fe = topo.faceEdges[f];
    int i = -1;
    for (int k = 0; k < 4; ++k) {
      if (ringEdges.count(fe[k])) {
        i = k;
        break;
      }
    }
    if (i < 0) continue;
    const int j = (i + 2) % 4;
    const int mI = split[fe[i]];
    const int mJ = split[fe[j]];
    Face a;
    a.v = {original.v[i], mI, mJ, original.v[(j + 1) % 4]};
    Face b;
    b.v = {mI, original.v[(i + 1) % 4], original.v[j], mJ};
    mesh.faces[f] = a;
    mesh.faces.push_back(b);
    newEdges.insert(EdgeKey(mI, mJ));
  }
  sel.Resize(mesh);
  sel.edges = std::move(newEdges);
  return true;
}

bool MergeSelected(Mesh& mesh, Selection& sel, SelectionMode mode, int* outVertex) {
  std::unordered_set<int> verts;
  if (mode == SelectionMode::Vertex) {
    for (int v = 0; v < static_cast<int>(sel.verts.size()) && v < mesh.VertexCount(); ++v) {
      if (sel.verts[v]) verts.insert(v);
    }
  } else if (mode == SelectionMode::Edge) {
    Topology topo = BuildTopology(mesh);
    for (int e = 0; e < static_cast<int>(topo.edges.size()); ++e) {
      if (sel.edges.count(EdgeKey(topo.edges[e].a, topo.edges[e].b))) {
        verts.insert(topo.edges[e].a);
        verts.insert(topo.edges[e].b);
      }
    }
  } else if (mode == SelectionMode::Face) {
    for (int f = 0; f < static_cast<int>(mesh.faces.size()) && f < static_cast<int>(sel.faces.size()); ++f) {
      if (!sel.faces[f]) continue;
      for (int v : mesh.faces[f].v) verts.insert(v);
    }
  }
  if (verts.size() < 2) return false;
  Vec3 center{0.0f, 0.0f, 0.0f};
  for (int v : verts) center += mesh.positions[v];
  center = center / static_cast<float>(verts.size());
  const int target = *verts.begin();
  mesh.positions[target] = center;
  for (int v : verts) {
    if (v != target) mesh.positions[v] = center;
  }
  for (Face& face : mesh.faces) {
    for (int& v : face.v) {
      if (verts.count(v)) v = target;
    }
  }
  CompactMesh(mesh);
  sel.Resize(mesh);
  int found = -1;
  for (int v = 0; v < mesh.VertexCount(); ++v) {
    if (LengthSq(mesh.positions[v] - center) < 1.0e-8f) {
      found = v;
      break;
    }
  }
  if (found >= 0) sel.verts[found] = 1;
  if (outVertex) *outVertex = found;
  return true;
}

bool DeleteSelected(Mesh& mesh, Selection& sel, SelectionMode mode) {
  if (mode == SelectionMode::Object) return false;
  if (sel.faces.size() != mesh.faces.size() || sel.verts.size() != mesh.positions.size()) sel.Resize(mesh);
  if (sel.Empty()) return false;
  std::vector<uint8_t> removeFace(mesh.faces.size(), 0);
  if (mode == SelectionMode::Vertex) {
    for (int f = 0; f < static_cast<int>(mesh.faces.size()); ++f) {
      for (int v : mesh.faces[f].v) {
        if (v < static_cast<int>(sel.verts.size()) && sel.verts[v]) {
          removeFace[f] = 1;
          break;
        }
      }
    }
  } else if (mode == SelectionMode::Edge) {
    Topology topo = BuildTopology(mesh);
    for (int f = 0; f < static_cast<int>(mesh.faces.size()); ++f) {
      for (int e : topo.faceEdges[f]) {
        if (sel.edges.count(EdgeKey(topo.edges[e].a, topo.edges[e].b))) {
          removeFace[f] = 1;
          break;
        }
      }
    }
  } else if (mode == SelectionMode::Face) {
    for (int f = 0; f < static_cast<int>(mesh.faces.size()); ++f) removeFace[f] = sel.faces[f] ? 1 : 0;
  }
  std::vector<Face> kept;
  for (int f = 0; f < static_cast<int>(mesh.faces.size()); ++f) {
    if (!removeFace[f]) kept.push_back(mesh.faces[f]);
  }
  if (kept.size() == mesh.faces.size()) return false;
  mesh.faces.swap(kept);
  CompactMesh(mesh);
  sel.Resize(mesh);
  return true;
}

bool FillSelectedFace(Mesh& mesh, Selection& sel, SelectionMode mode, int* outFace) {
  if (mode != SelectionMode::Vertex && mode != SelectionMode::Edge) return false;
  const Topology topo = BuildTopology(mesh);
  std::vector<std::pair<int, int>> edges;
  if (mode == SelectionMode::Edge) {
    for (const Edge& e : topo.edges) {
      if (sel.edges.count(EdgeKey(e.a, e.b))) edges.push_back({e.a, e.b});
    }
  } else {
    if (sel.verts.size() != mesh.positions.size()) return false;
    for (int ei = 0; ei < static_cast<int>(topo.edges.size()); ++ei) {
      const Edge& e = topo.edges[ei];
      if (e.a >= static_cast<int>(sel.verts.size()) || e.b >= static_cast<int>(sel.verts.size())) continue;
      if (!sel.verts[e.a] || !sel.verts[e.b]) continue;
      bool enclosed = !topo.edgeFaces[ei].empty();
      if (enclosed) {
        for (int f : topo.edgeFaces[ei]) {
          if (f >= static_cast<int>(sel.faces.size()) || !sel.faces[f]) {
            enclosed = false;
            break;
          }
        }
      }
      if (enclosed) continue;
      edges.push_back({e.a, e.b});
    }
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
  std::vector<int> loop;
  std::unordered_set<int> used;
  int start = edges.front().first;
  int prev = -1;
  int cur = start;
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
  if (loop.size() < 3 || loop.size() != edges.size()) return false;
  std::vector<int> sorted = loop;
  std::sort(sorted.begin(), sorted.end());
  for (const Face& existing : mesh.faces) {
    if (existing.v.size() != sorted.size()) continue;
    std::vector<int> other = existing.v;
    std::sort(other.begin(), other.end());
    if (other == sorted) return false;
  }
  const int edgeIndex = topo.FindEdge(loop[0], loop[1]);
  if (edgeIndex >= 0 && !topo.edgeFaces[edgeIndex].empty()) {
    const int faceIndex = topo.edgeFaces[edgeIndex][0];
    const auto& fv = mesh.faces[faceIndex].v;
    bool sameDirection = false;
    for (size_t i = 0; i < fv.size(); ++i) {
      if (fv[i] == loop[0] && fv[(i + 1) % fv.size()] == loop[1]) {
        sameDirection = true;
        break;
      }
    }
    if (sameDirection) std::reverse(loop.begin(), loop.end());
  }
  Face made;
  made.v = std::move(loop);
  mesh.faces.push_back(std::move(made));
  const int newIndex = mesh.FaceCount() - 1;
  sel.Resize(mesh);
  if (newIndex >= 0 && newIndex < static_cast<int>(sel.faces.size())) sel.faces[newIndex] = 1;
  if (outFace) *outFace = newIndex;
  return true;
}

bool InflateSelection(Mesh& mesh, Selection& sel, SelectionMode mode, float distance) {
  if (mode == SelectionMode::Object || std::fabs(distance) < 1.0e-6f) return false;
  std::vector<uint8_t> selected(mesh.positions.size(), 0);
  if (mode == SelectionMode::Vertex) {
    for (int v = 0; v < static_cast<int>(mesh.positions.size()) && v < static_cast<int>(sel.verts.size()); ++v) {
      if (sel.verts[v]) selected[v] = 1;
    }
  } else if (mode == SelectionMode::Edge) {
    const Topology topo = BuildTopology(mesh);
    for (const Edge& e : topo.edges) {
      if (sel.edges.count(EdgeKey(e.a, e.b))) {
        selected[e.a] = 1;
        selected[e.b] = 1;
      }
    }
  } else if (mode == SelectionMode::Face) {
    for (int f = 0; f < mesh.FaceCount() && f < static_cast<int>(sel.faces.size()); ++f) {
      if (!sel.faces[f]) continue;
      for (int v : mesh.faces[f].v) {
        if (v >= 0 && v < static_cast<int>(selected.size())) selected[v] = 1;
      }
    }
  }
  std::vector<Vec3> normals(mesh.positions.size(), Vec3{0.0f, 0.0f, 0.0f});
  for (int f = 0; f < mesh.FaceCount(); ++f) {
    const Vec3 fn = FaceNormal(mesh, f) * FaceArea(mesh, f);
    for (int v : mesh.faces[f].v) {
      if (v >= 0 && v < static_cast<int>(normals.size())) normals[v] += fn;
    }
  }
  bool moved = false;
  for (size_t i = 0; i < mesh.positions.size(); ++i) {
    if (!selected[i]) continue;
    const float len = Length(normals[i]);
    if (len < 1.0e-12f) continue;
    mesh.positions[i] += normals[i] * (distance / len);
    moved = true;
  }
  return moved;
}

bool TriangulateSelectedFaces(Mesh& mesh, Selection& sel) {
  if (sel.faces.size() != mesh.faces.size()) sel.Resize(mesh);
  if (mesh.faces.empty()) return false;
  std::vector<Face> nextFaces;
  std::vector<uint8_t> nextSel;
  nextFaces.reserve(mesh.faces.size() + 16);
  bool any = false;
  for (int f = 0; f < mesh.FaceCount(); ++f) {
    if (sel.faces[f] && mesh.faces[f].v.size() > 3) {
      const auto tris = TriangulateFace(mesh, f);
      if (tris.size() >= 2) {
        for (const auto& tri : tris) {
          nextFaces.push_back({{tri[0], tri[1], tri[2]}});
          nextSel.push_back(1);
        }
        any = true;
        continue;
      }
    }
    nextFaces.push_back(mesh.faces[f]);
    nextSel.push_back(sel.faces[f] ? 1 : 0);
  }
  if (!any) return false;
  mesh.faces.swap(nextFaces);
  sel.Resize(mesh);
  for (size_t i = 0; i < nextSel.size() && i < sel.faces.size(); ++i) sel.faces[i] = nextSel[i];
  return true;
}

bool PokeSelectedFaces(Mesh& mesh, Selection& sel) {
  if (sel.faces.size() != mesh.faces.size()) sel.Resize(mesh);
  if (mesh.faces.empty()) return false;
  std::vector<Face> nextFaces;
  std::vector<uint8_t> nextSel;
  nextFaces.reserve(mesh.faces.size() + 16);
  bool any = false;
  for (int f = 0; f < mesh.FaceCount(); ++f) {
    const Face& face = mesh.faces[f];
    if (sel.faces[f] && face.v.size() >= 3) {
      const Vec3 center = FaceCentroid(mesh, f);
      const int c = mesh.VertexCount();
      mesh.positions.push_back(center);
      const int n = static_cast<int>(face.v.size());
      for (int i = 0; i < n; ++i) {
        nextFaces.push_back({{face.v[i], face.v[(i + 1) % n], c}});
        nextSel.push_back(1);
      }
      any = true;
      continue;
    }
    nextFaces.push_back(face);
    nextSel.push_back(sel.faces[f] ? 1 : 0);
  }
  if (!any) return false;
  mesh.faces.swap(nextFaces);
  sel.Resize(mesh);
  for (size_t i = 0; i < nextSel.size() && i < sel.faces.size(); ++i) sel.faces[i] = nextSel[i];
  return true;
}

int FillAllHoles(Mesh& mesh) {
  if (mesh.faces.empty()) return 0;
  const Topology topo = BuildTopology(mesh);
  std::unordered_map<int, int> next;
  for (int ei = 0; ei < static_cast<int>(topo.edges.size()); ++ei) {
    if (topo.edgeFaces[ei].size() != 1) continue;
    const int f = topo.edgeFaces[ei][0];
    const Face& face = mesh.faces[f];
    const int a = topo.edges[ei].a;
    const int b = topo.edges[ei].b;
    bool forward = false;
    for (size_t i = 0; i < face.v.size(); ++i) {
      if (face.v[i] == a && face.v[(i + 1) % face.v.size()] == b) {
        forward = true;
        break;
      }
    }
    const int from = forward ? b : a;
    const int to = forward ? a : b;
    const auto it = next.find(from);
    if (it == next.end()) next.emplace(from, to);
    else it->second = -1;
  }
  if (next.empty()) return 0;
  int added = 0;
  int guard = 0;
  while (!next.empty() && guard < 4096) {
    guard++;
    const int start = next.begin()->first;
    std::vector<int> loop;
    int cur = start;
    bool valid = true;
    while (true) {
      if (static_cast<int>(loop.size()) > static_cast<int>(mesh.positions.size()) + 1) {
        valid = false;
        break;
      }
      loop.push_back(cur);
      const auto it = next.find(cur);
      if (it == next.end() || it->second < 0) {
        valid = false;
        break;
      }
      cur = it->second;
      if (cur == start) break;
    }
    if (cur != start) valid = false;
    if (!valid || loop.size() < 3) {
      for (int v : loop) next.erase(v);
      if (next.count(start)) next.erase(start);
      continue;
    }
    for (int v : loop) next.erase(v);
    std::vector<int> sorted = loop;
    std::sort(sorted.begin(), sorted.end());
    bool duplicate = false;
    for (const Face& existing : mesh.faces) {
      if (existing.v.size() != sorted.size()) continue;
      std::vector<int> other = existing.v;
      std::sort(other.begin(), other.end());
      if (other == sorted) {
        duplicate = true;
        break;
      }
    }
    if (duplicate) continue;
    Face made;
    made.v = std::move(loop);
    mesh.faces.push_back(std::move(made));
    added++;
  }
  return added;
}

bool SymmetrizeMesh(Mesh& mesh, int axis) {
  axis = ((axis % 3) + 3) % 3;
  if (mesh.Empty()) return false;
  const Vec3 normal = axis == 0 ? Vec3{1.0f, 0.0f, 0.0f} : (axis == 1 ? Vec3{0.0f, 1.0f, 0.0f} : Vec3{0.0f, 0.0f, 1.0f});
  const float eps = 1.0e-4f;
  auto coord = [axis](const Vec3& p) { return axis == 0 ? p.x : (axis == 1 ? p.y : p.z); };
  Selection temp;
  temp.Resize(mesh);
  BisectMesh(mesh, temp, {0.0f, 0.0f, 0.0f}, normal);
  std::vector<Face> kept;
  kept.reserve(mesh.faces.size());
  for (const Face& f : mesh.faces) {
    Vec3 c{0.0f, 0.0f, 0.0f};
    for (int v : f.v) c += mesh.positions[v];
    c = c / static_cast<float>(f.v.size());
    if (coord(c) >= -eps) kept.push_back(f);
  }
  mesh.faces.swap(kept);
  CompactMesh(mesh);
  if (mesh.Empty()) return false;
  for (Vec3& p : mesh.positions) {
    if (std::fabs(coord(p)) <= eps) {
      if (axis == 0) p.x = 0.0f;
      else if (axis == 1) p.y = 0.0f;
      else p.z = 0.0f;
    }
  }
  std::vector<int> mirrorMap(mesh.positions.size(), -1);
  const int baseVerts = mesh.VertexCount();
  for (int i = 0; i < baseVerts; ++i) {
    const float c = coord(mesh.positions[i]);
    if (std::fabs(c) <= eps) {
      mirrorMap[i] = i;
      continue;
    }
    if (c < 0.0f) {
      mirrorMap[i] = -1;
      continue;
    }
    Vec3 p = mesh.positions[i];
    if (axis == 0) p.x = -p.x;
    else if (axis == 1) p.y = -p.y;
    else p.z = -p.z;
    mirrorMap[i] = static_cast<int>(mesh.positions.size());
    mesh.positions.push_back(p);
  }
  const int keptFaces = mesh.FaceCount();
  for (int f = 0; f < keptFaces; ++f) {
    const Face& original = mesh.faces[f];
    Face mirrored;
    bool ok = true;
    for (auto it = original.v.rbegin(); it != original.v.rend(); ++it) {
      const int src = *it;
      const int mapped = src >= 0 && src < static_cast<int>(mirrorMap.size()) ? mirrorMap[src] : -1;
      if (mapped < 0) {
        ok = false;
        break;
      }
      mirrored.v.push_back(mapped);
    }
    if (!ok || mirrored.v.size() < 3) continue;
    bool anyMoved = false;
    for (size_t i = 0; i < original.v.size(); ++i) {
      if (original.v[i] != mirrored.v[mirrored.v.size() - 1 - i]) {
        anyMoved = true;
        break;
      }
    }
    if (anyMoved) mesh.faces.push_back(std::move(mirrored));
  }
  CompactMesh(mesh);
  return !mesh.Empty();
}

}  // namespace caligo
