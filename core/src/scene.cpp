#include "caligo/scene.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <new>
#include <queue>
#include <sstream>
#include <unordered_set>

#include "io_internal.hpp"

namespace caligo {

namespace {

bool RayTriangle(const Vec3& origin, const Vec3& dir, const Vec3& a, const Vec3& b, const Vec3& c, float* outT) {
  const Vec3 e1 = b - a;
  const Vec3 e2 = c - a;
  const Vec3 p = Cross(dir, e2);
  const float det = Dot(e1, p);
  if (std::fabs(det) < 1.0e-9f) return false;
  const float inv = 1.0f / det;
  const Vec3 tv = origin - a;
  const float u = Dot(tv, p) * inv;
  if (u < -1.0e-5f || u > 1.0f + 1.0e-5f) return false;
  const Vec3 q = Cross(tv, e1);
  const float v = Dot(dir, q) * inv;
  if (v < -1.0e-5f || u + v > 1.0f + 1.0e-5f) return false;
  const float t = Dot(e2, q) * inv;
  if (t <= 1.0e-4f) return false;
  *outT = t;
  return true;
}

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
  const float r01 = 2.0f * (xy - wz);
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
  key.intensity = 1.0f;
  lights.push_back(key);

  Light fill;
  fill.name = "Luz de preenchimento";
  fill.type = LightType::Sun;
  fill.position = {-2.2f, 1.6f, -1.8f};
  fill.direction = Normalize({0.70f, -0.30f, 0.45f});
  fill.color = {0.72f, 0.80f, 0.94f};
  fill.intensity = 0.38f;
  lights.push_back(fill);

  Light rim;
  rim.name = "Luz de recorte";
  rim.type = LightType::Sun;
  rim.position = {0.0f, -1.5f, 2.2f};
  rim.direction = Normalize({0.20f, 0.55f, -0.70f});
  rim.color = {0.66f, 0.78f, 1.0f};
  rim.intensity = 0.28f;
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
  undoStack.clear();
  redoStack.clear();
  session = TransformSession{};
  sculptMode = false;
  sculptCursorVisible = false;
  ClearSculptStroke();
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
  return obj && obj->visible;
}

size_t Document::EstimateMemoryBytes(const DocumentState& st) {
  size_t bytes = st.objects.capacity() * sizeof(Object);
  for (const Object& o : st.objects) {
    bytes += o.mesh.positions.capacity() * sizeof(Vec3) + 64;
    bytes += o.mesh.faces.capacity() * sizeof(Face);
    for (const Face& f : o.mesh.faces) bytes += f.v.capacity() * sizeof(int) + 16;
    bytes += o.modifiers.capacity() * sizeof(Modifier);
  }
  bytes += st.sel.verts.capacity() + st.sel.faces.capacity() + st.sel.edges.size() * 32 + 96;
  bytes += st.lights.capacity() * sizeof(Light);
  return bytes;
}

size_t Document::EstimateStateBytes() const { return EstimateMemoryBytes(state); }

void Document::InvalidateStatsCache() const {
  statsCached = false;
  statsSig = 0;
}

void Document::TrimUndoStacks() {
  // Keep the history bounded in both step count and memory so heavy meshes do not
  // accumulate copies until the process runs out of memory.
  constexpr size_t kMaxUndoBytes = 160ull * 1024ull * 1024ull;
  constexpr size_t kMaxStackEntries = 64;
  size_t total = 0;
  for (const UndoEntry& entry : undoStack) total += EstimateMemoryBytes(entry.state);
  while (undoStack.size() > 1 && (undoStack.size() > kMaxStackEntries || total > kMaxUndoBytes)) {
    total -= EstimateMemoryBytes(undoStack.front().state);
    undoStack.erase(undoStack.begin());
  }
  total = 0;
  for (const UndoEntry& entry : redoStack) total += EstimateMemoryBytes(entry.state);
  while (redoStack.size() > 1 && (redoStack.size() > kMaxStackEntries || total > kMaxUndoBytes)) {
    total -= EstimateMemoryBytes(redoStack.front().state);
    redoStack.erase(redoStack.begin());
  }
}

void Document::PushUndo(const DocumentState& before, const std::string& label) {
  undoStack.push_back({before, label});
  redoStack.clear();
  TrimUndoStacks();
  ++revision;
}

bool Document::Undo() {
  if (undoStack.empty()) return false;
  UndoEntry entry = std::move(undoStack.back());
  undoStack.pop_back();
  redoStack.push_back({state, entry.label});
  TrimUndoStacks();
  state = std::move(entry.state);
  session.active = false;
  ++revision;
  return true;
}

bool Document::Redo() {
  if (redoStack.empty()) return false;
  UndoEntry entry = std::move(redoStack.back());
  redoStack.pop_back();
  undoStack.push_back({state, entry.label});
  TrimUndoStacks();
  state = std::move(entry.state);
  session.active = false;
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
  for (const Object& object : state.objects) {
    if (!object.visible) continue;
    const Mesh eval = EvaluateObject(object, &state.objects);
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
    const Mesh eval = EvaluateObject(*obj, &state.objects);
    for (const Vec3& p : eval.positions) {
      const Vec3 wp = WorldPoint(*obj, p);
      if (!any) {
        mn = wp;
        mx = wp;
        any = true;
      } else {
        mn = MinVec(mn, wp);
        mx = MaxVec(mx, wp);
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

Vec3 Document::WorldPoint(const Object& object, const Vec3& local) const {
  return TransformPoint(object.position, object.rotation, object.scale, local);
}

Vec3 Document::WorldNormal(const Object& object, const Vec3& local) const {
  Vec3 safeScale{std::fabs(object.scale.x) > 1.0e-6f ? object.scale.x : 1.0f,
                 std::fabs(object.scale.y) > 1.0e-6f ? object.scale.y : 1.0f,
                 std::fabs(object.scale.z) > 1.0e-6f ? object.scale.z : 1.0f};
  return Normalize(QuatRotate(object.rotation, {local.x / safeScale.x, local.y / safeScale.y, local.z / safeScale.z}));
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
    Topology topo = BuildTopology(mesh);
    std::unordered_set<int> set;
    for (const Edge& edge : topo.edges) {
      if (state.sel.edges.count(EdgeKey(edge.a, edge.b))) {
        set.insert(edge.a);
        set.insert(edge.b);
      }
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
  const Object* obj = ActiveObject();
  const SelectionMode old = state.mode;
  state.mode = mode;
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
  state.active = index;
  state.sel.Resize(state.objects[index].mesh);
}

void Document::DeleteActiveObject() {
  if (!ActiveObject()) return;
  const DocumentState before = state;
  const int removedIndex = state.active;
  state.objects.erase(state.objects.begin() + removedIndex);
  for (Object& object : state.objects) {
    for (Modifier& modifier : object.modifiers) {
      if (modifier.type != ModifierType::Boolean) continue;
      const int targetIndex = static_cast<int>(modifier.params[1] + (modifier.params[1] >= 0.0f ? 0.5f : -0.5f));
      if (targetIndex == removedIndex) modifier.params[1] = -1.0f;
      else if (targetIndex > removedIndex) modifier.params[1] = static_cast<float>(targetIndex - 1);
    }
  }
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
  Object copy = *active;
  copy.name = UniqueName(state.objects, active->name + " c\u00f3pia");
  copy.position.x += 0.7f;
  state.objects.push_back(std::move(copy));
  state.active = static_cast<int>(state.objects.size()) - 1;
  state.sel.Resize(state.objects.back().mesh);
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
  if (!obj) return false;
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
  else if (modifier.type == ModifierType::Cast) modifier.params = {0.0f, 1.0f, 0.0f, 0.0f};
  else if (modifier.type == ModifierType::Displace) modifier.params = {0.1f, 0.0f, 0.0f, 0.0f};
  else if (modifier.type == ModifierType::Weld) modifier.params = {0.01f, 0.0f, 0.0f, 0.0f};
  else if (modifier.type == ModifierType::Smooth) modifier.params = {2.0f, 0.5f, 0.0f, 0.0f};
  else if (modifier.type == ModifierType::Boolean) {
    modifier.params = {0.0f, -1.0f, 0.0f, 0.0f};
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

bool Document::SetModifierParam(int index, int param, float value) {
  Object* obj = ActiveObject();
  if (!obj || index < 0 || index >= static_cast<int>(obj->modifiers.size()) || param < 0 || param > 3) return false;
  const DocumentState before = state;
  Modifier& modifier = obj->modifiers[index];
  if (modifier.type == ModifierType::Mirror) {
    if (param == 0) modifier.params[0] = static_cast<float>(ClampInt(static_cast<int>(value + 0.5f), 1, 7));
    else if (param == 1) modifier.params[1] = value > 0.5f ? 1.0f : 0.0f;
    else return false;
  } else if (modifier.type == ModifierType::Array) {
    if (param == 0) modifier.params[0] = static_cast<float>(ClampInt(static_cast<int>(value + 0.5f), 2, 64));
    else modifier.params[param] = value;
  } else if (modifier.type == ModifierType::Subdivision) {
    if (param == 0) modifier.params[0] = static_cast<float>(ClampInt(static_cast<int>(value + 0.5f), 1, 4));
  } else if (modifier.type == ModifierType::Solidify) {
    if (param == 0) modifier.params[0] = Clamp(value, -1.0f, 1.0f);
  } else if (modifier.type == ModifierType::Triangulate) {
    return false;
  } else if (modifier.type == ModifierType::Bevel) {
    if (param == 0) modifier.params[0] = Clamp(value, 0.001f, 0.5f);
    else if (param == 1) modifier.params[1] = static_cast<float>(ClampInt(static_cast<int>(value + 0.5f), 1, 8));
    else return false;
  } else if (modifier.type == ModifierType::SimpleDeform) {
    if (param == 0) {
      const int mode = ClampInt(static_cast<int>(value + 0.5f), 0, 1);
      if (mode != static_cast<int>(modifier.params[0] + 0.5f)) modifier.params[2] = mode == 0 ? 90.0f : 0.2f;
      modifier.params[0] = static_cast<float>(mode);
    } else if (param == 1) {
      modifier.params[1] = static_cast<float>(ClampInt(static_cast<int>(value + 0.5f), 0, 2));
    } else if (param == 2) {
      const bool twist = static_cast<int>(modifier.params[0] + 0.5f) == 0;
      modifier.params[2] = twist ? Clamp(value, -720.0f, 720.0f) : Clamp(value, -1.0f, 1.0f);
    } else return false;
  } else if (modifier.type == ModifierType::Cast) {
    if (param == 0) modifier.params[0] = static_cast<float>(ClampInt(static_cast<int>(value + 0.5f), 0, 2));
    else if (param == 1) modifier.params[1] = Clamp(value, 0.0f, 1.0f);
    else return false;
  } else if (modifier.type == ModifierType::Displace) {
    if (param == 0) modifier.params[0] = Clamp(value, -1.0f, 1.0f);
    else if (param == 1) modifier.params[1] = static_cast<float>(ClampInt(static_cast<int>(value + 0.5f), 0, 3));
    else return false;
  } else if (modifier.type == ModifierType::Weld) {
    if (param == 0) modifier.params[0] = Clamp(value, 0.0005f, 0.5f);
    else return false;
  } else if (modifier.type == ModifierType::Smooth) {
    if (param == 0) modifier.params[0] = static_cast<float>(ClampInt(static_cast<int>(value + 0.5f), 1, 10));
    else if (param == 1) modifier.params[1] = Clamp(value, 0.05f, 1.0f);
    else return false;
  } else if (modifier.type == ModifierType::Boolean) {
    if (param == 0) modifier.params[0] = static_cast<float>(ClampInt(static_cast<int>(value + 0.5f), 0, 2));
    else if (param == 1) modifier.params[1] = value >= 0.0f ? static_cast<float>(static_cast<int>(value + 0.5f)) : -1.0f;
    else return false;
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

int Document::AddLight(int type) {
  const DocumentState before = state;
  Light light;
  light.type = static_cast<LightType>(ClampInt(type, 0, 2));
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
  const int next = ClampInt(type, 0, 2);
  if (static_cast<int>(state.lights[index].type) == next) return false;
  const DocumentState before = state;
  state.lights[index].type = static_cast<LightType>(next);
  if (next == 0) {
    state.lights[index].intensity = std::min(std::max(state.lights[index].intensity, 0.5f), 12.0f);
  } else if (next == 1) {
    state.lights[index].intensity = std::min(state.lights[index].intensity, 4.0f);
  }
  PushUndo(before, "Tipo de luz");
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
  for (int v = 0; v < obj->mesh.VertexCount(); ++v) {
    float sx = 0.0f;
    float sy = 0.0f;
    float depth = 0.0f;
    if (!ProjectPoint(WorldPoint(*obj, obj->mesh.positions[v]), &sx, &sy, &depth)) continue;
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
  const Topology topo = BuildTopology(obj->mesh);
  float bestDist = thresholdPx;
  float bestDepth = std::numeric_limits<float>::infinity();
  uint64_t bestKey = 0;
  bool found = false;
  for (const Edge& edge : topo.edges) {
    float ax = 0.0f;
    float ay = 0.0f;
    float ad = 0.0f;
    float bx = 0.0f;
    float by = 0.0f;
    float bd = 0.0f;
    const bool va = ProjectPoint(WorldPoint(*obj, obj->mesh.positions[edge.a]), &ax, &ay, &ad);
    const bool vb = ProjectPoint(WorldPoint(*obj, obj->mesh.positions[edge.b]), &bx, &by, &bd);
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
  if (!obj) return false;
  Vec3 origin;
  Vec3 dir;
  if (!MakeRay(x, y, &origin, &dir)) return false;
  float bestT = std::numeric_limits<float>::infinity();
  int best = -1;
  for (int f = 0; f < obj->mesh.FaceCount(); ++f) {
    const auto tris = TriangulateFace(obj->mesh, f);
    for (const auto& tri : tris) {
      const Vec3 a = WorldPoint(*obj, obj->mesh.positions[tri[0]]);
      const Vec3 b = WorldPoint(*obj, obj->mesh.positions[tri[1]]);
      const Vec3 c = WorldPoint(*obj, obj->mesh.positions[tri[2]]);
      float t = 0.0f;
      if (RayTriangle(origin, dir, a, b, c, &t) && t < bestT) {
        bestT = t;
        best = f;
      }
    }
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
    if (!obj.visible) continue;
    const Mesh eval = EvaluateObject(obj, &state.objects);
    for (int f = 0; f < eval.FaceCount(); ++f) {
      const auto tris = TriangulateFace(eval, f);
      for (const auto& tri : tris) {
        const Vec3 a = WorldPoint(obj, eval.positions[tri[0]]);
        const Vec3 b = WorldPoint(obj, eval.positions[tri[1]]);
        const Vec3 c = WorldPoint(obj, eval.positions[tri[2]]);
        float t = 0.0f;
        if (RayTriangle(origin, dir, a, b, c, &t) && t < bestT) {
          bestT = t;
          best = oi;
        }
      }
    }
  }
  return best;
}

bool Document::Pick(float screenX, float screenY, int op, float thresholdPx) {
  if (state.mode == SelectionMode::Object) {
    const int index = PickObjectIndex(screenX, screenY);
    if (index < 0) return false;
    state.active = index;
    state.sel.Resize(state.objects[index].mesh);
    return true;
  }
  Object* obj = ActiveObject();
  if (!obj) return false;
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
      if (state.objects[i].visible && inside(state.objects[i].position)) {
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
  return CommitOp(before, "Extrudar", ok);
}

bool Document::ExtrudeIndividual(float distance) {
  Object* obj = ActiveObject();
  if (!obj || state.mode != SelectionMode::Face) return false;
  SyncSelectionCounts();
  const DocumentState before = state;
  const bool ok = ExtrudeFacesIndividual(obj->mesh, state.sel, distance);
  return CommitOp(before, "Extrudar individual", ok);
}

bool Document::Inset(float amount) {
  Object* obj = ActiveObject();
  if (!obj || state.mode != SelectionMode::Face) return false;
  SyncSelectionCounts();
  const DocumentState before = state;
  const bool ok = InsetFaces(obj->mesh, state.sel, amount);
  return CommitOp(before, "Inserir face", ok);
}

bool Document::InsetRegion(float amount) {
  Object* obj = ActiveObject();
  if (!obj || state.mode != SelectionMode::Face) return false;
  SyncSelectionCounts();
  const DocumentState before = state;
  const bool ok = InsetRegionFaces(obj->mesh, state.sel, amount);
  return CommitOp(before, "Inserir regi\u00e3o", ok);
}

bool Document::Bevel(float width, int segments) {
  Object* obj = ActiveObject();
  if (!obj || state.mode == SelectionMode::Object) return false;
  SyncSelectionCounts();
  const DocumentState before = state;
  const bool selectionOnly = state.mode == SelectionMode::Edge || state.mode == SelectionMode::Face;
  const bool ok = BevelSelectedEdges(obj->mesh, state.sel, width, segments, selectionOnly);
  return CommitOp(before, "Bisel", ok);
}

bool Document::Spin(int axis, float angleDeg, int steps) {
  Object* obj = ActiveObject();
  if (!obj || state.mode != SelectionMode::Face) return false;
  SyncSelectionCounts();
  const DocumentState before = state;
  const bool ok = SpinFaces(obj->mesh, state.sel, axis, angleDeg, steps);
  return CommitOp(before, "Girar perfil", ok);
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
  if (!ActiveObject() || !ActiveObject()->visible) return false;
  std::vector<int> others;
  for (int i = 0; i < static_cast<int>(state.objects.size()); ++i) {
    if (i == state.active) continue;
    if (state.objects[i].visible && !state.objects[i].mesh.Empty()) others.push_back(i);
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
  sculptGrab = false;
  sculptBase = DocumentState{};
  sculptGrabBase.clear();
  sculptGrabBase.shrink_to_fit();
}

void Document::SetSculptMode(bool on) {
  if (sculptMode == on) return;
  if (sculptStrokeActive) EndSculptStroke(true);
  sculptMode = on;
  sculptCursorVisible = false;
}

bool Document::SculptPick(const Object& object, float x, float y, Vec3* localPoint, Vec3* worldPoint,
                          Vec3* localNormal, float* worldPerPixel) const {
  Vec3 origin;
  Vec3 dir;
  if (!MakeRay(x, y, &origin, &dir)) return false;
  const Quat inv{-object.rotation.x, -object.rotation.y, -object.rotation.z, object.rotation.w};
  auto safeScale = [](float v) { return std::fabs(v) > 1.0e-5f ? v : (v < 0.0f ? -1.0e-5f : 1.0e-5f); };
  const Vec3 scale{safeScale(object.scale.x), safeScale(object.scale.y), safeScale(object.scale.z)};
  const Vec3 ro = QuatRotate(inv, origin - object.position);
  const Vec3 rd = QuatRotate(inv, dir);
  const Vec3 lo{ro.x / scale.x, ro.y / scale.y, ro.z / scale.z};
  const Vec3 ld{rd.x / scale.x, rd.y / scale.y, rd.z / scale.z};
  float bestT = std::numeric_limits<float>::infinity();
  int bestFace = -1;
  for (int f = 0; f < object.mesh.FaceCount(); ++f) {
    const auto tris = TriangulateFace(object.mesh, f);
    for (const auto& tri : tris) {
      const Vec3& a = object.mesh.positions[tri[0]];
      const Vec3& b = object.mesh.positions[tri[1]];
      const Vec3& c = object.mesh.positions[tri[2]];
      float t = 0.0f;
      if (RayTriangle(lo, ld, a, b, c, &t) && t < bestT) {
        bestT = t;
        bestFace = f;
      }
    }
  }
  if (bestFace < 0) return false;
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
                              bool subtract, bool symmetryX) {
  Object* obj = ActiveObject();
  if (!obj || !obj->visible) return false;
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
    sculptBase = state;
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
      sculptGrabBase = obj->mesh.positions;
    }
    UpdateSculptGrab(x, y, symmetryX);
    return true;
  }

  bool moved = ApplySculptBrush(obj->mesh, brush, lp, ln, radiusLocal, strength, subtract);
  if (symmetryX) {
    const Vec3 mirroredCenter{-lp.x, lp.y, lp.z};
    const Vec3 mirroredNormal{-ln.x, ln.y, ln.z};
    if (ApplySculptBrush(obj->mesh, brush, mirroredCenter, mirroredNormal, radiusLocal, strength, subtract)) {
      moved = true;
    }
  }
  if (moved) {
    sculptStrokeChanged = true;
    ++revision;
  }
  return true;
}

void Document::UpdateSculptGrab(float x, float y, bool symmetryX) {
  Object* obj = ActiveObject();
  if (!obj || !sculptGrab) return;
  if (sculptGrabBase.size() != obj->mesh.positions.size()) return;
  const float dx = x - sculptGrabDownX;
  const float dy = y - sculptGrabDownY;
  if (std::fabs(dx) < 1.0e-5f && std::fabs(dy) < 1.0e-5f) {
    obj->mesh.positions = sculptGrabBase;
    return;
  }
  const Vec3 worldDelta =
      camera.Right() * (dx * sculptGrabWorldPerPixel) + camera.Up() * (-dy * sculptGrabWorldPerPixel);
  const Quat inv{-obj->rotation.x, -obj->rotation.y, -obj->rotation.z, obj->rotation.w};
  auto safeScale = [](float v) { return std::fabs(v) > 1.0e-5f ? v : (v < 0.0f ? -1.0e-5f : 1.0e-5f); };
  const Vec3 scale{safeScale(obj->scale.x), safeScale(obj->scale.y), safeScale(obj->scale.z)};
  const Vec3 rd = QuatRotate(inv, worldDelta);
  const Vec3 localDelta{rd.x / scale.x, rd.y / scale.y, rd.z / scale.z};
  const Vec3 mirroredDelta{-localDelta.x, localDelta.y, localDelta.z};
  const Vec3 mirrorAnchor{-sculptGrabAnchor.x, sculptGrabAnchor.y, sculptGrabAnchor.z};
  const float r = sculptGrabRadius;
  bool moved = false;
  for (int v = 0; v < obj->mesh.VertexCount(); ++v) {
    const Vec3& base = sculptGrabBase[v];
    const float d = Length(base - sculptGrabAnchor);
    const float d2 = symmetryX ? Length(base - mirrorAnchor) : r;
    float w = 0.0f;
    if (d < r) {
      const float t = 1.0f - (d / r) * (d / r);
      w = t * t;
    }
    float wm = 0.0f;
    if (symmetryX && d2 < r) {
      const float t = 1.0f - (d2 / r) * (d2 / r);
      wm = t * t;
    }
    if (w > 0.0f || wm > 0.0f) {
      obj->mesh.positions[v] = base + localDelta * w + mirroredDelta * wm;
      moved = true;
    } else {
      obj->mesh.positions[v] = base;
    }
  }
  if (moved) {
    sculptStrokeChanged = true;
    ++revision;
  }
  sculptCursorWorld = sculptGrabWorldAnchor + worldDelta;
  sculptCursorVisible = true;
}

bool Document::BeginSculptStroke(float x, float y, int brush, float radiusPx, float strength, bool subtract,
                                 bool symmetryX) {
  if (!sculptMode) return false;
  if (sculptStrokeActive) EndSculptStroke(true);
  sculptStrokeChanged = false;
  if (!ApplySculptDab(true, x, y, brush, radiusPx, strength, subtract, symmetryX)) {
    sculptStrokeActive = false;
    return false;
  }
  sculptStrokeActive = true;
  return true;
}

bool Document::SculptStroke(float x, float y, int brush, float radiusPx, float strength, bool subtract,
                            bool symmetryX) {
  if (!sculptMode || !sculptStrokeActive) return false;
  if (sculptGrab) {
    UpdateSculptGrab(x, y, symmetryX);
    return true;
  }
  return ApplySculptDab(false, x, y, brush, radiusPx, strength, subtract, symmetryX);
}

bool Document::EndSculptStroke(bool commit) {
  const bool changed = sculptStrokeChanged;
  if (sculptStrokeActive) {
    if (commit && changed) {
      PushUndo(sculptBase, "Esculpir");
    } else if (!commit && changed) {
      state = sculptBase;
      ++revision;
    }
  }
  ClearSculptStroke();
  sculptCursorVisible = false;
  if (changed) ++revision;
  return changed;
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
  if (obj->mesh.FaceCount() > 400000) {
    lastError = "Malha grande demais para subdividir de uma vez";
    return false;
  }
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
    obj->position += delta;
    return;
  }
  const std::vector<int> verts = SelectedVertexIndices();
  if (verts.empty()) return;
  Mesh& mesh = obj->mesh;
  Vec3 pivot{0.0f, 0.0f, 0.0f};
  for (int v : verts) pivot += mesh.positions[v];
  pivot = pivot / static_cast<float>(verts.size());
  std::vector<uint8_t> selected(mesh.positions.size(), 0);
  for (int v : verts) {
    mesh.positions[v] += delta;
    selected[v] = 1;
  }
  if (!proportionalEditing || proportionalRadius <= 1.0e-6f) return;
  for (int v = 0; v < mesh.VertexCount(); ++v) {
    if (selected[v]) continue;
    const float w = PropWeight(Length(mesh.positions[v] - pivot), proportionalRadius);
    if (w > 0.0f) mesh.positions[v] += delta * w;
  }
}

void Document::ApplyRotate(float angle, const Vec3& axis) {
  Object* obj = ActiveObject();
  if (!obj) return;
  if (state.mode == SelectionMode::Object) {
    obj->rotation = QuatNormalize(QuatMultiply(QuatFromAxisAngle(axis, angle), obj->rotation));
    return;
  }
  const std::vector<int> verts = SelectedVertexIndices();
  if (verts.empty()) return;
  Mesh& mesh = obj->mesh;
  Vec3 pivot{0.0f, 0.0f, 0.0f};
  for (int v : verts) pivot += mesh.positions[v];
  pivot = pivot / static_cast<float>(verts.size());
  const Quat q = QuatFromAxisAngle(axis, angle);
  std::vector<uint8_t> selected(mesh.positions.size(), 0);
  for (int v : verts) {
    mesh.positions[v] = pivot + QuatRotate(q, mesh.positions[v] - pivot);
    selected[v] = 1;
  }
  if (!proportionalEditing || proportionalRadius <= 1.0e-6f) return;
  for (int v = 0; v < mesh.VertexCount(); ++v) {
    if (selected[v]) continue;
    const float w = PropWeight(Length(mesh.positions[v] - pivot), proportionalRadius);
    if (w > 0.0f) {
      const Quat qw = QuatFromAxisAngle(axis, angle * w);
      mesh.positions[v] = pivot + QuatRotate(qw, mesh.positions[v] - pivot);
    }
  }
}

void Document::ApplyScale(float factor, int axis) {
  Object* obj = ActiveObject();
  if (!obj) return;
  if (state.mode == SelectionMode::Object) {
    if (axis < 0) obj->scale = obj->scale * factor;
    else obj->scale[axis] *= factor;
    return;
  }
  const std::vector<int> verts = SelectedVertexIndices();
  if (verts.empty()) return;
  Mesh& mesh = obj->mesh;
  Vec3 pivot{0.0f, 0.0f, 0.0f};
  for (int v : verts) pivot += mesh.positions[v];
  pivot = pivot / static_cast<float>(verts.size());
  std::vector<uint8_t> selected(mesh.positions.size(), 0);
  for (int v : verts) {
    Vec3 d = mesh.positions[v] - pivot;
    if (axis < 0) d = d * factor;
    else d[axis] *= factor;
    mesh.positions[v] = pivot + d;
    selected[v] = 1;
  }
  if (!proportionalEditing || proportionalRadius <= 1.0e-6f || factor <= 0.0f) return;
  for (int v = 0; v < mesh.VertexCount(); ++v) {
    if (selected[v]) continue;
    const Vec3 d0 = mesh.positions[v] - pivot;
    const float w = PropWeight(Length(d0), proportionalRadius);
    if (w <= 0.0f) continue;
    Vec3 d = d0;
    if (axis < 0) d = d * std::pow(factor, w);
    else d[axis] *= std::pow(factor, w);
    mesh.positions[v] = pivot + d;
  }
}

void Document::DragTransform(float dxPixels, float dyPixels) {
  if (!session.active) return;
  session.accumX += dxPixels;
  session.accumY += dyPixels;
  state = session.base;
  if (session.kind == 0) {
    const float h = viewportHeight > 1.0f ? viewportHeight : 1.0f;
    const float wpp = 2.0f * camera.distance * std::tan(camera.fovDeg * kPi / 360.0f) / h;
    Vec3 delta = camera.Right() * (session.accumX * wpp) + camera.Up() * (-session.accumY * wpp);
    if (session.axis >= 1 && session.axis <= 3) {
      Vec3 axisVec{0.0f, 0.0f, 0.0f};
      axisVec[session.axis - 1] = 1.0f;
      const float amount = Dot(delta, axisVec);
      delta = axisVec * (snapEnabled ? SnapStep(amount, 0.25f) : amount);
    } else if (snapEnabled) {
      delta = {SnapStep(delta.x, 0.25f), SnapStep(delta.y, 0.25f), SnapStep(delta.z, 0.25f)};
    }
    ApplyMove(delta);
  } else if (session.kind == 1) {
    Vec3 axisVec = camera.Forward();
    if (session.axis >= 1 && session.axis <= 3) {
      axisVec = {0.0f, 0.0f, 0.0f};
      axisVec[session.axis - 1] = 1.0f;
    }
    float angle = session.accumX * 0.012f;
    if (snapEnabled) angle = SnapStep(angle, 15.0f * kPi / 180.0f);
    ApplyRotate(angle, axisVec);
  } else if (session.kind == 2) {
    float factor = Clamp(std::exp((session.accumX - session.accumY) * 0.006f), 0.02f, 50.0f);
    if (snapEnabled) factor = std::max(0.1f, SnapStep(factor, 0.1f));
    const int axis = (session.axis >= 1 && session.axis <= 3) ? session.axis - 1 : -1;
    ApplyScale(factor, axis);
  }
}

float Document::TransformValue() const {
  if (!session.active) return 0.0f;
  if (session.kind == 0) {
    const float h = viewportHeight > 1.0f ? viewportHeight : 1.0f;
    const float wpp = 2.0f * camera.distance * std::tan(camera.fovDeg * kPi / 360.0f) / h;
    const Vec3 delta = camera.Right() * (session.accumX * wpp) + camera.Up() * (-session.accumY * wpp);
    if (session.axis >= 1 && session.axis <= 3) {
      Vec3 axisVec{0.0f, 0.0f, 0.0f};
      axisVec[session.axis - 1] = 1.0f;
      const float amount = Dot(delta, axisVec);
      return snapEnabled ? SnapStep(amount, 0.25f) : amount;
    }
    return std::sqrt(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z);
  }
  if (session.kind == 1) {
    float angle = session.accumX * 0.012f;
    if (snapEnabled) angle = SnapStep(angle, 15.0f * kPi / 180.0f);
    return angle * 180.0f / kPi;
  }
  float factor = Clamp(std::exp((session.accumX - session.accumY) * 0.006f), 0.02f, 50.0f);
  if (snapEnabled) factor = std::max(0.1f, SnapStep(factor, 0.1f));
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
  if (kind == 0) {
    Vec3 axisVec{0.0f, 1.0f, 0.0f};
    if (axis >= 1 && axis <= 3) {
      axisVec = {0.0f, 0.0f, 0.0f};
      axisVec[axis - 1] = 1.0f;
    }
    ApplyMove(axisVec * value);
  } else if (kind == 1) {
    Vec3 axisVec = camera.Forward();
    if (axis >= 1 && axis <= 3) {
      axisVec = {0.0f, 0.0f, 0.0f};
      axisVec[axis - 1] = 1.0f;
    }
    ApplyRotate(value * kPi / 180.0f, axisVec);
  } else if (kind == 2) {
    if (value <= 1.0e-4f) return false;
    const int a = (axis >= 1 && axis <= 3) ? axis - 1 : -1;
    ApplyScale(value, a);
  }
  PushUndo(before, label);
  return true;
}

Vec3 Document::SelectionPivot(bool* visible) const {
  const Object* obj = ActiveObject();
  if (!obj) {
    if (visible) *visible = false;
    return {0.0f, 0.0f, 0.0f};
  }
  if (state.mode == SelectionMode::Object) {
    if (visible) *visible = true;
    return obj->position;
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
  const float cosLimit = std::cos(40.0f * kPi / 180.0f);
  const Vec3 accent{1.0f, 0.45f, 0.12f};
  size_t totalCorners = 0;
  size_t totalTris = 0;
  for (const Object& object : state.objects) {
    if (!object.visible) continue;
    for (const Face& face : object.mesh.faces) {
      const size_t n = face.v.size();
      if (n < 3) continue;
      totalCorners += n;
      totalTris += n - 2;
    }
  }
  // Vertices are not over-reserved: shared smooth vertices use far fewer entries than corners,
  // so the vector grows to the real size instead of reserving for the flat worst case.
  surfaceIndices.reserve(totalTris * 3);
  for (int oi = 0; oi < static_cast<int>(state.objects.size()); ++oi) {
    const Object& object = state.objects[oi];
    if (!object.visible) continue;
    Mesh evalStorage;
    const Mesh* evalPtr = &object.mesh;
    if (object.HasEnabledModifiers()) {
      evalStorage = EvaluateObject(object, &state.objects);
      evalPtr = &evalStorage;
    }
    const Mesh& eval = *evalPtr;
    const int faceCount = eval.FaceCount();
    const int vertCount = eval.VertexCount();
    if (faceCount == 0 || vertCount == 0) continue;
    const float objectCosLimit = object.shading == 0 ? 2.0f : (object.shading == 2 ? -1.0f : cosLimit);
    const bool smoothAllowed = object.shading != 0;
    std::vector<Vec3> faceNormals(faceCount);
    std::vector<Vec3> vertexNormals(vertCount, Vec3{0.0f, 0.0f, 0.0f});
    for (int f = 0; f < faceCount; ++f) {
      faceNormals[f] = FaceNormal(eval, f);
      for (int v : eval.faces[f].v) {
        if (v >= 0 && v < vertCount) vertexNormals[v] += faceNormals[f];
      }
    }
    for (Vec3& n : vertexNormals) {
      const float lenSq = LengthSq(n);
      n = lenSq > 1.0e-12f ? n / std::sqrt(lenSq) : Vec3{0.0f, 0.0f, 0.0f};
    }
    const bool tintFaces = !sculptMode && oi == state.active && state.mode == SelectionMode::Face &&
                           !object.HasEnabledModifiers();
    // Shared smooth vertices keep the render buffer close to the mesh vertex count
    // instead of emitting one vertex per corner, which keeps heavy imports small.
    std::vector<int> smoothPlain(vertCount, -1);
    std::vector<int> smoothSelected(vertCount, -1);
    auto emitVertex = [&](const Vec3& localPos, const Vec3& localNormal, const Vec3& color) -> int {
      const int index = static_cast<int>(surfaceVertices.size() / 11);
      const Vec3 wp = WorldPoint(object, localPos);
      const Vec3 wn = WorldNormal(object, localNormal);
      surfaceVertices.push_back(wp.x);
      surfaceVertices.push_back(wp.y);
      surfaceVertices.push_back(wp.z);
      surfaceVertices.push_back(wn.x);
      surfaceVertices.push_back(wn.y);
      surfaceVertices.push_back(wn.z);
      surfaceVertices.push_back(color.x);
      surfaceVertices.push_back(color.y);
      surfaceVertices.push_back(color.z);
      surfaceVertices.push_back(object.material.roughness);
      surfaceVertices.push_back(object.material.metalness);
      return index;
    };
    for (int f = 0; f < faceCount; ++f) {
      const Face& face = eval.faces[f];
      const int n = static_cast<int>(face.v.size());
      if (n < 3) continue;
      const bool faceSelected =
          tintFaces && f < static_cast<int>(state.sel.faces.size()) && state.sel.faces[f] != 0;
      const Vec3 color = faceSelected ? Lerp(object.material.color, accent, 0.55f) : object.material.color;
      const Vec3& fn = faceNormals[f];
      const int baseVertex = static_cast<int>(surfaceVertices.size() / 11);
      std::vector<int> localCorner(n);
      for (int i = 0; i < n; ++i) {
        const int v = face.v[i];
        int surfaceIndex = -1;
        if (smoothAllowed && v >= 0 && v < vertCount) {
          const Vec3& vn = vertexNormals[v];
          if (LengthSq(vn) > 0.5f && Dot(fn, vn) >= objectCosLimit) {
            int& slot = faceSelected ? smoothSelected[v] : smoothPlain[v];
            if (slot < 0) slot = emitVertex(eval.positions[v], vn, color);
            surfaceIndex = slot;
          }
        }
        if (surfaceIndex < 0) surfaceIndex = emitVertex(eval.positions[v], fn, color);
        localCorner[i] = surfaceIndex - baseVertex;
      }
      auto pushTri = [&](int a, int b, int c) {
        surfaceIndices.push_back(static_cast<uint32_t>(baseVertex + localCorner[a]));
        surfaceIndices.push_back(static_cast<uint32_t>(baseVertex + localCorner[b]));
        surfaceIndices.push_back(static_cast<uint32_t>(baseVertex + localCorner[c]));
      };
      if (n == 3) {
        pushTri(0, 1, 2);
      } else if (n == 4) {
        bool convex = true;
        for (int i = 0; i < 4 && convex; ++i) {
          const Vec3& a = eval.positions[face.v[i]];
          const Vec3& b = eval.positions[face.v[(i + 1) % 4]];
          const Vec3& c = eval.positions[face.v[(i + 2) % 4]];
          if (Dot(Cross(b - a, c - b), fn) <= 0.0f) convex = false;
        }
        if (convex) {
          pushTri(0, 1, 2);
          pushTri(0, 2, 3);
        } else {
          for (const auto& tri : TriangulateFace(eval, f)) {
            int corner[3] = {-1, -1, -1};
            for (int k = 0; k < 3; ++k) {
              for (int i = 0; i < n; ++i) {
                if (face.v[i] == tri[k]) {
                  corner[k] = i;
                  break;
                }
              }
            }
            if (corner[0] < 0 || corner[1] < 0 || corner[2] < 0) continue;
            pushTri(corner[0], corner[1], corner[2]);
          }
        }
      } else {
        for (const auto& tri : TriangulateFace(eval, f)) {
          int corner[3] = {-1, -1, -1};
          for (int k = 0; k < 3; ++k) {
            for (int i = 0; i < n; ++i) {
              if (face.v[i] == tri[k]) {
                corner[k] = i;
                break;
              }
            }
          }
          if (corner[0] < 0 || corner[1] < 0 || corner[2] < 0) continue;
          pushTri(corner[0], corner[1], corner[2]);
        }
      }
    }
  }
}

void Document::BuildLines() {
  lineVertices.clear();
  if (sculptMode) return;
  const Object* obj = ActiveObject();
  if (!obj || !obj->visible) return;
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
  const int meshFaces = obj->mesh.FaceCount();
  const int meshVerts = obj->mesh.VertexCount();
  const bool heavy = meshFaces > 120000;
  if (state.mode == SelectionMode::Object) {
    if (heavy) return;
    Mesh evalStorage;
    const Mesh* evalPtr = &obj->mesh;
    if (obj->HasEnabledModifiers()) {
      evalStorage = EvaluateObject(*obj, &state.objects);
      evalPtr = &evalStorage;
    }
    const Mesh& eval = *evalPtr;
    if (eval.faces.empty() || eval.FaceCount() > 120000) return;
    const Topology topo = BuildTopology(eval);
    const Vec3 eye = camera.Eye();
    for (int e = 0; e < static_cast<int>(topo.edges.size()); ++e) {
      const Edge& edge = topo.edges[e];
      bool silhouette = false;
      if (topo.edgeFaces[e].size() == 1) {
        silhouette = true;
      } else if (topo.edgeFaces[e].size() == 2) {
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
  if (heavy) {
    // On very dense meshes only the selected elements get overlay lines, which keeps
    // selection feedback while avoiding millions of wire vertices.
    constexpr size_t kMaxOverlayLineVerts = 600000;
    auto room = [&]() { return lineVertices.size() < kMaxOverlayLineVerts * 7; };
    if (state.mode == SelectionMode::Edge) {
      for (uint64_t key : state.sel.edges) {
        if (!room()) break;
        const int a = static_cast<int>(key >> 32);
        const int b = static_cast<int>(key & 0xFFFFFFFFu);
        if (a < 0 || b < 0 || a >= meshVerts || b >= meshVerts) continue;
        pushWorld(WorldPoint(*obj, obj->mesh.positions[a]), accent);
        pushWorld(WorldPoint(*obj, obj->mesh.positions[b]), accent);
      }
    } else if (state.mode == SelectionMode::Face) {
      const float soft[4] = {1.0f, 0.45f, 0.12f, 0.85f};
      const int limit = std::min(meshFaces, static_cast<int>(state.sel.faces.size()));
      for (int f = 0; f < limit && room(); ++f) {
        if (!state.sel.faces[f]) continue;
        const Face& face = obj->mesh.faces[f];
        const int n = static_cast<int>(face.v.size());
        for (int i = 0; i < n && room(); ++i) {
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
  const float wire[4] = {0.035f, 0.035f, 0.035f, 0.72f};
  const Topology topo = BuildTopology(obj->mesh);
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
    const float* color = selected ? accent : wire;
    pushWorld(WorldPoint(*obj, obj->mesh.positions[edge.a]), color);
    pushWorld(WorldPoint(*obj, obj->mesh.positions[edge.b]), color);
  }
}

void Document::BuildPoints() {
  pointVertices.clear();
  if (sculptMode) return;
  const Object* obj = ActiveObject();
  if (!obj || !obj->visible || state.mode != SelectionMode::Vertex) return;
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
  if (count > 60000) {
    constexpr size_t kMaxHeavyPoints = 40000;
    const int limit = std::min(count, static_cast<int>(state.sel.verts.size()));
    for (int v = 0; v < limit && pointVertices.size() < kMaxHeavyPoints * 8; ++v) {
      if (state.sel.verts[v]) pushPoint(v, true);
    }
    return;
  }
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
  out << "\"sculpt\":" << (sculptMode ? "true" : "false") << ",";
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
  out << "\"selected\":" << SelectionElementCount() << ",";
  out << "\"dims\":[";
  {
    const Object* dimObj = ActiveObject();
    Vec3 dims{0.0f, 0.0f, 0.0f};
    if (dimObj) {
      const Aabb box = MeshBounds(dimObj->mesh);
      if (box.valid) {
        dims = {(box.max.x - box.min.x) * std::fabs(dimObj->scale.x),
                (box.max.y - box.min.y) * std::fabs(dimObj->scale.y),
                (box.max.z - box.min.z) * std::fabs(dimObj->scale.z)};
      }
    }
    out << FormatFloat(dims.x) << "," << FormatFloat(dims.y) << "," << FormatFloat(dims.z);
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
  out << "\"sceneCamera\":{";
  out << "\"target\":[" << FormatFloat(state.sceneCamera.target.x) << "," << FormatFloat(state.sceneCamera.target.y)
      << "," << FormatFloat(state.sceneCamera.target.z) << "],";
  out << "\"yaw\":" << FormatFloat(state.sceneCamera.yaw) << ",\"pitch\":" << FormatFloat(state.sceneCamera.pitch)
      << ",\"distance\":" << FormatFloat(state.sceneCamera.distance) << ",\"fov\":"
      << FormatFloat(state.sceneCamera.fovDeg) << ",\"ortho\":" << (state.sceneCamera.ortho ? "true" : "false") << "},";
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
    uint64_t sig = revision * 1099511628211ull + static_cast<uint64_t>(state.objects.size()) * 131ull +
                   static_cast<uint64_t>(state.active + 2) * 977ull;
    for (const Object& o : state.objects) {
      sig = sig * 1315423911ull + static_cast<uint64_t>(o.mesh.positions.size()) * 73856093ull +
            static_cast<uint64_t>(o.mesh.faces.size()) * 19349663ull;
      for (const Face& f : o.mesh.faces) sig += static_cast<uint64_t>(f.v.size());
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
                     pointVertices.capacity() * sizeof(float);
  out << "\"verts\":" << verts << ",\"edges\":" << edges << ",\"faces\":" << faces << ",\"tris\":" << tris
      << ",\"mem\":" << static_cast<unsigned long long>(mem);
  out << "}}";
  return out.str();
}

bool Document::SaveProject(const std::string& path) { return WriteProjectFile(*this, path); }

bool Document::LoadProject(const std::string& path) {
  if (!ReadProjectFile(*this, path)) return false;
  if (sculptStrokeActive) ClearSculptStroke();
  sculptMode = false;
  sculptCursorVisible = false;
  session.active = false;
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
