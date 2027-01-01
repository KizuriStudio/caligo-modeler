#include "io_internal.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <memory>
#include <new>
#include <sstream>
#include <unordered_map>
#include <vector>

#include "caligo/material.hpp"
#include "caligo/scene.hpp"
#include "image_io.hpp"

namespace caligo {

namespace {

constexpr char kProjectMagic[8] = {'C', 'A', 'L', 'I', 'G', 'O', '1', '\0'};
constexpr uint32_t kProjectVersion = 12;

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

Quat QuatFromEulerDegIO(const Vec3& euler) {
  const Quat x = QuatFromAxisAngle({1.0f, 0.0f, 0.0f}, euler.x * kPi / 180.0f);
  const Quat y = QuatFromAxisAngle({0.0f, 1.0f, 0.0f}, euler.y * kPi / 180.0f);
  const Quat z = QuatFromAxisAngle({0.0f, 0.0f, 1.0f}, euler.z * kPi / 180.0f);
  return QuatNormalize(QuatMultiply(z, QuatMultiply(y, x)));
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
        break;
    }
  }
  return out;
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

void WriteMaterialTail(std::ostream& out, const Material& material) {
  WritePod(out, material.emissive.x);
  WritePod(out, material.emissive.y);
  WritePod(out, material.emissive.z);
  WritePod(out, material.emissionStrength);
  WritePod(out, material.opacity);
  WritePod(out, static_cast<int32_t>(material.baseColorImage));
  WritePod(out, static_cast<int32_t>(material.normalImage));
  WritePod(out, static_cast<int32_t>(material.metallicRoughnessImage));
  WritePod(out, static_cast<int32_t>(material.occlusionImage));
  WritePod(out, material.normalStrength);
  WritePod(out, material.occlusionStrength);
  const int32_t mapMode = static_cast<int32_t>(material.mapMode);
  WritePod(out, mapMode);
  WritePod(out, material.scaleU);
  WritePod(out, material.scaleV);
  WritePod(out, material.offsetU);
  WritePod(out, material.offsetV);
  WritePod(out, material.rotation);
  const uint8_t useNodes = material.useNodes ? 1 : 0;
  WritePod(out, useNodes);
  const uint32_t nodeCount = static_cast<uint32_t>(material.nodes.size());
  WritePod(out, nodeCount);
  for (const MaterialNode& node : material.nodes) {
    WritePod(out, static_cast<int32_t>(node.id));
    WritePod(out, static_cast<uint32_t>(node.type));
    WritePod(out, node.x);
    WritePod(out, node.y);
    for (float p : node.params) WritePod(out, p);
    WritePod(out, node.colorA.x);
    WritePod(out, node.colorA.y);
    WritePod(out, node.colorA.z);
    WritePod(out, node.colorB.x);
    WritePod(out, node.colorB.y);
    WritePod(out, node.colorB.z);
  }
  const uint32_t linkCount = static_cast<uint32_t>(material.links.size());
  WritePod(out, linkCount);
  for (const MaterialLink& link : material.links) {
    WritePod(out, static_cast<int32_t>(link.fromNode));
    WritePod(out, static_cast<int32_t>(link.fromSocket));
    WritePod(out, static_cast<int32_t>(link.toNode));
    WritePod(out, static_cast<int32_t>(link.toSocket));
  }
  // Version 8 paint layer block.
  WritePod(out, static_cast<int32_t>(material.activePaintLayer));
  WritePod(out, material.paintBaseColor.x);
  WritePod(out, material.paintBaseColor.y);
  WritePod(out, material.paintBaseColor.z);
  WritePod(out, static_cast<int32_t>(material.paintBaseImage));
  const uint32_t paintLayerCount = static_cast<uint32_t>(material.paintLayers.size());
  WritePod(out, paintLayerCount);
  for (const PaintLayer& layer : material.paintLayers) {
    WriteString(out, layer.name);
    WritePod(out, static_cast<int32_t>(layer.image));
    WritePod(out, static_cast<int32_t>(layer.maskImage));
    WritePod(out, layer.opacity);
    WritePod(out, static_cast<int32_t>(layer.blend));
    const uint8_t visible = layer.visible ? 1 : 0;
    const uint8_t invert = layer.maskInvert ? 1 : 0;
    WritePod(out, visible);
    WritePod(out, invert);
    WritePod(out, layer.maskStrength);
  }
}

bool ReadMaterialTail(std::istream& in, Material& material, uint32_t version) {
  int32_t baseImage = -1;
  int32_t normalImage = -1;
  int32_t mrImage = -1;
  int32_t occlusionImage = -1;
  int32_t mapMode = 0;
  uint8_t useNodes = 0;
  if (!ReadPod(in, material.emissive.x) || !ReadPod(in, material.emissive.y) || !ReadPod(in, material.emissive.z)) {
    return false;
  }
  if (!ReadPod(in, material.emissionStrength) || !ReadPod(in, material.opacity)) return false;
  if (!ReadPod(in, baseImage) || !ReadPod(in, normalImage) || !ReadPod(in, mrImage)) return false;
  material.baseColorImage = static_cast<int>(baseImage);
  material.normalImage = static_cast<int>(normalImage);
  material.metallicRoughnessImage = static_cast<int>(mrImage);
  material.emissive = {Clamp(material.emissive.x, 0.0f, 1.0f), Clamp(material.emissive.y, 0.0f, 1.0f),
                       Clamp(material.emissive.z, 0.0f, 1.0f)};
  material.emissionStrength = std::isfinite(material.emissionStrength) ? Clamp(material.emissionStrength, 0.0f, 20.0f) : 0.0f;
  material.opacity = std::isfinite(material.opacity) ? Clamp(material.opacity, 0.0f, 1.0f) : 1.0f;
  if (!ReadPod(in, occlusionImage) || !ReadPod(in, material.normalStrength) || !ReadPod(in, material.occlusionStrength)) {
    return false;
  }
  if (!ReadPod(in, mapMode) || !ReadPod(in, material.scaleU) || !ReadPod(in, material.scaleV) ||
      !ReadPod(in, material.offsetU) || !ReadPod(in, material.offsetV) || !ReadPod(in, material.rotation)) {
    return false;
  }
  if (!ReadPod(in, useNodes)) return false;
  material.occlusionImage = static_cast<int>(occlusionImage);
  material.mapMode = ClampInt(static_cast<int>(mapMode), 0, 4);
  material.normalStrength = std::isfinite(material.normalStrength) ? Clamp(material.normalStrength, 0.0f, 4.0f) : 1.0f;
  material.occlusionStrength =
      std::isfinite(material.occlusionStrength) ? Clamp(material.occlusionStrength, 0.0f, 1.0f) : 1.0f;
  material.scaleU = std::isfinite(material.scaleU) ? Clamp(material.scaleU, -64.0f, 64.0f) : 1.0f;
  material.scaleV = std::isfinite(material.scaleV) ? Clamp(material.scaleV, -64.0f, 64.0f) : 1.0f;
  material.offsetU = std::isfinite(material.offsetU) ? Clamp(material.offsetU, -64.0f, 64.0f) : 0.0f;
  material.offsetV = std::isfinite(material.offsetV) ? Clamp(material.offsetV, -64.0f, 64.0f) : 0.0f;
  material.rotation = std::isfinite(material.rotation) ? Clamp(material.rotation, -64.0f, 64.0f) : 0.0f;
  material.useNodes = useNodes != 0;
  uint32_t nodeCount = 0;
  if (!ReadPod(in, nodeCount) || nodeCount > 256) return false;
  material.nodes.resize(nodeCount);
  for (MaterialNode& node : material.nodes) {
    int32_t id = 0;
    uint32_t type = 0;
    if (!ReadPod(in, id) || !ReadPod(in, type) || type > static_cast<uint32_t>(kMaxMaterialNodeType)) return false;
    node.id = id;
    node.type = static_cast<MaterialNodeType>(type);
    if (!ReadPod(in, node.x) || !ReadPod(in, node.y)) return false;
    node.x = std::isfinite(node.x) ? Clamp(node.x, 0.0f, 4000.0f) : 0.0f;
    node.y = std::isfinite(node.y) ? Clamp(node.y, 0.0f, 4000.0f) : 0.0f;
    for (float& p : node.params) {
      if (!ReadPod(in, p)) return false;
      if (!std::isfinite(p)) p = 0.0f;
    }
    if (!ReadPod(in, node.colorA.x) || !ReadPod(in, node.colorA.y) || !ReadPod(in, node.colorA.z) ||
        !ReadPod(in, node.colorB.x) || !ReadPod(in, node.colorB.y) || !ReadPod(in, node.colorB.z)) {
      return false;
    }
    float* colors[6] = {&node.colorA.x, &node.colorA.y, &node.colorA.z, &node.colorB.x, &node.colorB.y, &node.colorB.z};
    for (float* c : colors) {
      if (!std::isfinite(*c)) *c = 0.0f;
    }
  }
  uint32_t linkCount = 0;
  if (!ReadPod(in, linkCount) || linkCount > 1024) return false;
  material.links.resize(linkCount);
  for (MaterialLink& link : material.links) {
    int32_t fromNode = -1;
    int32_t fromSocket = 0;
    int32_t toNode = -1;
    int32_t toSocket = 0;
    if (!ReadPod(in, fromNode) || !ReadPod(in, fromSocket) || !ReadPod(in, toNode) || !ReadPod(in, toSocket)) {
      return false;
    }
    link = {static_cast<int>(fromNode), static_cast<int>(fromSocket), static_cast<int>(toNode),
            static_cast<int>(toSocket)};
  }
  if (version >= 8) {
    int32_t activePaintLayer = -1;
    int32_t paintBaseImage = -1;
    if (!ReadPod(in, activePaintLayer) || !ReadPod(in, material.paintBaseColor.x) ||
        !ReadPod(in, material.paintBaseColor.y) || !ReadPod(in, material.paintBaseColor.z) ||
        !ReadPod(in, paintBaseImage)) {
      return false;
    }
    material.activePaintLayer = activePaintLayer;
    material.paintBaseImage = static_cast<int>(paintBaseImage);
    for (float* c : {&material.paintBaseColor.x, &material.paintBaseColor.y, &material.paintBaseColor.z}) {
      if (!std::isfinite(*c)) *c = 0.0f;
      *c = Clamp(*c, 0.0f, 1.0f);
    }
    uint32_t layerCount = 0;
    if (!ReadPod(in, layerCount) || layerCount > 256) return false;
    material.paintLayers.resize(layerCount);
    for (PaintLayer& layer : material.paintLayers) {
      int32_t image = -1;
      int32_t mask = -1;
      int32_t blend = 0;
      uint8_t visible = 1;
      uint8_t invert = 0;
      if (!ReadString(in, layer.name)) return false;
      if (!ReadPod(in, image) || !ReadPod(in, mask) || !ReadPod(in, layer.opacity) || !ReadPod(in, blend) ||
          !ReadPod(in, visible) || !ReadPod(in, invert) || !ReadPod(in, layer.maskStrength)) {
        return false;
      }
      layer.image = static_cast<int>(image);
      layer.maskImage = static_cast<int>(mask);
      layer.opacity = std::isfinite(layer.opacity) ? Clamp(layer.opacity, 0.0f, 1.0f) : 1.0f;
      layer.blend = ClampInt(static_cast<int>(blend), 0, 7);
      layer.visible = visible != 0;
      layer.maskInvert = invert != 0;
      layer.maskStrength = std::isfinite(layer.maskStrength) ? Clamp(layer.maskStrength, 0.0f, 1.0f) : 1.0f;
    }
    if (material.paintLayers.empty()) {
      material.activePaintLayer = -1;
    } else {
      material.activePaintLayer =
          ClampInt(material.activePaintLayer, -1, static_cast<int>(material.paintLayers.size()) - 1);
    }
  }
  (void)version;
  return true;
}

void WriteMaterial(std::ostream& out, const Material& material) {
  WritePod(out, material.color.x);
  WritePod(out, material.color.y);
  WritePod(out, material.color.z);
  WritePod(out, material.roughness);
  WritePod(out, material.metalness);
  WriteMaterialTail(out, material);
}

bool ReadMaterial(std::istream& in, Material& material, uint32_t version) {
  if (!ReadPod(in, material.color.x) || !ReadPod(in, material.color.y) || !ReadPod(in, material.color.z)) return false;
  if (!ReadPod(in, material.roughness) || !ReadPod(in, material.metalness)) return false;
  if (version >= 7) return ReadMaterialTail(in, material, version);
  // Version 4 to 6 extra material layout.
  if (!ReadPod(in, material.emissive.x) || !ReadPod(in, material.emissive.y) || !ReadPod(in, material.emissive.z)) {
    return false;
  }
  if (!ReadPod(in, material.emissionStrength) || !ReadPod(in, material.opacity)) return false;
  int32_t baseImage = -1;
  int32_t normalImage = -1;
  int32_t mrImage = -1;
  if (!ReadPod(in, baseImage) || !ReadPod(in, normalImage) || !ReadPod(in, mrImage)) return false;
  material.baseColorImage = static_cast<int>(baseImage);
  material.normalImage = static_cast<int>(normalImage);
  material.metallicRoughnessImage = static_cast<int>(mrImage);
  return true;
}

}  // namespace

// Decomposes an affine matrix into position, rotation and scale so root
// transforms can carry the import normalization without baking vertices.
void DecomposeMatrixToObject(const Mat4& m, Object& object) {
  Vec3 c0{m.m[0], m.m[1], m.m[2]};
  Vec3 c1{m.m[4], m.m[5], m.m[6]};
  Vec3 c2{m.m[8], m.m[9], m.m[10]};
  Vec3 scale{Length(c0), Length(c1), Length(c2)};
  if (scale.x < 1.0e-8f) scale.x = 1.0f;
  if (scale.y < 1.0e-8f) scale.y = 1.0f;
  if (scale.z < 1.0e-8f) scale.z = 1.0f;
  if (Dot(Cross(c0, c1), c2) < 0.0f) scale.x = -scale.x;
  Vec3 r0{c0.x / scale.x, c0.y / scale.x, c0.z / scale.x};
  Vec3 r1{c1.x / scale.y, c1.y / scale.y, c1.z / scale.y};
  Vec3 r2{c2.x / scale.z, c2.y / scale.z, c2.z / scale.z};
  const float r00 = r0.x, r10 = r0.y, r20 = r0.z;
  const float r01 = r1.x, r11 = r1.y, r21 = r1.z;
  const float r02 = r2.x, r12 = r2.y, r22 = r2.z;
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
  object.position = {m.m[12], m.m[13], m.m[14]};
  object.rotation = QuatNormalize(q);
  object.scale = scale;
}

// Centers imported geometry on X/Z, rests it on the grid and scales it to fit a
// 2 unit box by adjusting the root transforms, preserving every local transform
// and child hierarchy inside the imported tree.
void NormalizeImportedObjects(const std::vector<Object*>& objects, const std::vector<Object>& allObjects,
                              float targetSize = 2.0f) {
  if (objects.empty()) return;
  bool any = false;
  Vec3 mn{0.0f, 0.0f, 0.0f};
  Vec3 mx{0.0f, 0.0f, 0.0f};
  for (const Object* o : objects) {
    if (!o) continue;
    const Mat4 world = ObjectWorldMatrix(*o, allObjects);
    std::vector<Vec3> points;
    points.reserve(o->mesh.positions.size() + (o->isArmature ? o->armature.bones.size() * 2 : 0));
    points.insert(points.end(), o->mesh.positions.begin(), o->mesh.positions.end());
    if (o->isArmature) {
      for (const Bone& bone : o->armature.bones) {
        points.push_back(bone.head);
        points.push_back(bone.tail);
      }
    }
    if (points.empty()) continue;
    for (const Vec3& p : points) {
      const Vec4 wp = Mat4MulVec4(world, {p.x, p.y, p.z, 1.0f});
      const Vec3 v{wp.x, wp.y, wp.z};
      if (!any) {
        mn = v;
        mx = v;
        any = true;
      } else {
        mn = MinVec(mn, v);
        mx = MaxVec(mx, v);
      }
    }
  }
  if (!any) return;
  const Vec3 size = mx - mn;
  const float maxDim = std::max(size.x, std::max(size.y, size.z));
  if (maxDim < 1.0e-6f) return;
  const float scale = targetSize / maxDim;
  const Vec3 offset{(mn.x + mx.x) * 0.5f, mn.y, (mn.z + mx.z) * 0.5f};
  Mat4 normalize;
  normalize.m[0] = scale;
  normalize.m[5] = scale;
  normalize.m[10] = scale;
  normalize.m[12] = -offset.x * scale;
  normalize.m[13] = -offset.y * scale;
  normalize.m[14] = -offset.z * scale;
  // Only roots receive the normalization transform; children keep their local
  // transforms and follow their parents.
  std::vector<bool> isChild(allObjects.size(), false);
  for (const Object* o : objects) {
    if (!o) continue;
    const size_t idx = static_cast<size_t>(o - allObjects.data());
    if (idx < isChild.size() && o->parent >= 0 && o->parent < static_cast<int>(allObjects.size())) {
      isChild[idx] = true;
    }
  }
  for (Object* o : objects) {
    if (!o) continue;
    const size_t idx = static_cast<size_t>(o - allObjects.data());
    if (idx < isChild.size() && isChild[idx]) continue;
    const Mat4 local = ObjectLocalMatrix(*o);
    DecomposeMatrixToObject(Mat4Multiply(normalize, local), *o);
  }
}

bool WriteProjectFile(const Document& doc, const std::string& path) {
  for (const Object& object : doc.state.objects) {
    const ArmatureBinding& binding = object.armatureBindingData;
    if (binding.armatureIndex < 0) continue;
    if (binding.armatureIndex >= static_cast<int>(doc.state.objects.size()) ||
        object.armatureBinding != binding.armatureIndex ||
        !doc.state.objects[static_cast<size_t>(binding.armatureIndex)].isArmature ||
        binding.skinJointOrder.empty() || binding.skinJointOrder.size() != binding.inverseBind.size() ||
        binding.skinJointOrder.size() > 4096) return false;
    const Object& armature = doc.state.objects[static_cast<size_t>(binding.armatureIndex)];
    for (int boneIndex : binding.skinJointOrder) {
      if (boneIndex < 0 || boneIndex >= static_cast<int>(armature.armature.bones.size())) return false;
    }
    for (float value : binding.meshBindWorld.m) if (!std::isfinite(value)) return false;
    for (const Mat4& matrix : binding.inverseBind) {
      for (float value : matrix.m) if (!std::isfinite(value)) return false;
    }
  }
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  if (!out) return false;
  out.write(kProjectMagic, sizeof(kProjectMagic));
  WritePod(out, kProjectVersion);
  WriteString(out, doc.name);
  const uint32_t objectCount = static_cast<uint32_t>(doc.state.objects.size());
  WritePod(out, objectCount);
  for (const Object& object : doc.state.objects) {
    WriteString(out, object.name);
    WriteString(out, object.textValue);
    WritePod(out, object.textSize);
    WritePod(out, object.armatureBinding);
    const uint8_t isText = object.isText ? 1 : 0;
    WritePod(out, isText);
    const uint8_t isArmature = object.isArmature ? 1 : 0;
    WritePod(out, isArmature);
    const uint8_t poseMode = object.armature.poseMode ? 1 : 0;
    WritePod(out, poseMode);
    WritePod(out, object.armature.currentFrame);
    WritePod(out, object.armature.frameStart);
    WritePod(out, object.armature.frameEnd);
    WritePod(out, object.armature.fps);
    const uint32_t boneCount = static_cast<uint32_t>(object.armature.bones.size());
    WritePod(out, boneCount);
    for (const Bone& bone : object.armature.bones) {
      WriteString(out, bone.name);
      WritePod(out, bone.head.x); WritePod(out, bone.head.y); WritePod(out, bone.head.z);
      WritePod(out, bone.tail.x); WritePod(out, bone.tail.y); WritePod(out, bone.tail.z);
      WritePod(out, bone.rotation.x); WritePod(out, bone.rotation.y); WritePod(out, bone.rotation.z);
      WritePod(out, bone.scale.x); WritePod(out, bone.scale.y); WritePod(out, bone.scale.z);
      WritePod(out, bone.parent);
      const uint8_t connected = bone.connected ? 1 : 0;
      WritePod(out, connected);
      const uint8_t hasSkinMatrices = bone.hasSkinMatrices ? 1 : 0;
      WritePod(out, hasSkinMatrices);
      for (float value : bone.bindMatrix.m) WritePod(out, value);
      for (float value : bone.localBindMatrix.m) WritePod(out, value);
      for (float value : bone.inverseBindMatrix.m) WritePod(out, value);
      WritePod(out, bone.localPosition.x); WritePod(out, bone.localPosition.y); WritePod(out, bone.localPosition.z);
      WritePod(out, bone.localRotation.x); WritePod(out, bone.localRotation.y);
      WritePod(out, bone.localRotation.z); WritePod(out, bone.localRotation.w);
      WritePod(out, bone.localScale.x); WritePod(out, bone.localScale.y); WritePod(out, bone.localScale.z);
      WritePod(out, bone.nodeIndex);
    }
    const uint32_t animationCount = static_cast<uint32_t>(object.armature.animation.size());
    WritePod(out, animationCount);
    for (const auto& keys : object.armature.animation) {
      const uint32_t keyCount = static_cast<uint32_t>(keys.size());
      WritePod(out, keyCount);
      for (const BoneKeyframe& key : keys) {
        WritePod(out, key.frame);
        WritePod(out, key.rotation.x); WritePod(out, key.rotation.y); WritePod(out, key.rotation.z);
        WritePod(out, key.position.x); WritePod(out, key.position.y); WritePod(out, key.position.z);
        WritePod(out, key.scale.x); WritePod(out, key.scale.y); WritePod(out, key.scale.z);
        const uint8_t hasQuaternion = key.hasQuaternion ? 1 : 0;
        WritePod(out, hasQuaternion);
        WritePod(out, key.rotationQuat.x); WritePod(out, key.rotationQuat.y);
        WritePod(out, key.rotationQuat.z); WritePod(out, key.rotationQuat.w);
      }
    }
    const uint32_t nodeCount = static_cast<uint32_t>(object.armature.nodes.size());
    WritePod(out, nodeCount);
    for (const RigNode& node : object.armature.nodes) {
      WriteString(out, node.name);
      WritePod(out, node.parent);
      WritePod(out, node.translation.x); WritePod(out, node.translation.y); WritePod(out, node.translation.z);
      WritePod(out, node.rotation.x); WritePod(out, node.rotation.y); WritePod(out, node.rotation.z); WritePod(out, node.rotation.w);
      WritePod(out, node.scale.x); WritePod(out, node.scale.y); WritePod(out, node.scale.z);
      WritePod(out, node.jointIndex); WritePod(out, node.objectIndex);
    }
    const uint32_t actionCount = static_cast<uint32_t>(object.armature.actions.size());
    WritePod(out, actionCount);
    for (const AnimationAction& action : object.armature.actions) {
      WriteString(out, action.name);
      WritePod(out, action.frameStart); WritePod(out, action.frameEnd); WritePod(out, action.fps);
      const uint32_t trackCount = static_cast<uint32_t>(action.tracks.size());
      WritePod(out, trackCount);
      for (const AnimationTrack& track : action.tracks) {
        WritePod(out, track.nodeIndex);
        const uint8_t path = static_cast<uint8_t>(track.path);
        const uint8_t interpolation = static_cast<uint8_t>(track.interpolation);
        WritePod(out, path); WritePod(out, interpolation);
        const uint32_t keyCount = static_cast<uint32_t>(track.keys.size());
        WritePod(out, keyCount);
        for (const AnimationKey& key : track.keys) {
          WritePod(out, key.frame);
          WritePod(out, key.vector.x); WritePod(out, key.vector.y); WritePod(out, key.vector.z);
          WritePod(out, key.quaternion.x); WritePod(out, key.quaternion.y); WritePod(out, key.quaternion.z); WritePod(out, key.quaternion.w);
          const uint32_t weightCount = static_cast<uint32_t>(key.weights.size());
          WritePod(out, weightCount);
          for (float weight : key.weights) WritePod(out, weight);
        }
      }
    }
    WritePod(out, object.armature.activeAction);
    const uint8_t isCurve = object.isCurve ? 1 : 0;
    WritePod(out, isCurve);
    const uint8_t curveClosed = object.curve.closed ? 1 : 0;
    WritePod(out, curveClosed);
    WritePod(out, object.curve.renderResolution);
    WritePod(out, object.curve.viewportResolution);
    const uint32_t curvePointCount = static_cast<uint32_t>(object.curve.points.size());
    WritePod(out, curvePointCount);
    for (const CurvePoint& point : object.curve.points) {
      WritePod(out, point.position.x); WritePod(out, point.position.y); WritePod(out, point.position.z);
      WritePod(out, point.handleLeft.x); WritePod(out, point.handleLeft.y); WritePod(out, point.handleLeft.z);
      WritePod(out, point.handleRight.x); WritePod(out, point.handleRight.y); WritePod(out, point.handleRight.z);
      const uint8_t freeHandles = point.handleFree ? 1 : 0;
      WritePod(out, freeHandles);
    }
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
    const int32_t parent = static_cast<int32_t>(object.parent);
    WritePod(out, parent);
    const uint32_t collection = static_cast<uint32_t>(std::max(0, object.collection));
    WritePod(out, collection);
    const uint32_t activeSlot = static_cast<uint32_t>(std::max(0, object.activeMaterialSlot));
    WritePod(out, activeSlot);
    const uint32_t extraCount = static_cast<uint32_t>(object.extraMaterials.size());
    WritePod(out, extraCount);
    for (const Material& extra : object.extraMaterials) WriteMaterial(out, extra);
    const auto writeCornerVec2 = [&](const std::vector<Vec2>& layer) {
      const uint32_t count = static_cast<uint32_t>(layer.size());
      WritePod(out, count);
      for (const Vec2& value : layer) {
        WritePod(out, value.x);
        WritePod(out, value.y);
      }
    };
    const auto writeCornerVec4 = [&](const std::vector<Vec4>& layer) {
      const uint32_t count = static_cast<uint32_t>(layer.size());
      WritePod(out, count);
      for (const Vec4& value : layer) {
        WritePod(out, value.x);
        WritePod(out, value.y);
        WritePod(out, value.z);
        WritePod(out, value.w);
      }
    };
    const auto writeCornerVec3 = [&](const std::vector<Vec3>& layer) {
      const uint32_t count = static_cast<uint32_t>(layer.size());
      WritePod(out, count);
      for (const Vec3& value : layer) {
        WritePod(out, value.x);
        WritePod(out, value.y);
        WritePod(out, value.z);
      }
    };
    writeCornerVec2(object.mesh.cornerUV);
    writeCornerVec4(object.mesh.cornerColor);
    writeCornerVec3(object.mesh.cornerNormal);
    const uint32_t uvLayerCount = static_cast<uint32_t>(object.mesh.uvLayers.size());
    WritePod(out, uvLayerCount);
    for (const UVLayer& layer : object.mesh.uvLayers) {
      WriteString(out, layer.name);
      writeCornerVec2(layer.uv);
    }
    const int32_t activeUVLayer = static_cast<int32_t>(object.mesh.activeUVLayer);
    WritePod(out, activeUVLayer);
    const uint32_t faceMaterialCount = static_cast<uint32_t>(object.mesh.faceMaterial.size());
    WritePod(out, faceMaterialCount);
    for (uint16_t slot : object.mesh.faceMaterial) WritePod(out, slot);
    const uint32_t edgeCount = static_cast<uint32_t>(object.mesh.edgeAttributes.size());
    WritePod(out, edgeCount);
    for (const EdgeAttribute& attr : object.mesh.edgeAttributes) {
      WritePod(out, attr.key);
      WritePod(out, attr.flags);
      WritePod(out, attr.crease);
      WritePod(out, attr.bevelWeight);
    }
    const uint32_t groupCount = static_cast<uint32_t>(object.mesh.vertexGroups.size());
    WritePod(out, groupCount);
    for (const VertexGroup& group : object.mesh.vertexGroups) {
      WriteString(out, group.name);
      const uint32_t weightCount = static_cast<uint32_t>(group.weights.size());
      WritePod(out, weightCount);
      for (float weight : group.weights) WritePod(out, weight);
    }
    WriteMaterialTail(out, object.material);
    const uint32_t morphCount = static_cast<uint32_t>(object.mesh.morphTargets.size());
    WritePod(out, morphCount);
    for (const MorphTarget& target : object.mesh.morphTargets) {
      WriteString(out, target.name);
      const uint32_t positionCount = static_cast<uint32_t>(target.positionDeltas.size());
      WritePod(out, positionCount);
      for (const Vec3& delta : target.positionDeltas) { WritePod(out, delta.x); WritePod(out, delta.y); WritePod(out, delta.z); }
      const uint32_t normalCount = static_cast<uint32_t>(target.normalDeltas.size());
      WritePod(out, normalCount);
      for (const Vec3& delta : target.normalDeltas) { WritePod(out, delta.x); WritePod(out, delta.y); WritePod(out, delta.z); }
    }
    const uint32_t morphWeightCount = static_cast<uint32_t>(object.mesh.morphWeights.size());
    WritePod(out, morphWeightCount);
    for (float weight : object.mesh.morphWeights) WritePod(out, weight);
    const ArmatureBinding& binding = object.armatureBindingData;
    const uint8_t hasBinding = binding.armatureIndex >= 0 &&
                               binding.skinJointOrder.size() == binding.inverseBind.size() &&
                               !binding.skinJointOrder.empty() ? 1 : 0;
    WritePod(out, hasBinding);
    if (hasBinding) {
      WritePod(out, binding.armatureIndex);
      for (float value : binding.meshBindWorld.m) WritePod(out, value);
      const uint32_t jointCount = static_cast<uint32_t>(binding.skinJointOrder.size());
      WritePod(out, jointCount);
      for (size_t ji = 0; ji < binding.skinJointOrder.size(); ++ji) {
        WritePod(out, binding.skinJointOrder[ji]);
        for (float value : binding.inverseBind[ji].m) WritePod(out, value);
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
  WritePod(out, doc.state.sceneCamera.target.x);
  WritePod(out, doc.state.sceneCamera.target.y);
  WritePod(out, doc.state.sceneCamera.target.z);
  WritePod(out, doc.state.sceneCamera.yaw);
  WritePod(out, doc.state.sceneCamera.pitch);
  WritePod(out, doc.state.sceneCamera.distance);
  WritePod(out, doc.state.sceneCamera.fovDeg);
  const uint8_t sceneOrtho = doc.state.sceneCamera.ortho ? 1 : 0;
  WritePod(out, sceneOrtho);
  const int32_t activeLight = static_cast<int32_t>(doc.state.activeLight);
  WritePod(out, activeLight);
  const uint32_t lightCount = static_cast<uint32_t>(doc.state.lights.size());
  WritePod(out, lightCount);
  for (const Light& light : doc.state.lights) {
    WriteString(out, light.name);
    const uint32_t type = static_cast<uint32_t>(light.type);
    WritePod(out, type);
    WritePod(out, light.position.x);
    WritePod(out, light.position.y);
    WritePod(out, light.position.z);
    WritePod(out, light.direction.x);
    WritePod(out, light.direction.y);
    WritePod(out, light.direction.z);
    WritePod(out, light.color.x);
    WritePod(out, light.color.y);
    WritePod(out, light.color.z);
    WritePod(out, light.intensity);
    WritePod(out, light.range);
    WritePod(out, light.spotAngle);
    WritePod(out, light.areaSizeX);
    WritePod(out, light.areaSizeY);
    const uint8_t visible = light.visible ? 1 : 0;
    WritePod(out, visible);
  }
  const uint32_t collectionCount = static_cast<uint32_t>(doc.state.collections.size());
  WritePod(out, collectionCount);
  for (const Collection& collection : doc.state.collections) {
    WriteString(out, collection.name);
    const uint8_t collectionVisible = collection.visible ? 1 : 0;
    WritePod(out, collectionVisible);
  }
  const uint32_t imageCount = static_cast<uint32_t>(doc.state.images.size());
  WritePod(out, imageCount);
  for (const ImageAsset& image : doc.state.images) {
    WriteString(out, image.name);
    WriteString(out, image.mime);
    const uint32_t byteCount = static_cast<uint32_t>(image.bytes.size());
    WritePod(out, byteCount);
    if (byteCount > 0) out.write(reinterpret_cast<const char*>(image.bytes.data()), byteCount);
  }
  const uint32_t presetCount = static_cast<uint32_t>(doc.modifierPresets.size());
  WritePod(out, presetCount);
  for (const ModifierPreset& preset : doc.modifierPresets) {
    WriteString(out, preset.name);
    const uint32_t stackSize = static_cast<uint32_t>(preset.stack.size());
    WritePod(out, stackSize);
    for (const Modifier& modifier : preset.stack) {
      const uint32_t type = static_cast<uint32_t>(modifier.type);
      WritePod(out, type);
      const uint8_t enabled = modifier.enabled ? 1 : 0;
      WritePod(out, enabled);
      for (float p : modifier.params) WritePod(out, p);
    }
  }
  return static_cast<bool>(out);
}

bool ReadProjectFile(Document& doc, const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return false;
  char magic[8] = {};
  in.read(magic, sizeof(magic));
  if (!in || std::memcmp(magic, kProjectMagic, sizeof(kProjectMagic)) != 0) return false;
  uint32_t version = 0;
  if (!ReadPod(in, version) || version < 1 || version > kProjectVersion) return false;
  DocumentState st;
  std::string docName;
  Camera cam;
  if (!ReadString(in, docName)) return false;
  uint32_t objectCount = 0;
  if (!ReadPod(in, objectCount)) return false;
  if (objectCount > 0 && !doc.CheckMemoryBudget(static_cast<size_t>(objectCount) * 1024ull, "abrir o projeto")) return false;
  st.objects.reserve(objectCount);
  for (uint32_t oi = 0; oi < objectCount; ++oi) {
    Object object;
    if (!ReadString(in, object.name)) return false;
    uint8_t isCurve = 0;
    uint8_t curveClosed = 0;
    if (version >= 9) {
      uint8_t isText = 0;
      uint8_t isArmature = 0;
      uint8_t poseMode = 0;
      if (!ReadString(in, object.textValue) || !ReadPod(in, object.textSize) ||
          (version >= 10 && !ReadPod(in, object.armatureBinding)) || !ReadPod(in, isText)) return false;
      uint32_t boneCount = 0;
      if (version >= 10 && (!ReadPod(in, isArmature) || !ReadPod(in, poseMode) ||
                            !ReadPod(in, object.armature.currentFrame) || !ReadPod(in, object.armature.frameStart) ||
                            !ReadPod(in, object.armature.frameEnd) || !ReadPod(in, object.armature.fps) ||
                            !ReadPod(in, boneCount))) return false;
      object.isText = isText != 0;
      object.isArmature = isArmature != 0;
      object.armature.poseMode = poseMode != 0;
      if (version >= 10) {
        if (boneCount > 10000) return false;
        object.armature.bones.resize(boneCount);
        for (Bone& bone : object.armature.bones) {
          uint8_t connected = 0;
          if (!ReadString(in, bone.name) || !ReadPod(in, bone.head.x) || !ReadPod(in, bone.head.y) || !ReadPod(in, bone.head.z) ||
              !ReadPod(in, bone.tail.x) || !ReadPod(in, bone.tail.y) || !ReadPod(in, bone.tail.z) ||
              !ReadPod(in, bone.rotation.x) || !ReadPod(in, bone.rotation.y) || !ReadPod(in, bone.rotation.z) ||
              !ReadPod(in, bone.scale.x) || !ReadPod(in, bone.scale.y) || !ReadPod(in, bone.scale.z) ||
              !ReadPod(in, bone.parent) || !ReadPod(in, connected)) return false;
           bone.connected = connected != 0;
           if (version >= 11) {
             uint8_t hasSkinMatrices = 0;
             if (!ReadPod(in, hasSkinMatrices)) return false;
             bone.hasSkinMatrices = hasSkinMatrices != 0;
             for (float& value : bone.bindMatrix.m) if (!ReadPod(in, value)) return false;
             for (float& value : bone.localBindMatrix.m) if (!ReadPod(in, value)) return false;
             for (float& value : bone.inverseBindMatrix.m) if (!ReadPod(in, value)) return false;
              if (!ReadPod(in, bone.localPosition.x) || !ReadPod(in, bone.localPosition.y) || !ReadPod(in, bone.localPosition.z) ||
                  !ReadPod(in, bone.localRotation.x) || !ReadPod(in, bone.localRotation.y) ||
                  !ReadPod(in, bone.localRotation.z) || !ReadPod(in, bone.localRotation.w) ||
                  !ReadPod(in, bone.localScale.x) || !ReadPod(in, bone.localScale.y) || !ReadPod(in, bone.localScale.z)) return false;
              if (version >= 12 && !ReadPod(in, bone.nodeIndex)) return false;
            }
        }
        uint32_t animationCount = 0;
        if (!ReadPod(in, animationCount) || animationCount > 10000) return false;
        object.armature.animation.resize(animationCount);
         for (auto& keys : object.armature.animation) {
          uint32_t keyCount = 0;
          if (!ReadPod(in, keyCount) || keyCount > 100000) return false;
          keys.resize(keyCount);
          for (BoneKeyframe& key : keys) {
             if (!ReadPod(in, key.frame) || !ReadPod(in, key.rotation.x) || !ReadPod(in, key.rotation.y) ||
                 !ReadPod(in, key.rotation.z) || !ReadPod(in, key.position.x) || !ReadPod(in, key.position.y) ||
                 !ReadPod(in, key.position.z) || !ReadPod(in, key.scale.x) || !ReadPod(in, key.scale.y) ||
                 !ReadPod(in, key.scale.z)) return false;
             if (version >= 11) {
               uint8_t hasQuaternion = 0;
               if (!ReadPod(in, hasQuaternion) || !ReadPod(in, key.rotationQuat.x) || !ReadPod(in, key.rotationQuat.y) ||
                   !ReadPod(in, key.rotationQuat.z) || !ReadPod(in, key.rotationQuat.w)) return false;
               key.hasQuaternion = hasQuaternion != 0;
            }
          }
          }
         if (version >= 12) {
           uint32_t nodeCount = 0;
           if (!ReadPod(in, nodeCount) || nodeCount > 8192) return false;
           object.armature.nodes.resize(nodeCount);
           for (RigNode& node : object.armature.nodes) {
             if (!ReadString(in, node.name) || !ReadPod(in, node.parent) ||
                 !ReadPod(in, node.translation.x) || !ReadPod(in, node.translation.y) || !ReadPod(in, node.translation.z) ||
                 !ReadPod(in, node.rotation.x) || !ReadPod(in, node.rotation.y) || !ReadPod(in, node.rotation.z) || !ReadPod(in, node.rotation.w) ||
                 !ReadPod(in, node.scale.x) || !ReadPod(in, node.scale.y) || !ReadPod(in, node.scale.z) ||
                 !ReadPod(in, node.jointIndex) || !ReadPod(in, node.objectIndex)) return false;
             if (node.parent < -1 || node.parent >= static_cast<int>(nodeCount) || node.jointIndex < -1 ||
                 node.jointIndex >= static_cast<int>(boneCount) || node.objectIndex < -1 || node.objectIndex >= static_cast<int>(objectCount) ||
                 !std::isfinite(node.translation.x) || !std::isfinite(node.translation.y) || !std::isfinite(node.translation.z) ||
                 !std::isfinite(node.rotation.x) || !std::isfinite(node.rotation.y) || !std::isfinite(node.rotation.z) || !std::isfinite(node.rotation.w) ||
                 !std::isfinite(node.scale.x) || !std::isfinite(node.scale.y) || !std::isfinite(node.scale.z)) return false;
           }
           uint32_t actionCount = 0;
           if (!ReadPod(in, actionCount) || actionCount > 1024) return false;
           object.armature.actions.resize(actionCount);
           size_t totalKeys = 0;
           for (AnimationAction& action : object.armature.actions) {
             if (!ReadString(in, action.name) || !ReadPod(in, action.frameStart) || !ReadPod(in, action.frameEnd) || !ReadPod(in, action.fps) ||
                 action.frameStart < 1 || action.frameEnd < action.frameStart || action.frameEnd > 1000000 ||
                 !std::isfinite(action.fps) || action.fps < 1.0f || action.fps > 120.0f) return false;
             uint32_t trackCount = 0;
             if (!ReadPod(in, trackCount) || trackCount > 32768) return false;
             action.tracks.resize(trackCount);
             for (AnimationTrack& track : action.tracks) {
               uint8_t path = 0, interpolation = 0;
               uint32_t keyCount = 0;
               if (!ReadPod(in, track.nodeIndex) || !ReadPod(in, path) || !ReadPod(in, interpolation) || !ReadPod(in, keyCount) ||
                   track.nodeIndex < 0 || track.nodeIndex >= static_cast<int>(nodeCount) || path > static_cast<uint8_t>(AnimationPath::Weights) ||
                   interpolation > static_cast<uint8_t>(AnimationInterpolation::Step) || keyCount > 100000 ||
                   totalKeys > 1000000 - keyCount) return false;
               totalKeys += keyCount;
               track.path = static_cast<AnimationPath>(path);
               track.interpolation = static_cast<AnimationInterpolation>(interpolation);
               track.keys.resize(keyCount);
               int previousFrame = 0;
               for (AnimationKey& key : track.keys) {
                 uint32_t weightCount = 0;
                 if (!ReadPod(in, key.frame) || !ReadPod(in, key.vector.x) || !ReadPod(in, key.vector.y) || !ReadPod(in, key.vector.z) ||
                     !ReadPod(in, key.quaternion.x) || !ReadPod(in, key.quaternion.y) || !ReadPod(in, key.quaternion.z) || !ReadPod(in, key.quaternion.w) ||
                     !ReadPod(in, weightCount) || key.frame < 1 || key.frame > 1000000 || key.frame <= previousFrame || weightCount > 32 ||
                     (track.path == AnimationPath::Weights ? weightCount == 0 : weightCount != 0) ||
                     !std::isfinite(key.vector.x) || !std::isfinite(key.vector.y) || !std::isfinite(key.vector.z) ||
                     !std::isfinite(key.quaternion.x) || !std::isfinite(key.quaternion.y) || !std::isfinite(key.quaternion.z) || !std::isfinite(key.quaternion.w)) return false;
                 previousFrame = key.frame;
                 key.weights.resize(weightCount);
                 for (float& weight : key.weights) if (!ReadPod(in, weight) || !std::isfinite(weight)) return false;
                 if (track.path == AnimationPath::Rotation) {
                   const float norm = key.quaternion.x * key.quaternion.x + key.quaternion.y * key.quaternion.y +
                                      key.quaternion.z * key.quaternion.z + key.quaternion.w * key.quaternion.w;
                   if (norm < 1.0e-16f) return false;
                   key.quaternion = QuatNormalize(key.quaternion);
                 }
               }
             }
           }
           if (!ReadPod(in, object.armature.activeAction) || object.armature.activeAction < -1 ||
               object.armature.activeAction >= static_cast<int>(object.armature.actions.size())) return false;
           for (Bone& bone : object.armature.bones) {
             if (bone.nodeIndex < -1 || bone.nodeIndex >= static_cast<int>(nodeCount)) return false;
           }
         } else if (object.isArmature && !object.armature.bones.empty()) {
           object.armature.nodes.reserve(object.armature.bones.size());
           for (size_t bi = 0; bi < object.armature.bones.size(); ++bi) {
             Bone& bone = object.armature.bones[bi];
             bone.nodeIndex = static_cast<int>(bi);
             RigNode node;
             node.name = bone.name;
             node.parent = bone.parent >= 0 && bone.parent < static_cast<int>(bi) ? bone.parent : -1;
             node.jointIndex = static_cast<int>(bi);
             node.translation = bone.hasSkinMatrices ? bone.localPosition : bone.head;
             node.rotation = bone.hasSkinMatrices ? bone.localRotation : QuatFromEulerDegIO(bone.rotation);
             node.scale = bone.hasSkinMatrices ? bone.localScale : bone.scale;
             object.armature.nodes.push_back(std::move(node));
           }
           bool hasLegacyKeys = false;
           int lastKey = 1;
           for (const auto& keys : object.armature.animation) for (const BoneKeyframe& key : keys) {
             hasLegacyKeys = true;
             lastKey = std::max(lastKey, key.frame);
           }
           if (hasLegacyKeys) {
             AnimationAction action;
             action.name = "Action";
             action.frameStart = object.armature.frameStart >= 1 ? object.armature.frameStart : 1;
             action.frameEnd = object.armature.frameEnd >= action.frameStart ? object.armature.frameEnd : std::max(120, lastKey);
             action.fps = std::isfinite(object.armature.fps) && object.armature.fps >= 1.0f && object.armature.fps <= 120.0f
                              ? object.armature.fps : 24.0f;
             if (action.frameEnd < lastKey) action.frameEnd = lastKey;
             for (size_t bi = 0; bi < object.armature.animation.size() && bi < object.armature.bones.size(); ++bi) {
               const int nodeIndex = object.armature.bones[bi].nodeIndex;
               const auto& oldKeys = object.armature.animation[bi];
               if (oldKeys.empty()) continue;
               AnimationTrack translation{nodeIndex, AnimationPath::Translation, AnimationInterpolation::Linear, {}};
               AnimationTrack rotation{nodeIndex, AnimationPath::Rotation, AnimationInterpolation::Linear, {}};
               AnimationTrack scale{nodeIndex, AnimationPath::Scale, AnimationInterpolation::Linear, {}};
               for (const BoneKeyframe& old : oldKeys) {
                 AnimationKey kt; kt.frame = old.frame; kt.vector = old.position; translation.keys.push_back(kt);
                 AnimationKey kr; kr.frame = old.frame; kr.quaternion = old.hasQuaternion &&
                     std::isfinite(old.rotationQuat.x) && std::isfinite(old.rotationQuat.y) &&
                     std::isfinite(old.rotationQuat.z) && std::isfinite(old.rotationQuat.w) ? QuatNormalize(old.rotationQuat) :
                     QuatFromEulerDegIO(old.rotation); rotation.keys.push_back(kr);
                 AnimationKey ks; ks.frame = old.frame; ks.vector = old.scale; scale.keys.push_back(ks);
               }
               action.tracks.push_back(std::move(translation));
               action.tracks.push_back(std::move(rotation));
               action.tracks.push_back(std::move(scale));
             }
             object.armature.actions.push_back(std::move(action));
             object.armature.activeAction = 0;
           }
         }
       }
      if (!ReadPod(in, isCurve) || !ReadPod(in, curveClosed) || !ReadPod(in, object.curve.renderResolution) ||
          !ReadPod(in, object.curve.viewportResolution)) return false;
      object.isCurve = isCurve != 0;
      object.curve.closed = curveClosed != 0;
      uint32_t pointCount = 0;
      if (!ReadPod(in, pointCount) || pointCount > 100000) return false;
      object.curve.points.resize(pointCount);
      for (CurvePoint& point : object.curve.points) {
        uint8_t freeHandles = 0;
        if (!ReadPod(in, point.position.x) || !ReadPod(in, point.position.y) || !ReadPod(in, point.position.z) ||
            !ReadPod(in, point.handleLeft.x) || !ReadPod(in, point.handleLeft.y) || !ReadPod(in, point.handleLeft.z) ||
            !ReadPod(in, point.handleRight.x) || !ReadPod(in, point.handleRight.y) || !ReadPod(in, point.handleRight.z) ||
            !ReadPod(in, freeHandles)) return false;
        point.handleFree = freeHandles != 0;
      }
    }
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
      if (type > kMaxModifierType) return false;
      modifier.type = static_cast<ModifierType>(type);
      modifier.enabled = enabled != 0;
      for (float& p : modifier.params) {
        if (!ReadPod(in, p)) return false;
      }
    }
    uint32_t vertexCount = 0;
    if (!ReadPod(in, vertexCount)) return false;
    if (vertexCount > 0 && !doc.CheckMemoryBudget(static_cast<size_t>(vertexCount) * 16ull, "abrir o projeto")) return false;
    object.mesh.positions.resize(vertexCount);
    for (Vec3& p : object.mesh.positions) {
      if (!ReadPod(in, p.x) || !ReadPod(in, p.y) || !ReadPod(in, p.z)) return false;
    }
    uint32_t faceCount = 0;
    if (!ReadPod(in, faceCount)) return false;
    if (faceCount > 0 && !doc.CheckMemoryBudget(static_cast<size_t>(faceCount) * 32ull, "abrir o projeto")) return false;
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
    if (version >= 4) {
      int32_t parent = -1;
      uint32_t collection = 0;
      uint32_t activeSlot = 0;
      uint32_t extraCount = 0;
      if (!ReadPod(in, parent) || !ReadPod(in, collection) || !ReadPod(in, activeSlot) || !ReadPod(in, extraCount)) {
        return false;
      }
      object.parent = parent;
      object.collection = static_cast<int>(collection);
      object.activeMaterialSlot = static_cast<int>(activeSlot);
      if (extraCount > 0 && !doc.CheckMemoryBudget(static_cast<size_t>(extraCount) * 64ull, "abrir o projeto")) {
        return false;
      }
      object.extraMaterials.resize(extraCount);
      for (Material& extra : object.extraMaterials) {
        if (!ReadMaterial(in, extra, version)) return false;
      }
      const auto readCornerUV = [&]() -> bool {
        uint32_t count = 0;
        if (!ReadPod(in, count)) return false;
        if (count > 0 && !doc.CheckMemoryBudget(static_cast<size_t>(count) * sizeof(Vec2), "abrir o projeto")) return false;
        object.mesh.cornerUV.resize(count);
        for (Vec2& value : object.mesh.cornerUV) {
          if (!ReadPod(in, value.x) || !ReadPod(in, value.y)) return false;
        }
        return true;
      };
      const auto readCornerColor = [&]() -> bool {
        uint32_t count = 0;
        if (!ReadPod(in, count)) return false;
        if (count > 0 && !doc.CheckMemoryBudget(static_cast<size_t>(count) * sizeof(Vec4), "abrir o projeto")) return false;
        object.mesh.cornerColor.resize(count);
        for (Vec4& value : object.mesh.cornerColor) {
          if (!ReadPod(in, value.x) || !ReadPod(in, value.y) || !ReadPod(in, value.z) || !ReadPod(in, value.w)) {
            return false;
          }
        }
        return true;
      };
      const auto readCornerNormal = [&]() -> bool {
        uint32_t count = 0;
        if (!ReadPod(in, count)) return false;
        if (count > 0 && !doc.CheckMemoryBudget(static_cast<size_t>(count) * sizeof(Vec3), "abrir o projeto")) return false;
        object.mesh.cornerNormal.resize(count);
        for (Vec3& value : object.mesh.cornerNormal) {
          if (!ReadPod(in, value.x) || !ReadPod(in, value.y) || !ReadPod(in, value.z)) return false;
        }
        return true;
      };
      if (!readCornerUV() || !readCornerColor() || !readCornerNormal()) return false;
      if (version >= 6) {
        uint32_t uvLayerCount = 0;
        if (!ReadPod(in, uvLayerCount) || uvLayerCount > 64) return false;
        object.mesh.uvLayers.resize(uvLayerCount);
        for (UVLayer& layer : object.mesh.uvLayers) {
          if (!ReadString(in, layer.name)) return false;
          uint32_t count = 0;
          if (!ReadPod(in, count)) return false;
          if (count > 0 && !doc.CheckMemoryBudget(static_cast<size_t>(count) * sizeof(Vec2), "abrir o projeto")) {
            return false;
          }
          layer.uv.resize(count);
          for (Vec2& value : layer.uv) {
            if (!ReadPod(in, value.x) || !ReadPod(in, value.y)) return false;
          }
        }
        int32_t activeUVLayer = 0;
        if (!ReadPod(in, activeUVLayer)) return false;
        object.mesh.activeUVLayer =
            uvLayerCount == 0 ? 0 : ClampInt(activeUVLayer, 0, static_cast<int>(uvLayerCount) - 1);
      }
      uint32_t materialCount = 0;
      if (!ReadPod(in, materialCount)) return false;
      if (materialCount > 0 && !doc.CheckMemoryBudget(static_cast<size_t>(materialCount) * sizeof(uint16_t), "abrir o projeto")) {
        return false;
      }
      object.mesh.faceMaterial.resize(materialCount);
      for (uint16_t& slot : object.mesh.faceMaterial) {
        if (!ReadPod(in, slot)) return false;
      }
      uint32_t edgeCount = 0;
      if (!ReadPod(in, edgeCount)) return false;
      if (edgeCount > 0 && !doc.CheckMemoryBudget(static_cast<size_t>(edgeCount) * sizeof(EdgeAttribute), "abrir o projeto")) {
        return false;
      }
      object.mesh.edgeAttributes.resize(edgeCount);
      for (EdgeAttribute& attr : object.mesh.edgeAttributes) {
        if (!ReadPod(in, attr.key) || !ReadPod(in, attr.flags) || !ReadPod(in, attr.crease) || !ReadPod(in, attr.bevelWeight)) {
          return false;
        }
      }
      uint32_t groupCount = 0;
      if (!ReadPod(in, groupCount)) return false;
      if (groupCount > 0 && !doc.CheckMemoryBudget(static_cast<size_t>(groupCount) * 64ull, "abrir o projeto")) return false;
      object.mesh.vertexGroups.resize(groupCount);
      for (VertexGroup& group : object.mesh.vertexGroups) {
        if (!ReadString(in, group.name)) return false;
        uint32_t weightCount = 0;
        if (!ReadPod(in, weightCount)) return false;
        if (weightCount > 0 && !doc.CheckMemoryBudget(static_cast<size_t>(weightCount) * sizeof(float), "abrir o projeto")) {
          return false;
        }
        group.weights.resize(weightCount);
        for (float& weight : group.weights) {
          if (!ReadPod(in, weight)) return false;
        }
      }
      if (version >= 7) {
        if (!ReadMaterialTail(in, object.material, version)) return false;
      }
      if (version >= 12) {
        uint32_t targetCount = 0;
        if (!ReadPod(in, targetCount) || targetCount > 32) return false;
        size_t morphBytes = 0;
        object.mesh.morphTargets.resize(targetCount);
        for (MorphTarget& target : object.mesh.morphTargets) {
          uint32_t positionCount = 0, normalCount = 0;
          if (!ReadString(in, target.name) || !ReadPod(in, positionCount) ||
              (positionCount != 0 && positionCount != vertexCount)) return false;
          const size_t posBytes = static_cast<size_t>(positionCount) * sizeof(Vec3);
          if (posBytes > 128ull * 1024ull * 1024ull - morphBytes) return false;
          morphBytes += posBytes;
          target.positionDeltas.resize(positionCount);
          for (Vec3& delta : target.positionDeltas) {
            if (!ReadPod(in, delta.x) || !ReadPod(in, delta.y) || !ReadPod(in, delta.z) ||
                !std::isfinite(delta.x) || !std::isfinite(delta.y) || !std::isfinite(delta.z)) return false;
          }
          if (!ReadPod(in, normalCount) || (normalCount != 0 && normalCount != vertexCount)) return false;
          const size_t normalBytes = static_cast<size_t>(normalCount) * sizeof(Vec3);
          if (normalBytes > 128ull * 1024ull * 1024ull - morphBytes) return false;
          morphBytes += normalBytes;
          target.normalDeltas.resize(normalCount);
          for (Vec3& delta : target.normalDeltas) {
            if (!ReadPod(in, delta.x) || !ReadPod(in, delta.y) || !ReadPod(in, delta.z) ||
                !std::isfinite(delta.x) || !std::isfinite(delta.y) || !std::isfinite(delta.z)) return false;
          }
        }
        uint32_t weightCount = 0;
        if (!ReadPod(in, weightCount) || weightCount != targetCount) return false;
        object.mesh.morphWeights.resize(weightCount);
        for (float& weight : object.mesh.morphWeights) {
          if (!ReadPod(in, weight) || !std::isfinite(weight)) return false;
        }
        uint8_t hasBinding = 0;
        if (!ReadPod(in, hasBinding) || hasBinding > 1) return false;
        if (hasBinding) {
          ArmatureBinding& binding = object.armatureBindingData;
          uint32_t jointCount = 0;
          if (!ReadPod(in, binding.armatureIndex) || binding.armatureIndex < 0 ||
              binding.armatureIndex >= static_cast<int>(objectCount) || binding.armatureIndex == static_cast<int>(oi)) return false;
          for (float& value : binding.meshBindWorld.m) if (!ReadPod(in, value) || !std::isfinite(value)) return false;
          if (!ReadPod(in, jointCount) || jointCount == 0 || jointCount > 4096) return false;
          binding.skinJointOrder.resize(jointCount);
          binding.inverseBind.resize(jointCount);
          for (size_t ji = 0; ji < jointCount; ++ji) {
            if (!ReadPod(in, binding.skinJointOrder[ji])) return false;
            for (float& value : binding.inverseBind[ji].m) if (!ReadPod(in, value) || !std::isfinite(value)) return false;
          }
        }
      }
      SyncMeshAttributes(object.mesh);
    }
    st.objects.push_back(std::move(object));
  }
  if (version >= 12) {
    for (const Object& object : st.objects) {
      const ArmatureBinding& binding = object.armatureBindingData;
      if (binding.armatureIndex < 0) continue;
      if (binding.armatureIndex >= static_cast<int>(st.objects.size()) ||
          !st.objects[static_cast<size_t>(binding.armatureIndex)].isArmature ||
          object.armatureBinding != binding.armatureIndex ||
          binding.skinJointOrder.size() != binding.inverseBind.size()) return false;
      const Object& armature = st.objects[static_cast<size_t>(binding.armatureIndex)];
      for (int boneIndex : binding.skinJointOrder) {
        if (boneIndex < 0 || boneIndex >= static_cast<int>(armature.armature.bones.size())) return false;
      }
    }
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
  Camera sceneCam = DefaultSceneCamera();
  int activeLight = -1;
  std::vector<Light> lights = DefaultLights();
  if (version >= 3) {
    if (!ReadPod(in, sceneCam.target.x) || !ReadPod(in, sceneCam.target.y) || !ReadPod(in, sceneCam.target.z))
      return false;
    if (!ReadPod(in, sceneCam.yaw) || !ReadPod(in, sceneCam.pitch) || !ReadPod(in, sceneCam.distance) ||
        !ReadPod(in, sceneCam.fovDeg))
      return false;
    uint8_t sceneOrtho = 0;
    if (!ReadPod(in, sceneOrtho)) return false;
    sceneCam.ortho = sceneOrtho != 0;
    int32_t storedActiveLight = -1;
    if (!ReadPod(in, storedActiveLight)) return false;
    activeLight = static_cast<int>(storedActiveLight);
    uint32_t lightCount = 0;
    if (!ReadPod(in, lightCount) || lightCount > 64) return false;
    lights.clear();
    for (uint32_t li = 0; li < lightCount; ++li) {
      Light light;
      uint32_t type = 0;
      uint8_t lightVisible = 1;
      if (!ReadString(in, light.name)) return false;
      if (!ReadPod(in, type) || type > 3) return false;
      light.type = static_cast<LightType>(type);
      if (!ReadPod(in, light.position.x) || !ReadPod(in, light.position.y) || !ReadPod(in, light.position.z))
        return false;
      if (!ReadPod(in, light.direction.x) || !ReadPod(in, light.direction.y) || !ReadPod(in, light.direction.z))
        return false;
      if (!ReadPod(in, light.color.x) || !ReadPod(in, light.color.y) || !ReadPod(in, light.color.z)) return false;
      if (!ReadPod(in, light.intensity) || !ReadPod(in, light.range) || !ReadPod(in, light.spotAngle)) return false;
      if (!ReadPod(in, light.areaSizeX) || !ReadPod(in, light.areaSizeY)) return false;
      if (!ReadPod(in, lightVisible)) return false;
      light.visible = lightVisible != 0;
      lights.push_back(std::move(light));
    }
    if (activeLight < -1 || activeLight >= static_cast<int>(lights.size())) activeLight = -1;
  }
  if (version >= 4) {
    uint32_t collectionCount = 0;
    if (!ReadPod(in, collectionCount)) return false;
    if (collectionCount > 0 && !doc.CheckMemoryBudget(static_cast<size_t>(collectionCount) * 64ull, "abrir o projeto")) {
      return false;
    }
    st.collections.clear();
    if (collectionCount == 0) st.collections.push_back(Collection{});
    for (uint32_t ci = 0; ci < collectionCount; ++ci) {
      Collection collection;
      uint8_t collectionVisible = 1;
      if (!ReadString(in, collection.name) || !ReadPod(in, collectionVisible)) return false;
      collection.visible = collectionVisible != 0;
      st.collections.push_back(std::move(collection));
    }
    uint32_t imageCount = 0;
    if (!ReadPod(in, imageCount)) return false;
    if (imageCount > 0 && !doc.CheckMemoryBudget(static_cast<size_t>(imageCount) * 64ull, "abrir o projeto")) return false;
    for (uint32_t ii = 0; ii < imageCount; ++ii) {
      ImageAsset image;
      uint32_t byteCount = 0;
      if (!ReadString(in, image.name) || !ReadString(in, image.mime) || !ReadPod(in, byteCount)) return false;
      if (byteCount > 0 && !doc.CheckMemoryBudget(static_cast<size_t>(byteCount), "abrir o projeto")) return false;
      image.bytes.resize(byteCount);
      if (byteCount > 0 && !in.read(reinterpret_cast<char*>(image.bytes.data()), static_cast<std::streamsize>(byteCount))) {
        return false;
      }
      st.images.push_back(std::move(image));
    }
    for (Object& object : st.objects) {
      if (object.parent < -1 || object.parent >= static_cast<int>(st.objects.size())) object.parent = -1;
      object.collection = ClampInt(object.collection, 0, static_cast<int>(st.collections.size()) - 1);
      object.activeMaterialSlot = ClampInt(object.activeMaterialSlot, 0, object.MaterialCount() - 1);
      for (int slot = 0; slot < object.MaterialCount(); ++slot) {
        Material& material = object.MaterialSlot(slot);
        const int imageCountValue = static_cast<int>(st.images.size());
        if (material.baseColorImage < 0 || material.baseColorImage >= imageCountValue) material.baseColorImage = -1;
        if (material.normalImage < 0 || material.normalImage >= imageCountValue) material.normalImage = -1;
        if (material.metallicRoughnessImage < 0 || material.metallicRoughnessImage >= imageCountValue) {
          material.metallicRoughnessImage = -1;
        }
        if (material.occlusionImage < 0 || material.occlusionImage >= imageCountValue) material.occlusionImage = -1;
      }
    }
    for (int oi = 0; oi < static_cast<int>(st.objects.size()); ++oi) {
      Object& object = st.objects[static_cast<size_t>(oi)];
      for (int slot = 0; slot < object.MaterialCount(); ++slot) {
        Material& material = object.MaterialSlot(slot);
        if (material.useNodes) {
          if (!IsMaterialGraphValid(material)) {
            material.useNodes = false;
            material.nodes.clear();
            material.links.clear();
          } else {
            CompileMaterialGraph(st, material, "o" + std::to_string(oi) + "_s" + std::to_string(slot));
          }
        }
      }
    }
  }
  doc.modifierPresets.clear();
  if (version >= 5) {
    uint32_t presetCount = 0;
    if (!ReadPod(in, presetCount) || presetCount > 128) return false;
    for (uint32_t pi = 0; pi < presetCount; ++pi) {
      ModifierPreset preset;
      if (!ReadString(in, preset.name)) return false;
      uint32_t stackSize = 0;
      if (!ReadPod(in, stackSize) || stackSize > 64) return false;
      preset.stack.resize(stackSize);
      for (Modifier& modifier : preset.stack) {
        uint32_t type = 0;
        uint8_t enabled = 1;
        if (!ReadPod(in, type) || !ReadPod(in, enabled)) return false;
        if (type > kMaxModifierType) return false;
        modifier.type = static_cast<ModifierType>(type);
        modifier.enabled = enabled != 0;
        for (float& p : modifier.params) {
          if (!ReadPod(in, p)) return false;
        }
      }
      doc.modifierPresets.push_back(std::move(preset));
    }
  }
  if (version < 4 && st.collections.empty()) {
    st.collections.push_back(Collection{});
  }
  if (mode > 3) mode = 3;
  st.mode = static_cast<SelectionMode>(mode);
  st.sceneCamera = sceneCam;
  st.activeLight = activeLight;
  st.lights = std::move(lights);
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
    const Mesh eval = EvaluateObject(object, &doc.state.objects, 0, true);
    if (eval.faces.empty()) continue;
    any = true;
    out << "o " << ObjName(object.name) << "\n";
    const Mat4 world = ObjectWorldMatrix(object, doc.state.objects);
    for (const Vec3& p : eval.positions) {
      const Vec4 wp4 = Mat4MulVec4(world, {p.x, p.y, p.z, 1.0f});
      out << "v " << Fmt(wp4.x) << " " << Fmt(wp4.y) << " " << Fmt(wp4.z) << "\n";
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
    const Mesh eval = EvaluateObject(object, &doc.state.objects, 0, true);
    const Mat4 world = ObjectWorldMatrix(object, doc.state.objects);
    auto worldPoint = [&](int index) {
      const Vec3& p = eval.positions[static_cast<size_t>(index)];
      const Vec4 wp = Mat4MulVec4(world, {p.x, p.y, p.z, 1.0f});
      return Vec3{wp.x, wp.y, wp.z};
    };
    for (int f = 0; f < eval.FaceCount(); ++f) {
      const auto faces = TriangulateFace(eval, f);
      for (const auto& tri : faces) {
        const Vec3 a = worldPoint(tri[0]);
        const Vec3 b = worldPoint(tri[1]);
        const Vec3 c = worldPoint(tri[2]);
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
  std::vector<int> visibleOriginal;
  std::vector<int> nodeByOriginal(doc.state.objects.size(), -1);
  for (int oi = 0; oi < static_cast<int>(doc.state.objects.size()); ++oi) {
    const Object& object = doc.state.objects[static_cast<size_t>(oi)];
    if (!object.visible) continue;
    nodeByOriginal[static_cast<size_t>(oi)] = static_cast<int>(visible.size());
    visible.push_back(&object);
    visibleOriginal.push_back(oi);
  }
  if (visible.empty()) return false;

  std::vector<uint8_t> bin;
  struct GlbView {
    size_t offset = 0;
    size_t length = 0;
    int target = -1;
  };
  std::vector<GlbView> views;
  std::vector<std::string> accessorJson;
  struct GlbImageOut {
    int view = -1;
    std::string mime;
    std::string name;
  };
  std::vector<GlbImageOut> images;
  std::vector<int> textures;
  std::unordered_map<int, int> imageToTexture;
  struct GlbMaterialOut {
    std::string name;
    Material material;
    int baseTex = -1;
    int mrTex = -1;
    int normalTex = -1;
    int occTex = -1;
  };
  std::vector<GlbMaterialOut> materials;
  struct GlbPrimOut {
    int posAcc = -1;
    int normAcc = -1;
    int uvAcc = -1;
    int colorAcc = -1;
    int idxAcc = -1;
    int material = -1;
    bool hasUV = false;
    bool hasColor = false;
    int jointsAcc = -1;
    int weightsAcc = -1;
    std::vector<std::pair<int, int>> morphAccessors;
  };
  struct GlbMeshOut {
    std::string name;
    std::vector<GlbPrimOut> prims;
    std::vector<std::string> morphNames;
    std::vector<float> morphWeights;
  };
  struct GlbSkinOut { std::vector<int> joints; std::vector<Mat4> inverseBind; int accessor = -1; };
  std::vector<GlbSkinOut> skins;
  std::vector<int> skinByOriginal(doc.state.objects.size(), -1);
  std::vector<GlbMeshOut> meshes;
  std::vector<int> meshByVisible(visible.size(), -1);
  struct ExportRigNode { int armatureObject = -1; int rigIndex = -1; RigNode node; };
  std::vector<ExportRigNode> extraRigNodes;
  std::vector<std::vector<int>> rigNodeOutputs(doc.state.objects.size());
  for (size_t original = 0; original < doc.state.objects.size(); ++original) {
    const Object& armatureObject = doc.state.objects[original];
    bool hasVisibleBinding = false;
    for (size_t oi = 0; oi < visible.size(); ++oi) {
      const Object& candidate = *visible[oi];
      const int boundIndex = candidate.armatureBindingData.armatureIndex >= 0
                                 ? candidate.armatureBindingData.armatureIndex : candidate.armatureBinding;
      if (!candidate.mesh.Empty() && boundIndex == static_cast<int>(original)) { hasVisibleBinding = true; break; }
    }
    if (!armatureObject.isArmature || armatureObject.armature.nodes.empty() ||
        (nodeByOriginal[original] < 0 && !hasVisibleBinding)) continue;
    auto& outputs = rigNodeOutputs[original];
    outputs.resize(armatureObject.armature.nodes.size(), -1);
    for (size_t ri = 0; ri < armatureObject.armature.nodes.size(); ++ri) {
      outputs[ri] = static_cast<int>(visible.size() + extraRigNodes.size());
      extraRigNodes.push_back({static_cast<int>(original), static_cast<int>(ri), armatureObject.armature.nodes[ri]});
    }
  }

  auto addView = [&](size_t offset, size_t length, int target) {
    GlbView view;
    view.offset = offset;
    view.length = length;
    view.target = target;
    views.push_back(view);
    return static_cast<int>(views.size()) - 1;
  };
  auto addAccessor = [&](const std::string& body) {
    accessorJson.push_back(body);
    return static_cast<int>(accessorJson.size()) - 1;
  };
  auto addFloatAccessor = [&](const std::vector<float>& values, int components, const char* type, bool bounds) {
    Align4(bin);
    const size_t offset = bin.size();
    AppendBytes(bin, values.data(), values.size() * sizeof(float));
    const int view = addView(offset, values.size() * sizeof(float), -1);
    std::ostringstream body;
    const int count = components > 0 ? static_cast<int>(values.size() / static_cast<size_t>(components)) : 0;
    body << "{\"bufferView\":" << view << ",\"componentType\":5126,\"count\":" << count << ",\"type\":\"" << type << "\"";
    if (bounds && count > 0 && components == 1) {
      const auto range = std::minmax_element(values.begin(), values.end());
      body << ",\"min\":[" << FmtG(*range.first) << "],\"max\":[" << FmtG(*range.second) << "]";
    }
    body << "}";
    return addAccessor(body.str());
  };
  auto ensureSkin = [&](int objectIndex) -> int {
    if (objectIndex < 0 || objectIndex >= static_cast<int>(doc.state.objects.size())) return -1;
    if (skinByOriginal[static_cast<size_t>(objectIndex)] >= 0) return skinByOriginal[static_cast<size_t>(objectIndex)];
    const Object& object = doc.state.objects[static_cast<size_t>(objectIndex)];
    const int armatureIndex = object.armatureBindingData.armatureIndex >= 0
                                  ? object.armatureBindingData.armatureIndex : object.armatureBinding;
    if (armatureIndex < 0 || armatureIndex >= static_cast<int>(doc.state.objects.size())) return -1;
    const Object& armatureObject = doc.state.objects[static_cast<size_t>(armatureIndex)];
    if (!armatureObject.isArmature || armatureObject.armature.bones.empty() ||
        rigNodeOutputs[static_cast<size_t>(armatureIndex)].empty()) return -1;
    GlbSkinOut skin;
    const ArmatureBinding& binding = object.armatureBindingData;
    if (!binding.skinJointOrder.empty() && binding.skinJointOrder.size() == binding.inverseBind.size()) {
      for (size_t slot = 0; slot < binding.skinJointOrder.size(); ++slot) {
        const int boneIndex = binding.skinJointOrder[slot];
        if (boneIndex < 0 || boneIndex >= static_cast<int>(armatureObject.armature.bones.size())) return -1;
        const Bone& bone = armatureObject.armature.bones[static_cast<size_t>(boneIndex)];
        int rigIndex = bone.nodeIndex;
        if (rigIndex < 0 || rigIndex >= static_cast<int>(rigNodeOutputs[static_cast<size_t>(armatureIndex)].size())) {
          for (size_t ni = 0; ni < armatureObject.armature.nodes.size(); ++ni) {
            if (armatureObject.armature.nodes[ni].jointIndex == boneIndex) { rigIndex = static_cast<int>(ni); break; }
          }
        }
        if (rigIndex < 0 || rigIndex >= static_cast<int>(rigNodeOutputs[static_cast<size_t>(armatureIndex)].size())) return -1;
        skin.joints.push_back(rigNodeOutputs[static_cast<size_t>(armatureIndex)][static_cast<size_t>(rigIndex)]);
        skin.inverseBind.push_back(binding.inverseBind[slot]);
      }
    } else {
      for (size_t boneIndex = 0; boneIndex < armatureObject.armature.bones.size(); ++boneIndex) {
        const Bone& bone = armatureObject.armature.bones[boneIndex];
        int rigIndex = bone.nodeIndex;
        if (rigIndex < 0 || rigIndex >= static_cast<int>(rigNodeOutputs[static_cast<size_t>(armatureIndex)].size())) {
          for (size_t ni = 0; ni < armatureObject.armature.nodes.size(); ++ni) {
            if (armatureObject.armature.nodes[ni].jointIndex == static_cast<int>(boneIndex)) { rigIndex = static_cast<int>(ni); break; }
          }
        }
        if (rigIndex < 0 || rigIndex >= static_cast<int>(rigNodeOutputs[static_cast<size_t>(armatureIndex)].size())) return -1;
        skin.joints.push_back(rigNodeOutputs[static_cast<size_t>(armatureIndex)][static_cast<size_t>(rigIndex)]);
        skin.inverseBind.push_back(bone.inverseBindMatrix);
      }
    }
    if (skin.joints.empty() || skin.joints.size() > 4096) return -1;
    skinByOriginal[static_cast<size_t>(objectIndex)] = static_cast<int>(skins.size());
    skins.push_back(std::move(skin));
    return skinByOriginal[static_cast<size_t>(objectIndex)];
  };
  auto ensureTexture = [&](int imageIndex) -> int {
    if (imageIndex < 0 || imageIndex >= static_cast<int>(doc.state.images.size())) return -1;
    auto cached = imageToTexture.find(imageIndex);
    if (cached != imageToTexture.end()) return cached->second;
    const ImageAsset& asset = doc.state.images[static_cast<size_t>(imageIndex)];
    std::vector<uint8_t> bytes;
    std::string mime = asset.mime;
    if (asset.mime == kRawImageMime) {
      int w = 0;
      int h = 0;
      const uint8_t* pixels = nullptr;
      if (!DecodeRawImage(asset.mime, asset.bytes, &w, &h, &pixels)) return -1;
      bytes = EncodePngRgba(pixels, w, h);
      mime = "image/png";
    } else if (asset.mime == "image/png" || asset.mime == "image/jpeg") {
      bytes = asset.bytes;
    } else {
      return -1;
    }
    if (bytes.empty()) return -1;
    Align4(bin);
    const size_t offset = bin.size();
    AppendBytes(bin, bytes.data(), bytes.size());
    Align4(bin);
    GlbImageOut image;
    image.view = addView(offset, bytes.size(), -1);
    image.mime = mime;
    image.name = asset.name;
    images.push_back(std::move(image));
    const int imageOut = static_cast<int>(images.size()) - 1;
    textures.push_back(imageOut);
    const int texIndex = static_cast<int>(textures.size()) - 1;
    imageToTexture[imageIndex] = texIndex;
    return texIndex;
  };

  const float cosLimit = std::cos(40.0f * kPi / 180.0f);
  for (size_t oi = 0; oi < visible.size(); ++oi) {
    const Object& object = *visible[oi];
    if (object.mesh.Empty() && !object.HasEnabledModifiers()) continue;
    const int sourceObjectIndex = visibleOriginal[oi];
    const bool wantsSkin = object.armatureBindingData.armatureIndex >= 0 || object.armatureBinding >= 0;
    if (wantsSkin && object.HasEnabledModifiers()) return false;
    const int skinIndex = wantsSkin ? ensureSkin(sourceObjectIndex) : -1;
    if (wantsSkin && skinIndex < 0) return false;
    Object exportObject = object;
    exportObject.armatureBinding = -1;
    exportObject.mesh.morphWeights.assign(exportObject.mesh.morphTargets.size(), 0.0f);
    const Mesh eval = EvaluateObject(exportObject, &doc.state.objects, 0, true);
    if (eval.faces.empty()) continue;
    const Topology topo = BuildTopology(eval);
    std::vector<Vec3> faceNormals(eval.FaceCount());
    for (int f = 0; f < eval.FaceCount(); ++f) faceNormals[static_cast<size_t>(f)] = FaceNormal(eval, f);
    const bool hasUV = eval.cornerUV.size() == eval.CornerCount();
    const bool hasColor = eval.cornerColor.size() == eval.CornerCount();
    const int materialCount = std::max(1, object.MaterialCount());
    std::vector<int> faceSlot(static_cast<size_t>(eval.FaceCount()), 0);
    std::vector<bool> used(static_cast<size_t>(materialCount), false);
    for (int f = 0; f < eval.FaceCount(); ++f) {
      const int slot = ClampInt(static_cast<int>(FaceMaterialAt(eval, f)), 0, materialCount - 1);
      faceSlot[static_cast<size_t>(f)] = slot;
      used[static_cast<size_t>(slot)] = true;
    }
    GlbMeshOut meshOut;
    meshOut.name = JsonEscape(ObjName(object.name));
    for (size_t ti = 0; ti < object.mesh.morphTargets.size(); ++ti) {
      const MorphTarget& target = object.mesh.morphTargets[ti];
      meshOut.morphNames.push_back(JsonEscape(target.name.empty() ? "Morph " + std::to_string(ti + 1) : target.name));
      meshOut.morphWeights.push_back(ti < object.mesh.morphWeights.size() ? object.mesh.morphWeights[ti] : 0.0f);
    }
    for (int slot = 0; slot < materialCount; ++slot) {
      if (!used[static_cast<size_t>(slot)]) continue;
      const Material& mat = object.MaterialSlot(slot);
      GlbMaterialOut matOut;
      matOut.name = ObjName(object.name);
      if (materialCount > 1) matOut.name += "_" + std::to_string(slot);
      matOut.material = mat;
      matOut.baseTex = ensureTexture(mat.baseColorImage);
      matOut.mrTex = ensureTexture(mat.metallicRoughnessImage);
      matOut.normalTex = ensureTexture(mat.normalImage);
      matOut.occTex = ensureTexture(mat.occlusionImage);
      const int materialIndex = static_cast<int>(materials.size());
      materials.push_back(std::move(matOut));

      std::vector<float> positions;
      std::vector<float> normals;
      std::vector<float> uvs;
      std::vector<float> colors;
      std::vector<uint16_t> joints;
      std::vector<float> skinWeights;
      std::vector<uint32_t> indices;
      std::vector<int> sourceVertices;
      Vec3 minP{0.0f, 0.0f, 0.0f};
      Vec3 maxP{0.0f, 0.0f, 0.0f};
      bool anyPoint = false;
      int vertexCount = 0;
      for (int f = 0; f < eval.FaceCount(); ++f) {
        if (faceSlot[static_cast<size_t>(f)] != slot) continue;
        const Face& face = eval.faces[static_cast<size_t>(f)];
        const int n = static_cast<int>(face.v.size());
        if (n < 3) continue;
        const int cornerBase = vertexCount;
        const size_t sourceBase = CornerOffset(eval, f);
        for (int i = 0; i < n; ++i) {
          const int v = face.v[static_cast<size_t>(i)];
          Vec3 normalSum{0.0f, 0.0f, 0.0f};
          for (int g : topo.vertexFaces[static_cast<size_t>(v)]) {
            if (Dot(faceNormals[static_cast<size_t>(f)], faceNormals[static_cast<size_t>(g)]) >= cosLimit) {
              normalSum += faceNormals[static_cast<size_t>(g)];
            }
          }
          const Vec3 nrm = LengthSq(normalSum) > 1.0e-10f ? Normalize(normalSum) : faceNormals[static_cast<size_t>(f)];
          const Vec3& p = eval.positions[static_cast<size_t>(v)];
          sourceVertices.push_back(v);
          positions.push_back(p.x);
          positions.push_back(p.y);
          positions.push_back(p.z);
          normals.push_back(nrm.x);
          normals.push_back(nrm.y);
          normals.push_back(nrm.z);
          if (hasUV) {
            const Vec2& uv = eval.cornerUV[sourceBase + static_cast<size_t>(i)];
            uvs.push_back(uv.x);
            uvs.push_back(uv.y);
          }
          if (hasColor) {
            const Vec4& c = eval.cornerColor[sourceBase + static_cast<size_t>(i)];
            colors.push_back(c.x);
            colors.push_back(c.y);
            colors.push_back(c.z);
            colors.push_back(c.w);
          }
          if (!anyPoint) {
            minP = p;
            maxP = p;
            anyPoint = true;
          } else {
            minP = MinVec(minP, p);
            maxP = MaxVec(maxP, p);
          }
          vertexCount++;
        }
        const auto tris = TriangulateFace(eval, f);
        for (const auto& tri : tris) {
          int c[3] = {-1, -1, -1};
          for (int k = 0; k < 3; ++k) {
            for (int i = 0; i < n; ++i) {
              if (face.v[static_cast<size_t>(i)] == tri[static_cast<size_t>(k)]) {
                c[k] = i;
                break;
              }
            }
          }
          if (c[0] < 0 || c[1] < 0 || c[2] < 0) continue;
          indices.push_back(static_cast<uint32_t>(cornerBase + c[0]));
          indices.push_back(static_cast<uint32_t>(cornerBase + c[1]));
          indices.push_back(static_cast<uint32_t>(cornerBase + c[2]));
        }
      }
      if (vertexCount == 0 || indices.empty()) {
        materials.pop_back();
        continue;
      }

      if (skinIndex >= 0) {
        const Object& armatureObject = doc.state.objects[static_cast<size_t>(object.armatureBindingData.armatureIndex >= 0
                                               ? object.armatureBindingData.armatureIndex : object.armatureBinding)];
        const GlbSkinOut& skin = skins[static_cast<size_t>(skinIndex)];
        std::vector<int> boneBySlot;
        if (!object.armatureBindingData.skinJointOrder.empty()) boneBySlot = object.armatureBindingData.skinJointOrder;
        else {
          boneBySlot.resize(skin.joints.size());
          for (size_t bi = 0; bi < boneBySlot.size(); ++bi) boneBySlot[bi] = static_cast<int>(bi);
        }
        if (boneBySlot.size() != skin.joints.size()) return false;
        for (int sourceVertex : sourceVertices) {
          std::vector<std::pair<float, uint16_t>> influences;
          for (size_t jointSlot = 0; jointSlot < boneBySlot.size(); ++jointSlot) {
            const int boneIndex = boneBySlot[jointSlot];
            if (boneIndex < 0 || boneIndex >= static_cast<int>(armatureObject.armature.bones.size()) ||
                boneIndex >= static_cast<int>(object.mesh.vertexGroups.size())) return false;
            const auto& groupWeights = object.mesh.vertexGroups[static_cast<size_t>(boneIndex)].weights;
            if (sourceVertex >= 0 && sourceVertex < static_cast<int>(groupWeights.size())) {
              const float weight = groupWeights[static_cast<size_t>(sourceVertex)];
              if (std::isfinite(weight) && weight > 0.0f) influences.emplace_back(weight, static_cast<uint16_t>(jointSlot));
            }
          }
          std::stable_sort(influences.begin(), influences.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
          if (influences.size() > 4) influences.resize(4);
          float total = 0.0f;
          for (const auto& influence : influences) total += influence.first;
          for (int k = 0; k < 4; ++k) {
            if (k < static_cast<int>(influences.size()) && total > 1.0e-8f) {
              joints.push_back(influences[static_cast<size_t>(k)].second);
              skinWeights.push_back(influences[static_cast<size_t>(k)].first / total);
            } else {
              joints.push_back(0);
              skinWeights.push_back(k == 0 && (influences.empty() || total <= 1.0e-8f) ? 1.0f : 0.0f);
            }
          }
        }
      }

      auto appendVecFloats = [&](const std::vector<float>& values, int target) {
        Align4(bin);
        const size_t offset = bin.size();
        AppendBytes(bin, values.data(), values.size() * sizeof(float));
        Align4(bin);
        return addView(offset, values.size() * sizeof(float), target);
      };
      GlbPrimOut prim;
      prim.material = materialIndex;
      prim.hasUV = hasUV;
      prim.hasColor = hasColor;
      const int posView = appendVecFloats(positions, 34962);
      const int normView = appendVecFloats(normals, 34962);
      int uvView = -1;
      int colorView = -1;
      if (hasUV) uvView = appendVecFloats(uvs, 34962);
      if (hasColor) colorView = appendVecFloats(colors, 34962);
      if (skinIndex >= 0) {
        Align4(bin);
        const size_t jointsOffset = bin.size();
        AppendBytes(bin, joints.data(), joints.size() * sizeof(uint16_t));
        const int jointsView = addView(jointsOffset, joints.size() * sizeof(uint16_t), 34962);
        std::ostringstream jointsBody;
        jointsBody << "{\"bufferView\":" << jointsView << ",\"componentType\":5123,\"count\":" << sourceVertices.size()
                   << ",\"type\":\"VEC4\"}";
        prim.jointsAcc = addAccessor(jointsBody.str());
        prim.weightsAcc = addFloatAccessor(skinWeights, 4, "VEC4", false);
      }
      Align4(bin);
      const size_t idxOffset = bin.size();
      AppendBytes(bin, indices.data(), indices.size() * sizeof(uint32_t));
      Align4(bin);
      const int idxView = addView(idxOffset, indices.size() * sizeof(uint32_t), 34963);

      {
        std::ostringstream b;
        b << "{\"bufferView\":" << posView << ",\"componentType\":5126,\"count\":" << vertexCount
          << ",\"type\":\"VEC3\",\"min\":[" << FmtG(minP.x) << "," << FmtG(minP.y) << "," << FmtG(minP.z)
          << "],\"max\":[" << FmtG(maxP.x) << "," << FmtG(maxP.y) << "," << FmtG(maxP.z) << "]}";
        prim.posAcc = addAccessor(b.str());
      }
      {
        std::ostringstream b;
        b << "{\"bufferView\":" << normView << ",\"componentType\":5126,\"count\":" << vertexCount
          << ",\"type\":\"VEC3\"}";
        prim.normAcc = addAccessor(b.str());
      }
      if (hasUV) {
        std::ostringstream b;
        b << "{\"bufferView\":" << uvView << ",\"componentType\":5126,\"count\":" << vertexCount
          << ",\"type\":\"VEC2\"}";
        prim.uvAcc = addAccessor(b.str());
      }
      if (hasColor) {
        std::ostringstream b;
        b << "{\"bufferView\":" << colorView << ",\"componentType\":5126,\"count\":" << vertexCount
          << ",\"type\":\"VEC4\"}";
        prim.colorAcc = addAccessor(b.str());
      }
      for (const MorphTarget& target : eval.morphTargets) {
        if ((!target.positionDeltas.empty() && target.positionDeltas.size() != eval.positions.size()) ||
            (!target.normalDeltas.empty() && target.normalDeltas.size() != eval.positions.size())) return false;
        std::vector<float> positionDeltas;
        std::vector<float> normalDeltas;
        positionDeltas.reserve(sourceVertices.size() * 3);
        if (!target.normalDeltas.empty()) normalDeltas.reserve(sourceVertices.size() * 3);
        for (int source : sourceVertices) {
          const Vec3 p = target.positionDeltas.empty() ? Vec3{} : target.positionDeltas[static_cast<size_t>(source)];
          positionDeltas.insert(positionDeltas.end(), {p.x, p.y, p.z});
          if (!target.normalDeltas.empty()) {
            const Vec3 n = target.normalDeltas[static_cast<size_t>(source)];
            normalDeltas.insert(normalDeltas.end(), {n.x, n.y, n.z});
          }
        }
        auto addVec3Accessor = [&](const std::vector<float>& values) {
          const int view = appendVecFloats(values, 34962);
          std::ostringstream body;
          body << "{\"bufferView\":" << view << ",\"componentType\":5126,\"count\":" << sourceVertices.size()
               << ",\"type\":\"VEC3\"}";
          return addAccessor(body.str());
        };
        const int positionAccessor = addVec3Accessor(positionDeltas);
        const int normalAccessor = normalDeltas.empty() ? -1 : addVec3Accessor(normalDeltas);
        prim.morphAccessors.emplace_back(positionAccessor, normalAccessor);
      }
      {
        std::ostringstream b;
        b << "{\"bufferView\":" << idxView << ",\"componentType\":5125,\"count\":" << indices.size()
          << ",\"type\":\"SCALAR\"}";
        prim.idxAcc = addAccessor(b.str());
      }
      meshOut.prims.push_back(prim);
    }
    if (!meshOut.prims.empty()) {
      meshByVisible[oi] = static_cast<int>(meshes.size());
      meshes.push_back(std::move(meshOut));
    }
  }

  int validCount = 0;
  for (size_t oi = 0; oi < visible.size(); ++oi) {
    if (meshByVisible[oi] >= 0) validCount++;
  }
  if (validCount == 0) return false;

  for (GlbSkinOut& skin : skins) {
    std::vector<float> matrices;
    matrices.reserve(skin.inverseBind.size() * 16);
    for (const Mat4& matrix : skin.inverseBind) {
      for (float value : matrix.m) {
        if (!std::isfinite(value)) return false;
        matrices.push_back(value);
      }
    }
    skin.accessor = addFloatAccessor(matrices, 16, "MAT4", false);
  }

  std::vector<std::vector<int>> children(visible.size());
  std::vector<int> roots;
  for (size_t oi = 0; oi < visible.size(); ++oi) {
    const int parent = visible[oi]->parent;
    int parentNode = -1;
    if (parent >= 0 && parent < static_cast<int>(nodeByOriginal.size())) {
      parentNode = nodeByOriginal[static_cast<size_t>(parent)];
    }
    if (parentNode >= 0) children[static_cast<size_t>(parentNode)].push_back(static_cast<int>(oi));
    else roots.push_back(static_cast<int>(oi));
  }
  children.resize(visible.size() + extraRigNodes.size());
  for (size_t extraIndex = 0; extraIndex < extraRigNodes.size(); ++extraIndex) {
    const ExportRigNode& extra = extraRigNodes[extraIndex];
    const RigNode& rigNode = extra.node;
    const auto& outputs = rigNodeOutputs[static_cast<size_t>(extra.armatureObject)];
    int parentOutput = -1;
    if (rigNode.parent >= 0 && rigNode.parent < static_cast<int>(outputs.size())) {
      parentOutput = outputs[static_cast<size_t>(rigNode.parent)];
    } else {
      parentOutput = nodeByOriginal[static_cast<size_t>(extra.armatureObject)];
    }
    if (parentOutput >= 0 && parentOutput < static_cast<int>(children.size())) {
      children[static_cast<size_t>(parentOutput)].push_back(static_cast<int>(visible.size() + extraIndex));
    } else {
      roots.push_back(static_cast<int>(visible.size() + extraIndex));
    }
  }

  std::ostringstream json;
  json << "{";
  json << "\"asset\":{\"version\":\"2.0\",\"generator\":\"Caligo Modeler\"},";
  bool usedEmissiveExtension = false;
  for (const GlbMaterialOut& m : materials) {
    if (m.material.emissionStrength > 1.0001f &&
        (m.material.emissive.x > 0.0f || m.material.emissive.y > 0.0f || m.material.emissive.z > 0.0f)) {
      usedEmissiveExtension = true;
      break;
    }
  }
  if (usedEmissiveExtension) {
    json << "\"extensionsUsed\":[\"KHR_materials_emissive_strength\"],";
  }
  json << "\"scene\":0,";
  json << "\"scenes\":[{\"nodes\":[";
  for (size_t i = 0; i < roots.size(); ++i) {
    if (i > 0) json << ",";
    json << roots[i];
  }
  json << "]}],";

  std::ostringstream meshesJson;
  for (size_t mi = 0; mi < meshes.size(); ++mi) {
    if (mi > 0) meshesJson << ",";
    const GlbMeshOut& mesh = meshes[mi];
    meshesJson << "{\"name\":\"" << mesh.name << "\"";
    if (!mesh.morphWeights.empty()) {
      meshesJson << ",\"weights\":[";
      for (size_t wi = 0; wi < mesh.morphWeights.size(); ++wi) {
        if (wi) meshesJson << ",";
        meshesJson << FmtG(mesh.morphWeights[wi]);
      }
      meshesJson << "],\"extras\":{\"targetNames\":[";
      for (size_t ni = 0; ni < mesh.morphNames.size(); ++ni) {
        if (ni) meshesJson << ",";
        meshesJson << "\"" << mesh.morphNames[ni] << "\"";
      }
      meshesJson << "]}";
    }
    meshesJson << ",\"primitives\":[";
    for (size_t pi = 0; pi < mesh.prims.size(); ++pi) {
      if (pi > 0) meshesJson << ",";
      const GlbPrimOut& prim = mesh.prims[pi];
      meshesJson << "{\"attributes\":{\"POSITION\":" << prim.posAcc << ",\"NORMAL\":" << prim.normAcc;
      if (prim.hasUV) meshesJson << ",\"TEXCOORD_0\":" << prim.uvAcc;
      if (prim.hasColor) meshesJson << ",\"COLOR_0\":" << prim.colorAcc;
      if (prim.jointsAcc >= 0 && prim.weightsAcc >= 0) {
        meshesJson << ",\"JOINTS_0\":" << prim.jointsAcc << ",\"WEIGHTS_0\":" << prim.weightsAcc;
      }
      meshesJson << "},\"indices\":" << prim.idxAcc << ",\"material\":" << prim.material << ",\"mode\":4";
      if (!prim.morphAccessors.empty()) {
        meshesJson << ",\"targets\":[";
        for (size_t ti = 0; ti < prim.morphAccessors.size(); ++ti) {
          if (ti) meshesJson << ",";
          meshesJson << "{\"POSITION\":" << prim.morphAccessors[ti].first;
          if (prim.morphAccessors[ti].second >= 0) meshesJson << ",\"NORMAL\":" << prim.morphAccessors[ti].second;
          meshesJson << "}";
        }
        meshesJson << "]";
      }
      meshesJson << "}";
    }
    meshesJson << "]}";
  }

  std::ostringstream materialsJson;
  for (size_t mi = 0; mi < materials.size(); ++mi) {
    if (mi > 0) materialsJson << ",";
    const GlbMaterialOut& m = materials[mi];
    const Material& mat = m.material;
    const float opacity = std::isfinite(mat.opacity) ? Clamp(mat.opacity, 0.0f, 1.0f) : 1.0f;
    materialsJson << "{\"name\":\"" << JsonEscape(m.name) << "\",\"pbrMetallicRoughness\":{";
    materialsJson << "\"baseColorFactor\":[" << FmtG(mat.color.x) << "," << FmtG(mat.color.y) << ","
                  << FmtG(mat.color.z) << "," << FmtG(opacity) << "],\"metallicFactor\":" << FmtG(mat.metalness)
                  << ",\"roughnessFactor\":" << FmtG(mat.roughness);
    if (m.baseTex >= 0) {
      materialsJson << ",\"baseColorTexture\":{\"index\":" << m.baseTex << "}";
    }
    if (m.mrTex >= 0) {
      materialsJson << ",\"metallicRoughnessTexture\":{\"index\":" << m.mrTex << "}";
    }
    materialsJson << "}";
    if (m.normalTex >= 0) {
      materialsJson << ",\"normalTexture\":{\"index\":" << m.normalTex
                    << ",\"scale\":" << FmtG(mat.normalStrength) << "}";
    }
    if (m.occTex >= 0) {
      materialsJson << ",\"occlusionTexture\":{\"index\":" << m.occTex
                    << ",\"strength\":" << FmtG(mat.occlusionStrength) << "}";
    }
    const float strength = mat.emissionStrength;
    if (strength > 0.0f && (mat.emissive.x > 0.0f || mat.emissive.y > 0.0f || mat.emissive.z > 0.0f)) {
      if (strength > 1.0001f) {
        materialsJson << ",\"emissiveFactor\":[" << FmtG(mat.emissive.x) << "," << FmtG(mat.emissive.y) << ","
                      << FmtG(mat.emissive.z) << "]";
        materialsJson << ",\"extensions\":{\"KHR_materials_emissive_strength\":{\"emissiveStrength\":"
                      << FmtG(strength) << "}}";
      } else {
        materialsJson << ",\"emissiveFactor\":[" << FmtG(mat.emissive.x * strength) << ","
                      << FmtG(mat.emissive.y * strength) << "," << FmtG(mat.emissive.z * strength) << "]";
      }
    }
    if (opacity < 0.999f) materialsJson << ",\"alphaMode\":\"BLEND\"";
    materialsJson << "}";
  }

  std::ostringstream nodes;
  for (size_t oi = 0; oi < visible.size(); ++oi) {
    const Object& object = *visible[oi];
    if (oi > 0) nodes << ",";
    nodes << "{\"name\":\"" << JsonEscape(ObjName(object.name)) << "\"";
    if (meshByVisible[oi] >= 0) nodes << ",\"mesh\":" << meshByVisible[oi];
    const int nodeSkin = skinByOriginal[static_cast<size_t>(visibleOriginal[oi])];
    if (nodeSkin >= 0) nodes << ",\"skin\":" << nodeSkin;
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
    if (!children[oi].empty()) {
      nodes << ",\"children\":[";
      for (size_t ci = 0; ci < children[oi].size(); ++ci) {
        if (ci > 0) nodes << ",";
        nodes << children[oi][ci];
      }
      nodes << "]";
    }
    nodes << "}";
  }
  for (size_t ri = 0; ri < extraRigNodes.size(); ++ri) {
    if (visible.size() + ri > 0) nodes << ",";
    const RigNode& rigNode = extraRigNodes[ri].node;
    nodes << "{\"name\":\"" << JsonEscape(rigNode.name.empty() ? "Node" : rigNode.name) << "\"";
    if (LengthSq(rigNode.translation) > 0.0f) {
      nodes << ",\"translation\":[" << FmtG(rigNode.translation.x) << "," << FmtG(rigNode.translation.y) << ","
            << FmtG(rigNode.translation.z) << "]";
    }
    if (std::fabs(rigNode.rotation.x) > 1.0e-6f || std::fabs(rigNode.rotation.y) > 1.0e-6f ||
        std::fabs(rigNode.rotation.z) > 1.0e-6f || std::fabs(rigNode.rotation.w - 1.0f) > 1.0e-6f) {
      nodes << ",\"rotation\":[" << FmtG(rigNode.rotation.x) << "," << FmtG(rigNode.rotation.y) << ","
            << FmtG(rigNode.rotation.z) << "," << FmtG(rigNode.rotation.w) << "]";
    }
    if (std::fabs(rigNode.scale.x - 1.0f) > 1.0e-6f || std::fabs(rigNode.scale.y - 1.0f) > 1.0e-6f ||
        std::fabs(rigNode.scale.z - 1.0f) > 1.0e-6f) {
      nodes << ",\"scale\":[" << FmtG(rigNode.scale.x) << "," << FmtG(rigNode.scale.y) << "," << FmtG(rigNode.scale.z) << "]";
    }
    const std::vector<int>& rigChildren = children[visible.size() + ri];
    if (!rigChildren.empty()) {
      nodes << ",\"children\":[";
      for (size_t ci = 0; ci < rigChildren.size(); ++ci) {
        if (ci) nodes << ",";
        nodes << rigChildren[ci];
      }
      nodes << "]";
    }
    nodes << "}";
  }

  std::ostringstream animationsJson;
  bool firstAnimation = true;
  for (size_t armatureIndex = 0; armatureIndex < doc.state.objects.size(); ++armatureIndex) {
    const Object& armatureObject = doc.state.objects[armatureIndex];
    if (!armatureObject.isArmature || rigNodeOutputs[armatureIndex].empty()) continue;
    const Armature& armature = armatureObject.armature;
    const std::vector<int>& rigOutputs = rigNodeOutputs[armatureIndex];
    for (const AnimationAction& action : armature.actions) {
      if (action.frameStart < 1 || action.frameEnd < action.frameStart || action.frameEnd > 1000000 ||
          !std::isfinite(action.fps) || action.fps < 1.0f || action.fps > 120.0f) return false;
      std::ostringstream samplersJson;
      std::ostringstream channelsJson;
      size_t channelCount = 0;
      for (const AnimationTrack& track : action.tracks) {
        if (track.nodeIndex < 0 || track.nodeIndex >= static_cast<int>(rigOutputs.size()) || track.keys.empty() ||
            track.keys.size() > 100000) return false;
        int targetNode = rigOutputs[static_cast<size_t>(track.nodeIndex)];
        int components = 0;
        const char* accessorType = "VEC3";
        const char* pathName = nullptr;
        if (track.path == AnimationPath::Translation) { components = 3; pathName = "translation"; }
        else if (track.path == AnimationPath::Rotation) { components = 4; accessorType = "VEC4"; pathName = "rotation"; }
        else if (track.path == AnimationPath::Scale) { components = 3; pathName = "scale"; }
        else if (track.path == AnimationPath::Weights) {
          pathName = "weights";
          const int objectIndex = armature.nodes[static_cast<size_t>(track.nodeIndex)].objectIndex;
          if (objectIndex < 0 || objectIndex >= static_cast<int>(nodeByOriginal.size())) return false;
          targetNode = nodeByOriginal[static_cast<size_t>(objectIndex)];
          if (targetNode < 0 || meshByVisible[static_cast<size_t>(targetNode)] < 0) return false;
          const Object& meshObject = doc.state.objects[static_cast<size_t>(objectIndex)];
          components = static_cast<int>(meshObject.mesh.morphTargets.size());
          if (components <= 0 || components > 32) return false;
          accessorType = "SCALAR";
        } else return false;
        if (targetNode < 0 || track.interpolation > AnimationInterpolation::Step) return false;
        std::vector<float> times;
        std::vector<float> values;
        times.reserve(track.keys.size());
        values.reserve(track.keys.size() * static_cast<size_t>(components));
        int previousFrame = 0;
        for (const AnimationKey& key : track.keys) {
          if (key.frame < action.frameStart || key.frame > action.frameEnd || key.frame <= previousFrame) return false;
          previousFrame = key.frame;
          times.push_back(static_cast<float>(key.frame - action.frameStart) / action.fps);
          if (track.path == AnimationPath::Rotation) {
            const float norm = key.quaternion.x * key.quaternion.x + key.quaternion.y * key.quaternion.y +
                               key.quaternion.z * key.quaternion.z + key.quaternion.w * key.quaternion.w;
            if (!std::isfinite(norm) || norm < 1.0e-16f) return false;
            const Quat q = QuatNormalize(key.quaternion);
            values.insert(values.end(), {q.x, q.y, q.z, q.w});
          } else if (track.path == AnimationPath::Weights) {
            if (key.weights.size() != static_cast<size_t>(components)) return false;
            for (float value : key.weights) {
              if (!std::isfinite(value)) return false;
              values.push_back(value);
            }
          } else {
            if (!std::isfinite(key.vector.x) || !std::isfinite(key.vector.y) || !std::isfinite(key.vector.z)) return false;
            values.insert(values.end(), {key.vector.x, key.vector.y, key.vector.z});
          }
        }
        const int inputAccessor = addFloatAccessor(times, 1, "SCALAR", true);
        const int outputAccessor = addFloatAccessor(values, components, accessorType, false);
        if (channelCount) { samplersJson << ","; channelsJson << ","; }
        samplersJson << "{\"input\":" << inputAccessor << ",\"output\":" << outputAccessor
                     << ",\"interpolation\":\"" << (track.interpolation == AnimationInterpolation::Step ? "STEP" : "LINEAR") << "\"}";
        channelsJson << "{\"sampler\":" << channelCount << ",\"target\":{\"node\":" << targetNode
                     << ",\"path\":\"" << pathName << "\"}}";
        ++channelCount;
      }
      if (!firstAnimation) animationsJson << ",";
      firstAnimation = false;
      animationsJson << "{\"name\":\"" << JsonEscape(action.name) << "\",\"samplers\":[" << samplersJson.str()
                     << "],\"channels\":[" << channelsJson.str() << "],\"extras\":{\"caligo\":{\"fps\":"
                     << FmtG(action.fps) << ",\"frameStart\":" << action.frameStart << ",\"frameEnd\":"
                     << action.frameEnd << "}}}";
    }
  }

  json << "\"nodes\":[" << nodes.str() << "],";
  json << "\"meshes\":[" << meshesJson.str() << "],";
  json << "\"materials\":[" << materialsJson.str() << "],";
  if (!firstAnimation) json << "\"animations\":[" << animationsJson.str() << "],";
  if (!skins.empty()) {
    json << "\"skins\":[";
    for (size_t si = 0; si < skins.size(); ++si) {
      if (si) json << ",";
      json << "{\"inverseBindMatrices\":" << skins[si].accessor << ",\"joints\":[";
      for (size_t ji = 0; ji < skins[si].joints.size(); ++ji) {
        if (ji) json << ",";
        json << skins[si].joints[ji];
      }
      json << "]}";
    }
    json << "],";
  }
  if (!images.empty()) {
    std::ostringstream imagesJson;
    for (size_t ii = 0; ii < images.size(); ++ii) {
      if (ii > 0) imagesJson << ",";
      imagesJson << "{\"name\":\"" << JsonEscape(images[ii].name) << "\",\"mimeType\":\"" << images[ii].mime
                 << "\",\"bufferView\":" << images[ii].view << "}";
    }
    json << "\"images\":[" << imagesJson.str() << "],";
    std::ostringstream texturesJson;
    for (size_t ti = 0; ti < textures.size(); ++ti) {
      if (ti > 0) texturesJson << ",";
      texturesJson << "{\"source\":" << textures[ti] << ",\"sampler\":0}";
    }
    json << "\"textures\":[" << texturesJson.str() << "],";
    json << "\"samplers\":[{\"magFilter\":9729,\"minFilter\":9987,\"wrapS\":10497,\"wrapT\":10497}],";
  }
  json << "\"accessors\":[";
  for (size_t ai = 0; ai < accessorJson.size(); ++ai) {
    if (ai > 0) json << ",";
    json << accessorJson[ai];
  }
  json << "],\"bufferViews\":[";
  for (size_t vi = 0; vi < views.size(); ++vi) {
    if (vi > 0) json << ",";
    json << "{\"buffer\":0,\"byteOffset\":" << views[vi].offset << ",\"byteLength\":" << views[vi].length;
    if (views[vi].target >= 0) json << ",\"target\":" << views[vi].target;
    json << "}";
  }
  json << "],\"buffers\":[{\"byteLength\":" << bin.size() << "}]";
  json << "}";

  std::string jsonText = json.str();
  while (jsonText.size() % 4 != 0) jsonText.push_back(' ');
  Align4(bin);
  constexpr size_t kMaxGlbBytes = 256ull * 1024ull * 1024ull;
  if (jsonText.size() > kMaxGlbBytes || bin.size() > kMaxGlbBytes ||
      jsonText.size() > kMaxGlbBytes - 28 || bin.size() > kMaxGlbBytes - 28 - jsonText.size()) return false;
  const size_t totalSize = 28 + jsonText.size() + bin.size();
  if (totalSize > std::numeric_limits<uint32_t>::max()) return false;
  const uint32_t totalLength = static_cast<uint32_t>(totalSize);
  const std::string temporaryPath = path + ".tmp";
  std::ofstream out(temporaryPath, std::ios::binary | std::ios::trunc);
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
  out.close();
  if (!out || std::rename(temporaryPath.c_str(), path.c_str()) != 0) {
    std::remove(temporaryPath.c_str());
    return false;
  }
  return true;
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
  std::string currentName;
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
  const int rootIndex = static_cast<int>(firstNew);
  Object root;
  root.name = UniqueObjectName(doc.state.objects, BaseName(path));
  doc.state.objects.push_back(std::move(root));
  int added = 0;
  for (Group& group : groups) {
    if (group.faces.empty()) continue;
    Mesh mesh;
    mesh.positions = globalPositions;
    mesh.faces = std::move(group.faces);
    CompactMesh(mesh);
    if (mesh.faces.empty()) continue;
    Object object;
    object.name = UniqueObjectName(doc.state.objects, group.name.empty() ? BaseName(path) + " malha" : group.name);
    object.mesh = std::move(mesh);
    object.parent = rootIndex;
    doc.state.objects.push_back(std::move(object));
    added++;
  }
  if (added == 0) {
    doc.state.objects.resize(firstNew);
    return false;
  }
  std::vector<Object*> addedObjects;
  for (size_t i = firstNew; i < doc.state.objects.size(); ++i) addedObjects.push_back(&doc.state.objects[i]);
  NormalizeImportedObjects(addedObjects, doc.state.objects);
  doc.state.active = rootIndex;
  doc.state.sel.Resize(doc.state.objects[rootIndex].mesh);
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
  const size_t firstNew = doc.state.objects.size();
  const int rootIndex = static_cast<int>(firstNew);
  Object root;
  root.name = UniqueObjectName(doc.state.objects, BaseName(path));
  doc.state.objects.push_back(std::move(root));
  Object object;
  object.name = UniqueObjectName(doc.state.objects, BaseName(path) + " malha");
  object.mesh = std::move(mesh);
  object.parent = rootIndex;
  doc.state.objects.push_back(std::move(object));
  NormalizeImportedObjects({&doc.state.objects[firstNew], &doc.state.objects[firstNew + 1]}, doc.state.objects);
  doc.state.active = rootIndex;
  doc.state.sel.Resize(doc.state.objects[rootIndex].mesh);
  return true;
}


// ------------------------------------------------------------------ glTF / GLB import

namespace {

struct JValue {
  enum class Kind { Null, Bool, Number, String, Array, Object };
  Kind kind = Kind::Null;
  bool boolean = false;
  double number = 0.0;
  std::string string;
  std::vector<JValue> array;
  std::unordered_map<std::string, JValue> object;

  const JValue* Get(const char* key) const {
    if (kind != Kind::Object) return nullptr;
    auto it = object.find(key);
    return it == object.end() ? nullptr : &it->second;
  }
  double Num(double fallback = 0.0) const { return kind == Kind::Number ? number : fallback; }
  int Int(int fallback = 0) const { return kind == Kind::Number ? static_cast<int>(number) : fallback; }
  bool Bool(bool fallback = false) const { return kind == Kind::Bool ? boolean : fallback; }
  const std::string& Str() const {
    static const std::string empty;
    return kind == Kind::String ? string : empty;
  }
};

class JParser {
 public:
  JParser(const std::string& input) : src_(input) {}

  bool Parse(JValue& out) {
    pos_ = 0;
    Skip();
    if (!ParseValue(out, 0)) return false;
    Skip();
    return pos_ >= src_.size();
  }

 private:
  const std::string& src_;
  size_t pos_ = 0;

  void Skip() {
    while (pos_ < src_.size()) {
      const char c = src_[pos_];
      if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
        ++pos_;
      } else {
        break;
      }
    }
  }

  bool ParseValue(JValue& out, int depth) {
    if (depth > 128) return false;
    Skip();
    if (pos_ >= src_.size()) return false;
    const char c = src_[pos_];
    if (c == '{') return ParseObject(out, depth + 1);
    if (c == '[') return ParseArray(out, depth + 1);
    if (c == '"') {
      out.kind = JValue::Kind::String;
      return ParseString(out.string);
    }
    if (c == 't') {
      if (src_.compare(pos_, 4, "true") != 0) return false;
      pos_ += 4;
      out.kind = JValue::Kind::Bool;
      out.boolean = true;
      return true;
    }
    if (c == 'f') {
      if (src_.compare(pos_, 5, "false") != 0) return false;
      pos_ += 5;
      out.kind = JValue::Kind::Bool;
      out.boolean = false;
      return true;
    }
    if (c == 'n') {
      if (src_.compare(pos_, 4, "null") != 0) return false;
      pos_ += 4;
      out.kind = JValue::Kind::Null;
      return true;
    }
    if (c == '-' || (c >= '0' && c <= '9')) {
      const char* start = src_.c_str() + pos_;
      char* end = nullptr;
      const double value = std::strtod(start, &end);
      if (end == start) return false;
      pos_ = static_cast<size_t>(end - src_.c_str());
      out.kind = JValue::Kind::Number;
      out.number = value;
      return true;
    }
    return false;
  }

  bool ParseObject(JValue& out, int depth) {
    out.kind = JValue::Kind::Object;
    ++pos_;
    Skip();
    if (pos_ < src_.size() && src_[pos_] == '}') {
      ++pos_;
      return true;
    }
    while (pos_ < src_.size()) {
      Skip();
      std::string key;
      if (!ParseString(key)) return false;
      Skip();
      if (pos_ >= src_.size() || src_[pos_] != ':') return false;
      ++pos_;
      JValue value;
      if (!ParseValue(value, depth)) return false;
      out.object.emplace(std::move(key), std::move(value));
      Skip();
      if (pos_ >= src_.size()) return false;
      if (src_[pos_] == ',') {
        ++pos_;
        continue;
      }
      if (src_[pos_] == '}') {
        ++pos_;
        return true;
      }
      return false;
    }
    return false;
  }

  bool ParseArray(JValue& out, int depth) {
    out.kind = JValue::Kind::Array;
    ++pos_;
    Skip();
    if (pos_ < src_.size() && src_[pos_] == ']') {
      ++pos_;
      return true;
    }
    while (pos_ < src_.size()) {
      JValue value;
      if (!ParseValue(value, depth)) return false;
      out.array.push_back(std::move(value));
      Skip();
      if (pos_ >= src_.size()) return false;
      if (src_[pos_] == ',') {
        ++pos_;
        continue;
      }
      if (src_[pos_] == ']') {
        ++pos_;
        return true;
      }
      return false;
    }
    return false;
  }

  bool ParseString(std::string& out) {
    if (pos_ >= src_.size() || src_[pos_] != '"') return false;
    ++pos_;
    out.clear();
    while (pos_ < src_.size()) {
      const unsigned char c = static_cast<unsigned char>(src_[pos_++]);
      if (c == '"') return true;
      if (c == '\\') {
        if (pos_ >= src_.size()) return false;
        const char esc = src_[pos_++];
        switch (esc) {
          case '"': out += '"'; break;
          case '\\': out += '\\'; break;
          case '/': out += '/'; break;
          case 'b': out += '\b'; break;
          case 'f': out += '\f'; break;
          case 'n': out += '\n'; break;
          case 'r': out += '\r'; break;
          case 't': out += '\t'; break;
          case 'u': {
            if (pos_ + 4 > src_.size()) return false;
            unsigned int code = 0;
            for (int i = 0; i < 4; ++i) {
              const char h = src_[pos_++];
              code <<= 4;
              if (h >= '0' && h <= '9') code |= static_cast<unsigned int>(h - '0');
              else if (h >= 'a' && h <= 'f') code |= static_cast<unsigned int>(h - 'a' + 10);
              else if (h >= 'A' && h <= 'F') code |= static_cast<unsigned int>(h - 'A' + 10);
              else return false;
            }
            if (code >= 0xD800 && code <= 0xDBFF && pos_ + 6 <= src_.size() && src_[pos_] == '\\' &&
                src_[pos_ + 1] == 'u') {
              pos_ += 2;
              unsigned int low = 0;
              for (int i = 0; i < 4; ++i) {
                const char h = src_[pos_++];
                low <<= 4;
                if (h >= '0' && h <= '9') low |= static_cast<unsigned int>(h - '0');
                else if (h >= 'a' && h <= 'f') low |= static_cast<unsigned int>(h - 'a' + 10);
                else if (h >= 'A' && h <= 'F') low |= static_cast<unsigned int>(h - 'A' + 10);
                else return false;
              }
              if (low >= 0xDC00 && low <= 0xDFFF) {
                code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00);
              }
            }
            if (code < 0x80) {
              out += static_cast<char>(code);
            } else if (code < 0x800) {
              out += static_cast<char>(0xC0 | (code >> 6));
              out += static_cast<char>(0x80 | (code & 0x3F));
            } else if (code < 0x10000) {
              out += static_cast<char>(0xE0 | (code >> 12));
              out += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
              out += static_cast<char>(0x80 | (code & 0x3F));
            } else {
              out += static_cast<char>(0xF0 | (code >> 18));
              out += static_cast<char>(0x80 | ((code >> 12) & 0x3F));
              out += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
              out += static_cast<char>(0x80 | (code & 0x3F));
            }
            break;
          }
          default:
            return false;
        }
      } else {
        out += static_cast<char>(c);
      }
    }
    return false;
  }
};

bool ReadWholeFile(const std::string& path, std::vector<uint8_t>& out) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return false;
  in.seekg(0, std::ios::end);
  const std::streamoff size = in.tellg();
  if (size < 0) return false;
  in.seekg(0, std::ios::beg);
  out.resize(static_cast<size_t>(size));
  if (size > 0) in.read(reinterpret_cast<char*>(out.data()), size);
  return static_cast<bool>(in) || size == 0;
}

std::string DirName(const std::string& path) {
  const size_t slash = path.find_last_of("/\\");
  return slash == std::string::npos ? std::string(".") : path.substr(0, slash);
}

std::string UrlDecode(const std::string& in) {
  std::string out;
  out.reserve(in.size());
  for (size_t i = 0; i < in.size(); ++i) {
    if (in[i] == '%' && i + 2 < in.size()) {
      auto hex = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
      };
      const int hi = hex(in[i + 1]);
      const int lo = hex(in[i + 2]);
      if (hi >= 0 && lo >= 0) {
        out += static_cast<char>((hi << 4) | lo);
        i += 2;
        continue;
      }
    }
    out += in[i];
  }
  return out;
}

bool DecodeBase64(const std::string& in, std::vector<uint8_t>& out) {
  static const int8_t table[256] = {
      -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
      -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
      -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 62, -1, -1, -1, 63,
      52, 53, 54, 55, 56, 57, 58, 59, 60, 61, -1, -1, -1, -2, -1, -1,
      -1, 0,  1,  2,  3,  4,  5,  6,  7,  8,  9,  10, 11, 12, 13, 14,
      15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, -1, -1, -1, -1, -1,
      -1, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40,
      41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, -1, -1, -1, -1, -1,
      -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
      -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
      -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
      -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
      -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
      -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
      -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
      -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
  };
  out.clear();
  int accum = 0;
  int bits = 0;
  for (char ch : in) {
    const unsigned char c = static_cast<unsigned char>(ch);
    const int8_t v = table[c];
    if (v == -2) break;
    if (v < 0) continue;
    accum = (accum << 6) | v;
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      out.push_back(static_cast<uint8_t>((accum >> bits) & 0xFF));
    }
  }
  return true;
}

bool DecodeDataUri(const std::string& uri, std::vector<uint8_t>& out) {
  if (uri.rfind("data:", 0) != 0) return false;
  const size_t comma = uri.find(',');
  if (comma == std::string::npos) return false;
  const std::string meta = uri.substr(0, comma);
  const std::string payload = uri.substr(comma + 1);
  if (meta.find(";base64") != std::string::npos) return DecodeBase64(payload, out);
  out.assign(payload.begin(), payload.end());
  return true;
}

std::string BudgetMessage(const char* what, size_t budget) {
  const unsigned long long mb = static_cast<unsigned long long>(budget / (1024ull * 1024ull));
  return std::string("Mem\u00f3ria insuficiente para ") + what + " (or\u00e7amento de " + std::to_string(mb) + " MB)";
}

struct GltfContext {
  JValue root;
  std::vector<std::shared_ptr<std::vector<uint8_t>>> buffers;
};

bool ReadWholeFileLimited(const std::string& path, size_t maxBytes, std::vector<uint8_t>& out) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return false;
  in.seekg(0, std::ios::end);
  const std::streamoff size = in.tellg();
  if (size < 0) return false;
  if (maxBytes > 0 && static_cast<size_t>(size) > maxBytes) return false;
  in.seekg(0, std::ios::beg);
  out.resize(static_cast<size_t>(size));
  if (size > 0) in.read(reinterpret_cast<char*>(out.data()), size);
  return static_cast<bool>(in) || size == 0;
}

bool ReadTextFileLimited(const std::string& path, size_t maxBytes, std::string& out) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return false;
  in.seekg(0, std::ios::end);
  const std::streamoff size = in.tellg();
  if (size < 0) return false;
  if (maxBytes > 0 && static_cast<size_t>(size) > maxBytes) return false;
  in.seekg(0, std::ios::beg);
  out.resize(static_cast<size_t>(size));
  if (size > 0) in.read(out.data(), size);
  return static_cast<bool>(in) || size == 0;
}

uint32_t ReadLe32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) |
         (static_cast<uint32_t>(p[3]) << 24);
}

// Streams the GLB header and chunks straight from disk so a large binary buffer is
// never duplicated in memory during loading.
bool LoadGltfContext(const std::string& path, bool binary, GltfContext& ctx, std::string* error,
                     size_t budgetBytes) {
  std::string jsonText;
  std::shared_ptr<std::vector<uint8_t>> glbBin;
  if (binary) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
      if (error) *error = "Não foi possível abrir o arquivo";
      return false;
    }
    in.seekg(0, std::ios::end);
    const std::streamoff total = in.tellg();
    if (total < 20) {
      if (error) *error = "Arquivo GLB inválido ou incompleto";
      return false;
    }
    if (budgetBytes > 0 && static_cast<size_t>(total) > budgetBytes) {
      if (error) *error = BudgetMessage("abrir este arquivo", budgetBytes);
      return false;
    }
    in.seekg(0, std::ios::beg);
    uint8_t header[12] = {};
    if (!in.read(reinterpret_cast<char*>(header), 12) || std::memcmp(header, "glTF", 4) != 0) {
      if (error) *error = "Arquivo GLB inválido";
      return false;
    }
    const uint64_t declaredLen = ReadLe32(header + 8);
    const uint64_t fileLen = static_cast<uint64_t>(total);
    const uint64_t limit = declaredLen > 0 && declaredLen <= fileLen ? declaredLen : fileLen;
    uint64_t offset = 12;
    while (offset + 8 <= limit) {
      uint8_t ch[8] = {};
      in.seekg(static_cast<std::streamoff>(offset), std::ios::beg);
      if (!in.read(reinterpret_cast<char*>(ch), 8)) break;
      const uint32_t chunkLen = ReadLe32(ch);
      const uint32_t chunkType = ReadLe32(ch + 4);
      offset += 8;
      if (offset + chunkLen > limit) {
        if (error) *error = "Arquivo GLB corrompido";
        return false;
      }
      if (chunkType == 0x4E4F534Au && jsonText.empty()) {
        if (budgetBytes > 0 && chunkLen > budgetBytes) {
          if (error) *error = BudgetMessage("abrir este arquivo", budgetBytes);
          return false;
        }
        jsonText.resize(chunkLen);
        if (chunkLen > 0 && !in.read(jsonText.data(), static_cast<std::streamsize>(chunkLen))) {
          if (error) *error = "Falha ao ler a estrutura do GLB";
          return false;
        }
      } else if (chunkType == 0x004E4942u && !glbBin) {
        if (budgetBytes > 0 && chunkLen > budgetBytes) {
          if (error) *error = BudgetMessage("abrir este arquivo", budgetBytes);
          return false;
        }
        glbBin = std::make_shared<std::vector<uint8_t>>(chunkLen);
        if (chunkLen > 0 && !in.read(reinterpret_cast<char*>(glbBin->data()), static_cast<std::streamsize>(chunkLen))) {
          if (error) *error = "Falha ao ler os dados do GLB";
          return false;
        }
      }
      offset += chunkLen;
    }
    if (jsonText.empty()) {
      if (error) *error = "Arquivo GLB sem estrutura JSON";
      return false;
    }
  } else {
    if (!ReadTextFileLimited(path, budgetBytes, jsonText)) {
      if (error) {
        *error = budgetBytes > 0 ? BudgetMessage("abrir este arquivo", budgetBytes)
                                  : std::string("Não foi possível ler o arquivo GLTF");
      }
      return false;
    }
    if (!jsonText.empty() && static_cast<unsigned char>(jsonText[0]) == 0xEF) {
      if (jsonText.size() >= 3) jsonText.erase(0, 3);
    }
  }
  JParser parser(jsonText);
  if (!parser.Parse(ctx.root) || ctx.root.kind != JValue::Kind::Object) {
    if (error) *error = "JSON do GLTF inválido";
    return false;
  }
  if (ctx.root.Get("asset") == nullptr) {
    if (error) *error = "Arquivo sem cabeçalho glTF";
    return false;
  }
  for (const char* collection : {"buffers", "images"}) {
    const JValue* entries = ctx.root.Get(collection);
    if (!entries || entries->kind != JValue::Kind::Array) continue;
    for (const JValue& entry : entries->array) {
      const JValue* uri = entry.Get("uri");
      if (uri && (uri->kind != JValue::Kind::String ||
                  (!uri->string.empty() && uri->string.rfind("data:", 0) != 0))) {
        if (error) *error = std::string("URI externa não permitida em glTF: ") + collection;
        return false;
      }
    }
  }
  const std::string baseDir = DirName(path);
  const JValue* buffers = ctx.root.Get("buffers");
  if (buffers && buffers->kind == JValue::Kind::Array) {
    ctx.buffers.resize(buffers->array.size());
    for (size_t i = 0; i < buffers->array.size(); ++i) {
      const JValue& b = buffers->array[i];
      const JValue* uri = b.Get("uri");
      if (uri && uri->kind == JValue::Kind::String && !uri->string.empty()) {
        auto data = std::make_shared<std::vector<uint8_t>>();
        if (uri->string.rfind("data:", 0) == 0) {
          if (budgetBytes > 0 && uri->string.size() > budgetBytes * 2) {
            if (error) *error = BudgetMessage("abrir este arquivo", budgetBytes);
            return false;
          }
          if (!DecodeDataUri(uri->string, *data)) {
            if (error) *error = "Dados embutidos inválidos";
            return false;
          }
        } else {
          const std::string rel = UrlDecode(uri->string);
          const std::string full = (rel.size() > 1 && rel[1] == ':') || (!rel.empty() && (rel[0] == '/' || rel[0] == '\\'))
                                       ? rel
                                       : baseDir + "/" + rel;
          if (!ReadWholeFileLimited(full, budgetBytes, *data)) {
            if (error) {
              *error = budgetBytes > 0 ? BudgetMessage("ler um buffer externo do GLTF", budgetBytes)
                                        : std::string("Não foi possível ler um buffer externo do GLTF");
            }
            return false;
          }
        }
        ctx.buffers[i] = std::move(data);
      } else {
        if (!glbBin) {
          if (error) *error = "Buffer do GLB ausente";
          return false;
        }
        ctx.buffers[i] = glbBin;
      }
      const double declared = b.Get("byteLength") ? b.Get("byteLength")->Num(-1.0) : -1.0;
      if (declared > 0.0 && ctx.buffers[i]->size() < static_cast<size_t>(declared)) {
        if (error) *error = "Buffer menor que o declarado no glTF";
        return false;
      }
    }
  }
  return true;
}

int ComponentSize(int componentType) {
  switch (componentType) {
    case 5120: return 1;
    case 5121: return 1;
    case 5122: return 2;
    case 5123: return 2;
    case 5125: return 4;
    case 5126: return 4;
    default: return 0;
  }
}

double ReadComponent(const uint8_t* p, int componentType, bool normalized) {
  switch (componentType) {
    case 5120: {
      const int8_t v = static_cast<int8_t>(*p);
      return normalized ? std::max(static_cast<double>(v) / 127.0, -1.0) : static_cast<double>(v);
    }
    case 5121: {
      const uint8_t v = *p;
      return normalized ? static_cast<double>(v) / 255.0 : static_cast<double>(v);
    }
    case 5122: {
      int16_t v = 0;
      std::memcpy(&v, p, 2);
      return normalized ? std::max(static_cast<double>(v) / 32767.0, -1.0) : static_cast<double>(v);
    }
    case 5123: {
      uint16_t v = 0;
      std::memcpy(&v, p, 2);
      return normalized ? static_cast<double>(v) / 65535.0 : static_cast<double>(v);
    }
    case 5125: {
      uint32_t v = 0;
      std::memcpy(&v, p, 4);
      return normalized ? static_cast<double>(v) / 4294967295.0 : static_cast<double>(v);
    }
    case 5126: {
      float v = 0.0f;
      std::memcpy(&v, p, 4);
      return static_cast<double>(v);
    }
    default: return 0.0;
  }
}

int TypeComponents(const std::string& type) {
  if (type == "SCALAR") return 1;
  if (type == "VEC2") return 2;
  if (type == "VEC3") return 3;
  if (type == "VEC4") return 4;
  if (type == "MAT2") return 4;
  if (type == "MAT3") return 9;
  if (type == "MAT4") return 16;
  return 0;
}

struct AccessorView {
  const uint8_t* data = nullptr;
  int64_t start = 0;
  int64_t stride = 0;
  int count = 0;
  int components = 0;
  int compSize = 0;
  int componentType = 0;
  bool normalized = false;

  const uint8_t* Element(int i) const { return data + start + static_cast<int64_t>(i) * stride; }
};

bool ResolveAccessor(const GltfContext& ctx, int accessorIndex, int wantComponents, AccessorView* out) {
  const JValue* accessors = ctx.root.Get("accessors");
  const JValue* views = ctx.root.Get("bufferViews");
  if (!accessors || !views || accessorIndex < 0 || accessorIndex >= static_cast<int>(accessors->array.size()))
    return false;
  const JValue& acc = accessors->array[accessorIndex];
  const int viewIndex = acc.Get("bufferView") ? acc.Get("bufferView")->Int(-1) : -1;
  if (viewIndex < 0 || viewIndex >= static_cast<int>(views->array.size())) return false;
  const JValue& view = views->array[viewIndex];
  const int bufferIndex = view.Get("buffer") ? view.Get("buffer")->Int(-1) : -1;
  if (bufferIndex < 0 || bufferIndex >= static_cast<int>(ctx.buffers.size()) || !ctx.buffers[bufferIndex]) return false;
  const std::vector<uint8_t>& buffer = *ctx.buffers[bufferIndex];
  const int componentType = acc.Get("componentType") ? acc.Get("componentType")->Int(0) : 0;
  const int compSize = ComponentSize(componentType);
  if (compSize <= 0) return false;
  const int components = TypeComponents(acc.Get("type") ? acc.Get("type")->Str() : std::string());
  if (components <= 0 || (wantComponents > 0 && components != wantComponents)) return false;
  const int count = acc.Get("count") ? acc.Get("count")->Int(0) : 0;
  if (count <= 0 || static_cast<size_t>(count) > buffer.size()) return false;
  const int64_t viewOffset = view.Get("byteOffset") ? static_cast<int64_t>(view.Get("byteOffset")->Num(0.0)) : 0;
  const int64_t accOffset = acc.Get("byteOffset") ? static_cast<int64_t>(acc.Get("byteOffset")->Num(0.0)) : 0;
  int64_t stride = view.Get("byteStride") ? static_cast<int64_t>(view.Get("byteStride")->Num(0.0)) : 0;
  const int64_t elementBytes = static_cast<int64_t>(components) * compSize;
  if (stride <= 0) stride = elementBytes;
  if (stride < elementBytes) return false;
  const int64_t start = viewOffset + accOffset;
  if (start < 0 || start + static_cast<int64_t>(count - 1) * stride + elementBytes > static_cast<int64_t>(buffer.size())) {
    return false;
  }
  out->data = buffer.data();
  out->start = start;
  out->stride = stride;
  out->count = count;
  out->components = components;
  out->compSize = compSize;
  out->componentType = componentType;
  out->normalized = acc.Get("normalized") ? acc.Get("normalized")->Bool(false) : false;
  return true;
}

float ReadAccessorFloat(const AccessorView& view, int i, int c) {
  if (i < 0 || i >= view.count || c < 0 || c >= view.components) return 0.0f;
  return static_cast<float>(ReadComponent(view.Element(i) + c * view.compSize, view.componentType, view.normalized));
}

bool ReadAccessorIndex(const AccessorView& view, int i, uint32_t* out) {
  const uint8_t* p = view.Element(i);
  switch (view.componentType) {
    case 5121: *out = static_cast<uint32_t>(*p); return true;
    case 5123: {
      uint16_t v = 0;
      std::memcpy(&v, p, 2);
      *out = v;
      return true;
    }
    case 5125: {
      uint32_t v = 0;
      std::memcpy(&v, p, 4);
      *out = v;
      return true;
    }
    default: return false;
  }
}

Mat4 NodeLocalMatrix(const JValue& node) {
  const JValue* matrix = node.Get("matrix");
  if (matrix && matrix->kind == JValue::Kind::Array && matrix->array.size() == 16) {
    Mat4 m;
    for (int i = 0; i < 16; ++i) m.m[i] = static_cast<float>(matrix->array[i].Num(0.0));
    return m;
  }
  Vec3 t{0.0f, 0.0f, 0.0f};
  if (const JValue* tr = node.Get("translation")) {
    if (tr->kind == JValue::Kind::Array && tr->array.size() >= 3) {
      t = {static_cast<float>(tr->array[0].Num()), static_cast<float>(tr->array[1].Num()),
           static_cast<float>(tr->array[2].Num())};
    }
  }
  Quat q = QuatIdentity();
  if (const JValue* rot = node.Get("rotation")) {
    if (rot->kind == JValue::Kind::Array && rot->array.size() >= 4) {
      q = QuatNormalize({static_cast<float>(rot->array[0].Num()), static_cast<float>(rot->array[1].Num()),
                         static_cast<float>(rot->array[2].Num()), static_cast<float>(rot->array[3].Num(1.0))});
    }
  }
  Vec3 sc{1.0f, 1.0f, 1.0f};
  if (const JValue* scale = node.Get("scale")) {
    if (scale->kind == JValue::Kind::Array && scale->array.size() >= 3) {
      sc = {static_cast<float>(scale->array[0].Num(1.0)), static_cast<float>(scale->array[1].Num(1.0)),
            static_cast<float>(scale->array[2].Num(1.0))};
    }
  }
  const Vec3 c0 = QuatRotate(q, {sc.x, 0.0f, 0.0f});
  const Vec3 c1 = QuatRotate(q, {0.0f, sc.y, 0.0f});
  const Vec3 c2 = QuatRotate(q, {0.0f, 0.0f, sc.z});
  Mat4 m;
  m.m[0] = c0.x; m.m[1] = c0.y; m.m[2] = c0.z; m.m[3] = 0.0f;
  m.m[4] = c1.x; m.m[5] = c1.y; m.m[6] = c1.z; m.m[7] = 0.0f;
  m.m[8] = c2.x; m.m[9] = c2.y; m.m[10] = c2.z; m.m[11] = 0.0f;
  m.m[12] = t.x; m.m[13] = t.y; m.m[14] = t.z; m.m[15] = 1.0f;
  return m;
}

Material ParseGltfMaterial(const JValue& m) {
  Material mat;
  mat.color = {0.8f, 0.8f, 0.8f};
  mat.roughness = 1.0f;
  mat.metalness = 1.0f;
  const JValue* pbr = m.Get("pbrMetallicRoughness");
  if (pbr) {
    if (const JValue* base = pbr->Get("baseColorFactor")) {
      if (base->kind == JValue::Kind::Array && base->array.size() >= 3) {
        // baseColorFactor is linear, matching how the core stores material colors.
        auto clamp01 = [](double c) { return static_cast<float>(c < 0.0 ? 0.0 : (c > 1.0 ? 1.0 : c)); };
        mat.color = {clamp01(base->array[0].Num(1.0)), clamp01(base->array[1].Num(1.0)),
                     clamp01(base->array[2].Num(1.0))};
        if (base->array.size() >= 4) mat.opacity = clamp01(base->array[3].Num(1.0));
      }
    }
    if (const JValue* r = pbr->Get("roughnessFactor")) mat.roughness = Clamp(static_cast<float>(r->Num(1.0)), 0.0f, 1.0f);
    if (const JValue* met = pbr->Get("metallicFactor")) mat.metalness = Clamp(static_cast<float>(met->Num(1.0)), 0.0f, 1.0f);
  }
  if (const JValue* emissive = m.Get("emissiveFactor")) {
    if (emissive->kind == JValue::Kind::Array && emissive->array.size() >= 3) {
      auto clamp01 = [](double c) { return static_cast<float>(c < 0.0 ? 0.0 : (c > 1.0 ? 1.0 : c)); };
      mat.emissive = {clamp01(emissive->array[0].Num(0.0)), clamp01(emissive->array[1].Num(0.0)),
                      clamp01(emissive->array[2].Num(0.0))};
      mat.emissionStrength = 1.0f;
    }
  }
  if (const JValue* exts = m.Get("extensions")) {
    if (const JValue* strength = exts->Get("KHR_materials_emissive_strength")) {
      if (const JValue* value = strength->Get("emissiveStrength")) {
        mat.emissionStrength = Clamp(static_cast<float>(value->Num(1.0)), 0.0f, 20.0f);
      }
    }
    if (const JValue* unlit = exts->Get("KHR_materials_unlit")) {
      mat.unlit = true;
    }
    if (const JValue* specGloss = exts->Get("KHR_materials_pbrSpecularGlossiness")) {
      if (const JValue* spec = specGloss->Get("specularFactor")) {
        if (spec->kind == JValue::Kind::Array && spec->array.size() >= 3) {
          auto clamp01 = [](double c) { return static_cast<float>(c < 0.0 ? 0.0 : (c > 1.0 ? 1.0 : c)); };
          mat.specularColor = {clamp01(spec->array[0].Num(1.0)), clamp01(spec->array[1].Num(1.0)),
                               clamp01(spec->array[2].Num(1.0))};
        }
      }
      if (const JValue* gloss = specGloss->Get("glossinessFactor")) {
        mat.glossiness = Clamp(static_cast<float>(gloss->Num(1.0)), 0.0f, 1.0f);
      }
      // KHR_materials_pbrSpecularGlossiness: a textura specularGlossinessTexture
      // será tratada no loop de texturas após esta função.
    }
  }
  if (const JValue* alphaMode = m.Get("alphaMode")) {
    if (alphaMode->kind == JValue::Kind::String && alphaMode->string == "BLEND") {
      mat.opacity = std::min(mat.opacity, 1.0f);
    } else {
      mat.opacity = 1.0f;
    }
  }
  return mat;
}

struct ImportBudget {
  size_t vertices = 0;
  size_t triangles = 0;
  // 0 disables the explicit budget and lets the allocator set the physical limit.
  size_t maxBytes = 0;
  size_t usedBytes = 0;
  size_t morphBytes = 0;
};

bool BuildMeshFromPrimitive(const GltfContext& ctx, const JValue& prim, const Mat4& world, Mesh& out,
                            ImportBudget& budget, bool* tooHeavy) {
  const JValue* attrs = prim.Get("attributes");
  if (!attrs) return false;
  const JValue* posNode = attrs->Get("POSITION");
  if (!posNode) return false;
  AccessorView posView;
  if (!ResolveAccessor(ctx, posNode->Int(-1), 3, &posView)) return false;
  const size_t vertexCount = static_cast<size_t>(posView.count);
  if (vertexCount == 0) return false;
  const int mode = prim.Get("mode") ? prim.Get("mode")->Int(4) : 4;
  if (mode != 4 && mode != 5 && mode != 6) return false;
  AccessorView idxView;
  const JValue* idxNode = prim.Get("indices");
  const bool indexed = idxNode != nullptr;
  if (indexed) {
    if (!ResolveAccessor(ctx, idxNode->Int(-1), 1, &idxView)) return false;
    if (idxView.componentType != 5121 && idxView.componentType != 5123 && idxView.componentType != 5125) return false;
  }
  const size_t indexCount = indexed ? static_cast<size_t>(idxView.count) : vertexCount;
  const size_t triCount = mode == 4 ? indexCount / 3 : (indexCount >= 3 ? indexCount - 2 : 0);
  const size_t needBytes = vertexCount * (sizeof(Vec3) + 24) + triCount * (sizeof(Face) + 64);
  if (budget.maxBytes > 0 && (needBytes > budget.maxBytes || budget.usedBytes + needBytes > budget.maxBytes)) {
    *tooHeavy = true;
    return false;
  }
  budget.usedBytes += needBytes;
  budget.vertices += vertexCount;
  budget.triangles += triCount;
  out.positions.resize(vertexCount);
  for (int i = 0; i < posView.count; ++i) {
    const Vec3 lp{ReadAccessorFloat(posView, i, 0), ReadAccessorFloat(posView, i, 1), ReadAccessorFloat(posView, i, 2)};
    const Vec4 p = Mat4MulVec4(world, {lp.x, lp.y, lp.z, 1.0f});
    out.positions[static_cast<size_t>(i)] = {p.x, p.y, p.z};
  }
  out.faces.reserve(triCount);
  bool badIndex = false;
  auto indexAt = [&](size_t i, uint32_t* value) -> bool {
    if (indexed) return ReadAccessorIndex(idxView, static_cast<int>(i), value);
    *value = static_cast<uint32_t>(i);
    return true;
  };
  auto addTri = [&](uint32_t a, uint32_t b, uint32_t c) {
    if (badIndex) return;
    if (a == b || b == c || a == c) return;
    if (a >= vertexCount || b >= vertexCount || c >= vertexCount) {
      badIndex = true;
      return;
    }
    out.faces.push_back(Face{{static_cast<int>(a), static_cast<int>(b), static_cast<int>(c)}});
  };
  if (mode == 4) {
    for (size_t i = 0; i + 2 < indexCount && !badIndex; i += 3) {
      uint32_t a = 0, b = 0, c = 0;
      if (!indexAt(i, &a) || !indexAt(i + 1, &b) || !indexAt(i + 2, &c)) {
        badIndex = true;
        break;
      }
      addTri(a, b, c);
    }
  } else if (mode == 5) {
    uint32_t prev2 = 0;
    uint32_t prev1 = 0;
    for (size_t i = 0; i < indexCount && !badIndex; ++i) {
      uint32_t cur = 0;
      if (!indexAt(i, &cur)) {
        badIndex = true;
        break;
      }
      if (i >= 2) {
        if ((i & 1u) == 0) addTri(prev2, prev1, cur);
        else addTri(prev2, cur, prev1);
      }
      prev2 = prev1;
      prev1 = cur;
    }
  } else {
    uint32_t root = 0;
    uint32_t prev = 0;
    for (size_t i = 0; i < indexCount && !badIndex; ++i) {
      uint32_t cur = 0;
      if (!indexAt(i, &cur)) {
        badIndex = true;
        break;
      }
      if (i == 0) {
        root = cur;
        continue;
      }
      if (i >= 2) addTri(root, prev, cur);
      prev = cur;
    }
  }
  if (badIndex || out.faces.empty()) return false;
  // Preserve TEXCOORD_0 and COLOR_0 as per-corner layers.
  const JValue* uvNode = attrs->Get("TEXCOORD_0");
  AccessorView uvView;
  const bool hasUV = uvNode && ResolveAccessor(ctx, uvNode->Int(-1), 2, &uvView);
  const JValue* colorNode = attrs->Get("COLOR_0");
  AccessorView colorView;
  const bool hasColor = colorNode && ResolveAccessor(ctx, colorNode->Int(-1), 0, &colorView) &&
                        (colorView.components == 3 || colorView.components == 4);
  if (hasUV || hasColor) {
    out.cornerUV.reserve(out.CornerCount());
    out.cornerColor.reserve(out.CornerCount());
    for (const Face& face : out.faces) {
      for (int v : face.v) {
        if (hasUV && v >= 0 && v < uvView.count) {
          out.cornerUV.push_back({ReadAccessorFloat(uvView, v, 0), ReadAccessorFloat(uvView, v, 1)});
        } else {
          out.cornerUV.push_back({0.0f, 0.0f});
        }
        if (hasColor && v >= 0 && v < colorView.count) {
          const float r = ReadAccessorFloat(colorView, v, 0);
          const float g = ReadAccessorFloat(colorView, v, 1);
          const float bl = ReadAccessorFloat(colorView, v, 2);
          const float a = colorView.components == 4 ? ReadAccessorFloat(colorView, v, 3) : 1.0f;
          out.cornerColor.push_back({r, g, bl, a});
        } else {
          out.cornerColor.push_back({1.0f, 1.0f, 1.0f, 1.0f});
        }
      }
    }
    if (!hasUV) out.cornerUV.clear();
    if (!hasColor) out.cornerColor.clear();
    SyncMeshAttributes(out);
  }
  // Keep glTF skin influences as temporary vertex groups. The group names are
  // joint indices and are resolved against the skin when the node is imported.
  const JValue* jointsNode = attrs->Get("JOINTS_0");
  const JValue* weightsNode = attrs->Get("WEIGHTS_0");
  AccessorView jointsView;
  AccessorView weightsView;
  const bool hasSkin = jointsNode && weightsNode &&
                       ResolveAccessor(ctx, jointsNode->Int(-1), 4, &jointsView) &&
                       ResolveAccessor(ctx, weightsNode->Int(-1), 4, &weightsView) &&
                       (jointsView.componentType == 5121 || jointsView.componentType == 5123) &&
                       jointsView.count == posView.count && weightsView.count == posView.count;
  if (hasSkin) {
     std::unordered_map<int, size_t> groupByJoint;
     for (int joint = 0; joint < 4; ++joint) {
       for (int vertex = 0; vertex < posView.count; ++vertex) {
         const int jointIndex = static_cast<int>(ReadAccessorFloat(jointsView, vertex, joint));
         if (jointIndex < 0 || jointIndex >= 4096) continue;
         auto found = groupByJoint.find(jointIndex);
         if (found == groupByJoint.end()) {
           VertexGroup group;
           group.name = "__gltf_joint_" + std::to_string(jointIndex);
           group.weights.assign(out.positions.size(), 0.0f);
           const size_t groupIndex = out.vertexGroups.size();
           out.vertexGroups.push_back(std::move(group));
          groupByJoint.emplace(jointIndex, groupIndex);
          found = groupByJoint.find(jointIndex);
        }
        if (found == groupByJoint.end() || found->second >= out.vertexGroups.size()) continue;
        const size_t groupIndex = found->second;
        if (groupIndex >= out.vertexGroups.size() || static_cast<size_t>(vertex) >= out.vertexGroups[groupIndex].weights.size()) continue;
        out.vertexGroups[groupIndex].weights[static_cast<size_t>(vertex)] +=
            Clamp(ReadAccessorFloat(weightsView, vertex, joint), 0.0f, 1.0f);
      }
    }
  }
  const JValue* targets = prim.Get("targets");
  if (targets) {
    if (targets->kind != JValue::Kind::Array || targets->array.size() > 32) return false;
    const size_t morphBytesPerVertex = targets->array.size() * sizeof(Vec3) * 2;
    constexpr size_t kMorphBudget = 128ull * 1024ull * 1024ull;
    if (morphBytesPerVertex > 0 && vertexCount > (kMorphBudget - std::min(kMorphBudget, budget.morphBytes)) / morphBytesPerVertex) {
      *tooHeavy = true;
      return false;
    }
    const size_t morphBytes = vertexCount * morphBytesPerVertex;
    if (budget.maxBytes > 0 && (morphBytes > budget.maxBytes || budget.usedBytes > budget.maxBytes - morphBytes)) {
      *tooHeavy = true;
      return false;
    }
    budget.morphBytes += morphBytes;
    budget.usedBytes += morphBytes;
    for (const JValue& targetNode : targets->array) {
      MorphTarget target;
      for (const char* unsupported : {"TANGENT"}) {
        if (targetNode.Get(unsupported)) return false;
      }
      if (const JValue* position = targetNode.Get("POSITION")) {
        AccessorView view;
        if (!ResolveAccessor(ctx, position->Int(-1), 3, &view) || view.count != posView.count) return false;
        target.positionDeltas.resize(vertexCount);
        for (int i = 0; i < view.count; ++i) {
          Vec3& delta = target.positionDeltas[static_cast<size_t>(i)];
          delta = {ReadAccessorFloat(view, i, 0), ReadAccessorFloat(view, i, 1), ReadAccessorFloat(view, i, 2)};
          if (!std::isfinite(delta.x) || !std::isfinite(delta.y) || !std::isfinite(delta.z)) return false;
        }
      }
      if (const JValue* normal = targetNode.Get("NORMAL")) {
        AccessorView view;
        if (!ResolveAccessor(ctx, normal->Int(-1), 3, &view) || view.count != posView.count) return false;
        target.normalDeltas.resize(vertexCount);
        for (int i = 0; i < view.count; ++i) {
          Vec3& delta = target.normalDeltas[static_cast<size_t>(i)];
          delta = {ReadAccessorFloat(view, i, 0), ReadAccessorFloat(view, i, 1), ReadAccessorFloat(view, i, 2)};
          if (!std::isfinite(delta.x) || !std::isfinite(delta.y) || !std::isfinite(delta.z)) return false;
        }
      }
      out.morphTargets.push_back(std::move(target));
    }
  }
  // Welding is only worth its temporary memory on small meshes; glTF meshes are already indexed.
  if (out.positions.size() <= 100000 && out.morphTargets.empty()) {
    WeldVertices(out, 1.0e-5f);
    CompactMesh(out);
  }
  return !out.faces.empty();
}

struct ImportNode {
  int nodeIndex = -1;
  int parent = -1;
  std::string name;
  Mat4 local = Mat4Identity();
  int meshIndex = -1;
  int skinIndex = -1;
};

void CollectGltfNode(const GltfContext& ctx, int nodeIndex, int parent, int depth,
                     std::vector<ImportNode>& out, bool* tooHeavy) {
  if (depth > 64 || *tooHeavy) return;
  const JValue* nodes = ctx.root.Get("nodes");
  if (!nodes || nodeIndex < 0 || nodeIndex >= static_cast<int>(nodes->array.size())) return;
  const JValue& node = nodes->array[static_cast<size_t>(nodeIndex)];
  ImportNode entry;
  entry.nodeIndex = nodeIndex;
  entry.parent = parent;
  entry.local = NodeLocalMatrix(node);
  if (const JValue* nm = node.Get("name")) entry.name = nm->Str();
  if (const JValue* meshNode = node.Get("mesh")) entry.meshIndex = meshNode->Int(-1);
  if (const JValue* skinNode = node.Get("skin")) entry.skinIndex = skinNode->Int(-1);
  const int self = static_cast<int>(out.size());
  if (entry.name.empty()) entry.name = "N\u00f3 " + std::to_string(self + 1);
  out.push_back(std::move(entry));
  if (const JValue* children = node.Get("children")) {
    if (children->kind == JValue::Kind::Array) {
      for (const JValue& child : children->array) {
        CollectGltfNode(ctx, child.Int(-1), self, depth + 1, out, tooHeavy);
        if (*tooHeavy) return;
      }
    }
  }
}

bool BuildGltfNodeObject(const GltfContext& ctx, const JValue& meshJ, const std::string& baseName,
                         const std::vector<Material>& materials, Object& object, ImportBudget& budget,
                         bool* tooHeavy) {
  const JValue* prims = meshJ.Get("primitives");
  if (!prims || prims->kind != JValue::Kind::Array) return false;
  Mesh merged;
  std::unordered_map<int, int> slotByMaterial;
  int nextSlot = 0;
  bool anyUV = false;
  bool anyColor = false;
  size_t cornerCount = 0;
  auto appendDeltas = [](std::vector<Vec3>& destination, const std::vector<Vec3>& source, size_t count) {
    if (source.size() == count) destination.insert(destination.end(), source.begin(), source.end());
    else destination.resize(destination.size() + count, Vec3{});
  };
  auto mergeVertexGroups = [&](const Mesh& part, int baseVertex) {
    for (const VertexGroup& source : part.vertexGroups) {
      int target = -1;
      for (size_t i = 0; i < merged.vertexGroups.size(); ++i) {
        if (merged.vertexGroups[i].name == source.name) {
          target = static_cast<int>(i);
          break;
        }
      }
      if (target < 0) {
        VertexGroup group;
        group.name = source.name;
        group.weights.assign(merged.positions.size(), 0.0f);
        merged.vertexGroups.push_back(std::move(group));
        target = static_cast<int>(merged.vertexGroups.size()) - 1;
      }
      auto& weights = merged.vertexGroups[static_cast<size_t>(target)].weights;
      weights.resize(merged.positions.size(), 0.0f);
      for (size_t i = 0; i < source.weights.size() && i < part.positions.size(); ++i) {
        const size_t dst = static_cast<size_t>(baseVertex) + i;
        if (dst < weights.size()) weights[dst] = source.weights[i];
      }
    }
  };
  auto ensureCornerLayers = [&](size_t oldCorners, bool partHasUV, bool partHasColor, const Mesh& part) {
    if (partHasUV && !anyUV) {
      anyUV = true;
      if (merged.cornerUV.size() < oldCorners) merged.cornerUV.resize(oldCorners, Vec2{0.0f, 0.0f});
    }
    if (partHasColor && !anyColor) {
      anyColor = true;
      if (merged.cornerColor.size() < oldCorners) merged.cornerColor.resize(oldCorners, Vec4{1.0f, 1.0f, 1.0f, 1.0f});
    }
    if (anyUV) {
      if (partHasUV && part.cornerUV.size() == part.CornerCount()) {
        merged.cornerUV.insert(merged.cornerUV.end(), part.cornerUV.begin(), part.cornerUV.end());
      } else {
        merged.cornerUV.resize(oldCorners + part.CornerCount(), Vec2{0.0f, 0.0f});
      }
    }
    if (anyColor) {
      if (partHasColor && part.cornerColor.size() == part.CornerCount()) {
        merged.cornerColor.insert(merged.cornerColor.end(), part.cornerColor.begin(), part.cornerColor.end());
      } else {
        merged.cornerColor.resize(oldCorners + part.CornerCount(), Vec4{1.0f, 1.0f, 1.0f, 1.0f});
      }
    }
  };
  for (size_t pi = 0; pi < prims->array.size() && !*tooHeavy; ++pi) {
    const JValue& prim = prims->array[static_cast<size_t>(pi)];
    Mesh part;
    // Keep skinned vertex positions in mesh-local coordinates. The skin matrix
    // already contains the joint world pose and inverse bind transform; baking
    // the node transform here would apply that transform twice for some Blender
    // exports (notably Needles).
    if (!BuildMeshFromPrimitive(ctx, prim, Mat4Identity(), part, budget, tooHeavy)) continue;
    const int matIndex = prim.Get("material") ? prim.Get("material")->Int(-1) : -1;
    const int materialKey = (matIndex >= 0 && matIndex < static_cast<int>(materials.size())) ? matIndex : -1;
    auto found = slotByMaterial.find(materialKey);
    int slot = 0;
    if (found == slotByMaterial.end()) {
      slot = nextSlot++;
      slotByMaterial.emplace(materialKey, slot);
      if (slot == 0) {
        if (materialKey >= 0) object.material = materials[static_cast<size_t>(materialKey)];
      } else {
        Material mat;
        if (materialKey >= 0) mat = materials[static_cast<size_t>(materialKey)];
        object.extraMaterials.push_back(mat);
      }
    } else {
      slot = found->second;
    }
    const size_t oldCorners = cornerCount;
    const bool partHasUV = part.cornerUV.size() == part.CornerCount();
    const bool partHasColor = part.cornerColor.size() == part.CornerCount();
    ensureCornerLayers(oldCorners, partHasUV, partHasColor, part);
    const int baseVertex = static_cast<int>(merged.positions.size());
    if (part.morphTargets.size() > merged.morphTargets.size()) {
      const size_t previousVertices = merged.positions.size();
      merged.morphTargets.resize(part.morphTargets.size());
      for (MorphTarget& target : merged.morphTargets) {
        if (target.positionDeltas.empty() && previousVertices > 0) target.positionDeltas.resize(previousVertices, Vec3{});
        if (target.normalDeltas.empty() && previousVertices > 0) target.normalDeltas.resize(previousVertices, Vec3{});
      }
    }
    for (size_t ti = 0; ti < merged.morphTargets.size(); ++ti) {
      const MorphTarget* source = ti < part.morphTargets.size() ? &part.morphTargets[ti] : nullptr;
      if (source) {
        appendDeltas(merged.morphTargets[ti].positionDeltas, source->positionDeltas, part.positions.size());
        appendDeltas(merged.morphTargets[ti].normalDeltas, source->normalDeltas, part.positions.size());
      } else {
        merged.morphTargets[ti].positionDeltas.resize(merged.morphTargets[ti].positionDeltas.size() + part.positions.size(), Vec3{});
        merged.morphTargets[ti].normalDeltas.resize(merged.morphTargets[ti].normalDeltas.size() + part.positions.size(), Vec3{});
      }
    }
    merged.positions.insert(merged.positions.end(), part.positions.begin(), part.positions.end());
    mergeVertexGroups(part, baseVertex);
    for (Face face : part.faces) {
      for (int& v : face.v) v += baseVertex;
      merged.faces.push_back(std::move(face));
      merged.faceMaterial.push_back(static_cast<uint16_t>(slot));
    }
    cornerCount += part.CornerCount();
  }
  if (merged.faces.empty()) return false;
  bool anyNonZeroSlot = false;
  for (uint16_t slot : merged.faceMaterial) {
    if (slot != 0) {
      anyNonZeroSlot = true;
      break;
    }
  }
  if (!anyNonZeroSlot) merged.faceMaterial.clear();
  if (!merged.morphTargets.empty()) {
    const JValue* weights = meshJ.Get("weights");
    merged.morphWeights.assign(merged.morphTargets.size(), 0.0f);
    if (weights) {
      if (weights->kind != JValue::Kind::Array || weights->array.size() != merged.morphTargets.size()) return false;
      for (size_t i = 0; i < weights->array.size(); ++i) {
        const double value = weights->array[i].Num(std::numeric_limits<double>::quiet_NaN());
        if (!std::isfinite(value) || !std::isfinite(static_cast<float>(value))) return false;
        merged.morphWeights[i] = static_cast<float>(value);
      }
    }
    const JValue* extras = meshJ.Get("extras");
    const JValue* names = extras ? extras->Get("targetNames") : nullptr;
    for (size_t i = 0; i < merged.morphTargets.size(); ++i) {
      if (names && names->kind == JValue::Kind::Array && i < names->array.size()) {
        merged.morphTargets[i].name = names->array[i].Str();
      }
      if (merged.morphTargets[i].name.empty()) merged.morphTargets[i].name = "Morph " + std::to_string(i + 1);
    }
  }
  SyncMeshAttributes(merged);
  object.mesh = std::move(merged);
  return true;
}

bool ImportGltfInternal(Document& doc, const std::string& path, bool binary) {
  GltfContext ctx;
  std::string error;
  if (!LoadGltfContext(path, binary, ctx, &error, doc.MemoryBudget())) {
    doc.lastError = error.empty() ? std::string("Não foi possível ler o arquivo GLB/GLTF") : error;
    return false;
  }
  doc.lastError.clear();
  struct ImportRollback {
    Document& doc;
    size_t objects;
    size_t images;
    size_t lights;
    int active;
    bool committed = false;
    ~ImportRollback() {
      if (committed) return;
      doc.state.objects.resize(objects);
      doc.state.images.resize(images);
      doc.state.lights.resize(lights);
      doc.state.active = active;
    }
  } rollback{doc, doc.state.objects.size(), doc.state.images.size(), doc.state.lights.size(), doc.state.active};

  const JValue* meshesJson = ctx.root.Get("meshes");
  if (!meshesJson || meshesJson->kind != JValue::Kind::Array || meshesJson->array.empty()) {
    doc.lastError = "O arquivo não contém malhas";
    return false;
  }

  std::vector<Material> materials;
  if (const JValue* mats = ctx.root.Get("materials")) {
    if (mats->kind == JValue::Kind::Array) {
      for (const JValue& m : mats->array) materials.push_back(ParseGltfMaterial(m));
    }
  }

  ImportBudget budget;
  budget.maxBytes = doc.MemoryBudget();
  bool tooHeavy = false;
  auto chargeImport = [&](size_t count, size_t elementSize) {
    if (elementSize && count > std::numeric_limits<size_t>::max() / elementSize) {
      tooHeavy = true;
      doc.lastError = "Tamanho do import excede o limite";
      return false;
    }
    const size_t bytes = count * elementSize;
    if (bytes > std::numeric_limits<size_t>::max() - budget.usedBytes ||
        (budget.maxBytes > 0 && (bytes > budget.maxBytes || budget.usedBytes > budget.maxBytes - bytes))) {
      tooHeavy = true;
      doc.lastError = budget.maxBytes > 0 ? BudgetMessage("importar este modelo", budget.maxBytes)
                                          : "Tamanho do import excede o limite";
      return false;
    }
    budget.usedBytes += bytes;
    return true;
  };
  size_t totalAnimationKeys = 0;
  std::vector<ImportNode> importNodes;
  const JValue* scenes = ctx.root.Get("scenes");
  const JValue* nodes = ctx.root.Get("nodes");
  if (scenes && scenes->kind == JValue::Kind::Array && !scenes->array.empty()) {
    int sceneIndex = ctx.root.Get("scene") ? ctx.root.Get("scene")->Int(0) : 0;
    if (sceneIndex < 0 || sceneIndex >= static_cast<int>(scenes->array.size())) sceneIndex = 0;
    const JValue* sceneNodes = scenes->array[static_cast<size_t>(sceneIndex)].Get("nodes");
    if (sceneNodes && sceneNodes->kind == JValue::Kind::Array) {
      for (const JValue& n : sceneNodes->array) {
        CollectGltfNode(ctx, n.Int(-1), -1, 0, importNodes, &tooHeavy);
        if (tooHeavy) break;
      }
    }
  } else if (nodes && nodes->kind == JValue::Kind::Array) {
    std::vector<bool> hasParent(nodes->array.size(), false);
    for (const JValue& node : nodes->array) {
      if (const JValue* children = node.Get("children")) {
        if (children->kind == JValue::Kind::Array) {
          for (const JValue& child : children->array) {
            const int ci = child.Int(-1);
            if (ci >= 0 && ci < static_cast<int>(hasParent.size())) hasParent[static_cast<size_t>(ci)] = true;
          }
        }
      }
    }
    for (int i = 0; i < static_cast<int>(nodes->array.size()) && !tooHeavy; ++i) {
      if (!hasParent[static_cast<size_t>(i)]) CollectGltfNode(ctx, i, -1, 0, importNodes, &tooHeavy);
    }
  }
  if (tooHeavy) {
    doc.lastError = budget.maxBytes > 0 ? BudgetMessage("importar este modelo", budget.maxBytes)
                                         : std::string("Mem\u00f3ria insuficiente para importar este modelo");
    return false;
  }
  // Fallback: meshes without node references.
  if (importNodes.empty()) {
    for (size_t mi = 0; mi < meshesJson->array.size() && !tooHeavy; ++mi) {
      ImportNode entry;
      const JValue& meshJ = meshesJson->array[mi];
      entry.name = meshJ.Get("name") ? meshJ.Get("name")->Str() : std::string("Importado");
      entry.meshIndex = static_cast<int>(mi);
      importNodes.push_back(std::move(entry));
    }
  }
  if (importNodes.empty()) {
    doc.lastError = "Nenhuma malha compat\u00edvel foi encontrada no arquivo";
    return false;
  }

  // Textures referenced by materials are copied into the project as image assets.
  {
    std::unordered_map<int, int> importedImages;
    auto importTexture = [&](int textureIndex) -> int {
      if (textureIndex < 0) return -1;
      const JValue* textures = ctx.root.Get("textures");
      const JValue* images = ctx.root.Get("images");
      if (!textures || textures->kind != JValue::Kind::Array || textureIndex >= static_cast<int>(textures->array.size())) {
        return -1;
      }
      const JValue& texture = textures->array[static_cast<size_t>(textureIndex)];
      int imageIndex = texture.Get("source") ? texture.Get("source")->Int(-1) : -1;
      if (imageIndex < 0) {
        if (const JValue* exts = texture.Get("extensions")) {
          if (const JValue* basis = exts->Get("EXT_texture_webp")) {
            if (const JValue* src = basis->Get("source")) imageIndex = src->Int(-1);
          }
        }
      }
      if (!images || images->kind != JValue::Kind::Array || imageIndex < 0 ||
          imageIndex >= static_cast<int>(images->array.size())) {
        return -1;
      }
      auto cached = importedImages.find(imageIndex);
      if (cached != importedImages.end()) return cached->second;
      const JValue& image = images->array[static_cast<size_t>(imageIndex)];
      std::vector<uint8_t> bytes;
      std::string mime = image.Get("mimeType") ? image.Get("mimeType")->Str() : std::string();
      std::string name = image.Get("name") ? image.Get("name")->Str() : std::string("Textura");
      if (const JValue* uri = image.Get("uri")) {
        if (uri->kind == JValue::Kind::String && !uri->string.empty()) {
          if (uri->string.rfind("data:", 0) == 0) {
            if (uri->string.find("image/png") != std::string::npos) mime = "image/png";
            else if (uri->string.find("image/jpeg") != std::string::npos) mime = "image/jpeg";
            DecodeDataUri(uri->string, bytes);
          } else {
            const std::string rel = UrlDecode(uri->string);
            const std::string baseDir = DirName(path);
            const std::string full = (rel.size() > 1 && rel[1] == ':') || (!rel.empty() && (rel[0] == '/' || rel[0] == '\\'))
                                         ? rel
                                         : baseDir + "/" + rel;
            ReadWholeFileLimited(full, doc.MemoryBudget(), bytes);
            if (mime.empty()) {
              if (rel.size() >= 4 && rel.substr(rel.size() - 4) == ".png") mime = "image/png";
              else if (rel.size() >= 4 && (rel.substr(rel.size() - 4) == ".jpg" || rel.substr(rel.size() - 5) == ".jpeg")) {
                mime = "image/jpeg";
              }
            }
          }
        }
      } else if (const JValue* viewIndexNode = image.Get("bufferView")) {
        const JValue* views = ctx.root.Get("bufferViews");
        const int viewIndex = viewIndexNode->Int(-1);
        if (views && views->kind == JValue::Kind::Array && viewIndex >= 0 &&
            viewIndex < static_cast<int>(views->array.size())) {
          const JValue& view = views->array[static_cast<size_t>(viewIndex)];
          const int bufferIndex = view.Get("buffer") ? view.Get("buffer")->Int(-1) : -1;
          const int64_t offset = view.Get("byteOffset") ? static_cast<int64_t>(view.Get("byteOffset")->Num(0.0)) : 0;
          const int64_t length = view.Get("byteLength") ? static_cast<int64_t>(view.Get("byteLength")->Num(0.0)) : 0;
          if (bufferIndex >= 0 && bufferIndex < static_cast<int>(ctx.buffers.size()) && ctx.buffers[bufferIndex] &&
              offset >= 0 && length > 0 &&
              offset + length <= static_cast<int64_t>(ctx.buffers[bufferIndex]->size())) {
            const auto& buffer = *ctx.buffers[bufferIndex];
            bytes.assign(buffer.begin() + offset, buffer.begin() + offset + length);
            if (mime.empty()) {
              if (bytes.size() >= 8 && bytes[0] == 0x89 && bytes[1] == 'P') mime = "image/png";
              else if (bytes.size() >= 3 && bytes[0] == 0xFF && bytes[1] == 0xD8) mime = "image/jpeg";
            }
          }
        }
      }
      if (bytes.empty()) return -1;
      if (doc.MemoryBudget() > 0) {
        size_t existing = 0;
        for (const ImageAsset& asset : doc.state.images) existing += asset.bytes.size();
        if (existing + bytes.size() > doc.MemoryBudget()) return -1;
      }
      const int added = doc.AddImageAsset(name, mime.empty() ? std::string("image/png") : mime, std::move(bytes));
      importedImages[imageIndex] = added;
      return added;
    };
    if (const JValue* mats = ctx.root.Get("materials")) {
      if (mats->kind == JValue::Kind::Array) {
        for (size_t mi = 0; mi < mats->array.size() && mi < materials.size(); ++mi) {
          const JValue& m = mats->array[mi];
          const JValue* pbr = m.Get("pbrMetallicRoughness");
          if (!pbr) continue;
          auto applyTextureTransform = [&](const JValue* texInfo, Material& mat) {
            if (!texInfo) return;
            if (const JValue* tExts = texInfo->Get("extensions")) {
              if (const JValue* transform = tExts->Get("KHR_texture_transform")) {
                if (const JValue* scale = transform->Get("scale")) {
                  if (scale->kind == JValue::Kind::Array && scale->array.size() >= 2) {
                    mat.scaleU = static_cast<float>(scale->array[0].Num(1.0));
                    mat.scaleV = static_cast<float>(scale->array[1].Num(1.0));
                  }
                }
                if (const JValue* offset = transform->Get("offset")) {
                  if (offset->kind == JValue::Kind::Array && offset->array.size() >= 2) {
                    mat.offsetU = static_cast<float>(offset->array[0].Num(0.0));
                    mat.offsetV = static_cast<float>(offset->array[1].Num(0.0));
                  }
                }
                if (const JValue* rotation = transform->Get("rotation")) {
                  mat.rotation = static_cast<float>(rotation->Num(0.0));
                }
              }
            }
          };
          if (const JValue* baseTex = pbr->Get("baseColorTexture")) {
            const int tex = baseTex->Get("index") ? baseTex->Get("index")->Int(-1) : -1;
            materials[mi].baseColorImage = importTexture(tex);
            applyTextureTransform(baseTex, materials[mi]);
          }
          if (const JValue* mrTex = pbr->Get("metallicRoughnessTexture")) {
            const int tex = mrTex->Get("index") ? mrTex->Get("index")->Int(-1) : -1;
            materials[mi].metallicRoughnessImage = importTexture(tex);
          }
          if (const JValue* normalTex = m.Get("normalTexture")) {
            const int tex = normalTex->Get("index") ? normalTex->Get("index")->Int(-1) : -1;
            materials[mi].normalImage = importTexture(tex);
          }
          // KHR_materials_pbrSpecularGlossiness: specularGlossinessTexture.
          if (const JValue* exts2 = m.Get("extensions")) {
            if (const JValue* specGloss = exts2->Get("KHR_materials_pbrSpecularGlossiness")) {
              if (const JValue* specTex = specGloss->Get("specularGlossinessTexture")) {
                const int tex = specTex->Get("index") ? specTex->Get("index")->Int(-1) : -1;
                materials[mi].metallicRoughnessImage = importTexture(tex);
                applyTextureTransform(specTex, materials[mi]);
              }
            }
          }
        }
      }
    }
  }

  const size_t firstNew = rollback.objects;
  const int rootIndex = static_cast<int>(firstNew);
  const int nodeBase = static_cast<int>(firstNew) + 1;
  Object root;
  root.name = UniqueObjectName(doc.state.objects, BaseName(path));
  doc.state.objects.push_back(std::move(root));
  for (size_t i = 0; i < importNodes.size(); ++i) {
    const ImportNode& node = importNodes[i];
    Object object;
    object.name = UniqueObjectName(doc.state.objects, node.name.empty() ? std::string("Importado") : node.name);
    object.parent = node.parent >= 0 ? nodeBase + node.parent : rootIndex;
    DecomposeMatrixToObject(node.local, object);
    if (node.meshIndex >= 0) {
      const JValue* meshes = ctx.root.Get("meshes");
      if (meshes && meshes->kind == JValue::Kind::Array &&
          node.meshIndex < static_cast<int>(meshes->array.size())) {
        const JValue& meshJ = meshes->array[static_cast<size_t>(node.meshIndex)];
        std::string meshName = node.name;
        if (const JValue* mn = meshJ.Get("name")) {
          if (meshName.empty() || meshName.rfind("N\u00f3 ", 0) == 0) meshName = mn->Str();
        }
        BuildGltfNodeObject(ctx, meshJ, meshName, materials, object, budget, &tooHeavy);
        if (const JValue* sourceNode = node.nodeIndex >= 0 && nodes && node.nodeIndex < static_cast<int>(nodes->array.size())
                                          ? &nodes->array[static_cast<size_t>(node.nodeIndex)] : nullptr) {
          if (const JValue* weights = sourceNode->Get("weights")) {
            if (weights->kind != JValue::Kind::Array || weights->array.size() != object.mesh.morphTargets.size()) {
              doc.lastError = "Pesos morph incompatíveis com os alvos da malha";
              tooHeavy = true;
              break;
            }
            object.mesh.morphWeights.resize(weights->array.size());
            for (size_t wi = 0; wi < weights->array.size(); ++wi) {
              const double value = weights->array[wi].Num(std::numeric_limits<double>::quiet_NaN());
              if (!std::isfinite(value) || !std::isfinite(static_cast<float>(value))) {
                doc.lastError = "Peso morph não finito";
                tooHeavy = true;
                break;
              }
              object.mesh.morphWeights[wi] = static_cast<float>(value);
            }
          }
        }
        if (tooHeavy) break;
      }
    }
    doc.state.objects.push_back(std::move(object));
  }
  if (tooHeavy) {
    doc.state.objects.resize(firstNew);
    if (doc.lastError.empty()) {
      doc.lastError = budget.maxBytes > 0 ? BudgetMessage("importar este modelo", budget.maxBytes)
                                           : std::string("Mem\u00f3ria insuficiente para importar este modelo");
    }
    return false;
  }
  if (doc.state.objects.size() <= firstNew + 1) {
    doc.state.objects.resize(firstNew);
    doc.lastError = "Nenhuma malha compat\u00edvel foi encontrada no arquivo";
    return false;
  }
  std::vector<Object*> added;
  for (size_t i = firstNew; i < doc.state.objects.size(); ++i) added.push_back(&doc.state.objects[i]);

  // Import skins as real Caligo armatures. The mesh importer kept JOINTS_0 and
  // WEIGHTS_0 as temporary groups named by joint index; here those groups are
  // renamed and ordered to match the armature bones used by the evaluator.
  if (const JValue* skins = ctx.root.Get("skins"); skins && skins->kind == JValue::Kind::Array &&
      nodes && nodes->kind == JValue::Kind::Array) {
    auto nodeWorld = [&](int nodeIndex) {
      Mat4 result = Mat4Identity();
      std::vector<int> chain;
      int current = nodeIndex;
      while (current >= 0 && current < static_cast<int>(nodes->array.size()) && chain.size() < 128) {
        chain.push_back(current);
        int parent = -1;
        for (int candidate = 0; candidate < static_cast<int>(nodes->array.size()); ++candidate) {
          const JValue* children = nodes->array[static_cast<size_t>(candidate)].Get("children");
          if (!children || children->kind != JValue::Kind::Array) continue;
          for (const JValue& child : children->array) {
            if (child.Int(-1) == current) { parent = candidate; break; }
          }
          if (parent >= 0) break;
        }
        current = parent;
      }
      for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
        result = Mat4Multiply(result, NodeLocalMatrix(nodes->array[static_cast<size_t>(*it)]));
      }
      return result;
    };
    auto matrixPosition = [](const Mat4& m) { return Vec3{m.m[12], m.m[13], m.m[14]}; };
    for (size_t si = 0; si < skins->array.size(); ++si) {
      const JValue& skin = skins->array[si];
      const JValue* joints = skin.Get("joints");
      if (!joints || joints->kind != JValue::Kind::Array || joints->array.empty() || joints->array.size() > 4096) continue;
      Object armature;
      armature.name = UniqueObjectName(doc.state.objects, skin.Get("name") ? skin.Get("name")->Str() : "Armature");
      armature.isArmature = true;
      // Imported skins are immediately evaluated so changing the timeline
      // visibly updates the bound mesh without requiring a separate pose-mode
      // toggle first.
      armature.armature.poseMode = true;
      armature.armature.frameEnd = 1;
      if (nodes->array.size() > 8192) {
        doc.lastError = "O rig excede o limite de 8192 nós";
        return false;
      }
      if (!chargeImport(nodes->array.size(), sizeof(RigNode)) ||
          !chargeImport(joints->array.size(), sizeof(Bone) + sizeof(std::pair<const int, int>) + 64)) return false;
      armature.armature.nodes.resize(nodes->array.size());
      std::vector<int> importedObjectByNode(nodes->array.size(), -1);
      for (size_t ni = 0; ni < importNodes.size(); ++ni) {
        const int sourceNode = importNodes[ni].nodeIndex;
        if (sourceNode >= 0 && sourceNode < static_cast<int>(importedObjectByNode.size()) && importNodes[ni].meshIndex >= 0) {
          importedObjectByNode[static_cast<size_t>(sourceNode)] = nodeBase + static_cast<int>(ni);
        }
      }
      for (size_t ni = 0; ni < nodes->array.size(); ++ni) {
        RigNode& rigNode = armature.armature.nodes[ni];
        const JValue& sourceNode = nodes->array[ni];
        if (const JValue* name = sourceNode.Get("name")) rigNode.name = name->Str();
        for (size_t parent = 0; parent < nodes->array.size(); ++parent) {
          const JValue* children = nodes->array[parent].Get("children");
          if (!children || children->kind != JValue::Kind::Array) continue;
          if (std::any_of(children->array.begin(), children->array.end(), [ni](const JValue& child) {
                return child.Int(-1) == static_cast<int>(ni);
              })) {
            rigNode.parent = static_cast<int>(parent);
            break;
          }
        }
        Object local;
        DecomposeMatrixToObject(NodeLocalMatrix(sourceNode), local);
        rigNode.translation = local.position;
        rigNode.rotation = local.rotation;
        rigNode.scale = local.scale;
        rigNode.objectIndex = importedObjectByNode[ni];
      }
      std::unordered_map<int, int> boneByNode;
      std::vector<int> boneForJointSlot(joints->array.size(), -1);
      AccessorView inverseBindView;
      const int inverseBindAccessor = skin.Get("inverseBindMatrices") ? skin.Get("inverseBindMatrices")->Int(-1) : -1;
      const bool hasInverseBinds = inverseBindAccessor >= 0 &&
                                   ResolveAccessor(ctx, inverseBindAccessor, 16, &inverseBindView) &&
                                   inverseBindView.count >= static_cast<int>(joints->array.size());
      for (size_t ji = 0; ji < joints->array.size(); ++ji) {
        const int nodeIndex = joints->array[ji].Int(-1);
        if (nodeIndex < 0 || nodeIndex >= static_cast<int>(nodes->array.size())) continue;
        auto duplicate = boneByNode.find(nodeIndex);
        if (duplicate != boneByNode.end()) {
          boneForJointSlot[ji] = duplicate->second;
          continue;
        }
        const int boneIndex = static_cast<int>(armature.armature.bones.size());
        boneByNode[nodeIndex] = boneIndex;
        boneForJointSlot[ji] = boneIndex;
        Bone bone;
        const JValue& node = nodes->array[static_cast<size_t>(nodeIndex)];
        bone.name = node.Get("name") ? node.Get("name")->Str() : "Bone " + std::to_string(ji + 1);
        bone.nodeIndex = nodeIndex;
        armature.armature.nodes[static_cast<size_t>(nodeIndex)].jointIndex = boneIndex;
        const Mat4 worldBind = nodeWorld(nodeIndex);
        const Vec3 head = matrixPosition(worldBind);
        bone.head = head;
        // glTF stores joints as transforms, not Blender-style head/tail
        // segments. Keep the bind transform and derive the tail after the
        // complete joint hierarchy is known below.
        bone.tail = head;
        bone.bindMatrix = worldBind;
        bone.localBindMatrix = NodeLocalMatrix(node);
        bone.localPosition = {bone.localBindMatrix.m[12], bone.localBindMatrix.m[13], bone.localBindMatrix.m[14]};
        bone.localRotation = QuatIdentity();
        if (const JValue* rotation = node.Get("rotation"); rotation && rotation->kind == JValue::Kind::Array && rotation->array.size() >= 4) {
          bone.localRotation = QuatNormalize({static_cast<float>(rotation->array[0].Num()), static_cast<float>(rotation->array[1].Num()),
                                              static_cast<float>(rotation->array[2].Num()), static_cast<float>(rotation->array[3].Num(1.0))});
        }
        bone.localScale = {1.0f, 1.0f, 1.0f};
        if (const JValue* scale = node.Get("scale"); scale && scale->kind == JValue::Kind::Array && scale->array.size() >= 3) {
          bone.localScale = {static_cast<float>(scale->array[0].Num(1.0)), static_cast<float>(scale->array[1].Num(1.0)),
                             static_cast<float>(scale->array[2].Num(1.0))};
        }
        if (hasInverseBinds) {
          for (int c = 0; c < 4; ++c) {
            for (int r = 0; r < 4; ++r) {
              bone.inverseBindMatrix.m[c * 4 + r] = ReadAccessorFloat(inverseBindView, static_cast<int>(ji), c * 4 + r);
            }
          }
          bone.hasSkinMatrices = true;
        }
        armature.armature.bones.push_back(std::move(bone));
      }
      for (size_t ji = 0; ji < joints->array.size(); ++ji) {
        const int nodeIndex = joints->array[ji].Int(-1);
        const int boneIndex = boneForJointSlot[ji];
        if (boneIndex < 0 || boneIndex >= static_cast<int>(armature.armature.bones.size())) continue;
        int parentNode = -1;
        for (int candidate = 0; candidate < static_cast<int>(nodes->array.size()); ++candidate) {
          const JValue* children = nodes->array[static_cast<size_t>(candidate)].Get("children");
          if (!children || children->kind != JValue::Kind::Array) continue;
          for (const JValue& child : children->array) if (child.Int(-1) == nodeIndex) parentNode = candidate;
        }
        auto parent = boneByNode.find(parentNode);
        if (parent != boneByNode.end()) {
          armature.armature.bones[static_cast<size_t>(boneIndex)].parent = parent->second;
          armature.armature.bones[static_cast<size_t>(parent->second)].tail =
              armature.armature.bones[static_cast<size_t>(boneIndex)].head;
        }
      }
      // Complete leaf tails using the joint's bind-space longitudinal axis.
      // There is no tail field in glTF; using the local Y axis is the same
      // convention used by Blender when a joint has no child.
      for (size_t bi = 0; bi < armature.armature.bones.size(); ++bi) {
        Bone& bone = armature.armature.bones[bi];
        if (LengthSq(bone.tail - bone.head) > 1.0e-8f) continue;
        Vec3 axis{bone.bindMatrix.m[4], bone.bindMatrix.m[5], bone.bindMatrix.m[6]};
        float length = Length(axis);
        if (length < 1.0e-5f) {
          axis = {0.0f, 1.0f, 0.0f};
          length = 1.0f;
        }
        float boneLength = length * 0.1f;
        if (bone.parent >= 0 && bone.parent < static_cast<int>(armature.armature.bones.size())) {
          const Bone& parent = armature.armature.bones[static_cast<size_t>(bone.parent)];
          const float parentLength = Length(parent.tail - parent.head);
          if (parentLength > 1.0e-5f) boneLength = parentLength * 0.35f;
        }
        bone.tail = bone.head + axis / length * std::max(boneLength, 0.03f);
      }
      const int armatureIndex = static_cast<int>(doc.state.objects.size());
      doc.state.objects.push_back(std::move(armature));
      for (size_t ni = 0; ni < importNodes.size(); ++ni) {
        if (importNodes[ni].skinIndex != static_cast<int>(si)) continue;
        const int meshObjectIndex = nodeBase + static_cast<int>(ni);
        if (meshObjectIndex < 0 || meshObjectIndex >= static_cast<int>(doc.state.objects.size())) continue;
        Object& meshObject = doc.state.objects[static_cast<size_t>(meshObjectIndex)];
        meshObject.armatureBinding = armatureIndex;
        if (!chargeImport(boneForJointSlot.size(), sizeof(int) + sizeof(Mat4))) return false;
        ArmatureBinding meshBinding;
        meshBinding.armatureIndex = armatureIndex;
        for (int boneIndex : boneForJointSlot) {
          if (boneIndex < 0 || boneIndex >= static_cast<int>(doc.state.objects[static_cast<size_t>(armatureIndex)].armature.bones.size())) {
            doc.lastError = "skin.joints contém referência inválida";
            return false;
          }
          meshBinding.skinJointOrder.push_back(boneIndex);
          meshBinding.inverseBind.push_back(doc.state.objects[static_cast<size_t>(armatureIndex)].armature.bones[static_cast<size_t>(boneIndex)].inverseBindMatrix);
        }
        meshBinding.meshBindWorld = ObjectWorldMatrix(meshObject, doc.state.objects);
        meshObject.armatureBindingData = std::move(meshBinding);
        std::vector<VertexGroup> ordered(doc.state.objects[static_cast<size_t>(armatureIndex)].armature.bones.size());
        for (size_t bi = 0; bi < ordered.size(); ++bi) ordered[bi].name = doc.state.objects[static_cast<size_t>(armatureIndex)].armature.bones[bi].name;
        for (VertexGroup& group : meshObject.mesh.vertexGroups) {
          const std::string prefix = "__gltf_joint_";
          if (group.name.rfind(prefix, 0) != 0) continue;
          const std::string jointText = group.name.substr(prefix.size());
          if (jointText.empty() || jointText.find_first_not_of("0123456789") != std::string::npos) continue;
          const int joint = std::atoi(jointText.c_str());
          if (joint >= 0 && joint < static_cast<int>(boneForJointSlot.size())) {
            const int boneIndex = boneForJointSlot[static_cast<size_t>(joint)];
            if (boneIndex < 0 || boneIndex >= static_cast<int>(ordered.size()) ||
                group.weights.size() != meshObject.mesh.positions.size()) {
              continue;
            }
            ordered[static_cast<size_t>(boneIndex)].weights = std::move(group.weights);
          }
        }
        meshObject.mesh.vertexGroups = std::move(ordered);
      }
      if (const JValue* animations = ctx.root.Get("animations"); animations && animations->kind == JValue::Kind::Array) {
        if (animations->array.size() > 1024) {
          doc.lastError = "O arquivo excede o limite de 1024 actions";
          return false;
        }
        Object& importedArmature = doc.state.objects[static_cast<size_t>(armatureIndex)];
        for (size_t animationIndex = 0; animationIndex < animations->array.size(); ++animationIndex) {
          const JValue& animation = animations->array[animationIndex];
          const JValue* samplers = animation.Get("samplers");
          const JValue* channels = animation.Get("channels");
          if (!samplers || !channels || samplers->kind != JValue::Kind::Array || channels->kind != JValue::Kind::Array) {
            doc.lastError = "Estrutura de animation glTF inválida";
            return false;
          }
          if (!chargeImport(channels->array.size(), sizeof(AnimationTrack) + 32)) return false;
          AnimationAction action;
          action.name = animation.Get("name") ? animation.Get("name")->Str() : "Action " + std::to_string(animationIndex + 1);
          action.frameStart = 1;
          action.frameEnd = 120;
          action.fps = 120.0f;
          bool hasCaligoMetadata = false;
          if (const JValue* extras = animation.Get("extras")) {
            if (const JValue* metadata = extras->Get("caligo")) {
              const double fps = metadata->Get("fps") ? metadata->Get("fps")->Num(std::numeric_limits<double>::quiet_NaN()) : 120.0;
              const double first = metadata->Get("frameStart") ? metadata->Get("frameStart")->Num(std::numeric_limits<double>::quiet_NaN()) : 1.0;
              const double last = metadata->Get("frameEnd") ? metadata->Get("frameEnd")->Num(std::numeric_limits<double>::quiet_NaN()) : 120.0;
              if (!std::isfinite(fps) || fps < 1.0 || fps > 120.0 || !std::isfinite(first) ||
                  first < 1.0 || first > 1000000.0 || std::floor(first) != first || !std::isfinite(last) ||
                  last < first || last > 1000000.0 || std::floor(last) != last) {
                doc.lastError = "Metadata caligo de animation contém range/FPS inválido";
                return false;
              }
              action.fps = static_cast<float>(fps);
              action.frameStart = static_cast<int>(first);
              action.frameEnd = static_cast<int>(last);
              hasCaligoMetadata = true;
            }
          }
          std::unordered_set<uint64_t> destinations;
          int lastFrame = action.frameStart;
          for (const JValue& channel : channels->array) {
            const JValue* target = channel.Get("target");
            const JValue* samplerNode = channel.Get("sampler");
            if (!target || !samplerNode) {
              doc.lastError = "Channel glTF sem target/sampler";
              return false;
            }
            const int targetNode = target->Get("node") ? target->Get("node")->Int(-1) : -1;
            if (targetNode < 0 || targetNode >= static_cast<int>(importedArmature.armature.nodes.size())) {
              doc.lastError = "Channel animation aponta para RigNode inexistente";
              return false;
            }
            const int samplerIndex = samplerNode->Int(-1);
            if (samplerIndex < 0 || samplerIndex >= static_cast<int>(samplers->array.size())) {
              doc.lastError = "Sampler glTF fora dos limites";
              return false;
            }
            const JValue& sampler = samplers->array[static_cast<size_t>(samplerIndex)];
            AccessorView input, output;
            if (!ResolveAccessor(ctx, sampler.Get("input") ? sampler.Get("input")->Int(-1) : -1, 1, &input) ||
                !ResolveAccessor(ctx, sampler.Get("output") ? sampler.Get("output")->Int(-1) : -1, 0, &output) ||
                input.count < 1 || input.count > 100000) {
              doc.lastError = "Accessor de animation inválido";
              return false;
            }
            const std::string pathName = target->Get("path") ? target->Get("path")->Str() : "";
            AnimationTrack track;
            track.nodeIndex = targetNode;
            int componentCount = 0;
            if (pathName == "translation") { track.path = AnimationPath::Translation; componentCount = 3; }
            else if (pathName == "rotation") { track.path = AnimationPath::Rotation; componentCount = 4; }
            else if (pathName == "scale") { track.path = AnimationPath::Scale; componentCount = 3; }
            else if (pathName == "weights") {
              track.path = AnimationPath::Weights;
              const int objectIndex = importedArmature.armature.nodes[static_cast<size_t>(targetNode)].objectIndex;
              if (objectIndex < 0 || objectIndex >= static_cast<int>(doc.state.objects.size())) {
                doc.lastError = "Canal weights não aponta para nó mesh";
                return false;
              }
              componentCount = static_cast<int>(doc.state.objects[static_cast<size_t>(objectIndex)].mesh.morphTargets.size());
              if (componentCount < 1 || output.components != 1 ||
                  static_cast<size_t>(input.count) > std::numeric_limits<size_t>::max() / static_cast<size_t>(componentCount) ||
                  output.count != input.count * componentCount) {
                doc.lastError = "Accessor weights incompatível com o número de morph targets";
                return false;
              }
            } else {
              doc.lastError = "Path de animation glTF não suportado: " + pathName;
              return false;
            }
            const std::string interpolation = sampler.Get("interpolation") ? sampler.Get("interpolation")->Str() : "LINEAR";
            if (interpolation == "CUBICSPLINE") {
              doc.lastError = "Interpolation CUBICSPLINE não é suportada";
              return false;
            }
            if (interpolation != "LINEAR" && interpolation != "STEP") {
              doc.lastError = "Interpolation glTF inválida: " + interpolation;
              return false;
            }
            track.interpolation = interpolation == "STEP" ? AnimationInterpolation::Step : AnimationInterpolation::Linear;
            const uint64_t destination = (static_cast<uint64_t>(targetNode) << 8) | static_cast<uint8_t>(track.path);
            if (!destinations.insert(destination).second) {
              doc.lastError = "Channels glTF duplicados para o mesmo nó e path";
              return false;
            }
            if (track.path != AnimationPath::Weights && (output.count != input.count || output.components != componentCount)) {
              doc.lastError = "Output animation incompatível com o path";
              return false;
            }
            const size_t extraWeightBytes = track.path == AnimationPath::Weights
                                                ? static_cast<size_t>(componentCount) * sizeof(float) : 0;
            if (extraWeightBytes > std::numeric_limits<size_t>::max() - sizeof(AnimationKey) ||
                !chargeImport(static_cast<size_t>(input.count), sizeof(AnimationKey) + extraWeightBytes)) return false;
            if (static_cast<size_t>(input.count) > 1000000 - std::min<size_t>(totalAnimationKeys, 1000000)) {
              doc.lastError = "O arquivo excede o limite de 1000000 keys de animação";
              return false;
            }
            track.keys.reserve(static_cast<size_t>(input.count));
            int previousFrame = 0;
            float previousTime = -1.0f;
            for (int keyIndex = 0; keyIndex < input.count; ++keyIndex) {
              const float time = ReadAccessorFloat(input, keyIndex, 0);
              const double frameValue = static_cast<double>(action.frameStart) + static_cast<double>(time) * action.fps;
              if (!std::isfinite(time) || time < 0.0f || time <= previousTime || !std::isfinite(frameValue) ||
                  frameValue > 1000000.0) {
                doc.lastError = "Times animation inválidos ou fora de limite";
                return false;
              }
              const int frame = static_cast<int>(std::llround(frameValue));
              if (frame <= previousFrame || (hasCaligoMetadata && frame > action.frameEnd) ||
                  totalAnimationKeys >= 1000000) {
                doc.lastError = "Frames animation colidem ou excedem o limite";
                return false;
              }
              previousTime = time;
              previousFrame = frame;
              lastFrame = std::max(lastFrame, frame);
              AnimationKey key;
              key.frame = frame;
              if (track.path == AnimationPath::Weights) {
                key.weights.resize(static_cast<size_t>(componentCount));
                for (int wi = 0; wi < componentCount; ++wi) {
                  const float value = ReadAccessorFloat(output, keyIndex * componentCount + wi, 0);
                  if (!std::isfinite(value)) {
                    doc.lastError = "Valor weights não finito";
                    return false;
                  }
                  key.weights[static_cast<size_t>(wi)] = value;
                }
              } else if (track.path == AnimationPath::Rotation) {
                key.quaternion = QuatNormalize({ReadAccessorFloat(output, keyIndex, 0), ReadAccessorFloat(output, keyIndex, 1),
                                                ReadAccessorFloat(output, keyIndex, 2), ReadAccessorFloat(output, keyIndex, 3)});
                const float norm = key.quaternion.x * key.quaternion.x + key.quaternion.y * key.quaternion.y +
                                   key.quaternion.z * key.quaternion.z + key.quaternion.w * key.quaternion.w;
                if (!std::isfinite(norm) || norm < 1.0e-16f) {
                  doc.lastError = "Quaternion animation inválido";
                  return false;
                }
              } else {
                key.vector = {ReadAccessorFloat(output, keyIndex, 0), ReadAccessorFloat(output, keyIndex, 1),
                              ReadAccessorFloat(output, keyIndex, 2)};
                if (!std::isfinite(key.vector.x) || !std::isfinite(key.vector.y) || !std::isfinite(key.vector.z)) {
                  doc.lastError = "Valor TRS animation não finito";
                  return false;
                }
              }
              track.keys.push_back(std::move(key));
              ++totalAnimationKeys;
            }
            action.tracks.push_back(std::move(track));
          }
          if (!hasCaligoMetadata) action.frameEnd = std::max(120, lastFrame);
          if (action.frameEnd < lastFrame) {
            doc.lastError = "Range de animation menor que seu último key";
            return false;
          }
          importedArmature.armature.actions.push_back(std::move(action));
        }
        if (!importedArmature.armature.actions.empty()) {
          importedArmature.armature.activeAction = 0;
          const AnimationAction& active = importedArmature.armature.actions.front();
          importedArmature.armature.frameStart = active.frameStart;
          importedArmature.armature.frameEnd = active.frameEnd;
          importedArmature.armature.fps = active.fps;
          importedArmature.armature.currentFrame = active.frameStart;
        }
      }
    }
  }
  // Armature insertion can reallocate the scene vector, so rebuild pointers
  // before normalization instead of retaining invalid addresses.
  added.clear();
  for (size_t i = firstNew; i < doc.state.objects.size(); ++i) added.push_back(&doc.state.objects[i]);
  NormalizeImportedObjects(added, doc.state.objects);
  for (size_t oi = firstNew; oi < doc.state.objects.size(); ++oi) {
    Object& object = doc.state.objects[oi];
    if (object.armatureBindingData.armatureIndex >= 0) {
      object.armatureBindingData.meshBindWorld = ObjectWorldMatrix(object, doc.state.objects);
    }
  }

  // KHR_lights_punctual: importar luzes definidas na extensão.
  if (const JValue* exts = ctx.root.Get("extensions")) {
    if (const JValue* klp = exts->Get("KHR_lights_punctual")) {
      if (const JValue* klpLights = klp->Get("lights")) {
        if (klpLights->kind == JValue::Kind::Array) {
          for (const JValue& kl : klpLights->array) {
            Light light;
            if (const JValue* nm = kl.Get("name")) light.name = nm->Str();
            const std::string type = kl.Get("type") ? kl.Get("type")->Str() : std::string("directional");
            if (type == "point") light.type = LightType::Point;
            else if (type == "spot") light.type = LightType::Spot;
            else light.type = LightType::Sun;
            if (const JValue* col = kl.Get("color")) {
              if (col->kind == JValue::Kind::Array && col->array.size() >= 3) {
                auto clamp01 = [](double c) { return static_cast<float>(c < 0.0 ? 0.0 : (c > 1.0 ? 1.0 : c)); };
                light.color = {clamp01(col->array[0].Num(1.0)), clamp01(col->array[1].Num(1.0)),
                               clamp01(col->array[2].Num(1.0))};
              }
            }
            if (const JValue* inten = kl.Get("intensity")) light.intensity = static_cast<float>(inten->Num(1.0));
            if (const JValue* rng = kl.Get("range")) light.range = static_cast<float>(rng->Num(8.0));
            if (const JValue* spot = kl.Get("spot")) {
              if (const JValue* outer = spot->Get("outerConeAngle")) {
                light.spotAngle = static_cast<float>(outer->Num(0.7853981634) * 180.0 / 3.1415926535);
              }
            }
            light.position = {0.0f, 0.0f, 0.0f};
            light.direction = {0.0f, -1.0f, 0.0f};
            doc.state.lights.push_back(std::move(light));
          }
          if (!doc.state.lights.empty()) doc.state.activeLight = static_cast<int>(doc.state.lights.size()) - 1;
        }
      }
    }
  }

  doc.state.active = rootIndex;
  doc.state.sel.Resize(doc.state.objects[rootIndex].mesh);
  rollback.committed = true;
  return true;
}

}  // namespace

bool ImportGLBFile(Document& doc, const std::string& path) {
  return ImportGltfInternal(doc, path, true);
}

bool ImportGLTFFile(Document& doc, const std::string& path) {
  return ImportGltfInternal(doc, path, false);
}

}  // namespace caligo
