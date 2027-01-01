#include "caligo/scene.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <new>
#include <queue>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

#include "caligo/material.hpp"
#include "caligo/paint.hpp"
#include "caligo/uv.hpp"
#include "io_internal.hpp"

namespace caligo {

namespace {

std::string JsonEscape(const std::string& text) {
  std::string out;
  out.reserve(text.size() + 8);
  for (unsigned char c : text) {
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
        if (c < 0x20) {
          char buf[8];
          std::snprintf(buf, sizeof(buf), "\\u%04x", c);
          out += buf;
        } else {
          out += static_cast<char>(c);
        }
    }
  }
  return out;
}

std::string FormatFloat(float v, int decimals = 3) {
  char buf[64];
  std::snprintf(buf, sizeof(buf), "%.*f", decimals, static_cast<double>(v));
  return buf;
}

float DistancePointSegment2D(float px, float py, float ax, float ay, float bx, float by, float* outT) {
  const float vx = bx - ax;
  const float vy = by - ay;
  const float len2 = vx * vx + vy * vy;
  float t = 0.0f;
  if (len2 > 1.0e-9f) t = Clamp(((px - ax) * vx + (py - ay) * vy) / len2, 0.0f, 1.0f);
  const float cx = ax + vx * t;
  const float cy = ay + vy * t;
  if (outT) *outT = t;
  return std::sqrt((px - cx) * (px - cx) + (py - cy) * (py - cy));
}

std::string UniqueName(const std::vector<Object>& objects, const std::string& base) {
  bool exists = false;
  for (const Object& o : objects) {
    if (o.name == base) {
      exists = true;
      break;
    }
  }
  if (!exists) return base;
  for (int n = 2; n < 10000; ++n) {
    const std::string candidate = base + " " + std::to_string(n);
    bool used = false;
    for (const Object& o : objects) {
      if (o.name == candidate) {
        used = true;
        break;
      }
    }
    if (!used) return candidate;
  }
  return base;
}

Quat QuatFromEulerDeg(float xDeg, float yDeg, float zDeg) {
  const Vec3 euler{xDeg * kPi / 180.0f, yDeg * kPi / 180.0f, zDeg * kPi / 180.0f};
  const Quat qx = QuatFromAxisAngle({1.0f, 0.0f, 0.0f}, euler.x);
  const Quat qy = QuatFromAxisAngle({0.0f, 1.0f, 0.0f}, euler.y);
  const Quat qz = QuatFromAxisAngle({0.0f, 0.0f, 1.0f}, euler.z);
  return QuatNormalize(QuatMultiply(qz, QuatMultiply(qy, qx)));
}

Vec3 QuatToEulerDeg(const Quat& qIn) {
  const Quat q = QuatNormalize(qIn);
  const float xx = q.x * q.x;
  const float yy = q.y * q.y;
  const float zz = q.z * q.z;
  const float xy = q.x * q.y;
  const float xz = q.x * q.z;
  const float yz = q.y * q.z;
  const float wx = q.w * q.x;
  const float wy = q.w * q.y;
  const float wz = q.w * q.z;
  const float r00 = 1.0f - 2.0f * (yy + zz);
  const float r10 = 2.0f * (xy + wz);
  const float r11 = 1.0f - 2.0f * (xx + zz);
  const float r12 = 2.0f * (yz - wx);
  const float r20 = 2.0f * (xz - wy);
  const float r21 = 2.0f * (yz + wx);
  const float r22 = 1.0f - 2.0f * (xx + yy);
  const float sy = Clamp(-r20, -1.0f, 1.0f);
  float x = 0.0f;
  float y = std::asin(sy);
  float z = 0.0f;
  if (std::fabs(sy) < 0.99999f) {
    x = std::atan2(r21, r22);
    z = std::atan2(r10, r00);
  } else {
    x = std::atan2(-r12, r11);
    z = 0.0f;
  }
  const float k = 180.0f / kPi;
  return {x * k, y * k, z * k};
}

float SnapStep(float value, float step) {
  if (step <= 0.0f) return value;
  return std::round(value / step) * step;
}

float PropWeight(float distance, float radius) {
  if (radius <= 1.0e-6f) return 0.0f;
  const float t = Clamp(1.0f - distance / radius, 0.0f, 1.0f);
  return t * t * (3.0f - 2.0f * t);
}

}  // namespace

Vec3 Camera::Eye() const {
  const float cp = std::cos(pitch);
  return target + Vec3(std::cos(yaw) * cp, std::sin(pitch), std::sin(yaw) * cp) * distance;
}

Vec3 Camera::Forward() const { return Normalize(target - Eye()); }

Vec3 Camera::Right() const { return Normalize(Cross(Forward(), Vec3{0.0f, 1.0f, 0.0f})); }

Vec3 Camera::Up() const { return Cross(Right(), Forward()); }

Mat4 Camera::View() const { return Mat4LookAt(Eye(), target, {0.0f, 1.0f, 0.0f}); }

Mat4 Camera::Proj(float aspect) const {
  if (ortho) {
    const float hh = distance * std::tan(fovDeg * kPi / 360.0f);
    const float hw = hh * aspect;
    return Mat4Ortho(-hw, hw, -hh, hh, 0.01f, 4000.0f);
  }
  return Mat4Perspective(fovDeg * kPi / 180.0f, aspect, 0.02f, 2000.0f);
}

std::vector<Light> DefaultLights() {
  std::vector<Light> lights;
  Light key;
  key.name = "Luz principal";
  key.type = LightType::Sun;
  key.position = {1.6f, 2.8f, 1.8f};
  key.direction = Normalize({-0.45f, -0.82f, -0.55f});
  key.color = {1.0f, 0.98f, 0.95f};
  key.intensity = 0.85f;
  lights.push_back(key);

  Light fill;
  fill.name = "Luz de preenchimento";
  fill.type = LightType::Sun;
  fill.position = {-2.2f, 1.6f, -1.8f};
  fill.direction = Normalize({0.70f, -0.30f, 0.45f});
  fill.color = {0.72f, 0.80f, 0.94f};
  fill.intensity = 0.30f;
  lights.push_back(fill);

  Light rim;
  rim.name = "Luz de recorte";
  rim.type = LightType::Sun;
  rim.position = {0.0f, -1.5f, 2.2f};
  rim.direction = Normalize({0.20f, 0.55f, -0.70f});
  rim.color = {0.66f, 0.78f, 1.0f};
  rim.intensity = 0.22f;
  lights.push_back(rim);
  return lights;
}

Camera DefaultSceneCamera() {
  Camera cam;
  cam.target = {0.0f, 0.55f, 0.0f};
  cam.yaw = 0.65f;
  cam.pitch = 0.42f;
  cam.distance = 4.6f;
  cam.fovDeg = 42.0f;
  cam.ortho = false;
  return cam;
}

Mat4 ObjectLocalMatrix(const Object& object) {
  const Vec3 c0 = QuatRotate(object.rotation, {object.scale.x, 0.0f, 0.0f});
  const Vec3 c1 = QuatRotate(object.rotation, {0.0f, object.scale.y, 0.0f});
  const Vec3 c2 = QuatRotate(object.rotation, {0.0f, 0.0f, object.scale.z});
  Mat4 m;
  m.m[0] = c0.x; m.m[1] = c0.y; m.m[2] = c0.z; m.m[3] = 0.0f;
  m.m[4] = c1.x; m.m[5] = c1.y; m.m[6] = c1.z; m.m[7] = 0.0f;
  m.m[8] = c2.x; m.m[9] = c2.y; m.m[10] = c2.z; m.m[11] = 0.0f;
  m.m[12] = object.position.x; m.m[13] = object.position.y; m.m[14] = object.position.z; m.m[15] = 1.0f;
  return m;
}

Mat4 ObjectWorldMatrix(const Object& object, const std::vector<Object>& objects, int* depth) {
  const int level = depth ? *depth : 0;
  if (level > 64) return ObjectLocalMatrix(object);
  int nextDepth = level + 1;
  if (object.parent >= 0 && object.parent < static_cast<int>(objects.size())) {
    const Object& parent = objects[static_cast<size_t>(object.parent)];
    if (&parent != &object) {
      const Mat4 parentWorld = ObjectWorldMatrix(parent, objects, &nextDepth);
      return Mat4Multiply(parentWorld, ObjectLocalMatrix(object));
    }
    if (!depth) {
      // Self parent from imported or malformed data is ignored.
      return ObjectLocalMatrix(object);
    }
  }
  return ObjectLocalMatrix(object);
}

bool ObjectEffectivelyVisible(const Object& object, const std::vector<Object>& objects,
                              const std::vector<Collection>& collections) {
  if (!object.visible) return false;
  if (!collections.empty()) {
    const int c = ClampInt(object.collection, 0, static_cast<int>(collections.size()) - 1);
    if (!collections[static_cast<size_t>(c)].visible) return false;
  }
  int parent = object.parent;
  int guard = 0;
  const Object* current = &object;
  while (parent >= 0 && parent < static_cast<int>(objects.size()) && guard < 64) {
    if (current == &objects[static_cast<size_t>(parent)]) break;
    current = &objects[static_cast<size_t>(parent)];
    if (!current->visible) return false;
    const int c = ClampInt(current->collection, 0, collections.empty() ? 0 : static_cast<int>(collections.size()) - 1);
    if (!collections.empty() && !collections[static_cast<size_t>(c)].visible) return false;
    parent = current->parent;
    ++guard;
  }
  return true;
}

Document::Document() { NewDocument(); }

namespace {

int CountEdgesFast(const Mesh& mesh) {
  const int nf = mesh.FaceCount();
  if (nf <= 0) return 0;
  if (nf <= 150000) return static_cast<int>(BuildTopology(mesh).edges.size());
  // Counting exact edges on a mesh with hundreds of thousands of faces needs a multi million
  // entry sort, so large meshes report the closed triangle estimate instead.
  if (nf > 200000) return nf * 3 / 2;
  size_t total = 0;
  for (const Face& f : mesh.faces) total += f.v.size();
  std::vector<uint64_t> keys;
  keys.reserve(total);
  const int nv = mesh.VertexCount();
  for (const Face& f : mesh.faces) {
    const int n = static_cast<int>(f.v.size());
    for (int i = 0; i < n; ++i) {
      const int a = f.v[i];
      const int b = f.v[(i + 1) % n];
      if (a == b || a < 0 || b < 0 || a >= nv || b >= nv) continue;
      keys.push_back(EdgeKey(a, b));
    }
  }
  std::sort(keys.begin(), keys.end());
  keys.erase(std::unique(keys.begin(), keys.end()), keys.end());
  return static_cast<int>(keys.size());
}

}  // namespace

void Document::NewDocument() {
  state = DocumentState{};
  Object cube;
  cube.name = "Cubo";
  cube.mesh = MakeBox(1.0f, 1.0f, 1.0f);
  cube.material.color = {0.78f, 0.78f, 0.78f};
  state.objects.push_back(std::move(cube));
  state.active = 0;
  state.mode = SelectionMode::Object;
  state.sel.Resize(state.objects[0].mesh);
  camera = Camera{};
  state.lights = DefaultLights();
  state.activeLight = -1;
  state.sceneCamera = DefaultSceneCamera();
  name = "Sem t\u00edtulo";
  modifierPresets.clear();
  undoStack.clear();
  redoStack.clear();
  session = TransformSession{};
  ResetPaintState();
  sculptMode = false;
  sculptCursorVisible = false;
  ClearSculptStroke();
  sculptAccel = SculptAccel{};
  sculptAccelReady = false;
  sculptAccelObject = -1;
  sculptAccelVertexCount = -1;
  sculptAccelFaceCount = -1;
  snapEnabled = false;
  proportionalEditing = false;
  proportionalRadius = 1.0f;
  cursor3D = {0.0f, 0.0f, 0.0f};
  pivotMode = 0;
  snapTargets = 0;
  snapIncrement = 0.25f;
  snapRotationDeg = 15.0f;
  axisLock = 0;
  mirrorAxis = 0;
  knifeActive = false;
  knifeScreen.clear();
  knifeWorld.clear();
  lastOp = LastOperation{};
  revision = 0;
  lastError.clear();
  InvalidateStatsCache();
  FrameAll();
}

void Document::SetName(const std::string& newName) {
  std::string trimmed = newName;
  while (!trimmed.empty() && (trimmed.front() == ' ' || trimmed.front() == '\t')) trimmed.erase(trimmed.begin());
  while (!trimmed.empty() && (trimmed.back() == ' ' || trimmed.back() == '\t')) trimmed.pop_back();
  if (name != (trimmed.empty() ? std::string("Sem t\u00edtulo") : trimmed)) ++revision;
  name = trimmed.empty() ? std::string("Sem t\u00edtulo") : trimmed;
}

Object* Document::ActiveObject() {
  if (state.active < 0 || state.active >= static_cast<int>(state.objects.size())) return nullptr;
  return &state.objects[state.active];
}

const Object* Document::ActiveObject() const {
  if (state.active < 0 || state.active >= static_cast<int>(state.objects.size())) return nullptr;
  return &state.objects[state.active];
}

bool Document::ActiveVisible() const {
  const Object* obj = ActiveObject();
  return obj && ObjectIsVisible(state.active);
}

size_t Document::EstimateMemoryBytes(const DocumentState& st) {
  size_t bytes = st.objects.capacity() * sizeof(Object);
  for (const Object& o : st.objects) {
    bytes += o.mesh.positions.capacity() * sizeof(Vec3) + 64;
    bytes += o.mesh.faces.capacity() * sizeof(Face);
    // Approximate the per-face vertex storage without walking every face; this
    // keeps memory estimates cheap even on million triangle meshes.
    bytes += o.mesh.faces.size() * 24;
    bytes += o.mesh.mask.capacity() * sizeof(float);
    bytes += o.mesh.morphWeights.capacity() * sizeof(float);
    for (const MorphTarget& target : o.mesh.morphTargets) {
      bytes += target.name.capacity() + target.positionDeltas.capacity() * sizeof(Vec3) +
               target.normalDeltas.capacity() * sizeof(Vec3) + 32;
    }
    bytes += o.mesh.cornerUV.capacity() * sizeof(Vec2);
    bytes += o.mesh.cornerColor.capacity() * sizeof(Vec4);
    bytes += o.mesh.cornerNormal.capacity() * sizeof(Vec3);
    bytes += o.mesh.faceMaterial.capacity() * sizeof(uint16_t);
    bytes += o.mesh.edgeAttributes.capacity() * sizeof(EdgeAttribute);
    for (const VertexGroup& g : o.mesh.vertexGroups) bytes += g.weights.capacity() * sizeof(float) + g.name.capacity() + 32;
    for (const UVLayer& layer : o.mesh.uvLayers) bytes += layer.uv.capacity() * sizeof(Vec2) + layer.name.capacity() + 32;
    bytes += o.modifiers.capacity() * sizeof(Modifier);
    bytes += o.extraMaterials.capacity() * sizeof(Material);
    bytes += o.armatureBindingData.skinJointOrder.capacity() * sizeof(int) +
             o.armatureBindingData.inverseBind.capacity() * sizeof(Mat4);
    bytes += o.armature.nodes.capacity() * sizeof(RigNode);
    for (const RigNode& node : o.armature.nodes) bytes += node.name.capacity() + 32;
    bytes += o.armature.actions.capacity() * sizeof(AnimationAction);
    for (const AnimationAction& action : o.armature.actions) {
      bytes += action.name.capacity() + action.tracks.capacity() * sizeof(AnimationTrack);
      for (const AnimationTrack& track : action.tracks) {
        bytes += track.keys.capacity() * sizeof(AnimationKey);
        for (const AnimationKey& key : track.keys) bytes += key.weights.capacity() * sizeof(float);
      }
    }
  }
  for (const ImageAsset& img : st.images) bytes += img.bytes.capacity() + img.name.capacity() + 48;
  bytes += st.collections.capacity() * sizeof(Collection);
  bytes += st.sel.verts.capacity() + st.sel.faces.capacity() + st.sel.edges.size() * 32 + 96;
  bytes += st.lights.capacity() * sizeof(Light);
  return bytes;
}

size_t Document::EstimateStateBytes() const { return EstimateMemoryBytes(state); }

void Document::InvalidateStatsCache() const {
  statsCached = false;
  statsSig = 0;
  dimsCached = false;
}

namespace {

size_t UndoEntryBytes(const UndoEntry& entry) {
  if (entry.vertexDelta) {
    return entry.verts.capacity() * sizeof(int) + entry.beforePositions.capacity() * sizeof(Vec3) +
           entry.afterPositions.capacity() * sizeof(Vec3) + entry.beforeMask.capacity() * sizeof(float) +
           entry.afterMask.capacity() * sizeof(float) + 64;
  }
  return Document::EstimateMemoryBytes(entry.state);
}

void ApplyUndoEntryToMesh(const UndoEntry& entry, std::vector<Object>& objects, bool useBefore) {
  if (!entry.vertexDelta || entry.objectIndex < 0 || entry.objectIndex >= static_cast<int>(objects.size())) return;
  Object& object = objects[static_cast<size_t>(entry.objectIndex)];
  Mesh& mesh = object.mesh;
  const std::vector<Vec3>& positions = useBefore ? entry.beforePositions : entry.afterPositions;
  const size_t count = std::min(entry.verts.size(), positions.size());
  for (size_t i = 0; i < count; ++i) {
    const int v = entry.verts[i];
    if (v >= 0 && v < mesh.VertexCount()) mesh.positions[static_cast<size_t>(v)] = positions[i];
  }
  if (entry.hasMask) {
    const std::vector<float>& maskValues = useBefore ? entry.beforeMask : entry.afterMask;
    if (maskValues.size() == entry.verts.size() && !entry.verts.empty()) {
      if (mesh.mask.size() != mesh.positions.size()) mesh.mask.resize(mesh.positions.size(), 0.0f);
      for (size_t i = 0; i < entry.verts.size(); ++i) {
        const int v = entry.verts[i];
        if (v >= 0 && v < mesh.VertexCount()) mesh.mask[static_cast<size_t>(v)] = maskValues[i];
      }
    }
  }
}

}  // namespace

void Document::TrimUndoStacks() {
  // Keep the history bounded in both step count and memory so heavy meshes do not
  // accumulate copies until the process runs out of memory.
  constexpr size_t kMaxUndoBytes = 160ull * 1024ull * 1024ull;
  constexpr size_t kMaxStackEntries = 64;
  size_t total = 0;
  for (const UndoEntry& entry : undoStack) total += UndoEntryBytes(entry);
  while (undoStack.size() > 1 && (undoStack.size() > kMaxStackEntries || total > kMaxUndoBytes)) {
    total -= UndoEntryBytes(undoStack.front());
    undoStack.erase(undoStack.begin());
  }
  total = 0;
  for (const UndoEntry& entry : redoStack) total += UndoEntryBytes(entry);
  while (redoStack.size() > 1 && (redoStack.size() > kMaxStackEntries || total > kMaxUndoBytes)) {
    total -= UndoEntryBytes(redoStack.front());
    redoStack.erase(redoStack.begin());
  }
}

void Document::PushUndo(const DocumentState& before, const std::string& label) {
  if (label.rfind("Subdividir multirres", 0) != 0) ResetMultiresCache();
  UndoEntry entry;
  entry.state = before;
  entry.label = label;
  undoStack.push_back(std::move(entry));
  redoStack.clear();
  TrimUndoStacks();
  InvalidateEvaluation();
  InvalidateStatsCache();
  ++revision;
}

bool Document::Undo() {
  lastOp.valid = false;
  if (undoStack.empty()) return false;
  UndoEntry entry = std::move(undoStack.back());
  undoStack.pop_back();
  if (entry.vertexDelta) {
    ApplyUndoEntryToMesh(entry, state.objects, true);
    if (sculptAccelReady && entry.objectIndex == state.active && state.active >= 0 &&
        state.active < static_cast<int>(state.objects.size())) {
      RefitSculptAccel(state.objects[static_cast<size_t>(state.active)].mesh, sculptAccel, entry.verts);
    }
    redoStack.push_back(std::move(entry));
  } else {
    UndoEntry inverse;
    inverse.state = state;
    inverse.label = entry.label;
    redoStack.push_back(std::move(inverse));
    state = std::move(entry.state);
    sculptAccelReady = false;
    sculptAccel.valid = false;
  }
  session.active = false;
  InvalidateEvaluation();
  InvalidateStatsCache();
  if (!entry.vertexDelta) ResetMultiresCache();
  ++revision;
  return true;
}

bool Document::Redo() {
  lastOp.valid = false;
  if (redoStack.empty()) return false;
  UndoEntry entry = std::move(redoStack.back());
  redoStack.pop_back();
  if (entry.vertexDelta) {
    ApplyUndoEntryToMesh(entry, state.objects, false);
    if (sculptAccelReady && entry.objectIndex == state.active && state.active >= 0 &&
        state.active < static_cast<int>(state.objects.size())) {
      RefitSculptAccel(state.objects[static_cast<size_t>(state.active)].mesh, sculptAccel, entry.verts);
    }
    undoStack.push_back(std::move(entry));
  } else {
    UndoEntry inverse;
    inverse.state = state;
    inverse.label = entry.label;
    undoStack.push_back(std::move(inverse));
    state = std::move(entry.state);
    sculptAccelReady = false;
    sculptAccel.valid = false;
  }
  session.active = false;
  InvalidateEvaluation();
  InvalidateStatsCache();
  if (!entry.vertexDelta) ResetMultiresCache();
  ++revision;
  return true;
}

void Document::Orbit(float dx, float dy) {
  camera.yaw -= dx * 0.008f;
  camera.pitch = Clamp(camera.pitch + dy * 0.008f, -1.45f, 1.45f);
}

void Document::Pan(float dx, float dy) {
  const float h = viewportHeight > 1.0f ? viewportHeight : 1.0f;
  const float wpp = 2.0f * camera.distance * std::tan(camera.fovDeg * kPi / 360.0f) / h;
  camera.target -= camera.Right() * (dx * wpp);
  camera.target += camera.Up() * (dy * wpp);
}

void Document::Zoom(float factor) {
  if (factor <= 0.0f) return;
  camera.distance = Clamp(camera.distance / factor, 0.08f, 300.0f);
}

void Document::FrameBox(const Vec3& minPoint, const Vec3& maxPoint) {
  const Vec3 center = (minPoint + maxPoint) * 0.5f;
  const float radius = std::max(Length(maxPoint - minPoint) * 0.5f, 0.15f);
  camera.target = center;
  camera.distance = Clamp(radius / std::tan(camera.fovDeg * kPi / 360.0f) * 1.25f + 0.2f, 0.4f, 200.0f);
}

void Document::FrameAll() {
  bool any = false;
  Vec3 mn{0.0f, 0.0f, 0.0f};
  Vec3 mx{0.0f, 0.0f, 0.0f};
  for (int oi = 0; oi < static_cast<int>(state.objects.size()); ++oi) {
    if (!ObjectIsVisible(oi)) continue;
    const Object& object = state.objects[static_cast<size_t>(oi)];
    const Mesh* evalPtr = EvaluatedMesh(oi);
    if (!evalPtr && !object.isCurve && !object.isArmature) continue;
    if (object.isArmature) {
      for (const Bone& bone : object.armature.bones) {
        const Vec3 points[] = {bone.head, bone.tail};
        for (const Vec3& p : points) {
          const Vec3 wp = WorldPoint(object, p);
          if (!any) { mn = wp; mx = wp; any = true; }
          else { mn = MinVec(mn, wp); mx = MaxVec(mx, wp); }
        }
      }
      continue;
    }
    Mesh curveEval;
    const Mesh& eval = object.isCurve ? (curveEval = EvaluateCurve(object.curve, object.curve.viewportResolution), curveEval)
                                      : *evalPtr;
    for (const Vec3& p : eval.positions) {
      const Vec3 wp = WorldPoint(object, p);
      if (!any) {
        mn = wp;
        mx = wp;
        any = true;
      } else {
        mn = MinVec(mn, wp);
        mx = MaxVec(mx, wp);
      }
    }
  }
  if (!any) {
    camera.target = {0.0f, 0.5f, 0.0f};
    camera.distance = 4.2f;
    return;
  }
  FrameBox(mn, mx);
}

void Document::FrameSelection() {
  const Object* obj = ActiveObject();
  if (!obj) {
    FrameAll();
    return;
  }
  bool any = false;
  Vec3 mn{0.0f, 0.0f, 0.0f};
  Vec3 mx{0.0f, 0.0f, 0.0f};
  if (state.mode == SelectionMode::Object) {
    std::vector<bool> seen(state.objects.size(), false);
    std::vector<int> pending{state.active};
    while (!pending.empty()) {
      const int index = pending.back();
      pending.pop_back();
      if (index < 0 || index >= static_cast<int>(state.objects.size()) || seen[static_cast<size_t>(index)]) continue;
      seen[static_cast<size_t>(index)] = true;
      const Object& current = state.objects[static_cast<size_t>(index)];
      const Mesh eval = current.isCurve ? EvaluateCurve(current.curve, current.curve.viewportResolution)
                                        : EvaluateObject(current, &state.objects);
      for (const Vec3& p : eval.positions) {
        const Vec3 wp = WorldPoint(current, p);
        if (!any) {
          mn = wp;
          mx = wp;
          any = true;
        } else {
          mn = MinVec(mn, wp);
          mx = MaxVec(mx, wp);
        }
      }
      for (int oi = 0; oi < static_cast<int>(state.objects.size()); ++oi) {
        if (state.objects[static_cast<size_t>(oi)].parent == index) pending.push_back(oi);
      }
    }
  } else {
    for (int v : SelectedVertexIndices()) {
      const Vec3 wp = WorldPoint(*obj, obj->mesh.positions[v]);
      if (!any) {
        mn = wp;
        mx = wp;
        any = true;
      } else {
        mn = MinVec(mn, wp);
        mx = MaxVec(mx, wp);
      }
    }
  }
  if (!any) {
    FrameAll();
    return;
  }
  FrameBox(mn, mx);
}

void Document::SetViewPreset(int preset) {
  switch (preset) {
    case 0:
      camera.yaw = 0.65f;
      camera.pitch = 0.48f;
      camera.ortho = false;
      break;
    case 1:
      SetViewDirection(1, 1);  // Topo
      break;
    case 2:
      SetViewDirection(2, 1);  // Frente
      break;
    case 3:
      SetViewDirection(0, 1);  // Lado direito
      break;
    case 4:
      SetViewDirection(2, -1);  // Costas
      break;
    case 5:
      SetViewDirection(0, -1);  // Lado esquerdo
      break;
    case 6:
      SetViewDirection(1, -1);  // Base
      break;
    default:
      break;
  }
}

void Document::SetViewDirection(int axis, int sign) {
  const float vertical = 1.553f;
  if (axis == 0) {
    camera.yaw = sign >= 0 ? 0.0f : kPi;
    camera.pitch = 0.0f;
  } else if (axis == 1) {
    camera.yaw = kPi * 0.5f;
    camera.pitch = sign >= 0 ? vertical : -vertical;
  } else {
    camera.yaw = sign >= 0 ? kPi * 0.5f : -kPi * 0.5f;
    camera.pitch = 0.0f;
  }
  camera.ortho = true;
}

Mat4 Document::ProjMatrix() const { return camera.Proj(Aspect()); }

namespace {

Vec3 TransformNormalAffine(const Mat4& m, const Vec3& n) {
  const Vec3 c0{m.m[0], m.m[1], m.m[2]};
  const Vec3 c1{m.m[4], m.m[5], m.m[6]};
  const Vec3 c2{m.m[8], m.m[9], m.m[10]};
  const Vec3 r = Cross(c1, c2) * n.x + Cross(c2, c0) * n.y + Cross(c0, c1) * n.z;
  const float len = Length(r);
  return len > 1.0e-12f ? r / len : Vec3{0.0f, 0.0f, 0.0f};
}

bool Mat4InvertAffine(const Mat4& m, Mat4* out) {
  const Vec3 c0{m.m[0], m.m[1], m.m[2]};
  const Vec3 c1{m.m[4], m.m[5], m.m[6]};
  const Vec3 c2{m.m[8], m.m[9], m.m[10]};
  const float det = Dot(c0, Cross(c1, c2));
  if (std::fabs(det) < 1.0e-14f) return false;
  const float invDet = 1.0f / det;
  const Vec3 r0 = Cross(c1, c2) * invDet;
  const Vec3 r1 = Cross(c2, c0) * invDet;
  const Vec3 r2 = Cross(c0, c1) * invDet;
  const Vec3 t{m.m[12], m.m[13], m.m[14]};
  Mat4 r;
  r.m[0] = r0.x; r.m[4] = r0.y; r.m[8] = r0.z; r.m[12] = -Dot(r0, t);
  r.m[1] = r1.x; r.m[5] = r1.y; r.m[9] = r1.z; r.m[13] = -Dot(r1, t);
  r.m[2] = r2.x; r.m[6] = r2.y; r.m[10] = r2.z; r.m[14] = -Dot(r2, t);
  r.m[3] = 0.0f; r.m[7] = 0.0f; r.m[11] = 0.0f; r.m[15] = 1.0f;
  if (out) *out = r;
  return true;
}

Mat4 ParentWorldMatrix(const Object& object, const std::vector<Object>& objects) {
  if (object.parent < 0 || object.parent >= static_cast<int>(objects.size())) return Mat4Identity();
  const Object& parent = objects[static_cast<size_t>(object.parent)];
  if (&parent == &object) return Mat4Identity();
  return ObjectWorldMatrix(parent, objects);
}

Vec3 WorldVectorToParentSpace(const Object& object, const std::vector<Object>& objects, const Vec3& value) {
  const Mat4 parentWorld = ParentWorldMatrix(object, objects);
  Mat4 inverse;
  if (!Mat4InvertAffine(parentWorld, &inverse)) return value;
  const Vec4 result = Mat4MulVec4(inverse, {value.x, value.y, value.z, 0.0f});
  return {result.x, result.y, result.z};
}

Quat RotationFromAffineMatrix(const Mat4& m) {
  Vec3 c0{m.m[0], m.m[1], m.m[2]};
  Vec3 c1{m.m[4], m.m[5], m.m[6]};
  Vec3 c2{m.m[8], m.m[9], m.m[10]};
  const float l0 = Length(c0);
  const float l1 = Length(c1);
  const float l2 = Length(c2);
  if (l0 < 1.0e-8f || l1 < 1.0e-8f || l2 < 1.0e-8f) return QuatIdentity();
  c0 = c0 / l0;
  c1 = c1 / l1;
  c2 = c2 / l2;
  const float r00 = c0.x, r10 = c0.y, r20 = c0.z;
  const float r01 = c1.x, r11 = c1.y, r21 = c1.z;
  const float r02 = c2.x, r12 = c2.y, r22 = c2.z;
  Quat q{0.0f, 0.0f, 0.0f, 1.0f};
  const float trace = r00 + r11 + r22;
  if (trace > 0.0f) {
    const float s2 = std::sqrt(trace + 1.0f) * 2.0f;
    q = {(r21 - r12) / s2, (r02 - r20) / s2, (r10 - r01) / s2, 0.25f * s2};
  } else if (r00 > r11 && r00 > r22) {
    const float s2 = std::sqrt(std::max(0.0f, 1.0f + r00 - r11 - r22)) * 2.0f;
    q = {0.25f * s2, (r01 + r10) / s2, (r02 + r20) / s2, (r21 - r12) / s2};
  } else if (r11 > r22) {
    const float s2 = std::sqrt(std::max(0.0f, 1.0f + r11 - r00 - r22)) * 2.0f;
    q = {(r01 + r10) / s2, 0.25f * s2, (r12 + r21) / s2, (r02 - r20) / s2};
  } else {
    const float s2 = std::sqrt(std::max(0.0f, 1.0f + r22 - r00 - r11)) * 2.0f;
    q = {(r02 + r20) / s2, (r12 + r21) / s2, 0.25f * s2, (r10 - r01) / s2};
  }
  return QuatNormalize(q);
}

}  // namespace

Vec3 Document::WorldPoint(const Object& object, const Vec3& local) const {
  const Mat4 m = ObjectWorldMatrix(object, state.objects);
  const Vec4 p = Mat4MulVec4(m, {local.x, local.y, local.z, 1.0f});
  return {p.x, p.y, p.z};
}

Vec3 Document::WorldNormal(const Object& object, const Vec3& local) const {
  const Mat4 m = ObjectWorldMatrix(object, state.objects);
  return TransformNormalAffine(m, local);
}

std::vector<int> Document::SelectedVertexIndices() const {
  std::vector<int> result;
  const Object* obj = ActiveObject();
  if (!obj) return result;
  const Mesh& mesh = obj->mesh;
  if (state.mode == SelectionMode::Vertex) {
    for (int v = 0; v < mesh.VertexCount() && v < static_cast<int>(state.sel.verts.size()); ++v) {
      if (state.sel.verts[v]) result.push_back(v);
    }
  } else if (state.mode == SelectionMode::Edge) {
    // Edge keys already store both endpoint indices, so no topology rebuild is
    // needed to recover the selected vertices.
    std::unordered_set<int> set;
    const int vertexCount = mesh.VertexCount();
    for (uint64_t key : state.sel.edges) {
      const int a = static_cast<int>(key >> 32);
      const int b = static_cast<int>(key & 0xFFFFFFFFu);
      if (a >= 0 && a < vertexCount) set.insert(a);
      if (b >= 0 && b < vertexCount) set.insert(b);
    }
    result.assign(set.begin(), set.end());
    std::sort(result.begin(), result.end());
  } else if (state.mode == SelectionMode::Face) {
    std::unordered_set<int> set;
    for (int f = 0; f < mesh.FaceCount() && f < static_cast<int>(state.sel.faces.size()); ++f) {
      if (!state.sel.faces[f]) continue;
      for (int v : mesh.faces[f].v) set.insert(v);
    }
    result.assign(set.begin(), set.end());
    std::sort(result.begin(), result.end());
  }
  return result;
}

int Document::SelectionElementCount() const {
  const Object* obj = ActiveObject();
  if (!obj) return 0;
  switch (state.mode) {
    case SelectionMode::Object: return 1;
    case SelectionMode::Vertex: return state.sel.VertexCount();
    case SelectionMode::Edge: return state.sel.EdgeCount();
    case SelectionMode::Face: return state.sel.FaceCount();
    case SelectionMode::Armature:
    case SelectionMode::Pose: return state.selectedBone >= 0 ? 1 : 0;
  }
  return 0;
}

void Document::SyncSelectionCounts() {
  const Object* obj = ActiveObject();
  if (!obj) return;
  if (state.sel.verts.size() != obj->mesh.positions.size() || state.sel.faces.size() != obj->mesh.faces.size()) {
    state.sel.Resize(obj->mesh);
  }
}

void Document::SetMode(SelectionMode mode) {
  if (mode == state.mode) return;
  lastOp.valid = false;
  Object* obj = ActiveObject();
  const SelectionMode old = state.mode;
  state.mode = mode;
  if (mode == SelectionMode::Armature || mode == SelectionMode::Pose) {
    state.sel.Clear();
    state.selectedBone = (obj && obj->isArmature && !obj->armature.bones.empty()) ? 0 : -1;
    if (obj && obj->isArmature) {
      obj->armature.poseMode = mode == SelectionMode::Pose;
    }
    return;
  }
  state.selectedBone = -1;
  if (!obj) {
    state.sel.Clear();
    return;
  }
  const Mesh& mesh = obj->mesh;
  if (state.sel.verts.size() != mesh.positions.size() || state.sel.faces.size() != mesh.faces.size()) {
    state.sel.Resize(mesh);
  }
  if (mode == SelectionMode::Object) {
    state.sel.Clear();
    return;
  }
  Selection oldSel = state.sel;
  Selection ns;
  ns.Resize(mesh);
  Topology topo = BuildTopology(mesh);
  if (old == SelectionMode::Object) {
    state.sel = ns;
    return;
  }
  if (old == SelectionMode::Vertex) {
    if (mode == SelectionMode::Edge) {
      for (const Edge& edge : topo.edges) {
        if (oldSel.verts[edge.a] && oldSel.verts[edge.b]) ns.edges.insert(EdgeKey(edge.a, edge.b));
      }
    } else if (mode == SelectionMode::Face) {
      for (int f = 0; f < mesh.FaceCount(); ++f) {
        bool all = !mesh.faces[f].v.empty();
        for (int v : mesh.faces[f].v) {
          if (!oldSel.verts[v]) {
            all = false;
            break;
          }
        }
        if (all) ns.faces[f] = 1;
      }
    }
  } else if (old == SelectionMode::Edge) {
    if (mode == SelectionMode::Vertex) {
      for (const Edge& edge : topo.edges) {
        if (oldSel.edges.count(EdgeKey(edge.a, edge.b))) {
          ns.verts[edge.a] = 1;
          ns.verts[edge.b] = 1;
        }
      }
    } else if (mode == SelectionMode::Face) {
      for (int f = 0; f < mesh.FaceCount(); ++f) {
        bool all = !topo.faceEdges[f].empty();
        for (int e : topo.faceEdges[f]) {
          if (!oldSel.edges.count(EdgeKey(topo.edges[e].a, topo.edges[e].b))) {
            all = false;
            break;
          }
        }
        if (all) ns.faces[f] = 1;
      }
    }
  } else if (old == SelectionMode::Face) {
    if (mode == SelectionMode::Vertex) {
      for (int f = 0; f < mesh.FaceCount(); ++f) {
        if (!oldSel.faces[f]) continue;
        for (int v : mesh.faces[f].v) ns.verts[v] = 1;
      }
    } else if (mode == SelectionMode::Edge) {
      for (int f = 0; f < mesh.FaceCount(); ++f) {
        if (!oldSel.faces[f]) continue;
        for (int e : topo.faceEdges[f]) ns.edges.insert(EdgeKey(topo.edges[e].a, topo.edges[e].b));
      }
    }
  }
  state.sel = std::move(ns);
}

bool Document::SelectBone(int boneIndex) {
  Object* object = ActiveObject();
  if (!object || !object->isArmature || boneIndex < 0 || boneIndex >= static_cast<int>(object->armature.bones.size())) return false;
  state.selectedBone = boneIndex;
  state.mode = object->armature.poseMode ? SelectionMode::Pose : SelectionMode::Armature;
  return true;
}

bool Document::PickBone(float screenX, float screenY, float thresholdPx, int* outBone) const {
  const Object* object = ActiveObject();
  if (!object || !object->isArmature || !outBone) return false;
  float best = std::numeric_limits<float>::infinity();
  int hit = -1;
  for (int i = 0; i < static_cast<int>(object->armature.bones.size()); ++i) {
    const Bone& bone = object->armature.bones[static_cast<size_t>(i)];
    float hx = 0.0f, hy = 0.0f, tx = 0.0f, ty = 0.0f;
    if (!ProjectPoint(WorldPoint(*object, bone.head), &hx, &hy, nullptr) ||
        !ProjectPoint(WorldPoint(*object, bone.tail), &tx, &ty, nullptr)) continue;
    const float dx = tx - hx;
    const float dy = ty - hy;
    const float len2 = dx * dx + dy * dy;
    const float t = len2 > 1.0e-6f ? Clamp(((screenX - hx) * dx + (screenY - hy) * dy) / len2, 0.0f, 1.0f) : 0.0f;
    const float px = hx + t * dx - screenX;
    const float py = hy + t * dy - screenY;
    const float distance = px * px + py * py;
    const Vec3 axis = bone.tail - bone.head;
    const float length = Length(axis);
    float radiusPx = 0.0f;
    if (length > 1.0e-5f) {
      const Vec3 direction = axis / length;
      Vec3 side = Cross(direction, {0.0f, 1.0f, 0.0f});
      if (LengthSq(side) < 1.0e-6f) side = Cross(direction, {1.0f, 0.0f, 0.0f});
      side = Normalize(side) * (length * 0.09f);
      const Vec3 other = Normalize(Cross(direction, side));
      const Vec3 waist = bone.head + axis * 0.28f;
      float cx = 0.0f, cy = 0.0f, sx = 0.0f, sy = 0.0f, ox = 0.0f, oy = 0.0f;
      if (ProjectPoint(WorldPoint(*object, waist), &cx, &cy, nullptr) &&
          ProjectPoint(WorldPoint(*object, waist + side), &sx, &sy, nullptr) &&
          ProjectPoint(WorldPoint(*object, waist + other * (length * 0.09f)), &ox, &oy, nullptr)) {
        radiusPx = std::max(std::hypot(sx - cx, sy - cy), std::hypot(ox - cx, oy - cy));
      }
    }
    const float pickRadius = thresholdPx + radiusPx;
    if (distance <= pickRadius * pickRadius && distance < best) { best = distance; hit = i; }
  }
  if (hit < 0) return false;
  *outBone = hit;
  return true;
}

void Document::SelectAll() {
  Object* obj = ActiveObject();
  if (!obj) return;
  SyncSelectionCounts();
  if (state.mode == SelectionMode::Object) return;
  Topology topo = BuildTopology(obj->mesh);
  if (state.mode == SelectionMode::Vertex) {
    std::fill(state.sel.verts.begin(), state.sel.verts.end(), static_cast<uint8_t>(1));
  } else if (state.mode == SelectionMode::Edge) {
    for (const Edge& edge : topo.edges) state.sel.edges.insert(EdgeKey(edge.a, edge.b));
  } else if (state.mode == SelectionMode::Face) {
    std::fill(state.sel.faces.begin(), state.sel.faces.end(), static_cast<uint8_t>(1));
  }
}

void Document::ClearSelection() {
  SyncSelectionCounts();
  state.sel.Clear();
}

void Document::InvertSelection() {
  Object* obj = ActiveObject();
  if (!obj) return;
  SyncSelectionCounts();
  Topology topo = BuildTopology(obj->mesh);
  if (state.mode == SelectionMode::Vertex) {
    for (uint8_t& v : state.sel.verts) v = v ? 0 : 1;
  } else if (state.mode == SelectionMode::Edge) {
    std::unordered_set<uint64_t> next;
    for (const Edge& edge : topo.edges) {
      const uint64_t key = EdgeKey(edge.a, edge.b);
      if (!state.sel.edges.count(key)) next.insert(key);
    }
    state.sel.edges = std::move(next);
  } else if (state.mode == SelectionMode::Face) {
    for (uint8_t& f : state.sel.faces) f = f ? 0 : 1;
  }
}

void Document::SelectLinked() {
  Object* obj = ActiveObject();
  if (!obj || state.mode == SelectionMode::Object) return;
  SyncSelectionCounts();
  const Mesh& mesh = obj->mesh;
  const Topology topo = BuildTopology(mesh);
  const int nv = mesh.VertexCount();
  if (state.mode == SelectionMode::Vertex) {
    std::vector<uint8_t> seen(nv, 0);
    std::queue<int> q;
    for (int v = 0; v < nv; ++v) {
      if (state.sel.verts[v]) {
        seen[v] = 1;
        q.push(v);
      }
    }
    if (q.empty()) return;
    while (!q.empty()) {
      const int v = q.front();
      q.pop();
      for (int e : topo.vertexEdges[v]) {
        const int other = topo.edges[e].a == v ? topo.edges[e].b : topo.edges[e].a;
        if (!seen[other]) {
          seen[other] = 1;
          q.push(other);
        }
      }
    }
    state.sel.verts = std::move(seen);
    return;
  }
  if (state.mode == SelectionMode::Edge) {
    std::vector<uint8_t> seen(nv, 0);
    std::queue<int> q;
    for (const Edge& e : topo.edges) {
      if (state.sel.edges.count(EdgeKey(e.a, e.b))) {
        if (!seen[e.a]) {
          seen[e.a] = 1;
          q.push(e.a);
        }
        if (!seen[e.b]) {
          seen[e.b] = 1;
          q.push(e.b);
        }
      }
    }
    if (q.empty()) return;
    while (!q.empty()) {
      const int v = q.front();
      q.pop();
      for (int e : topo.vertexEdges[v]) {
        const int other = topo.edges[e].a == v ? topo.edges[e].b : topo.edges[e].a;
        if (!seen[other]) {
          seen[other] = 1;
          q.push(other);
        }
      }
    }
    std::unordered_set<uint64_t> next;
    for (const Edge& e : topo.edges) {
      if (seen[e.a] && seen[e.b]) next.insert(EdgeKey(e.a, e.b));
    }
    state.sel.edges = std::move(next);
    return;
  }
  // Face mode: connected through shared vertices.
  const int nf = mesh.FaceCount();
  std::vector<uint8_t> seen(nf, 0);
  std::queue<int> q;
  for (int f = 0; f < nf; ++f) {
    if (state.sel.faces[f]) {
      seen[f] = 1;
      q.push(f);
    }
  }
  if (q.empty()) return;
  while (!q.empty()) {
    const int f = q.front();
    q.pop();
    for (int v : mesh.faces[f].v) {
      for (int nf2 : topo.vertexFaces[v]) {
        if (!seen[nf2]) {
          seen[nf2] = 1;
          q.push(nf2);
        }
      }
    }
  }
  state.sel.faces = std::move(seen);
}

void Document::SelectMore() {
  Object* obj = ActiveObject();
  if (!obj || state.mode == SelectionMode::Object) return;
  SyncSelectionCounts();
  const Mesh& mesh = obj->mesh;
  const Topology topo = BuildTopology(mesh);
  const int nv = mesh.VertexCount();
  const int nf = mesh.FaceCount();
  if (state.mode == SelectionMode::Vertex) {
    std::vector<int> add;
    for (int v = 0; v < nv; ++v) {
      if (!state.sel.verts[v]) continue;
      for (int e : topo.vertexEdges[v]) {
        const int other = topo.edges[e].a == v ? topo.edges[e].b : topo.edges[e].a;
        if (!state.sel.verts[other]) add.push_back(other);
      }
    }
    for (int v : add) state.sel.verts[v] = 1;
  } else if (state.mode == SelectionMode::Edge) {
    std::vector<uint8_t> verts(nv, 0);
    for (const Edge& e : topo.edges) {
      if (state.sel.edges.count(EdgeKey(e.a, e.b))) {
        verts[e.a] = 1;
        verts[e.b] = 1;
      }
    }
    for (const Edge& e : topo.edges) {
      if (verts[e.a] || verts[e.b]) state.sel.edges.insert(EdgeKey(e.a, e.b));
    }
  } else if (state.mode == SelectionMode::Face) {
    std::vector<uint8_t> add(nf, 0);
    for (int f = 0; f < nf; ++f) {
      if (!state.sel.faces[f]) continue;
      for (int v : mesh.faces[f].v) {
        for (int other : topo.vertexFaces[v]) add[other] = 1;
      }
    }
    for (int f = 0; f < nf; ++f) {
      if (add[f]) state.sel.faces[f] = 1;
    }
  }
}

void Document::SelectLess() {
  Object* obj = ActiveObject();
  if (!obj || state.mode == SelectionMode::Object) return;
  SyncSelectionCounts();
  const Mesh& mesh = obj->mesh;
  const Topology topo = BuildTopology(mesh);
  const int nv = mesh.VertexCount();
  const int nf = mesh.FaceCount();
  if (state.mode == SelectionMode::Vertex) {
    std::vector<int> drop;
    for (int v = 0; v < nv; ++v) {
      if (!state.sel.verts[v]) continue;
      for (int e : topo.vertexEdges[v]) {
        const int other = topo.edges[e].a == v ? topo.edges[e].b : topo.edges[e].a;
        if (!state.sel.verts[other]) {
          drop.push_back(v);
          break;
        }
      }
    }
    for (int v : drop) state.sel.verts[v] = 0;
  } else if (state.mode == SelectionMode::Edge) {
    std::vector<uint64_t> drop;
    for (const Edge& e : topo.edges) {
      const uint64_t key = EdgeKey(e.a, e.b);
      if (!state.sel.edges.count(key)) continue;
      bool boundary = false;
      for (int end : {e.a, e.b}) {
        for (int otherEdge : topo.vertexEdges[end]) {
          const Edge& oe = topo.edges[otherEdge];
          if (!state.sel.edges.count(EdgeKey(oe.a, oe.b))) {
            boundary = true;
            break;
          }
        }
        if (boundary) break;
      }
      if (boundary) drop.push_back(key);
    }
    for (uint64_t key : drop) state.sel.edges.erase(key);
  } else if (state.mode == SelectionMode::Face) {
    std::vector<int> drop;
    for (int f = 0; f < nf; ++f) {
      if (!state.sel.faces[f]) continue;
      bool boundary = false;
      for (int e : topo.faceEdges[f]) {
        for (int other : topo.edgeFaces[e]) {
          if (other != f && !state.sel.faces[other]) {
            boundary = true;
            break;
          }
        }
        if (boundary) break;
      }
      if (boundary) drop.push_back(f);
    }
    for (int f : drop) state.sel.faces[f] = 0;
  }
}

bool Document::SelectEdgeLoop() {
  Object* obj = ActiveObject();
  if (!obj || state.mode != SelectionMode::Edge) return false;
  SyncSelectionCounts();
  const Mesh& mesh = obj->mesh;
  const Topology topo = BuildTopology(mesh);
  if (state.sel.edges.empty()) return false;
  std::unordered_set<uint64_t> result = state.sel.edges;
  auto shareFace = [&](int e1, int e2) {
    for (int f : topo.edgeFaces[e1]) {
      for (int g : topo.edgeFaces[e2]) {
        if (f == g) return true;
      }
    }
    return false;
  };
  auto walk = [&](int startEdge, int startVertex) {
    int curEdge = startEdge;
    int v = startVertex;
    for (int guard = 0; guard < 100000; ++guard) {
      int next = -1;
      int candidates = 0;
      for (int e : topo.vertexEdges[v]) {
        if (e == curEdge) continue;
        if (!shareFace(e, curEdge)) {
          ++candidates;
          next = e;
        }
      }
      if (candidates != 1) break;
      const uint64_t key = EdgeKey(topo.edges[next].a, topo.edges[next].b);
      if (result.count(key)) break;
      result.insert(key);
      v = topo.edges[next].a == v ? topo.edges[next].b : topo.edges[next].a;
      curEdge = next;
    }
  };
  std::vector<uint64_t> seeds(state.sel.edges.begin(), state.sel.edges.end());
  for (uint64_t key : seeds) {
    const int a = static_cast<int>(key >> 32);
    const int b = static_cast<int>(key & 0xffffffffu);
    const int e = topo.FindEdge(a, b);
    if (e < 0) continue;
    walk(e, a);
    walk(e, b);
  }
  state.sel.edges = std::move(result);
  return true;
}

bool Document::SelectEdgeRing() {
  Object* obj = ActiveObject();
  if (!obj || state.mode != SelectionMode::Edge) return false;
  SyncSelectionCounts();
  const Mesh& mesh = obj->mesh;
  const Topology topo = BuildTopology(mesh);
  if (state.sel.edges.empty()) return false;
  std::unordered_set<uint64_t> result = state.sel.edges;
  std::queue<std::pair<int, int>> q;
  std::unordered_set<int> visited;
  for (uint64_t key : state.sel.edges) {
    const int a = static_cast<int>(key >> 32);
    const int b = static_cast<int>(key & 0xffffffffu);
    const int e = topo.FindEdge(a, b);
    if (e >= 0) q.push({e, -1});
  }
  while (!q.empty()) {
    const auto step = q.front();
    q.pop();
    const int edge = step.first;
    const int fromFace = step.second;
    if (fromFace >= 0) {
      if (!visited.insert(edge).second) continue;
    }
    for (int f : topo.edgeFaces[edge]) {
      if (f == fromFace) continue;
      if (mesh.faces[f].v.size() != 4) continue;
      const auto& fe = topo.faceEdges[f];
      int pos = -1;
      for (int i = 0; i < 4; ++i) {
        if (fe[i] == edge) {
          pos = i;
          break;
        }
      }
      if (pos < 0) continue;
      const int opp = fe[(pos + 2) % 4];
      const uint64_t key = EdgeKey(topo.edges[opp].a, topo.edges[opp].b);
      result.insert(key);
      q.push({opp, f});
    }
  }
  state.sel.edges = std::move(result);
  return true;
}

int Document::AddPrimitive(int type) {
  const PrimitiveType primitive = static_cast<PrimitiveType>(type);
  Mesh mesh;
  std::string baseName = "Cubo";
  switch (primitive) {
    case PrimitiveType::Box:
      mesh = MakeBox(1.0f, 1.0f, 1.0f);
      baseName = "Cubo";
      break;
    case PrimitiveType::Sphere:
      mesh = MakeSphere(0.5f, 32, 16);
      baseName = "Esfera";
      break;
    case PrimitiveType::Cylinder:
      mesh = MakeCylinder(0.5f, 1.0f, 32);
      baseName = "Cilindro";
      break;
    case PrimitiveType::Cone:
      mesh = MakeCone(0.5f, 1.0f, 32);
      baseName = "Cone";
      break;
    case PrimitiveType::Torus:
      mesh = MakeTorus(0.35f, 0.15f, 32, 16);
      baseName = "Toro";
      break;
    case PrimitiveType::Plane:
      mesh = MakePlane(2.0f, 2.0f);
      baseName = "Plano";
      break;
    case PrimitiveType::Circle:
      mesh = MakeCircle(0.5f, 32);
      baseName = "C\u00edrculo";
      break;
    case PrimitiveType::Grid:
      mesh = MakeGrid(2.0f, 2.0f, 8);
      baseName = "Grade";
      break;
    case PrimitiveType::Icosphere:
      mesh = MakeIcosphere(0.5f, 1);
      baseName = "Icossfera";
      break;
    case PrimitiveType::BezierCurve: {
      baseName = "Curva B\u00e9zier";
      Object object;
      object.name = UniqueName(state.objects, baseName);
      object.isCurve = true;
      object.curve.points.push_back(CurvePoint{{-1.0f, 0.0f, 0.0f}, {-1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, true});
      object.curve.points.push_back(CurvePoint{{0.0f, 0.0f, 0.0f}, {-0.5f, 0.0f, 0.0f}, {0.5f, 0.0f, 0.0f}, true});
      object.curve.points.push_back(CurvePoint{{1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, {2.0f, 0.0f, 0.0f}, true});
      object.position = {0.0f, 0.0f, 0.0f};
      const DocumentState before = state;
      state.objects.push_back(std::move(object));
      state.active = static_cast<int>(state.objects.size()) - 1;
      state.sel.Resize(state.objects.back().mesh);
      PushUndo(before, "Adicionar " + state.objects.back().name);
      return state.active;
    }
    case PrimitiveType::Text: {
      baseName = "Texto";
      Object object;
      object.name = UniqueName(state.objects, baseName);
      object.textValue = "Texto";
      object.isText = true;
      object.textSize = 1.0f;
      object.mesh = MakeText(object.textValue, object.textSize);
      object.position = {0.0f, 0.0f, 0.0f};
      const DocumentState before = state;
      state.objects.push_back(std::move(object));
      state.active = static_cast<int>(state.objects.size()) - 1;
      state.sel.Resize(state.objects.back().mesh);
      PushUndo(before, "Adicionar " + state.objects.back().name);
      return state.active;
    }
    case PrimitiveType::Armature: {
      baseName = "Armadura";
      Object object;
      object.name = UniqueName(state.objects, baseName);
      object.isArmature = true;
      object.armature.bones.push_back(Bone{"Osso", {0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f},
                                           {0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f}, -1, false});
      const DocumentState before = state;
      state.objects.push_back(std::move(object));
      state.active = static_cast<int>(state.objects.size()) - 1;
      state.sel.Resize(state.objects.back().mesh);
      PushUndo(before, "Adicionar " + state.objects.back().name);
      return state.active;
    }
  }
  const DocumentState before = state;
  Object object;
  object.name = UniqueName(state.objects, baseName);
  object.mesh = std::move(mesh);
  object.position = {0.0f, 0.0f, 0.0f};
  state.objects.push_back(std::move(object));
  state.active = static_cast<int>(state.objects.size()) - 1;
  state.sel.Resize(state.objects.back().mesh);
  PushUndo(before, "Adicionar " + state.objects.back().name);
  return state.active;
}

void Document::SelectObject(int index) {
  if (index < 0 || index >= static_cast<int>(state.objects.size())) return;
  if (index != state.active) lastOp.valid = false;
  state.active = index;
  state.sel.Resize(state.objects[index].mesh);
}

void Document::DeleteActiveObject() {
  if (!ActiveObject()) return;
  const DocumentState before = state;
  const int removedIndex = state.active;
  int removedParent = state.objects[static_cast<size_t>(removedIndex)].parent;
  state.objects.erase(state.objects.begin() + removedIndex);
  // Ajuste removedParent para o deslocamento de indices apos o erase.
  if (removedParent > removedIndex) removedParent -= 1;
  for (Object& object : state.objects) {
    // Children of the removed object are re-parented to its parent, matching
    // Blender: deleting a parent never deletes or corrupts the children.
    if (object.parent == removedIndex) object.parent = removedParent;
    else if (object.parent > removedIndex) object.parent -= 1;
    for (Modifier& modifier : object.modifiers) {
      if (modifier.type != ModifierType::Boolean) continue;
      const int targetIndex = static_cast<int>(modifier.params[1] + (modifier.params[1] >= 0.0f ? 0.5f : -0.5f));
      if (targetIndex == removedIndex) modifier.params[1] = -1.0f;
      else if (targetIndex > removedIndex) modifier.params[1] = static_cast<float>(targetIndex - 1);
    }
  }
  for (PickCache& cache : pickCaches) {
    if (cache.object == removedIndex) cache.revision = 0;
    else if (cache.object > removedIndex) cache.object -= 1;
  }
  ResetMultiresCache();
  if (state.objects.empty()) {
    state.active = -1;
    state.sel = Selection{};
  } else {
    state.active = std::min(state.active, static_cast<int>(state.objects.size()) - 1);
    state.sel.Resize(state.objects[state.active].mesh);
  }
  PushUndo(before, "Deletar objeto");
}

void Document::DuplicateActiveObject() {
  const Object* active = ActiveObject();
  if (!active) return;
  const DocumentState before = state;
  const int rootIndex = state.active;
  const int originalCount = static_cast<int>(state.objects.size());
  // Collect the active object and its descendants so duplicating a parent
  // brings the whole subtree, preserving local transforms and hierarchy.
  std::vector<int> subtree;
  std::vector<bool> inSubtree(static_cast<size_t>(originalCount), false);
  subtree.push_back(rootIndex);
  inSubtree[static_cast<size_t>(rootIndex)] = true;
  for (size_t i = 0; i < subtree.size(); ++i) {
    const int parent = subtree[i];
    for (int oi = 0; oi < originalCount; ++oi) {
      if (inSubtree[static_cast<size_t>(oi)]) continue;
      if (state.objects[static_cast<size_t>(oi)].parent == parent) {
        inSubtree[static_cast<size_t>(oi)] = true;
        subtree.push_back(oi);
      }
    }
  }
  std::vector<int> newIndex(static_cast<size_t>(originalCount), -1);
  // Assign sequential indices in traversal order.
  int nextIndex = originalCount;
  for (int oi : subtree) newIndex[static_cast<size_t>(oi)] = nextIndex++;
  for (size_t k = 0; k < subtree.size(); ++k) {
    const int src = subtree[k];
    Object copy = state.objects[static_cast<size_t>(src)];
    copy.name = UniqueName(state.objects, copy.name + " c\u00f3pia");
    const int parent = copy.parent;
    if (parent >= 0 && parent < originalCount && newIndex[static_cast<size_t>(parent)] >= 0) {
      copy.parent = newIndex[static_cast<size_t>(parent)];
    }
    if (src == rootIndex) copy.position.x += 0.7f;
    state.objects.push_back(std::move(copy));
  }
  state.active = newIndex[static_cast<size_t>(rootIndex)];
  state.sel.Resize(state.objects[state.active].mesh);
  ResetMultiresCache();
  PushUndo(before, "Duplicar objeto");
}

void Document::ToggleObjectVisibility(int index) {
  if (index < 0 || index >= static_cast<int>(state.objects.size())) return;
  const DocumentState before = state;
  state.objects[index].visible = !state.objects[index].visible;
  PushUndo(before, "Visibilidade");
}

void Document::SetObjectColor(float r, float g, float b) {
  Object* obj = ActiveObject();
  if (!obj) return;
  const DocumentState before = state;
  obj->material.color = {Clamp(r, 0.0f, 1.0f), Clamp(g, 0.0f, 1.0f), Clamp(b, 0.0f, 1.0f)};
  PushUndo(before, "Cor");
}

void Document::SetObjectMaterial(float roughness, float metalness) {
  Object* obj = ActiveObject();
  if (!obj) return;
  const DocumentState before = state;
  obj->material.roughness = Clamp(roughness, 0.0f, 1.0f);
  obj->material.metalness = Clamp(metalness, 0.0f, 1.0f);
  PushUndo(before, "Material");
}

void Document::RenameActiveObject(const std::string& newName) {
  Object* obj = ActiveObject();
  if (!obj) return;
  std::string trimmed = newName;
  while (!trimmed.empty() && (trimmed.front() == ' ' || trimmed.front() == '\t')) trimmed.erase(trimmed.begin());
  while (!trimmed.empty() && (trimmed.back() == ' ' || trimmed.back() == '\t')) trimmed.pop_back();
  if (trimmed.empty() || trimmed == obj->name) return;
  const DocumentState before = state;
  obj->name = UniqueName(state.objects, trimmed);
  PushUndo(before, "Renomear");
}

void Document::SetObjectShading(int mode) {
  Object* obj = ActiveObject();
  if (!obj) return;
  const int next = std::max(0, std::min(2, mode));
  if (obj->shading == next) return;
  const DocumentState before = state;
  obj->shading = next;
  PushUndo(before, "Sombreamento");
}

void Document::ResetActiveTransform() {
  Object* obj = ActiveObject();
  if (!obj) return;
  const DocumentState before = state;
  obj->position = {0.0f, 0.0f, 0.0f};
  obj->rotation = QuatIdentity();
  obj->scale = {1.0f, 1.0f, 1.0f};
  PushUndo(before, "Limpar transforma\u00e7\u00e3o");
}

void Document::SetActiveTransform(const Vec3& position, const Vec3& rotationDeg, const Vec3& scale) {
  Object* obj = ActiveObject();
  if (!obj) return;
  Vec3 safeScale = scale;
  for (int i = 0; i < 3; ++i) {
    if (std::fabs(safeScale[i]) < 0.001f) safeScale[i] = safeScale[i] < 0.0f ? -0.001f : 0.001f;
  }
  if (position.x == obj->position.x && position.y == obj->position.y && position.z == obj->position.z &&
      safeScale.x == obj->scale.x && safeScale.y == obj->scale.y && safeScale.z == obj->scale.z &&
      rotationDeg.x == 0.0f && rotationDeg.y == 0.0f && rotationDeg.z == 0.0f) {
    // Still allow rotation reset when the stored rotation is already identity.
  }
  const DocumentState before = state;
  obj->position = position;
  obj->rotation = QuatFromEulerDeg(rotationDeg.x, rotationDeg.y, rotationDeg.z);
  obj->scale = safeScale;
  PushUndo(before, "Transforma\u00e7\u00e3o");
}

bool Document::AddModifier(int type) {
  Object* obj = ActiveObject();
  if (!obj || type < 0 || type > kMaxModifierType) return false;
  const DocumentState before = state;
  Modifier modifier;
  modifier.type = static_cast<ModifierType>(type);
  modifier.enabled = true;
  if (modifier.type == ModifierType::Mirror) modifier.params = {1.0f, 0.0f, 0.0f, 0.0f};
  else if (modifier.type == ModifierType::Array) modifier.params = {2.0f, 1.2f, 0.0f, 0.0f};
  else if (modifier.type == ModifierType::Solidify) modifier.params = {0.1f, 0.0f, 0.0f, 0.0f};
  else if (modifier.type == ModifierType::Triangulate) modifier.params = {0.0f, 0.0f, 0.0f, 0.0f};
  else if (modifier.type == ModifierType::Bevel) modifier.params = {0.05f, 1.0f, 0.0f, 0.0f};
  else if (modifier.type == ModifierType::SimpleDeform) modifier.params = {0.0f, 1.0f, 90.0f, 0.0f};
  else if (modifier.type == ModifierType::Cast) modifier.params = {0.0f, 0.5f, 0.0f, 0.0f};
  else if (modifier.type == ModifierType::Displace) modifier.params = {0.1f, 0.0f, 0.0f, 0.0f};
  else if (modifier.type == ModifierType::Weld) modifier.params = {0.01f, 0.0f, 0.0f, 0.0f};
  else if (modifier.type == ModifierType::Smooth) modifier.params = {2.0f, 0.5f, 0.0f, 0.0f};
  else if (modifier.type == ModifierType::Subdivision) modifier.params = {1.0f, 1.0f, 0.0f, 0.0f};
  else if (modifier.type == ModifierType::Screw) modifier.params = {1.0f, 24.0f, 360.0f, 0.0f};
  else if (modifier.type == ModifierType::Wireframe) modifier.params = {0.05f, 0.0f, 0.0f, 0.0f};
  else if (modifier.type == ModifierType::Decimate) modifier.params = {0.0f, 0.5f, 5.0f, 0.0f};
  else if (modifier.type == ModifierType::Shrinkwrap) modifier.params = {0.0f, 0.0f, -1.0f, 0.0f};
  else if (modifier.type == ModifierType::Lattice) modifier.params = {-1.0f, 0.0f, 0.0f, 0.0f};
  else if (modifier.type == ModifierType::Curve) modifier.params = {0.0f, -1.0f, 1.0f, 0.0f};
  else if (modifier.type == ModifierType::Skin) modifier.params = {0.1f, 0.0f, 0.0f, 0.0f};
  else if (modifier.type == ModifierType::Multires) modifier.params = {1.0f, 0.0f, 0.0f, 0.0f};
  else if (modifier.type == ModifierType::Remesh) modifier.params = {0.0f, 0.1f, 2.0f, 0.0f};
  else if (modifier.type == ModifierType::Boolean) {
    modifier.params = {0.0f, -1.0f, -1.0f, 0.0001f};
    for (int i = 0; i < static_cast<int>(state.objects.size()); ++i) {
      if (i != state.active) {
        modifier.params[1] = static_cast<float>(i);
        break;
      }
    }
  }
  else modifier.params = {1.0f, 0.0f, 0.0f, 0.0f};
  obj->modifiers.push_back(modifier);
  PushUndo(before, "Adicionar modificador");
  return true;
}

bool Document::RemoveModifier(int index) {
  Object* obj = ActiveObject();
  if (!obj || index < 0 || index >= static_cast<int>(obj->modifiers.size())) return false;
  const DocumentState before = state;
  obj->modifiers.erase(obj->modifiers.begin() + index);
  PushUndo(before, "Remover modificador");
  return true;
}

bool Document::MoveModifier(int index, int delta) {
  Object* obj = ActiveObject();
  if (!obj) return false;
  const int count = static_cast<int>(obj->modifiers.size());
  const int target = index + delta;
  if (index < 0 || index >= count || target < 0 || target >= count) return false;
  const DocumentState before = state;
  std::swap(obj->modifiers[index], obj->modifiers[target]);
  PushUndo(before, "Reordenar modificador");
  return true;
}

bool Document::ApplyModifiers() {
  Object* obj = ActiveObject();
  if (!obj || obj->modifiers.empty()) return false;
  const DocumentState before = state;
  obj->mesh = EvaluateObject(*obj, &state.objects);
  obj->modifiers.clear();
  state.sel.Resize(obj->mesh);
  state.sel.Clear();
  return CommitOp(before, "Aplicar modificadores", true);
}

bool Document::ApplyModifier(int index) {
  Object* obj = ActiveObject();
  if (!obj || index < 0 || index >= static_cast<int>(obj->modifiers.size())) return false;
  const DocumentState before = state;
  const int count = static_cast<int>(obj->modifiers.size());
  std::vector<Modifier> remaining;
  remaining.reserve(static_cast<size_t>(count - index - 1));
  for (int i = index + 1; i < count; ++i) remaining.push_back(obj->modifiers[static_cast<size_t>(i)]);
  Object baked = *obj;
  baked.modifiers.assign(obj->modifiers.begin(), obj->modifiers.begin() + index + 1);
  obj->mesh = EvaluateObject(baked, &state.objects);
  obj->modifiers = std::move(remaining);
  state.sel.Resize(obj->mesh);
  state.sel.Clear();
  return CommitOp(before, "Aplicar modificador", true);
}

bool Document::CopyModifiersToObject(int targetIndex) {
  Object* src = ActiveObject();
  if (!src) return false;
  if (targetIndex < 0 || targetIndex >= static_cast<int>(state.objects.size()) || targetIndex == state.active) {
    return false;
  }
  Object* dst = &state.objects[static_cast<size_t>(targetIndex)];
  const DocumentState before = state;
  dst->modifiers = src->modifiers;
  return CommitOp(before, "Copiar modificadores", true);
}

int Document::SaveModifierPreset(const std::string& name) {
  Object* obj = ActiveObject();
  if (!obj) return -1;
  std::string finalName = name;
  if (finalName.empty()) {
    int suffix = static_cast<int>(modifierPresets.size()) + 1;
    while (true) {
      char buffer[32];
      std::snprintf(buffer, sizeof(buffer), "Preset %d", suffix);
      finalName = buffer;
      bool taken = false;
      for (const ModifierPreset& preset : modifierPresets) {
        if (preset.name == finalName) {
          taken = true;
          break;
        }
      }
      if (!taken) break;
      ++suffix;
    }
  }
  for (size_t i = 0; i < modifierPresets.size(); ++i) {
    if (modifierPresets[i].name == finalName) {
      modifierPresets[i].stack = obj->modifiers;
      return static_cast<int>(i);
    }
  }
  ModifierPreset preset;
  preset.name = std::move(finalName);
  preset.stack = obj->modifiers;
  modifierPresets.push_back(std::move(preset));
  return static_cast<int>(modifierPresets.size()) - 1;
}

bool Document::ApplyModifierPreset(int index) {
  Object* obj = ActiveObject();
  if (!obj || index < 0 || index >= static_cast<int>(modifierPresets.size())) return false;
  const DocumentState before = state;
  obj->modifiers = modifierPresets[static_cast<size_t>(index)].stack;
  PushUndo(before, "Aplicar preset");
  return true;
}

bool Document::DeleteModifierPreset(int index) {
  if (index < 0 || index >= static_cast<int>(modifierPresets.size())) return false;
  modifierPresets.erase(modifierPresets.begin() + index);
  return true;
}

const ModifierPreset& Document::ModifierPresetAt(int index) const {
  static const ModifierPreset empty;
  if (index < 0 || index >= static_cast<int>(modifierPresets.size())) return empty;
  return modifierPresets[static_cast<size_t>(index)];
}

bool Document::SetModifierParam(int index, int param, float value) {
  Object* obj = ActiveObject();
  if (!obj || index < 0 || index >= static_cast<int>(obj->modifiers.size()) || param < 0 || param > 3) return false;
  const DocumentState before = state;
  Modifier& modifier = obj->modifiers[index];
  switch (modifier.type) {
    case ModifierType::Mirror:
      if (param == 0) modifier.params[0] = static_cast<float>(ClampInt(static_cast<int>(value + 0.5f), 1, 7));
      else if (param == 1) modifier.params[1] = value > 0.5f ? 1.0f : 0.0f;
      else return false;
      break;
    case ModifierType::Array:
      if (param == 0) modifier.params[0] = static_cast<float>(ClampInt(static_cast<int>(value + 0.5f), 2, 64));
      else modifier.params[param] = value;
      break;
    case ModifierType::Subdivision:
      if (param == 0) modifier.params[0] = static_cast<float>(ClampInt(static_cast<int>(value + 0.5f), 0, 4));
      else if (param == 1) modifier.params[1] = static_cast<float>(ClampInt(static_cast<int>(value + 0.5f), 0, 4));
      else if (param == 2) modifier.params[2] = value > 0.5f ? 1.0f : 0.0f;
      else return false;
      break;
    case ModifierType::Solidify:
      if (param == 0) modifier.params[0] = Clamp(value, -1.0f, 1.0f);
      else return false;
      break;
    case ModifierType::Triangulate:
      return false;
    case ModifierType::Bevel:
      if (param == 0) modifier.params[0] = Clamp(value, 0.001f, 0.5f);
      else if (param == 1) modifier.params[1] = static_cast<float>(ClampInt(static_cast<int>(value + 0.5f), 1, 8));
      else return false;
      break;
    case ModifierType::SimpleDeform: {
      if (param == 0) {
        const int mode = ClampInt(static_cast<int>(value + 0.5f), 0, 3);
        const int prev = static_cast<int>(modifier.params[0] + 0.5f);
        if (mode != prev) modifier.params[2] = mode == 1 ? 0.2f : 90.0f;
        modifier.params[0] = static_cast<float>(mode);
      } else if (param == 1) {
        modifier.params[1] = static_cast<float>(ClampInt(static_cast<int>(value + 0.5f), 0, 2));
      } else if (param == 2) {
        const int mode = static_cast<int>(modifier.params[0] + 0.5f);
        modifier.params[2] = (mode == 0 || mode == 2) ? Clamp(value, -720.0f, 720.0f) : Clamp(value, -1.0f, 1.0f);
      } else return false;
      break;
    }
    case ModifierType::Cast:
      if (param == 0) modifier.params[0] = static_cast<float>(ClampInt(static_cast<int>(value + 0.5f), 0, 2));
      else if (param == 1) modifier.params[1] = Clamp(value, 0.0f, 1.0f);
      else if (param == 2) modifier.params[2] = static_cast<float>(ClampInt(static_cast<int>(value + 0.5f), 0, 3));
      else return false;
      break;
    case ModifierType::Displace:
      if (param == 0) modifier.params[0] = Clamp(value, -2.0f, 2.0f);
      else if (param == 1) modifier.params[1] = static_cast<float>(ClampInt(static_cast<int>(value + 0.5f), 0, 3));
      else if (param == 2) modifier.params[2] = static_cast<float>(ClampInt(static_cast<int>(value + 0.5f), 0, 2));
      else if (param == 3) modifier.params[3] = static_cast<float>(ClampInt(static_cast<int>(value + 0.5f), 0, 2));
      else return false;
      break;
    case ModifierType::Weld:
      if (param == 0) modifier.params[0] = Clamp(value, 0.0005f, 0.5f);
      else if (param == 1) modifier.params[1] = static_cast<float>(ClampInt(static_cast<int>(value + 0.5f), 0, 1));
      else return false;
      break;
    case ModifierType::Smooth:
      if (param == 0) modifier.params[0] = static_cast<float>(ClampInt(static_cast<int>(value + 0.5f), 0, 12));
      else if (param == 1) modifier.params[1] = Clamp(value, 0.05f, 1.0f);
      else if (param == 2) modifier.params[2] = static_cast<float>(ClampInt(static_cast<int>(value + 0.5f), 0, 3));
      else return false;
      break;
    case ModifierType::Screw:
      if (param == 0) modifier.params[0] = static_cast<float>(ClampInt(static_cast<int>(value + 0.5f), 0, 2));
      else if (param == 1) modifier.params[1] = static_cast<float>(ClampInt(static_cast<int>(value + 0.5f), 3, 128));
      else if (param == 2) modifier.params[2] = Clamp(value, -720.0f, 720.0f);
      else if (param == 3) modifier.params[3] = Clamp(value, -2.0f, 2.0f);
      else return false;
      break;
    case ModifierType::Wireframe:
      if (param == 0) modifier.params[0] = Clamp(value, 0.001f, 1.0f);
      else if (param == 1) modifier.params[1] = value > 0.5f ? 1.0f : 0.0f;
      else return false;
      break;
    case ModifierType::Decimate:
      if (param == 0) modifier.params[0] = static_cast<float>(ClampInt(static_cast<int>(value + 0.5f), 0, 1));
      else if (param == 1) modifier.params[1] = Clamp(value, 0.05f, 1.0f);
      else if (param == 2) modifier.params[2] = Clamp(value, 0.0f, 90.0f);
      else if (param == 3) modifier.params[3] = Clamp(value, 0.0f, 1000000.0f);
      else return false;
      break;
    case ModifierType::Shrinkwrap:
      if (param == 0) modifier.params[0] = static_cast<float>(ClampInt(static_cast<int>(value + 0.5f), 0, 2));
      else if (param == 1) modifier.params[1] = Clamp(value, -1.0f, 1.0f);
      else if (param == 2) modifier.params[2] = value >= 0.0f ? static_cast<float>(static_cast<int>(value + 0.5f)) : -1.0f;
      else return false;
      break;
    case ModifierType::Lattice:
      if (param == 0) modifier.params[0] = value >= 0.0f ? static_cast<float>(static_cast<int>(value + 0.5f)) : -1.0f;
      else if (param == 1) modifier.params[1] = Clamp(value, 0.0f, 1.0f);
      else return false;
      break;
    case ModifierType::Curve:
      if (param == 0) modifier.params[0] = static_cast<float>(ClampInt(static_cast<int>(value + 0.5f), 0, 1));
      else if (param == 1) modifier.params[1] = value >= 0.0f ? static_cast<float>(static_cast<int>(value + 0.5f)) : -1.0f;
      else if (param == 2) modifier.params[2] = Clamp(value, 0.01f, 10.0f);
      else if (param == 3) modifier.params[3] = static_cast<float>(ClampInt(static_cast<int>(value + 0.5f), 0, 2));
      else return false;
      break;
    case ModifierType::Skin:
      if (param == 0) modifier.params[0] = Clamp(value, 0.001f, 2.0f);
      else if (param == 1) modifier.params[1] = static_cast<float>(ClampInt(static_cast<int>(value + 0.5f), 0, 4));
      else return false;
      break;
    case ModifierType::Multires:
      if (param == 0) modifier.params[0] = static_cast<float>(ClampInt(static_cast<int>(value + 0.5f), 1, 4));
      else return false;
      break;
    case ModifierType::Remesh:
      if (param == 0) modifier.params[0] = static_cast<float>(ClampInt(static_cast<int>(value + 0.5f), 0, 2));
      else if (param == 1) modifier.params[1] = Clamp(value, 0.005f, 2.0f);
      else if (param == 2) modifier.params[2] = static_cast<float>(ClampInt(static_cast<int>(value + 0.5f), 0, 10));
      else return false;
      break;
    case ModifierType::Boolean:
      if (param == 0) modifier.params[0] = static_cast<float>(ClampInt(static_cast<int>(value + 0.5f), 0, 2));
      else if (param == 1) modifier.params[1] = value >= 0.0f ? static_cast<float>(static_cast<int>(value + 0.5f)) : -1.0f;
      else if (param == 2) modifier.params[2] = value >= 0.0f ? static_cast<float>(static_cast<int>(value + 0.5f)) : -1.0f;
      else if (param == 3) modifier.params[3] = Clamp(value, 0.0f, 0.1f);
      else return false;
      break;
  }
  PushUndo(before, "Modificador");
  return true;
}

bool Document::SetModifierEnabled(int index, bool enabled) {
  Object* obj = ActiveObject();
  if (!obj || index < 0 || index >= static_cast<int>(obj->modifiers.size())) return false;
  const DocumentState before = state;
  obj->modifiers[index].enabled = enabled;
  PushUndo(before, "Modificador");
  return true;
}

bool Document::SetObjectText(int objectIndex, const std::string& text, float size) {
  if (objectIndex < 0 || objectIndex >= static_cast<int>(state.objects.size())) return false;
  Object& obj = state.objects[static_cast<size_t>(objectIndex)];
  if (!obj.isText) return false;
  const DocumentState before = state;
  obj.textValue = text;
  obj.textSize = Clamp(size, 0.1f, 10.0f);
  obj.mesh = MakeText(obj.textValue, obj.textSize);
  SyncMeshAttributes(obj.mesh);
  state.sel.Resize(obj.mesh);
  PushUndo(before, "Editar texto");
  return true;
}

int Document::AddBone(int armatureIndex, int parentIndex, const std::string& name) {
  if (armatureIndex < 0 || armatureIndex >= static_cast<int>(state.objects.size())) return -1;
  Object& armature = state.objects[static_cast<size_t>(armatureIndex)];
  if (!armature.isArmature) return -1;
  if (parentIndex < -1 || parentIndex >= static_cast<int>(armature.armature.bones.size())) return -1;
  const DocumentState before = state;
  Bone bone;
  bone.name = name.empty() ? "Osso" : name;
  bone.parent = parentIndex;
  if (parentIndex >= 0) {
    const Bone& parent = armature.armature.bones[static_cast<size_t>(parentIndex)];
    bone.head = parent.tail;
    bone.tail = parent.tail + Vec3{0.0f, 1.0f, 0.0f};
    bone.connected = true;
  }
  bone.nodeIndex = static_cast<int>(armature.armature.nodes.size());
  RigNode node;
  node.name = bone.name;
  node.parent = parentIndex >= 0 ? armature.armature.bones[static_cast<size_t>(parentIndex)].nodeIndex : -1;
  node.jointIndex = static_cast<int>(armature.armature.bones.size());
  node.translation = bone.head;
  armature.armature.nodes.push_back(std::move(node));
  armature.armature.bones.push_back(std::move(bone));
  state.active = armatureIndex;
  PushUndo(before, "Adicionar osso");
  return static_cast<int>(armature.armature.bones.size()) - 1;
}

bool Document::SetBoneTransform(int armatureIndex, int boneIndex, const Vec3& head, const Vec3& tail,
                                const Vec3& rotationDeg, const Vec3& scale) {
  if (armatureIndex < 0 || armatureIndex >= static_cast<int>(state.objects.size())) return false;
  Object& armature = state.objects[static_cast<size_t>(armatureIndex)];
  if (!armature.isArmature || boneIndex < 0 || boneIndex >= static_cast<int>(armature.armature.bones.size())) return false;
  const DocumentState before = state;
  Bone& bone = armature.armature.bones[static_cast<size_t>(boneIndex)];
  bone.head = head;
  bone.tail = tail;
  bone.rotation = rotationDeg;
  bone.scale = scale;
  if (bone.hasSkinMatrices) {
    const Quat qx = QuatFromAxisAngle({1.0f, 0.0f, 0.0f}, rotationDeg.x * kPi / 180.0f);
    const Quat qy = QuatFromAxisAngle({0.0f, 1.0f, 0.0f}, rotationDeg.y * kPi / 180.0f);
    const Quat qz = QuatFromAxisAngle({0.0f, 0.0f, 1.0f}, rotationDeg.z * kPi / 180.0f);
    bone.localRotation = QuatNormalize(QuatMultiply(qz, QuatMultiply(qy, qx)));
    bone.localScale = scale;
  }
  PushUndo(before, "Transformar osso");
  return true;
}

bool Document::SetArmaturePoseMode(int armatureIndex, bool enabled) {
  if (armatureIndex < 0 || armatureIndex >= static_cast<int>(state.objects.size())) return false;
  Object& armature = state.objects[static_cast<size_t>(armatureIndex)];
  if (!armature.isArmature || armature.armature.poseMode == enabled) return false;
  const DocumentState before = state;
  armature.armature.poseMode = enabled;
  PushUndo(before, enabled ? "Entrar no modo Pose" : "Sair do modo Pose");
  return true;
}

bool Document::SetCurrentFrame(int frame) {
  int next = std::max(1, frame);
  bool changed = false;
  for (Object& object : state.objects) {
    if (!object.isArmature) continue;
    next = ClampInt(next, object.armature.frameStart, object.armature.frameEnd);
    if (object.armature.currentFrame != next) {
      object.armature.currentFrame = next;
      changed = true;
    }
  }
  return changed;
}

int Document::CreateArmatureAction(int armatureIndex, const std::string& name) {
  if (armatureIndex < 0 || armatureIndex >= static_cast<int>(state.objects.size())) return -1;
  Object& object = state.objects[static_cast<size_t>(armatureIndex)];
  if (!object.isArmature || object.armature.actions.size() >= 1024) return -1;
  size_t first = 0, last = name.size();
  while (first < last && static_cast<unsigned char>(name[first]) <= 0x20) ++first;
  while (last > first && static_cast<unsigned char>(name[last - 1]) <= 0x20) --last;
  const std::string clean = name.substr(first, last - first);
  if (clean.empty()) return -1;
  for (const AnimationAction& action : object.armature.actions) if (action.name == clean) return -1;
  const DocumentState before = state;
  AnimationAction action;
  action.name = clean;
  object.armature.actions.push_back(std::move(action));
  object.armature.activeAction = static_cast<int>(object.armature.actions.size()) - 1;
  object.armature.frameStart = 1;
  object.armature.frameEnd = 120;
  object.armature.fps = 24.0f;
  object.armature.currentFrame = 1;
  state.active = armatureIndex;
  PushUndo(before, "Criar ação");
  InvalidateEvaluation();
  return object.armature.activeAction;
}

bool Document::SetActiveArmatureAction(int armatureIndex, int actionIndex) {
  if (armatureIndex < 0 || armatureIndex >= static_cast<int>(state.objects.size())) return false;
  Object& object = state.objects[static_cast<size_t>(armatureIndex)];
  if (!object.isArmature || actionIndex < 0 || actionIndex >= static_cast<int>(object.armature.actions.size())) return false;
  if (object.armature.activeAction == actionIndex) return true;
  const DocumentState before = state;
  const AnimationAction& action = object.armature.actions[static_cast<size_t>(actionIndex)];
  object.armature.activeAction = actionIndex;
  object.armature.frameStart = action.frameStart;
  object.armature.frameEnd = action.frameEnd;
  object.armature.fps = action.fps;
  object.armature.currentFrame = ClampInt(object.armature.currentFrame, action.frameStart, action.frameEnd);
  state.active = armatureIndex;
  PushUndo(before, "Selecionar ação");
  InvalidateEvaluation();
  return true;
}

bool Document::InsertBoneKeyframe(int armatureIndex, int boneIndex, int frame) {
  if (armatureIndex < 0 || armatureIndex >= static_cast<int>(state.objects.size())) return false;
  Object& armature = state.objects[static_cast<size_t>(armatureIndex)];
  if (!armature.isArmature || armature.armature.activeAction < 0 ||
      armature.armature.activeAction >= static_cast<int>(armature.armature.actions.size()) ||
      boneIndex < 0 || boneIndex >= static_cast<int>(armature.armature.bones.size())) return false;
  const DocumentState before = state;
  const int at = ClampInt(frame, armature.armature.frameStart, armature.armature.frameEnd);
  const Bone& bone = armature.armature.bones[static_cast<size_t>(boneIndex)];
  int nodeIndex = bone.nodeIndex;
  if (nodeIndex < 0 || nodeIndex >= static_cast<int>(armature.armature.nodes.size())) {
    nodeIndex = static_cast<int>(armature.armature.nodes.size());
    RigNode node;
    node.name = bone.name;
    node.parent = bone.parent >= 0 ? armature.armature.bones[static_cast<size_t>(bone.parent)].nodeIndex : -1;
    node.jointIndex = boneIndex;
    node.translation = bone.head;
    armature.armature.nodes.push_back(std::move(node));
    armature.armature.bones[static_cast<size_t>(boneIndex)].nodeIndex = nodeIndex;
  }

  Vec3 translation = bone.head;
  Quat rotation = QuatFromEulerDeg(bone.rotation.x, bone.rotation.y, bone.rotation.z);
  Vec3 scale = bone.scale;
  if (bone.hasSkinMatrices) {
    rotation = bone.localRotation;
    scale = bone.localScale;
    if (bone.parent >= 0 && bone.parent < static_cast<int>(armature.armature.bones.size())) {
      const Bone& parent = armature.armature.bones[static_cast<size_t>(bone.parent)];
      const Mat4 parentWorld = Mat4FromTRS(parent.head, parent.localRotation, parent.localScale);
      Mat4 inverseParent;
      if (!Mat4InvertAffine(parentWorld, &inverseParent)) return false;
      const Vec4 local = Mat4MulVec4(inverseParent, {bone.head.x, bone.head.y, bone.head.z, 1.0f});
      translation = {local.x, local.y, local.z};
    }
  } else {
    const Vec3 axis = bone.tail - bone.head;
    if (LengthSq(axis) < 1.0e-12f) return false;
    const Vec3 direction = Normalize(axis);
    const float dot = Clamp(direction.y, -1.0f, 1.0f);
    Quat align;
    if (dot < -0.999999f) align = QuatFromAxisAngle({1.0f, 0.0f, 0.0f}, kPi);
    else {
      const Vec3 cross = Cross({0.0f, 1.0f, 0.0f}, direction);
      align = QuatNormalize({cross.x, cross.y, cross.z, 1.0f + dot});
    }
    rotation = QuatNormalize(QuatMultiply(align, rotation));
    if (bone.parent >= 0 && bone.parent < static_cast<int>(armature.armature.bones.size())) {
      const Bone& parent = armature.armature.bones[static_cast<size_t>(bone.parent)];
      const Mat4 parentWorld = Mat4FromTRS(parent.head,
          QuatMultiply(QuatFromEulerDeg(parent.rotation.x, parent.rotation.y, parent.rotation.z), QuatIdentity()), parent.scale);
      Mat4 inverseParent;
      if (!Mat4InvertAffine(parentWorld, &inverseParent)) return false;
      const Vec4 local = Mat4MulVec4(inverseParent, {bone.head.x, bone.head.y, bone.head.z, 1.0f});
      translation = {local.x, local.y, local.z};
    }
  }
  if (!std::isfinite(translation.x) || !std::isfinite(translation.y) || !std::isfinite(translation.z) ||
      !std::isfinite(rotation.x) || !std::isfinite(rotation.y) || !std::isfinite(rotation.z) ||
      !std::isfinite(rotation.w) || !std::isfinite(scale.x) || !std::isfinite(scale.y) || !std::isfinite(scale.z)) return false;
  rotation = QuatNormalize(rotation);
  AnimationAction& action = armature.armature.actions[static_cast<size_t>(armature.armature.activeAction)];
  const auto upsert = [&](AnimationPath path, const Vec3& vector, const Quat& quaternion) {
    auto track = std::find_if(action.tracks.begin(), action.tracks.end(), [&](const AnimationTrack& candidate) {
      return candidate.nodeIndex == nodeIndex && candidate.path == path;
    });
    if (track == action.tracks.end()) {
      action.tracks.push_back(AnimationTrack{nodeIndex, path, AnimationInterpolation::Linear, {}});
      track = action.tracks.end() - 1;
    }
    auto key = std::find_if(track->keys.begin(), track->keys.end(), [&](const AnimationKey& candidate) { return candidate.frame == at; });
    AnimationKey value;
    value.frame = at;
    value.vector = vector;
    value.quaternion = quaternion;
    if (key == track->keys.end()) track->keys.push_back(std::move(value));
    else *key = std::move(value);
    std::sort(track->keys.begin(), track->keys.end(), [](const AnimationKey& a, const AnimationKey& b) { return a.frame < b.frame; });
  };
  upsert(AnimationPath::Translation, translation, QuatIdentity());
  upsert(AnimationPath::Rotation, {}, rotation);
  upsert(AnimationPath::Scale, scale, QuatIdentity());
  armature.armature.currentFrame = at;
  PushUndo(before, "Inserir quadro-chave");
  InvalidateEvaluation();
  return true;
}

bool Document::SetArmatureFrameRange(int armatureIndex, int start, int end, float fps) {
  if (armatureIndex < 0 || armatureIndex >= static_cast<int>(state.objects.size())) return false;
  Object& armature = state.objects[static_cast<size_t>(armatureIndex)];
  if (!armature.isArmature || start < 1 || end < start || fps <= 0.0f) return false;
  const DocumentState before = state;
  armature.armature.frameStart = start;
  armature.armature.frameEnd = end;
  armature.armature.fps = fps;
  armature.armature.currentFrame = ClampInt(armature.armature.currentFrame, start, end);
  if (armature.armature.activeAction >= 0 && armature.armature.activeAction < static_cast<int>(armature.armature.actions.size())) {
    AnimationAction& action = armature.armature.actions[static_cast<size_t>(armature.armature.activeAction)];
    action.frameStart = start;
    action.frameEnd = end;
    action.fps = fps;
  }
  PushUndo(before, "Configurar animação");
  return true;
}

bool Document::BindObjectToArmature(int objectIndex, int armatureIndex) {
  if (objectIndex < 0 || objectIndex >= static_cast<int>(state.objects.size()) ||
      armatureIndex < 0 || armatureIndex >= static_cast<int>(state.objects.size()) || objectIndex == armatureIndex) return false;
  const Object& armatureObject = state.objects[static_cast<size_t>(armatureIndex)];
  const Object& object = state.objects[static_cast<size_t>(objectIndex)];
  const Armature& armature = armatureObject.armature;
  if (!armatureObject.isArmature || object.isArmature || armature.bones.empty()) return false;

  const auto finiteVec = [](const Vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
  };
  const auto finiteMatrix = [](const Mat4& m) {
    for (float value : m.m) if (!std::isfinite(value)) return false;
    return true;
  };
  const Mat4 meshBindWorld = ObjectWorldMatrix(object, state.objects);
  const Mat4 armatureWorld = ObjectWorldMatrix(armatureObject, state.objects);
  Mat4 inverseMeshWorld, inverseArmatureWorld;
  if (!finiteMatrix(meshBindWorld) || !finiteMatrix(armatureWorld) ||
      !Mat4InvertAffine(meshBindWorld, &inverseMeshWorld) ||
      !Mat4InvertAffine(armatureWorld, &inverseArmatureWorld) ||
      !finiteMatrix(inverseMeshWorld) || !finiteMatrix(inverseArmatureWorld)) return false;

  ArmatureBinding binding;
  binding.armatureIndex = armatureIndex;
  binding.meshBindWorld = meshBindWorld;
  binding.skinJointOrder.reserve(armature.bones.size());
  binding.inverseBind.reserve(armature.bones.size());
  std::vector<Mat4> worldBind(armature.bones.size());
  std::vector<uint8_t> ready(armature.bones.size(), 0);
  std::vector<size_t> chain;
  for (size_t start = 0; start < armature.bones.size(); ++start) {
    if (ready[start]) continue;
    chain.clear();
    size_t current = start;
    while (!ready[current]) {
      const Bone& bone = armature.bones[current];
      if (bone.parent < -1 || bone.parent >= static_cast<int>(armature.bones.size()) ||
          bone.parent == static_cast<int>(current) || !finiteVec(bone.head) || !finiteVec(bone.tail) ||
          !finiteVec(bone.rotation) || !finiteVec(bone.scale) ||
          LengthSq(bone.tail - bone.head) < 1.0e-12f ||
          std::fabs(bone.scale.x) < 1.0e-12f || std::fabs(bone.scale.y) < 1.0e-12f ||
          std::fabs(bone.scale.z) < 1.0e-12f) return false;
      chain.push_back(current);
      if (bone.parent < 0) break;
      current = static_cast<size_t>(bone.parent);
      if (std::find(chain.begin(), chain.end(), current) != chain.end()) return false;
    }
    while (!chain.empty()) {
      const size_t index = chain.back();
      chain.pop_back();
      const Bone& bone = armature.bones[index];
      const Vec3 direction = Normalize(bone.tail - bone.head);
      const float dot = Clamp(direction.y, -1.0f, 1.0f);
      Quat qAlign;
      if (dot < -0.999999f) qAlign = QuatFromAxisAngle({1.0f, 0.0f, 0.0f}, kPi);
      else {
        const Vec3 cross = Cross({0.0f, 1.0f, 0.0f}, direction);
        qAlign = QuatNormalize({cross.x, cross.y, cross.z, 1.0f + dot});
      }
      const Quat qx = QuatFromAxisAngle({1.0f, 0.0f, 0.0f}, bone.rotation.x * kPi / 180.0f);
      const Quat qy = QuatFromAxisAngle({0.0f, 1.0f, 0.0f}, bone.rotation.y * kPi / 180.0f);
      const Quat qz = QuatFromAxisAngle({0.0f, 0.0f, 1.0f}, bone.rotation.z * kPi / 180.0f);
      const Quat rotation = QuatNormalize(QuatMultiply(qAlign, QuatMultiply(qz, QuatMultiply(qy, qx))));
      const Mat4 desiredWorld = Mat4FromTRS(bone.head, rotation, bone.scale);
      Mat4 localBind = desiredWorld;
      if (bone.parent >= 0) {
        Mat4 inverseParent;
        if (!Mat4InvertAffine(worldBind[static_cast<size_t>(bone.parent)], &inverseParent)) return false;
        localBind = Mat4Multiply(inverseParent, desiredWorld);
      }
      worldBind[index] = bone.parent >= 0
                             ? Mat4Multiply(worldBind[static_cast<size_t>(bone.parent)], localBind)
                             : localBind;
      if (!finiteMatrix(worldBind[index])) return false;
      ready[index] = 1;
    }
  }
  for (size_t bi = 0; bi < armature.bones.size(); ++bi) {
    const Mat4 jointWorldBind = Mat4Multiply(armatureWorld, worldBind[bi]);
    Mat4 inverseJointWorldBind;
    if (!finiteMatrix(jointWorldBind) || !Mat4InvertAffine(jointWorldBind, &inverseJointWorldBind)) return false;
    const Mat4 inverseBind = Mat4Multiply(inverseJointWorldBind, meshBindWorld);
    if (!finiteMatrix(inverseBind)) return false;
    binding.skinJointOrder.push_back(static_cast<int>(bi));
    binding.inverseBind.push_back(inverseBind);
  }

  std::vector<VertexGroup> groups;
  groups.reserve(armature.bones.size());
  for (const Bone& bone : armature.bones) {
    VertexGroup group;
    group.name = bone.name;
    group.weights.assign(object.mesh.positions.size(), 0.0f);
    groups.push_back(std::move(group));
  }
  for (size_t vi = 0; vi < object.mesh.positions.size(); ++vi) {
    int best = -1;
    float bestDistance = std::numeric_limits<float>::max();
    for (size_t bi = 0; bi < armature.bones.size(); ++bi) {
      const Bone& bone = armature.bones[bi];
      const Vec3 delta = object.mesh.positions[vi] - bone.head;
      const float distance = LengthSq(delta);
      if (distance < bestDistance) { bestDistance = distance; best = static_cast<int>(bi); }
    }
    if (best >= 0) groups[static_cast<size_t>(best)].weights[vi] = 1.0f;
  }

  const DocumentState before = state;
  Object& boundObject = state.objects[static_cast<size_t>(objectIndex)];
  boundObject.armatureBinding = armatureIndex;
  boundObject.armatureBindingData = std::move(binding);
  boundObject.mesh.vertexGroups = std::move(groups);
  PushUndo(before, "Vincular armadura");
  InvalidateEvaluation();
  return true;
}

bool Document::SetObjectParent(int childIndex, int parentIndex) {
  if (childIndex < 0 || childIndex >= static_cast<int>(state.objects.size())) return false;
  if (parentIndex < -1 || parentIndex >= static_cast<int>(state.objects.size())) return false;
  if (parentIndex == childIndex) {
    lastError = "Um objeto não pode ser pai de si mesmo";
    return false;
  }
  int walk = parentIndex;
  int guard = 0;
  while (walk >= 0 && walk < static_cast<int>(state.objects.size()) && guard < 64) {
    if (walk == childIndex) {
      lastError = "Hierarquia circular não permitida";
      return false;
    }
    walk = state.objects[static_cast<size_t>(walk)].parent;
    ++guard;
  }
  if (state.objects[static_cast<size_t>(childIndex)].parent == parentIndex) return true;
  const DocumentState before = state;
  state.objects[static_cast<size_t>(childIndex)].parent = parentIndex;
  PushUndo(before, "Hierarquia");
  return true;
}

int Document::AddCollection(const std::string& name) {
  std::string clean = name;
  while (!clean.empty() && (clean.front() == ' ' || clean.front() == '\t')) clean.erase(clean.begin());
  while (!clean.empty() && (clean.back() == ' ' || clean.back() == '\t')) clean.pop_back();
  if (clean.empty()) clean = "Coleção";
  for (const Collection& c : state.collections) {
    if (c.name == clean) clean += " 2";
  }
  const DocumentState before = state;
  state.collections.push_back({clean, true});
  PushUndo(before, "Adicionar coleção");
  return static_cast<int>(state.collections.size()) - 1;
}

bool Document::SetCollectionVisible(int index, bool visible) {
  if (index < 0 || index >= static_cast<int>(state.collections.size())) return false;
  if (state.collections[static_cast<size_t>(index)].visible == visible) return true;
  const DocumentState before = state;
  state.collections[static_cast<size_t>(index)].visible = visible;
  PushUndo(before, "Visibilidade da coleção");
  return true;
}

bool Document::RenameCollection(int index, const std::string& newName) {
  if (index < 0 || index >= static_cast<int>(state.collections.size())) return false;
  std::string clean = newName;
  while (!clean.empty() && (clean.front() == ' ' || clean.front() == '\t')) clean.erase(clean.begin());
  while (!clean.empty() && (clean.back() == ' ' || clean.back() == '\t')) clean.pop_back();
  if (clean.empty() || clean == state.collections[static_cast<size_t>(index)].name) return false;
  const DocumentState before = state;
  state.collections[static_cast<size_t>(index)].name = clean;
  PushUndo(before, "Renomear coleção");
  return true;
}

bool Document::SetObjectCollection(int objectIndex, int collectionIndex) {
  if (objectIndex < 0 || objectIndex >= static_cast<int>(state.objects.size())) return false;
  if (state.collections.empty()) state.collections.push_back(Collection{});
  collectionIndex = ClampInt(collectionIndex, 0, static_cast<int>(state.collections.size()) - 1);
  if (state.objects[static_cast<size_t>(objectIndex)].collection == collectionIndex) return true;
  const DocumentState before = state;
  state.objects[static_cast<size_t>(objectIndex)].collection = collectionIndex;
  PushUndo(before, "Mover para coleção");
  return true;
}

bool Document::ObjectIsVisible(int index) const {
  if (index < 0 || index >= static_cast<int>(state.objects.size())) return false;
  return ObjectEffectivelyVisible(state.objects[static_cast<size_t>(index)], state.objects, state.collections);
}

bool Document::ObjectHasChildren(int index) const {
  for (const Object& o : state.objects) {
    if (o.parent == index) return true;
  }
  return false;
}

Mat4 Document::ActiveWorldMatrix() const {
  const Object* obj = ActiveObject();
  if (!obj) return Mat4Identity();
  for (size_t i = 0; i < state.objects.size(); ++i) {
    if (&state.objects[i] == obj) return ObjectWorldMatrix(*obj, state.objects);
  }
  return ObjectLocalMatrix(*obj);
}

int Document::AddMaterialSlot() {
  Object* obj = ActiveObject();
  if (!obj) return -1;
  const DocumentState before = state;
  Material extra;
  extra.color = {0.55f, 0.60f, 0.68f};
  obj->extraMaterials.push_back(extra);
  const int slot = obj->MaterialCount() - 1;
  obj->activeMaterialSlot = slot;
  PushUndo(before, "Adicionar material");
  return slot;
}

bool Document::RemoveMaterialSlot(int slot) {
  Object* obj = ActiveObject();
  if (!obj || slot <= 0 || slot >= obj->MaterialCount()) return false;
  const DocumentState before = state;
  obj->extraMaterials.erase(obj->extraMaterials.begin() + (slot - 1));
  Mesh& mesh = obj->mesh;
  if (mesh.faceMaterial.size() == mesh.faces.size()) {
    for (uint16_t& m : mesh.faceMaterial) {
      if (m == slot) m = 0;
      else if (m > slot) m = static_cast<uint16_t>(m - 1);
    }
  }
  obj->activeMaterialSlot = ClampInt(obj->activeMaterialSlot, 0, obj->MaterialCount() - 1);
  PushUndo(before, "Remover material");
  return true;
}

bool Document::SetMaterialSlot(int slot, const Material& value) {
  Object* obj = ActiveObject();
  if (!obj || slot < 0 || slot >= obj->MaterialCount()) return false;
  const DocumentState before = state;
  const int objIndex = state.active;
  Material next = value;
  next.color = {Clamp(next.color.x, 0.0f, 1.0f), Clamp(next.color.y, 0.0f, 1.0f), Clamp(next.color.z, 0.0f, 1.0f)};
  next.roughness = Clamp(next.roughness, 0.0f, 1.0f);
  next.metalness = Clamp(next.metalness, 0.0f, 1.0f);
  next.emissive = {Clamp(next.emissive.x, 0.0f, 1.0f), Clamp(next.emissive.y, 0.0f, 1.0f),
                   Clamp(next.emissive.z, 0.0f, 1.0f)};
  next.emissionStrength = Clamp(next.emissionStrength, 0.0f, 20.0f);
  next.opacity = Clamp(next.opacity, 0.0f, 1.0f);
  next.normalStrength = Clamp(next.normalStrength, 0.0f, 4.0f);
  next.occlusionStrength = Clamp(next.occlusionStrength, 0.0f, 1.0f);
  next.mapMode = ClampInt(next.mapMode, 0, 4);
  next.scaleU = Clamp(next.scaleU, -64.0f, 64.0f);
  next.scaleV = Clamp(next.scaleV, -64.0f, 64.0f);
  next.offsetU = Clamp(next.offsetU, -64.0f, 64.0f);
  next.offsetV = Clamp(next.offsetV, -64.0f, 64.0f);
  next.rotation = Clamp(next.rotation, -64.0f, 64.0f);
  if (next.useNodes) {
    CompileMaterialGraph(state, next, "o" + std::to_string(objIndex) + "_s" + std::to_string(slot));
  } else if (!next.paintLayers.empty()) {
    next.paintBaseColor = next.color;
    next.paintBaseImage = -1;
    ApplyPaintComposite(state, next, "o" + std::to_string(objIndex) + "_s" + std::to_string(slot));
  }
  obj = ActiveObject();
  if (!obj || slot >= obj->MaterialCount()) return false;
  obj->MaterialSlot(slot) = next;
  PushUndo(before, "Material");
  return true;
}

bool Document::AssignMaterialSlot(int slot, bool selectedFacesOnly) {
  Object* obj = ActiveObject();
  if (!obj || slot < 0 || slot >= obj->MaterialCount()) return false;
  Mesh& mesh = obj->mesh;
  if (mesh.faces.empty()) return false;
  const DocumentState before = state;
  if (mesh.faceMaterial.size() != mesh.faces.size()) mesh.faceMaterial.assign(mesh.faces.size(), 0);
  bool any = false;
  if (selectedFacesOnly && state.mode == SelectionMode::Face && state.sel.faces.size() == mesh.faces.size()) {
    for (size_t f = 0; f < mesh.faces.size(); ++f) {
      if (state.sel.faces[f]) {
        mesh.faceMaterial[f] = static_cast<uint16_t>(slot);
        any = true;
      }
    }
  }
  if (!any) {
    std::fill(mesh.faceMaterial.begin(), mesh.faceMaterial.end(), static_cast<uint16_t>(slot));
  }
  obj->activeMaterialSlot = slot;
  PushUndo(before, "Atribuir material");
  return true;
}

bool Document::SetActiveMaterialSlot(int slot) {
  Object* obj = ActiveObject();
  if (!obj) return false;
  slot = ClampInt(slot, 0, obj->MaterialCount() - 1);
  if (obj->activeMaterialSlot == slot) return true;
  obj->activeMaterialSlot = slot;
  return true;
}

int Document::AddImageAsset(const std::string& name, const std::string& mime, std::vector<uint8_t> bytes) {
  ImageAsset asset;
  asset.name = name;
  asset.mime = mime;
  asset.bytes = std::move(bytes);
  state.images.push_back(std::move(asset));
  return static_cast<int>(state.images.size()) - 1;
}

int Document::AddImageAssetUndo(const std::string& name, const std::string& mime, std::vector<uint8_t> bytes) {
  if (bytes.empty()) return -1;
  const DocumentState before = state;
  if (state.images.size() >= 4096) return -1;
  const int index = AddImageAsset(name, mime, std::move(bytes));
  PushUndo(before, "Adicionar imagem");
  return index;
}

int Document::AddProceduralTexture(int kind, int width, int height, int seed, float scale, Vec3 colorA, Vec3 colorB) {
  kind = ClampInt(kind, 0, kMaxProceduralTexture);
  width = ClampInt(width, 16, 1024);
  height = ClampInt(height, 16, 1024);
  static const char* kNames[] = {"Ruído", "Voronoi", "Onda", "Tabuleiro", "Gradiente", "Musgrave", "Ruído fractal"};
  int next = 1;
  for (const ImageAsset& image : state.images) {
    if (image.name.rfind("Procedural ", 0) == 0) next++;
  }
  const std::string name = std::string("Procedural ") + kNames[kind] + " " + std::to_string(next);
  std::vector<uint8_t> bytes = GenerateProceduralTexture(kind, width, height, seed, scale, colorA, colorB);
  if (bytes.empty()) return -1;
  return AddImageAssetUndo(name, "image/x-caligo-rgba", std::move(bytes));
}

namespace {
Material* ActiveMaterialSlot(Document& doc) {
  Object* obj = doc.ActiveObject();
  if (!obj) return nullptr;
  const int slot = ClampInt(obj->activeMaterialSlot, 0, obj->MaterialCount() - 1);
  return &obj->MaterialSlot(slot);
}
std::string ActiveMaterialPrefix(const Document& doc) {
  const Object* obj = doc.ActiveObject();
  const int slot = obj ? ClampInt(obj->activeMaterialSlot, 0, std::max(0, obj->MaterialCount() - 1)) : 0;
  return "o" + std::to_string(doc.state.active) + "_s" + std::to_string(slot);
}
bool WouldCreateCycle(const Material& mat, int fromNode, int toNode) {
  if (fromNode == toNode) return true;
  std::vector<int> stack{toNode};
  std::vector<int> seen;
  while (!stack.empty()) {
    const int current = stack.back();
    stack.pop_back();
    if (current == fromNode) return true;
    if (std::find(seen.begin(), seen.end(), current) != seen.end()) continue;
    seen.push_back(current);
    for (const MaterialLink& link : mat.links) {
      if (link.fromNode == current) stack.push_back(link.toNode);
    }
  }
  return false;
}
}  // namespace

bool Document::SetMaterialNodesEnabled(bool enabled) {
  Object* obj = ActiveObject();
  if (!obj) return false;
  Material* mat = ActiveMaterialSlot(*this);
  if (!mat) return false;
  if (mat->useNodes == enabled) return true;
  const DocumentState before = state;
  if (enabled) {
    mat->useNodes = true;
    if (mat->nodes.empty()) CreateDefaultMaterialGraph(*mat);
    CompileMaterialGraph(state, *mat, ActiveMaterialPrefix(*this));
  } else {
    mat->useNodes = false;
    if (!mat->paintLayers.empty()) {
      mat->color = mat->paintBaseColor;
      mat->baseColorImage = mat->paintBaseImage;
      ApplyPaintComposite(state, *mat, ActiveMaterialPrefix(*this));
    }
  }
  PushUndo(before, enabled ? "Ativar nós do material" : "Desativar nós do material");
  return true;
}

bool Document::SetMaterialGraph(std::vector<MaterialNode> nodes, std::vector<MaterialLink> links) {
  Material* mat = ActiveMaterialSlot(*this);
  if (!mat) return false;
  Material candidate = *mat;
  candidate.nodes = std::move(nodes);
  candidate.links = std::move(links);
  candidate.useNodes = true;
  if (!IsMaterialGraphValid(candidate)) return false;
  const DocumentState before = state;
  CompileMaterialGraph(state, candidate, ActiveMaterialPrefix(*this));
  *ActiveMaterialSlot(*this) = candidate;
  PushUndo(before, "Editar nós do material");
  return true;
}

bool Document::MaterialResetGraph() {
  Material* mat = ActiveMaterialSlot(*this);
  if (!mat) return false;
  const DocumentState before = state;
  Material candidate = *mat;
  CreateDefaultMaterialGraph(candidate);
  candidate.useNodes = true;
  CompileMaterialGraph(state, candidate, ActiveMaterialPrefix(*this));
  *ActiveMaterialSlot(*this) = candidate;
  PushUndo(before, "Redefinir nós do material");
  return true;
}

int Document::MaterialAddNode(MaterialNodeType type, float x, float y) {
  Material* mat = ActiveMaterialSlot(*this);
  if (!mat || !mat->useNodes) return -1;
  if (static_cast<int>(type) < 0 || static_cast<int>(type) > kMaxMaterialNodeType) return -1;
  int nextId = 1;
  for (const MaterialNode& n : mat->nodes) nextId = std::max(nextId, n.id + 1);
  const DocumentState before = state;
  mat->nodes.push_back(MakeMaterialNode(type, nextId, x, y));
  CompileMaterialGraph(state, *mat, ActiveMaterialPrefix(*this));
  PushUndo(before, "Adicionar nó");
  return nextId;
}

bool Document::MaterialRemoveNode(int nodeId) {
  Material* mat = ActiveMaterialSlot(*this);
  if (!mat || !mat->useNodes) return false;
  bool found = false;
  for (const MaterialNode& n : mat->nodes) {
    if (n.id == nodeId) {
      found = true;
      if (n.type == MaterialNodeType::Output || n.type == MaterialNodeType::Principled) return false;
    }
  }
  if (!found) return false;
  const DocumentState before = state;
  mat->nodes.erase(std::remove_if(mat->nodes.begin(), mat->nodes.end(),
                                  [&](const MaterialNode& n) { return n.id == nodeId; }),
                   mat->nodes.end());
  mat->links.erase(std::remove_if(mat->links.begin(), mat->links.end(),
                                  [&](const MaterialLink& l) { return l.fromNode == nodeId || l.toNode == nodeId; }),
                   mat->links.end());
  CompileMaterialGraph(state, *mat, ActiveMaterialPrefix(*this));
  PushUndo(before, "Remover nó");
  return true;
}

bool Document::MaterialUpdateNode(const MaterialNode& node) {
  Material* mat = ActiveMaterialSlot(*this);
  if (!mat || !mat->useNodes) return false;
  int index = -1;
  for (int i = 0; i < static_cast<int>(mat->nodes.size()); ++i) {
    if (mat->nodes[static_cast<size_t>(i)].id == node.id) index = i;
  }
  if (index < 0) return false;
  MaterialNode next = node;
  next.type = mat->nodes[static_cast<size_t>(index)].type;
  next.params[0] = std::isfinite(next.params[0]) ? next.params[0] : 0.0f;
  for (float& p : next.params) p = std::isfinite(p) ? p : 0.0f;
  if (next.type == MaterialNodeType::Image && next.params[0] >= -1.0f) {
    next.params[0] = static_cast<float>(ClampInt(static_cast<int>(next.params[0] + 0.5f), -1,
                                                std::max(-1, static_cast<int>(state.images.size()) - 1)));
  }
  const DocumentState before = state;
  mat->nodes[static_cast<size_t>(index)] = next;
  CompileMaterialGraph(state, *mat, ActiveMaterialPrefix(*this));
  PushUndo(before, "Editar nó");
  return true;
}

bool Document::MaterialMoveNode(int nodeId, float x, float y) {
  Material* mat = ActiveMaterialSlot(*this);
  if (!mat || !mat->useNodes) return false;
  for (MaterialNode& n : mat->nodes) {
    if (n.id == nodeId) {
      const DocumentState before = state;
      n.x = Clamp(x, 0.0f, 4000.0f);
      n.y = Clamp(y, 0.0f, 4000.0f);
      PushUndo(before, "Mover nó");
      return true;
    }
  }
  return false;
}

bool Document::MaterialAddLink(int fromNode, int fromSocket, int toNode, int toSocket) {
  Material* mat = ActiveMaterialSlot(*this);
  if (!mat || !mat->useNodes) return false;
  const int fromIndex = FindMaterialNode(*mat, fromNode);
  const int toIndex = FindMaterialNode(*mat, toNode);
  if (fromIndex < 0 || toIndex < 0 || fromIndex == toIndex) return false;
  Material candidate = *mat;
  // One incoming link per input socket; a new link replaces the old one.
  candidate.links.erase(std::remove_if(candidate.links.begin(), candidate.links.end(),
                                       [&](const MaterialLink& l) { return l.toNode == toNode && l.toSocket == toSocket; }),
                        candidate.links.end());
  candidate.links.push_back({fromNode, fromSocket, toNode, toSocket});
  if (!IsMaterialGraphValid(candidate) || WouldCreateCycle(candidate, fromNode, toNode)) return false;
  if (WouldCreateCycle(*mat, fromNode, toNode)) return false;
  const DocumentState before = state;
  CompileMaterialGraph(state, candidate, ActiveMaterialPrefix(*this));
  *ActiveMaterialSlot(*this) = candidate;
  PushUndo(before, "Conectar nós");
  return true;
}

bool Document::MaterialRemoveLink(int linkIndex) {
  Material* mat = ActiveMaterialSlot(*this);
  if (!mat || !mat->useNodes || linkIndex < 0 || linkIndex >= static_cast<int>(mat->links.size())) return false;
  const DocumentState before = state;
  mat->links.erase(mat->links.begin() + linkIndex);
  CompileMaterialGraph(state, *mat, ActiveMaterialPrefix(*this));
  PushUndo(before, "Desconectar nós");
  return true;
}

bool Document::SetSelectedEdgesMark(uint8_t flag, bool enabled) {
  Object* obj = ActiveObject();
  if (!obj || state.sel.edges.empty()) return false;
  const DocumentState before = state;
  bool changed = false;
  for (uint64_t key : state.sel.edges) {
    EdgeAttribute attr;
    if (const EdgeAttribute* existing = FindEdgeAttribute(obj->mesh, key)) attr = *existing;
    attr.key = key;
    const uint8_t next = enabled ? static_cast<uint8_t>(attr.flags | flag) : static_cast<uint8_t>(attr.flags & ~flag);
    if (next != attr.flags) {
      attr.flags = next;
      SetEdgeAttribute(obj->mesh, key, attr);
      changed = true;
    }
  }
  if (changed) PushUndo(before, "Marcar aresta");
  return changed;
}

bool Document::SetSelectedEdgesCrease(float crease) {
  Object* obj = ActiveObject();
  if (!obj || state.sel.edges.empty()) return false;
  const DocumentState before = state;
  bool changed = false;
  crease = Clamp(crease, 0.0f, 1.0f);
  for (uint64_t key : state.sel.edges) {
    EdgeAttribute attr;
    if (const EdgeAttribute* existing = FindEdgeAttribute(obj->mesh, key)) attr = *existing;
    attr.key = key;
    if (std::fabs(attr.crease - crease) > 1.0e-6f) {
      attr.crease = crease;
      SetEdgeAttribute(obj->mesh, key, attr);
      changed = true;
    }
  }
  if (changed) PushUndo(before, "Crease da aresta");
  return changed;
}

bool Document::SetSelectedEdgesBevelWeight(float weight) {
  Object* obj = ActiveObject();
  if (!obj || state.sel.edges.empty()) return false;
  const DocumentState before = state;
  bool changed = false;
  weight = Clamp(weight, 0.0f, 1.0f);
  for (uint64_t key : state.sel.edges) {
    EdgeAttribute attr;
    if (const EdgeAttribute* existing = FindEdgeAttribute(obj->mesh, key)) attr = *existing;
    attr.key = key;
    if (std::fabs(attr.bevelWeight - weight) > 1.0e-6f) {
      attr.bevelWeight = weight;
      SetEdgeAttribute(obj->mesh, key, attr);
      changed = true;
    }
  }
  if (changed) PushUndo(before, "Peso de bisel");
  return changed;
}

bool Document::ClearSelectedEdgeMarks() {
  Object* obj = ActiveObject();
  if (!obj || state.sel.edges.empty()) return false;
  const DocumentState before = state;
  bool changed = false;
  for (uint64_t key : state.sel.edges) {
    if (FindEdgeAttribute(obj->mesh, key)) {
      RemoveEdgeAttribute(obj->mesh, key);
      changed = true;
    }
  }
  if (changed) PushUndo(before, "Limpar marcas");
  return changed;
}

int Document::AddActiveVertexGroup(const std::string& name) {
  Object* obj = ActiveObject();
  if (!obj) return -1;
  std::string clean = name;
  while (!clean.empty() && (clean.front() == ' ' || clean.front() == '\t')) clean.erase(clean.begin());
  while (!clean.empty() && (clean.back() == ' ' || clean.back() == '\t')) clean.pop_back();
  if (clean.empty()) clean = "Grupo";
  const DocumentState before = state;
  const int index = AddVertexGroup(obj->mesh, clean);
  PushUndo(before, "Adicionar grupo de vértices");
  return index;
}

bool Document::AssignSelectionToVertexGroup(int group, float weight) {
  Object* obj = ActiveObject();
  if (!obj || group < 0 || group >= static_cast<int>(obj->mesh.vertexGroups.size())) return false;
  std::vector<int> verts = SelectedVertexIndices();
  if (verts.empty()) return false;
  const DocumentState before = state;
  for (int v : verts) SetVertexWeight(obj->mesh, group, v, weight);
  PushUndo(before, "Pintar peso de grupo");
  return true;
}

bool Document::FillActiveCornerColor(float r, float g, float b, float a) {
  Object* obj = ActiveObject();
  if (!obj || obj->mesh.faces.empty()) return false;
  const DocumentState before = state;
  FillCornerColor(obj->mesh, {Clamp(r, 0.0f, 1.0f), Clamp(g, 0.0f, 1.0f), Clamp(b, 0.0f, 1.0f), Clamp(a, 0.0f, 1.0f)});
  PushUndo(before, "Cor por canto");
  return true;
}

const Mesh* Document::EvaluatedMesh(int index) const {
  if (index < 0 || index >= static_cast<int>(state.objects.size())) return nullptr;
  const Object& obj = state.objects[static_cast<size_t>(index)];
  if (!obj.HasEnabledModifiers() && obj.armatureBinding < 0) return &obj.mesh;
  if (obj.armatureBinding >= 0 && obj.armatureBinding < static_cast<int>(state.objects.size())) {
    const Object& armature = state.objects[static_cast<size_t>(obj.armatureBinding)];
    if (armature.isArmature) {
      if (evalCache.size() < state.objects.size()) evalCache.resize(state.objects.size());
      EvalCacheEntry& entry = evalCache[static_cast<size_t>(index)];
      entry.mesh = EvaluateObject(obj, &state.objects);
      entry.valid = true;
      entry.epoch = evalEpoch;
      entry.signature = static_cast<uint64_t>(armature.armature.currentFrame) ^ (revision << 1);
      return &entry.mesh;
    }
  }
  if (!obj.HasEnabledModifiers()) return &obj.mesh;
  if (evalCache.size() < state.objects.size()) evalCache.resize(state.objects.size());
  EvalCacheEntry& entry = evalCache[static_cast<size_t>(index)];
  uint64_t sig = 1469598103934665603ull;
  auto mix = [&](uint64_t value) { sig = (sig ^ value) * 1099511628211ull; };
  mix(static_cast<uint64_t>(index) + 1);
  for (const Modifier& m : obj.modifiers) {
    mix(static_cast<uint64_t>(m.type));
    mix(m.enabled ? 1ull : 0ull);
    for (float p : m.params) {
      uint32_t bits = 0;
      std::memcpy(&bits, &p, sizeof(bits));
      mix(bits);
    }
  }
  if (entry.valid && entry.epoch == evalEpoch && entry.signature == sig) return &entry.mesh;
  entry.mesh = EvaluateObject(obj, &state.objects);
  entry.valid = true;
  entry.epoch = evalEpoch;
  entry.signature = sig;
  return &entry.mesh;
}

void Document::InvalidateEvaluation() {
  ++evalEpoch;
  for (EvalCacheEntry& entry : evalCache) entry.valid = false;
}

bool Document::CheckMemoryBudget(size_t extraBytes, const char* what) {
  if (memoryBudget == 0) return true;
  const size_t current = EstimateStateBytes() + surfaceVertices.capacity() * sizeof(float) +
                        surfaceIndices.capacity() * sizeof(uint32_t) + lineVertices.capacity() * sizeof(float) +
                        pointVertices.capacity() * sizeof(float) + overlayVertices.capacity() * sizeof(float) +
                        boneVertices.capacity() * sizeof(float);
  if (extraBytes > SIZE_MAX - current || current + extraBytes > memoryBudget) {
    const unsigned long long mbBudget = static_cast<unsigned long long>(memoryBudget / (1024ull * 1024ull));
    lastError = std::string("Memória insuficiente para ") + (what ? what : "a operação") + " (or\u00e7amento de " +
                std::to_string(mbBudget) + " MB)";
    return false;
  }
  return true;
}

int Document::AddLight(int type) {
  const DocumentState before = state;
  Light light;
  light.type = static_cast<LightType>(ClampInt(type, 0, 3));
  const int count = static_cast<int>(state.lights.size());
  const float offset = static_cast<float>(count) * 0.35f;
  if (light.type == LightType::Point) {
    light.name = "Luz pontual";
    light.position = {1.8f + offset, 2.2f, 1.4f + offset};
    light.direction = Normalize({-1.0f, -1.0f, -1.0f});
    light.intensity = 2.2f;
    light.range = 6.0f;
  } else if (light.type == LightType::Spot) {
    light.name = "Spot";
    light.position = {1.6f + offset, 2.8f, 1.8f};
    light.direction = Normalize({-0.5f, -1.0f, -0.5f});
    light.intensity = 2.6f;
    light.range = 7.0f;
    light.spotAngle = 30.0f;
  } else if (light.type == LightType::Area) {
    light.name = "Luz de \u00e1rea";
    light.position = {1.6f + offset, 2.8f, 1.8f};
    light.direction = Normalize({-0.5f, -1.0f, -0.4f});
    light.intensity = 1.5f;
    light.range = 6.0f;
    light.areaSizeX = 1.0f;
    light.areaSizeY = 1.0f;
  } else {
    light.name = "Sol";
    light.position = {1.6f + offset, 2.8f, 1.8f};
    light.direction = Normalize({-0.5f, -1.0f, -0.4f});
    light.intensity = 1.0f;
  }
  auto used = [&](const std::string& candidate) {
    for (const Light& l : state.lights) {
      if (l.name == candidate) return true;
    }
    return false;
  };
  if (used(light.name)) {
    for (int n = 2; n < 1000; ++n) {
      const std::string candidate = light.name + " " + std::to_string(n);
      if (!used(candidate)) {
        light.name = candidate;
        break;
      }
    }
  }
  state.lights.push_back(light);
  state.activeLight = static_cast<int>(state.lights.size()) - 1;
  PushUndo(before, "Adicionar luz");
  return state.activeLight;
}

void Document::SelectLight(int index) {
  state.activeLight = (index >= 0 && index < static_cast<int>(state.lights.size())) ? index : -1;
}

bool Document::DeleteLight(int index) {
  if (index < 0 || index >= static_cast<int>(state.lights.size())) return false;
  const DocumentState before = state;
  state.lights.erase(state.lights.begin() + index);
  if (state.lights.empty()) {
    state.activeLight = -1;
  } else {
    state.activeLight = std::min(index, static_cast<int>(state.lights.size()) - 1);
  }
  PushUndo(before, "Remover luz");
  return true;
}

bool Document::SetLightType(int index, int type) {
  if (index < 0 || index >= static_cast<int>(state.lights.size())) return false;
  const int next = ClampInt(type, 0, 3);
  if (static_cast<int>(state.lights[index].type) == next) return false;
  const DocumentState before = state;
  state.lights[index].type = static_cast<LightType>(next);
  if (next == 0) {
    state.lights[index].intensity = std::min(std::max(state.lights[index].intensity, 0.5f), 12.0f);
  } else if (next == 1) {
    state.lights[index].intensity = std::min(state.lights[index].intensity, 4.0f);
  } else if (next == 3) {
    state.lights[index].areaSizeX = 1.0f;
    state.lights[index].areaSizeY = 1.0f;
  }
  PushUndo(before, "Tipo de luz");
  return true;
}

bool Document::SetLightAreaSize(int index, float sizeX, float sizeY) {
  if (index < 0 || index >= static_cast<int>(state.lights.size())) return false;
  const DocumentState before = state;
  state.lights[index].areaSizeX = Clamp(sizeX, 0.1f, 10.0f);
  state.lights[index].areaSizeY = Clamp(sizeY, 0.1f, 10.0f);
  PushUndo(before, "Tamanho da luz de \u00e1rea");
  return true;
}

bool Document::SetLightPosition(int index, const Vec3& pos) {
  if (index < 0 || index >= static_cast<int>(state.lights.size())) return false;
  const DocumentState before = state;
  state.lights[index].position = pos;
  PushUndo(before, "Mover luz");
  return true;
}

bool Document::SetLightDirection(int index, const Vec3& dir) {
  if (index < 0 || index >= static_cast<int>(state.lights.size())) return false;
  const DocumentState before = state;
  state.lights[index].direction = LengthSq(dir) > 1.0e-10f ? Normalize(dir) : Vec3{0.0f, -1.0f, 0.0f};
  PushUndo(before, "Dire\\u00e7\\u00e3o da luz");
  return true;
}

bool Document::SetLightColor(int index, const Vec3& color) {
  if (index < 0 || index >= static_cast<int>(state.lights.size())) return false;
  const DocumentState before = state;
  state.lights[index].color = {Clamp(color.x, 0.0f, 1.0f), Clamp(color.y, 0.0f, 1.0f), Clamp(color.z, 0.0f, 1.0f)};
  PushUndo(before, "Cor da luz");
  return true;
}

bool Document::SetLightParams(int index, float intensity, float range, float spotAngle) {
  if (index < 0 || index >= static_cast<int>(state.lights.size())) return false;
  const DocumentState before = state;
  Light& light = state.lights[index];
  light.intensity = Clamp(intensity, 0.0f, 60.0f);
  light.range = Clamp(range, 0.1f, 60.0f);
  light.spotAngle = Clamp(spotAngle, 2.0f, 88.0f);
  PushUndo(before, "Luz");
  return true;
}

bool Document::SetLightVisible(int index, bool visible) {
  if (index < 0 || index >= static_cast<int>(state.lights.size())) return false;
  const DocumentState before = state;
  state.lights[index].visible = visible;
  PushUndo(before, "Visibilidade da luz");
  return true;
}

void Document::ResetLights() {
  const DocumentState before = state;
  state.lights = DefaultLights();
  state.activeLight = -1;
  PushUndo(before, "Restaurar luzes");
}

void Document::SetSceneCamera(const Vec3& target, float yaw, float pitch, float distance, float fovDeg, bool ortho) {
  const DocumentState before = state;
  Camera& cam = state.sceneCamera;
  cam.target = target;
  cam.yaw = yaw;
  cam.pitch = Clamp(pitch, -1.45f, 1.45f);
  cam.distance = Clamp(distance, 0.2f, 200.0f);
  cam.fovDeg = Clamp(fovDeg, 15.0f, 110.0f);
  cam.ortho = ortho;
  PushUndo(before, "C\\u00e2mera da cena");
}

void Document::CopyViewToSceneCamera() {
  const DocumentState before = state;
  state.sceneCamera = camera;
  PushUndo(before, "C\\u00e2mera da cena");
}

void Document::UseSceneCamera() {
  camera = state.sceneCamera;
}

bool Document::ProjectPoint(const Vec3& world, float* sx, float* sy, float* depth) const {
  const Mat4 vp = Mat4Multiply(ProjMatrix(), ViewMatrix());
  const Vec4 clip = Mat4MulVec4(vp, {world.x, world.y, world.z, 1.0f});
  if (clip.w <= 1.0e-5f) return false;
  const float nx = clip.x / clip.w;
  const float ny = clip.y / clip.w;
  const float nz = clip.z / clip.w;
  if (nz < -1.05f || nz > 1.05f) return false;
  if (sx) *sx = (nx * 0.5f + 0.5f) * viewportWidth;
  if (sy) *sy = (1.0f - (ny * 0.5f + 0.5f)) * viewportHeight;
  if (depth) *depth = nz;
  return true;
}

bool Document::MakeRay(float x, float y, Vec3* origin, Vec3* dir) const {
  if (viewportWidth < 1.0f || viewportHeight < 1.0f) return false;
  const float aspect = viewportWidth / viewportHeight;
  const float ndcX = (x / viewportWidth) * 2.0f - 1.0f;
  const float ndcY = 1.0f - (y / viewportHeight) * 2.0f;
  const Vec3 eye = camera.Eye();
  const Vec3 f = camera.Forward();
  const Vec3 r = camera.Right();
  const Vec3 u = camera.Up();
  const float th = std::tan(camera.fovDeg * kPi / 360.0f);
  if (camera.ortho) {
    const float hh = camera.distance * th;
    *origin = eye + r * (ndcX * hh * aspect) + u * (ndcY * hh);
    *dir = f;
  } else {
    *origin = eye;
    *dir = Normalize(f + r * (ndcX * th * aspect) + u * (ndcY * th));
  }
  return true;
}

bool Document::PickVertex(float x, float y, float thresholdPx, int* outVertex) const {
  const Object* obj = ActiveObject();
  if (!obj) return false;
  float bestDist = thresholdPx;
  float bestDepth = std::numeric_limits<float>::infinity();
  int best = -1;
  const Mat4 world = ObjectWorldMatrix(*obj, state.objects);
  for (int v = 0; v < obj->mesh.VertexCount(); ++v) {
    const Vec4 p4 = Mat4MulVec4(world, {obj->mesh.positions[v].x, obj->mesh.positions[v].y,
                                        obj->mesh.positions[v].z, 1.0f});
    float sx = 0.0f;
    float sy = 0.0f;
    float depth = 0.0f;
    if (!ProjectPoint({p4.x, p4.y, p4.z}, &sx, &sy, &depth)) continue;
    const float d = std::sqrt((sx - x) * (sx - x) + (sy - y) * (sy - y));
    if (d > thresholdPx) continue;
    if (best < 0 || d < bestDist - 1.0f || (std::fabs(d - bestDist) <= 1.0f && depth < bestDepth)) {
      best = v;
      bestDist = d;
      bestDepth = depth;
    }
  }
  if (best < 0) return false;
  *outVertex = best;
  return true;
}

bool Document::PickEdge(float x, float y, float thresholdPx, uint64_t* outKey) const {
  const Object* obj = ActiveObject();
  if (!obj) return false;
  const Mat4 world = ObjectWorldMatrix(*obj, state.objects);
  const int meshFaces = obj->mesh.FaceCount();
  if (meshFaces > 50000) {
    // Dense meshes skip building the full edge topology: raycast to the hit face
    // and pick the closest edge of that face on screen.
    int face = -1;
    if (!PickFace(x, y, &face) || face < 0 || face >= meshFaces) return false;
    const Face& f = obj->mesh.faces[static_cast<size_t>(face)];
    const int n = static_cast<int>(f.v.size());
    float bestDist = thresholdPx;
    uint64_t bestKey = 0;
    bool found = false;
    for (int i = 0; i < n; ++i) {
      const int a = f.v[static_cast<size_t>(i)];
      const int b = f.v[static_cast<size_t>((i + 1) % n)];
      if (a < 0 || b < 0 || a >= obj->mesh.VertexCount() || b >= obj->mesh.VertexCount()) continue;
      const Vec4 pa = Mat4MulVec4(world, {obj->mesh.positions[a].x, obj->mesh.positions[a].y,
                                          obj->mesh.positions[a].z, 1.0f});
      const Vec4 pb = Mat4MulVec4(world, {obj->mesh.positions[b].x, obj->mesh.positions[b].y,
                                          obj->mesh.positions[b].z, 1.0f});
      float ax = 0.0f, ay = 0.0f, ad = 0.0f, bx = 0.0f, by = 0.0f, bd = 0.0f;
      const bool va = ProjectPoint({pa.x, pa.y, pa.z}, &ax, &ay, &ad);
      const bool vb = ProjectPoint({pb.x, pb.y, pb.z}, &bx, &by, &bd);
      float dist = thresholdPx + 1.0f;
      if (va && vb) dist = DistancePointSegment2D(x, y, ax, ay, bx, by, nullptr);
      else if (va) dist = std::sqrt((ax - x) * (ax - x) + (ay - y) * (ay - y));
      else if (vb) dist = std::sqrt((bx - x) * (bx - x) + (by - y) * (by - y));
      if (dist <= bestDist) {
        bestDist = dist;
        bestKey = EdgeKey(a, b);
        found = true;
      }
    }
    if (!found) return false;
    *outKey = bestKey;
    return true;
  }
  const Topology topo = BuildTopology(obj->mesh);
  float bestDist = thresholdPx;
  float bestDepth = std::numeric_limits<float>::infinity();
  uint64_t bestKey = 0;
  bool found = false;
  auto projectLocal = [&](int idx, float* sx, float* sy, float* depth) {
    const Vec4 p4 = Mat4MulVec4(world, {obj->mesh.positions[idx].x, obj->mesh.positions[idx].y,
                                        obj->mesh.positions[idx].z, 1.0f});
    return ProjectPoint({p4.x, p4.y, p4.z}, sx, sy, depth);
  };
  for (const Edge& edge : topo.edges) {
    float ax = 0.0f;
    float ay = 0.0f;
    float ad = 0.0f;
    float bx = 0.0f;
    float by = 0.0f;
    float bd = 0.0f;
    const bool va = projectLocal(edge.a, &ax, &ay, &ad);
    const bool vb = projectLocal(edge.b, &bx, &by, &bd);
    if (!va && !vb) continue;
    float dist = 0.0f;
    float depth = 0.0f;
    if (va && vb) {
      float t = 0.0f;
      dist = DistancePointSegment2D(x, y, ax, ay, bx, by, &t);
      depth = ad + (bd - ad) * t;
    } else if (va) {
      dist = std::sqrt((ax - x) * (ax - x) + (ay - y) * (ay - y));
      depth = ad;
    } else {
      dist = std::sqrt((bx - x) * (bx - x) + (by - y) * (by - y));
      depth = bd;
    }
    if (dist > thresholdPx) continue;
    if (!found || dist < bestDist - 1.0f || (std::fabs(dist - bestDist) <= 1.0f && depth < bestDepth)) {
      found = true;
      bestDist = dist;
      bestDepth = depth;
      bestKey = EdgeKey(edge.a, edge.b);
    }
  }
  if (!found) return false;
  *outKey = bestKey;
  return true;
}

bool Document::PickFace(float x, float y, int* outFace) const {
  const Object* obj = ActiveObject();
  if (!obj || obj->mesh.faces.empty()) return false;
  Vec3 origin;
  Vec3 dir;
  if (!MakeRay(x, y, &origin, &dir)) return false;
  const Mesh& mesh = obj->mesh;
  const int oi = state.active;
  PickCache* cache = nullptr;
  for (PickCache& entry : pickCaches) {
    if (entry.object == oi) {
      cache = &entry;
      break;
    }
  }
  if (!cache) {
    pickCaches.push_back(PickCache{});
    cache = &pickCaches.back();
    cache->object = oi;
    cache->revision = 0;
  }
  if (cache->revision != revision || cache->verts != mesh.positions.size() ||
      cache->faces != mesh.faces.size() || !cache->accel.valid) {
    BuildPickAccel(mesh, cache->accel);
    cache->revision = revision;
    cache->verts = mesh.positions.size();
    cache->faces = mesh.faces.size();
  }
  const Mat4 world = ObjectWorldMatrix(*obj, state.objects);
  Mat4 inv;
  if (!Mat4InvertAffine(world, &inv)) return false;
  const Vec4 lo4 = Mat4MulVec4(inv, {origin.x, origin.y, origin.z, 1.0f});
  const Vec4 ld4 = Mat4MulVec4(inv, {dir.x, dir.y, dir.z, 0.0f});
  float bestT = 0.0f;
  int best = -1;
  if (!RaycastSculptBvh(mesh, cache->accel, {lo4.x, lo4.y, lo4.z}, {ld4.x, ld4.y, ld4.z}, &bestT, &best)) {
    return false;
  }
  if (best < 0) return false;
  *outFace = best;
  return true;
}

int Document::PickObjectIndex(float x, float y) const {
  Vec3 origin;
  Vec3 dir;
  if (!MakeRay(x, y, &origin, &dir)) return -1;
  float bestT = std::numeric_limits<float>::infinity();
  int best = -1;
  for (int oi = 0; oi < static_cast<int>(state.objects.size()); ++oi) {
    const Object& obj = state.objects[oi];
    if (!ObjectIsVisible(oi)) continue;
    const Mesh* eval = EvaluatedMesh(oi);
    if (!eval || eval->faces.empty()) continue;
    const Mat4 world = ObjectWorldMatrix(obj, state.objects);
    Mat4 inv;
    if (!Mat4InvertAffine(world, &inv)) continue;
    const Vec4 lo4 = Mat4MulVec4(inv, {origin.x, origin.y, origin.z, 1.0f});
    const Vec4 ld4 = Mat4MulVec4(inv, {dir.x, dir.y, dir.z, 0.0f});
    const Vec3 lo{lo4.x, lo4.y, lo4.z};
    const Vec3 ld{ld4.x, ld4.y, ld4.z};
    PickCache* cache = nullptr;
    for (PickCache& entry : pickCaches) {
      if (entry.object == oi) {
        cache = &entry;
        break;
      }
    }
    if (!cache) {
      pickCaches.push_back(PickCache{});
      cache = &pickCaches.back();
      cache->object = oi;
      cache->revision = 0;
    }
    if (cache->revision != revision || cache->verts != eval->positions.size() ||
        cache->faces != eval->faces.size() || !cache->accel.valid) {
      BuildPickAccel(*eval, cache->accel);
      cache->revision = revision;
      cache->verts = eval->positions.size();
      cache->faces = eval->faces.size();
    }
    float t = 0.0f;
    int face = -1;
    if (RaycastSculptBvh(*eval, cache->accel, lo, ld, &t, &face) && t < bestT) {
      bestT = t;
      best = oi;
    }
  }
  return best;
}

bool Document::Pick(float screenX, float screenY, int op, float thresholdPx) {
  if (state.mode == SelectionMode::Object) {
    const int index = PickObjectIndex(screenX, screenY);
    if (index < 0) return false;
    if (index != state.active) lastOp.valid = false;
    state.active = index;
    state.sel.Resize(state.objects[index].mesh);
    return true;
  }
  Object* obj = ActiveObject();
  if (!obj) return false;
  if (state.mode == SelectionMode::Armature || state.mode == SelectionMode::Pose) {
    int bone = -1;
    if (!PickBone(screenX, screenY, thresholdPx, &bone)) return false;
    if (op == 2) { if (state.selectedBone == bone) state.selectedBone = -1; }
    else if (op == 0 || op == 1) SelectBone(bone);
    return true;
  }
  SyncSelectionCounts();
  auto apply = [&](uint8_t& flag) {
    if (op == 0) {
      // Cleared below before setting.
      flag = 1;
    } else if (op == 2) {
      flag = 0;
    } else {
      flag = flag ? 0 : 1;
    }
  };
  auto applyEdge = [&](uint64_t key) {
    if (op == 0) {
      state.sel.edges.clear();
      state.sel.edges.insert(key);
    } else if (op == 2) {
      state.sel.edges.erase(key);
    } else if (state.sel.edges.count(key)) {
      state.sel.edges.erase(key);
    } else {
      state.sel.edges.insert(key);
    }
  };
  auto clearForReplace = [&]() {
    if (op != 0) return;
    std::fill(state.sel.verts.begin(), state.sel.verts.end(), static_cast<uint8_t>(0));
    std::fill(state.sel.faces.begin(), state.sel.faces.end(), static_cast<uint8_t>(0));
    state.sel.edges.clear();
  };
  if (state.mode == SelectionMode::Vertex) {
    int v = -1;
    if (PickVertex(screenX, screenY, thresholdPx, &v)) {
      clearForReplace();
      apply(state.sel.verts[v]);
      return true;
    }
  } else if (state.mode == SelectionMode::Edge) {
    uint64_t key = 0;
    if (PickEdge(screenX, screenY, thresholdPx, &key)) {
      applyEdge(key);
      return true;
    }
  } else if (state.mode == SelectionMode::Face) {
    int f = -1;
    if (PickFace(screenX, screenY, &f)) {
      clearForReplace();
      apply(state.sel.faces[f]);
      return true;
    }
  }
  if (op == 0) state.sel.Clear();
  return false;
}

bool Document::BoxSelect(float x0, float y0, float x1, float y1, int op) {
  const float minX = std::min(x0, x1);
  const float maxX = std::max(x0, x1);
  const float minY = std::min(y0, y1);
  const float maxY = std::max(y0, y1);
  auto inside = [&](const Vec3& world) -> bool {
    float sx = 0.0f;
    float sy = 0.0f;
    if (!ProjectPoint(world, &sx, &sy, nullptr)) return false;
    return sx >= minX && sx <= maxX && sy >= minY && sy <= maxY;
  };
  if (state.mode == SelectionMode::Object) {
    if (op == 2) return false;
    for (int i = 0; i < static_cast<int>(state.objects.size()); ++i) {
      if (!ObjectIsVisible(i)) continue;
      const Mat4 world = ObjectWorldMatrix(state.objects[i], state.objects);
      if (inside({world.m[12], world.m[13], world.m[14]})) {
        if (i != state.active) lastOp.valid = false;
        state.active = i;
        state.sel.Resize(state.objects[i].mesh);
        return true;
      }
    }
    return false;
  }
  Object* obj = ActiveObject();
  if (!obj) return false;
  SyncSelectionCounts();
  bool changed = false;
  if (state.mode == SelectionMode::Vertex) {
    if (op == 0) std::fill(state.sel.verts.begin(), state.sel.verts.end(), static_cast<uint8_t>(0));
    for (int v = 0; v < obj->mesh.VertexCount(); ++v) {
      if (inside(WorldPoint(*obj, obj->mesh.positions[v]))) {
        state.sel.verts[v] = op == 2 ? 0 : 1;
        changed = true;
      }
    }
  } else if (state.mode == SelectionMode::Edge) {
    if (op == 0) state.sel.edges.clear();
    const Topology topo = BuildTopology(obj->mesh);
    for (const Edge& edge : topo.edges) {
      if (inside(WorldPoint(*obj, obj->mesh.positions[edge.a])) && inside(WorldPoint(*obj, obj->mesh.positions[edge.b]))) {
        const uint64_t key = EdgeKey(edge.a, edge.b);
        if (op == 2) state.sel.edges.erase(key);
        else state.sel.edges.insert(key);
        changed = true;
      }
    }
  } else if (state.mode == SelectionMode::Face) {
    if (op == 0) std::fill(state.sel.faces.begin(), state.sel.faces.end(), static_cast<uint8_t>(0));
    for (int f = 0; f < obj->mesh.FaceCount(); ++f) {
      const Vec3 center = FaceCentroid(obj->mesh, f);
      if (inside(WorldPoint(*obj, center))) {
        state.sel.faces[f] = op == 2 ? 0 : 1;
        changed = true;
      }
    }
  }
  return changed;
}

bool Document::CommitOp(const DocumentState& before, const std::string& label, bool ok) {
  if (ok) {
    PushUndo(before, label);
  } else {
    state = before;
  }
  return ok;
}

bool Document::Extrude(float distance) {
  Object* obj = ActiveObject();
  if (!obj || state.mode == SelectionMode::Object || state.mode == SelectionMode::Vertex) return false;
  SyncSelectionCounts();
  const DocumentState before = state;
  bool ok = false;
  if (state.mode == SelectionMode::Face) ok = ExtrudeFaces(obj->mesh, state.sel, distance);
  else ok = ExtrudeEdges(obj->mesh, state.sel, distance);
  const bool committed = CommitOp(before, "Extrudar", ok);
  if (committed) {
    std::array<float, 12> params{};
    params[0] = distance;
    RecordLastOperation("extrude", "Extrudar", params, 1, before);
  }
  return committed;
}

bool Document::ExtrudeIndividual(float distance) {
  Object* obj = ActiveObject();
  if (!obj || state.mode != SelectionMode::Face) return false;
  SyncSelectionCounts();
  const DocumentState before = state;
  const bool ok = ExtrudeFacesIndividual(obj->mesh, state.sel, distance);
  const bool committed = CommitOp(before, "Extrudar individual", ok);
  if (committed) {
    std::array<float, 12> params{};
    params[0] = distance;
    RecordLastOperation("extrude_individual", "Extrudar individual", params, 1, before);
  }
  return committed;
}

bool Document::Inset(float amount) {
  Object* obj = ActiveObject();
  if (!obj || state.mode != SelectionMode::Face) return false;
  SyncSelectionCounts();
  const DocumentState before = state;
  const bool ok = InsetFaces(obj->mesh, state.sel, amount);
  const bool committed = CommitOp(before, "Inserir face", ok);
  if (committed) {
    std::array<float, 12> params{};
    params[0] = amount;
    RecordLastOperation("inset", "Inserir face", params, 1, before);
  }
  return committed;
}

bool Document::InsetRegion(float amount) {
  Object* obj = ActiveObject();
  if (!obj || state.mode != SelectionMode::Face) return false;
  SyncSelectionCounts();
  const DocumentState before = state;
  const bool ok = InsetRegionFaces(obj->mesh, state.sel, amount);
  const bool committed = CommitOp(before, "Inserir regi\u00e3o", ok);
  if (committed) {
    std::array<float, 12> params{};
    params[0] = amount;
    RecordLastOperation("inset_region", "Inserir regi\u00e3o", params, 1, before);
  }
  return committed;
}

bool Document::Bevel(float width, int segments) {
  Object* obj = ActiveObject();
  if (!obj || state.mode == SelectionMode::Object) return false;
  SyncSelectionCounts();
  const DocumentState before = state;
  const bool selectionOnly = state.mode == SelectionMode::Edge || state.mode == SelectionMode::Face;
  const bool ok = BevelSelectedEdges(obj->mesh, state.sel, width, segments, selectionOnly);
  const bool committed = CommitOp(before, "Bisel", ok);
  if (committed) {
    std::array<float, 12> params{};
    params[0] = width;
    params[1] = static_cast<float>(segments);
    params[2] = 0.5f;
    RecordLastOperation("bevel", "Bisel", params, 3, before);
  }
  return committed;
}

bool Document::Spin(int axis, float angleDeg, int steps) {
  Object* obj = ActiveObject();
  if (!obj || state.mode != SelectionMode::Face) return false;
  SyncSelectionCounts();
  const DocumentState before = state;
  const bool ok = SpinFaces(obj->mesh, state.sel, axis, angleDeg, steps);
  const bool committed = CommitOp(before, "Girar perfil", ok);
  if (committed) {
    std::array<float, 12> params{};
    params[0] = static_cast<float>(axis);
    params[1] = angleDeg;
    params[2] = static_cast<float>(steps);
    RecordLastOperation("spin_axis", "Girar perfil", params, 3, before);
  }
  return committed;
}

bool Document::RecalculateNormals() {
  Object* obj = ActiveObject();
  if (!obj) return false;
  SyncSelectionCounts();
  const DocumentState before = state;
  const bool ok = caligo::RecalculateNormals(obj->mesh);
  return CommitOp(before, "Recalcular normais", ok);
}

bool Document::BisectScreen(float x0, float y0, float x1, float y1) {
  Object* obj = ActiveObject();
  if (!obj || obj->mesh.faces.empty()) return false;
  Vec3 o0{0.0f, 0.0f, 0.0f};
  Vec3 d0{0.0f, 0.0f, -1.0f};
  Vec3 o1{0.0f, 0.0f, 0.0f};
  Vec3 d1{0.0f, 0.0f, -1.0f};
  if (!MakeRay(x0, y0, &o0, &d0) || !MakeRay(x1, y1, &o1, &d1)) return false;
  Vec3 normal = Cross(d0, d1);
  if (LengthSq(normal) < 1.0e-10f) return false;
  normal = Normalize(normal);
  const Vec3 safeScale{std::fabs(obj->scale.x) > 1.0e-6f ? obj->scale.x : 1.0f,
                       std::fabs(obj->scale.y) > 1.0e-6f ? obj->scale.y : 1.0f,
                       std::fabs(obj->scale.z) > 1.0e-6f ? obj->scale.z : 1.0f};
  Quat invRotation = QuatNormalize(obj->rotation);
  invRotation = {-invRotation.x, -invRotation.y, -invRotation.z, invRotation.w};
  const Vec3 rel = QuatRotate(invRotation, o0 - obj->position);
  const Vec3 localPoint{rel.x / safeScale.x, rel.y / safeScale.y, rel.z / safeScale.z};
  const Vec3 localNormal = QuatRotate(invRotation, normal) * safeScale;
  SyncSelectionCounts();
  const DocumentState before = state;
  const bool ok = BisectMesh(obj->mesh, state.sel, localPoint, localNormal);
  return CommitOp(before, "Cortar malha", ok);
}

bool Document::BridgeFaces() {
  Object* obj = ActiveObject();
  if (!obj || state.mode != SelectionMode::Face) return false;
  SyncSelectionCounts();
  const DocumentState before = state;
  const bool ok = BridgeSelectedFaces(obj->mesh, state.sel);
  return CommitOp(before, "Criar ponte", ok);
}

bool Document::FlipNormals() {
  Object* obj = ActiveObject();
  if (!obj) return false;
  SyncSelectionCounts();
  const DocumentState before = state;
  bool flipped = false;
  bool anyFaceSelection = false;
  if (state.mode == SelectionMode::Face) {
    for (uint8_t f : state.sel.faces) {
      if (f) {
        anyFaceSelection = true;
        break;
      }
    }
  }
  for (int f = 0; f < obj->mesh.FaceCount(); ++f) {
    if (anyFaceSelection && !state.sel.faces[f]) continue;
    auto& verts = obj->mesh.faces[f].v;
    std::reverse(verts.begin(), verts.end());
    if (verts.size() >= 3) flipped = true;
  }
  return CommitOp(before, "Inverter normais", flipped);
}

bool Document::SmoothSelection() {
  Object* obj = ActiveObject();
  if (!obj || state.mode == SelectionMode::Object) return false;
  SyncSelectionCounts();
  const std::vector<int> verts = SelectedVertexIndices();
  if (verts.empty()) return false;
  Mesh& mesh = obj->mesh;
  const Topology topo = BuildTopology(mesh);
  const DocumentState before = state;
  std::vector<Vec3> next = mesh.positions;
  bool changed = false;
  for (int v : verts) {
    if (v < 0 || v >= mesh.VertexCount()) continue;
    Vec3 sum{0.0f, 0.0f, 0.0f};
    int count = 0;
    for (int e : topo.vertexEdges[v]) {
      const int other = topo.edges[e].a == v ? topo.edges[e].b : topo.edges[e].a;
      sum += mesh.positions[other];
      ++count;
    }
    if (count == 0) continue;
    next[v] = sum / static_cast<float>(count);
    changed = true;
  }
  if (!changed) return false;
  mesh.positions = std::move(next);
  return CommitOp(before, "Suavizar", true);
}

bool Document::SolidifyMeshOp(float thickness) {
  Object* obj = ActiveObject();
  if (!obj || std::fabs(thickness) < 1.0e-4f) return false;
  const DocumentState before = state;
  Mesh solid = SolidifyMesh(obj->mesh, thickness);
  if (solid.Empty() || solid.FaceCount() == obj->mesh.FaceCount()) return false;
  obj->mesh = std::move(solid);
  state.sel.Resize(obj->mesh);
  state.sel.Clear();
  return CommitOp(before, "Solidificar malha", true);
}

bool Document::MergeByDistance(float tolerance) {
  Object* obj = ActiveObject();
  if (!obj) return false;
  const float tol = Clamp(tolerance, 1.0e-5f, 1.0f);
  const int beforeVerts = obj->mesh.VertexCount();
  const DocumentState before = state;
  Mesh next = obj->mesh;
  WeldVertices(next, tol);
  CompactMesh(next);
  if (next.VertexCount() == beforeVerts) return false;
  obj->mesh = std::move(next);
  state.sel.Resize(obj->mesh);
  state.sel.Clear();
  return CommitOp(before, "Fundir por dist\u00e2ncia", true);
}

bool Document::FillFace() {
  Object* obj = ActiveObject();
  if (!obj || (state.mode != SelectionMode::Vertex && state.mode != SelectionMode::Edge)) return false;
  SyncSelectionCounts();
  const DocumentState before = state;
  int newFace = -1;
  const bool ok = FillSelectedFace(obj->mesh, state.sel, state.mode, &newFace);
  if (ok) state.mode = SelectionMode::Face;
  return CommitOp(before, "Criar face", ok);
}

bool Document::Symmetrize() {
  Object* obj = ActiveObject();
  if (!obj || obj->mesh.positions.size() < 3) return false;
  const DocumentState before = state;
  const bool ok = SymmetrizeMesh(obj->mesh, 0);
  if (ok) {
    state.sel.Resize(obj->mesh);
    state.sel.Clear();
  }
  return CommitOp(before, "Simetrizar em X", ok);
}

bool Document::Inflate(float distance) {
  Object* obj = ActiveObject();
  if (!obj || state.mode == SelectionMode::Object) return false;
  SyncSelectionCounts();
  const DocumentState before = state;
  const bool ok = InflateSelection(obj->mesh, state.sel, state.mode, distance);
  return CommitOp(before, "Inflar sele\u00e7\u00e3o", ok);
}

bool Document::TriangulateFaces() {
  Object* obj = ActiveObject();
  if (!obj || state.mode != SelectionMode::Face) return false;
  SyncSelectionCounts();
  const DocumentState before = state;
  const bool ok = TriangulateSelectedFaces(obj->mesh, state.sel);
  return CommitOp(before, "Triangular faces", ok);
}

bool Document::PokeFaces() {
  Object* obj = ActiveObject();
  if (!obj || state.mode != SelectionMode::Face) return false;
  SyncSelectionCounts();
  const DocumentState before = state;
  const bool ok = PokeSelectedFaces(obj->mesh, state.sel);
  return CommitOp(before, "Poke faces", ok);
}

bool Document::FillHoles() {
  Object* obj = ActiveObject();
  if (!obj) return false;
  const DocumentState before = state;
  const int added = FillAllHoles(obj->mesh);
  if (added > 0) {
    state.sel.Resize(obj->mesh);
    PushUndo(before, "Preencher buracos");
    return true;
  }
  state = before;
  return false;
}

bool Document::SeparateSelection() {
  Object* active = ActiveObject();
  if (!active || state.mode != SelectionMode::Face) return false;
  SyncSelectionCounts();
  const Mesh& source = active->mesh;
  std::vector<int> selected;
  for (int f = 0; f < source.FaceCount(); ++f) {
    if (f < static_cast<int>(state.sel.faces.size()) && state.sel.faces[f]) selected.push_back(f);
  }
  if (selected.empty() || static_cast<int>(selected.size()) >= source.FaceCount()) return false;
  Mesh kept;
  Mesh moved;
  std::vector<int> keptMap(source.positions.size(), -1);
  std::vector<int> movedMap(source.positions.size(), -1);
  auto buildPart = [&](const std::vector<int>& faces, std::vector<int>& map, Mesh& out) {
    out.positions.clear();
    out.faces.clear();
    for (int f : faces) {
      Face nf;
      nf.v.reserve(source.faces[f].v.size());
      for (int v : source.faces[f].v) {
        if (map[v] < 0) {
          map[v] = static_cast<int>(out.positions.size());
          out.positions.push_back(source.positions[v]);
        }
        nf.v.push_back(map[v]);
      }
      out.faces.push_back(std::move(nf));
    }
  };
  std::vector<int> keptFaces;
  for (int f = 0; f < source.FaceCount(); ++f) {
    if (f < static_cast<int>(state.sel.faces.size()) && state.sel.faces[f]) continue;
    keptFaces.push_back(f);
  }
  buildPart(keptFaces, keptMap, kept);
  buildPart(selected, movedMap, moved);
  const DocumentState before = state;
  const Object base = state.objects[state.active];
  const int activeIndex = state.active;
  state.objects[activeIndex].mesh = std::move(kept);
  state.objects[activeIndex].modifiers.clear();
  Object copy = base;
  copy.name = UniqueName(state.objects, base.name + " separado");
  copy.mesh = std::move(moved);
  copy.modifiers.clear();
  const int insertAt = activeIndex + 1;
  state.objects.insert(state.objects.begin() + insertAt, std::move(copy));
  for (Object& o : state.objects) {
    for (Modifier& m : o.modifiers) {
      if (m.type != ModifierType::Boolean) continue;
      const int target = static_cast<int>(std::lround(m.params[1]));
      if (target >= insertAt) m.params[1] = static_cast<float>(target + 1);
    }
  }
  state.sel.Resize(state.objects[activeIndex].mesh);
  state.sel.Clear();
  PushUndo(before, "Separar seleção");
  return true;
}

bool Document::JoinVisibleObjects() {
  if (!ActiveVisible()) return false;
  std::vector<int> others;
  for (int i = 0; i < static_cast<int>(state.objects.size()); ++i) {
    if (i == state.active) continue;
    if (ObjectIsVisible(i) && !state.objects[i].mesh.Empty()) others.push_back(i);
  }
  if (others.empty()) return false;
  std::vector<Mesh> evaluated;
  evaluated.reserve(others.size());
  for (int idx : others) evaluated.push_back(EvaluateObject(state.objects[idx], &state.objects));
  const DocumentState before = state;
  {
    Object& act = state.objects[state.active];
    const Quat actQuat = QuatNormalize(act.rotation);
    const Quat actInv{-actQuat.x, -actQuat.y, -actQuat.z, actQuat.w};
    const Vec3 safeScale{std::fabs(act.scale.x) > 1.0e-6f ? act.scale.x : 1.0f,
                         std::fabs(act.scale.y) > 1.0e-6f ? act.scale.y : 1.0f,
                         std::fabs(act.scale.z) > 1.0e-6f ? act.scale.z : 1.0f};
    for (size_t k = 0; k < others.size(); ++k) {
      const Object& other = state.objects[others[k]];
      const Mesh& om = evaluated[k];
      if (om.Empty()) continue;
      const Quat otherQuat = QuatNormalize(other.rotation);
      const int base = act.mesh.VertexCount();
      act.mesh.positions.reserve(act.mesh.positions.size() + om.positions.size());
      for (const Vec3& p : om.positions) {
        const Vec3 world = TransformPoint(other.position, otherQuat, other.scale, p);
        const Vec3 local = QuatRotate(actInv, world - act.position);
        act.mesh.positions.push_back({local.x / safeScale.x, local.y / safeScale.y, local.z / safeScale.z});
      }
      act.mesh.faces.reserve(act.mesh.faces.size() + om.faces.size());
      for (const Face& f : om.faces) {
        Face copy;
        copy.v.reserve(f.v.size());
        for (int v : f.v) copy.v.push_back(base + v);
        act.mesh.faces.push_back(std::move(copy));
      }
    }
  }
  for (auto it = others.rbegin(); it != others.rend(); ++it) {
    const int removed = *it;
    state.objects.erase(state.objects.begin() + removed);
    if (state.active > removed) state.active--;
    for (Object& o : state.objects) {
      for (Modifier& m : o.modifiers) {
        if (m.type != ModifierType::Boolean) continue;
        const int target = static_cast<int>(std::lround(m.params[1]));
        if (target == removed) m.params[1] = -1.0f;
        else if (target > removed) m.params[1] = static_cast<float>(target - 1);
      }
    }
  }
  state.sel.Resize(state.objects[state.active].mesh);
  state.sel.Clear();
  PushUndo(before, "Juntar objetos vis\u00edveis");
  return true;
}

bool Document::SeparateLooseParts() {
  Object* active = ActiveObject();
  if (!active || active->mesh.faces.size() < 2) return false;
  const Mesh mesh = active->HasEnabledModifiers() ? EvaluateObject(*active, &state.objects) : active->mesh;
  const int faceCount = mesh.FaceCount();
  if (faceCount < 2) return false;
  const Topology topo = BuildTopology(mesh);
  std::vector<int> comp(faceCount, -1);
  int compCount = 0;
  for (int start = 0; start < faceCount; ++start) {
    if (comp[start] >= 0) continue;
    std::queue<int> q;
    q.push(start);
    comp[start] = compCount;
    while (!q.empty()) {
      const int f = q.front();
      q.pop();
      for (int v : mesh.faces[f].v) {
        if (v < 0 || v >= static_cast<int>(topo.vertexFaces.size())) continue;
        for (int nb : topo.vertexFaces[v]) {
          if (comp[nb] < 0) {
            comp[nb] = compCount;
            q.push(nb);
          }
        }
      }
    }
    compCount++;
  }
  if (compCount <= 1) return false;
  std::vector<Mesh> parts(compCount);
  for (int c = 0; c < compCount; ++c) {
    std::vector<int> localMap(mesh.positions.size(), -1);
    Mesh& part = parts[c];
    for (int f = 0; f < faceCount; ++f) {
      if (comp[f] != c) continue;
      Face nf;
      nf.v.reserve(mesh.faces[f].v.size());
      for (int v : mesh.faces[f].v) {
        if (localMap[v] < 0) {
          localMap[v] = static_cast<int>(part.positions.size());
          part.positions.push_back(mesh.positions[v]);
        }
        nf.v.push_back(localMap[v]);
      }
      part.faces.push_back(std::move(nf));
    }
  }
  const DocumentState before = state;
  const Object base = state.objects[state.active];
  const int activeIndex = state.active;
  state.objects[activeIndex].mesh = std::move(parts[0]);
  state.objects[activeIndex].modifiers.clear();
  const int insertAt = activeIndex + 1;
  for (int c = 1; c < compCount; ++c) {
    Object copy = base;
    copy.name = UniqueName(state.objects, base.name + " parte");
    copy.mesh = std::move(parts[c]);
    copy.modifiers.clear();
    state.objects.insert(state.objects.begin() + insertAt + (c - 1), std::move(copy));
  }
  const int added = compCount - 1;
  for (Object& o : state.objects) {
    for (Modifier& m : o.modifiers) {
      if (m.type != ModifierType::Boolean) continue;
      const int target = static_cast<int>(std::lround(m.params[1]));
      if (target >= insertAt) m.params[1] = static_cast<float>(target + added);
    }
  }
  state.sel.Resize(state.objects[state.active].mesh);
  state.sel.Clear();
  PushUndo(before, "Separar partes soltas");
  return true;
}

bool Document::ApplyObjectTransform() {
  Object* obj = ActiveObject();
  if (!obj) return false;
  const Quat q = QuatNormalize(obj->rotation);
  const bool identityPos = LengthSq(obj->position) < 1.0e-12f;
  const bool identityRot = std::fabs(q.x) < 1.0e-6f && std::fabs(q.y) < 1.0e-6f && std::fabs(q.z) < 1.0e-6f;
  const bool identityScale = std::fabs(obj->scale.x - 1.0f) < 1.0e-6f && std::fabs(obj->scale.y - 1.0f) < 1.0e-6f &&
                             std::fabs(obj->scale.z - 1.0f) < 1.0e-6f;
  if (identityPos && identityRot && identityScale) return false;
  const DocumentState before = state;
  for (Vec3& p : obj->mesh.positions) {
    p = TransformPoint(obj->position, q, obj->scale, p);
  }
  obj->position = {0.0f, 0.0f, 0.0f};
  obj->rotation = {0.0f, 0.0f, 0.0f, 1.0f};
  obj->scale = {1.0f, 1.0f, 1.0f};
  state.sel.Resize(obj->mesh);
  state.sel.Clear();
  PushUndo(before, "Aplicar transforma\u00e7\u00e3o");
  return true;
}

bool Document::CenterOriginToGeometry() {
  Object* obj = ActiveObject();
  if (!obj || obj->mesh.positions.empty()) return false;
  const Aabb box = MeshBounds(obj->mesh);
  if (!box.valid) return false;
  const Vec3 center = (box.min + box.max) * 0.5f;
  if (LengthSq(center) < 1.0e-10f) return false;
  const DocumentState before = state;
  for (Vec3& p : obj->mesh.positions) p -= center;
  obj->position += QuatRotate(QuatNormalize(obj->rotation), center * obj->scale);
  state.sel.Resize(obj->mesh);
  state.sel.Clear();
  PushUndo(before, "Origem no centro da geometria");
  return true;
}

bool Document::DropToGround() {
  Object* obj = ActiveObject();
  if (!obj) return false;
  const Mesh evaluated = obj->HasEnabledModifiers() ? EvaluateObject(*obj, &state.objects) : obj->mesh;
  if (evaluated.positions.empty()) return false;
  const Quat q = QuatNormalize(obj->rotation);
  float minY = std::numeric_limits<float>::max();
  for (const Vec3& p : evaluated.positions) {
    minY = std::min(minY, TransformPoint(obj->position, q, obj->scale, p).y);
  }
  if (minY == std::numeric_limits<float>::max() || std::fabs(minY) < 1.0e-4f) return false;
  const DocumentState before = state;
  obj->position.y -= minY;
  PushUndo(before, "Apoiar na grade");
  return true;
}

bool Document::SetObjectDimensions(float x, float y, float z) {
  Object* obj = ActiveObject();
  if (!obj || obj->mesh.positions.empty()) return false;
  const Aabb box = MeshBounds(obj->mesh);
  if (!box.valid) return false;
  const Vec3 size = box.max - box.min;
  const float targets[3] = {x, y, z};
  Vec3 next = obj->scale;
  bool changed = false;
  for (int a = 0; a < 3; ++a) {
    if (targets[a] <= 1.0e-5f) continue;
    const float base = size[a];
    if (base <= 1.0e-6f) continue;
    const float magnitude = targets[a] / base;
    const float sign = obj->scale[a] < 0.0f ? -1.0f : 1.0f;
    next[a] = sign * magnitude;
    changed = true;
  }
  if (!changed) return false;
  const DocumentState before = state;
  obj->scale = next;
  PushUndo(before, "Redimensionar objeto");
  return true;
}

void Document::ClearSculptStroke() {
  sculptStrokeActive = false;
  sculptStrokeChanged = false;
  sculptTopologyChanged = false;
  sculptStrokeTouched.clear();
  sculptStrokeHasMask = false;
  sculptGrab = false;
  sculptBase = DocumentState{};
  sculptGrabTouched.clear();
  sculptPatchValid = false;
  surfacePatchMeta.clear();
  surfacePatchData.clear();
}

void Document::DeactivateSculptSurface() {
  sculptSurfaceActive = false;
  sculptSlotOfVertex.clear();
  sculptSlotStart.clear();
  sculptSlotIndices.clear();
  sculptPatchValid = false;
  surfacePatchMeta.clear();
  surfacePatchData.clear();
}

bool Document::SculptAccelCurrent(const Object& object, int objectIndex) const {
  const int verts = object.mesh.VertexCount();
  const int faces = object.mesh.FaceCount();
  return sculptAccel.valid && sculptAccelReady && sculptAccelObject == objectIndex &&
         sculptAccelVertexCount == verts && sculptAccelFaceCount == faces &&
         static_cast<int>(sculptAccel.faceStart.size()) == verts + 1;
}

void Document::EnsureSculptAccel(const Object& object, int objectIndex) const {
  if (SculptAccelCurrent(object, objectIndex)) return;
  BuildSculptAccel(object.mesh, sculptAccel);
  sculptAccelReady = true;
  sculptAccelObject = objectIndex;
  sculptAccelVertexCount = object.mesh.VertexCount();
  sculptAccelFaceCount = object.mesh.FaceCount();
  ++sculptAccelBuilds;
}

void Document::CaptureSculptStrokeBase(const std::vector<int>& verts) {
  Object* obj = ActiveObject();
  if (!obj) return;
  Mesh& mesh = obj->mesh;
  const size_t n = mesh.positions.size();
  if (sculptStrokeBasePositions.size() != n) sculptStrokeBasePositions.resize(n);
  if (sculptStrokeBaseMask.size() != n) sculptStrokeBaseMask.resize(n);
  if (sculptBaseStamp.size() != n) sculptBaseStamp.assign(n, 0u);
  const bool hasMask = mesh.mask.size() == n;
  for (int v : verts) {
    if (v < 0 || static_cast<size_t>(v) >= n) continue;
    const size_t index = static_cast<size_t>(v);
    if (sculptBaseStamp[index] == sculptBaseGeneration) continue;
    sculptBaseStamp[index] = sculptBaseGeneration;
    sculptStrokeBasePositions[index] = mesh.positions[index];
    sculptStrokeBaseMask[index] = hasMask ? mesh.mask[index] : 0.0f;
  }
}

void Document::SetSculptMode(bool on) {
  if (sculptMode == on) return;
  if (sculptStrokeActive) EndSculptStroke(true);
  if (on && paintMode) {
    if (paintStroke) CancelPaintStroke();
    paintMode = false;
  }
  sculptMode = on;
  sculptCursorVisible = false;
  if (!on) {
    sculptAccel = SculptAccel{};
    sculptAccelReady = false;
    sculptAccelObject = -1;
    sculptAccelVertexCount = -1;
    sculptAccelFaceCount = -1;
  }
}

void Document::ResetMultiresCache() {
  multiresLevels.clear();
  multiresLevel = 0;
  multiresObject = -1;
}

namespace {

void BuildSymmetrySigns(int mask, std::vector<Vec3>& signs) {
  signs.clear();
  signs.push_back({1.0f, 1.0f, 1.0f});
  for (int subset = 1; subset < 8; ++subset) {
    if (subset & ~mask) continue;
    Vec3 s{1.0f, 1.0f, 1.0f};
    if (subset & 1) s.x = -1.0f;
    if (subset & 2) s.y = -1.0f;
    if (subset & 4) s.z = -1.0f;
    signs.push_back(s);
  }
}

}  // namespace

void Document::RefreshSculptSurface(const std::vector<int>& movedVerts) {
  surfacePatchMeta.clear();
  surfacePatchData.clear();
  sculptPatchValid = false;
  if (!sculptSurfaceActive || movedVerts.empty()) return;
  Object* obj = ActiveObject();
  if (!obj) return;
  const Mesh& mesh = obj->mesh;
  const int vertexCount = mesh.VertexCount();
  const int slotCount = static_cast<int>(surfaceVertices.size() / static_cast<size_t>(kSurfaceFloats));
  if (!sculptAccel.valid || static_cast<int>(sculptAccel.faceStart.size()) != vertexCount + 1 ||
      static_cast<int>(sculptSlotStart.size()) != vertexCount + 1 || sculptSlotIndices.empty() ||
      slotCount <= 0) {
    DeactivateSculptSurface();
    return;
  }
  if (++sculptMarkStamp == 0) {
    std::fill(sculptMovedMark.begin(), sculptMovedMark.end(), 0u);
    std::fill(sculptAffectedMark.begin(), sculptAffectedMark.end(), 0u);
    sculptMarkStamp = 1;
  }
  if (static_cast<int>(sculptMovedMark.size()) < vertexCount) {
    sculptMovedMark.assign(static_cast<size_t>(vertexCount), 0u);
    sculptAffectedMark.assign(static_cast<size_t>(vertexCount), 0u);
  }
  const uint32_t stamp = sculptMarkStamp;
  sculptAffectedScratch.clear();
  for (int v : movedVerts) {
    if (v < 0 || v >= vertexCount) continue;
    if (sculptMovedMark[static_cast<size_t>(v)] != stamp) {
      sculptMovedMark[static_cast<size_t>(v)] = stamp;
      sculptAffectedMark[static_cast<size_t>(v)] = stamp;
      sculptAffectedScratch.push_back(v);
    }
    for (int i = sculptAccel.faceStart[static_cast<size_t>(v)];
         i < sculptAccel.faceStart[static_cast<size_t>(v) + 1]; ++i) {
      const int f = sculptAccel.vertFaces[static_cast<size_t>(i)];
      if (f < 0 || f >= mesh.FaceCount()) continue;
      for (int u : mesh.faces[static_cast<size_t>(f)].v) {
        if (u < 0 || u >= vertexCount) continue;
        if (sculptAffectedMark[static_cast<size_t>(u)] != stamp) {
          sculptAffectedMark[static_cast<size_t>(u)] = stamp;
          sculptAffectedScratch.push_back(u);
        }
      }
    }
  }
  const bool hasMask = mesh.mask.size() == mesh.positions.size();
  if (hasMask && sculptPrevMask.size() != mesh.mask.size()) {
    sculptPrevMask = mesh.mask;
  }
  sculptSlotsScratch.clear();
  for (int v : sculptAffectedScratch) {
    const bool posChanged = sculptMovedMark[static_cast<size_t>(v)] == stamp;
    const float newMask = hasMask ? Clamp(mesh.mask[static_cast<size_t>(v)], 0.0f, 1.0f) : 0.0f;
    const float oldMask = v < static_cast<int>(sculptPrevMask.size())
                              ? Clamp(sculptPrevMask[static_cast<size_t>(v)], 0.0f, 1.0f)
                              : 0.0f;
    const bool maskChanged = hasMask && std::fabs(newMask - oldMask) > 1.0e-5f;
    const Vec3 localNormal = LocalVertexNormal(mesh, sculptAccel, v);
    const int begin = sculptSlotStart[static_cast<size_t>(v)];
    const int end = sculptSlotStart[static_cast<size_t>(v) + 1];
    for (int si = begin; si < end; ++si) {
      const int slot = sculptSlotIndices[static_cast<size_t>(si)];
      if (slot < 0 || slot >= slotCount) {
        DeactivateSculptSurface();
        return;
      }
      const size_t base = static_cast<size_t>(slot) * static_cast<size_t>(kSurfaceFloats);
      if (posChanged) {
        surfaceVertices[base + 0] = mesh.positions[static_cast<size_t>(v)].x;
        surfaceVertices[base + 1] = mesh.positions[static_cast<size_t>(v)].y;
        surfaceVertices[base + 2] = mesh.positions[static_cast<size_t>(v)].z;
      }
      surfaceVertices[base + 3] = localNormal.x;
      surfaceVertices[base + 4] = localNormal.y;
      surfaceVertices[base + 5] = localNormal.z;
      if (maskChanged) {
        const Vec3 maskColor{0.07f, 0.09f, 0.15f};
        const float oldF = oldMask * 0.72f;
        const float newF = newMask * 0.72f;
        for (int c = 0; c < 3; ++c) {
          const float stored = surfaceVertices[base + 6 + static_cast<size_t>(c)];
          float baseColor = maskColor[static_cast<size_t>(c)];
          if (oldF < 0.999f) {
            baseColor = Clamp((stored - maskColor[static_cast<size_t>(c)] * oldF) / (1.0f - oldF), 0.0f, 1.0f);
          }
          surfaceVertices[base + 6 + static_cast<size_t>(c)] = baseColor * (1.0f - newF) + maskColor[static_cast<size_t>(c)] * newF;
        }
      }
      sculptSlotsScratch.push_back(slot);
    }
    if (maskChanged && v >= 0 && v < static_cast<int>(sculptPrevMask.size())) {
      sculptPrevMask[static_cast<size_t>(v)] = newMask;
    }
  }
  if (sculptSlotsScratch.empty()) {
    DeactivateSculptSurface();
    return;
  }
  std::sort(sculptSlotsScratch.begin(), sculptSlotsScratch.end());
  sculptSlotsScratch.erase(std::unique(sculptSlotsScratch.begin(), sculptSlotsScratch.end()), sculptSlotsScratch.end());
  size_t i = 0;
  while (i < sculptSlotsScratch.size()) {
    const int runStart = sculptSlotsScratch[i];
    int runEnd = runStart + 1;
    size_t j = i + 1;
    while (j < sculptSlotsScratch.size() && sculptSlotsScratch[j] == runEnd) {
      ++runEnd;
      ++j;
    }
    const size_t firstFloat = static_cast<size_t>(runStart) * static_cast<size_t>(kSurfaceFloats);
    const size_t floatCount = static_cast<size_t>(runEnd - runStart) * static_cast<size_t>(kSurfaceFloats);
    const uint32_t vboOffset = static_cast<uint32_t>(firstFloat * sizeof(float));
    const uint32_t byteLength = static_cast<uint32_t>(floatCount * sizeof(float));
    const uint32_t dataOffset = static_cast<uint32_t>(surfacePatchData.size() * sizeof(float));
    surfacePatchData.insert(surfacePatchData.end(), surfaceVertices.begin() + firstFloat,
                            surfaceVertices.begin() + firstFloat + floatCount);
    surfacePatchMeta.push_back(vboOffset);
    surfacePatchMeta.push_back(byteLength);
    surfacePatchMeta.push_back(dataOffset);
    i = j;
  }
  sculptPatchValid = !surfacePatchMeta.empty();
}

bool Document::SculptPick(const Object& object, float x, float y, Vec3* localPoint, Vec3* worldPoint,
                          Vec3* localNormal, float* worldPerPixel) const {
  Vec3 origin;
  Vec3 dir;
  if (!MakeRay(x, y, &origin, &dir)) return false;
  EnsureSculptAccel(object, state.active);
  const Mat4 world = ObjectWorldMatrix(object, state.objects);
  Mat4 inv;
  if (!Mat4InvertAffine(world, &inv)) return false;
  const Vec4 lo4 = Mat4MulVec4(inv, {origin.x, origin.y, origin.z, 1.0f});
  const Vec4 ld4 = Mat4MulVec4(inv, {dir.x, dir.y, dir.z, 0.0f});
  const Vec3 lo{lo4.x, lo4.y, lo4.z};
  const Vec3 ld{ld4.x, ld4.y, ld4.z};
  float bestT = 0.0f;
  int bestFace = -1;
  if (!RaycastSculptBvh(object.mesh, sculptAccel, lo, ld, &bestT, &bestFace)) return false;
  const Vec3 lp = lo + ld * bestT;
  const Vec3 wp = WorldPoint(object, lp);
  if (localPoint) *localPoint = lp;
  if (worldPoint) *worldPoint = wp;
  if (localNormal) *localNormal = Normalize(FaceNormal(object.mesh, bestFace));
  if (worldPerPixel) {
    const float depth = camera.ortho ? camera.distance : std::max(1.0e-3f, Dot(wp - camera.Eye(), camera.Forward()));
    const float th = std::tan(camera.fovDeg * kPi / 360.0f);
    *worldPerPixel = (2.0f * depth * th) / std::max(1.0f, viewportHeight);
  }
  return true;
}

bool Document::ApplySculptDab(bool first, float x, float y, int brush, float radiusPx, float strength,
                              bool subtract, int symmetryMask) {
  Object* obj = ActiveObject();
  if (!obj || !ObjectIsVisible(state.active)) return false;
  Vec3 lp;
  Vec3 wp;
  Vec3 ln;
  float wpp = 0.001f;
  if (!SculptPick(*obj, x, y, &lp, &wp, &ln, &wpp)) {
    if (first) sculptCursorVisible = false;
    return false;
  }
  const float radiusWorld = std::max(0.002f, radiusPx * wpp);
  const float avgScale = std::max(
      1.0e-4f, (std::fabs(obj->scale.x) + std::fabs(obj->scale.y) + std::fabs(obj->scale.z)) / 3.0f);
  const float radiusLocal = radiusWorld / avgScale;
  sculptCursorVisible = true;
  sculptCursorWorld = wp;
  sculptCursorRadius = radiusWorld;

  if (first) {
    sculptStrokeChanged = false;
  }

  if (brush == static_cast<int>(SculptBrush::Grab)) {
    if (first) {
      sculptGrab = true;
      sculptGrabAnchor = lp;
      sculptGrabWorldAnchor = wp;
      sculptGrabRadius = radiusLocal;
      sculptGrabWorldPerPixel = wpp;
      sculptGrabDownX = x;
      sculptGrabDownY = y;
      sculptGrabTouched.clear();
      std::vector<Vec3> grabSigns;
      BuildSymmetrySigns(symmetryMask, grabSigns);
      std::vector<int> nearby;
      for (const Vec3& s : grabSigns) {
        nearby.clear();
        const Vec3 anchor{sculptGrabAnchor.x * s.x, sculptGrabAnchor.y * s.y, sculptGrabAnchor.z * s.z};
        GatherNearbyVertices(sculptAccel, anchor, sculptGrabRadius, nearby);
        CaptureSculptStrokeBase(nearby);
      }
    }
    UpdateSculptGrab(x, y, symmetryMask);
    return true;
  }

  surfacePatchMeta.clear();
  surfacePatchData.clear();
  sculptPatchValid = false;
  sculptMovedScratch.clear();

  // Dynamic topology refines the mesh only inside the brush area before the
  // stroke is applied. The mesh keeps growing as needed without any fixed cap.
  if (sculptDynamicTopology && brush != static_cast<int>(SculptBrush::Mask) && !obj->mesh.Empty()) {
    const float maxEdge = radiusLocal * (0.55f - 0.47f * Clamp(sculptDynamicDetail, 0.0f, 1.0f));
    const int added = DynamicSubdivideMesh(obj->mesh, lp, radiusLocal, maxEdge, 1);
    if (added > 0) {
      sculptTopologyChanged = true;
      DeactivateSculptSurface();
      BuildSculptAccel(obj->mesh, sculptAccel);
      sculptAccelReady = true;
      sculptAccelObject = state.active;
      sculptAccelVertexCount = obj->mesh.VertexCount();
      sculptAccelFaceCount = obj->mesh.FaceCount();
      ++sculptAccelBuilds;
    }
  }

  const float effStrength = Clamp(strength * sculptPressure, 0.0f, 1.0f);
  const Vec3 tiltedCenter = lp + Vec3{sculptTiltX * radiusLocal * 0.25f, sculptTiltY * radiusLocal * 0.25f, 0.0f};
  std::vector<Vec3> signs;
  BuildSymmetrySigns(symmetryMask, signs);
  {
    std::vector<int> nearby;
    for (const Vec3& s : signs) {
      nearby.clear();
      const Vec3 center{tiltedCenter.x * s.x, tiltedCenter.y * s.y, tiltedCenter.z * s.z};
      GatherNearbyVertices(sculptAccel, center, radiusLocal, nearby);
      CaptureSculptStrokeBase(nearby);
    }
  }
  bool moved = false;
  for (const Vec3& s : signs) {
    const Vec3 center{tiltedCenter.x * s.x, tiltedCenter.y * s.y, tiltedCenter.z * s.z};
    const Vec3 normal{ln.x * s.x, ln.y * s.y, ln.z * s.z};
    if (ApplySculptBrushLocal(obj->mesh, sculptAccel, brush, center, normal, radiusLocal, effStrength, subtract,
                              &sculptMovedScratch)) {
      moved = true;
    }
  }
  for (int v : sculptMovedScratch) sculptStrokeTouched.push_back(v);
  if (moved) {
    RefitSculptAccel(obj->mesh, sculptAccel, sculptMovedScratch);
    if (sculptSurfaceActive) RefreshSculptSurface(sculptMovedScratch);
    sculptStrokeChanged = true;
    ++revision;
  }
  return true;
}

void Document::UpdateSculptGrab(float x, float y, int symmetryMask) {
  Object* obj = ActiveObject();
  if (!obj || !sculptGrab) return;
  if (sculptStrokeBasePositions.size() != obj->mesh.positions.size()) return;
  surfacePatchMeta.clear();
  surfacePatchData.clear();
  sculptPatchValid = false;
  sculptMovedScratch.clear();
  // Reset vertices touched by the previous drag step before applying the new delta.
  for (int v : sculptGrabTouched) {
    if (v >= 0 && v < obj->mesh.VertexCount() && v < static_cast<int>(sculptStrokeBasePositions.size())) {
      obj->mesh.positions[static_cast<size_t>(v)] = sculptStrokeBasePositions[static_cast<size_t>(v)];
      sculptMovedScratch.push_back(v);
    }
  }
  sculptGrabTouched.clear();
  const float dx = x - sculptGrabDownX;
  const float dy = y - sculptGrabDownY;
  if (std::fabs(dx) < 1.0e-5f && std::fabs(dy) < 1.0e-5f) {
    if (!sculptMovedScratch.empty()) {
      RefitSculptAccel(obj->mesh, sculptAccel, sculptMovedScratch);
      if (sculptSurfaceActive) RefreshSculptSurface(sculptMovedScratch);
    }
    sculptCursorWorld = sculptGrabWorldAnchor;
    sculptCursorVisible = true;
    return;
  }
  const Vec3 worldDelta =
      camera.Right() * (dx * sculptGrabWorldPerPixel) + camera.Up() * (-dy * sculptGrabWorldPerPixel);
  const Mat4 world = ObjectWorldMatrix(*obj, state.objects);
  Mat4 invWorld;
  if (!Mat4InvertAffine(world, &invWorld)) return;
  const Vec4 localDelta4 = Mat4MulVec4(invWorld, {worldDelta.x, worldDelta.y, worldDelta.z, 0.0f});
  const Vec3 localDelta{localDelta4.x, localDelta4.y, localDelta4.z};
  std::vector<Vec3> signs;
  BuildSymmetrySigns(symmetryMask, signs);
  for (const Vec3& s : signs) {
    const Vec3 anchor{sculptGrabAnchor.x * s.x, sculptGrabAnchor.y * s.y, sculptGrabAnchor.z * s.z};
    const Vec3 delta{localDelta.x * s.x, localDelta.y * s.y, localDelta.z * s.z};
    ApplySculptGrabLocal(obj->mesh, sculptAccel, sculptStrokeBasePositions, anchor, anchor, sculptGrabRadius, delta,
                         Vec3{0.0f, 0.0f, 0.0f}, false, &sculptMovedScratch);
  }
  std::sort(sculptMovedScratch.begin(), sculptMovedScratch.end());
  sculptMovedScratch.erase(std::unique(sculptMovedScratch.begin(), sculptMovedScratch.end()),
                           sculptMovedScratch.end());
  sculptGrabTouched = sculptMovedScratch;
  for (int v : sculptMovedScratch) sculptStrokeTouched.push_back(v);
  if (!sculptMovedScratch.empty()) {
    RefitSculptAccel(obj->mesh, sculptAccel, sculptMovedScratch);
    if (sculptSurfaceActive) RefreshSculptSurface(sculptMovedScratch);
    sculptStrokeChanged = true;
    ++revision;
  }
  sculptCursorWorld = sculptGrabWorldAnchor + worldDelta;
  sculptCursorVisible = true;
}

void Document::PushSculptDelta(int objectIndex, const std::string& label) {
  if (objectIndex < 0 || objectIndex >= static_cast<int>(state.objects.size())) return;
  Object& obj = state.objects[static_cast<size_t>(objectIndex)];
  Mesh& mesh = obj.mesh;
  const size_t n = mesh.positions.size();
  const bool baseSizeOk = sculptStrokeBasePositions.size() == n && sculptBaseStamp.size() == n;
  std::sort(sculptStrokeTouched.begin(), sculptStrokeTouched.end());
  sculptStrokeTouched.erase(std::unique(sculptStrokeTouched.begin(), sculptStrokeTouched.end()),
                            sculptStrokeTouched.end());
  UndoEntry entry;
  entry.vertexDelta = true;
  entry.objectIndex = objectIndex;
  entry.label = label;
  const bool maskOk = sculptStrokeHasMask && mesh.mask.size() == n;
  if (maskOk && sculptPrevMask.size() != mesh.mask.size()) sculptPrevMask.assign(mesh.mask.size(), 0.0f);
  for (int v : sculptStrokeTouched) {
    if (v < 0 || v >= mesh.VertexCount()) continue;
    const size_t index = static_cast<size_t>(v);
    const bool haveBase = baseSizeOk && sculptBaseStamp[index] == sculptBaseGeneration;
    const Vec3& beforePos = haveBase ? sculptStrokeBasePositions[index] : mesh.positions[index];
    const Vec3& afterPos = mesh.positions[index];
    bool changed = haveBase && LengthSq(afterPos - beforePos) > 1.0e-14f;
    float beforeMask = 0.0f;
    float afterMask = 0.0f;
    if (maskOk) {
      beforeMask = haveBase && index < sculptStrokeBaseMask.size() ? sculptStrokeBaseMask[index] : 0.0f;
      afterMask = mesh.mask[index];
      if (std::fabs(beforeMask - afterMask) > 1.0e-5f) changed = true;
    }
    if (!changed) continue;
    entry.verts.push_back(v);
    entry.beforePositions.push_back(beforePos);
    entry.afterPositions.push_back(afterPos);
    if (maskOk) {
      entry.beforeMask.push_back(beforeMask);
      entry.afterMask.push_back(afterMask);
      entry.hasMask = true;
    }
  }
  if (entry.verts.empty()) return;
  undoStack.push_back(std::move(entry));
  redoStack.clear();
  TrimUndoStacks();
  InvalidateEvaluation();
  InvalidateStatsCache();
  ++revision;
}

bool Document::BeginSculptStroke(float x, float y, int brush, float radiusPx, float strength, bool subtract,
                                 int symmetryMask, float pressure, float tiltX, float tiltY) {
  if (!sculptMode) return false;
  if (sculptStrokeActive) EndSculptStroke(true);
  Object* obj = ActiveObject();
  if (!obj) return false;
  sculptStrokeChanged = false;
  sculptTopologyChanged = false;
  sculptStrokeTouched.clear();
  sculptPressure = Clamp(pressure, 0.05f, 1.0f);
  sculptTiltX = Clamp(tiltX, -1.0f, 1.0f);
  sculptTiltY = Clamp(tiltY, -1.0f, 1.0f);
  sculptSymmetryMask = symmetryMask;
  // Dynamic topology can replace the mesh; keep a full snapshot only when it is enabled.
  if (sculptDynamicTopology) sculptBase = state;
  else sculptBase = DocumentState{};
  ++sculptBaseGeneration;
  if (sculptBaseGeneration == 0) {
    std::fill(sculptBaseStamp.begin(), sculptBaseStamp.end(), 0u);
    sculptBaseGeneration = 1;
  }
  const size_t vertexCount = obj->mesh.positions.size();
  if (sculptBaseStamp.size() != vertexCount) sculptBaseStamp.assign(vertexCount, 0u);
  if (sculptStrokeBasePositions.size() != vertexCount) sculptStrokeBasePositions.resize(vertexCount);
  if (sculptStrokeBaseMask.size() != vertexCount) sculptStrokeBaseMask.resize(vertexCount);
  sculptStrokeHasMask = brush == static_cast<int>(SculptBrush::Mask);
  if (obj->mesh.mask.size() == obj->mesh.positions.size() && !obj->mesh.mask.empty()) {
    sculptPrevMask = obj->mesh.mask;
  } else {
    sculptPrevMask.clear();
  }
  EnsureSculptAccel(*obj, state.active);
  if (!ApplySculptDab(true, x, y, brush, radiusPx, strength, subtract, symmetryMask)) {
    ClearSculptStroke();
    return false;
  }
  sculptStrokeActive = true;
  return true;
}

bool Document::SculptStroke(float x, float y, int brush, float radiusPx, float strength, bool subtract,
                            int symmetryMask, float pressure, float tiltX, float tiltY) {
  if (!sculptMode || !sculptStrokeActive) return false;
  sculptPressure = Clamp(pressure, 0.05f, 1.0f);
  sculptTiltX = Clamp(tiltX, -1.0f, 1.0f);
  sculptTiltY = Clamp(tiltY, -1.0f, 1.0f);
  sculptSymmetryMask = symmetryMask;
  if (sculptGrab) {
    UpdateSculptGrab(x, y, symmetryMask);
    return true;
  }
  return ApplySculptDab(false, x, y, brush, radiusPx, strength, subtract, symmetryMask);
}

bool Document::EndSculptStroke(bool commit) {
  const bool changed = sculptStrokeChanged;
  Object* obj = ActiveObject();
  if (sculptStrokeActive) {
    if (commit && changed && obj) {
      if (sculptTopologyChanged && !sculptBase.objects.empty()) {
        PushUndo(sculptBase, "Esculpir");
      } else {
        PushSculptDelta(state.active, "Esculpir");
      }
    } else if (!commit && changed && obj) {
      if (sculptTopologyChanged && !sculptBase.objects.empty()) {
        state = sculptBase;
        ResetMultiresCache();
        InvalidateEvaluation();
        InvalidateStatsCache();
        ++revision;
      } else {
        std::sort(sculptStrokeTouched.begin(), sculptStrokeTouched.end());
        sculptStrokeTouched.erase(std::unique(sculptStrokeTouched.begin(), sculptStrokeTouched.end()),
                                  sculptStrokeTouched.end());
        const size_t n = obj->mesh.positions.size();
        const bool cacheOk = sculptStrokeBasePositions.size() == n && sculptBaseStamp.size() == n;
        const bool maskOk = sculptStrokeHasMask && obj->mesh.mask.size() == n && sculptStrokeBaseMask.size() == n;
        if (cacheOk || maskOk) {
          bool restored = false;
          for (int v : sculptStrokeTouched) {
            if (v < 0 || static_cast<size_t>(v) >= n) continue;
            const size_t index = static_cast<size_t>(v);
            if (!cacheOk || sculptBaseStamp[index] != sculptBaseGeneration) continue;
            obj->mesh.positions[index] = sculptStrokeBasePositions[index];
            if (maskOk) obj->mesh.mask[index] = sculptStrokeBaseMask[index];
            restored = true;
          }
          if (restored) {
            if (sculptAccelReady) {
              RefitSculptAccel(obj->mesh, sculptAccel, sculptStrokeTouched);
            }
            InvalidateEvaluation();
            InvalidateStatsCache();
            ++revision;
          }
        }
      }
    }
  }
  ClearSculptStroke();
  sculptCursorVisible = false;
  if (changed) ++revision;
  return changed;
}

bool Document::SculptInvertMask() {
  if (sculptStrokeActive) EndSculptStroke(true);
  Object* obj = ActiveObject();
  if (!obj || obj->mesh.Empty()) return false;
  Mesh& mesh = obj->mesh;
  if (mesh.mask.size() != mesh.positions.size()) mesh.mask.assign(mesh.positions.size(), 0.0f);
  UndoEntry entry;
  entry.vertexDelta = true;
  entry.objectIndex = state.active;
  entry.label = "Inverter m\u00e1scara";
  entry.hasMask = true;
  for (int v = 0; v < mesh.VertexCount(); ++v) {
    const float before = Clamp(mesh.mask[static_cast<size_t>(v)], 0.0f, 1.0f);
    const float after = 1.0f - before;
    if (std::fabs(after - before) <= 1.0e-5f) continue;
    mesh.mask[static_cast<size_t>(v)] = after;
    entry.verts.push_back(v);
    entry.beforeMask.push_back(before);
    entry.afterMask.push_back(after);
  }
  if (entry.verts.empty()) return false;
  undoStack.push_back(std::move(entry));
  redoStack.clear();
  TrimUndoStacks();
  InvalidateEvaluation();
  InvalidateStatsCache();
  ++revision;
  return true;
}

bool Document::SculptClearMask() {
  if (sculptStrokeActive) EndSculptStroke(true);
  Object* obj = ActiveObject();
  if (!obj || obj->mesh.Empty()) return false;
  Mesh& mesh = obj->mesh;
  if (mesh.mask.size() != mesh.positions.size()) return false;
  UndoEntry entry;
  entry.vertexDelta = true;
  entry.objectIndex = state.active;
  entry.label = "Limpar m\u00e1scara";
  entry.hasMask = true;
  for (int v = 0; v < mesh.VertexCount(); ++v) {
    const float before = Clamp(mesh.mask[static_cast<size_t>(v)], 0.0f, 1.0f);
    if (before <= 1.0e-5f) continue;
    mesh.mask[static_cast<size_t>(v)] = 0.0f;
    entry.verts.push_back(v);
    entry.beforeMask.push_back(before);
    entry.afterMask.push_back(0.0f);
  }
  if (entry.verts.empty()) return false;
  undoStack.push_back(std::move(entry));
  redoStack.clear();
  TrimUndoStacks();
  InvalidateEvaluation();
  InvalidateStatsCache();
  ++revision;
  return true;
}

void Document::SetSculptDynamicTopology(bool enabled, float detail) {
  sculptDynamicTopology = enabled;
  sculptDynamicDetail = Clamp(detail, 0.0f, 1.0f);
}

bool Document::MultiresSubdivide() {
  if (sculptStrokeActive) EndSculptStroke(true);
  Object* obj = ActiveObject();
  if (!obj || obj->mesh.Empty()) return false;
  if (multiresObject != state.active || multiresLevels.empty()) {
    multiresLevels.clear();
    multiresLevels.push_back(obj->mesh);
    multiresLevel = 0;
    multiresObject = state.active;
  } else {
    if (multiresLevel < 0 || multiresLevel >= static_cast<int>(multiresLevels.size())) {
      multiresLevel = static_cast<int>(multiresLevels.size()) - 1;
    }
    multiresLevels[static_cast<size_t>(multiresLevel)] = obj->mesh;
  }
  const Mesh& last = multiresLevels.back();
  const size_t faces = static_cast<size_t>(last.FaceCount());
  const size_t verts = static_cast<size_t>(last.VertexCount());
  const size_t estimatedExtra = (faces * 4 + verts * 2) * (sizeof(Vec3) + 64) + faces * 64;
  if (!CheckMemoryBudget(estimatedExtra, "subdividir multirresolução")) return false;
  const DocumentState before = state;
  Mesh next = CatmullClark(last, 1);
  if (next.Empty() || next.FaceCount() <= last.FaceCount()) return false;
  multiresLevels.push_back(std::move(next));
  multiresLevel = static_cast<int>(multiresLevels.size()) - 1;
  obj->mesh = multiresLevels.back();
  state.sel.Resize(obj->mesh);
  state.sel.Clear();
  sculptCursorVisible = false;
  return CommitOp(before, "Subdividir multirresolução", true);
}

bool Document::MultiresStep(int delta) {
  if (sculptStrokeActive) EndSculptStroke(true);
  Object* obj = ActiveObject();
  if (!obj || multiresObject != state.active || multiresLevels.empty()) return false;
  const int target = ClampInt(multiresLevel + delta, 0, static_cast<int>(multiresLevels.size()) - 1);
  if (target == multiresLevel) return false;
  if (multiresLevel >= 0 && multiresLevel < static_cast<int>(multiresLevels.size())) {
    multiresLevels[static_cast<size_t>(multiresLevel)] = obj->mesh;
  }
  multiresLevel = target;
  obj->mesh = multiresLevels[static_cast<size_t>(multiresLevel)];
  state.sel.Resize(obj->mesh);
  state.sel.Clear();
  sculptCursorVisible = false;
  sculptAccelReady = false;
  sculptAccel.valid = false;
  InvalidateEvaluation();
  InvalidateStatsCache();
  ++revision;
  return true;
}

bool Document::SculptRemesh(float voxelSize) {
  if (sculptStrokeActive) EndSculptStroke(true);
  Object* obj = ActiveObject();
  if (!obj || obj->mesh.Empty()) return false;
  const DocumentState before = state;
  Mesh remeshed = VoxelRemeshMesh(obj->mesh, voxelSize);
  if (remeshed.Empty()) {
    lastError = "N\u00e3o foi poss\u00edvel remalhar por voxels";
    return false;
  }
  obj->mesh = std::move(remeshed);
  state.sel.Resize(obj->mesh);
  state.sel.Clear();
  sculptCursorVisible = false;
  return CommitOp(before, "Remalhagem por voxels", true);
}

bool Document::SculptSubdivide() {
  if (sculptStrokeActive) EndSculptStroke(true);
  Object* obj = ActiveObject();
  if (!obj || obj->mesh.Empty()) return false;
  const size_t faces = static_cast<size_t>(obj->mesh.FaceCount());
  const size_t verts = static_cast<size_t>(obj->mesh.VertexCount());
  const size_t estimatedExtra = (faces * 4 + verts * 2) * (sizeof(Vec3) + 64) + faces * 64;
  if (!CheckMemoryBudget(estimatedExtra, "subdividir a malha")) return false;
  const DocumentState before = state;
  Mesh next = CatmullClark(obj->mesh, 1);
  if (next.Empty() || next.FaceCount() <= obj->mesh.FaceCount()) return false;
  obj->mesh = std::move(next);
  state.sel.Resize(obj->mesh);
  state.sel.Clear();
  sculptCursorVisible = false;
  return CommitOp(before, "Subdividir para escultura", true);
}

bool Document::Subdivide() {
  Object* obj = ActiveObject();
  if (!obj || state.mode != SelectionMode::Face) return false;
  SyncSelectionCounts();
  const DocumentState before = state;
  const bool ok = SubdivideSelectedFaces(obj->mesh, state.sel);
  return CommitOp(before, "Subdividir", ok);
}

bool Document::Merge() {
  Object* obj = ActiveObject();
  if (!obj || state.mode == SelectionMode::Object) return false;
  SyncSelectionCounts();
  const DocumentState before = state;
  int mergedVertex = -1;
  const bool ok = MergeSelected(obj->mesh, state.sel, state.mode, &mergedVertex);
  if (ok) state.mode = SelectionMode::Vertex;
  return CommitOp(before, "Mesclar", ok);
}

bool Document::Dissolve() {
  Object* obj = ActiveObject();
  if (!obj || state.mode != SelectionMode::Face) return false;
  SyncSelectionCounts();
  const DocumentState before = state;
  const bool ok = DissolveSelectedFaces(obj->mesh, state.sel);
  return CommitOp(before, "Dissolver faces", ok);
}

bool Document::DeleteSelection() {
  if (state.mode == SelectionMode::Object) {
    if (!ActiveObject()) return false;
    DeleteActiveObject();
    return true;
  }
  Object* obj = ActiveObject();
  if (!obj) return false;
  SyncSelectionCounts();
  const DocumentState before = state;
  const bool ok = DeleteSelected(obj->mesh, state.sel, state.mode);
  return CommitOp(before, "Deletar", ok);
}

bool Document::DuplicateSelection() {
  if (state.mode == SelectionMode::Object) {
    if (!ActiveObject()) return false;
    DuplicateActiveObject();
    return true;
  }
  Object* obj = ActiveObject();
  if (!obj) return false;
  if (state.mode != SelectionMode::Face) return false;
  SyncSelectionCounts();
  const DocumentState before = state;
  const bool ok = DuplicateSelectedFaces(obj->mesh, state.sel);
  return CommitOp(before, "Duplicar", ok);
}

bool Document::LoopCutAt(float screenX, float screenY, float thresholdPx, float t) {
  Object* obj = ActiveObject();
  if (!obj || state.mode == SelectionMode::Object) return false;
  uint64_t key = 0;
  if (!PickEdge(screenX, screenY, thresholdPx, &key)) return false;
  const DocumentState before = state;
  const bool ok = LoopCutAtEdge(obj->mesh, state.sel, key, t);
  if (ok) state.mode = SelectionMode::Edge;
  return CommitOp(before, "Loop cut", ok);
}

bool Document::LoopCutSelected(float t) {
  Object* obj = ActiveObject();
  if (!obj || state.mode != SelectionMode::Edge) return false;
  SyncSelectionCounts();
  if (state.sel.edges.empty()) return false;
  const std::vector<uint64_t> keys(state.sel.edges.begin(), state.sel.edges.end());
  const DocumentState before = state;
  std::unordered_set<uint64_t> newEdges;
  bool any = false;
  for (uint64_t key : keys) {
    Selection temp;
    temp.Resize(obj->mesh);
    if (LoopCutAtEdge(obj->mesh, temp, key, t)) {
      any = true;
      newEdges.insert(temp.edges.begin(), temp.edges.end());
    }
  }
  if (any) {
    state.sel.Resize(obj->mesh);
    state.sel.edges = std::move(newEdges);
  }
  return CommitOp(before, "Loop cut", any);
}

namespace {

struct MirrorCell {
  int x = 0;
  int y = 0;
  int z = 0;
  bool operator==(const MirrorCell& other) const { return x == other.x && y == other.y && z == other.z; }
};

struct MirrorCellHash {
  size_t operator()(const MirrorCell& c) const {
    uint64_t h = static_cast<uint64_t>(static_cast<uint32_t>(c.x)) * 73856093ull;
    h ^= static_cast<uint64_t>(static_cast<uint32_t>(c.y)) * 19349663ull;
    h ^= static_cast<uint64_t>(static_cast<uint32_t>(c.z)) * 83492791ull;
    return static_cast<size_t>(h);
  }
};

Vec3 MirrorVec(const Vec3& p, int axis) {
  Vec3 r = p;
  r[axis] = -r[axis];
  return r;
}

bool RayTriangleLocal(const Vec3& origin, const Vec3& dir, const Vec3& a, const Vec3& b, const Vec3& c,
                      float* tOut) {
  const Vec3 e1 = b - a;
  const Vec3 e2 = c - a;
  const Vec3 pv = Cross(dir, e2);
  const float det = Dot(e1, pv);
  if (std::fabs(det) < 1.0e-9f) return false;
  const float inv = 1.0f / det;
  const Vec3 tv = origin - a;
  const float u = Dot(tv, pv) * inv;
  if (u < -1.0e-5f || u > 1.0f + 1.0e-5f) return false;
  const Vec3 qv = Cross(tv, e1);
  const float v = Dot(dir, qv) * inv;
  if (v < -1.0e-5f || u + v > 1.0f + 1.0e-5f) return false;
  const float t = Dot(e2, qv) * inv;
  if (t <= 1.0e-5f) return false;
  if (tOut) *tOut = t;
  return true;
}

bool RayMeshHitLocal(const Mesh& mesh, const Vec3& origin, const Vec3& dir, Vec3* outLocal) {
  float best = std::numeric_limits<float>::infinity();
  Vec3 hit{0.0f, 0.0f, 0.0f};
  bool found = false;
  for (int f = 0; f < mesh.FaceCount(); ++f) {
    const Face& face = mesh.faces[static_cast<size_t>(f)];
    if (face.v.size() < 3) continue;
    const Vec3& a = mesh.positions[static_cast<size_t>(face.v[0])];
    for (size_t i = 1; i + 1 < face.v.size(); ++i) {
      float t = 0.0f;
      if (RayTriangleLocal(origin, dir, a, mesh.positions[static_cast<size_t>(face.v[i])],
                           mesh.positions[static_cast<size_t>(face.v[i + 1])], &t) &&
          t < best) {
        best = t;
        hit = origin + dir * t;
        found = true;
      }
    }
  }
  if (found && outLocal) *outLocal = hit;
  return found;
}

Quat InverseRotation(const Quat& q) {
  Quat n = QuatNormalize(q);
  return {-n.x, -n.y, -n.z, n.w};
}

}  // namespace

Vec3 Document::PivotLocal(const Object& object, const Mesh& mesh) const {
  if (state.mode == SelectionMode::Object) return {0.0f, 0.0f, 0.0f};
  if (pivotMode == 5) return {0.0f, 0.0f, 0.0f};
  if (pivotMode == 1) {
    Mat4 inv;
    if (Mat4InvertAffine(ObjectWorldMatrix(object, state.objects), &inv)) {
      const Vec4 p = Mat4MulVec4(inv, {cursor3D.x, cursor3D.y, cursor3D.z, 1.0f});
      return {p.x, p.y, p.z};
    }
    return {0.0f, 0.0f, 0.0f};
  }
  const std::vector<int> verts = SelectedVertexIndices();
  if (verts.empty()) return {0.0f, 0.0f, 0.0f};
  if (pivotMode == 3) {
    const int v = verts.back();
    if (v >= 0 && v < mesh.VertexCount()) return mesh.positions[static_cast<size_t>(v)];
  }
  if (pivotMode == 4) {
    Vec3 lo = mesh.positions[static_cast<size_t>(verts[0])];
    Vec3 hi = lo;
    for (int v : verts) {
      const Vec3& p = mesh.positions[static_cast<size_t>(v)];
      lo.x = std::min(lo.x, p.x);
      lo.y = std::min(lo.y, p.y);
      lo.z = std::min(lo.z, p.z);
      hi.x = std::max(hi.x, p.x);
      hi.y = std::max(hi.y, p.y);
      hi.z = std::max(hi.z, p.z);
    }
    return (lo + hi) * 0.5f;
  }
  Vec3 center{0.0f, 0.0f, 0.0f};
  for (int v : verts) center += mesh.positions[static_cast<size_t>(v)];
  return center / static_cast<float>(verts.size());
}

void Document::ApplyMirrorCounterparts(const Object& object, Mesh& mesh, const std::vector<int>& selected,
                                       int kind, const Vec3& delta, float angle, const Vec3& axis, float factor,
                                       int scaleAxis, const Vec3& pivot) {
  (void)object;
  if (mirrorAxis < 1 || mirrorAxis > 3) return;
  const int axisIndex = mirrorAxis - 1;
  const int n = mesh.VertexCount();
  if (n <= 0) return;
  std::vector<uint8_t> selectedMask(static_cast<size_t>(n), 0);
  for (int v : selected) {
    if (v >= 0 && v < n) selectedMask[static_cast<size_t>(v)] = 1;
  }
  const float cell = 0.002f;
  auto makeCell = [&](const Vec3& p) {
    MirrorCell c;
    c.x = static_cast<int>(std::floor(p.x / cell));
    c.y = static_cast<int>(std::floor(p.y / cell));
    c.z = static_cast<int>(std::floor(p.z / cell));
    return c;
  };
  std::unordered_map<MirrorCell, std::vector<int>, MirrorCellHash> cells;
  cells.reserve(static_cast<size_t>(n));
  for (int i = 0; i < n; ++i) {
    if (selectedMask[static_cast<size_t>(i)]) continue;
    cells[makeCell(mesh.positions[static_cast<size_t>(i)])].push_back(i);
  }
  auto findNear = [&](const Vec3& p) -> int {
    const MirrorCell base = makeCell(p);
    int best = -1;
    float bestDist = 0.0025f;
    for (int dx = -1; dx <= 1; ++dx) {
      for (int dy = -1; dy <= 1; ++dy) {
        for (int dz = -1; dz <= 1; ++dz) {
          const MirrorCell c{base.x + dx, base.y + dy, base.z + dz};
          auto it = cells.find(c);
          if (it == cells.end()) continue;
          for (int v : it->second) {
            const float d = Length(mesh.positions[static_cast<size_t>(v)] - p);
            if (d < bestDist) {
              bestDist = d;
              best = v;
            }
          }
        }
      }
    }
    return best;
  };
  const Vec3 pivotM = MirrorVec(pivot, axisIndex);
  const Vec3 deltaM = MirrorVec(delta, axisIndex);
  const Vec3 axisM = MirrorVec(axis, axisIndex);
  for (int v : selected) {
    if (v < 0 || v >= n) continue;
    const Vec3 p = mesh.positions[static_cast<size_t>(v)];
    const Vec3 target = MirrorVec(p, axisIndex);
    const int c = findNear(target);
    if (c < 0 || c == v) continue;
    if (kind == 0) {
      mesh.positions[static_cast<size_t>(c)] += deltaM;
    } else if (kind == 1) {
      const Quat q = QuatFromAxisAngle(axisM, -angle);
      mesh.positions[static_cast<size_t>(c)] =
          pivotM + QuatRotate(q, mesh.positions[static_cast<size_t>(c)] - pivotM);
    } else if (kind == 2) {
      Vec3 d = mesh.positions[static_cast<size_t>(c)] - pivotM;
      if (scaleAxis < 0) d = d * factor;
      else d[scaleAxis] *= factor;
      mesh.positions[static_cast<size_t>(c)] = pivotM + d;
    }
  }
}

bool Document::BeginTransform(int kind, int axis) {
  Object* obj = ActiveObject();
  if (!obj) return false;
  if (state.mode != SelectionMode::Object && SelectedVertexIndices().empty()) return false;
  session.active = true;
  session.kind = kind;
  session.axis = axis;
  session.accumX = 0.0f;
  session.accumY = 0.0f;
  session.base = state;
  return true;
}

void Document::ApplyMove(const Vec3& delta) {
  Object* obj = ActiveObject();
  if (!obj) return;
  if (state.mode == SelectionMode::Object) {
    obj->position += WorldVectorToParentSpace(*obj, state.objects, delta);
    return;
  }
  const std::vector<int> verts = SelectedVertexIndices();
  if (verts.empty()) return;
  Mesh& mesh = obj->mesh;
  const Vec3 pivot = PivotLocal(*obj, mesh);
  if (mirrorAxis >= 1 && mirrorAxis <= 3) {
    ApplyMirrorCounterparts(*obj, mesh, verts, 0, delta, 0.0f, {0.0f, 0.0f, 0.0f}, 0.0f, -1, pivot);
  }
  std::vector<uint8_t> selected(mesh.positions.size(), 0);
  for (int v : verts) {
    mesh.positions[static_cast<size_t>(v)] += delta;
    selected[static_cast<size_t>(v)] = 1;
  }
  if (!proportionalEditing || proportionalRadius <= 1.0e-6f) return;
  for (int v = 0; v < mesh.VertexCount(); ++v) {
    if (selected[static_cast<size_t>(v)]) continue;
    const float w = PropWeight(Length(mesh.positions[static_cast<size_t>(v)] - pivot), proportionalRadius);
    if (w > 0.0f) mesh.positions[static_cast<size_t>(v)] += delta * w;
  }
}

void Document::ApplyRotate(float angle, const Vec3& axis) {
  Object* obj = ActiveObject();
  if (!obj) return;
  if (state.mode == SelectionMode::Object) {
    const Quat q = QuatFromAxisAngle(axis, angle);
    const Mat4 parentWorld = ParentWorldMatrix(*obj, state.objects);
    const Mat4 world = ObjectWorldMatrix(*obj, state.objects);
    const Vec3 worldOrigin{world.m[12], world.m[13], world.m[14]};
    const Vec3 pivot = SelectionPivot(nullptr);
    const Vec3 nextOrigin = pivot + QuatRotate(q, worldOrigin - pivot);
    obj->position += WorldVectorToParentSpace(*obj, state.objects, nextOrigin - worldOrigin);
    const Quat parentRotation = RotationFromAffineMatrix(parentWorld);
    const Quat localRotation = QuatMultiply(
        QuatMultiply(QuatMultiply(InverseRotation(parentRotation), q), parentRotation), obj->rotation);
    obj->rotation = QuatNormalize(localRotation);
    return;
  }
  const std::vector<int> verts = SelectedVertexIndices();
  if (verts.empty()) return;
  Mesh& mesh = obj->mesh;
  const Vec3 pivot = PivotLocal(*obj, mesh);
  if (mirrorAxis >= 1 && mirrorAxis <= 3) {
    ApplyMirrorCounterparts(*obj, mesh, verts, 1, {0.0f, 0.0f, 0.0f}, angle, axis, 0.0f, -1, pivot);
  }
  const Quat q = QuatFromAxisAngle(axis, angle);
  std::vector<uint8_t> selected(mesh.positions.size(), 0);
  for (int v : verts) {
    mesh.positions[static_cast<size_t>(v)] =
        pivot + QuatRotate(q, mesh.positions[static_cast<size_t>(v)] - pivot);
    selected[static_cast<size_t>(v)] = 1;
  }
  if (!proportionalEditing || proportionalRadius <= 1.0e-6f) return;
  for (int v = 0; v < mesh.VertexCount(); ++v) {
    if (selected[static_cast<size_t>(v)]) continue;
    const float w = PropWeight(Length(mesh.positions[static_cast<size_t>(v)] - pivot), proportionalRadius);
    if (w > 0.0f) {
      const Quat qw = QuatFromAxisAngle(axis, angle * w);
      mesh.positions[static_cast<size_t>(v)] =
          pivot + QuatRotate(qw, mesh.positions[static_cast<size_t>(v)] - pivot);
    }
  }
}

void Document::ApplyScale(float factor, int axis) {
  Object* obj = ActiveObject();
  if (!obj) return;
  if (state.mode == SelectionMode::Object) {
    const Mat4 world = ObjectWorldMatrix(*obj, state.objects);
    const Vec3 worldOrigin{world.m[12], world.m[13], world.m[14]};
    const Vec3 pivot = SelectionPivot(nullptr);
    Vec3 d = worldOrigin - pivot;
    if (axis < 0) d = d * factor;
    else d[axis] *= factor;
    const Vec3 nextOrigin = pivot + d;
    obj->position += WorldVectorToParentSpace(*obj, state.objects, nextOrigin - worldOrigin);
    if (axis < 0) obj->scale = obj->scale * factor;
    else obj->scale[axis] *= factor;
    return;
  }
  const std::vector<int> verts = SelectedVertexIndices();
  if (verts.empty()) return;
  Mesh& mesh = obj->mesh;
  const Vec3 pivot = PivotLocal(*obj, mesh);
  if (mirrorAxis >= 1 && mirrorAxis <= 3) {
    ApplyMirrorCounterparts(*obj, mesh, verts, 2, {0.0f, 0.0f, 0.0f}, 0.0f, {0.0f, 0.0f, 0.0f}, factor, axis,
                            pivot);
  }
  std::vector<uint8_t> selected(mesh.positions.size(), 0);
  for (int v : verts) {
    Vec3 d = mesh.positions[static_cast<size_t>(v)] - pivot;
    if (axis < 0) d = d * factor;
    else d[axis] *= factor;
    mesh.positions[static_cast<size_t>(v)] = pivot + d;
    selected[static_cast<size_t>(v)] = 1;
  }
  if (!proportionalEditing || proportionalRadius <= 1.0e-6f || factor <= 0.0f) return;
  for (int v = 0; v < mesh.VertexCount(); ++v) {
    if (selected[static_cast<size_t>(v)]) continue;
    const Vec3 d0 = mesh.positions[static_cast<size_t>(v)] - pivot;
    const float w = PropWeight(Length(d0), proportionalRadius);
    if (w <= 0.0f) continue;
    Vec3 d = d0;
    if (axis < 0) d = d * std::pow(factor, w);
    else d[axis] *= std::pow(factor, w);
    mesh.positions[static_cast<size_t>(v)] = pivot + d;
  }
}

void Document::DragTransform(float dxPixels, float dyPixels) {
  if (!session.active) return;
  session.accumX += dxPixels;
  session.accumY += dyPixels;
  state = session.base;
  const int effectiveAxis = (axisLock >= 1 && axisLock <= 3) ? axisLock : session.axis;
  const bool incrementSnap = snapEnabled || ((snapTargets & 16) != 0);
  const bool rotationSnap = snapEnabled || ((snapTargets & 32) != 0);
  const float step = snapIncrement > 1.0e-5f ? snapIncrement : 0.25f;
  const float rotStep = snapRotationDeg > 1.0e-4f ? snapRotationDeg * kPi / 180.0f : 15.0f * kPi / 180.0f;
  if (session.kind == 0) {
    const float h = viewportHeight > 1.0f ? viewportHeight : 1.0f;
    const float wpp = 2.0f * camera.distance * std::tan(camera.fovDeg * kPi / 360.0f) / h;
    Vec3 delta = camera.Right() * (session.accumX * wpp) + camera.Up() * (-session.accumY * wpp);
    if (effectiveAxis >= 1 && effectiveAxis <= 3) {
      Vec3 axisVec{0.0f, 0.0f, 0.0f};
      axisVec[effectiveAxis - 1] = 1.0f;
      const float amount = Dot(delta, axisVec);
      delta = axisVec * (incrementSnap ? SnapStep(amount, step) : amount);
    } else if (incrementSnap) {
      delta = {SnapStep(delta.x, step), SnapStep(delta.y, step), SnapStep(delta.z, step)};
    }
    ApplyMove(delta);
  } else if (session.kind == 1) {
    Vec3 axisVec = camera.Forward();
    if (effectiveAxis >= 1 && effectiveAxis <= 3) {
      axisVec = {0.0f, 0.0f, 0.0f};
      axisVec[effectiveAxis - 1] = 1.0f;
    }
    float angle = session.accumX * 0.012f;
    if (rotationSnap) angle = SnapStep(angle, rotStep);
    ApplyRotate(angle, axisVec);
  } else if (session.kind == 2) {
    float factor = Clamp(std::exp((session.accumX - session.accumY) * 0.006f), 0.02f, 50.0f);
    if (incrementSnap) factor = std::max(0.1f, SnapStep(factor, 0.1f));
    const int axis = (effectiveAxis >= 1 && effectiveAxis <= 3) ? effectiveAxis - 1 : -1;
    ApplyScale(factor, axis);
  }
}

float Document::TransformValue() const {
  if (!session.active) return 0.0f;
  const int effectiveAxis = (axisLock >= 1 && axisLock <= 3) ? axisLock : session.axis;
  const bool incrementSnap = snapEnabled || ((snapTargets & 16) != 0);
  const bool rotationSnap = snapEnabled || ((snapTargets & 32) != 0);
  const float step = snapIncrement > 1.0e-5f ? snapIncrement : 0.25f;
  const float rotStep = snapRotationDeg > 1.0e-4f ? snapRotationDeg * kPi / 180.0f : 15.0f * kPi / 180.0f;
  if (session.kind == 0) {
    const float h = viewportHeight > 1.0f ? viewportHeight : 1.0f;
    const float wpp = 2.0f * camera.distance * std::tan(camera.fovDeg * kPi / 360.0f) / h;
    const Vec3 delta = camera.Right() * (session.accumX * wpp) + camera.Up() * (-session.accumY * wpp);
    if (effectiveAxis >= 1 && effectiveAxis <= 3) {
      Vec3 axisVec{0.0f, 0.0f, 0.0f};
      axisVec[effectiveAxis - 1] = 1.0f;
      const float amount = Dot(delta, axisVec);
      return incrementSnap ? SnapStep(amount, step) : amount;
    }
    return std::sqrt(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z);
  }
  if (session.kind == 1) {
    float angle = session.accumX * 0.012f;
    if (rotationSnap) angle = SnapStep(angle, rotStep);
    return angle * 180.0f / kPi;
  }
  float factor = Clamp(std::exp((session.accumX - session.accumY) * 0.006f), 0.02f, 50.0f);
  if (incrementSnap) factor = std::max(0.1f, SnapStep(factor, 0.1f));
  return factor;
}

void Document::EndTransform(bool commit) {
  if (!session.active) return;
  const bool changed = std::fabs(session.accumX) > 1.0e-5f || std::fabs(session.accumY) > 1.0e-5f;
  if (commit && changed) {
    const char* label = session.kind == 0 ? "Mover" : (session.kind == 1 ? "Girar" : "Escalar");
    PushUndo(session.base, label);
  } else {
    state = session.base;
  }
  session.active = false;
}

bool Document::ApplyTransform(int kind, int axis, float value) {
  Object* obj = ActiveObject();
  if (!obj) return false;
  if (state.mode != SelectionMode::Object && SelectedVertexIndices().empty()) return false;
  const DocumentState before = state;
  const char* label = kind == 0 ? "Mover" : (kind == 1 ? "Girar" : "Escalar");
  const int useAxis = (axisLock >= 1 && axisLock <= 3) ? axisLock : axis;
  if (kind == 0) {
    Vec3 axisVec{0.0f, 1.0f, 0.0f};
    if (useAxis >= 1 && useAxis <= 3) {
      axisVec = {0.0f, 0.0f, 0.0f};
      axisVec[useAxis - 1] = 1.0f;
    }
    ApplyMove(axisVec * value);
  } else if (kind == 1) {
    Vec3 axisVec = camera.Forward();
    if (useAxis >= 1 && useAxis <= 3) {
      axisVec = {0.0f, 0.0f, 0.0f};
      axisVec[useAxis - 1] = 1.0f;
    }
    ApplyRotate(value * kPi / 180.0f, axisVec);
  } else if (kind == 2) {
    if (value <= 1.0e-4f) return false;
    const int a = (useAxis >= 1 && useAxis <= 3) ? useAxis - 1 : -1;
    ApplyScale(value, a);
  }
  PushUndo(before, label);
  return true;
}

void Document::SetCursor3D(const Vec3& value) {
  cursor3D = value;
}

void Document::SetPivotMode(int mode) {
  pivotMode = ClampInt(mode, 0, 5);
}

void Document::SetSnapConfig(int targets, float increment, float rotationDeg) {
  snapTargets = targets & 63;
  snapIncrement = Clamp(increment, 0.001f, 100.0f);
  snapRotationDeg = Clamp(rotationDeg, 0.1f, 180.0f);
}

void Document::SetAxisLock(int axis) {
  axisLock = ClampInt(axis, 0, 3);
}

void Document::SetMirrorAxis(int axis) {
  mirrorAxis = ClampInt(axis, 0, 3);
}

bool Document::SnapWorldAt(float screenX, float screenY, Vec3* outWorld) const {
  const Object* obj = ActiveObject();
  if (!obj) return false;
  int targets = snapTargets;
  if (targets == 0 && snapEnabled) targets = 1 | 2 | 4 | 8 | 16;
  if (targets == 0) return false;
  if ((targets & 1) != 0) {
    int vertex = -1;
    if (PickVertex(screenX, screenY, 22.0f, &vertex)) {
      if (outWorld) *outWorld = WorldPoint(*obj, obj->mesh.positions[static_cast<size_t>(vertex)]);
      return true;
    }
  }
  if ((targets & 8) != 0) {
    uint64_t key = 0;
    if (PickEdge(screenX, screenY, 18.0f, &key)) {
      const int a = static_cast<int>(key >> 32);
      const int b = static_cast<int>(key & 0xffffffffu);
      const Vec3 local = (obj->mesh.positions[static_cast<size_t>(a)] + obj->mesh.positions[static_cast<size_t>(b)]) * 0.5f;
      if (outWorld) *outWorld = WorldPoint(*obj, local);
      return true;
    }
  }
  if ((targets & 2) != 0) {
    uint64_t key = 0;
    if (PickEdge(screenX, screenY, 18.0f, &key)) {
      const int a = static_cast<int>(key >> 32);
      const int b = static_cast<int>(key & 0xffffffffu);
      float ax = 0.0f, ay = 0.0f, bx = 0.0f, by = 0.0f;
      const Vec3 wa = WorldPoint(*obj, obj->mesh.positions[static_cast<size_t>(a)]);
      const Vec3 wb = WorldPoint(*obj, obj->mesh.positions[static_cast<size_t>(b)]);
      ProjectPoint(wa, &ax, &ay, nullptr);
      ProjectPoint(wb, &bx, &by, nullptr);
      const float vx = bx - ax;
      const float vy = by - ay;
      const float len2 = vx * vx + vy * vy;
      float t = len2 > 1.0e-6f ? Clamp(((screenX - ax) * vx + (screenY - ay) * vy) / len2, 0.0f, 1.0f) : 0.5f;
      const Vec3 local = obj->mesh.positions[static_cast<size_t>(a)] +
                         (obj->mesh.positions[static_cast<size_t>(b)] - obj->mesh.positions[static_cast<size_t>(a)]) * t;
      if (outWorld) *outWorld = WorldPoint(*obj, local);
      return true;
    }
  }
  Vec3 origin;
  Vec3 dir;
  if (!MakeRay(screenX, screenY, &origin, &dir)) return false;
  if ((targets & 4) != 0) {
    int face = -1;
    if (PickFace(screenX, screenY, &face)) {
      Mat4 inv;
      if (Mat4InvertAffine(ObjectWorldMatrix(*obj, state.objects), &inv)) {
        const Vec4 lo = Mat4MulVec4(inv, {origin.x, origin.y, origin.z, 1.0f});
        const Vec4 ld = Mat4MulVec4(inv, {dir.x, dir.y, dir.z, 0.0f});
        const Vec3 localDir = Normalize({ld.x, ld.y, ld.z});
        Vec3 localHit;
        if (RayMeshHitLocal(obj->mesh, {lo.x, lo.y, lo.z}, localDir, &localHit)) {
          if (outWorld) *outWorld = WorldPoint(*obj, localHit);
          return true;
        }
      }
    }
  }
  if ((targets & 16) != 0) {
    const Vec3 forward = camera.Forward();
    const float denom = Dot(dir, forward);
    if (std::fabs(denom) > 1.0e-6f) {
      const float t = Dot(camera.target - origin, forward) / denom;
      if (t > 0.0f) {
        Vec3 p = origin + dir * t;
        const float step = snapIncrement > 1.0e-5f ? snapIncrement : 0.25f;
        p.x = SnapStep(p.x, step);
        p.y = SnapStep(p.y, step);
        p.z = SnapStep(p.z, step);
        if (outWorld) *outWorld = p;
        return true;
      }
    }
  }
  return false;
}

void Document::RecordLastOperation(const std::string& kind, const std::string& label,
                                   const std::array<float, 12>& params, int paramCount,
                                   const DocumentState& before) {
  lastOp.valid = true;
  lastOp.kind = kind;
  lastOp.label = label;
  lastOp.params = params;
  lastOp.paramCount = ClampInt(paramCount, 1, 12);
  lastOp.before = before;
  lastOp.atRevision = revision;
}

bool Document::ExecuteLastOperation() {
  Object* obj = ActiveObject();
  if (!obj) return false;
  SyncSelectionCounts();
  Mesh& mesh = obj->mesh;
  Selection& sel = state.sel;
  const auto& p = lastOp.params;
  const std::string& k = lastOp.kind;
  if (k == "extrude") {
    if (state.mode == SelectionMode::Face) return ExtrudeFaces(mesh, sel, p[0]);
    return ExtrudeEdges(mesh, sel, p[0]);
  }
  if (k == "extrude_individual") return ExtrudeFacesIndividual(mesh, sel, p[0]);
  if (k == "inset") return InsetFaces(mesh, sel, p[0]);
  if (k == "inset_region") return InsetRegionFaces(mesh, sel, p[0]);
  if (k == "extrude_along") return ExtrudeFacesAlong(mesh, sel, {p[0], p[1], p[2]}, p[3]);
  if (k == "extrude_along_individual") return ExtrudeFacesIndividualAlong(mesh, sel, {p[0], p[1], p[2]}, p[3]);
  if (k == "inset_depth") return InsetFacesDepth(mesh, sel, p[0], p[1], p[2] > 0.5f);
  if (k == "bevel") {
    const bool selectionOnly = state.mode == SelectionMode::Edge || state.mode == SelectionMode::Face;
    return BevelSelectedEdges(mesh, sel, p[0], ClampInt(static_cast<int>(std::lround(p[1])), 1, 12), selectionOnly,
                              p[2], p[3], p[4]);
  }
  if (k == "spin_axis") {
    return SpinFaces(mesh, sel, ClampInt(static_cast<int>(std::lround(p[0])), 0, 2), p[1],
                     ClampInt(static_cast<int>(std::lround(p[2])), 1, 96));
  }
  if (k == "spin") {
    return SpinFacesEx(mesh, sel, {p[0], p[1], p[2]}, {p[3], p[4], p[5]}, p[6],
                       ClampInt(static_cast<int>(std::lround(p[7])), 1, 96), p[8] > 0.5f, p[9] > 0.5f);
  }
  if (k == "bisect") {
    return BisectMeshEx(mesh, sel, {p[0], p[1], p[2]}, {p[3], p[4], p[5]}, p[6] > 0.5f,
                        ClampInt(static_cast<int>(std::lround(p[7])), 0, 2));
  }
  if (k == "slide") return SlideSelection(mesh, sel, state.mode, p[0]);
  if (k == "bridge_loops") {
    return BridgeEdgeLoops(mesh, sel, ClampInt(static_cast<int>(std::lround(p[0])), 1, 16), p[1] > 0.5f);
  }
  if (k == "bridge_faces") {
    return BridgeSelectedFacesEx(mesh, sel, ClampInt(static_cast<int>(std::lround(p[0])), 1, 16), p[1] > 0.5f);
  }
  if (k == "vertex_transform") {
    return TransformSelectedVertices(mesh, sel, state.mode, ClampInt(static_cast<int>(std::lround(p[0])), 0, 4),
                                     ClampInt(static_cast<int>(std::lround(p[1])), 0, 2), p[2]);
  }
  if (k == "rip") return RipSelection(mesh, sel, state.mode, {p[0], p[1], p[2]}, p[3], p[4] > 0.5f);
  if (k == "weld") return WeldSelected(mesh, sel, state.mode, p[0] > 0.5f);
  if (k == "grid_fill") return GridFillSelected(mesh, sel);
  return false;
}

bool Document::AdjustLastOperation(int paramIndex, float value) {
  if (!LastOperationValid() || paramIndex < 0 || paramIndex >= lastOp.paramCount) return false;
  if (paramIndex >= 12) return false;
  const std::array<float, 12> oldParams = lastOp.params;
  const DocumentState before = lastOp.before;
  const DocumentState current = state;
  state = before;
  lastOp.params[paramIndex] = value;
  const bool ok = ExecuteLastOperation();
  if (!ok) {
    state = current;
    lastOp.params = oldParams;
    return false;
  }
  if (lastOp.kind == "grid_fill" || lastOp.kind == "bridge_loops" || lastOp.kind == "vertex_transform" ||
      lastOp.kind == "rip" || lastOp.kind == "weld") {
    state.sel.Resize(state.objects[static_cast<size_t>(state.active)].mesh);
  }
  PushUndo(before, lastOp.label);
  lastOp.atRevision = revision;
  InvalidateStatsCache();
  return true;
}

bool Document::LoopCutSelectedEx(int cuts, float slide, bool selectRing) {
  Object* obj = ActiveObject();
  if (!obj || state.mode != SelectionMode::Edge) return false;
  SyncSelectionCounts();
  if (state.sel.edges.empty()) return false;
  const std::vector<uint64_t> keys(state.sel.edges.begin(), state.sel.edges.end());
  const DocumentState before = state;
  std::unordered_set<uint64_t> newEdges;
  bool any = false;
  for (uint64_t key : keys) {
    Selection temp;
    temp.Resize(obj->mesh);
    if (LoopCutAtEdgeEx(obj->mesh, temp, key, cuts, slide, selectRing)) {
      any = true;
      newEdges.insert(temp.edges.begin(), temp.edges.end());
    }
  }
  if (any) {
    state.sel.Resize(obj->mesh);
    state.sel.edges = std::move(newEdges);
  }
  return CommitOp(before, "Loop cut", any);
}

bool Document::ExtrudeAlong(float dx, float dy, float dz, float normalScale, bool individual) {
  Object* obj = ActiveObject();
  if (!obj || state.mode != SelectionMode::Face) return false;
  SyncSelectionCounts();
  const DocumentState before = state;
  Vec3 localDelta{dx, dy, dz};
  Mat4 inv;
  if (Mat4InvertAffine(ObjectWorldMatrix(*obj, state.objects), &inv)) {
    const Vec4 d = Mat4MulVec4(inv, {dx, dy, dz, 0.0f});
    localDelta = {d.x, d.y, d.z};
  }
  const bool ok = individual ? ExtrudeFacesIndividualAlong(obj->mesh, state.sel, localDelta, normalScale)
                             : ExtrudeFacesAlong(obj->mesh, state.sel, localDelta, normalScale);
  const std::string label = individual ? "Extrudar ao longo (individual)" : "Extrudar ao longo";
  const bool committed = CommitOp(before, label, ok);
  if (committed) {
    std::array<float, 12> params{};
    params[0] = localDelta.x;
    params[1] = localDelta.y;
    params[2] = localDelta.z;
    params[3] = normalScale;
    RecordLastOperation(individual ? "extrude_along_individual" : "extrude_along", label, params, 4, before);
  }
  return committed;
}

bool Document::InsetDepth(float amount, float depth, bool region) {
  Object* obj = ActiveObject();
  if (!obj || state.mode != SelectionMode::Face) return false;
  SyncSelectionCounts();
  const DocumentState before = state;
  const bool ok = InsetFacesDepth(obj->mesh, state.sel, amount, depth, region);
  const bool committed = CommitOp(before, region ? "Inserir regi\u00e3o com profundidade" : "Inserir face com profundidade", ok);
  if (committed) {
    std::array<float, 12> params{};
    params[0] = amount;
    params[1] = depth;
    params[2] = region ? 1.0f : 0.0f;
    RecordLastOperation("inset_depth", region ? "Inserir regi\u00e3o com profundidade" : "Inserir face com profundidade",
                        params, 3, before);
  }
  return committed;
}

bool Document::BevelEx(float width, int segments, float profile, float percent, float angleLimitDeg) {
  Object* obj = ActiveObject();
  if (!obj || state.mode == SelectionMode::Object) return false;
  SyncSelectionCounts();
  const DocumentState before = state;
  const bool selectionOnly = state.mode == SelectionMode::Edge || state.mode == SelectionMode::Face;
  const bool ok = BevelSelectedEdges(obj->mesh, state.sel, width, segments, selectionOnly, profile, percent,
                                     angleLimitDeg);
  const bool committed = CommitOp(before, "Bisel", ok);
  if (committed) {
    std::array<float, 12> params{};
    params[0] = width;
    params[1] = static_cast<float>(segments);
    params[2] = profile;
    params[3] = percent;
    params[4] = angleLimitDeg;
    RecordLastOperation("bevel", "Bisel", params, 5, before);
  }
  return committed;
}

bool Document::SpinEx(float ax, float ay, float az, float angleDeg, int steps, bool duplicate, bool mergeEnds) {
  Object* obj = ActiveObject();
  if (!obj || state.mode != SelectionMode::Face) return false;
  SyncSelectionCounts();
  const Vec3 worldAxis{ax, ay, az};
  if (LengthSq(worldAxis) < 1.0e-12f) return false;
  const DocumentState before = state;
  const Vec3 axisWorld = Normalize(worldAxis);
  bool visible = false;
  const Vec3 pivotWorld = SelectionPivot(&visible);
  Mat4 inv;
  if (!Mat4InvertAffine(ObjectWorldMatrix(*obj, state.objects), &inv)) return false;
  const Vec4 pw = Mat4MulVec4(inv, {pivotWorld.x, pivotWorld.y, pivotWorld.z, 1.0f});
  const Quat invRot = InverseRotation(obj->rotation);
  const Vec3 localAxis = QuatRotate(invRot, axisWorld);
  const bool ok = SpinFacesEx(obj->mesh, state.sel, localAxis, {pw.x, pw.y, pw.z}, angleDeg, steps, duplicate,
                              mergeEnds);
  const bool committed = CommitOp(before, "Girar perfil", ok);
  if (committed) {
    std::array<float, 12> params{};
    params[0] = localAxis.x;
    params[1] = localAxis.y;
    params[2] = localAxis.z;
    params[3] = pw.x;
    params[4] = pw.y;
    params[5] = pw.z;
    params[6] = angleDeg;
    params[7] = static_cast<float>(steps);
    params[8] = duplicate ? 1.0f : 0.0f;
    params[9] = mergeEnds ? 1.0f : 0.0f;
    RecordLastOperation("spin", "Girar perfil", params, 10, before);
  }
  return committed;
}

bool Document::BisectPlane(const Vec3& point, const Vec3& normal, bool fill, int keepSide) {
  Object* obj = ActiveObject();
  if (!obj || obj->mesh.faces.empty() || LengthSq(normal) < 1.0e-12f) return false;
  SyncSelectionCounts();
  const DocumentState before = state;
  const Vec3 safeScale{std::fabs(obj->scale.x) > 1.0e-6f ? obj->scale.x : 1.0f,
                       std::fabs(obj->scale.y) > 1.0e-6f ? obj->scale.y : 1.0f,
                       std::fabs(obj->scale.z) > 1.0e-6f ? obj->scale.z : 1.0f};
  const Quat invRotation = InverseRotation(obj->rotation);
  const Vec3 rel = QuatRotate(invRotation, point - obj->position);
  const Vec3 localPoint{rel.x / safeScale.x, rel.y / safeScale.y, rel.z / safeScale.z};
  const Vec3 localNormal = QuatRotate(invRotation, normal) * safeScale;
  const bool ok = BisectMeshEx(obj->mesh, state.sel, localPoint, localNormal, fill, keepSide);
  const bool committed = CommitOp(before, "Cortar malha", ok);
  if (committed) {
    std::array<float, 12> params{};
    params[0] = localPoint.x;
    params[1] = localPoint.y;
    params[2] = localPoint.z;
    params[3] = localNormal.x;
    params[4] = localNormal.y;
    params[5] = localNormal.z;
    params[6] = fill ? 1.0f : 0.0f;
    params[7] = static_cast<float>(ClampInt(keepSide, 0, 2));
    RecordLastOperation("bisect", "Cortar malha", params, 8, before);
  }
  return committed;
}

bool Document::BisectScreenEx(float x0, float y0, float x1, float y1, bool fill, int keepSide) {
  Object* obj = ActiveObject();
  if (!obj || obj->mesh.faces.empty()) return false;
  Vec3 o0{0.0f, 0.0f, 0.0f};
  Vec3 d0{0.0f, 0.0f, -1.0f};
  Vec3 o1{0.0f, 0.0f, 0.0f};
  Vec3 d1{0.0f, 0.0f, -1.0f};
  if (!MakeRay(x0, y0, &o0, &d0) || !MakeRay(x1, y1, &o1, &d1)) return false;
  Vec3 normal = Cross(d0, d1);
  if (LengthSq(normal) < 1.0e-10f) return false;
  normal = Normalize(normal);
  const Vec3 safeScale{std::fabs(obj->scale.x) > 1.0e-6f ? obj->scale.x : 1.0f,
                       std::fabs(obj->scale.y) > 1.0e-6f ? obj->scale.y : 1.0f,
                       std::fabs(obj->scale.z) > 1.0e-6f ? obj->scale.z : 1.0f};
  const Quat invRotation = InverseRotation(obj->rotation);
  const Vec3 rel = QuatRotate(invRotation, o0 - obj->position);
  const Vec3 localPoint{rel.x / safeScale.x, rel.y / safeScale.y, rel.z / safeScale.z};
  const Vec3 localNormal = QuatRotate(invRotation, normal) * safeScale;
  SyncSelectionCounts();
  const DocumentState before = state;
  const bool ok = BisectMeshEx(obj->mesh, state.sel, localPoint, localNormal, fill, keepSide);
  const bool committed = CommitOp(before, "Cortar malha", ok);
  if (committed) {
    std::array<float, 12> params{};
    params[0] = localPoint.x;
    params[1] = localPoint.y;
    params[2] = localPoint.z;
    params[3] = localNormal.x;
    params[4] = localNormal.y;
    params[5] = localNormal.z;
    params[6] = fill ? 1.0f : 0.0f;
    params[7] = static_cast<float>(ClampInt(keepSide, 0, 2));
    RecordLastOperation("bisect", "Cortar malha", params, 8, before);
  }
  return committed;
}

bool Document::SlideSelectionOp(float factor) {
  Object* obj = ActiveObject();
  if (!obj || (state.mode != SelectionMode::Edge && state.mode != SelectionMode::Vertex)) return false;
  SyncSelectionCounts();
  const DocumentState before = state;
  const bool ok = SlideSelection(obj->mesh, state.sel, state.mode, factor);
  const bool committed = CommitOp(before, "Deslizar", ok);
  if (committed) {
    std::array<float, 12> params{};
    params[0] = factor;
    RecordLastOperation("slide", "Deslizar", params, 1, before);
  }
  return committed;
}

bool Document::GridFill() {
  Object* obj = ActiveObject();
  if (!obj || state.mode != SelectionMode::Edge) return false;
  SyncSelectionCounts();
  const DocumentState before = state;
  const bool ok = GridFillSelected(obj->mesh, state.sel);
  if (ok) {
    state.sel.Resize(obj->mesh);
    state.mode = SelectionMode::Face;
    state.sel.verts.assign(state.sel.verts.size(), 0);
    state.sel.edges.clear();
  }
  const bool committed = CommitOp(before, "Grid Fill", ok);
  if (committed) RecordLastOperation("grid_fill", "Grid Fill", std::array<float, 12>{}, 1, before);
  return committed;
}

bool Document::BridgeLoops(int segments, bool twist) {
  Object* obj = ActiveObject();
  if (!obj || state.mode != SelectionMode::Edge) return false;
  SyncSelectionCounts();
  const DocumentState before = state;
  const bool ok = BridgeEdgeLoops(obj->mesh, state.sel, segments, twist);
  const bool committed = CommitOp(before, "Criar ponte entre loops", ok);
  if (committed) {
    std::array<float, 12> params{};
    params[0] = static_cast<float>(segments);
    params[1] = twist ? 1.0f : 0.0f;
    RecordLastOperation("bridge_loops", "Criar ponte entre loops", params, 2, before);
  }
  return committed;
}

bool Document::BridgeFacesEx(int segments, bool twist) {
  Object* obj = ActiveObject();
  if (!obj || state.mode != SelectionMode::Face) return false;
  SyncSelectionCounts();
  const DocumentState before = state;
  const bool ok = BridgeSelectedFacesEx(obj->mesh, state.sel, segments, twist);
  const bool committed = CommitOp(before, "Criar ponte", ok);
  if (committed) {
    std::array<float, 12> params{};
    params[0] = static_cast<float>(segments);
    params[1] = twist ? 1.0f : 0.0f;
    RecordLastOperation("bridge_faces", "Criar ponte", params, 2, before);
  }
  return committed;
}

bool Document::VertexTransform(int op, int axis, float factor) {
  Object* obj = ActiveObject();
  if (!obj || state.mode == SelectionMode::Object) return false;
  SyncSelectionCounts();
  const DocumentState before = state;
  const bool ok = TransformSelectedVertices(obj->mesh, state.sel, state.mode, op, axis, factor);
  static const char* kLabels[] = {"Esfera", "Cisalhamento", "Achatamento", "Aleatorizar", "Suavizar"};
  const int safeOp = ClampInt(op, 0, 4);
  const bool committed = CommitOp(before, kLabels[safeOp], ok);
  if (committed) {
    std::array<float, 12> params{};
    params[0] = static_cast<float>(safeOp);
    params[1] = static_cast<float>(ClampInt(axis, 0, 2));
    params[2] = factor;
    RecordLastOperation("vertex_transform", kLabels[safeOp], params, 3, before);
  }
  return committed;
}

bool Document::Rip(float dx, float dy, float dz, float factor, bool fill) {
  Object* obj = ActiveObject();
  if (!obj || (state.mode != SelectionMode::Edge && state.mode != SelectionMode::Vertex)) return false;
  SyncSelectionCounts();
  const DocumentState before = state;
  Vec3 dirLocal{dx, dy, dz};
  if (LengthSq(dirLocal) > 1.0e-12f) {
    dirLocal = QuatRotate(InverseRotation(obj->rotation), Normalize(dirLocal));
  } else {
    dirLocal = {0.0f, 0.0f, 0.0f};
  }
  const bool ok = RipSelection(obj->mesh, state.sel, state.mode, dirLocal, factor, fill);
  const bool committed = CommitOp(before, "Rasgar", ok);
  if (committed) {
    std::array<float, 12> params{};
    params[0] = dirLocal.x;
    params[1] = dirLocal.y;
    params[2] = dirLocal.z;
    params[3] = factor;
    params[4] = fill ? 1.0f : 0.0f;
    RecordLastOperation("rip", "Rasgar", params, 5, before);
  }
  return committed;
}

bool Document::SplitSelection() {
  Object* obj = ActiveObject();
  if (!obj || state.mode == SelectionMode::Object) return false;
  SyncSelectionCounts();
  const DocumentState before = state;
  const bool ok = SplitSelectionGeometry(obj->mesh, state.sel, state.mode);
  return CommitOp(before, "Dividir sele\u00e7\u00e3o", ok);
}

bool Document::SplitByEdgeOp() {
  Object* obj = ActiveObject();
  if (!obj || state.mode != SelectionMode::Edge) return false;
  SyncSelectionCounts();
  const DocumentState before = state;
  const bool ok = SplitBySelectedEdges(obj->mesh, state.sel);
  return CommitOp(before, "Dividir por aresta", ok);
}

bool Document::WeldSelection(bool toCenter) {
  Object* obj = ActiveObject();
  if (!obj || state.mode == SelectionMode::Object) return false;
  SyncSelectionCounts();
  const DocumentState before = state;
  const bool ok = WeldSelected(obj->mesh, state.sel, state.mode, toCenter);
  const bool committed = CommitOp(before, "Soldar", ok);
  if (committed) {
    std::array<float, 12> params{};
    params[0] = toCenter ? 1.0f : 0.0f;
    RecordLastOperation("weld", "Soldar", params, 1, before);
  }
  return committed;
}

bool Document::RemoveDoublesInSelection(float tolerance) {
  return MergeByDistance(tolerance);
}

bool Document::RemoveDegenerate(float tolerance) {
  Object* obj = ActiveObject();
  if (!obj) return false;
  const DocumentState before = state;
  const int removed = RemoveDegenerateGeometry(obj->mesh, state.sel, Clamp(tolerance, 1.0e-5f, 1.0f));
  if (removed <= 0) {
    state = before;
    return false;
  }
  state.sel.Resize(obj->mesh);
  state.mode = state.mode == SelectionMode::Object ? SelectionMode::Face : state.mode;
  PushUndo(before, "Remover degenerados");
  return true;
}

bool Document::SelectSimilarOp(int criterion, float threshold) {
  Object* obj = ActiveObject();
  if (!obj) return false;
  SyncSelectionCounts();
  const bool ok = SelectSimilar(obj->mesh, state.sel, state.mode, criterion, threshold);
  if (ok) SyncSelectionCounts();
  return ok;
}

bool Document::SelectBoundaryOp() {
  Object* obj = ActiveObject();
  if (!obj) return false;
  SyncSelectionCounts();
  const bool ok = SelectBoundary(obj->mesh, state.sel, state.mode);
  if (ok) SyncSelectionCounts();
  return ok;
}

bool Document::SelectNonManifoldOp() {
  Object* obj = ActiveObject();
  if (!obj) return false;
  SyncSelectionCounts();
  const bool ok = SelectNonManifold(obj->mesh, state.sel, state.mode);
  if (ok) SyncSelectionCounts();
  return ok;
}

bool Document::SelectBySides(int sides) {
  Object* obj = ActiveObject();
  if (!obj || state.mode != SelectionMode::Face) return false;
  SyncSelectionCounts();
  const bool ok = SelectFacesBySideCount(obj->mesh, state.sel, sides);
  if (ok) SyncSelectionCounts();
  return ok;
}

bool Document::SelectShortestPathOp() {
  Object* obj = ActiveObject();
  if (!obj) return false;
  SyncSelectionCounts();
  const bool ok = SelectShortestPath(obj->mesh, state.sel, state.mode);
  if (ok) SyncSelectionCounts();
  return ok;
}

bool Document::ResolveKnifeWorld(float screenX, float screenY, Vec3* outWorld) const {
  if (!outWorld) return false;
  if (snapTargets != 0) {
    Vec3 snapped;
    if (SnapWorldAt(screenX, screenY, &snapped)) {
      *outWorld = snapped;
      return true;
    }
  }
  Vec3 origin;
  Vec3 dir;
  if (!MakeRay(screenX, screenY, &origin, &dir)) return false;
  const Object* obj = ActiveObject();
  if (obj) {
    Mat4 inv;
    if (Mat4InvertAffine(ObjectWorldMatrix(*obj, state.objects), &inv)) {
      const Vec4 lo = Mat4MulVec4(inv, {origin.x, origin.y, origin.z, 1.0f});
      const Vec4 ld = Mat4MulVec4(inv, {dir.x, dir.y, dir.z, 0.0f});
      const Vec3 localDir = Normalize({ld.x, ld.y, ld.z});
      Vec3 localHit;
      if (RayMeshHitLocal(obj->mesh, {lo.x, lo.y, lo.z}, localDir, &localHit)) {
        *outWorld = WorldPoint(*obj, localHit);
        return true;
      }
    }
  }
  const Vec3 forward = camera.Forward();
  const float denom = Dot(dir, forward);
  if (std::fabs(denom) < 1.0e-6f) return false;
  float t = Dot(camera.target - origin, forward) / denom;
  if (t <= 0.0f) t = camera.distance;
  *outWorld = origin + dir * t;
  return true;
}

void Document::KnifeBegin(float screenX, float screenY) {
  knifeActive = true;
  knifeScreen.clear();
  knifeWorld.clear();
  knifeScreen.push_back({screenX, screenY});
  Vec3 world;
  if (ResolveKnifeWorld(screenX, screenY, &world)) knifeWorld.push_back(world);
}

void Document::KnifeAddPoint(float screenX, float screenY) {
  if (!knifeActive) return;
  knifeScreen.push_back({screenX, screenY});
  Vec3 world;
  if (ResolveKnifeWorld(screenX, screenY, &world)) knifeWorld.push_back(world);
}

bool Document::KnifeFinish() {
  if (!knifeActive) return false;
  knifeActive = false;
  Object* obj = ActiveObject();
  bool ok = false;
  if (obj && knifeWorld.size() >= 2) {
    SyncSelectionCounts();
    const DocumentState before = state;
    ok = KnifeCutMesh(obj->mesh, state.sel, knifeWorld, camera.Forward());
    if (ok) state.sel.Resize(obj->mesh);
    ok = CommitOp(before, "Faca", ok);
  }
  knifeScreen.clear();
  knifeWorld.clear();
  return ok;
}

void Document::KnifeCancel() {
  knifeActive = false;
  knifeScreen.clear();
  knifeWorld.clear();
}

bool Document::KnifeProjectObject(int cutterIndex) {
  Object* obj = ActiveObject();
  if (!obj || cutterIndex < 0 || cutterIndex >= static_cast<int>(state.objects.size())) return false;
  if (state.objects[static_cast<size_t>(cutterIndex)].mesh.VertexCount() < 3) return false;
  const Object& cutterObject = state.objects[static_cast<size_t>(cutterIndex)];
  Mesh cutter = cutterObject.mesh;
  for (Vec3& p : cutter.positions) p = WorldPoint(cutterObject, p);
  SyncSelectionCounts();
  const DocumentState before = state;
  const bool ok = KnifeProjectMesh(obj->mesh, state.sel, cutter, camera.Forward());
  if (ok) state.sel.Resize(obj->mesh);
  return CommitOp(before, "Knife Project", ok);
}

Vec3 Document::SelectionPivot(bool* visible) const {
  const Object* obj = ActiveObject();
  if (!obj) {
    if (visible) *visible = false;
    return {0.0f, 0.0f, 0.0f};
  }
  if (state.mode == SelectionMode::Object) {
    if (pivotMode == 1) {
      if (visible) *visible = true;
      return cursor3D;
    }
    if (pivotMode != 5) {
      const Mesh* evaluated = EvaluatedMesh(state.active);
      const Mesh& geometry = (evaluated && !evaluated->positions.empty()) ? *evaluated : obj->mesh;
      const Aabb box = MeshBounds(geometry);
      if (box.valid) {
        if (visible) *visible = true;
        return WorldPoint(*obj, (box.min + box.max) * 0.5f);
      }
    }
    if (visible) *visible = true;
    const Mat4 world = ObjectWorldMatrix(*obj, state.objects);
    return {world.m[12], world.m[13], world.m[14]};
  }
  const std::vector<int> verts = SelectedVertexIndices();
  if (verts.empty()) {
    if (visible) *visible = false;
    return {0.0f, 0.0f, 0.0f};
  }
  Vec3 center{0.0f, 0.0f, 0.0f};
  for (int v : verts) center += WorldPoint(*obj, obj->mesh.positions[v]);
  center = center / static_cast<float>(verts.size());
  if (visible) *visible = true;
  return center;
}

Vec3 Document::SelectionCenterWorld(bool* visible) const { return SelectionPivot(visible); }

int Document::CountTriangles(const Mesh& mesh) const {
  int tris = 0;
  for (int f = 0; f < mesh.FaceCount(); ++f) {
    const int n = static_cast<int>(mesh.faces[f].v.size());
    if (n < 3) continue;
    if (n <= 4) {
      tris += n - 2;
      continue;
    }
    tris += static_cast<int>(TriangulateFace(mesh, f).size());
  }
  return tris;
}

void Document::BuildSurface() {
  surfaceVertices.clear();
  surfaceIndices.clear();
  surfaceGroups.clear();
  surfacePatchMeta.clear();
  surfacePatchData.clear();
  sculptPatchValid = false;
  sculptSurfaceActive = false;
  sculptSlotOfVertex.clear();
  sculptSlotStart.clear();
  sculptSlotIndices.clear();
  const float cosLimit = std::cos(40.0f * kPi / 180.0f);
  const Vec3 accent{1.0f, 0.45f, 0.12f};
  size_t totalTris = 0;
  for (int oi = 0; oi < static_cast<int>(state.objects.size()); ++oi) {
    if (!ObjectIsVisible(oi)) continue;
    if (state.objects[static_cast<size_t>(oi)].isCurve) continue;
    const Mesh* eval = EvaluatedMesh(oi);
    if (!eval) continue;
    for (const Face& face : eval->faces) {
      const size_t n = face.v.size();
      if (n >= 3) totalTris += n - 2;
    }
  }
  surfaceIndices.reserve(totalTris * 3);
  for (int oi = 0; oi < static_cast<int>(state.objects.size()); ++oi) {
    const Object& object = state.objects[static_cast<size_t>(oi)];
    if (!ObjectIsVisible(oi)) continue;
    if (object.isCurve) continue;
    const Mesh* evalPtr = EvaluatedMesh(oi);
    if (!evalPtr) continue;
    const Mesh& eval = *evalPtr;
    const int faceCount = eval.FaceCount();
    const int vertCount = eval.VertexCount();
    if (faceCount == 0 || vertCount == 0) continue;
    const int slots = object.MaterialCount();
    const bool hasUV = eval.cornerUV.size() == eval.CornerCount();
    const bool hasColor = eval.cornerColor.size() == eval.CornerCount();
    // Fast sculpt buffer: shared smooth slots are recorded per mesh vertex so
    // dabs patch positions and normals without rebuilding the whole surface.
    const bool fastSculpt = sculptMode && oi == state.active && !object.HasEnabledModifiers() &&
                            eval.positions.data() == object.mesh.positions.data();
    std::vector<std::pair<int, int>> sculptEmitted;
    const float objectCosLimit = fastSculpt ? -1.0f
                                            : (object.shading == 0 ? 2.0f : (object.shading == 2 ? -1.0f : cosLimit));
    const bool smoothAllowed = fastSculpt || object.shading != 0;
    std::vector<Vec3> faceNormals(static_cast<size_t>(faceCount));
    std::vector<Vec3> vertexNormals(static_cast<size_t>(vertCount), Vec3{0.0f, 0.0f, 0.0f});
    for (int f = 0; f < faceCount; ++f) {
      faceNormals[static_cast<size_t>(f)] = FaceNormal(eval, f);
      for (int v : eval.faces[static_cast<size_t>(f)].v) {
        if (v >= 0 && v < vertCount) vertexNormals[static_cast<size_t>(v)] += faceNormals[static_cast<size_t>(f)];
      }
    }
    for (Vec3& n : vertexNormals) {
      const float lenSq = LengthSq(n);
      n = lenSq > 1.0e-12f ? n / std::sqrt(lenSq) : Vec3{0.0f, 0.0f, 0.0f};
    }
    const bool tintFaces = !sculptMode && oi == state.active && state.mode == SelectionMode::Face &&
                           !object.HasEnabledModifiers();
    std::vector<size_t> cornerStart;
    if (hasUV || hasColor) {
      cornerStart.resize(static_cast<size_t>(faceCount) + 1, 0);
      for (int f = 0; f < faceCount; ++f) {
        cornerStart[static_cast<size_t>(f) + 1] =
            cornerStart[static_cast<size_t>(f)] + eval.faces[static_cast<size_t>(f)].v.size();
      }
    }
    // Shared smooth vertices keep the render buffer close to the mesh vertex count.
    // When UVs or corner colors vary per corner, sharing is keyed by those values too.
    const bool valueShare = hasUV || hasColor;
    std::vector<int> smoothPlain;
    std::vector<int> smoothSelected;
    std::unordered_map<uint64_t, int> smoothMap;
    if (!valueShare) {
      smoothPlain.assign(static_cast<size_t>(vertCount) * static_cast<size_t>(slots), -1);
      if (tintFaces) smoothSelected.assign(static_cast<size_t>(vertCount) * static_cast<size_t>(slots), -1);
    }
    auto emitVertex = [&](const Vec3& localPos, const Vec3& localNormal, const Vec4& color, float rough, float metal,
                          const Vec3& emissive, const Vec2& uv) -> int {
      const int index = static_cast<int>(surfaceVertices.size() / static_cast<size_t>(kSurfaceFloats));
      // Surface vertices stay in object space. The renderer applies the world
      // matrix per object, so transforms do not need a geometry rebuild.
      surfaceVertices.push_back(localPos.x);
      surfaceVertices.push_back(localPos.y);
      surfaceVertices.push_back(localPos.z);
      surfaceVertices.push_back(localNormal.x);
      surfaceVertices.push_back(localNormal.y);
      surfaceVertices.push_back(localNormal.z);
      surfaceVertices.push_back(color.x);
      surfaceVertices.push_back(color.y);
      surfaceVertices.push_back(color.z);
      surfaceVertices.push_back(color.w);
      surfaceVertices.push_back(uv.x);
      surfaceVertices.push_back(uv.y);
      surfaceVertices.push_back(rough);
      surfaceVertices.push_back(metal);
      surfaceVertices.push_back(emissive.x);
      surfaceVertices.push_back(emissive.y);
      surfaceVertices.push_back(emissive.z);
      return index;
    };
    for (int slot = 0; slot < slots; ++slot) {
      const Material& material = object.MaterialSlot(slot);
      auto validImage = [&](int index) {
        return (index >= 0 && index < static_cast<int>(state.images.size())) ? index : -1;
      };
      const Vec3 emissive = material.emissive * material.emissionStrength;
      const size_t groupStart = surfaceIndices.size();
      for (int f = 0; f < faceCount; ++f) {
        if (static_cast<int>(FaceMaterialAt(eval, f)) != slot) continue;
        const Face& face = eval.faces[static_cast<size_t>(f)];
        const int n = static_cast<int>(face.v.size());
        if (n < 3) continue;
        const bool faceSelected =
            tintFaces && f < static_cast<int>(state.sel.faces.size()) && state.sel.faces[f] != 0;
        const Vec3& fn = faceNormals[static_cast<size_t>(f)];
        const size_t cornerBase = cornerStart.empty() ? 0 : cornerStart[static_cast<size_t>(f)];
        const int baseVertex = static_cast<int>(surfaceVertices.size() / static_cast<size_t>(kSurfaceFloats));
        std::vector<int> localCorner(static_cast<size_t>(n));
        for (int i = 0; i < n; ++i) {
          const int v = face.v[static_cast<size_t>(i)];
          Vec3 baseColor = hasColor ? Vec3{eval.cornerColor[cornerBase + i].x, eval.cornerColor[cornerBase + i].y,
                                           eval.cornerColor[cornerBase + i].z}
                                    : material.color;
          float alpha = material.opacity;
          if (hasColor) alpha *= Clamp(eval.cornerColor[cornerBase + i].w, 0.0f, 1.0f);
          Vec3 color = faceSelected ? Lerp(baseColor, accent, 0.55f) : baseColor;
          if (!eval.mask.empty() && eval.mask.size() == eval.positions.size() && v >= 0 &&
              v < static_cast<int>(eval.mask.size())) {
            const float mask = Clamp(eval.mask[static_cast<size_t>(v)], 0.0f, 1.0f);
            color = Lerp(color, Vec3{0.07f, 0.09f, 0.15f}, mask * 0.72f);
          }
          const Vec4 rgba{color.x, color.y, color.z, alpha};
          const Vec2 uv = hasUV ? eval.cornerUV[cornerBase + i] : Vec2{0.0f, 0.0f};
          int surfaceIndex = -1;
          if (smoothAllowed && v >= 0 && v < vertCount) {
            const Vec3& vn = vertexNormals[static_cast<size_t>(v)];
            if (LengthSq(vn) > 0.5f && Dot(fn, vn) >= objectCosLimit) {
              if (valueShare) {
                uint64_t key = static_cast<uint64_t>(v) * 1315423911ull + static_cast<uint64_t>(slot + 1) * 2654435761ull;
                auto mixKey = [&](float value) {
                  uint32_t bits = 0;
                  std::memcpy(&bits, &value, sizeof(bits));
                  key ^= static_cast<uint64_t>(bits) + 0x9e3779b97f4a7c15ull + (key << 6) + (key >> 2);
                };
                if (faceSelected) mixKey(1.0f);
                if (hasUV) { mixKey(uv.x); mixKey(uv.y); }
                if (hasColor) { mixKey(rgba.x); mixKey(rgba.y); mixKey(rgba.z); mixKey(rgba.w); }
                // Keep the exact vertex identity in the key so hash collisions between
                // neighbouring vertices cannot reuse the wrong slot.
                key ^= static_cast<uint64_t>(v) * 0x9e3779b97f4a7c15ull;
                auto it = smoothMap.find(key);
                if (it == smoothMap.end()) {
                  const int slotIndex = emitVertex(eval.positions[static_cast<size_t>(v)], vn, rgba,
                                                   material.roughness, material.metalness, emissive, uv);
                  smoothMap.emplace(key, slotIndex);
                  if (fastSculpt) sculptEmitted.push_back({v, slotIndex});
                  surfaceIndex = slotIndex;
                } else {
                  surfaceIndex = it->second;
                }
              } else {
                std::vector<int>& table = faceSelected ? smoothSelected : smoothPlain;
                const size_t key = static_cast<size_t>(slot) * static_cast<size_t>(vertCount) + static_cast<size_t>(v);
                int& slotIndex = table[key];
                if (slotIndex < 0) {
                  slotIndex = emitVertex(eval.positions[static_cast<size_t>(v)], vn, rgba, material.roughness,
                                         material.metalness, emissive, uv);
                  if (fastSculpt) sculptEmitted.push_back({v, slotIndex});
                }
                surfaceIndex = slotIndex;
              }
            }
          }
          if (surfaceIndex < 0) {
            surfaceIndex = emitVertex(eval.positions[static_cast<size_t>(v)], fn, rgba, material.roughness,
                                      material.metalness, emissive, uv);
          }
          localCorner[static_cast<size_t>(i)] = surfaceIndex - baseVertex;
        }
        auto pushTri = [&](int a, int b, int c) {
          surfaceIndices.push_back(static_cast<uint32_t>(baseVertex + localCorner[static_cast<size_t>(a)]));
          surfaceIndices.push_back(static_cast<uint32_t>(baseVertex + localCorner[static_cast<size_t>(b)]));
          surfaceIndices.push_back(static_cast<uint32_t>(baseVertex + localCorner[static_cast<size_t>(c)]));
        };
        auto pushTriVerts = [&](int a, int b, int c) {
          int corner[3] = {-1, -1, -1};
          const int values[3] = {a, b, c};
          for (int k = 0; k < 3; ++k) {
            for (int i = 0; i < n; ++i) {
              if (face.v[static_cast<size_t>(i)] == values[k]) {
                corner[k] = i;
                break;
              }
            }
          }
          if (corner[0] < 0 || corner[1] < 0 || corner[2] < 0) return;
          pushTri(corner[0], corner[1], corner[2]);
        };
        if (n == 3) {
          pushTri(0, 1, 2);
        } else if (n == 4) {
          bool convex = true;
          for (int i = 0; i < 4 && convex; ++i) {
            const Vec3& a = eval.positions[static_cast<size_t>(face.v[static_cast<size_t>(i)])];
            const Vec3& b = eval.positions[static_cast<size_t>(face.v[static_cast<size_t>((i + 1) % 4)])];
            const Vec3& c = eval.positions[static_cast<size_t>(face.v[static_cast<size_t>((i + 2) % 4)])];
            if (Dot(Cross(b - a, c - b), fn) <= 0.0f) convex = false;
          }
          if (convex) {
            pushTri(0, 1, 2);
            pushTri(0, 2, 3);
          } else {
            for (const auto& tri : TriangulateFace(eval, f)) pushTriVerts(tri[0], tri[1], tri[2]);
          }
        } else {
          for (const auto& tri : TriangulateFace(eval, f)) pushTriVerts(tri[0], tri[1], tri[2]);
        }
      }
      if (surfaceIndices.size() > groupStart) {
        static_assert(sizeof(SurfaceGroup) == static_cast<size_t>(kSurfaceGroupStrideInts) * sizeof(int),
                      "SurfaceGroup must stay packed for the JNI buffer");
        SurfaceGroup group;
        group.indexOffset = static_cast<uint32_t>(groupStart);
        group.indexCount = static_cast<uint32_t>(surfaceIndices.size() - groupStart);
        group.baseImage = validImage(material.baseColorImage);
        group.normalImage = validImage(material.normalImage);
        group.occlusionImage = validImage(material.occlusionImage);
        group.mrImage = validImage(material.metallicRoughnessImage);
        group.object = oi;
        group.mapMode = ClampInt(material.mapMode, 0, 4);
        group.unlit = material.unlit ? 1 : 0;
        group.scaleU = material.scaleU;
        group.scaleV = material.scaleV;
        group.offsetU = material.offsetU;
        group.offsetV = material.offsetV;
        group.rotation = material.rotation;
        group.normalStrength = Clamp(material.normalStrength, 0.0f, 4.0f);
        group.occlusionStrength = Clamp(material.occlusionStrength, 0.0f, 1.0f);
        surfaceGroups.push_back(group);
      }
    }
    if (fastSculpt) {
      std::vector<int> counts(static_cast<size_t>(vertCount), 0);
      for (const auto& entry : sculptEmitted) {
        if (entry.first >= 0 && entry.first < vertCount) counts[static_cast<size_t>(entry.first)]++;
      }
      bool allMapped = static_cast<int>(sculptEmitted.size()) > 0;
      for (int v = 0; v < vertCount; ++v) {
        if (counts[static_cast<size_t>(v)] == 0) {
          allMapped = false;
          break;
        }
      }
      if (allMapped) {
        sculptSlotStart.assign(static_cast<size_t>(vertCount) + 1, 0);
        for (int v = 0; v < vertCount; ++v) {
          sculptSlotStart[static_cast<size_t>(v) + 1] = sculptSlotStart[static_cast<size_t>(v)] + counts[static_cast<size_t>(v)];
        }
        sculptSlotIndices.resize(sculptEmitted.size());
        std::vector<int> cursor(sculptSlotStart.begin(), sculptSlotStart.end() - 1);
        for (const auto& entry : sculptEmitted) {
          const size_t v = static_cast<size_t>(entry.first);
          sculptSlotIndices[static_cast<size_t>(cursor[v]++)] = entry.second;
        }
        sculptSlotOfVertex.assign(static_cast<size_t>(vertCount), -1);
        for (int v = 0; v < vertCount; ++v) {
          sculptSlotOfVertex[static_cast<size_t>(v)] = sculptSlotIndices[static_cast<size_t>(sculptSlotStart[static_cast<size_t>(v)])];
        }
        sculptSurfaceActive = true;
        sculptSurfaceWorld = Mat4Identity();
        if (eval.mask.size() == eval.positions.size()) sculptPrevMask = eval.mask;
        else sculptPrevMask.assign(eval.positions.size(), 0.0f);
      } else {
        sculptSlotOfVertex.clear();
        sculptSlotStart.clear();
        sculptSlotIndices.clear();
      }
    }
  }
}

void Document::BuildLines() {
  lineVertices.clear();
  boneVertices.clear();
  if (sculptMode) return;
  const Object* obj = ActiveObject();
  if (!obj || !ObjectIsVisible(state.active)) return;
  SyncSelectionCounts();
  const float accent[4] = {1.0f, 0.45f, 0.12f, 1.0f};
  auto pushWorld = [&](const Vec3& wp, const float color[4]) {
    lineVertices.push_back(wp.x);
    lineVertices.push_back(wp.y);
    lineVertices.push_back(wp.z);
    lineVertices.push_back(color[0]);
    lineVertices.push_back(color[1]);
    lineVertices.push_back(color[2]);
    lineVertices.push_back(color[3]);
  };
  const auto pushLine = [&](const Vec3& from, const Vec3& to, const float color[4]) {
    pushWorld(WorldPoint(*obj, from), color);
    pushWorld(WorldPoint(*obj, to), color);
  };
  auto budgetAllows = [&](size_t extraFloats) -> bool {
    if (memoryBudget == 0) return true;
    const size_t current = EstimateStateBytes() + surfaceVertices.capacity() * sizeof(float) +
                           surfaceIndices.capacity() * sizeof(uint32_t) + lineVertices.capacity() * sizeof(float) +
                           pointVertices.capacity() * sizeof(float) + overlayVertices.capacity() * sizeof(float) +
                           boneVertices.capacity() * sizeof(float);
    const size_t extra = extraFloats * sizeof(float);
    return extra <= memoryBudget && current <= memoryBudget - extra;
  };
  if (obj->isCurve) {
    const Mesh evaluated = EvaluateCurve(obj->curve, obj->curve.viewportResolution);
    if (evaluated.positions.size() < 2) return;
    const float curveColor[4] = {1.0f, 0.45f, 0.12f, 1.0f};
    const size_t segmentCount = evaluated.positions.size() - 1;
    if (!budgetAllows(segmentCount * 14)) return;
    for (size_t i = 0; i < segmentCount; ++i) {
      pushWorld(WorldPoint(*obj, evaluated.positions[i]), curveColor);
      pushWorld(WorldPoint(*obj, evaluated.positions[i + 1]), curveColor);
    }
    if (obj->curve.closed) {
      pushWorld(WorldPoint(*obj, evaluated.positions.back()), curveColor);
      pushWorld(WorldPoint(*obj, evaluated.positions.front()), curveColor);
    }
    return;
  }
  if (obj->isArmature) {
    // Blender-like armature contrast: neutral bones, warm selected bone.
    const float boneColor[4] = {0.82f, 0.84f, 0.88f, 1.0f};
    const float selectedColor[4] = {1.0f, 0.45f, 0.12f, 1.0f};
    const Vec3 boneLightDirection = Normalize(Vec3{0.35f, 0.65f, 0.68f});
    const auto pushBone = [&](const Vec3& p, const float color[4]) {
      const Vec3 wp = WorldPoint(*obj, p);
      boneVertices.insert(boneVertices.end(), {wp.x, wp.y, wp.z, color[0], color[1], color[2], color[3]});
    };
    const auto pushBoneTriangle = [&](const Vec3& a, const Vec3& b, const Vec3& c, const float color[4]) {
      const Vec3 normal = Normalize(Cross(b - a, c - a));
      const float shade = 0.62f + 0.38f * std::fabs(Dot(normal, boneLightDirection));
      const float shaded[4] = {color[0] * shade, color[1] * shade, color[2] * shade, color[3]};
      pushBone(a, shaded); pushBone(b, shaded); pushBone(c, shaded);
    };
    for (size_t boneIndex = 0; boneIndex < obj->armature.bones.size(); ++boneIndex) {
      const Bone& bone = obj->armature.bones[boneIndex];
      const Vec3 axis = bone.tail - bone.head;
      const float length = Length(axis);
      if (length < 1.0e-5f) continue;
      const Vec3 direction = axis / length;
      Vec3 side = Cross(direction, {0.0f, 1.0f, 0.0f});
      if (LengthSq(side) < 1.0e-6f) side = Cross(direction, {1.0f, 0.0f, 0.0f});
      side = Normalize(side) * (length * 0.09f);
      const Vec3 other = Normalize(Cross(direction, side));
      const Vec3 waist = bone.head + axis * 0.28f;
      const Vec3 ring[4] = {waist + side, waist + other * (length * 0.09f),
                            waist - side, waist - other * (length * 0.09f)};
      const float* color = static_cast<int>(boneIndex) == state.selectedBone ? selectedColor : boneColor;
      if (!budgetAllows(336)) return;
      // Octahedral bone: four-sided shoulder ring, pointed head and tail.
      // This is a closed 3D shape rather than a flat wireframe wedge.
      for (int i = 0; i < 4; ++i) {
        const int next = (i + 1) % 4;
        pushBoneTriangle(bone.head, ring[i], ring[next], color);
        pushBoneTriangle(ring[i], bone.tail, ring[next], color);
        pushLine(bone.head, ring[i], color);
        pushLine(ring[i], ring[next], color);
        pushLine(ring[i], bone.tail, color);
      }
    }
    return;
  }
  const int meshFaces = obj->mesh.FaceCount();
  const int meshVerts = obj->mesh.VertexCount();
  // Viewport wire LOD: above this face count the viewport skips the full wire
  // topology and draws only the selection silhouette/outline. The mesh itself
  // has no cap and stays fully editable.
  constexpr int kDenseWireFaces = 200000;
  if (state.mode == SelectionMode::Object) {
    const Mesh* evalPtr = EvaluatedMesh(state.active);
    if (!evalPtr) return;
    const Mesh& eval = *evalPtr;
    if (eval.faces.empty()) return;
    if (eval.faces.size() > static_cast<size_t>(kDenseWireFaces)) {
      // Bounding box outline of the active object, cheap even for millions of faces.
      const Mat4 world = ObjectWorldMatrix(*obj, state.objects);
      const Aabb box = MeshBounds(eval);
      if (!box.valid) return;
      Vec3 corners[8];
      for (int c = 0; c < 8; ++c) {
        const Vec3 lp{(c & 1) ? box.max.x : box.min.x, (c & 2) ? box.max.y : box.min.y,
                      (c & 4) ? box.max.z : box.min.z};
        const Vec4 wp = Mat4MulVec4(world, {lp.x, lp.y, lp.z, 1.0f});
        corners[c] = {wp.x, wp.y, wp.z};
      }
      static const int edges[12][2] = {{0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3},
                                       {4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
      for (const auto& e : edges) {
        pushWorld(corners[e[0]], accent);
        pushWorld(corners[e[1]], accent);
      }
      return;
    }
    const Topology topo = BuildTopology(eval);
    const bool full = budgetAllows(topo.edges.size() * 14);
    const Vec3 eye = camera.Eye();
    for (int e = 0; e < static_cast<int>(topo.edges.size()); ++e) {
      const Edge& edge = topo.edges[e];
      const int faceCount = static_cast<int>(topo.edgeFaces[e].size());
      bool silhouette = full && faceCount == 1;
      if (full && faceCount == 2) {
        const int f0 = topo.edgeFaces[e][0];
        const int f1 = topo.edgeFaces[e][1];
        const Vec3 p0 = WorldPoint(*obj, eval.positions[edge.a]);
        const Vec3 p1 = WorldPoint(*obj, eval.positions[edge.b]);
        const Vec3 mid = (p0 + p1) * 0.5f;
        const Vec3 toEye = Normalize(eye - mid);
        const Vec3 n0 = WorldNormal(*obj, FaceNormal(eval, f0));
        const Vec3 n1 = WorldNormal(*obj, FaceNormal(eval, f1));
        const bool front0 = Dot(n0, toEye) > 0.0f;
        const bool front1 = Dot(n1, toEye) > 0.0f;
        silhouette = front0 != front1;
      }
      if (!silhouette) continue;
      pushWorld(WorldPoint(*obj, eval.positions[edge.a]), accent);
      pushWorld(WorldPoint(*obj, eval.positions[edge.b]), accent);
    }
    return;
  }
  // Full wire when the memory budget allows; otherwise only selected elements
  // are drawn, keeping interaction responsive without an arbitrary face cutoff.
  // Dense meshes skip the full wire topology in the viewport as well.
  const bool denseWire = meshFaces > kDenseWireFaces;
  Topology topo;
  if (!denseWire) topo = BuildTopology(obj->mesh);
  const size_t wireFloats = topo.edges.size() * 14;
  if (denseWire || !budgetAllows(wireFloats)) {
    const float soft[4] = {1.0f, 0.45f, 0.12f, 0.85f};
    if (state.mode == SelectionMode::Edge) {
      for (uint64_t key : state.sel.edges) {
        const int a = static_cast<int>(key >> 32);
        const int b = static_cast<int>(key & 0xFFFFFFFFu);
        if (a < 0 || b < 0 || a >= meshVerts || b >= meshVerts) continue;
        pushWorld(WorldPoint(*obj, obj->mesh.positions[a]), accent);
        pushWorld(WorldPoint(*obj, obj->mesh.positions[b]), accent);
      }
    } else if (state.mode == SelectionMode::Face) {
      const int limit = std::min(meshFaces, static_cast<int>(state.sel.faces.size()));
      for (int f = 0; f < limit; ++f) {
        if (!state.sel.faces[f]) continue;
        const Face& face = obj->mesh.faces[f];
        const int n = static_cast<int>(face.v.size());
        for (int i = 0; i < n; ++i) {
          const int a = face.v[i];
          const int b = face.v[(i + 1) % n];
          if (a < 0 || b < 0 || a >= meshVerts || b >= meshVerts) continue;
          pushWorld(WorldPoint(*obj, obj->mesh.positions[a]), soft);
          pushWorld(WorldPoint(*obj, obj->mesh.positions[b]), soft);
        }
      }
    }
    return;
  }
  lineVertices.reserve(wireFloats);
  const float wire[4] = {0.035f, 0.035f, 0.035f, 0.72f};
  const float seamColor[4] = {0.95f, 0.22f, 0.22f, 0.95f};
  for (int e = 0; e < static_cast<int>(topo.edges.size()); ++e) {
    const Edge& edge = topo.edges[e];
    bool selected = false;
    if (state.mode == SelectionMode::Edge) {
      selected = state.sel.edges.count(EdgeKey(edge.a, edge.b)) > 0;
    } else if (state.mode == SelectionMode::Face) {
      for (int f : topo.edgeFaces[e]) {
        if (f < static_cast<int>(state.sel.faces.size()) && state.sel.faces[f]) {
          selected = true;
          break;
        }
      }
    }
    const EdgeAttribute* attr = FindEdgeAttribute(obj->mesh, EdgeKey(edge.a, edge.b));
    const bool seam = attr && (attr->flags & kEdgeSeam) != 0;
    const float* color = selected ? accent : (seam ? seamColor : wire);
    pushWorld(WorldPoint(*obj, obj->mesh.positions[edge.a]), color);
    pushWorld(WorldPoint(*obj, obj->mesh.positions[edge.b]), color);
  }
}

void Document::BuildPoints() {
  pointVertices.clear();
  if (sculptMode) return;
  const Object* obj = ActiveObject();
  if (!obj || !ObjectIsVisible(state.active) || state.mode != SelectionMode::Vertex) return;
  SyncSelectionCounts();
  auto pushPoint = [&](int v, bool selected) {
    const Vec3 wp = WorldPoint(*obj, obj->mesh.positions[v]);
    pointVertices.push_back(wp.x);
    pointVertices.push_back(wp.y);
    pointVertices.push_back(wp.z);
    if (selected) {
      pointVertices.push_back(1.0f);
      pointVertices.push_back(0.45f);
      pointVertices.push_back(0.12f);
      pointVertices.push_back(1.0f);
      pointVertices.push_back(8.0f);
    } else {
      pointVertices.push_back(0.04f);
      pointVertices.push_back(0.04f);
      pointVertices.push_back(0.04f);
      pointVertices.push_back(0.95f);
      pointVertices.push_back(5.0f);
    }
  };
  const int count = obj->mesh.VertexCount();
  bool full = count <= 200000;
  if (memoryBudget > 0) {
    const size_t current = EstimateStateBytes() + surfaceVertices.capacity() * sizeof(float) +
                           surfaceIndices.capacity() * sizeof(uint32_t) + lineVertices.capacity() * sizeof(float) +
                           pointVertices.capacity() * sizeof(float) + overlayVertices.capacity() * sizeof(float) +
                           boneVertices.capacity() * sizeof(float);
    const size_t extra = static_cast<size_t>(count) * 8 * sizeof(float);
    full = extra <= memoryBudget && current <= memoryBudget - extra;
  }
  if (!full) {
    const int limit = std::min(count, static_cast<int>(state.sel.verts.size()));
    for (int v = 0; v < limit; ++v) {
      if (state.sel.verts[v]) pushPoint(v, true);
    }
    return;
  }
  pointVertices.reserve(static_cast<size_t>(count) * 8);
  for (int v = 0; v < count; ++v) pushPoint(v, state.sel.verts[v] != 0);
}

void Document::BuildOverlay() {
  overlayVertices.clear();
  auto push = [&](const Vec3& p, float r, float g, float b, float a) {
    overlayVertices.push_back(p.x);
    overlayVertices.push_back(p.y);
    overlayVertices.push_back(p.z);
    overlayVertices.push_back(r);
    overlayVertices.push_back(g);
    overlayVertices.push_back(b);
    overlayVertices.push_back(a);
  };
  auto line = [&](const Vec3& a, const Vec3& b, float r, float g, float bl, float al) {
    push(a, r, g, bl, al);
    push(b, r, g, bl, al);
  };
  const float size = std::max(0.06f, camera.distance * 0.028f);
  const Vec3 axes[3] = {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};
  for (int i = 0; i < static_cast<int>(state.lights.size()); ++i) {
    const Light& light = state.lights[i];
    if (!light.visible) continue;
    const bool selected = i == state.activeLight;
    const float alpha = selected ? 0.98f : 0.72f;
    const float r = light.color.x;
    const float g = light.color.y;
    const float b = light.color.z;
    const Vec3& p = light.position;
    for (int a = 0; a < 3; ++a) {
      const Vec3 d = axes[a] * (selected ? size * 1.25f : size);
      line(p - d, p + d, r, g, b, alpha);
    }
    if (light.type == LightType::Point) {
      for (int a = 0; a < 3; ++a) {
        const Vec3 d1 = Normalize(axes[(a + 1) % 3] + axes[(a + 2) % 3]) * size;
        const Vec3 d2 = Normalize(axes[(a + 1) % 3] - axes[(a + 2) % 3]) * size;
        line(p - d1, p + d1, r, g, b, alpha);
        line(p - d2, p + d2, r, g, b, alpha);
      }
    } else {
      const Vec3 tip = p + light.direction * (size * 3.0f);
      line(p, tip, r, g, b, alpha);
      const Vec3 refAxis = std::fabs(light.direction.y) < 0.9f ? axes[1] : axes[0];
      Vec3 sideDir = Cross(light.direction, refAxis);
      if (LengthSq(sideDir) < 1.0e-8f) sideDir = Cross(light.direction, axes[2]);
      sideDir = Normalize(sideDir);
      const Vec3 side2Dir = Normalize(Cross(light.direction, sideDir));
      const Vec3 side = sideDir * (size * 0.7f);
      const Vec3 side2 = side2Dir * (size * 0.7f);
      const Vec3 back = tip - light.direction * (size * 1.2f);
      line(tip, back + side, r, g, b, alpha);
      line(tip, back - side, r, g, b, alpha);
      line(tip, back + side2, r, g, b, alpha);
      line(tip, back - side2, r, g, b, alpha);
      if (light.type == LightType::Spot) {
        const float coneLen = std::min(light.range, camera.distance * 0.6f);
        const float radius = std::tan(light.spotAngle * kPi / 180.0f) * coneLen;
        const Vec3 baseCenter = p + light.direction * coneLen;
        const Vec3 u = Normalize(Cross(light.direction, std::fabs(light.direction.y) < 0.9f ? axes[1] : axes[0]));
        const Vec3 w = Cross(light.direction, u);
        const int seg = 20;
        Vec3 prev = baseCenter + u * radius;
        for (int k = 1; k <= seg; ++k) {
          const float ang = 2.0f * kPi * static_cast<float>(k) / static_cast<float>(seg);
          const Vec3 cur = baseCenter + (u * std::cos(ang) + w * std::sin(ang)) * radius;
          line(prev, cur, r, g, b, alpha * 0.55f);
          prev = cur;
        }
      }
    }
  }
  // Scene camera marker.
  const Camera& sc = state.sceneCamera;
  const Vec3 eye = sc.Eye();
  const Vec3 fwd = sc.Forward();
  const Vec3 right = sc.Right();
  const Vec3 up = sc.Up();
  const float camSize = std::max(0.12f, camera.distance * 0.07f);
  const Vec3 topLeft = eye + fwd * camSize - right * camSize + up * camSize * 0.62f;
  const Vec3 topRight = eye + fwd * camSize + right * camSize + up * camSize * 0.62f;
  const Vec3 bottomLeft = eye + fwd * camSize - right * camSize - up * camSize * 0.62f;
  const Vec3 bottomRight = eye + fwd * camSize + right * camSize - up * camSize * 0.62f;
  const float cr = 0.85f;
  const float cg = 0.88f;
  const float cb = 0.92f;
  const float ca = 0.80f;
  line(eye, topLeft, cr, cg, cb, ca);
  line(eye, topRight, cr, cg, cb, ca);
  line(eye, bottomLeft, cr, cg, cb, ca);
  line(eye, bottomRight, cr, cg, cb, ca);
  line(topLeft, topRight, cr, cg, cb, ca);
  line(topRight, bottomRight, cr, cg, cb, ca);
  line(bottomRight, bottomLeft, cr, cg, cb, ca);
  line(bottomLeft, topLeft, cr, cg, cb, ca);
  // 3D cursor marker: camera-facing ring with four crosshair ticks.
  {
    const Vec3 c = cursor3D;
    const Vec3 u = camera.Right();
    const Vec3 v = camera.Up();
    const float base = std::max(0.03f, camera.distance * 0.018f);
    const float rr = pivotMode == 1 ? base * 1.15f : base;
    const int segments = 32;
    Vec3 prev = c + u * rr;
    for (int k = 1; k <= segments; ++k) {
      const float ang = 2.0f * kPi * static_cast<float>(k) / static_cast<float>(segments);
      const Vec3 cur = c + (u * std::cos(ang) + v * std::sin(ang)) * rr;
      line(prev, cur, 0.95f, 0.32f, 0.22f, 0.95f);
      prev = cur;
    }
    const float tick = rr * 0.55f;
    line(c - u * rr, c - u * tick, 0.96f, 0.96f, 0.96f, 0.9f);
    line(c + u * tick, c + u * rr, 0.96f, 0.96f, 0.96f, 0.9f);
    line(c - v * rr, c - v * tick, 0.96f, 0.96f, 0.96f, 0.9f);
    line(c + v * tick, c + v * rr, 0.96f, 0.96f, 0.96f, 0.9f);
  }
  if (sculptMode && sculptCursorVisible && sculptCursorRadius > 1.0e-5f) {
    const Vec3 toEye = Normalize(camera.Eye() - sculptCursorWorld);
    const Vec3 center = sculptCursorWorld + toEye * (camera.distance * 0.0015f);
    const Vec3 u = camera.Right();
    const Vec3 v = camera.Up();
    const int segments = 44;
    const float radii[2] = {sculptCursorRadius, sculptCursorRadius * 0.035f};
    const float alphas[2] = {0.95f, 0.55f};
    for (int ring = 0; ring < 2; ++ring) {
      const float rr = std::max(radii[ring], camera.distance * 0.0008f);
      Vec3 prev = center + u * rr;
      for (int k = 1; k <= segments; ++k) {
        const float ang = 2.0f * kPi * static_cast<float>(k) / static_cast<float>(segments);
        const Vec3 cur = center + (u * std::cos(ang) + v * std::sin(ang)) * rr;
        line(prev, cur, 1.0f, 0.56f, 0.16f, alphas[ring]);
        prev = cur;
      }
    }
  }
}

std::string Document::SceneJson() const {
  std::ostringstream out;
  out << "{";
  out << "\"name\":\"" << JsonEscape(name) << "\",";
  out << "\"revision\":" << revision << ",";
  out << "\"active\":" << state.active << ",";
  out << "\"mode\":" << static_cast<int>(state.mode) << ",";
  out << "\"selectedBone\":" << state.selectedBone << ",";
  out << "\"sculpt\":" << (sculptMode ? "true" : "false") << ",";
  out << "\"paintMode\":" << (paintMode ? "true" : "false") << ",";
  out << "\"paintDomain\":" << paintDomain << ",";
  out << "\"sculptFast\":" << (sculptSurfaceActive ? "true" : "false") << ",";
  out << "\"sculptSymmetry\":" << sculptSymmetryMask << ",";
  out << "\"sculptDyntopo\":" << (sculptDynamicTopology ? "true" : "false") << ",";
  out << "\"multiresLevel\":" << MultiresLevel() << ",";
  out << "\"multiresLevels\":" << MultiresLevelCount() << ",";
  out << "\"canUndo\":" << (CanUndo() ? "true" : "false") << ",";
  out << "\"canRedo\":" << (CanRedo() ? "true" : "false") << ",";
  out << "\"undoLabel\":\"" << JsonEscape(UndoLabel()) << "\",";
  out << "\"redoLabel\":\"" << JsonEscape(RedoLabel()) << "\",";
  out << "\"undoStack\":[";
  {
    const int total = static_cast<int>(undoStack.size());
    const int from = std::max(0, total - 30);
    for (int i = total - 1; i >= from; --i) {
      if (i < total - 1) out << ",";
      out << "\"" << JsonEscape(undoStack[i].label) << "\"";
    }
  }
  out << "],";
  out << "\"redoStack\":[";
  {
    const int total = static_cast<int>(redoStack.size());
    const int from = std::max(0, total - 30);
    for (int i = total - 1; i >= from; --i) {
      if (i < total - 1) out << ",";
      out << "\"" << JsonEscape(redoStack[i].label) << "\"";
    }
  }
  out << "],";
  out << "\"cursor3D\":[" << FormatFloat(cursor3D.x) << "," << FormatFloat(cursor3D.y) << ","
      << FormatFloat(cursor3D.z) << "],";
  out << "\"pivotMode\":" << pivotMode << ",";
  out << "\"snapTargets\":" << snapTargets << ",";
  out << "\"snapIncrement\":" << FormatFloat(snapIncrement) << ",";
  out << "\"snapRotation\":" << FormatFloat(snapRotationDeg) << ",";
  out << "\"axisLock\":" << axisLock << ",";
  out << "\"mirrorAxis\":" << mirrorAxis << ",";
  out << "\"knifeActive\":" << (knifeActive ? "true" : "false") << ",";
  out << "\"knifePoints\":[";
  for (size_t i = 0; i < knifeScreen.size(); ++i) {
    if (i > 0) out << ",";
    out << "[" << FormatFloat(knifeScreen[i].x) << "," << FormatFloat(knifeScreen[i].y) << "]";
  }
  out << "],";
  out << "\"hasLastOp\":" << (LastOperationValid() ? "true" : "false") << ",";
  out << "\"lastOpLabel\":\"" << JsonEscape(lastOp.label) << "\",";
  out << "\"lastOpKind\":\"" << JsonEscape(lastOp.kind) << "\",";
  out << "\"lastOpParamCount\":" << lastOp.paramCount << ",";
  out << "\"lastOpParams\":[";
  for (int i = 0; i < lastOp.paramCount && i < 12; ++i) {
    if (i > 0) out << ",";
    out << FormatFloat(lastOp.params[static_cast<size_t>(i)]);
  }
  out << "],";
  out << "\"selected\":" << SelectionElementCount() << ",";
  out << "\"dims\":[";
  {
    const Object* dimObj = ActiveObject();
    const size_t vertsNow = dimObj ? dimObj->mesh.positions.size() : 0;
    const size_t facesNow = dimObj ? dimObj->mesh.faces.size() : 0;
    if (!dimsCached || dimsRevision != revision || dimsActive != state.active || dimsVerts != vertsNow ||
        dimsFaces != facesNow) {
      dimsCache = Vec3{0.0f, 0.0f, 0.0f};
      if (dimObj) {
        const Aabb box = MeshBounds(dimObj->mesh);
        if (box.valid) {
          dimsCache = {(box.max.x - box.min.x) * std::fabs(dimObj->scale.x),
                       (box.max.y - box.min.y) * std::fabs(dimObj->scale.y),
                       (box.max.z - box.min.z) * std::fabs(dimObj->scale.z)};
        }
      }
      dimsCached = true;
      dimsRevision = revision;
      dimsActive = state.active;
      dimsVerts = vertsNow;
      dimsFaces = facesNow;
    }
    out << FormatFloat(dimsCache.x) << "," << FormatFloat(dimsCache.y) << "," << FormatFloat(dimsCache.z);
  }
  out << "],";
  out << "\"objects\":[";
  for (int i = 0; i < static_cast<int>(state.objects.size()); ++i) {
    const Object& o = state.objects[i];
    if (i > 0) out << ",";
    const int r = ClampInt(static_cast<int>(o.material.color.x * 255.0f + 0.5f), 0, 255);
    const int g = ClampInt(static_cast<int>(o.material.color.y * 255.0f + 0.5f), 0, 255);
    const int b = ClampInt(static_cast<int>(o.material.color.z * 255.0f + 0.5f), 0, 255);
    char hex[16];
    std::snprintf(hex, sizeof(hex), "#%02X%02X%02X", r, g, b);
    out << "{";
    out << "\"name\":\"" << JsonEscape(o.name) << "\",";
    out << "\"color\":\"" << hex << "\",";
    out << "\"visible\":" << (o.visible ? "true" : "false") << ",";
    out << "\"roughness\":" << FormatFloat(o.material.roughness) << ",";
    out << "\"metalness\":" << FormatFloat(o.material.metalness) << ",";
    out << "\"verts\":" << o.mesh.VertexCount() << ",";
    out << "\"faces\":" << o.mesh.FaceCount() << ",";
    out << "\"pos\":[" << FormatFloat(o.position.x) << "," << FormatFloat(o.position.y) << ","
        << FormatFloat(o.position.z) << "],";
    out << "\"shading\":" << o.shading << ",";
    const Vec3 euler = QuatToEulerDeg(o.rotation);
    out << "\"rot\":[" << FormatFloat(euler.x) << "," << FormatFloat(euler.y) << ","
        << FormatFloat(euler.z) << "],";
    out << "\"scale\":[" << FormatFloat(o.scale.x) << "," << FormatFloat(o.scale.y) << ","
        << FormatFloat(o.scale.z) << "],";
    out << "\"parent\":" << o.parent << ",";
    out << "\"collection\":" << o.collection << ",";
    out << "\"matCount\":" << o.MaterialCount() << ",";
    out << "\"matSlot\":" << o.activeMaterialSlot << ",";
    out << "\"groups\":" << o.mesh.vertexGroups.size() << ",";
    out << "\"groupNames\":[";
    for (size_t gi = 0; gi < o.mesh.vertexGroups.size(); ++gi) {
      if (gi > 0) out << ",";
      out << "\"" << JsonEscape(o.mesh.vertexGroups[gi].name) << "\"";
    }
    out << "],";
    out << "\"hasUV\":" << (o.mesh.cornerUV.size() == o.mesh.CornerCount() ? "true" : "false") << ",";
    out << "\"uvActive\":" << o.mesh.activeUVLayer << ",";
    out << "\"uvLayers\":[";
    for (size_t ui = 0; ui < o.mesh.uvLayers.size(); ++ui) {
      if (ui > 0) out << ",";
      out << "{\"name\":\"" << JsonEscape(o.mesh.uvLayers[ui].name) << "\"}";
    }
    out << "],";
    out << "\"uvSeams\":" << CountSeamEdges(o.mesh) << ",";
    out << "\"uvIslands\":"
        << (o.mesh.cornerUV.size() == o.mesh.CornerCount() && !o.mesh.faces.empty()
                ? ComputeUVIslands(o.mesh).count
                : 0)
        << ",";
    out << "\"isCurve\":" << (o.isCurve ? "true" : "false") << ",";
    out << "\"text\":\"" << JsonEscape(o.textValue) << "\",";
    out << "\"textSize\":" << FormatFloat(o.textSize) << ",";
    out << "\"isText\":" << (o.isText ? "true" : "false") << ",";
    out << "\"isArmature\":" << (o.isArmature ? "true" : "false") << ",";
    out << "\"armatureBinding\":" << o.armatureBinding << ",";
    out << "\"poseMode\":" << (o.armature.poseMode ? "true" : "false") << ",";
    out << "\"currentFrame\":" << o.armature.currentFrame << ",";
    out << "\"frameStart\":" << o.armature.frameStart << ",";
    out << "\"frameEnd\":" << o.armature.frameEnd << ",";
    out << "\"fps\":" << FormatFloat(o.armature.fps) << ",";
    out << "\"activeAction\":" << o.armature.activeAction << ",";
    out << "\"actionCount\":" << o.armature.actions.size() << ",";
    out << "\"bones\":[";
    for (size_t bi = 0; bi < o.armature.bones.size(); ++bi) {
      if (bi > 0) out << ",";
      const Bone& bone = o.armature.bones[bi];
      out << "{\"name\":\"" << JsonEscape(bone.name) << "\",\"parent\":" << bone.parent
          << ",\"head\":[" << FormatFloat(bone.head.x) << "," << FormatFloat(bone.head.y) << "," << FormatFloat(bone.head.z)
          << "],\"tail\":[" << FormatFloat(bone.tail.x) << "," << FormatFloat(bone.tail.y) << "," << FormatFloat(bone.tail.z)
          << "],\"rotation\":[" << FormatFloat(bone.rotation.x) << "," << FormatFloat(bone.rotation.y) << "," << FormatFloat(bone.rotation.z)
          << "],\"scale\":[" << FormatFloat(bone.scale.x) << "," << FormatFloat(bone.scale.y) << "," << FormatFloat(bone.scale.z)
          << "],\"connected\":" << (bone.connected ? "true" : "false") << "}";
    }
    out << "],";
    out << "\"animation\":[";
    for (size_t bi = 0; bi < o.armature.animation.size(); ++bi) {
      if (bi > 0) out << ",";
      out << "[";
      const auto& keys = o.armature.animation[bi];
      for (size_t ki = 0; ki < keys.size(); ++ki) {
        if (ki > 0) out << ",";
        const BoneKeyframe& key = keys[ki];
        out << "{\"frame\":" << key.frame << ",\"rotation\":["
            << FormatFloat(key.rotation.x) << "," << FormatFloat(key.rotation.y) << "," << FormatFloat(key.rotation.z)
            << "],\"position\":[" << FormatFloat(key.position.x) << "," << FormatFloat(key.position.y) << "," << FormatFloat(key.position.z)
            << "],\"scale\":[" << FormatFloat(key.scale.x) << "," << FormatFloat(key.scale.y) << "," << FormatFloat(key.scale.z) << "]}";
      }
      out << "]";
    }
    out << "],\"actions\":[";
    for (size_t ai = 0; ai < o.armature.actions.size(); ++ai) {
      if (ai > 0) out << ",";
      const AnimationAction& action = o.armature.actions[ai];
      out << "{\"name\":\"" << JsonEscape(action.name) << "\",\"frameStart\":" << action.frameStart
          << ",\"frameEnd\":" << action.frameEnd << ",\"fps\":" << FormatFloat(action.fps) << ",\"tracks\":[";
      for (size_t ti = 0; ti < action.tracks.size(); ++ti) {
        if (ti > 0) out << ",";
        const AnimationTrack& track = action.tracks[ti];
        const char* path = track.path == AnimationPath::Translation ? "translation" :
                           track.path == AnimationPath::Rotation ? "rotation" :
                           track.path == AnimationPath::Scale ? "scale" : "weights";
        out << "{\"node\":" << track.nodeIndex << ",\"path\":\"" << path << "\",\"keys\":" << track.keys.size() << "}";
      }
      out << "]}";
    }
    out << "],\"nodes\":[";
    for (size_t ni = 0; ni < o.armature.nodes.size(); ++ni) {
      if (ni > 0) out << ",";
      const RigNode& node = o.armature.nodes[ni];
      out << "{\"name\":\"" << JsonEscape(node.name) << "\",\"parent\":" << node.parent
          << ",\"joint\":" << node.jointIndex << ",\"object\":" << node.objectIndex << "}";
    }
    out << "],\"morphTargetCount\":" << o.mesh.morphTargets.size() << ",";
    out << "\"materials\":[";
    for (int mi = 0; mi < o.MaterialCount(); ++mi) {
      const Material& mat = o.MaterialSlot(mi);
      if (mi > 0) out << ",";
      const Vec3 displayColor = (!mat.useNodes && !mat.paintLayers.empty()) ? mat.paintBaseColor : mat.color;
      const int mr = ClampInt(static_cast<int>(displayColor.x * 255.0f + 0.5f), 0, 255);
      const int mg = ClampInt(static_cast<int>(displayColor.y * 255.0f + 0.5f), 0, 255);
      const int mb = ClampInt(static_cast<int>(displayColor.z * 255.0f + 0.5f), 0, 255);
      char mhex[16];
      std::snprintf(mhex, sizeof(mhex), "#%02X%02X%02X", mr, mg, mb);
      out << "{\"color\":\"" << mhex << "\",\"roughness\":" << FormatFloat(mat.roughness)
          << ",\"metalness\":" << FormatFloat(mat.metalness)
          << ",\"emissive\":[" << FormatFloat(mat.emissive.x) << "," << FormatFloat(mat.emissive.y) << ","
          << FormatFloat(mat.emissive.z) << "],\"emission\":" << FormatFloat(mat.emissionStrength)
          << ",\"opacity\":" << FormatFloat(mat.opacity)
          << ",\"image\":" << mat.baseColorImage
          << ",\"normalImage\":" << mat.normalImage
          << ",\"mrImage\":" << mat.metallicRoughnessImage
          << ",\"occlusionImage\":" << mat.occlusionImage
          << ",\"normalStrength\":" << FormatFloat(mat.normalStrength)
          << ",\"occlusionStrength\":" << FormatFloat(mat.occlusionStrength)
          << ",\"mapMode\":" << mat.mapMode
          << ",\"scaleU\":" << FormatFloat(mat.scaleU)
          << ",\"scaleV\":" << FormatFloat(mat.scaleV)
          << ",\"offsetU\":" << FormatFloat(mat.offsetU)
          << ",\"offsetV\":" << FormatFloat(mat.offsetV)
          << ",\"rotation\":" << FormatFloat(mat.rotation)
          << ",\"unlit\":" << (mat.unlit ? "true" : "false")
          << ",\"specularColor\":[" << FormatFloat(mat.specularColor.x) << ","
          << FormatFloat(mat.specularColor.y) << "," << FormatFloat(mat.specularColor.z) << "]"
          << ",\"glossiness\":" << FormatFloat(mat.glossiness)
          << ",\"useNodes\":" << (mat.useNodes ? "true" : "false")
          << ",\"nodes\":[";
      for (size_t ni = 0; ni < mat.nodes.size(); ++ni) {
        const MaterialNode& node = mat.nodes[ni];
        if (ni > 0) out << ",";
        out << "{\"id\":" << node.id << ",\"type\":" << static_cast<int>(node.type)
            << ",\"x\":" << FormatFloat(node.x) << ",\"y\":" << FormatFloat(node.y) << ",\"params\":[";
        for (size_t pi = 0; pi < node.params.size(); ++pi) {
          if (pi > 0) out << ",";
          out << FormatFloat(node.params[pi]);
        }
        out << "],\"colorA\":[" << FormatFloat(node.colorA.x) << "," << FormatFloat(node.colorA.y) << ","
            << FormatFloat(node.colorA.z) << "],\"colorB\":[" << FormatFloat(node.colorB.x) << ","
            << FormatFloat(node.colorB.y) << "," << FormatFloat(node.colorB.z) << "]}";
      }
      out << "],\"links\":[";
      for (size_t li = 0; li < mat.links.size(); ++li) {
        const MaterialLink& link = mat.links[li];
        if (li > 0) out << ",";
        out << "{\"fromNode\":" << link.fromNode << ",\"fromSocket\":" << link.fromSocket
            << ",\"toNode\":" << link.toNode << ",\"toSocket\":" << link.toSocket << "}";
      }
      out << "],\"activePaintLayer\":" << mat.activePaintLayer
          << ",\"paintBaseImage\":" << mat.paintBaseImage
          << ",\"paintLayers\":[";
      for (size_t pi = 0; pi < mat.paintLayers.size(); ++pi) {
        const PaintLayer& layer = mat.paintLayers[pi];
        if (pi > 0) out << ",";
        out << "{\"name\":\"" << JsonEscape(layer.name) << "\",\"image\":" << layer.image
            << ",\"mask\":" << layer.maskImage << ",\"opacity\":" << FormatFloat(layer.opacity)
            << ",\"blend\":" << layer.blend << ",\"visible\":" << (layer.visible ? "true" : "false")
            << ",\"maskInvert\":" << (layer.maskInvert ? "true" : "false")
            << ",\"maskStrength\":" << FormatFloat(layer.maskStrength) << "}";
      }
      out << "]}";
    }
    out << "],";
    out << "\"modifiers\":[";
    for (int m = 0; m < static_cast<int>(o.modifiers.size()); ++m) {
      const Modifier& mod = o.modifiers[m];
      if (m > 0) out << ",";
      out << "{\"type\":" << static_cast<int>(mod.type) << ",\"enabled\":" << (mod.enabled ? "true" : "false")
          << ",\"params\":[" << FormatFloat(mod.params[0]) << "," << FormatFloat(mod.params[1]) << ","
          << FormatFloat(mod.params[2]) << "," << FormatFloat(mod.params[3]) << "]}";
    }
    out << "]}";
  }
  out << "],";
  out << "\"modifierPresets\":[";
  for (int p = 0; p < static_cast<int>(modifierPresets.size()); ++p) {
    if (p > 0) out << ",";
    out << "{\"name\":\"" << JsonEscape(modifierPresets[static_cast<size_t>(p)].name) << "\",\"stack\":[";
    for (int m = 0; m < static_cast<int>(modifierPresets[static_cast<size_t>(p)].stack.size()); ++m) {
      if (m > 0) out << ",";
      const Modifier& mod = modifierPresets[static_cast<size_t>(p)].stack[static_cast<size_t>(m)];
      out << "{\"type\":" << static_cast<int>(mod.type) << ",\"enabled\":" << (mod.enabled ? "true" : "false")
          << ",\"params\":[" << FormatFloat(mod.params[0]) << "," << FormatFloat(mod.params[1]) << ","
          << FormatFloat(mod.params[2]) << "," << FormatFloat(mod.params[3]) << "]}";
    }
    out << "]}";
  }
  out << "],";
  out << "\"sceneCamera\":{";
  out << "\"target\":[" << FormatFloat(state.sceneCamera.target.x) << "," << FormatFloat(state.sceneCamera.target.y)
      << "," << FormatFloat(state.sceneCamera.target.z) << "],";
  out << "\"yaw\":" << FormatFloat(state.sceneCamera.yaw) << ",\"pitch\":" << FormatFloat(state.sceneCamera.pitch)
      << ",\"distance\":" << FormatFloat(state.sceneCamera.distance) << ",\"fov\":"
      << FormatFloat(state.sceneCamera.fovDeg) << ",\"ortho\":" << (state.sceneCamera.ortho ? "true" : "false") << "},";
  out << "\"collections\":[";
  for (int ci = 0; ci < static_cast<int>(state.collections.size()); ++ci) {
    if (ci > 0) out << ",";
    out << "{\"name\":\"" << JsonEscape(state.collections[static_cast<size_t>(ci)].name) << "\",\"visible\":"
        << (state.collections[static_cast<size_t>(ci)].visible ? "true" : "false") << "}";
  }
  out << "],\"imageCount\":" << state.images.size() << ",";
  out << "\"images\":[";
  for (size_t ii = 0; ii < state.images.size(); ++ii) {
    const ImageAsset& img = state.images[static_cast<size_t>(ii)];
    if (ii > 0) out << ",";
    int iw = 0;
    int ih = 0;
    if (img.mime == "image/x-caligo-rgba" && img.bytes.size() >= 8) {
      iw = static_cast<int>(img.bytes[0] | (img.bytes[1] << 8) | (img.bytes[2] << 16) | (img.bytes[3] << 24));
      ih = static_cast<int>(img.bytes[4] | (img.bytes[5] << 8) | (img.bytes[6] << 16) | (img.bytes[7] << 24));
    }
    out << "{\"name\":\"" << JsonEscape(img.name) << "\",\"mime\":\"" << JsonEscape(img.mime) << "\",\"w\":" << iw
        << ",\"h\":" << ih << ",\"bytes\":" << img.bytes.size() << "}";
  }
  out << "],";
  out << "\"activeLight\":" << state.activeLight << ",";
  out << "\"lights\":[";
  for (int i = 0; i < static_cast<int>(state.lights.size()); ++i) {
    const Light& l = state.lights[i];
    if (i > 0) out << ",";
    const int lr = ClampInt(static_cast<int>(l.color.x * 255.0f + 0.5f), 0, 255);
    const int lg = ClampInt(static_cast<int>(l.color.y * 255.0f + 0.5f), 0, 255);
    const int lb = ClampInt(static_cast<int>(l.color.z * 255.0f + 0.5f), 0, 255);
    char lhex[16];
    std::snprintf(lhex, sizeof(lhex), "#%02X%02X%02X", lr, lg, lb);
    out << "{";
    out << "\"name\":\"" << JsonEscape(l.name) << "\",";
    out << "\"type\":" << static_cast<int>(l.type) << ",";
    out << "\"pos\":[" << FormatFloat(l.position.x) << "," << FormatFloat(l.position.y) << ","
        << FormatFloat(l.position.z) << "],";
    out << "\"dir\":[" << FormatFloat(l.direction.x) << "," << FormatFloat(l.direction.y) << ","
        << FormatFloat(l.direction.z) << "],";
    out << "\"color\":\"" << lhex << "\",";
    out << "\"intensity\":" << FormatFloat(l.intensity) << ",";
    out << "\"range\":" << FormatFloat(l.range) << ",";
    out << "\"spot\":" << FormatFloat(l.spotAngle) << ",";
    out << "\"areaSizeX\":" << FormatFloat(l.areaSizeX) << ",";
    out << "\"areaSizeY\":" << FormatFloat(l.areaSizeY) << ",";
    out << "\"visible\":" << (l.visible ? "true" : "false") << "}";
  }
  out << "],";
  out << "\"stats\":{";
  const Object* obj = ActiveObject();
  int verts = 0;
  int edges = 0;
  int faces = 0;
  int tris = 0;
  if (obj) {
    verts = obj->mesh.VertexCount();
    faces = obj->mesh.FaceCount();
    // The document revision changes on every mutation, so the stats cache only
    // needs a cheap key built from revision and object/mesh sizes.
    uint64_t sig = revision * 1099511628211ull + static_cast<uint64_t>(state.objects.size()) * 131ull +
                   static_cast<uint64_t>(state.active + 2) * 977ull;
    for (const Object& o : state.objects) {
      sig = sig * 1315423911ull + static_cast<uint64_t>(o.mesh.positions.size()) * 73856093ull +
            static_cast<uint64_t>(o.mesh.faces.size()) * 19349663ull;
    }
    if (!statsCached || statsSig != sig) {
      statsSig = sig;
      statsCached = true;
      statsEdges = CountEdgesFast(obj->mesh);
      statsTris = CountTriangles(obj->mesh);
    }
    edges = statsEdges;
    tris = statsTris;
  }
  const size_t mem = EstimateStateBytes() + surfaceVertices.capacity() * sizeof(float) +
                     surfaceIndices.capacity() * sizeof(uint32_t) + lineVertices.capacity() * sizeof(float) +
                     pointVertices.capacity() * sizeof(float) + overlayVertices.capacity() * sizeof(float) +
                     boneVertices.capacity() * sizeof(float);
  out << "\"verts\":" << verts << ",\"edges\":" << edges << ",\"faces\":" << faces << ",\"tris\":" << tris
      << ",\"mem\":" << static_cast<unsigned long long>(mem);
  out << "}}";
  return out.str();
}

bool Document::SaveProject(const std::string& path) { return WriteProjectFile(*this, path); }

bool Document::LoadProject(const std::string& path) {
  if (!ReadProjectFile(*this, path)) return false;
  ResetPaintState();
  if (sculptStrokeActive) ClearSculptStroke();
  sculptMode = false;
  sculptCursorVisible = false;
  sculptAccel = SculptAccel{};
  sculptAccelReady = false;
  sculptAccelObject = -1;
  sculptAccelVertexCount = -1;
  sculptAccelFaceCount = -1;
  session.active = false;
  knifeActive = false;
  knifeScreen.clear();
  knifeWorld.clear();
  lastOp = LastOperation{};
  axisLock = 0;
  InvalidateStatsCache();
  lastError.clear();
  return true;
}

bool Document::ExportModel(const std::string& path, int format) {
  switch (static_cast<ExportFormat>(format)) {
    case ExportFormat::Obj: return ExportOBJFile(*this, path);
    case ExportFormat::Stl: return ExportSTLFile(*this, path);
    case ExportFormat::Glb: return ExportGLBFile(*this, path);
  }
  return false;
}

bool Document::ImportModel(const std::string& path, int format) {
  lastError.clear();
  DocumentState before = state;
  bool ok = false;
  try {
    if (format == 0) ok = ImportOBJFile(*this, path);
    else if (format == 1) ok = ImportSTLFile(*this, path);
    else if (format == 2) ok = ImportGLBFile(*this, path);
    else if (format == 3) ok = ImportGLTFFile(*this, path);
  } catch (const std::bad_alloc&) {
    ok = false;
    lastError = "Memória insuficiente para importar este modelo";
  } catch (const std::exception&) {
    ok = false;
    if (lastError.empty()) lastError = "Falha inesperada ao ler o arquivo";
  }
  if (ok) {
    PushUndo(before, "Importar modelo");
    FrameAll();
  } else {
    state = std::move(before);
    if (lastError.empty()) lastError = "Não foi possível ler o arquivo. Use OBJ, STL, GLB ou GLTF";
  }
  return ok;
}

}  // namespace caligo
