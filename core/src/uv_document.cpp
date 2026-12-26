#include "caligo/scene.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

#include "caligo/uv.hpp"

namespace caligo {

namespace {

float SignedArea2DLocal(const std::vector<Vec2>& pts) {
  double sum = 0.0;
  for (size_t i = 0; i < pts.size(); ++i) {
    const Vec2& a = pts[i];
    const Vec2& b = pts[(i + 1) % pts.size()];
    sum += static_cast<double>(a.x) * b.y - static_cast<double>(b.x) * a.y;
  }
  return static_cast<float>(sum * 0.5);
}

void EnsureLayerSync(Mesh& mesh) { SyncUVLayers(mesh); }

void SelectFaces(Document& doc, const Mesh& mesh, const std::vector<int>& faces, int op) {
  doc.state.mode = SelectionMode::Face;
  if (doc.state.sel.faces.size() != mesh.faces.size()) doc.state.sel.Resize(mesh);
  if (doc.state.sel.verts.size() != mesh.positions.size()) doc.state.sel.verts.assign(mesh.positions.size(), 0);
  if (op == 0) std::fill(doc.state.sel.faces.begin(), doc.state.sel.faces.end(), static_cast<uint8_t>(0));
  for (int f : faces) {
    if (f < 0 || f >= mesh.FaceCount()) continue;
    const uint8_t value = op == 2 ? 0 : 1;
    doc.state.sel.faces[static_cast<size_t>(f)] = value;
  }
  // Mirror the face selection into vertices so tools that read vertex flags
  // stay consistent after a UV editor pick.
  std::fill(doc.state.sel.verts.begin(), doc.state.sel.verts.end(), static_cast<uint8_t>(0));
  for (int f = 0; f < mesh.FaceCount(); ++f) {
    if (!doc.state.sel.faces[static_cast<size_t>(f)]) continue;
    for (int v : mesh.faces[static_cast<size_t>(f)].v) {
      if (v >= 0 && v < static_cast<int>(doc.state.sel.verts.size())) doc.state.sel.verts[static_cast<size_t>(v)] = 1;
    }
  }
}

}  // namespace

int Document::UVAddLayer(const std::string& layerName, bool copyCurrent) {
  Object* obj = ActiveObject();
  if (!obj) return -1;
  const DocumentState before = state;
  const int index = AddUVLayer(obj->mesh, layerName, copyCurrent);
  PushUndo(before, "Adicionar camada UV");
  return index;
}

bool Document::UVRemoveLayer(int index) {
  Object* obj = ActiveObject();
  if (!obj) return false;
  const DocumentState before = state;
  if (!RemoveUVLayer(obj->mesh, index)) return false;
  PushUndo(before, "Remover camada UV");
  return true;
}

bool Document::UVSetActiveLayer(int index) {
  Object* obj = ActiveObject();
  if (!obj) return false;
  if (obj->mesh.activeUVLayer == index && obj->mesh.cornerUV.size() == obj->mesh.CornerCount()) return true;
  const DocumentState before = state;
  if (!SetActiveUVLayer(obj->mesh, index)) return false;
  PushUndo(before, "Camada UV ativa");
  return true;
}

bool Document::UVRenameLayer(int index, const std::string& layerName) {
  Object* obj = ActiveObject();
  if (!obj) return false;
  const DocumentState before = state;
  if (!RenameUVLayer(obj->mesh, index, layerName)) return false;
  PushUndo(before, "Renomear camada UV");
  return true;
}

bool Document::UVUnwrap(int mode) {
  Object* obj = ActiveObject();
  if (!obj || obj->mesh.faces.empty()) return false;
  const DocumentState before = state;
  if (!UnwrapMeshUV(obj->mesh, mode)) return false;
  PushUndo(before, "Desdobrar UV");
  return true;
}

bool Document::UVProject(int mode, float scale, int axis) {
  Object* obj = ActiveObject();
  if (!obj || obj->mesh.faces.empty()) return false;
  const DocumentState before = state;
  ProjectMeshUV(obj->mesh, mode, scale, axis);
  PushUndo(before, "Projeção UV");
  return true;
}

bool Document::UVProjectFromView() {
  Object* obj = ActiveObject();
  if (!obj || obj->mesh.faces.empty()) return false;
  const DocumentState before = state;
  const Mat4 world = ObjectWorldMatrix(*obj, state.objects);
  std::vector<Vec3> worldPositions;
  worldPositions.reserve(obj->mesh.positions.size());
  for (const Vec3& p : obj->mesh.positions) {
    const Vec4 wp = Mat4MulVec4(world, {p.x, p.y, p.z, 1.0f});
    worldPositions.push_back({wp.x, wp.y, wp.z});
  }
  const Mat4 viewProj = Mat4Multiply(camera.Proj(Aspect()), camera.View());
  ProjectMeshUVCamera(obj->mesh, worldPositions, viewProj);
  PushUndo(before, "Projetar UV da vista");
  return true;
}

int Document::UVMarkSharpSeams(float angleDeg) {
  Object* obj = ActiveObject();
  if (!obj) return 0;
  const DocumentState before = state;
  const int marked = MarkSharpSeams(obj->mesh, angleDeg);
  if (marked > 0) PushUndo(before, "Marcar costuras");
  return marked;
}

bool Document::UVClearSeams() {
  Object* obj = ActiveObject();
  if (!obj || CountSeamEdges(obj->mesh) == 0) return false;
  const DocumentState before = state;
  std::vector<EdgeAttribute> kept;
  kept.reserve(obj->mesh.edgeAttributes.size());
  for (EdgeAttribute attr : obj->mesh.edgeAttributes) {
    attr.flags &= static_cast<uint8_t>(~kEdgeSeam);
    if (attr.flags == 0 && std::fabs(attr.crease) < 1.0e-6f && std::fabs(attr.bevelWeight) < 1.0e-6f) continue;
    kept.push_back(attr);
  }
  obj->mesh.edgeAttributes.swap(kept);
  PushUndo(before, "Limpar costuras");
  return true;
}

bool Document::UVPack(float margin, bool allowRotate) {
  Object* obj = ActiveObject();
  if (!obj || obj->mesh.faces.empty()) return false;
  const DocumentState before = state;
  const UVPackResult result = PackMeshUV(obj->mesh, margin, allowRotate);
  if (!result.ok) return false;
  PushUndo(before, "Empacotar UV");
  return true;
}

bool Document::UVStitchSelected() {
  Object* obj = ActiveObject();
  if (!obj || state.sel.edges.empty()) return false;
  EnsureLayerSync(obj->mesh);
  const DocumentState before = state;
  if (!StitchUVSeams(obj->mesh, std::vector<uint64_t>(state.sel.edges.begin(), state.sel.edges.end()))) return false;
  PushUndo(before, "Costurar UV");
  return true;
}

bool Document::UVWeldSelected() {
  Object* obj = ActiveObject();
  if (!obj || state.sel.edges.empty()) return false;
  EnsureLayerSync(obj->mesh);
  const DocumentState before = state;
  if (!WeldUVSeams(obj->mesh, std::vector<uint64_t>(state.sel.edges.begin(), state.sel.edges.end()))) return false;
  PushUndo(before, "Soldar UV");
  return true;
}

bool Document::UVSetTexelDensity(float pixelsPerUnit, float textureSize) {
  Object* obj = ActiveObject();
  if (!obj || obj->mesh.faces.empty()) return false;
  const DocumentState before = state;
  EnsureLayerSync(obj->mesh);
  const std::vector<uint8_t> mask = UVFaceMaskFromSelection(obj->mesh, state.sel, state.mode);
  if (!SetUVTexelDensity(obj->mesh, pixelsPerUnit, textureSize, state.mode == SelectionMode::Object ? nullptr : &mask)) {
    return false;
  }
  PushUndo(before, "Densidade de texel");
  return true;
}

bool Document::UVCopyTexelDensity(bool all) {
  Object* obj = ActiveObject();
  if (!obj || obj->mesh.faces.empty()) return false;
  const DocumentState before = state;
  EnsureLayerSync(obj->mesh);
  const std::vector<uint8_t> mask = UVFaceMaskFromSelection(obj->mesh, state.sel, state.mode);
  const bool useMask = state.mode != SelectionMode::Object;
  if (!CopyUVTexelDensity(obj->mesh, all, useMask ? &mask : nullptr)) return false;
  PushUndo(before, "Copiar tamanho de ilha");
  return true;
}

bool Document::UVTransform(int kind, float value, int axis) {
  Object* obj = ActiveObject();
  if (!obj || obj->mesh.faces.empty()) return false;
  const DocumentState before = state;
  EnsureLayerSync(obj->mesh);
  const std::vector<uint8_t> mask = UVFaceMaskFromSelection(obj->mesh, state.sel, state.mode);
  if (!UVTransformFaces(obj->mesh, state.mode == SelectionMode::Object ? std::vector<uint8_t>{} : mask, kind, value,
                        axis)) {
    return false;
  }
  PushUndo(before, "Transformar UV");
  return true;
}

bool Document::UVAlign(int axis, int mode) {
  Object* obj = ActiveObject();
  if (!obj || obj->mesh.faces.empty()) return false;
  const DocumentState before = state;
  EnsureLayerSync(obj->mesh);
  const std::vector<uint8_t> mask = UVFaceMaskFromSelection(obj->mesh, state.sel, state.mode);
  if (!UVAlignFaces(obj->mesh, state.mode == SelectionMode::Object ? std::vector<uint8_t>{} : mask, axis, mode)) {
    return false;
  }
  PushUndo(before, "Alinhar UV");
  return true;
}

bool Document::UVDistribute(int axis) {
  Object* obj = ActiveObject();
  if (!obj || obj->mesh.faces.empty()) return false;
  const DocumentState before = state;
  EnsureLayerSync(obj->mesh);
  const std::vector<uint8_t> mask = UVFaceMaskFromSelection(obj->mesh, state.sel, state.mode);
  if (!UVDistributeIslands(obj->mesh, state.mode == SelectionMode::Object ? std::vector<uint8_t>{} : mask, axis)) {
    return false;
  }
  PushUndo(before, "Distribuir ilhas UV");
  return true;
}

bool Document::UVMirror(int axis) {
  Object* obj = ActiveObject();
  if (!obj || obj->mesh.faces.empty()) return false;
  const DocumentState before = state;
  EnsureLayerSync(obj->mesh);
  const std::vector<uint8_t> mask = UVFaceMaskFromSelection(obj->mesh, state.sel, state.mode);
  if (!UVTransformFaces(obj->mesh, state.mode == SelectionMode::Object ? std::vector<uint8_t>{} : mask, 4, 0.0f,
                        axis)) {
    return false;
  }
  PushUndo(before, "Espelhar UV");
  return true;
}

bool Document::UVEditorPick(float u, float v, int mode, int op, float tolerance) {
  Object* obj = ActiveObject();
  if (!obj) return false;
  EnsureLayerSync(obj->mesh);
  const Mesh& mesh = obj->mesh;
  if (mesh.cornerUV.size() != mesh.CornerCount() || mesh.faces.empty()) return false;
  const Vec2 point{u, v};
  const int face = UVPickFace(mesh, point, tolerance);
  if (face < 0) {
    if (op == 0) {
      SelectFaces(*this, mesh, {}, 0);
      return true;
    }
    return false;
  }
  std::vector<int> faces;
  if (mode == 3) {
    const UVIslandSet islands = ComputeUVIslands(mesh);
    const int island = islands.faceIsland[static_cast<size_t>(face)];
    if (island >= 0 && island < islands.count) faces = islands.islands[static_cast<size_t>(island)];
  } else {
    faces.push_back(face);
  }
  SelectFaces(*this, mesh, faces, op);
  return true;
}

bool Document::UVEditorBoxSelect(float u0, float v0, float u1, float v1, int mode, int op) {
  Object* obj = ActiveObject();
  if (!obj) return false;
  EnsureLayerSync(obj->mesh);
  const Mesh& mesh = obj->mesh;
  if (mesh.cornerUV.size() != mesh.CornerCount() || mesh.faces.empty()) return false;
  const float minU = std::min(u0, u1);
  const float maxU = std::max(u0, u1);
  const float minV = std::min(v0, v1);
  const float maxV = std::max(v0, v1);
  std::vector<uint8_t> hit(static_cast<size_t>(mesh.FaceCount()), 0);
  for (int f = 0; f < mesh.FaceCount(); ++f) {
    const Face& face = mesh.faces[static_cast<size_t>(f)];
    const size_t base = CornerOffset(mesh, f);
    for (size_t k = 0; k < face.v.size(); ++k) {
      const Vec2& p = mesh.cornerUV[base + k];
      if (p.x >= minU && p.x <= maxU && p.y >= minV && p.y <= maxV) {
        hit[static_cast<size_t>(f)] = 1;
        break;
      }
    }
  }
  if (mode == 3) {
    const UVIslandSet islands = ComputeUVIslands(mesh);
    for (int f = 0; f < mesh.FaceCount(); ++f) {
      if (!hit[static_cast<size_t>(f)]) continue;
      const int island = islands.faceIsland[static_cast<size_t>(f)];
      if (island < 0 || island >= islands.count) continue;
      for (int g : islands.islands[static_cast<size_t>(island)]) hit[static_cast<size_t>(g)] = 1;
    }
  }
  std::vector<int> faces;
  for (int f = 0; f < mesh.FaceCount(); ++f) {
    if (hit[static_cast<size_t>(f)]) faces.push_back(f);
  }
  SelectFaces(*this, mesh, faces, op);
  return true;
}

bool Document::UVEditorPickVertex(float u, float v, int op, float tolerance) {
  Object* obj = ActiveObject();
  if (!obj) return false;
  EnsureLayerSync(obj->mesh);
  const Mesh& mesh = obj->mesh;
  if (mesh.cornerUV.size() != mesh.CornerCount() || mesh.faces.empty()) return false;
  const Vec2 point{u, v};
  const float tol2 = tolerance * tolerance;
  int bestCorner = -1;
  float bestDist2 = tol2;
  size_t cornerIdx = 0;
  for (int f = 0; f < mesh.FaceCount(); ++f) {
    const Face& face = mesh.faces[static_cast<size_t>(f)];
    const size_t base = CornerOffset(mesh, f);
    for (size_t k = 0; k < face.v.size(); ++k, ++cornerIdx) {
      const Vec2& p = mesh.cornerUV[base + k];
      const float dx = p.x - point.x;
      const float dy = p.y - point.y;
      const float d2 = dx * dx + dy * dy;
      if (d2 < bestDist2) {
        bestDist2 = d2;
        bestCorner = static_cast<int>(cornerIdx);
      }
    }
  }
  if (bestCorner < 0) return false;
  const int vtx = mesh.faces[static_cast<size_t>(bestCorner / 1)].v[static_cast<size_t>(bestCorner % 1)];
  // Encontra o índice do vértice da malha para este canto UV.
  size_t faceIdx = 0;
  size_t cornerInFace = 0;
  size_t acc = 0;
  for (int f = 0; f < mesh.FaceCount(); ++f) {
    const size_t n = mesh.faces[static_cast<size_t>(f)].v.size();
    if (acc + n > static_cast<size_t>(bestCorner)) {
      faceIdx = static_cast<size_t>(f);
      cornerInFace = static_cast<size_t>(bestCorner - acc);
      break;
    }
    acc += n;
  }
  const int vert = mesh.faces[faceIdx].v[cornerInFace];
  // Seleciona todos os cantos UV que compartilham este vértice (mesmo vértice, múltiplos cantos).
  std::vector<uint8_t> vertSel(static_cast<size_t>(mesh.VertexCount()), 0);
  vertSel[static_cast<size_t>(vert)] = 1;
  for (size_t i = 0; i < mesh.CornerCount(); ++i) {
    size_t ci = 0;
    acc = 0;
    for (int f = 0; f < mesh.FaceCount(); ++f) {
      const size_t n = mesh.faces[static_cast<size_t>(f)].v.size();
      if (acc + n > i) {
        const int v2 = mesh.faces[static_cast<size_t>(f)].v[static_cast<size_t>(i - acc)];
        if (vertSel[static_cast<size_t>(v2)]) state.sel.verts[static_cast<size_t>(i)] = 1;
        break;
      }
      acc += n;
    }
  }
  PushUndo(state, "Selecionar vértice UV");
  return true;
}

bool Document::UVEditorBoxSelectVertex(float u0, float v0, float u1, float v1, int op) {
  Object* obj = ActiveObject();
  if (!obj) return false;
  EnsureLayerSync(obj->mesh);
  const Mesh& mesh = obj->mesh;
  if (mesh.cornerUV.size() != mesh.CornerCount() || mesh.faces.empty()) return false;
  const float minU = std::min(u0, u1);
  const float maxU = std::max(u0, u1);
  const float minV = std::min(v0, v1);
  const float maxV = std::max(v0, v1);
  if (op == 0) state.sel.verts.assign(static_cast<size_t>(mesh.VertexCount()), 0);
  size_t cornerIdx = 0;
  for (int f = 0; f < mesh.FaceCount(); ++f) {
    const Face& face = mesh.faces[static_cast<size_t>(f)];
    const size_t base = CornerOffset(mesh, f);
    for (size_t k = 0; k < face.v.size(); ++k, ++cornerIdx) {
      const Vec2& p = mesh.cornerUV[base + k];
      if (p.x >= minU && p.x <= maxU && p.y >= minV && p.y <= maxV) {
        state.sel.verts[static_cast<size_t>(face.v[static_cast<size_t>(k)])] = 1;
      }
    }
  }
  PushUndo(state, "Selecionar vértices UV");
  return true;
}

bool Document::UVEditorPickEdge(float u, float v, int /*op*/, float tolerance) {
  Object* obj = ActiveObject();
  if (!obj) return false;
  EnsureLayerSync(obj->mesh);
  const Mesh& mesh = obj->mesh;
  if (mesh.cornerUV.size() != mesh.CornerCount() || mesh.faces.empty()) return false;
  const Vec2 point{u, v};
  const float tol2 = tolerance * tolerance;
  // Constrói arestas únicas da malha.
  struct EdgeKey { int a, b; };
  std::vector<EdgeKey> edges;
  for (int f = 0; f < mesh.FaceCount(); ++f) {
    const Face& face = mesh.faces[static_cast<size_t>(f)];
    const size_t n = face.v.size();
    for (size_t i = 0; i < n; ++i) {
      int a = face.v[static_cast<size_t>(i)];
      int b = face.v[static_cast<size_t>((i + 1) % n)];
      if (a > b) std::swap(a, b);
      edges.push_back({a, b});
    }
  }
  std::sort(edges.begin(), edges.end(), [](const EdgeKey& x, const EdgeKey& y) {
    return x.a < y.a || (x.a == y.a && x.b < y.b);
  });
  edges.erase(std::unique(edges.begin(), edges.end(), [](const EdgeKey& x, const EdgeKey& y) {
    return x.a == y.a && x.b == y.b;
  }), edges.end());
  int bestEdge = -1;
  float bestDist2 = tol2;
  // Para cada aresta única, encontra o ponto mais próximo no espaço UV.
  for (const EdgeKey& ek : edges) {
    // Encontra cantos UV desta aresta (mesma face, vértices adjacentes).
    for (int f = 0; f < mesh.FaceCount(); ++f) {
      const Face& face = mesh.faces[static_cast<size_t>(f)];
      const size_t n = face.v.size();
      for (size_t i = 0; i < n; ++i) {
        if (face.v[static_cast<size_t>(i)] == ek.a && face.v[static_cast<size_t>((i + 1) % n)] == ek.b) {
          const Vec2& p0 = mesh.cornerUV[CornerOffset(mesh, f) + i];
          const Vec2& p1 = mesh.cornerUV[CornerOffset(mesh, f) + (i + 1) % n];
          // Distância do ponto ao segmento UV.
          const Vec2 d = p1 - p0;
          const float dd = d.x * d.x + d.y * d.y;
          const float t = dd > 1.0e-10f ? std::max(0.0f, std::min(1.0f, ((point.x - p0.x) * d.x + (point.y - p0.y) * d.y) / dd)) : 0.0f;
          const Vec2 closest = p0 + d * t;
          const float dx = closest.x - point.x;
          const float dy = closest.y - point.y;
          const float dist2 = dx * dx + dy * dy;
          if (dist2 < bestDist2) {
            bestDist2 = dist2;
            bestEdge = static_cast<int>(edges.size()) - 1;
          }
          break;
        }
      }
    }
  }
  if (bestEdge < 0) return false;
  state.sel.edges.insert(EdgeKey(edges[bestEdge].a, edges[bestEdge].b).a < 0 ? 0 : static_cast<uint64_t>(edges[bestEdge].a) << 32 | static_cast<uint64_t>(edges[bestEdge].b));
  PushUndo(state, "Selecionar aresta UV");
  return true;
}

bool Document::UVEditorBoxSelectEdge(float u0, float v0, float u1, float v1, int op) {
  Object* obj = ActiveObject();
  if (!obj) return false;
  EnsureLayerSync(obj->mesh);
  const Mesh& mesh = obj->mesh;
  if (mesh.cornerUV.size() != mesh.CornerCount() || mesh.faces.empty()) return false;
  const float minU = std::min(u0, u1);
  const float maxU = std::max(u0, u1);
  const float minV = std::min(v0, v1);
  const float maxV = std::max(v0, v1);
  if (op == 0) state.sel.edges.clear();
  struct EdgeKey { int a, b; };
  for (int f = 0; f < mesh.FaceCount(); ++f) {
    const Face& face = mesh.faces[static_cast<size_t>(f)];
    const size_t n = face.v.size();
    const size_t base = CornerOffset(mesh, f);
    for (size_t i = 0; i < n; ++i) {
      const Vec2& p0 = mesh.cornerUV[base + i];
      const Vec2& p1 = mesh.cornerUV[base + (i + 1) % n];
      const bool p0In = p0.x >= minU && p0.x <= maxU && p0.y >= minV && p0.y <= maxV;
      const bool p1In = p1.x >= minU && p1.x <= maxU && p1.y >= minV && p1.y <= maxV;
      if (p0In || p1In) {
        int a = face.v[static_cast<size_t>(i)];
        int b = face.v[static_cast<size_t>((i + 1) % n)];
        if (a > b) std::swap(a, b);
        state.sel.edges.insert(static_cast<uint64_t>(a) << 32 | static_cast<uint64_t>(b));
      }
    }
  }
  PushUndo(state, "Selecionar arestas UV");
  return true;
}

bool Document::UVEditorPickIsland(float u, float v, int op) {
  Object* obj = ActiveObject();
  if (!obj) return false;
  EnsureLayerSync(obj->mesh);
  const Mesh& mesh = obj->mesh;
  if (mesh.cornerUV.size() != mesh.CornerCount() || mesh.faces.empty()) return false;
  const Vec2 point{u, v};
  const int face = UVPickFace(mesh, point, 0.02f);
  if (face < 0) {
    if (op == 0) {
      state.sel.faces.assign(static_cast<size_t>(mesh.FaceCount()), 0);
      PushUndo(state, "Selecionar ilha UV");
      return true;
    }
    return false;
  }
  const UVIslandSet islands = ComputeUVIslands(mesh);
  const int island = islands.faceIsland[static_cast<size_t>(face)];
  if (island < 0 || island >= islands.count) return false;
  if (op == 0) state.sel.faces.assign(static_cast<size_t>(mesh.FaceCount()), 0);
  for (int f : islands.islands[static_cast<size_t>(island)]) {
    state.sel.faces[static_cast<size_t>(f)] = 1;
  }
  PushUndo(state, "Selecionar ilha UV");
  return true;
}

std::vector<Document::UvIslandInfo> Document::UvIslandStats() const {
  std::vector<UvIslandInfo> result;
  const Object* obj = ActiveObject();
  if (!obj) return result;
  const Mesh& mesh = obj->mesh;
  if (mesh.cornerUV.size() != mesh.CornerCount() || mesh.faces.empty()) return result;
  const UVIslandSet islands = ComputeUVIslands(mesh);
  const UVFaceMetrics metrics = MeasureUV(mesh, true);
  result.reserve(islands.count);
  for (int i = 0; i < islands.count; ++i) {
    UvIslandInfo info;
    info.faceCount = static_cast<int>(islands.islands[static_cast<size_t>(i)].size());
    float uvArea = 0.0f;
    float area3D = 0.0f;
    float maxStretch = 0.0f;
    bool anyOverlap = false;
    for (int f : islands.islands[static_cast<size_t>(i)]) {
      const Face& face = mesh.faces[static_cast<size_t>(f)];
      const size_t base = CornerOffset(mesh, f);
      std::vector<Vec2> pts;
      for (size_t k = 0; k < face.v.size(); ++k) pts.push_back(mesh.cornerUV[base + k]);
      uvArea += std::fabs(SignedArea2DLocal(pts));
      area3D += FaceArea(mesh, f);
      maxStretch = std::max(maxStretch, metrics.stretch[static_cast<size_t>(f)]);
      if (metrics.overlap[static_cast<size_t>(f)]) anyOverlap = true;
    }
    info.uvArea = uvArea;
    info.area3D = area3D;
    info.stretch = maxStretch;
    info.overlap = anyOverlap;
    result.push_back(info);
  }
  return result;
}

bool Document::ExportUVLayoutToFile(const std::string& path, bool png, int size, float lineWidth,
                                    bool transparent) {
  const Object* obj = ActiveObject();
  if (!obj) return false;
  if (obj->mesh.faces.empty()) return false;
  return ExportUVLayout(obj->mesh, path, png, size, lineWidth, transparent);
}

std::vector<uint8_t> Document::BuildUVEditorData() const {
  std::vector<uint8_t> out;
  const Object* obj = ActiveObject();
  std::array<int32_t, 8> header{0, 0, 0, 0, 0, 0, 0, 0};
  std::vector<int32_t> faceStart;
  std::vector<int32_t> faceLen;
  std::vector<int32_t> faceIsland;
  std::vector<float> uvs;
  std::vector<float> stretch;
  std::vector<uint8_t> overlap;
  std::vector<uint8_t> selected;
  // Novos dados para seleção de vértices e arestas UV no editor 2D.
  std::vector<float> uvVerts;
  std::vector<uint8_t> uvVertSelected;
  std::vector<int32_t> uvEdges;
  std::vector<uint8_t> uvEdgeSelected;
  if (obj) {
    const Mesh& mesh = obj->mesh;
    const int faceCount = mesh.FaceCount();
    const size_t corners = mesh.CornerCount();
    const bool hasUV = mesh.cornerUV.size() == corners && faceCount > 0;
    UVIslandSet islands;
    UVFaceMetrics metrics;
    if (hasUV) {
      islands = ComputeUVIslands(mesh);
      metrics = MeasureUV(mesh, true);
      uvs.resize(corners * 2);
      uvVerts.resize(corners * 2);
      uvVertSelected.assign(static_cast<size_t>(corners), 0);
      for (size_t i = 0; i < corners; ++i) {
        uvs[i * 2] = mesh.cornerUV[i].x;
        uvs[i * 2 + 1] = mesh.cornerUV[i].y;
        uvVerts[i * 2] = mesh.cornerUV[i].x;
        uvVerts[i * 2 + 1] = mesh.cornerUV[i].y;
      }
      // Marca cantos UV selecionados com base na seleção de vértices da malha.
      size_t cornerIdx = 0;
      for (int f = 0; f < faceCount; ++f) {
        const Face& face = mesh.faces[static_cast<size_t>(f)];
        for (size_t i = 0; i < face.v.size(); ++i, ++cornerIdx) {
          const int v = face.v[static_cast<size_t>(i)];
          if (v >= 0 && v < static_cast<int>(state.sel.verts.size()) && state.sel.verts[static_cast<size_t>(v)]) {
            uvVertSelected[static_cast<size_t>(cornerIdx)] = 1;
          }
        }
      }
    }
    faceStart.resize(static_cast<size_t>(faceCount));
    faceLen.resize(static_cast<size_t>(faceCount));
    faceIsland.assign(static_cast<size_t>(faceCount), -1);
    stretch.assign(static_cast<size_t>(faceCount), 0.0f);
    overlap.assign(static_cast<size_t>(faceCount), 0);
    selected.assign(static_cast<size_t>(faceCount), 0);
    size_t offset = 0;
    for (int f = 0; f < faceCount; ++f) {
      const size_t n = mesh.faces[static_cast<size_t>(f)].v.size();
      faceStart[static_cast<size_t>(f)] = static_cast<int32_t>(offset);
      faceLen[static_cast<size_t>(f)] = static_cast<int32_t>(n);
      offset += n;
      if (hasUV) {
        faceIsland[static_cast<size_t>(f)] = islands.faceIsland[static_cast<size_t>(f)];
        stretch[static_cast<size_t>(f)] = metrics.stretch[static_cast<size_t>(f)];
        overlap[static_cast<size_t>(f)] = metrics.overlap[static_cast<size_t>(f)];
      }
      if (f < static_cast<int>(state.sel.faces.size()) && state.sel.faces[static_cast<size_t>(f)]) {
        selected[static_cast<size_t>(f)] = 1;
      }
    }
    // Constrói arestas UV a partir das arestas da malha.
    if (hasUV) {
      // Coleta arestas únicas da malha (pares de vértices ordenados).
      std::vector<std::pair<int,int>> rawEdges;
      for (int f = 0; f < faceCount; ++f) {
        const Face& face = mesh.faces[static_cast<size_t>(f)];
        const size_t n = face.v.size();
        for (size_t i = 0; i < n; ++i) {
          int a = face.v[static_cast<size_t>(i)];
          int b = face.v[static_cast<size_t>((i + 1) % n)];
          if (a > b) std::swap(a, b);
          rawEdges.push_back({a, b});
        }
      }
      std::sort(rawEdges.begin(), rawEdges.end());
      rawEdges.erase(std::unique(rawEdges.begin(), rawEdges.end()), rawEdges.end());
      for (int f = 0; f < faceCount; ++f) {
        const Face& face = mesh.faces[static_cast<size_t>(f)];
        const size_t n = face.v.size();
        for (size_t i = 0; i < n; ++i) {
          int a = face.v[static_cast<size_t>(i)];
          int b = face.v[static_cast<size_t>((i + 1) % n)];
          if (a > b) std::swap(a, b);
          rawEdges.push_back({a, b});
        }
      }
      // Mapeia cada aresta para um par de índices de canto UV (índice global).
      for (const auto& ek : rawEdges) {
        for (int f = 0; f < faceCount; ++f) {
          const Face& face = mesh.faces[static_cast<size_t>(f)];
          const size_t n = face.v.size();
          int ca = -1, cb = -1;
          for (size_t i = 0; i < n; ++i) {
            if (face.v[static_cast<size_t>(i)] == ek.first) ca = static_cast<int>(faceStart[static_cast<size_t>(f)] + i);
            if (face.v[static_cast<size_t>(i)] == ek.second) cb = static_cast<int>(faceStart[static_cast<size_t>(f)] + i);
          }
          if (ca >= 0 && cb >= 0) {
            uvEdges.push_back(static_cast<int32_t>(ca));
            uvEdges.push_back(static_cast<int32_t>(cb));
            uvEdgeSelected.push_back((uvVertSelected[static_cast<size_t>(ca)] && uvVertSelected[static_cast<size_t>(cb)]) ? 1 : 0);
            break;
          }
        }
      }
    }
    header[0] = faceCount;
    header[1] = static_cast<int32_t>(corners);
    header[2] = static_cast<int32_t>(mesh.uvLayers.size());
    header[3] = mesh.activeUVLayer;
    header[4] = CountSeamEdges(mesh);
    header[5] = islands.count;
    header[6] = hasUV ? 1 : 0;
    header[7] = metrics.medianDensity > 1.0e-10f ? static_cast<int32_t>(std::lround(1.0f / metrics.medianDensity)) : 0;
  }
  auto appendPod = [&](const auto& container) {
    if (container.empty()) return;
    const size_t bytes = container.size() * sizeof(container[0]);
    const size_t old = out.size();
    out.resize(old + bytes);
    std::memcpy(out.data() + old, container.data(), bytes);
  };
  appendPod(header);
  appendPod(faceStart);
  appendPod(faceLen);
  appendPod(faceIsland);
  appendPod(uvs);
  appendPod(stretch);
  if (!overlap.empty()) {
    out.insert(out.end(), overlap.begin(), overlap.end());
    out.insert(out.end(), selected.begin(), selected.end());
  }
  // Novos dados: vértices e arestas UV.
  appendPod(uvVerts);
  if (!uvVertSelected.empty()) {
    out.insert(out.end(), uvVertSelected.begin(), uvVertSelected.end());
  }
  appendPod(uvEdges);
  if (!uvEdgeSelected.empty()) {
    out.insert(out.end(), uvEdgeSelected.begin(), uvEdgeSelected.end());
  }
  while (out.size() % 4 != 0) out.push_back(0);
  return out;
}

}  // namespace caligo
