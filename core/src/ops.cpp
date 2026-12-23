#include "caligo/ops.hpp"

#include <algorithm>
#include <cmath>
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

bool BevelAllEdges(Mesh& mesh, Selection& sel, float width) {
  if (width <= 1.0e-5f || mesh.faces.empty()) return false;
  Topology t = BuildTopology(mesh);
  const int nf = static_cast<int>(mesh.faces.size());
  Mesh out;
  std::vector<std::vector<int>> cornerVert(nf);
  for (int f = 0; f < nf; ++f) {
    const auto& verts = mesh.faces[f].v;
    const int n = static_cast<int>(verts.size());
    cornerVert[f].resize(n);
    for (int i = 0; i < n; ++i) {
      const int v = verts[i];
      const int prev = verts[(i + n - 1) % n];
      const int next = verts[(i + 1) % n];
      const Vec3 dp = mesh.positions[prev] - mesh.positions[v];
      const Vec3 dn = mesh.positions[next] - mesh.positions[v];
      const float lp = Length(dp);
      const float ln = Length(dn);
      Vec3 p = mesh.positions[v];
      if (lp > 1.0e-8f) p += dp * (std::min(width, 0.45f * lp) / lp);
      if (ln > 1.0e-8f) p += dn * (std::min(width, 0.45f * ln) / ln);
      cornerVert[f][i] = static_cast<int>(out.positions.size());
      out.positions.push_back(p);
    }
  }
  for (int f = 0; f < nf; ++f) {
    Face face;
    for (int cv : cornerVert[f]) face.v.push_back(cv);
    out.faces.push_back(face);
  }
  for (int e = 0; e < static_cast<int>(t.edges.size()); ++e) {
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
    out.faces.push_back({{aF, bF, bG, aG}});
  }
  // Corner polygons at each vertex.
  for (int v = 0; v < static_cast<int>(mesh.positions.size()); ++v) {
    const auto& incident = t.vertexFaces[v];
    if (incident.size() < 3) continue;
    Vec3 vertexNormal{0.0f, 0.0f, 0.0f};
    std::vector<int> pts;
    for (int f : incident) {
      vertexNormal += FaceNormal(mesh, f);
      const auto& fv = mesh.faces[f].v;
      for (int i = 0; i < static_cast<int>(fv.size()); ++i) {
        if (fv[i] == v) {
          pts.push_back(cornerVert[f][i]);
          break;
        }
      }
    }
    if (pts.size() < 3) continue;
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
    out.faces.push_back(hole);
  }
  mesh = std::move(out);
  sel.Resize(mesh);
  return true;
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

}  // namespace caligo
