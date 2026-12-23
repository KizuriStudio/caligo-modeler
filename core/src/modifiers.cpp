#include "caligo/scene.hpp"

#include <algorithm>
#include <cmath>

namespace caligo {

Mesh MirrorMesh(const Mesh& input, int axisMask) {
  Mesh current = input;
  for (int axis = 0; axis < 3; ++axis) {
    if (!(axisMask & (1 << axis))) continue;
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

Mesh EvaluateObject(const Object& object) {
  Mesh mesh = object.mesh;
  for (const Modifier& modifier : object.modifiers) {
    if (!modifier.enabled) continue;
    switch (modifier.type) {
      case ModifierType::Mirror: {
        const int mask = static_cast<int>(modifier.params[0] + 0.5f);
        if (mask > 0) mesh = MirrorMesh(mesh, mask);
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
    }
  }
  return mesh;
}

}  // namespace caligo
