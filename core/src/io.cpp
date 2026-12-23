#include "io_internal.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <vector>

#include "caligo/scene.hpp"

namespace caligo {

namespace {

constexpr char kProjectMagic[8] = {'C', 'A', 'L', 'I', 'G', 'O', '1', '\0'};
constexpr uint32_t kProjectVersion = 2;

template <typename T>
void WritePod(std::ostream& out, const T& value) {
  out.write(reinterpret_cast<const char*>(&value), sizeof(T));
}

template <typename T>
bool ReadPod(std::istream& in, T& value) {
  in.read(reinterpret_cast<char*>(&value), sizeof(T));
  return static_cast<bool>(in);
}

void WriteString(std::ostream& out, const std::string& text) {
  const uint32_t len = static_cast<uint32_t>(text.size());
  WritePod(out, len);
  out.write(text.data(), static_cast<std::streamsize>(len));
}

bool ReadString(std::istream& in, std::string& text) {
  uint32_t len = 0;
  if (!ReadPod(in, len)) return false;
  if (len > 4096) return false;
  text.resize(len);
  if (len > 0) in.read(text.data(), static_cast<std::streamsize>(len));
  return static_cast<bool>(in);
}

std::string BaseName(const std::string& path) {
  const size_t slash = path.find_last_of("/\\");
  std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
  const size_t dot = name.find_last_of('.');
  if (dot != std::string::npos) name = name.substr(0, dot);
  return name.empty() ? std::string("Importado") : name;
}

std::string ObjName(const std::string& name) {
  std::string out;
  for (char c : name) out += (c == ' ' || c == '\t') ? '_' : c;
  return out.empty() ? std::string("Objeto") : out;
}

std::string Fmt(float v, int decimals = 6) {
  char buf[64];
  std::snprintf(buf, sizeof(buf), "%.*f", decimals, static_cast<double>(v));
  return buf;
}

std::string FmtG(float v) {
  char buf[64];
  std::snprintf(buf, sizeof(buf), "%.6g", static_cast<double>(v));
  return buf;
}

std::string SanitizeName(const std::string& raw) {
  std::string out;
  for (char c : raw) {
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
    out += c;
  }
  return out;
}

struct GlbObjectData {
  std::vector<float> positions;
  std::vector<float> normals;
  std::vector<uint32_t> indices;
  Vec3 min{0.0f, 0.0f, 0.0f};
  Vec3 max{0.0f, 0.0f, 0.0f};
  size_t positionOffset = 0;
  size_t normalOffset = 0;
  size_t indexOffset = 0;
  int vertexCount = 0;
  int indexCount = 0;
};

std::string UniqueObjectName(const std::vector<Object>& objects, const std::string& base) {
  auto used = [&](const std::string& candidate) {
    for (const Object& o : objects) {
      if (o.name == candidate) return true;
    }
    return false;
  };
  if (!used(base)) return base;
  for (int n = 2; n < 10000; ++n) {
    const std::string candidate = base + " " + std::to_string(n);
    if (!used(candidate)) return candidate;
  }
  return base;
}

void AppendBytes(std::vector<uint8_t>& out, const void* data, size_t size) {
  const uint8_t* bytes = static_cast<const uint8_t*>(data);
  out.insert(out.end(), bytes, bytes + size);
}

void Align4(std::vector<uint8_t>& out) {
  while (out.size() % 4 != 0) out.push_back(0);
}

}  // namespace

// Centers imported geometry on X/Z, rests it on the grid and scales it to fit a 2 unit box.
void NormalizeImportedObjects(const std::vector<Object*>& objects, float targetSize = 2.0f) {
  bool any = false;
  Vec3 mn{0.0f, 0.0f, 0.0f};
  Vec3 mx{0.0f, 0.0f, 0.0f};
  for (const Object* o : objects) {
    for (const Vec3& p : o->mesh.positions) {
      if (!any) {
        mn = p;
        mx = p;
        any = true;
      } else {
        mn = MinVec(mn, p);
        mx = MaxVec(mx, p);
      }
    }
  }
  if (!any) return;
  const Vec3 size = mx - mn;
  const float maxDim = std::max(size.x, std::max(size.y, size.z));
  if (maxDim < 1.0e-6f) return;
  const float scale = targetSize / maxDim;
  const Vec3 offset{(mn.x + mx.x) * 0.5f, mn.y, (mn.z + mx.z) * 0.5f};
  for (Object* o : objects) {
    for (Vec3& p : o->mesh.positions) {
      p = Vec3{(p.x - offset.x) * scale, (p.y - offset.y) * scale, (p.z - offset.z) * scale};
    }
  }
}

bool WriteProjectFile(const Document& doc, const std::string& path) {
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  if (!out) return false;
  out.write(kProjectMagic, sizeof(kProjectMagic));
  WritePod(out, kProjectVersion);
  WriteString(out, doc.name);
  const uint32_t objectCount = static_cast<uint32_t>(doc.state.objects.size());
  WritePod(out, objectCount);
  for (const Object& object : doc.state.objects) {
    WriteString(out, object.name);
    WritePod(out, object.position.x);
    WritePod(out, object.position.y);
    WritePod(out, object.position.z);
    WritePod(out, object.rotation.x);
    WritePod(out, object.rotation.y);
    WritePod(out, object.rotation.z);
    WritePod(out, object.rotation.w);
    WritePod(out, object.scale.x);
    WritePod(out, object.scale.y);
    WritePod(out, object.scale.z);
    WritePod(out, object.material.color.x);
    WritePod(out, object.material.color.y);
    WritePod(out, object.material.color.z);
    WritePod(out, object.material.roughness);
    WritePod(out, object.material.metalness);
    const uint8_t visible = object.visible ? 1 : 0;
    WritePod(out, visible);
    const uint8_t shading = static_cast<uint8_t>(std::max(0, std::min(2, object.shading)));
    WritePod(out, shading);
    const uint32_t modifierCount = static_cast<uint32_t>(object.modifiers.size());
    WritePod(out, modifierCount);
    for (const Modifier& modifier : object.modifiers) {
      const uint32_t type = static_cast<uint32_t>(modifier.type);
      WritePod(out, type);
      const uint8_t enabled = modifier.enabled ? 1 : 0;
      WritePod(out, enabled);
      for (float p : modifier.params) WritePod(out, p);
    }
    const uint32_t vertexCount = static_cast<uint32_t>(object.mesh.positions.size());
    WritePod(out, vertexCount);
    for (const Vec3& p : object.mesh.positions) {
      WritePod(out, p.x);
      WritePod(out, p.y);
      WritePod(out, p.z);
    }
    const uint32_t faceCount = static_cast<uint32_t>(object.mesh.faces.size());
    WritePod(out, faceCount);
    for (const Face& face : object.mesh.faces) {
      const uint32_t n = static_cast<uint32_t>(face.v.size());
      WritePod(out, n);
      for (int v : face.v) {
        const int32_t value = static_cast<int32_t>(v);
        WritePod(out, value);
      }
    }
  }
  const uint32_t active = static_cast<uint32_t>(doc.state.active);
  WritePod(out, active);
  const uint32_t mode = static_cast<uint32_t>(doc.state.mode);
  WritePod(out, mode);
  WritePod(out, doc.camera.target.x);
  WritePod(out, doc.camera.target.y);
  WritePod(out, doc.camera.target.z);
  WritePod(out, doc.camera.yaw);
  WritePod(out, doc.camera.pitch);
  WritePod(out, doc.camera.distance);
  WritePod(out, doc.camera.fovDeg);
  const uint8_t ortho = doc.camera.ortho ? 1 : 0;
  WritePod(out, ortho);
  return static_cast<bool>(out);
}

bool ReadProjectFile(Document& doc, const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return false;
  char magic[8] = {};
  in.read(magic, sizeof(magic));
  if (!in || std::memcmp(magic, kProjectMagic, sizeof(kProjectMagic)) != 0) return false;
  uint32_t version = 0;
  if (!ReadPod(in, version) || (version != 1 && version != kProjectVersion)) return false;
  DocumentState st;
  std::string docName;
  Camera cam;
  if (!ReadString(in, docName)) return false;
  uint32_t objectCount = 0;
  if (!ReadPod(in, objectCount) || objectCount > 1000) return false;
  st.objects.reserve(objectCount);
  for (uint32_t oi = 0; oi < objectCount; ++oi) {
    Object object;
    if (!ReadString(in, object.name)) return false;
    if (!ReadPod(in, object.position.x) || !ReadPod(in, object.position.y) || !ReadPod(in, object.position.z)) return false;
    if (!ReadPod(in, object.rotation.x) || !ReadPod(in, object.rotation.y) || !ReadPod(in, object.rotation.z) ||
        !ReadPod(in, object.rotation.w))
      return false;
    if (!ReadPod(in, object.scale.x) || !ReadPod(in, object.scale.y) || !ReadPod(in, object.scale.z)) return false;
    if (!ReadPod(in, object.material.color.x) || !ReadPod(in, object.material.color.y) ||
        !ReadPod(in, object.material.color.z))
      return false;
    if (!ReadPod(in, object.material.roughness) || !ReadPod(in, object.material.metalness)) return false;
    uint8_t visible = 1;
    if (!ReadPod(in, visible)) return false;
    object.visible = visible != 0;
    if (version >= 2) {
      uint8_t shading = 1;
      if (!ReadPod(in, shading)) return false;
      object.shading = shading > 2 ? 1 : static_cast<int>(shading);
    }
    uint32_t modifierCount = 0;
    if (!ReadPod(in, modifierCount) || modifierCount > 64) return false;
    object.modifiers.resize(modifierCount);
    for (Modifier& modifier : object.modifiers) {
      uint32_t type = 0;
      uint8_t enabled = 1;
      if (!ReadPod(in, type) || !ReadPod(in, enabled)) return false;
      if (type > 4) return false;
      modifier.type = static_cast<ModifierType>(type);
      modifier.enabled = enabled != 0;
      for (float& p : modifier.params) {
        if (!ReadPod(in, p)) return false;
      }
    }
    uint32_t vertexCount = 0;
    if (!ReadPod(in, vertexCount) || vertexCount > 5000000) return false;
    object.mesh.positions.resize(vertexCount);
    for (Vec3& p : object.mesh.positions) {
      if (!ReadPod(in, p.x) || !ReadPod(in, p.y) || !ReadPod(in, p.z)) return false;
    }
    uint32_t faceCount = 0;
    if (!ReadPod(in, faceCount) || faceCount > 5000000) return false;
    object.mesh.faces.resize(faceCount);
    for (Face& face : object.mesh.faces) {
      uint32_t n = 0;
      if (!ReadPod(in, n) || n > 4096) return false;
      face.v.resize(n);
      for (int& v : face.v) {
        int32_t value = 0;
        if (!ReadPod(in, value)) return false;
        if (value < 0 || value >= static_cast<int32_t>(vertexCount)) return false;
        v = value;
      }
    }
    st.objects.push_back(std::move(object));
  }
  uint32_t active = 0;
  uint32_t mode = 0;
  if (!ReadPod(in, active) || !ReadPod(in, mode)) return false;
  if (!ReadPod(in, cam.target.x) || !ReadPod(in, cam.target.y) || !ReadPod(in, cam.target.z)) return false;
  if (!ReadPod(in, cam.yaw) || !ReadPod(in, cam.pitch) || !ReadPod(in, cam.distance) || !ReadPod(in, cam.fovDeg))
    return false;
  uint8_t ortho = 0;
  if (!ReadPod(in, ortho)) return false;
  cam.ortho = ortho != 0;
  if (mode > 3) mode = 3;
  st.mode = static_cast<SelectionMode>(mode);
  if (st.objects.empty()) {
    st.active = -1;
    st.sel = Selection{};
  } else {
    st.active = static_cast<int>(std::min<uint32_t>(active, static_cast<uint32_t>(st.objects.size() - 1)));
    st.sel.Resize(st.objects[st.active].mesh);
  }
  doc.state = std::move(st);
  doc.name = docName.empty() ? std::string("Sem t\u00edtulo") : docName;
  doc.camera = cam;
  doc.undoStack.clear();
  doc.redoStack.clear();
  doc.session = TransformSession{};
  return true;
}

bool ExportOBJFile(const Document& doc, const std::string& path) {
  std::ofstream out(path, std::ios::trunc);
  if (!out) return false;
  out << "# Caligo Modeler\n";
  int vertexOffset = 1;
  bool any = false;
  for (const Object& object : doc.state.objects) {
    if (!object.visible) continue;
    const Mesh eval = EvaluateObject(object);
    if (eval.faces.empty()) continue;
    any = true;
    out << "o " << ObjName(object.name) << "\n";
    for (const Vec3& p : eval.positions) {
      const Vec3 wp = TransformPoint(object.position, object.rotation, object.scale, p);
      out << "v " << Fmt(wp.x) << " " << Fmt(wp.y) << " " << Fmt(wp.z) << "\n";
    }
    for (const Face& face : eval.faces) {
      out << "f";
      for (int v : face.v) out << " " << (vertexOffset + v);
      out << "\n";
    }
    vertexOffset += eval.VertexCount();
  }
  return any && static_cast<bool>(out);
}

bool ExportSTLFile(const Document& doc, const std::string& path) {
  struct Tri {
    Vec3 normal;
    Vec3 a;
    Vec3 b;
    Vec3 c;
  };
  std::vector<Tri> tris;
  for (const Object& object : doc.state.objects) {
    if (!object.visible) continue;
    const Mesh eval = EvaluateObject(object);
    for (int f = 0; f < eval.FaceCount(); ++f) {
      const auto faces = TriangulateFace(eval, f);
      for (const auto& tri : faces) {
        const Vec3 a = TransformPoint(object.position, object.rotation, object.scale, eval.positions[tri[0]]);
        const Vec3 b = TransformPoint(object.position, object.rotation, object.scale, eval.positions[tri[1]]);
        const Vec3 c = TransformPoint(object.position, object.rotation, object.scale, eval.positions[tri[2]]);
        const Vec3 n = Normalize(Cross(b - a, c - a));
        tris.push_back({n, a, b, c});
      }
    }
  }
  if (tris.empty()) return false;
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  if (!out) return false;
  char header[80] = {};
  std::strncpy(header, "Caligo Modeler binary STL", sizeof(header) - 1);
  out.write(header, sizeof(header));
  const uint32_t count = static_cast<uint32_t>(tris.size());
  WritePod(out, count);
  for (const Tri& tri : tris) {
    const float values[12] = {tri.normal.x, tri.normal.y, tri.normal.z, tri.a.x, tri.a.y, tri.a.z,
                              tri.b.x,      tri.b.y,      tri.b.z,      tri.c.x, tri.c.y, tri.c.z};
    out.write(reinterpret_cast<const char*>(values), sizeof(values));
    const uint16_t attribute = 0;
    WritePod(out, attribute);
  }
  return static_cast<bool>(out);
}

bool ExportGLBFile(const Document& doc, const std::string& path) {
  std::vector<const Object*> visible;
  for (const Object& object : doc.state.objects) {
    if (object.visible && !object.mesh.faces.empty()) visible.push_back(&object);
  }
  if (visible.empty()) return false;

  std::vector<GlbObjectData> data(visible.size());
  std::vector<uint8_t> bin;
  const float cosLimit = std::cos(40.0f * kPi / 180.0f);

  for (size_t oi = 0; oi < visible.size(); ++oi) {
    const Object& object = *visible[oi];
    const Mesh eval = EvaluateObject(object);
    const Topology topo = BuildTopology(eval);
    std::vector<Vec3> faceNormals(eval.FaceCount());
    for (int f = 0; f < eval.FaceCount(); ++f) faceNormals[f] = FaceNormal(eval, f);
    GlbObjectData& d = data[oi];
    bool anyPoint = false;
    for (int f = 0; f < eval.FaceCount(); ++f) {
      const Face& face = eval.faces[f];
      const int n = static_cast<int>(face.v.size());
      if (n < 3) continue;
      const int cornerBase = d.vertexCount;
      for (int i = 0; i < n; ++i) {
        const int v = face.v[i];
        Vec3 normalSum{0.0f, 0.0f, 0.0f};
        for (int g : topo.vertexFaces[v]) {
          if (Dot(faceNormals[f], faceNormals[g]) >= cosLimit) normalSum += faceNormals[g];
        }
        const Vec3 nrm = LengthSq(normalSum) > 1.0e-10f ? Normalize(normalSum) : faceNormals[f];
        const Vec3& p = eval.positions[v];
        d.positions.push_back(p.x);
        d.positions.push_back(p.y);
        d.positions.push_back(p.z);
        d.normals.push_back(nrm.x);
        d.normals.push_back(nrm.y);
        d.normals.push_back(nrm.z);
        if (!anyPoint) {
          d.min = p;
          d.max = p;
          anyPoint = true;
        } else {
          d.min = MinVec(d.min, p);
          d.max = MaxVec(d.max, p);
        }
        d.vertexCount++;
      }
      const auto tris = TriangulateFace(eval, f);
      for (const auto& tri : tris) {
        int c[3] = {-1, -1, -1};
        for (int k = 0; k < 3; ++k) {
          for (int i = 0; i < n; ++i) {
            if (face.v[i] == tri[k]) {
              c[k] = i;
              break;
            }
          }
        }
        if (c[0] < 0 || c[1] < 0 || c[2] < 0) continue;
        d.indices.push_back(static_cast<uint32_t>(cornerBase + c[0]));
        d.indices.push_back(static_cast<uint32_t>(cornerBase + c[1]));
        d.indices.push_back(static_cast<uint32_t>(cornerBase + c[2]));
      }
    }
    d.indexCount = static_cast<int>(d.indices.size());
    if (d.vertexCount == 0 || d.indexCount == 0) continue;
    Align4(bin);
    d.positionOffset = bin.size();
    AppendBytes(bin, d.positions.data(), d.positions.size() * sizeof(float));
    Align4(bin);
    d.normalOffset = bin.size();
    AppendBytes(bin, d.normals.data(), d.normals.size() * sizeof(float));
    Align4(bin);
    d.indexOffset = bin.size();
    AppendBytes(bin, d.indices.data(), d.indices.size() * sizeof(uint32_t));
    Align4(bin);
  }

  int validCount = 0;
  for (const GlbObjectData& d : data) {
    if (d.vertexCount > 0 && d.indexCount > 0) validCount++;
  }
  if (validCount == 0) return false;

  std::ostringstream json;
  json << "{";
  json << "\"asset\":{\"version\":\"2.0\",\"generator\":\"Caligo Modeler\"},";
  json << "\"scene\":0,";
  json << "\"scenes\":[{\"nodes\":[";
  {
    bool first = true;
    int nodeIndex = 0;
    for (const GlbObjectData& d : data) {
      if (d.vertexCount == 0) continue;
      if (!first) json << ",";
      first = false;
      json << nodeIndex;
      nodeIndex++;
    }
  }
  json << "]}],";

  // Accessors and buffer views are indexed per object in order.
  int nextAccessor = 0;
  int nextView = 0;
  std::ostringstream acc;
  std::ostringstream views;
  std::ostringstream meshes;
  std::ostringstream nodes;
  std::ostringstream materials;
  bool firstAccessor = true;
  bool firstView = true;
  bool firstMesh = true;
  bool firstNode = true;
  bool firstMaterial = true;
  int meshIndex = 0;
  for (size_t oi = 0; oi < data.size(); ++oi) {
    const GlbObjectData& d = data[oi];
    if (d.vertexCount == 0) continue;
    const Object& object = *visible[oi];
    const int posAcc = nextAccessor++;
    const int normAcc = nextAccessor++;
    const int idxAcc = nextAccessor++;
    const int posView = nextView++;
    const int normView = nextView++;
    const int idxView = nextView++;

    auto addView = [&](int byteOffset, int byteLength, int target) {
      if (!firstView) views << ",";
      firstView = false;
      views << "{\"buffer\":0,\"byteOffset\":" << byteOffset << ",\"byteLength\":" << byteLength
            << ",\"target\":" << target << "}";
    };
    addView(static_cast<int>(d.positionOffset), static_cast<int>(d.positions.size() * sizeof(float)), 34962);
    addView(static_cast<int>(d.normalOffset), static_cast<int>(d.normals.size() * sizeof(float)), 34962);
    addView(static_cast<int>(d.indexOffset), static_cast<int>(d.indices.size() * sizeof(uint32_t)), 34963);

    auto addAccessor = [&](const std::string& body) {
      if (!firstAccessor) acc << ",";
      firstAccessor = false;
      acc << body;
    };
    {
      std::ostringstream b;
      b << "{\"bufferView\":" << posView << ",\"componentType\":5126,\"count\":" << d.vertexCount
        << ",\"type\":\"VEC3\",\"min\":[" << FmtG(d.min.x) << "," << FmtG(d.min.y) << "," << FmtG(d.min.z)
        << "],\"max\":[" << FmtG(d.max.x) << "," << FmtG(d.max.y) << "," << FmtG(d.max.z) << "]}";
      addAccessor(b.str());
    }
    {
      std::ostringstream b;
      b << "{\"bufferView\":" << normView << ",\"componentType\":5126,\"count\":" << d.vertexCount
        << ",\"type\":\"VEC3\"}";
      addAccessor(b.str());
    }
    {
      std::ostringstream b;
      b << "{\"bufferView\":" << idxView << ",\"componentType\":5125,\"count\":" << d.indexCount
        << ",\"type\":\"SCALAR\"}";
      addAccessor(b.str());
    }

    if (!firstMesh) meshes << ",";
    firstMesh = false;
    meshes << "{\"name\":\"" << ObjName(object.name) << "\",\"primitives\":[{\"attributes\":{\"POSITION\":" << posAcc
           << ",\"NORMAL\":" << normAcc << "},\"indices\":" << idxAcc << ",\"material\":" << oi << "}]}";

    if (!firstMaterial) materials << ",";
    firstMaterial = false;
    materials << "{\"name\":\"" << ObjName(object.name) << "\",\"pbrMetallicRoughness\":{\"baseColorFactor\":["
             << FmtG(object.material.color.x) << "," << FmtG(object.material.color.y) << ","
             << FmtG(object.material.color.z) << ",1],\"metallicFactor\":" << FmtG(object.material.metalness)
             << ",\"roughnessFactor\":" << FmtG(object.material.roughness) << "}}";

    if (!firstNode) nodes << ",";
    firstNode = false;
    nodes << "{\"name\":\"" << ObjName(object.name) << "\",\"mesh\":" << meshIndex;
    if (LengthSq(object.position) > 0.0f) {
      nodes << ",\"translation\":[" << FmtG(object.position.x) << "," << FmtG(object.position.y) << ","
            << FmtG(object.position.z) << "]";
    }
    if (std::fabs(object.rotation.w - 1.0f) > 1.0e-6f) {
      nodes << ",\"rotation\":[" << FmtG(object.rotation.x) << "," << FmtG(object.rotation.y) << ","
            << FmtG(object.rotation.z) << "," << FmtG(object.rotation.w) << "]";
    }
    if (std::fabs(object.scale.x - 1.0f) > 1.0e-6f || std::fabs(object.scale.y - 1.0f) > 1.0e-6f ||
        std::fabs(object.scale.z - 1.0f) > 1.0e-6f) {
      nodes << ",\"scale\":[" << FmtG(object.scale.x) << "," << FmtG(object.scale.y) << "," << FmtG(object.scale.z)
            << "]";
    }
    nodes << "}";
    meshIndex++;
  }
  (void)nextAccessor;
  (void)nextView;

  json << "\"nodes\":[" << nodes.str() << "],";
  json << "\"meshes\":[" << meshes.str() << "],";
  json << "\"materials\":[" << materials.str() << "],";
  json << "\"accessors\":[" << acc.str() << "],";
  json << "\"bufferViews\":[" << views.str() << "],";
  json << "\"buffers\":[{\"byteLength\":" << bin.size() << "}]";
  json << "}";

  std::string jsonText = json.str();
  while (jsonText.size() % 4 != 0) jsonText.push_back(' ');
  Align4(bin);
  const uint32_t totalLength = 12 + 8 + static_cast<uint32_t>(jsonText.size()) + 8 + static_cast<uint32_t>(bin.size());
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  if (!out) return false;
  out.write("glTF", 4);
  const uint32_t version = 2;
  WritePod(out, version);
  WritePod(out, totalLength);
  const uint32_t jsonLength = static_cast<uint32_t>(jsonText.size());
  WritePod(out, jsonLength);
  const uint32_t jsonType = 0x4E4F534Au;
  WritePod(out, jsonType);
  out.write(jsonText.data(), static_cast<std::streamsize>(jsonText.size()));
  const uint32_t binLength = static_cast<uint32_t>(bin.size());
  WritePod(out, binLength);
  const uint32_t binType = 0x004E4942u;
  WritePod(out, binType);
  if (!bin.empty()) out.write(reinterpret_cast<const char*>(bin.data()), static_cast<std::streamsize>(bin.size()));
  return static_cast<bool>(out);
}

bool ImportOBJFile(Document& doc, const std::string& path) {
  std::ifstream in(path);
  if (!in) return false;
  std::vector<Vec3> globalPositions;
  struct Group {
    std::string name;
    std::vector<Face> faces;
  };
  std::vector<Group> groups;
  std::string currentName = BaseName(path);
  auto ensureGroup = [&]() -> Group& {
    if (groups.empty() || groups.back().name != currentName) {
      groups.push_back({currentName, {}});
    }
    return groups.back();
  };
  std::string line;
  while (std::getline(in, line)) {
    if (line.empty()) continue;
    std::istringstream ss(line);
    std::string token;
    ss >> token;
    if (token == "v") {
      Vec3 p;
      if (ss >> p.x >> p.y >> p.z) globalPositions.push_back(p);
    } else if (token == "o" || token == "g") {
      std::string groupName;
      std::getline(ss, groupName);
      groupName = SanitizeName(groupName);
      if (!groupName.empty()) currentName = groupName;
      ensureGroup();
    } else if (token == "f") {
      Face face;
      std::string item;
      const int total = static_cast<int>(globalPositions.size());
      while (ss >> item) {
        const std::string first = item.substr(0, item.find('/'));
        if (first.empty()) continue;
        char* end = nullptr;
        const long raw = std::strtol(first.c_str(), &end, 10);
        if (end == first.c_str() || raw == 0) continue;
        long index = raw > 0 ? raw - 1 : total + raw;
        if (index < 0 || index >= total) continue;
        face.v.push_back(static_cast<int>(index));
      }
      if (face.v.size() >= 3) ensureGroup().faces.push_back(std::move(face));
    }
  }
  const size_t firstNew = doc.state.objects.size();
  int added = 0;
  for (Group& group : groups) {
    if (group.faces.empty()) continue;
    Mesh mesh;
    mesh.positions = globalPositions;
    mesh.faces = std::move(group.faces);
    CompactMesh(mesh);
    if (mesh.faces.empty()) continue;
    Object object;
    object.name = UniqueObjectName(doc.state.objects, group.name.empty() ? std::string("Importado") : group.name);
    object.mesh = std::move(mesh);
    doc.state.objects.push_back(std::move(object));
    added++;
  }
  if (added == 0) return false;
  std::vector<Object*> addedObjects;
  for (size_t i = firstNew; i < doc.state.objects.size(); ++i) addedObjects.push_back(&doc.state.objects[i]);
  NormalizeImportedObjects(addedObjects);
  doc.state.active = static_cast<int>(doc.state.objects.size()) - 1;
  doc.state.sel.Resize(doc.state.objects.back().mesh);
  return true;
}

bool ImportSTLFile(Document& doc, const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return false;
  in.seekg(0, std::ios::end);
  const std::streamoff size = in.tellg();
  in.seekg(0, std::ios::beg);
  if (size < 15) return false;
  std::vector<char> raw(static_cast<size_t>(size));
  in.read(raw.data(), size);
  std::vector<Vec3> positions;
  std::vector<Face> faces;
  bool binaryOk = false;
  if (raw.size() >= 84) {
    uint32_t count = 0;
    std::memcpy(&count, raw.data() + 80, sizeof(count));
    if (static_cast<uint64_t>(84) + static_cast<uint64_t>(count) * 50 == raw.size()) {
      binaryOk = true;
      positions.reserve(static_cast<size_t>(count) * 3);
      for (uint32_t i = 0; i < count; ++i) {
        const char* ptr = raw.data() + 84 + static_cast<size_t>(i) * 50 + 12;
        float values[9];
        std::memcpy(values, ptr, sizeof(values));
        const int base = static_cast<int>(positions.size());
        for (int k = 0; k < 3; ++k) positions.push_back({values[k * 3], values[k * 3 + 1], values[k * 3 + 2]});
        faces.push_back({{base, base + 1, base + 2}});
      }
    }
  }
  if (!binaryOk) {
    std::string text(raw.begin(), raw.end());
    std::istringstream ss(text);
    std::string token;
    int cornerCount = 0;
    int base = 0;
    while (ss >> token) {
      if (token == "vertex") {
        Vec3 p;
        if (ss >> p.x >> p.y >> p.z) {
          if (cornerCount % 3 == 0) base = static_cast<int>(positions.size());
          positions.push_back(p);
          cornerCount++;
          if (cornerCount % 3 == 0) faces.push_back({{base, base + 1, base + 2}});
        }
      }
    }
  }
  if (faces.empty()) return false;
  Mesh mesh;
  mesh.positions = std::move(positions);
  mesh.faces = std::move(faces);
  WeldVertices(mesh, 1.0e-5f);
  if (mesh.faces.empty()) return false;
  Object object;
  object.name = UniqueObjectName(doc.state.objects, BaseName(path));
  object.mesh = std::move(mesh);
  doc.state.objects.push_back(std::move(object));
  NormalizeImportedObjects({&doc.state.objects.back()});
  doc.state.active = static_cast<int>(doc.state.objects.size()) - 1;
  doc.state.sel.Resize(doc.state.objects.back().mesh);
  return true;
}

}  // namespace caligo
