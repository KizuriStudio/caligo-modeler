#include "caligo/scene.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

#include "caligo/uv.hpp"

namespace caligo {

namespace {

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
      for (size_t i = 0; i < corners; ++i) {
        uvs[i * 2] = mesh.cornerUV[i].x;
        uvs[i * 2 + 1] = mesh.cornerUV[i].y;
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
  while (out.size() % 4 != 0) out.push_back(0);
  return out;
}

}  // namespace caligo
