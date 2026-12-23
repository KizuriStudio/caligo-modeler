#include "caligo/scene.hpp"

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

namespace caligo {

Mesh MirrorMesh(const Mesh& input, int axisMask, bool clip) {
  Mesh current = input;
  for (int axis = 0; axis < 3; ++axis) {
    if (!(axisMask & (1 << axis))) continue;
    if (clip) {
      for (Vec3& p : current.positions) {
        if (axis == 0 && p.x < 0.0f) p.x = 0.0f;
        if (axis == 1 && p.y < 0.0f) p.y = 0.0f;
        if (axis == 2 && p.z < 0.0f) p.z = 0.0f;
      }
    }
    Mesh out = current;
    const int offset = static_cast<int>(current.positions.size());
    out.positions.reserve(current.positions.size() * 2);
    for (const Vec3& p : current.positions) {
      Vec3 q = p;
      q[axis] = -q[axis];
      out.positions.push_back(q);
    }
    out.faces.reserve(current.faces.size() * 2);
    for (const Face& f : current.faces) {
      Face nf;
      nf.v.reserve(f.v.size());
      for (int i = static_cast<int>(f.v.size()) - 1; i >= 0; --i) nf.v.push_back(offset + f.v[i]);
      out.faces.push_back(std::move(nf));
    }
    WeldVertices(out, 1.0e-4f);
    current = std::move(out);
  }
  return current;
}

Mesh ArrayMesh(const Mesh& mesh, int count, const Vec3& offset) {
  count = ClampInt(count, 2, 64);
  Mesh out;
  const int nv = mesh.VertexCount();
  const int nf = mesh.FaceCount();
  out.positions.reserve(static_cast<size_t>(nv) * count);
  out.faces.reserve(static_cast<size_t>(nf) * count);
  for (int k = 0; k < count; ++k) {
    const int base = static_cast<int>(out.positions.size());
    const Vec3 shift = offset * static_cast<float>(k);
    for (const Vec3& p : mesh.positions) out.positions.push_back(p + shift);
    for (const Face& f : mesh.faces) {
      Face nf2;
      nf2.v.reserve(f.v.size());
      for (int v : f.v) nf2.v.push_back(base + v);
      out.faces.push_back(std::move(nf2));
    }
  }
  return out;
}

static Mesh CatmullClarkOnce(const Mesh& mesh) {
  Topology t = BuildTopology(mesh);
  const int nv = mesh.VertexCount();
  const int ne = static_cast<int>(t.edges.size());
  const int nf = mesh.FaceCount();
  if (nv == 0 || nf == 0) return mesh;

  std::vector<Vec3> facePoints(nf);
  for (int f = 0; f < nf; ++f) facePoints[f] = FaceCentroid(mesh, f);

  std::vector<Vec3> edgePoints(ne);
  for (int e = 0; e < ne; ++e) {
    const int a = t.edges[e].a;
    const int b = t.edges[e].b;
    if (t.edgeFaces[e].size() == 2) {
      edgePoints[e] =
          (mesh.positions[a] + mesh.positions[b] + facePoints[t.edgeFaces[e][0]] + facePoints[t.edgeFaces[e][1]]) * 0.25f;
    } else {
      edgePoints[e] = (mesh.positions[a] + mesh.positions[b]) * 0.5f;
    }
  }

  std::vector<Vec3> vertPoints(nv);
  for (int v = 0; v < nv; ++v) {
    const Vec3& p = mesh.positions[v];
    const auto& incidentFaces = t.vertexFaces[v];
    const auto& incidentEdges = t.vertexEdges[v];
    if (incidentFaces.empty()) {
      vertPoints[v] = p;
      continue;
    }
    std::vector<int> boundaryEdges;
    for (int e : incidentEdges) {
      if (t.edgeFaces[e].size() == 1) boundaryEdges.push_back(e);
    }
    if (!boundaryEdges.empty()) {
      Vec3 sum = p;
      for (int e : boundaryEdges) {
        const int other = t.edges[e].a == v ? t.edges[e].b : t.edges[e].a;
        sum += (p + mesh.positions[other]) * 0.5f;
      }
      vertPoints[v] = sum / static_cast<float>(1 + static_cast<int>(boundaryEdges.size()));
    } else {
      Vec3 F{0.0f, 0.0f, 0.0f};
      for (int f : incidentFaces) F += facePoints[f];
      F = F / static_cast<float>(incidentFaces.size());
      Vec3 R{0.0f, 0.0f, 0.0f};
      for (int e : incidentEdges) {
        const int a = t.edges[e].a;
        const int b = t.edges[e].b;
        R += (mesh.positions[a] + mesh.positions[b]) * 0.5f;
      }
      R = R / static_cast<float>(incidentEdges.size());
      const float n = static_cast<float>(incidentFaces.size());
      vertPoints[v] = (F + R * 2.0f + p * (n - 3.0f)) / n;
    }
  }

  Mesh out;
  out.positions.reserve(nv + ne + nf);
  for (const Vec3& p : vertPoints) out.positions.push_back(p);
  const int edgeBase = static_cast<int>(out.positions.size());
  for (const Vec3& p : edgePoints) out.positions.push_back(p);
  const int faceBase = static_cast<int>(out.positions.size());
  for (const Vec3& p : facePoints) out.positions.push_back(p);

  for (int f = 0; f < nf; ++f) {
    const auto& verts = mesh.faces[f].v;
    const int n = static_cast<int>(verts.size());
    if (n < 3) continue;
    for (int i = 0; i < n; ++i) {
      const int v = verts[i];
      const int eNext = t.faceEdges[f][i];
      const int ePrev = t.faceEdges[f][(i + n - 1) % n];
      Face q;
      q.v = {v, edgeBase + eNext, faceBase + f, edgeBase + ePrev};
      out.faces.push_back(std::move(q));
    }
  }
  return out;
}

Mesh CatmullClark(const Mesh& mesh, int levels) {
  levels = ClampInt(levels, 1, 4);
  Mesh current = mesh;
  for (int i = 0; i < levels; ++i) current = CatmullClarkOnce(current);
  return current;
}

Mesh TriangulateMesh(const Mesh& mesh) {
  Mesh out = mesh;
  out.faces.clear();
  out.faces.reserve(mesh.FaceCount() * 2);
  for (int f = 0; f < mesh.FaceCount(); ++f) {
    const auto tris = TriangulateFace(mesh, f);
    for (const auto& tri : tris) {
      Face face;
      face.v = {tri[0], tri[1], tri[2]};
      out.faces.push_back(std::move(face));
    }
  }
  return out;
}

Mesh SolidifyMesh(const Mesh& mesh, float thickness) {
  if (mesh.Empty() || std::fabs(thickness) < 1.0e-5f) return mesh;
  const int nv = mesh.VertexCount();
  std::vector<Vec3> normals(nv, Vec3{0.0f, 0.0f, 0.0f});
  for (int f = 0; f < mesh.FaceCount(); ++f) {
    const Vec3 weighted = FaceNormal(mesh, f) * FaceArea(mesh, f);
    for (int v : mesh.faces[f].v) {
      if (v >= 0 && v < nv) normals[v] += weighted;
    }
  }
  for (int v = 0; v < nv; ++v) {
    const Vec3& n = normals[v];
    const float len = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
    normals[v] = len > 1.0e-8f ? n / len : Vec3{0.0f, 1.0f, 0.0f};
  }
  Mesh out;
  out.positions.reserve(nv * 2);
  out.faces.reserve(mesh.FaceCount() * 2 + 32);
  for (int v = 0; v < nv; ++v) out.positions.push_back(mesh.positions[v]);
  for (int v = 0; v < nv; ++v) out.positions.push_back(mesh.positions[v] - normals[v] * thickness);
  for (const Face& f : mesh.faces) out.faces.push_back(f);
  for (const Face& f : mesh.faces) {
    Face inner;
    inner.v.reserve(f.v.size());
    for (int i = static_cast<int>(f.v.size()) - 1; i >= 0; --i) inner.v.push_back(nv + f.v[i]);
    out.faces.push_back(std::move(inner));
  }
  const Topology topo = BuildTopology(mesh);
  for (int e = 0; e < static_cast<int>(topo.edges.size()); ++e) {
    if (topo.edgeFaces[e].size() != 1) continue;
    const int f = topo.edgeFaces[e][0];
    const auto& fv = mesh.faces[f].v;
    const int n = static_cast<int>(fv.size());
    int a = topo.edges[e].a;
    int b = topo.edges[e].b;
    for (int i = 0; i < n; ++i) {
      const int u = fv[i];
      const int v = fv[(i + 1) % n];
      if (EdgeKey(u, v) == EdgeKey(topo.edges[e].a, topo.edges[e].b)) {
        a = u;
        b = v;
        break;
      }
    }
    Face rim;
    rim.v = {b, a, nv + a, nv + b};
    out.faces.push_back(std::move(rim));
  }
  return out;
}


namespace {

struct CsgPolygon {
  std::vector<Vec3> verts;
  Vec3 normal{0.0f, 0.0f, 1.0f};
  float w = 0.0f;
};

bool CsgPlaneFromVerts(const std::vector<Vec3>& verts, Vec3* normal, float* w) {
  Vec3 n{0.0f, 0.0f, 0.0f};
  const int count = static_cast<int>(verts.size());
  for (int i = 0; i < count; ++i) {
    const Vec3& a = verts[i];
    const Vec3& b = verts[(i + 1) % count];
    n.x += (a.y - b.y) * (a.z + b.z);
    n.y += (a.z - b.z) * (a.x + b.x);
    n.z += (a.x - b.x) * (a.y + b.y);
  }
  const float len = Length(n);
  if (len < 1.0e-9f) return false;
  *normal = n / len;
  Vec3 c{0.0f, 0.0f, 0.0f};
  for (const Vec3& p : verts) c += p;
  c = c / static_cast<float>(count);
  *w = Dot(*normal, c);
  return true;
}

void CsgSplitPolygon(const Vec3& pn, float pw, const CsgPolygon& poly, std::vector<CsgPolygon>& coplanarFront,
                     std::vector<CsgPolygon>& coplanarBack, std::vector<CsgPolygon>& front,
                     std::vector<CsgPolygon>& back) {
  constexpr int COPLANAR = 0, FRONT = 1, BACK = 2, SPANNING = 3;
  const int n = static_cast<int>(poly.verts.size());
  int polygonType = 0;
  std::vector<int> types(n);
  for (int i = 0; i < n; ++i) {
    const float t = Dot(pn, poly.verts[i]) - pw;
    const int type = t < -1.0e-5f ? BACK : (t > 1.0e-5f ? FRONT : COPLANAR);
    polygonType |= type;
    types[i] = type;
  }
  if (polygonType == COPLANAR) {
    (Dot(pn, poly.normal) > 0.0f ? coplanarFront : coplanarBack).push_back(poly);
  } else if (polygonType == FRONT) {
    front.push_back(poly);
  } else if (polygonType == BACK) {
    back.push_back(poly);
  } else {
    std::vector<Vec3> f;
    std::vector<Vec3> b;
    for (int i = 0; i < n; ++i) {
      const int j = (i + 1) % n;
      const int ti = types[i];
      const int tj = types[j];
      const Vec3& vi = poly.verts[i];
      const Vec3& vj = poly.verts[j];
      if (ti != BACK) f.push_back(vi);
      if (ti != FRONT) b.push_back(vi);
      if ((ti | tj) == SPANNING) {
        const float denom = Dot(pn, vj - vi);
        const float t = std::fabs(denom) > 1.0e-12f ? (pw - Dot(pn, vi)) / denom : 0.5f;
        const Vec3 v = Lerp(vi, vj, Clamp(t, 0.0f, 1.0f));
        f.push_back(v);
        b.push_back(v);
      }
    }
    if (f.size() >= 3) {
      CsgPolygon pf;
      pf.verts = std::move(f);
      pf.normal = poly.normal;
      pf.w = poly.w;
      front.push_back(std::move(pf));
    }
    if (b.size() >= 3) {
      CsgPolygon pb;
      pb.verts = std::move(b);
      pb.normal = poly.normal;
      pb.w = poly.w;
      back.push_back(std::move(pb));
    }
  }
}

struct CsgNode {
  bool hasPlane = false;
  Vec3 planeNormal{0.0f, 0.0f, 1.0f};
  float planeW = 0.0f;
  std::unique_ptr<CsgNode> front;
  std::unique_ptr<CsgNode> back;
  std::vector<CsgPolygon> polygons;

  void Build(const std::vector<CsgPolygon>& polys) {
    if (polys.empty()) return;
    if (!hasPlane) {
      hasPlane = true;
      planeNormal = polys[0].normal;
      planeW = polys[0].w;
    }
    std::vector<CsgPolygon> f;
    std::vector<CsgPolygon> b;
    for (const CsgPolygon& p : polys) CsgSplitPolygon(planeNormal, planeW, p, polygons, polygons, f, b);
    if (!f.empty()) {
      if (!front) front = std::make_unique<CsgNode>();
      front->Build(f);
    }
    if (!b.empty()) {
      if (!back) back = std::make_unique<CsgNode>();
      back->Build(b);
    }
  }

  void ClipPolygons(const std::vector<CsgPolygon>& polys, std::vector<CsgPolygon>& out) const {
    if (!hasPlane) {
      out.insert(out.end(), polys.begin(), polys.end());
      return;
    }
    std::vector<CsgPolygon> f;
    std::vector<CsgPolygon> b;
    for (const CsgPolygon& p : polys) CsgSplitPolygon(planeNormal, planeW, p, f, b, f, b);
    if (front) front->ClipPolygons(f, out);
    else out.insert(out.end(), f.begin(), f.end());
    if (back) back->ClipPolygons(b, out);
  }

  void ClipTo(const CsgNode& other) {
    std::vector<CsgPolygon> clipped;
    other.ClipPolygons(polygons, clipped);
    polygons = std::move(clipped);
    if (front) front->ClipTo(other);
    if (back) back->ClipTo(other);
  }

  void Invert() {
    for (CsgPolygon& p : polygons) {
      p.normal = p.normal * -1.0f;
      p.w = -p.w;
      std::reverse(p.verts.begin(), p.verts.end());
    }
    planeNormal = planeNormal * -1.0f;
    planeW = -planeW;
    if (front) front->Invert();
    if (back) back->Invert();
    std::swap(front, back);
  }

  void AllPolygons(std::vector<CsgPolygon>& out) const {
    out.insert(out.end(), polygons.begin(), polygons.end());
    if (front) front->AllPolygons(out);
    if (back) back->AllPolygons(out);
  }
};

std::vector<CsgPolygon> MeshToCsgPolygons(const Mesh& mesh) {
  std::vector<CsgPolygon> polys;
  for (int f = 0; f < mesh.FaceCount(); ++f) {
    const auto& verts = mesh.faces[f].v;
    if (verts.size() < 3) continue;
    for (int i = 1; i + 1 < static_cast<int>(verts.size()); ++i) {
      CsgPolygon poly;
      poly.verts = {mesh.positions[verts[0]], mesh.positions[verts[i]], mesh.positions[verts[i + 1]]};
      if (!CsgPlaneFromVerts(poly.verts, &poly.normal, &poly.w)) continue;
      polys.push_back(std::move(poly));
    }
  }
  return polys;
}

Mesh CsgPolygonsToMesh(const std::vector<CsgPolygon>& polys) {
  Mesh out;
  for (const CsgPolygon& poly : polys) {
    if (poly.verts.size() < 3) continue;
    Face face;
    const int base = static_cast<int>(out.positions.size());
    for (const Vec3& v : poly.verts) {
      face.v.push_back(base + static_cast<int>(face.v.size()));
      out.positions.push_back(v);
    }
    out.faces.push_back(std::move(face));
  }
  WeldVertices(out, 1.0e-5f);
  return out;
}

Mesh SimpleDeformMesh(const Mesh& input, int mode, int axis, float amount) {
  Mesh out = input;
  if (out.positions.empty()) return out;
  axis = ClampInt(axis, 0, 2);
  const Aabb box = MeshBounds(out);
  if (!box.valid) return out;
  const float extent = box.max[axis] - box.min[axis];
  if (extent < 1.0e-5f) return out;
  const int a1 = (axis + 1) % 3;
  const int a2 = (axis + 2) % 3;
  const float centerCoord = (box.min[axis] + box.max[axis]) * 0.5f;
  const float mid1 = (box.min[a1] + box.max[a1]) * 0.5f;
  const float mid2 = (box.min[a2] + box.max[a2]) * 0.5f;
  for (Vec3& p : out.positions) {
    const float t = (p[axis] - centerCoord) / extent;
    if (mode == 0) {
      const float angle = amount * (kPi / 180.0f) * t;
      const float c = std::cos(angle);
      const float s = std::sin(angle);
      const float u = p[a1] - mid1;
      const float v = p[a2] - mid2;
      p[a1] = mid1 + c * u - s * v;
      p[a2] = mid2 + s * u + c * v;
    } else {
      const float s = Clamp(1.0f + amount * t * 2.0f, 0.05f, 10.0f);
      p[a1] = mid1 + (p[a1] - mid1) * s;
      p[a2] = mid2 + (p[a2] - mid2) * s;
    }
  }
  return out;
}

Mesh CastMesh(const Mesh& input, int type, float factor) {
  Mesh out = input;
  if (out.positions.empty()) return out;
  factor = Clamp(factor, 0.0f, 1.0f);
  if (factor <= 1.0e-5f) return out;
  const Aabb box = MeshBounds(out);
  if (!box.valid) return out;
  const Vec3 center = (box.min + box.max) * 0.5f;
  const Vec3 half = (box.max - box.min) * 0.5f;
  const float radius = std::max(half.x, std::max(half.y, half.z));
  if (radius < 1.0e-5f) return out;
  for (Vec3& p : out.positions) {
    const Vec3 rel = p - center;
    Vec3 target = rel;
    if (type == 0) {
      const float len = Length(rel);
      if (len > 1.0e-6f) target = rel * (radius / len);
    } else if (type == 1) {
      const float radial = std::sqrt(rel.x * rel.x + rel.z * rel.z);
      if (radial > 1.0e-6f) {
        target.x = rel.x * (radius / radial);
        target.z = rel.z * (radius / radial);
      }
    } else {
      const float m = std::max(std::fabs(rel.x), std::max(std::fabs(rel.y), std::fabs(rel.z)));
      if (m > 1.0e-6f) target = rel * (radius / m);
    }
    p += (target - rel) * factor;
  }
  return out;
}

Mesh DisplaceMesh(const Mesh& input, float strength, int direction) {
  Mesh out = input;
  if (out.positions.empty() || std::fabs(strength) < 1.0e-7f) return out;
  if (direction >= 1 && direction <= 3) {
    const int axis = direction - 1;
    for (Vec3& p : out.positions) p[axis] += strength;
    return out;
  }
  std::vector<Vec3> normals(out.positions.size(), Vec3{0.0f, 0.0f, 0.0f});
  for (int f = 0; f < out.FaceCount(); ++f) {
    const Vec3 fn = FaceNormal(out, f) * FaceArea(out, f);
    for (int v : out.faces[f].v) {
      if (v >= 0 && v < static_cast<int>(normals.size())) normals[v] += fn;
    }
  }
  for (size_t i = 0; i < out.positions.size(); ++i) {
    const float len = Length(normals[i]);
    if (len < 1.0e-12f) continue;
    out.positions[i] += normals[i] * (strength / len);
  }
  return out;
}

Mesh SmoothMesh(const Mesh& input, int iterations, float factor) {
  Mesh out = input;
  if (out.positions.empty()) return out;
  iterations = ClampInt(iterations, 1, 20);
  factor = Clamp(factor, 0.01f, 1.0f);
  const Topology topo = BuildTopology(out);
  const int n = out.VertexCount();
  std::vector<Vec3> sum(n);
  std::vector<int> count(n);
  for (int it = 0; it < iterations; ++it) {
    std::fill(sum.begin(), sum.end(), Vec3{0.0f, 0.0f, 0.0f});
    std::fill(count.begin(), count.end(), 0);
    for (const Edge& e : topo.edges) {
      if (e.a < 0 || e.b < 0 || e.a >= n || e.b >= n) continue;
      sum[e.a] += out.positions[e.b];
      sum[e.b] += out.positions[e.a];
      count[e.a]++;
      count[e.b]++;
    }
    std::vector<Vec3> next = out.positions;
    for (int i = 0; i < n; ++i) {
      if (count[i] <= 0) continue;
      const Vec3 avg = sum[i] / static_cast<float>(count[i]);
      next[i] = out.positions[i] + (avg - out.positions[i]) * factor;
    }
    out.positions.swap(next);
  }
  return out;
}

}  // namespace

Mesh BooleanMesh(const Mesh& a, const Mesh& b, int operation) {
  if (a.faces.empty()) return operation == 0 ? b : a;
  if (b.faces.empty()) return operation == 2 ? Mesh{} : a;
  CsgNode nodeA;
  CsgNode nodeB;
  nodeA.Build(MeshToCsgPolygons(a));
  nodeB.Build(MeshToCsgPolygons(b));
  if (operation == 0) {
    nodeA.ClipTo(nodeB);
    nodeB.ClipTo(nodeA);
    nodeB.Invert();
    nodeB.ClipTo(nodeA);
    nodeB.Invert();
    std::vector<CsgPolygon> extra;
    nodeB.AllPolygons(extra);
    nodeA.Build(extra);
  } else if (operation == 1) {
    nodeA.Invert();
    nodeA.ClipTo(nodeB);
    nodeB.ClipTo(nodeA);
    nodeB.Invert();
    nodeB.ClipTo(nodeA);
    nodeB.Invert();
    std::vector<CsgPolygon> extra;
    nodeB.AllPolygons(extra);
    nodeA.Build(extra);
    nodeA.Invert();
  } else {
    nodeA.Invert();
    nodeB.ClipTo(nodeA);
    nodeB.Invert();
    nodeA.ClipTo(nodeB);
    nodeB.ClipTo(nodeA);
    std::vector<CsgPolygon> extra;
    nodeB.AllPolygons(extra);
    nodeA.Build(extra);
    nodeA.Invert();
  }
  std::vector<CsgPolygon> result;
  nodeA.AllPolygons(result);
  return CsgPolygonsToMesh(result);
}

Mesh EvaluateObject(const Object& object, const std::vector<Object>* scene, int depth) {
  Mesh mesh = object.mesh;
  for (const Modifier& modifier : object.modifiers) {
    if (!modifier.enabled) continue;
    switch (modifier.type) {
      case ModifierType::Mirror: {
        const int mask = static_cast<int>(modifier.params[0] + 0.5f);
        const bool clip = modifier.params[1] > 0.5f;
        if (mask > 0) mesh = MirrorMesh(mesh, mask, clip);
        break;
      }
      case ModifierType::Array: {
        const int count = static_cast<int>(modifier.params[0] + 0.5f);
        if (count > 1) mesh = ArrayMesh(mesh, count, {modifier.params[1], modifier.params[2], modifier.params[3]});
        break;
      }
      case ModifierType::Subdivision: {
        const int level = static_cast<int>(modifier.params[0] + 0.5f);
        if (level > 0) mesh = CatmullClark(mesh, level);
        break;
      }
      case ModifierType::Solidify: {
        mesh = SolidifyMesh(mesh, modifier.params[0]);
        break;
      }
      case ModifierType::Triangulate: {
        mesh = TriangulateMesh(mesh);
        break;
      }
      case ModifierType::Bevel: {
        Selection bevelSel;
        bevelSel.Resize(mesh);
        const int segments = static_cast<int>(modifier.params[1] + 0.5f);
        BevelAllEdges(mesh, bevelSel, modifier.params[0], segments);
        break;
      }
      case ModifierType::SimpleDeform: {
        mesh = SimpleDeformMesh(mesh, static_cast<int>(modifier.params[0] + 0.5f),
                                static_cast<int>(modifier.params[1] + 0.5f), modifier.params[2]);
        break;
      }
      case ModifierType::Cast: {
        mesh = CastMesh(mesh, static_cast<int>(modifier.params[0] + 0.5f), modifier.params[1]);
        break;
      }
      case ModifierType::Displace: {
        mesh = DisplaceMesh(mesh, modifier.params[0], static_cast<int>(modifier.params[1] + 0.5f));
        break;
      }
      case ModifierType::Weld: {
        WeldVertices(mesh, modifier.params[0]);
        break;
      }
      case ModifierType::Smooth: {
        mesh = SmoothMesh(mesh, static_cast<int>(modifier.params[0] + 0.5f), modifier.params[1]);
        break;
      }
      case ModifierType::Boolean: {
        if (!scene || depth >= 2) break;
        const int targetIndex = static_cast<int>(modifier.params[1] + (modifier.params[1] >= 0.0f ? 0.5f : -0.5f));
        if (targetIndex < 0 || targetIndex >= static_cast<int>(scene->size())) break;
        const Object& target = (*scene)[targetIndex];
        if (&target == &object) break;
        const int operation = ClampInt(static_cast<int>(modifier.params[0] + 0.5f), 0, 2);
        Mesh operand = EvaluateObject(target, nullptr, depth + 1);
        if (operand.faces.empty()) break;
        const auto safeScale = [](const Vec3& sc) {
          return Vec3{std::fabs(sc.x) > 1.0e-6f ? sc.x : 1.0f, std::fabs(sc.y) > 1.0e-6f ? sc.y : 1.0f,
                      std::fabs(sc.z) > 1.0e-6f ? sc.z : 1.0f};
        };
        const Vec3 selfScale = safeScale(object.scale);
        Quat invRotation = QuatNormalize(object.rotation);
        invRotation = {-invRotation.x, -invRotation.y, -invRotation.z, invRotation.w};
        for (Vec3& p : operand.positions) {
          const Vec3 world = TransformPoint(target.position, target.rotation, target.scale, p);
          const Vec3 local = QuatRotate(invRotation, world - object.position);
          p = {local.x / selfScale.x, local.y / selfScale.y, local.z / selfScale.z};
        }
        mesh = BooleanMesh(mesh, operand, operation);
        break;
      }
    }
  }
  return mesh;
}

}  // namespace caligo
