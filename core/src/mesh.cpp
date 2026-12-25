#include "caligo/mesh.hpp"

#include "caligo/uv.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <tuple>
#include <unordered_set>

namespace caligo {

namespace {

float SignedArea2D(const std::vector<Vec2>& pts) {
  float area = 0.0f;
  const int n = static_cast<int>(pts.size());
  for (int i = 0; i < n; ++i) {
    const Vec2& a = pts[i];
    const Vec2& b = pts[(i + 1) % n];
    area += a.x * b.y - b.x * a.y;
  }
  return area * 0.5f;
}

float Cross2D(const Vec2& a, const Vec2& b, const Vec2& c) {
  return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
}

bool PointInTriangleStrict(const Vec2& p, const Vec2& a, const Vec2& b, const Vec2& c) {
  const float d1 = Cross2D(a, b, p);
  const float d2 = Cross2D(b, c, p);
  const float d3 = Cross2D(c, a, p);
  constexpr float eps = 1.0e-7f;
  const bool allPos = d1 > eps && d2 > eps && d3 > eps;
  const bool allNeg = d1 < -eps && d2 < -eps && d3 < -eps;
  return allPos || allNeg;
}

}  // namespace

int Topology::FindEdge(int a, int b) const {
  const auto it = edgeMap.find(EdgeKey(a, b));
  return it == edgeMap.end() ? -1 : it->second;
}

Topology BuildTopology(const Mesh& mesh) {
  Topology t;
  const int nv = static_cast<int>(mesh.positions.size());
  const int nf = static_cast<int>(mesh.faces.size());
  t.vertexEdges.resize(nv);
  t.vertexFaces.resize(nv);
  t.faceEdges.resize(nf);
  t.edges.reserve(nv * 2);
  t.edgeFaces.reserve(nv * 2);
  for (int f = 0; f < nf; ++f) {
    const auto& verts = mesh.faces[f].v;
    const int n = static_cast<int>(verts.size());
    t.faceEdges[f].resize(n);
    for (int i = 0; i < n; ++i) {
      const int a = verts[i];
      const int b = verts[(i + 1) % n];
      if (a < 0 || b < 0 || a >= nv || b >= nv || a == b) continue;
      const uint64_t key = EdgeKey(a, b);
      auto it = t.edgeMap.find(key);
      int e = -1;
      if (it == t.edgeMap.end()) {
        e = static_cast<int>(t.edges.size());
        t.edgeMap.emplace(key, e);
        t.edges.push_back({a < b ? a : b, a < b ? b : a});
        t.edgeFaces.emplace_back();
        t.vertexEdges[t.edges.back().a].push_back(e);
        t.vertexEdges[t.edges.back().b].push_back(e);
      } else {
        e = it->second;
      }
      t.faceEdges[f][i] = e;
      t.edgeFaces[e].push_back(f);
    }
    for (int v : verts) {
      if (v >= 0 && v < nv) t.vertexFaces[v].push_back(f);
    }
  }
  return t;
}

Vec3 FaceNormal(const Mesh& mesh, int faceIndex) {
  const auto& verts = mesh.faces[faceIndex].v;
  const int n = static_cast<int>(verts.size());
  Vec3 normal{0.0f, 0.0f, 0.0f};
  for (int i = 0; i < n; ++i) {
    const Vec3& a = mesh.positions[verts[i]];
    const Vec3& b = mesh.positions[verts[(i + 1) % n]];
    normal.x += (a.y - b.y) * (a.z + b.z);
    normal.y += (a.z - b.z) * (a.x + b.x);
    normal.z += (a.x - b.x) * (a.y + b.y);
  }
  const float len = Length(normal);
  return len > 1.0e-12f ? normal / len : Vec3{0.0f, 1.0f, 0.0f};
}

Vec3 FaceCentroid(const Mesh& mesh, int faceIndex) {
  const auto& verts = mesh.faces[faceIndex].v;
  Vec3 sum{0.0f, 0.0f, 0.0f};
  if (verts.empty()) return sum;
  for (int v : verts) sum += mesh.positions[v];
  return sum / static_cast<float>(verts.size());
}

float FaceArea(const Mesh& mesh, int faceIndex) {
  const auto& verts = mesh.faces[faceIndex].v;
  const int n = static_cast<int>(verts.size());
  Vec3 acc{0.0f, 0.0f, 0.0f};
  for (int i = 0; i < n; ++i) {
    const Vec3& a = mesh.positions[verts[i]];
    const Vec3& b = mesh.positions[verts[(i + 1) % n]];
    acc += Cross(a, b);
  }
  return Length(acc) * 0.5f;
}

std::vector<std::array<int, 3>> TriangulateFace(const Mesh& mesh, int faceIndex) {
  std::vector<std::array<int, 3>> result;
  const auto& verts = mesh.faces[faceIndex].v;
  const int n = static_cast<int>(verts.size());
  if (n < 3) return result;
  if (n == 3) {
    result.push_back({verts[0], verts[1], verts[2]});
    return result;
  }
  const Vec3 normal = FaceNormal(mesh, faceIndex);
  const float ax = std::fabs(normal.x);
  const float ay = std::fabs(normal.y);
  const float az = std::fabs(normal.z);
  int axis = 0;
  if (ay >= ax && ay >= az) axis = 1;
  else if (az >= ax && az >= ay) axis = 2;
  auto project = [&](int vi) -> Vec2 {
    const Vec3& p = mesh.positions[vi];
    if (axis == 0) return {p.y, p.z};
    if (axis == 1) return {p.x, p.z};
    return {p.x, p.y};
  };
  std::vector<Vec2> pts(n);
  for (int i = 0; i < n; ++i) pts[i] = project(verts[i]);
  const float area = SignedArea2D(pts);
  const float orient = area >= 0.0f ? 1.0f : -1.0f;
  std::vector<int> idx(n);
  for (int i = 0; i < n; ++i) idx[i] = i;
  int guard = 0;
  while (idx.size() > 3 && guard < 4096) {
    ++guard;
    bool clipped = false;
    const int m = static_cast<int>(idx.size());
    for (int i = 0; i < m; ++i) {
      const int ip = idx[(i + m - 1) % m];
      const int ic = idx[i];
      const int in = idx[(i + 1) % m];
      const Vec2& a = pts[ip];
      const Vec2& b = pts[ic];
      const Vec2& c = pts[in];
      if (orient * Cross2D(a, b, c) <= 1.0e-9f) continue;
      bool contains = false;
      for (int j = 0; j < m; ++j) {
        const int ij = idx[j];
        if (ij == ip || ij == ic || ij == in) continue;
        if (PointInTriangleStrict(pts[ij], a, b, c)) {
          contains = true;
          break;
        }
      }
      if (contains) continue;
      result.push_back({verts[ip], verts[ic], verts[in]});
      idx.erase(idx.begin() + i);
      clipped = true;
      break;
    }
    if (!clipped) break;
  }
  if (idx.size() == 3) {
    result.push_back({verts[idx[0]], verts[idx[1]], verts[idx[2]]});
  } else if (idx.size() > 3) {
    for (size_t i = 1; i + 1 < idx.size(); ++i) {
      result.push_back({verts[idx[0]], verts[idx[i]], verts[idx[i + 1]]});
    }
  }
  return result;
}

size_t CornerOffset(const Mesh& mesh, int face) {
  size_t total = 0;
  const int limit = std::min(face, mesh.FaceCount());
  for (int f = 0; f < limit; ++f) total += mesh.faces[f].v.size();
  return total;
}

bool CornerUVAt(const Mesh& mesh, int face, int corner, Vec2* out) {
  if (face < 0 || face >= mesh.FaceCount()) return false;
  if (corner < 0 || corner >= static_cast<int>(mesh.faces[face].v.size())) return false;
  if (mesh.cornerUV.size() != mesh.CornerCount()) return false;
  if (out) *out = mesh.cornerUV[CornerOffset(mesh, face) + static_cast<size_t>(corner)];
  return true;
}

bool CornerColorAt(const Mesh& mesh, int face, int corner, Vec4* out) {
  if (face < 0 || face >= mesh.FaceCount()) return false;
  if (corner < 0 || corner >= static_cast<int>(mesh.faces[face].v.size())) return false;
  if (mesh.cornerColor.size() != mesh.CornerCount()) return false;
  if (out) *out = mesh.cornerColor[CornerOffset(mesh, face) + static_cast<size_t>(corner)];
  return true;
}

void FillCornerUV(Mesh& mesh, const Vec2& value) {
  mesh.cornerUV.assign(mesh.CornerCount(), value);
  SyncUVLayers(mesh);
}

void FillCornerColor(Mesh& mesh, const Vec4& value) {
  mesh.cornerColor.assign(mesh.CornerCount(), value);
}

void GenerateBoxUVs(Mesh& mesh, float scale) {
  const float inv = scale > 1.0e-6f ? 1.0f / scale : 1.0f;
  mesh.cornerUV.clear();
  mesh.cornerUV.reserve(mesh.CornerCount());
  for (int f = 0; f < mesh.FaceCount(); ++f) {
    const Vec3 n = FaceNormal(mesh, f);
    const float ax = std::fabs(n.x);
    const float ay = std::fabs(n.y);
    const float az = std::fabs(n.z);
    for (int v : mesh.faces[f].v) {
      if (v < 0 || v >= mesh.VertexCount()) {
        mesh.cornerUV.push_back({0.0f, 0.0f});
        continue;
      }
      const Vec3& p = mesh.positions[v];
      Vec2 uv;
      if (ax >= ay && ax >= az) uv = {p.z * inv, p.y * inv};
      else if (ay >= ax && ay >= az) uv = {p.x * inv, p.z * inv};
      else uv = {p.x * inv, p.y * inv};
      mesh.cornerUV.push_back(uv);
    }
  }
  SyncUVLayers(mesh);
}

uint16_t FaceMaterialAt(const Mesh& mesh, int face) {
  if (face < 0 || face >= mesh.FaceCount()) return 0;
  if (face < static_cast<int>(mesh.faceMaterial.size())) return mesh.faceMaterial[static_cast<size_t>(face)];
  return 0;
}

void SetFaceMaterial(Mesh& mesh, int face, uint16_t slot) {
  if (face < 0 || face >= mesh.FaceCount()) return;
  if (mesh.faceMaterial.size() != mesh.faces.size()) mesh.faceMaterial.resize(mesh.faces.size(), 0);
  mesh.faceMaterial[static_cast<size_t>(face)] = slot;
}

const EdgeAttribute* FindEdgeAttribute(const Mesh& mesh, uint64_t key) {
  const auto it = std::lower_bound(mesh.edgeAttributes.begin(), mesh.edgeAttributes.end(), key,
                                   [](const EdgeAttribute& attr, uint64_t k) { return attr.key < k; });
  if (it == mesh.edgeAttributes.end() || it->key != key) return nullptr;
  return &*it;
}

void SetEdgeAttribute(Mesh& mesh, uint64_t key, const EdgeAttribute& attribute) {
  auto it = std::lower_bound(mesh.edgeAttributes.begin(), mesh.edgeAttributes.end(), key,
                             [](const EdgeAttribute& attr, uint64_t k) { return attr.key < k; });
  const bool empty = attribute.flags == 0 && std::fabs(attribute.crease) < 1.0e-6f &&
                     std::fabs(attribute.bevelWeight) < 1.0e-6f;
  if (empty) {
    if (it != mesh.edgeAttributes.end() && it->key == key) mesh.edgeAttributes.erase(it);
    return;
  }
  EdgeAttribute value = attribute;
  value.key = key;
  if (it != mesh.edgeAttributes.end() && it->key == key) {
    *it = value;
  } else {
    mesh.edgeAttributes.insert(it, value);
  }
}

void RemoveEdgeAttribute(Mesh& mesh, uint64_t key) {
  auto it = std::lower_bound(mesh.edgeAttributes.begin(), mesh.edgeAttributes.end(), key,
                             [](const EdgeAttribute& attr, uint64_t k) { return attr.key < k; });
  if (it != mesh.edgeAttributes.end() && it->key == key) mesh.edgeAttributes.erase(it);
}

int AddVertexGroup(Mesh& mesh, const std::string& name) {
  const int existing = FindVertexGroup(mesh, name);
  if (existing >= 0) return existing;
  VertexGroup group;
  group.name = name;
  mesh.vertexGroups.push_back(std::move(group));
  return static_cast<int>(mesh.vertexGroups.size()) - 1;
}

int FindVertexGroup(const Mesh& mesh, const std::string& name) {
  for (int i = 0; i < static_cast<int>(mesh.vertexGroups.size()); ++i) {
    if (mesh.vertexGroups[i].name == name) return i;
  }
  return -1;
}

void RemoveVertexGroup(Mesh& mesh, int index) {
  if (index < 0 || index >= static_cast<int>(mesh.vertexGroups.size())) return;
  mesh.vertexGroups.erase(mesh.vertexGroups.begin() + index);
}

void SetVertexWeight(Mesh& mesh, int group, int vertex, float weight) {
  if (group < 0 || group >= static_cast<int>(mesh.vertexGroups.size())) return;
  if (vertex < 0 || vertex >= mesh.VertexCount()) return;
  VertexGroup& g = mesh.vertexGroups[group];
  if (g.weights.size() != mesh.positions.size()) g.weights.assign(mesh.positions.size(), 0.0f);
  g.weights[static_cast<size_t>(vertex)] = std::max(0.0f, weight);
}

float VertexWeight(const Mesh& mesh, int group, int vertex) {
  if (group < 0 || group >= static_cast<int>(mesh.vertexGroups.size())) return 0.0f;
  if (vertex < 0 || vertex >= mesh.VertexCount()) return 0.0f;
  const VertexGroup& g = mesh.vertexGroups[group];
  if (g.weights.size() != mesh.positions.size()) return 0.0f;
  return g.weights[static_cast<size_t>(vertex)];
}

void SyncMeshAttributes(Mesh& mesh) {
  const size_t corners = mesh.CornerCount();
  if (mesh.cornerUV.size() != corners) mesh.cornerUV.clear();
  if (mesh.activeUVLayer < 0 || mesh.activeUVLayer >= static_cast<int>(mesh.uvLayers.size())) {
    mesh.activeUVLayer = mesh.uvLayers.empty() ? 0 : static_cast<int>(mesh.uvLayers.size()) - 1;
  }
  for (UVLayer& layer : mesh.uvLayers) {
    if (layer.uv.size() != corners) layer.uv.clear();
  }
  SyncUVLayers(mesh);
  if (mesh.activeUVLayer >= 0 && mesh.activeUVLayer < static_cast<int>(mesh.uvLayers.size())) {
    const UVLayer& active = mesh.uvLayers[static_cast<size_t>(mesh.activeUVLayer)];
    if (active.uv.size() == corners && mesh.cornerUV.size() != corners) mesh.cornerUV = active.uv;
  }
  if (mesh.cornerColor.size() != corners) mesh.cornerColor.clear();
  if (mesh.cornerNormal.size() != corners) mesh.cornerNormal.clear();
  if (!mesh.faceMaterial.empty() && mesh.faceMaterial.size() != mesh.faces.size()) {
    mesh.faceMaterial.resize(mesh.faces.size(), 0);
  }
  for (VertexGroup& group : mesh.vertexGroups) {
    if (!group.weights.empty() && group.weights.size() != mesh.positions.size()) {
      group.weights.resize(mesh.positions.size(), 0.0f);
    }
  }
  if (!mesh.mask.empty() && mesh.mask.size() != mesh.positions.size()) {
    mesh.mask.resize(mesh.positions.size(), 0.0f);
  }
}

namespace {

void RemapEdgeAttributes(Mesh& mesh, const std::vector<int>& remap) {
  if (mesh.edgeAttributes.empty()) return;
  std::vector<EdgeAttribute> next;
  next.reserve(mesh.edgeAttributes.size());
  for (EdgeAttribute attr : mesh.edgeAttributes) {
    const int a = static_cast<int>(attr.key >> 32);
    const int b = static_cast<int>(attr.key & 0xffffffffull);
    if (a < 0 || b < 0 || a >= static_cast<int>(remap.size()) || b >= static_cast<int>(remap.size())) continue;
    const int na = remap[a];
    const int nb = remap[b];
    if (na < 0 || nb < 0 || na == nb) continue;
    attr.key = EdgeKey(na, nb);
    next.push_back(attr);
  }
  std::sort(next.begin(), next.end(), [](const EdgeAttribute& a, const EdgeAttribute& b) { return a.key < b.key; });
  std::vector<EdgeAttribute> merged;
  merged.reserve(next.size());
  for (const EdgeAttribute& attr : next) {
    if (!merged.empty() && merged.back().key == attr.key) {
      merged.back().flags |= attr.flags;
      merged.back().crease = std::max(merged.back().crease, attr.crease);
      merged.back().bevelWeight = std::max(merged.back().bevelWeight, attr.bevelWeight);
    } else {
      merged.push_back(attr);
    }
  }
  mesh.edgeAttributes.swap(merged);
}

void RemapMask(Mesh& mesh, const std::vector<int>& remap, size_t newVertexCount) {
  if (mesh.mask.empty()) return;
  std::vector<float> next(newVertexCount, 0.0f);
  const size_t limit = std::min(remap.size(), mesh.mask.size());
  for (size_t old = 0; old < limit; ++old) {
    const int target = remap[old];
    if (target >= 0 && target < static_cast<int>(newVertexCount)) {
      next[static_cast<size_t>(target)] = std::max(next[static_cast<size_t>(target)], mesh.mask[old]);
    }
  }
  mesh.mask.swap(next);
}

void RemapVertexGroups(Mesh& mesh, const std::vector<int>& remap, size_t newVertexCount) {
  for (VertexGroup& group : mesh.vertexGroups) {
    if (group.weights.empty()) continue;
    std::vector<float> next(newVertexCount, 0.0f);
    const size_t limit = std::min(remap.size(), group.weights.size());
    for (size_t old = 0; old < limit; ++old) {
      const int target = remap[old];
      if (target >= 0 && target < static_cast<int>(newVertexCount)) {
        next[static_cast<size_t>(target)] = std::max(next[static_cast<size_t>(target)], group.weights[old]);
      }
    }
    group.weights.swap(next);
  }
}

}  // namespace

void CompactMesh(Mesh& mesh) {
  const size_t oldCornerCount = mesh.CornerCount();
  SyncUVLayers(mesh);
  const bool uvValid = mesh.cornerUV.size() == oldCornerCount;
  const bool colorValid = mesh.cornerColor.size() == oldCornerCount;
  const bool normalValid = mesh.cornerNormal.size() == oldCornerCount;
  const bool materialValid = mesh.faceMaterial.size() == mesh.faces.size();
  std::vector<Face> kept;
  std::vector<size_t> keptCornerStart;
  std::vector<uint16_t> keptMaterials;
  kept.reserve(mesh.faces.size());
  size_t corner = 0;
  for (size_t fi = 0; fi < mesh.faces.size(); ++fi) {
    const Face& face = mesh.faces[fi];
    Face cleaned;
    cleaned.v.reserve(face.v.size());
    for (int v : face.v) {
      if (cleaned.v.empty() || cleaned.v.back() != v) cleaned.v.push_back(v);
    }
    while (cleaned.v.size() > 1 && cleaned.v.front() == cleaned.v.back()) cleaned.v.pop_back();
    corner += face.v.size();
    if (cleaned.v.size() < 3) continue;
    bool ok = true;
    std::unordered_set<int> seen;
    for (int v : cleaned.v) {
      if (v < 0 || v >= static_cast<int>(mesh.positions.size())) {
        ok = false;
        break;
      }
      if (!seen.insert(v).second) {
        ok = false;
        break;
      }
    }
    if (ok) {
      kept.push_back(std::move(cleaned));
      keptCornerStart.push_back(corner - face.v.size());
      if (materialValid) keptMaterials.push_back(mesh.faceMaterial[fi]);
    }
  }
  mesh.faces.swap(kept);
  if (materialValid) {
    mesh.faceMaterial.swap(keptMaterials);
  } else if (!mesh.faceMaterial.empty()) {
    mesh.faceMaterial.clear();
  }
  auto filterCorners = [&](auto& layer, bool valid) {
    if (!valid) {
      layer.clear();
      return;
    }
    using T = typename std::decay_t<decltype(layer)>::value_type;
    std::vector<T> next;
    next.reserve(oldCornerCount);
    for (size_t fi = 0; fi < mesh.faces.size(); ++fi) {
      const size_t count = mesh.faces[fi].v.size();
      const size_t source = keptCornerStart[fi];
      for (size_t k = 0; k < count; ++k) next.push_back(layer[source + k]);
    }
    layer.swap(next);
  };
  filterCorners(mesh.cornerUV, uvValid);
  for (UVLayer& layer : mesh.uvLayers) filterCorners(layer.uv, layer.uv.size() == oldCornerCount);
  mesh.cornerUV = uvValid ? mesh.cornerUV : std::vector<Vec2>{};
  for (UVLayer& layer : mesh.uvLayers) {
    if (layer.uv.size() != mesh.CornerCount()) layer.uv.clear();
  }
  filterCorners(mesh.cornerColor, colorValid);
  filterCorners(mesh.cornerNormal, normalValid);

  std::vector<int> remap(mesh.positions.size(), -1);
  std::vector<Vec3> newPositions;
  newPositions.reserve(mesh.positions.size());
  for (Face& face : mesh.faces) {
    for (int& v : face.v) {
      if (remap[v] < 0) {
        remap[v] = static_cast<int>(newPositions.size());
        newPositions.push_back(mesh.positions[v]);
      }
      v = remap[v];
    }
  }
  mesh.positions.swap(newPositions);
  RemapEdgeAttributes(mesh, remap);
  RemapVertexGroups(mesh, remap, mesh.positions.size());
  RemapMask(mesh, remap, mesh.positions.size());
  SyncMeshAttributes(mesh);
}

void WeldVertices(Mesh& mesh, float tolerance) {
  const float inv = 1.0f / (tolerance > 1.0e-7f ? tolerance : 1.0e-5f);
  std::map<std::tuple<int64_t, int64_t, int64_t>, int> cells;
  std::vector<int> remap(mesh.positions.size(), -1);
  std::vector<Vec3> newPositions;
  for (size_t i = 0; i < mesh.positions.size(); ++i) {
    const Vec3& p = mesh.positions[i];
    const auto key = std::make_tuple(static_cast<int64_t>(std::llround(p.x * inv)),
                                     static_cast<int64_t>(std::llround(p.y * inv)),
                                     static_cast<int64_t>(std::llround(p.z * inv)));
    auto it = cells.find(key);
    if (it == cells.end()) {
      const int id = static_cast<int>(newPositions.size());
      cells.emplace(key, id);
      newPositions.push_back(p);
      remap[i] = id;
    } else {
      remap[i] = it->second;
    }
  }
  for (Face& face : mesh.faces) {
    for (int& v : face.v) v = remap[v];
  }
  RemapEdgeAttributes(mesh, remap);
  RemapVertexGroups(mesh, remap, newPositions.size());
  RemapMask(mesh, remap, newPositions.size());
  mesh.positions.swap(newPositions);
  CompactMesh(mesh);
}

Aabb MeshBounds(const Mesh& mesh) {
  Aabb box;
  for (const Vec3& p : mesh.positions) {
    if (!box.valid) {
      box.min = p;
      box.max = p;
      box.valid = true;
    } else {
      box.min = MinVec(box.min, p);
      box.max = MaxVec(box.max, p);
    }
  }
  return box;
}

Mesh MakeBox(float width, float height, float depth) {
  Mesh m;
  const float x = width * 0.5f;
  const float z = depth * 0.5f;
  m.positions = {
      {-x, 0.0f, -z}, {x, 0.0f, -z}, {x, 0.0f, z}, {-x, 0.0f, z},
      {-x, height, -z}, {x, height, -z}, {x, height, z}, {-x, height, z},
  };
  m.faces = {
      {{3, 2, 6, 7}},  // +Z
      {{1, 0, 4, 5}},  // -Z
      {{2, 1, 5, 6}},  // +X
      {{0, 3, 7, 4}},  // -X
      {{7, 6, 5, 4}},  // +Y
      {{0, 1, 2, 3}},  // -Y
  };
  return m;
}

Mesh MakePlane(float width, float depth) {
  Mesh m;
  const float x = width * 0.5f;
  const float z = depth * 0.5f;
  m.positions = {{-x, 0.0f, z}, {x, 0.0f, z}, {x, 0.0f, -z}, {-x, 0.0f, -z}};
  m.faces = {{{0, 1, 2, 3}}};
  return m;
}

Mesh MakeCylinder(float radius, float height, int segments) {
  Mesh m;
  segments = ClampInt(segments, 3, 256);
  m.positions.reserve(static_cast<size_t>(segments) * 2);
  for (int i = 0; i < segments; ++i) {
    const float a = 2.0f * kPi * static_cast<float>(i) / static_cast<float>(segments);
    m.positions.push_back({radius * std::cos(a), 0.0f, radius * std::sin(a)});
  }
  for (int i = 0; i < segments; ++i) {
    const float a = 2.0f * kPi * static_cast<float>(i) / static_cast<float>(segments);
    m.positions.push_back({radius * std::cos(a), height, radius * std::sin(a)});
  }
  for (int i = 0; i < segments; ++i) {
    const int j = (i + 1) % segments;
    m.faces.push_back({{i, segments + i, segments + j, j}});
  }
  Face bottom;
  for (int i = 0; i < segments; ++i) bottom.v.push_back(i);
  m.faces.push_back(bottom);
  Face top;
  for (int i = segments - 1; i >= 0; --i) top.v.push_back(segments + i);
  m.faces.push_back(top);
  return m;
}

Mesh MakeSphere(float radius, int segments, int rings) {
  Mesh m;
  segments = ClampInt(segments, 3, 256);
  rings = ClampInt(rings, 2, 128);
  const int top = 0;
  m.positions.push_back({0.0f, radius * 2.0f, 0.0f});
  auto ringIndex = [segments](int ring, int j) { return 1 + (ring - 1) * segments + (j % segments); };
  for (int r = 1; r < rings; ++r) {
    const float theta = kPi * static_cast<float>(r) / static_cast<float>(rings);
    const float sr = std::sin(theta);
    const float cy = std::cos(theta);
    for (int j = 0; j < segments; ++j) {
      const float phi = 2.0f * kPi * static_cast<float>(j) / static_cast<float>(segments);
      m.positions.push_back({radius * sr * std::cos(phi), radius + radius * cy, radius * sr * std::sin(phi)});
    }
  }
  const int bottom = static_cast<int>(m.positions.size());
  m.positions.push_back({0.0f, 0.0f, 0.0f});
  for (int j = 0; j < segments; ++j) {
    m.faces.push_back({{top, ringIndex(1, j + 1), ringIndex(1, j)}});
  }
  for (int r = 1; r < rings - 1; ++r) {
    for (int j = 0; j < segments; ++j) {
      m.faces.push_back({{ringIndex(r, j), ringIndex(r, j + 1), ringIndex(r + 1, j + 1), ringIndex(r + 1, j)}});
    }
  }
  for (int j = 0; j < segments; ++j) {
    m.faces.push_back({{bottom, ringIndex(rings - 1, j), ringIndex(rings - 1, j + 1)}});
  }
  return m;
}

Mesh MakeCone(float radius, float height, int segments) {
  Mesh m;
  segments = ClampInt(segments, 3, 256);
  for (int i = 0; i < segments; ++i) {
    const float a = 2.0f * kPi * static_cast<float>(i) / static_cast<float>(segments);
    m.positions.push_back({radius * std::cos(a), 0.0f, radius * std::sin(a)});
  }
  const int apex = segments;
  m.positions.push_back({0.0f, height, 0.0f});
  for (int i = 0; i < segments; ++i) {
    const int j = (i + 1) % segments;
    m.faces.push_back({{i, apex, j}});
  }
  Face base;
  for (int i = 0; i < segments; ++i) base.v.push_back(i);
  m.faces.push_back(base);
  return m;
}

Mesh MakeTorus(float majorRadius, float minorRadius, int majorSegments, int minorSegments) {
  Mesh m;
  majorSegments = ClampInt(majorSegments, 3, 256);
  minorSegments = ClampInt(minorSegments, 3, 128);
  const float centerY = majorRadius + minorRadius;
  auto index = [majorSegments, minorSegments](int i, int j) {
    return (i % majorSegments) * minorSegments + (j % minorSegments);
  };
  for (int i = 0; i < majorSegments; ++i) {
    const float u = 2.0f * kPi * static_cast<float>(i) / static_cast<float>(majorSegments);
    for (int j = 0; j < minorSegments; ++j) {
      const float v = 2.0f * kPi * static_cast<float>(j) / static_cast<float>(minorSegments);
      const float rr = majorRadius + minorRadius * std::cos(v);
      m.positions.push_back({rr * std::cos(u), centerY + minorRadius * std::sin(v), rr * std::sin(u)});
    }
  }
  for (int i = 0; i < majorSegments; ++i) {
    for (int j = 0; j < minorSegments; ++j) {
      m.faces.push_back({{index(i, j), index(i, j + 1), index(i + 1, j + 1), index(i + 1, j)}});
    }
  }
  return m;
}

Mesh MakeCircle(float radius, int segments) {
  Mesh m;
  segments = ClampInt(segments, 3, 256);
  m.positions.reserve(segments);
  for (int i = 0; i < segments; ++i) {
    const float a = 2.0f * kPi * static_cast<float>(i) / static_cast<float>(segments);
    m.positions.push_back({radius * std::cos(a), 0.0f, radius * std::sin(a)});
  }
  Face face;
  face.v.reserve(segments);
  for (int i = segments - 1; i >= 0; --i) face.v.push_back(i);
  m.faces.push_back(std::move(face));
  return m;
}

Mesh MakeGrid(float width, float depth, int divisions) {
  Mesh m;
  divisions = ClampInt(divisions, 1, 128);
  const float hw = width * 0.5f;
  const float hd = depth * 0.5f;
  const int row = divisions + 1;
  m.positions.reserve(static_cast<size_t>(row) * static_cast<size_t>(row));
  for (int r = 0; r < row; ++r) {
    const float z = hd - depth * static_cast<float>(r) / static_cast<float>(divisions);
    for (int c = 0; c < row; ++c) {
      const float x = -hw + width * static_cast<float>(c) / static_cast<float>(divisions);
      m.positions.push_back({x, 0.0f, z});
    }
  }
  auto idx = [row](int r, int c) { return r * row + c; };
  m.faces.reserve(static_cast<size_t>(divisions) * static_cast<size_t>(divisions));
  for (int r = 0; r < divisions; ++r) {
    for (int c = 0; c < divisions; ++c) {
      m.faces.push_back({{idx(r, c), idx(r, c + 1), idx(r + 1, c + 1), idx(r + 1, c)}});
    }
  }
  return m;
}

Mesh MakeIcosphere(float radius, int subdivisions) {
  Mesh m;
  subdivisions = ClampInt(subdivisions, 0, 3);
  const float t = (1.0f + std::sqrt(5.0f)) * 0.5f;
  std::vector<Vec3> verts = {
      {-1.0f, t, 0.0f},  {1.0f, t, 0.0f},   {-1.0f, -t, 0.0f},  {1.0f, -t, 0.0f},
      {0.0f, -1.0f, t},  {0.0f, 1.0f, t},   {0.0f, -1.0f, -t},  {0.0f, 1.0f, -t},
      {t, 0.0f, -1.0f},  {t, 0.0f, 1.0f},   {-t, 0.0f, -1.0f},  {-t, 0.0f, 1.0f},
  };
  for (Vec3& p : verts) p = Normalize(p);
  std::vector<std::array<int, 3>> tris = {
      {0, 11, 5}, {0, 5, 1},   {0, 1, 7},   {0, 7, 10},  {0, 10, 11},
      {1, 5, 9},  {5, 11, 4},  {11, 10, 2}, {10, 7, 6},  {7, 1, 8},
      {3, 9, 4},  {3, 4, 2},   {3, 2, 6},   {3, 6, 8},   {3, 8, 9},
      {4, 9, 5},  {2, 4, 11},  {6, 2, 10},  {8, 6, 7},   {9, 8, 1},
  };
  for (int level = 0; level < subdivisions; ++level) {
    std::unordered_map<uint64_t, int> cache;
    auto midpoint = [&](int a, int b) -> int {
      const uint64_t key = EdgeKey(a, b);
      const auto it = cache.find(key);
      if (it != cache.end()) return it->second;
      const int id = static_cast<int>(verts.size());
      verts.push_back(Normalize((verts[a] + verts[b]) * 0.5f));
      cache.emplace(key, id);
      return id;
    };
    std::vector<std::array<int, 3>> next;
    next.reserve(tris.size() * 4);
    for (const auto& tri : tris) {
      const int a = midpoint(tri[0], tri[1]);
      const int b = midpoint(tri[1], tri[2]);
      const int c = midpoint(tri[2], tri[0]);
      next.push_back({tri[0], a, c});
      next.push_back({tri[1], b, a});
      next.push_back({tri[2], c, b});
      next.push_back({a, b, c});
    }
    tris.swap(next);
  }
  m.positions.reserve(verts.size());
  for (const Vec3& p : verts) m.positions.push_back({p.x * radius, p.y * radius + radius, p.z * radius});
  m.faces.reserve(tris.size());
  for (const auto& tri : tris) m.faces.push_back({{tri[0], tri[1], tri[2]}});
  return m;
}

}  // namespace caligo
