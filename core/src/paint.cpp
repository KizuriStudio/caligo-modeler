#include "caligo/paint.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

#include "caligo/sculpt.hpp"
#include "image_io.hpp"

namespace caligo {

struct PaintStrokeState {
  DocumentState before;
  int object = -1;
  int slot = 0;
  int domain = 0;
  int tool = 0;
  bool mask = false;
  bool changed = false;
  int layer = -1;
  int image = -1;
  Vec4 color{1.0f, 1.0f, 1.0f, 1.0f};
  float radius = 12.0f;
  float strength = 1.0f;
  float hardness = 0.5f;
  float lastX = 0.0f;
  float lastY = 0.0f;
  bool hasLast = false;
  int sourceImage = -1;
  float scale = 1.0f;
  float offsetU = 0.0f;
  float offsetV = 0.0f;
  float rotation = 0.0f;
  SculptAccel accel;
  bool accelBuilt = false;
  std::vector<int> vertCornerStart;
  std::vector<int> vertCornerIndices;
};

void PaintStrokeDeleter::operator()(PaintStrokeState* state) const { delete state; }

Document::~Document() = default;

namespace {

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

inline uint8_t ToByte(float v) { return static_cast<uint8_t>(ClampInt(static_cast<int>(v * 255.0f + 0.5f), 0, 255)); }
inline float FromByte(uint8_t v) { return static_cast<float>(v) / 255.0f; }

inline Vec4 Lerp4(const Vec4& a, const Vec4& b, float t) {
  return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t};
}

inline float Luma(const Vec3& c) { return c.x * 0.2126f + c.y * 0.7152f + c.z * 0.0722f; }

float BlendChannel(float dst, float src, int mode) {
  switch (static_cast<PaintBlend>(ClampInt(mode, 0, kMaxPaintBlend))) {
    case PaintBlend::Mix: return src;
    case PaintBlend::Multiply: return dst * src;
    case PaintBlend::Add: return Clamp(dst + src, 0.0f, 1.0f);
    case PaintBlend::Screen: return 1.0f - (1.0f - dst) * (1.0f - src);
    case PaintBlend::Overlay: return dst < 0.5f ? 2.0f * dst * src : 1.0f - 2.0f * (1.0f - dst) * (1.0f - src);
    case PaintBlend::Subtract: return Clamp(dst - src, 0.0f, 1.0f);
    case PaintBlend::Darken: return std::min(dst, src);
    case PaintBlend::Lighten: return std::max(dst, src);
  }
  return src;
}

struct RawView {
  int w = 0;
  int h = 0;
  uint8_t* pixels = nullptr;
};

bool RawAt(const std::vector<ImageAsset>& images, int index, int* w, int* h, const uint8_t** pixels) {
  if (index < 0 || index >= static_cast<int>(images.size())) return false;
  return DecodeRawImage(images[static_cast<size_t>(index)].mime, images[static_cast<size_t>(index)].bytes, w, h,
                        pixels);
}

bool RawAt(DocumentState& state, int index, RawView* out) {
  if (index < 0 || index >= static_cast<int>(state.images.size())) return false;
  ImageAsset& image = state.images[static_cast<size_t>(index)];
  int w = 0;
  int h = 0;
  const uint8_t* pixels = nullptr;
  if (!DecodeRawImage(image.mime, image.bytes, &w, &h, &pixels)) return false;
  out->w = w;
  out->h = h;
  out->pixels = image.bytes.data() + 8;
  return true;
}

bool SampleRaw(const std::vector<ImageAsset>& images, int index, float u, float v, bool wrap, Vec4* out) {
  int w = 0;
  int h = 0;
  const uint8_t* pixels = nullptr;
  if (!RawAt(images, index, &w, &h, &pixels)) return false;
  if (wrap) {
    u = u - std::floor(u);
    v = v - std::floor(v);
  } else {
    u = Clamp(u, 0.0f, 0.999999f);
    v = Clamp(v, 0.0f, 0.999999f);
  }
  const int ix = ClampInt(static_cast<int>(std::floor(u * static_cast<float>(w))), 0, w - 1);
  const int iy = ClampInt(static_cast<int>(std::floor(v * static_cast<float>(h))), 0, h - 1);
  const size_t off = (static_cast<size_t>(iy) * static_cast<size_t>(w) + static_cast<size_t>(ix)) * 4;
  *out = {FromByte(pixels[off]), FromByte(pixels[off + 1]), FromByte(pixels[off + 2]), FromByte(pixels[off + 3])};
  return true;
}

int UpsertRaw(DocumentState& state, const std::string& name, int width, int height, const std::vector<uint8_t>& pixels) {
  std::vector<uint8_t> bytes = EncodeRawImage(width, height, pixels);
  if (bytes.empty()) return -1;
  for (size_t i = 0; i < state.images.size(); ++i) {
    ImageAsset& image = state.images[i];
    if (image.name == name && image.mime == kRawImageMime) {
      image.bytes = std::move(bytes);
      return static_cast<int>(i);
    }
  }
  ImageAsset asset;
  asset.name = name;
  asset.mime = kRawImageMime;
  asset.bytes = std::move(bytes);
  state.images.push_back(std::move(asset));
  return static_cast<int>(state.images.size()) - 1;
}

Material* ActivePaintMaterial(Document& doc, int* outObject = nullptr, int* outSlot = nullptr) {
  Object* obj = doc.ActiveObject();
  if (!obj) return nullptr;
  const int slot = ClampInt(obj->activeMaterialSlot, 0, std::max(0, obj->MaterialCount() - 1));
  if (outObject) *outObject = doc.state.active;
  if (outSlot) *outSlot = slot;
  return &obj->MaterialSlot(slot);
}

void CapturePaintBase(Material& mat) {
  if (!mat.paintLayers.empty()) return;
  mat.paintBaseColor = mat.color;
  mat.paintBaseImage = mat.baseColorImage;
}

void RestorePaintBase(Material& mat) {
  mat.color = mat.paintBaseColor;
  mat.baseColorImage = mat.paintBaseImage;
  mat.mapMode = 0;
  mat.scaleU = 1.0f;
  mat.scaleV = 1.0f;
  mat.offsetU = 0.0f;
  mat.offsetV = 0.0f;
  mat.rotation = 0.0f;
}

std::string PrefixFor(int objectIndex, int slot) {
  return "o" + std::to_string(objectIndex) + "_s" + std::to_string(slot);
}

inline bool Near4(const Vec4& a, const Vec4& b) {
  return std::fabs(a.x - b.x) <= 1.0e-5f && std::fabs(a.y - b.y) <= 1.0e-5f &&
         std::fabs(a.z - b.z) <= 1.0e-5f && std::fabs(a.w - b.w) <= 1.0e-5f;
}

void RefreshMaterial(DocumentState& state, int objectIndex, int slot) {
  if (objectIndex < 0 || objectIndex >= static_cast<int>(state.objects.size())) return;
  Object& obj = state.objects[static_cast<size_t>(objectIndex)];
  if (slot < 0 || slot >= obj.MaterialCount()) return;
  Material& mat = obj.MaterialSlot(slot);
  const std::string prefix = PrefixFor(objectIndex, slot);
  if (mat.useNodes) {
    CompileMaterialGraph(state, mat, prefix);
  } else if (mat.paintLayers.empty()) {
    RestorePaintBase(mat);
  } else {
    ApplyPaintComposite(state, mat, prefix);
  }
}

int AddLayerInternal(DocumentState& state, int objectIndex, int slot, const std::string& layerName, int size) {
  if (objectIndex < 0 || objectIndex >= static_cast<int>(state.objects.size())) return -1;
  Object& obj = state.objects[static_cast<size_t>(objectIndex)];
  if (slot < 0 || slot >= obj.MaterialCount()) return -1;
  Material& mat = obj.MaterialSlot(slot);
  CapturePaintBase(mat);
  size = ClampInt(size <= 0 ? kPaintLayerSize : size, 32, 2048);
  const std::string prefix = PrefixFor(objectIndex, slot);
  int ordinal = static_cast<int>(mat.paintLayers.size());
  const std::string layerPrefix = prefix + "_layer";
  for (const ImageAsset& asset : state.images) {
    if (asset.name.rfind(layerPrefix, 0) != 0) continue;
    const std::string tail = asset.name.substr(layerPrefix.size());
    if (!tail.empty() && tail.find_first_not_of("0123456789") == std::string::npos) {
      ordinal = std::max(ordinal, std::atoi(tail.c_str()) + 1);
    }
  }
  std::string imageName;
  for (;;) {
    imageName = prefix + "_layer" + std::to_string(ordinal);
    bool used = false;
    for (const ImageAsset& asset : state.images) {
      if (asset.name == imageName) {
        used = true;
        break;
      }
    }
    if (!used) break;
    ++ordinal;
  }
  std::vector<uint8_t> pixels(static_cast<size_t>(size) * static_cast<size_t>(size) * 4, 0);
  const int image = UpsertRaw(state, imageName, size, size, pixels);
  if (image < 0) return -1;
  PaintLayer layer;
  layer.name = layerName.empty() ? ("Camada " + std::to_string(mat.paintLayers.size() + 1)) : layerName;
  layer.image = image;
  layer.maskImage = -1;
  layer.opacity = 1.0f;
  layer.blend = 0;
  layer.visible = true;
  layer.maskInvert = false;
  layer.maskStrength = 1.0f;
  mat.paintLayers.push_back(std::move(layer));
  mat.activePaintLayer = static_cast<int>(mat.paintLayers.size()) - 1;
  return mat.activePaintLayer;
}

int EnsureMaskInternal(DocumentState& state, int objectIndex, int slot, int layerIndex) {
  if (objectIndex < 0 || objectIndex >= static_cast<int>(state.objects.size())) return -1;
  Object& obj = state.objects[static_cast<size_t>(objectIndex)];
  if (slot < 0 || slot >= obj.MaterialCount()) return -1;
  Material& mat = obj.MaterialSlot(slot);
  if (layerIndex < 0 || layerIndex >= static_cast<int>(mat.paintLayers.size())) return -1;
  PaintLayer& layer = mat.paintLayers[static_cast<size_t>(layerIndex)];
  if (layer.maskImage >= 0 && layer.maskImage < static_cast<int>(state.images.size())) {
    int w = 0;
    int h = 0;
    const uint8_t* px = nullptr;
    if (RawAt(state.images, layer.maskImage, &w, &h, &px)) return layer.maskImage;
  }
  int w = kPaintLayerSize;
  int h = kPaintLayerSize;
  const uint8_t* px = nullptr;
  std::string baseName = PrefixFor(objectIndex, slot) + "_layer" + std::to_string(layerIndex);
  if (RawAt(state.images, layer.image, &w, &h, &px) && layer.image >= 0) {
    baseName = state.images[static_cast<size_t>(layer.image)].name;
  }
  std::vector<uint8_t> mask(static_cast<size_t>(w) * static_cast<size_t>(h) * 4, 255);
  const int image = UpsertRaw(state, baseName + "_mask", w, h, mask);
  if (image < 0) return -1;
  layer.maskImage = image;
  return image;
}

// ---- Picking helpers ------------------------------------------------------

bool PaintRay(const Document& doc, float x, float y, Vec3* origin, Vec3* dir) {
  if (doc.viewportWidth < 1.0f || doc.viewportHeight < 1.0f) return false;
  const Camera& camera = doc.camera;
  const float aspect = doc.viewportWidth / doc.viewportHeight;
  const float ndcX = (x / doc.viewportWidth) * 2.0f - 1.0f;
  const float ndcY = 1.0f - (y / doc.viewportHeight) * 2.0f;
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

struct PaintHit {
  int face = -1;
  Vec3 local;
  Vec3 world;
  Vec3 normal;
  float wpp = 0.001f;
};

bool HitMesh(const Document& doc, const Object& object, const Mesh& mesh, const SculptAccel& accel, float x, float y,
             PaintHit* out) {
  Vec3 origin;
  Vec3 dir;
  if (!PaintRay(doc, x, y, &origin, &dir)) return false;
  const Mat4 world = ObjectWorldMatrix(object, doc.state.objects);
  Mat4 inv;
  if (!Mat4InvertAffine(world, &inv)) return false;
  const Vec4 lo4 = Mat4MulVec4(inv, {origin.x, origin.y, origin.z, 1.0f});
  const Vec4 ld4 = Mat4MulVec4(inv, {dir.x, dir.y, dir.z, 0.0f});
  const Vec3 lo{lo4.x, lo4.y, lo4.z};
  const Vec3 ld{ld4.x, ld4.y, ld4.z};
  float bestT = 0.0f;
  int bestFace = -1;
  if (!RaycastSculptBvh(mesh, accel, lo, ld, &bestT, &bestFace) || bestFace < 0) return false;
  const Vec3 lp = lo + ld * bestT;
  const Vec4 wp4 = Mat4MulVec4(world, {lp.x, lp.y, lp.z, 1.0f});
  const Vec3 wp{wp4.x, wp4.y, wp4.z};
  const float depth =
      doc.camera.ortho ? doc.camera.distance : std::max(1.0e-3f, Dot(wp - doc.camera.Eye(), doc.camera.Forward()));
  const float th = std::tan(doc.camera.fovDeg * kPi / 360.0f);
  out->face = bestFace;
  out->local = lp;
  out->world = wp;
  out->normal = Normalize(FaceNormal(mesh, bestFace));
  out->wpp = (2.0f * depth * th) / std::max(1.0f, doc.viewportHeight);
  return true;
}

struct FaceSample {
  int corner[3] = {0, 0, 0};
  float weight[3] = {1.0f, 0.0f, 0.0f};
  bool valid = false;
};

FaceSample SampleFace(const Mesh& mesh, int face, const Vec3& point) {
  FaceSample result;
  if (face < 0 || face >= mesh.FaceCount()) return result;
  const Face& f = mesh.faces[static_cast<size_t>(face)];
  const auto tris = TriangulateFace(mesh, face);
  float bestScore = -1.0e9f;
  for (const auto& tri : tris) {
    const Vec3& a = mesh.positions[static_cast<size_t>(tri[0])];
    const Vec3& b = mesh.positions[static_cast<size_t>(tri[1])];
    const Vec3& c = mesh.positions[static_cast<size_t>(tri[2])];
    const Vec3 v0 = b - a;
    const Vec3 v1 = c - a;
    const Vec3 v2 = point - a;
    const float d00 = Dot(v0, v0);
    const float d01 = Dot(v0, v1);
    const float d11 = Dot(v1, v1);
    const float d20 = Dot(v2, v0);
    const float d21 = Dot(v2, v1);
    const float denom = d00 * d11 - d01 * d01;
    float w1 = 1.0f / 3.0f;
    float w2 = 1.0f / 3.0f;
    if (std::fabs(denom) > 1.0e-14f) {
      w1 = (d11 * d20 - d01 * d21) / denom;
      w2 = (d00 * d21 - d01 * d20) / denom;
    }
    const float w0 = 1.0f - w1 - w2;
    const float score = std::min(w0, std::min(w1, w2));
    if (score > bestScore) {
      bestScore = score;
      result.weight[0] = w0;
      result.weight[1] = w1;
      result.weight[2] = w2;
      result.valid = true;
      for (int k = 0; k < 3; ++k) {
        int corner = 0;
        for (int i = 0; i < static_cast<int>(f.v.size()); ++i) {
          if (f.v[static_cast<size_t>(i)] == tri[static_cast<size_t>(k)]) {
            corner = i;
            break;
          }
        }
        result.corner[k] = corner;
      }
    }
  }
  return result;
}

bool HitUV(const Mesh& mesh, int face, const Vec3& local, Vec2* outUV, Vec4* outColor) {
  const FaceSample sample = SampleFace(mesh, face, local);
  if (!sample.valid) return false;
  const bool hasUV = mesh.cornerUV.size() == mesh.CornerCount();
  const bool hasColor = mesh.cornerColor.size() == mesh.CornerCount();
  if (!hasUV && !hasColor) return false;
  const size_t base = CornerOffset(mesh, face);
  Vec2 uv{0.0f, 0.0f};
  Vec4 color{0.0f, 0.0f, 0.0f, 0.0f};
  for (int k = 0; k < 3; ++k) {
    const size_t index = base + static_cast<size_t>(sample.corner[k]);
    if (hasUV) {
      const Vec2& c = mesh.cornerUV[index];
      uv.x += c.x * sample.weight[k];
      uv.y += c.y * sample.weight[k];
    }
    if (hasColor) {
      const Vec4& c = mesh.cornerColor[index];
      color.x += c.x * sample.weight[k];
      color.y += c.y * sample.weight[k];
      color.z += c.z * sample.weight[k];
      color.w += c.w * sample.weight[k];
    }
  }
  if (outUV) *outUV = uv;
  if (outColor) *outColor = color;
  return true;
}

void EnsureVertexColors(Object& object) {
  Mesh& mesh = object.mesh;
  const size_t corners = mesh.CornerCount();
  if (mesh.cornerColor.size() == corners) return;
  mesh.cornerColor.assign(corners, Vec4{1.0f, 1.0f, 1.0f, 1.0f});
  for (int f = 0; f < mesh.FaceCount(); ++f) {
    const int slot = ClampInt(static_cast<int>(FaceMaterialAt(mesh, f)), 0, object.MaterialCount() - 1);
    const Vec3& c = object.MaterialSlot(slot).color;
    const size_t base = CornerOffset(mesh, f);
    for (size_t i = 0; i < mesh.faces[static_cast<size_t>(f)].v.size(); ++i) {
      mesh.cornerColor[base + i] = {c.x, c.y, c.z, 1.0f};
    }
  }
}

void BuildVertexCornerAdjacency(const Mesh& mesh, std::vector<int>& start, std::vector<int>& indices) {
  const int verts = mesh.VertexCount();
  start.assign(static_cast<size_t>(verts) + 1, 0);
  indices.clear();
  indices.reserve(mesh.CornerCount());
  size_t corner = 0;
  for (const Face& face : mesh.faces) {
    for (int v : face.v) {
      if (v >= 0 && v < verts) {
        start[static_cast<size_t>(v) + 1]++;
      }
      ++corner;
    }
  }
  for (int v = 0; v < verts; ++v) start[static_cast<size_t>(v) + 1] += start[static_cast<size_t>(v)];
  indices.assign(mesh.CornerCount(), 0);
  std::vector<int> cursor(start.begin(), start.end() - 1);
  corner = 0;
  for (const Face& face : mesh.faces) {
    for (int v : face.v) {
      if (v >= 0 && v < verts) {
        indices[static_cast<size_t>(cursor[static_cast<size_t>(v)]++)] = static_cast<int>(corner);
      }
      ++corner;
    }
  }
}

Vec2 ProjectUV(const Vec3& local, const Vec3& normal, float scale, float offsetU, float offsetV, float rotation) {
  const float ax = std::fabs(normal.x);
  const float ay = std::fabs(normal.y);
  const float az = std::fabs(normal.z);
  Vec2 p;
  if (az >= ax && az >= ay) {
    p = {local.x, local.y};
  } else if (ax >= ay) {
    p = {local.z, local.y};
  } else {
    p = {local.x, local.z};
  }
  const float c = std::cos(rotation);
  const float s = std::sin(rotation);
  const float u = p.x * c - p.y * s;
  const float v = p.x * s + p.y * c;
  return {u * scale + offsetU, v * scale + offsetV};
}

float DabFalloff(float dist, float hardness) {
  if (dist >= 1.0f) return 0.0f;
  if (dist <= hardness) return 1.0f;
  const float t = (dist - hardness) / std::max(1.0e-4f, 1.0f - hardness);
  const float s = t * t * (3.0f - 2.0f * t);
  return 1.0f - s;
}

void OverPixel(uint8_t* px, const Vec3& src, float alpha) {
  if (alpha <= 0.0f) return;
  const float da = FromByte(px[3]);
  const float oa = alpha + da * (1.0f - alpha);
  if (oa <= 1.0e-6f) {
    px[0] = px[1] = px[2] = px[3] = 0;
    return;
  }
  const float dr = FromByte(px[0]);
  const float dg = FromByte(px[1]);
  const float db = FromByte(px[2]);
  const float r = (src.x * alpha + dr * da * (1.0f - alpha)) / oa;
  const float g = (src.y * alpha + dg * da * (1.0f - alpha)) / oa;
  const float b = (src.z * alpha + db * da * (1.0f - alpha)) / oa;
  px[0] = ToByte(r);
  px[1] = ToByte(g);
  px[2] = ToByte(b);
  px[3] = ToByte(oa);
}

void ComputeUvRadius(const Mesh& mesh, int face, float worldRadius, float* radiusU, float* radiusV) {
  float duPerWorld = 0.0f;
  float dvPerWorld = 0.0f;
  const Face& f = mesh.faces[static_cast<size_t>(face)];
  const int n = static_cast<int>(f.v.size());
  const size_t base = CornerOffset(mesh, face);
  const bool hasUV = mesh.cornerUV.size() == mesh.CornerCount();
  if (hasUV && n >= 2) {
    const Vec3& p0 = mesh.positions[static_cast<size_t>(f.v[0])];
    const Vec2& uv0 = mesh.cornerUV[base];
    for (int i = 1; i < n; ++i) {
      const Vec3& p = mesh.positions[static_cast<size_t>(f.v[static_cast<size_t>(i)])];
      const Vec2& uv = mesh.cornerUV[base + static_cast<size_t>(i)];
      const float len = Length(p - p0);
      if (len <= 1.0e-6f) continue;
      duPerWorld = std::max(duPerWorld, std::fabs(uv.x - uv0.x) / len);
      dvPerWorld = std::max(dvPerWorld, std::fabs(uv.y - uv0.y) / len);
    }
  }
  if (duPerWorld <= 1.0e-6f) duPerWorld = 1.0f;
  if (dvPerWorld <= 1.0e-6f) dvPerWorld = 1.0f;
  *radiusU = std::max(1.0e-5f, worldRadius * duPerWorld);
  *radiusV = std::max(1.0e-5f, worldRadius * dvPerWorld);
}

bool BucketFill(DocumentState& state, int imageIndex, float u, float v, const Vec4& target, bool mask) {
  RawView view;
  if (!RawAt(state, imageIndex, &view)) return false;
  const int w = view.w;
  const int h = view.h;
  int sx = static_cast<int>(std::floor((u - std::floor(u)) * static_cast<float>(w)));
  int sy = static_cast<int>(std::floor((v - std::floor(v)) * static_cast<float>(h)));
  sx = ClampInt(sx, 0, w - 1);
  sy = ClampInt(sy, 0, h - 1);
  auto pixel = [&](int x, int y) { return view.pixels + (static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 4; };
  uint8_t* start = pixel(sx, sy);
  const uint8_t startRgba[4] = {start[0], start[1], start[2], start[3]};
  const float tolerance = 0.12f;
  auto matches = [&](const uint8_t* px) {
    if (mask) return std::fabs(FromByte(px[0]) - FromByte(startRgba[0])) <= tolerance;
    for (int c = 0; c < 4; ++c) {
      if (std::fabs(FromByte(px[c]) - FromByte(startRgba[c])) > tolerance) return false;
    }
    return true;
  };
  uint8_t fill[4] = {ToByte(target.x), ToByte(target.y), ToByte(target.z), ToByte(target.w)};
  if (mask) {
    const uint8_t value = ToByte(Clamp(Luma({target.x, target.y, target.z}), 0.0f, 1.0f));
    for (int c = 0; c < 4; ++c) fill[c] = value;
  }
  std::vector<uint8_t> visited(static_cast<size_t>(w) * static_cast<size_t>(h), 0);
  std::vector<int> stack;
  stack.push_back(sy * w + sx);
  visited[static_cast<size_t>(sy * w + sx)] = 1;
  bool changed = false;
  while (!stack.empty()) {
    const int index = stack.back();
    stack.pop_back();
    const int x = index % w;
    const int y = index / w;
    uint8_t* px = pixel(x, y);
    if (!matches(px)) continue;
    if (px[0] != fill[0] || px[1] != fill[1] || px[2] != fill[2] || px[3] != fill[3]) {
      px[0] = fill[0];
      px[1] = fill[1];
      px[2] = fill[2];
      px[3] = fill[3];
      changed = true;
    }
    const int dx[4] = {1, -1, 0, 0};
    const int dy[4] = {0, 0, 1, -1};
    for (int k = 0; k < 4; ++k) {
      const int nx = x + dx[k];
      const int ny = y + dy[k];
      if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
      const size_t ni = static_cast<size_t>(ny * w + nx);
      if (visited[ni]) continue;
      visited[ni] = 1;
      if (matches(pixel(nx, ny))) stack.push_back(ny * w + nx);
    }
  }
  return changed;
}

bool ApplyPaintDab(Document& doc, PaintStrokeState& st, float x, float y) {
  Object* obj = doc.ActiveObject();
  if (!obj || !doc.ObjectIsVisible(doc.state.active)) return false;
  const Mesh& mesh = obj->mesh;
  if (st.domain == static_cast<int>(PaintDomain::Texture)) {
    if (!st.accelBuilt) {
      BuildPickAccel(mesh, st.accel);
      st.accelBuilt = true;
    }
    PaintHit hit;
    if (!HitMesh(doc, *obj, mesh, st.accel, x, y, &hit)) return false;
    Vec2 uv;
    if (!HitUV(mesh, hit.face, hit.local, &uv, nullptr)) return false;
    RawView view;
    if (!RawAt(doc.state, st.image, &view)) return false;
    if (st.tool == static_cast<int>(PaintTool::Fill)) {
      if (BucketFill(doc.state, st.image, uv.x, uv.y, st.color, st.mask)) {
        st.changed = true;
        return true;
      }
      return false;
    }
    float radiusU = 0.05f;
    float radiusV = 0.05f;
    ComputeUvRadius(mesh, hit.face, st.radius * hit.wpp, &radiusU, &radiusV);
    const float cu = uv.x - std::floor(uv.x);
    const float cv = uv.y - std::floor(uv.y);
    const float cx = cu * static_cast<float>(view.w);
    const float cy = cv * static_cast<float>(view.h);
    float rx = Clamp(radiusU * static_cast<float>(view.w), 0.75f, static_cast<float>(view.w) * 0.5f);
    float ry = Clamp(radiusV * static_cast<float>(view.h), 0.75f, static_cast<float>(view.h) * 0.5f);
    if (!std::isfinite(rx) || rx <= 0.0f) rx = 1.0f;
    if (!std::isfinite(ry) || ry <= 0.0f) ry = 1.0f;
    const int x0 = static_cast<int>(std::floor(cx - rx));
    const int x1 = static_cast<int>(std::ceil(cx + rx));
    const int y0 = static_cast<int>(std::floor(cy - ry));
    const int y1 = static_cast<int>(std::ceil(cy + ry));
    if (x1 - x0 > view.w * 2 || y1 - y0 > view.h * 2) return false;
    Vec3 projectColor{st.color.x, st.color.y, st.color.z};
    if (st.tool == static_cast<int>(PaintTool::Project)) {
      const Vec2 puv = ProjectUV(hit.local, hit.normal, st.scale, st.offsetU, st.offsetV, st.rotation);
      Vec4 sampled{0.0f, 0.0f, 0.0f, 1.0f};
      if (!SampleRaw(doc.state.images, st.sourceImage, puv.x, puv.y, true, &sampled)) return false;
      projectColor = {sampled.x, sampled.y, sampled.z};
    }
    const float maskValue = Luma({st.color.x, st.color.y, st.color.z});
    bool touched = false;
    for (int ty = y0; ty <= y1; ++ty) {
      const float dy = (static_cast<float>(ty) + 0.5f - cy) / ry;
      const float dy2 = dy * dy;
      if (dy2 >= 1.0f) continue;
      for (int tx = x0; tx <= x1; ++tx) {
        const float dx = (static_cast<float>(tx) + 0.5f - cx) / rx;
        const float dist = std::sqrt(dx * dx + dy2);
        const float falloff = DabFalloff(dist, st.hardness);
        if (falloff <= 0.0f) continue;
        const int wx = ((tx % view.w) + view.w) % view.w;
        const int wy = ((ty % view.h) + view.h) % view.h;
        uint8_t* px = view.pixels +
                      (static_cast<size_t>(wy) * static_cast<size_t>(view.w) + static_cast<size_t>(wx)) * 4;
        const float alpha = Clamp(st.strength * falloff * st.color.w, 0.0f, 1.0f);
        if (alpha <= 0.0f) continue;
        if (st.mask) {
          const float dst = FromByte(px[0]);
          float value = dst;
          if (st.tool == static_cast<int>(PaintTool::Eraser)) value = dst * (1.0f - alpha);
          else value = dst + (maskValue - dst) * alpha;
          const uint8_t b = ToByte(Clamp(value, 0.0f, 1.0f));
          px[0] = px[1] = px[2] = b;
          px[3] = 255;
        } else if (st.tool == static_cast<int>(PaintTool::Eraser)) {
          px[3] = ToByte(FromByte(px[3]) * (1.0f - alpha));
        } else {
          OverPixel(px, projectColor, alpha);
        }
        touched = true;
      }
    }
    if (touched) st.changed = true;
    return true;
  }

  // Vertex paint (corner or shared vertex domain).
  if (!st.accelBuilt) {
    BuildSculptAccel(mesh, st.accel);
    BuildVertexCornerAdjacency(mesh, st.vertCornerStart, st.vertCornerIndices);
    st.accelBuilt = true;
  }
  PaintHit hit;
  if (!HitMesh(doc, *obj, mesh, st.accel, x, y, &hit)) return false;
  const float avgScale =
      std::max(1.0e-4f, (std::fabs(obj->scale.x) + std::fabs(obj->scale.y) + std::fabs(obj->scale.z)) / 3.0f);
  const float radiusLocal = std::max(1.0e-5f, st.radius * hit.wpp / avgScale);
  EnsureVertexColors(*obj);
  Mesh& editable = obj->mesh;
  std::vector<int> nearby;
  GatherNearbyVertices(st.accel, hit.local, radiusLocal, nearby);
  if (nearby.empty()) {
    // Small meshes may have no vertex inside a narrow brush; still paint the
    // closest vertex of the hit face when it falls within twice the radius.
    const Face& face = editable.faces[static_cast<size_t>(hit.face)];
    for (int v : face.v) {
      if (v >= 0 && v < editable.VertexCount() && Length(editable.positions[static_cast<size_t>(v)] - hit.local) < radiusLocal * 2.0f) {
        nearby.push_back(v);
      }
    }
  }
  bool touched = false;
  const int verts = editable.VertexCount();
  for (int v : nearby) {
    if (v < 0 || v >= verts) continue;
    const float dist = Length(editable.positions[static_cast<size_t>(v)] - hit.local) / radiusLocal;
    const float falloff = DabFalloff(dist, st.hardness);
    if (falloff <= 0.0f) continue;
    const float alpha = Clamp(st.strength * falloff * st.color.w, 0.0f, 1.0f);
    if (alpha <= 0.0f) continue;
    const int begin = st.vertCornerStart[static_cast<size_t>(v)];
    const int end = st.vertCornerStart[static_cast<size_t>(v) + 1];
    if (begin >= end) continue;
    if (st.domain == static_cast<int>(PaintDomain::Vertex)) {
      Vec4 avg{0.0f, 0.0f, 0.0f, 0.0f};
      for (int c = begin; c < end; ++c) {
        const Vec4& col = editable.cornerColor[static_cast<size_t>(st.vertCornerIndices[static_cast<size_t>(c)])];
        avg.x += col.x;
        avg.y += col.y;
        avg.z += col.z;
        avg.w += col.w;
      }
      const float inv = 1.0f / static_cast<float>(end - begin);
      avg.x *= inv;
      avg.y *= inv;
      avg.z *= inv;
      avg.w *= inv;
      const Vec4 next = Lerp4(avg, st.color, alpha);
      for (int c = begin; c < end; ++c) {
        editable.cornerColor[static_cast<size_t>(st.vertCornerIndices[static_cast<size_t>(c)])] = next;
      }
    } else {
      for (int c = begin; c < end; ++c) {
        Vec4& col = editable.cornerColor[static_cast<size_t>(st.vertCornerIndices[static_cast<size_t>(c)])];
        col = Lerp4(col, st.color, alpha);
      }
    }
    touched = true;
  }
  if (touched) st.changed = true;
  return true;
}

bool BeginTextureStroke(Document& doc, PaintStrokeState& st) {
  Object* obj = doc.ActiveObject();
  if (!obj) return false;
  Material& mat = obj->MaterialSlot(st.slot);
  if (st.tool == static_cast<int>(PaintTool::Eyedropper) || st.tool == static_cast<int>(PaintTool::Filter)) return false;
  int layerIndex = mat.activePaintLayer;
  if (layerIndex < 0 || layerIndex >= static_cast<int>(mat.paintLayers.size())) {
    layerIndex = AddLayerInternal(doc.state, st.object, st.slot, std::string(), kPaintLayerSize);
    if (layerIndex < 0) return false;
  }
  st.layer = layerIndex;
  PaintLayer& layer = mat.paintLayers[static_cast<size_t>(layerIndex)];
  if (st.mask) {
    const int maskImage = EnsureMaskInternal(doc.state, st.object, st.slot, layerIndex);
    if (maskImage < 0) return false;
    st.image = maskImage;
  } else {
    int w = 0;
    int h = 0;
    const uint8_t* px = nullptr;
    if (!RawAt(doc.state.images, layer.image, &w, &h, &px)) {
      std::vector<uint8_t> pixels(static_cast<size_t>(kPaintLayerSize) * static_cast<size_t>(kPaintLayerSize) * 4, 0);
      const std::string name = PrefixFor(st.object, st.slot) + "_layer" + std::to_string(layerIndex);
      layer.image = UpsertRaw(doc.state, name, kPaintLayerSize, kPaintLayerSize, pixels);
      if (layer.image < 0) return false;
    }
    st.image = layer.image;
  }
  if (st.tool == static_cast<int>(PaintTool::Project)) {
    int sw = 0;
    int sh = 0;
    const uint8_t* spx = nullptr;
    if (!RawAt(doc.state.images, st.sourceImage, &sw, &sh, &spx)) return false;
  }
  return true;
}

bool InitializeStroke(Document& doc, PaintStrokePtr& st, float x, float y) {
  Object* obj = doc.ActiveObject();
  if (!obj) return false;
  if (st->domain == static_cast<int>(PaintDomain::Texture)) {
    if (!BeginTextureStroke(doc, *st)) return false;
  } else {
    BuildSculptAccel(obj->mesh, st->accel);
    BuildVertexCornerAdjacency(obj->mesh, st->vertCornerStart, st->vertCornerIndices);
    st->accelBuilt = true;
  }
  if (!ApplyPaintDab(doc, *st, x, y)) {
    // A miss should not leave an empty auto-created layer behind.
    doc.state = st->before;
    doc.InvalidateEvaluation();
    return false;
  }
  return true;
}

void SetCursorAt(PaintStrokeState& st, float x, float y) {
  st.lastX = x;
  st.lastY = y;
  st.hasLast = true;
}

// ---- Bake helpers ---------------------------------------------------------

struct BakeOccluder {
  const Mesh* mesh = nullptr;
  Mat4 world = Mat4Identity();
  Mat4 inv = Mat4Identity();
  SculptAccel accel;
};

bool RaycastWorld(const std::vector<BakeOccluder>& occluders, const Vec3& origin, const Vec3& dir, float maxDist) {
  for (const BakeOccluder& occ : occluders) {
    const Vec4 lo4 = Mat4MulVec4(occ.inv, {origin.x, origin.y, origin.z, 1.0f});
    const Vec4 ld4 = Mat4MulVec4(occ.inv, {dir.x, dir.y, dir.z, 0.0f});
    float t = 0.0f;
    int face = -1;
    if (RaycastSculptBvh(*occ.mesh, occ.accel, {lo4.x, lo4.y, lo4.z}, {ld4.x, ld4.y, ld4.z}, &t, &face)) {
      if (t > 1.0e-4f && t < maxDist) return true;
    }
  }
  return false;
}

Vec3 SampleBaseAlbedo(const DocumentState& state, const Material& mat, const Mesh& mesh, float u, float v,
                      const Vec4* cornerColor) {
  Vec3 base = mat.color;
  const bool hasCorner = mesh.cornerColor.size() == mesh.CornerCount() && cornerColor != nullptr;
  if (hasCorner) base = {cornerColor->x, cornerColor->y, cornerColor->z};
  int w = 0;
  int h = 0;
  const uint8_t* px = nullptr;
  Vec4 tex{1.0f, 1.0f, 1.0f, 1.0f};
  if (RawAt(state.images, mat.baseColorImage, &w, &h, &px)) {
    if (SampleRaw(state.images, mat.baseColorImage, u, v, true, &tex)) {
      base.x *= tex.x;
      base.y *= tex.y;
      base.z *= tex.z;
    }
  }
  return {Clamp(base.x, 0.0f, 1.0f), Clamp(base.y, 0.0f, 1.0f), Clamp(base.z, 0.0f, 1.0f)};
}

Vec3 EvaluateLights(const DocumentState& state, const Vec3& position, const Vec3& normal) {
  const std::vector<Light> lights = state.lights.empty() ? DefaultLights() : state.lights;
  Vec3 sum{0.0f, 0.0f, 0.0f};
  for (const Light& light : lights) {
    if (!light.visible) continue;
    Vec3 toLight{0.0f, 0.0f, 0.0f};
    float atten = 1.0f;
    if (light.type == LightType::Sun) {
      toLight = Normalize(light.direction * -1.0f);
    } else {
      const Vec3 delta = light.position - position;
      const float dist = Length(delta);
      if (dist <= 1.0e-5f) continue;
      if (light.range > 1.0e-5f && dist > light.range) continue;
      toLight = delta / dist;
      if (light.range > 1.0e-5f) {
        const float f = 1.0f - dist / light.range;
        atten = f * f;
      }
      if (light.type == LightType::Spot) {
        const Vec3 dir = Normalize(light.direction);
        const float cosAngle = Dot(toLight * -1.0f, dir);
        const float limit = std::cos(light.spotAngle * kPi / 180.0f);
        if (cosAngle < limit) continue;
        const float edge = std::min(1.0f, (cosAngle - limit) / std::max(1.0e-4f, 1.0f - limit));
        atten *= edge * edge * (3.0f - 2.0f * edge);
      }
    }
    const float ndl = std::max(0.0f, Dot(normal, toLight));
    if (ndl <= 0.0f) continue;
    const float k = light.intensity * ndl * atten;
    sum.x += light.color.x * k;
    sum.y += light.color.y * k;
    sum.z += light.color.z * k;
  }
  return {Clamp(sum.x, 0.0f, 4.0f), Clamp(sum.y, 0.0f, 4.0f), Clamp(sum.z, 0.0f, 4.0f)};
}

}  // namespace

// ---- Public paint layer API ------------------------------------------------

int ComposePaintLayers(DocumentState& state, const Material& material, const std::string& prefix,
                       const Vec3& baseColor, int baseImage, int* outWidth, int* outHeight) {
  int width = 0;
  int height = 0;
  for (const PaintLayer& layer : material.paintLayers) {
    int w = 0;
    int h = 0;
    const uint8_t* px = nullptr;
    if (RawAt(state.images, layer.image, &w, &h, &px)) {
      width = w;
      height = h;
      break;
    }
  }
  if (width <= 0 || height <= 0) return -1;
  std::vector<uint8_t> out(static_cast<size_t>(width) * static_cast<size_t>(height) * 4, 255);
  int baseW = 0;
  int baseH = 0;
  const uint8_t* basePx = nullptr;
  const bool hasBase = RawAt(state.images, baseImage, &baseW, &baseH, &basePx);
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(width);
      const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(height);
      Vec3 rgb = baseColor;
      if (hasBase) {
        Vec4 sampled{0.0f, 0.0f, 0.0f, 1.0f};
        if (SampleRaw(state.images, baseImage, u, v, true, &sampled)) rgb = {sampled.x, sampled.y, sampled.z};
      }
      for (const PaintLayer& layer : material.paintLayers) {
        if (!layer.visible) continue;
        int lw = 0;
        int lh = 0;
        const uint8_t* lpx = nullptr;
        if (!RawAt(state.images, layer.image, &lw, &lh, &lpx)) continue;
        const int lx = ClampInt(static_cast<int>(std::floor(u * static_cast<float>(lw))), 0, lw - 1);
        const int ly = ClampInt(static_cast<int>(std::floor(v * static_cast<float>(lh))), 0, lh - 1);
        const uint8_t* px = lpx + (static_cast<size_t>(ly) * static_cast<size_t>(lw) + static_cast<size_t>(lx)) * 4;
        float alpha = FromByte(px[3]) * Clamp(layer.opacity, 0.0f, 1.0f);
        if (alpha <= 0.0f) continue;
        int mw = 0;
        int mh = 0;
        const uint8_t* mpx = nullptr;
        if (RawAt(state.images, layer.maskImage, &mw, &mh, &mpx)) {
          const int mx = ClampInt(static_cast<int>(std::floor(u * static_cast<float>(mw))), 0, mw - 1);
          const int my = ClampInt(static_cast<int>(std::floor(v * static_cast<float>(mh))), 0, mh - 1);
          float m = FromByte(mpx[(static_cast<size_t>(my) * static_cast<size_t>(mw) + static_cast<size_t>(mx)) * 4]);
          if (layer.maskInvert) m = 1.0f - m;
          const float strength = Clamp(layer.maskStrength, 0.0f, 1.0f);
          m = 1.0f - strength + strength * m;
          alpha *= m;
        }
        if (alpha <= 0.0f) continue;
        const Vec3 src{FromByte(px[0]), FromByte(px[1]), FromByte(px[2])};
        const float r = BlendChannel(rgb.x, src.x, layer.blend);
        const float g = BlendChannel(rgb.y, src.y, layer.blend);
        const float b = BlendChannel(rgb.z, src.z, layer.blend);
        rgb.x = rgb.x + (r - rgb.x) * alpha;
        rgb.y = rgb.y + (g - rgb.y) * alpha;
        rgb.z = rgb.z + (b - rgb.z) * alpha;
      }
      const size_t off = (static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)) * 4;
      out[off] = ToByte(rgb.x);
      out[off + 1] = ToByte(rgb.y);
      out[off + 2] = ToByte(rgb.z);
      out[off + 3] = 255;
    }
  }
  const int index = UpsertRaw(state, prefix + "_paint", width, height, out);
  if (index >= 0) {
    if (outWidth) *outWidth = width;
    if (outHeight) *outHeight = height;
  }
  return index;
}

bool ApplyPaintComposite(DocumentState& state, Material& material, const std::string& prefix) {
  if (material.paintLayers.empty()) return false;
  const int image = ComposePaintLayers(state, material, prefix, material.paintBaseColor, material.paintBaseImage);
  if (image < 0) return false;
  material.baseColorImage = image;
  material.color = {1.0f, 1.0f, 1.0f};
  material.mapMode = 0;
  material.scaleU = 1.0f;
  material.scaleV = 1.0f;
  material.offsetU = 0.0f;
  material.offsetV = 0.0f;
  material.rotation = 0.0f;
  return true;
}

// ---- Document paint state --------------------------------------------------

void Document::ResetPaintState() {
  paintStroke.reset();
  paintMode = false;
  paintDomain = 0;
}

void Document::SetPaintMode(bool on) {
  if (paintStroke) PaintEndStroke(true);
  if (on && sculptMode) SetSculptMode(false);
  paintMode = on;
  ++revision;
}

void Document::SetPaintDomain(int domain) {
  if (paintStroke) PaintEndStroke(true);
  paintDomain = ClampInt(domain, 0, 2);
  ++revision;
}

int Document::PaintAddLayer(const std::string& layerName, int size) {
  int oi = -1;
  int slot = 0;
  if (!ActivePaintMaterial(*this, &oi, &slot)) return -1;
  const DocumentState before = state;
  const int index = AddLayerInternal(state, oi, slot, layerName, size);
  if (index < 0) {
    state = before;
    return -1;
  }
  RefreshMaterial(state, oi, slot);
  PushUndo(before, "Adicionar camada de pintura");
  return index;
}

bool Document::PaintRemoveLayer(int index) {
  int oi = -1;
  int slot = 0;
  Material* mat = ActivePaintMaterial(*this, &oi, &slot);
  if (!mat || index < 0 || index >= static_cast<int>(mat->paintLayers.size())) return false;
  const DocumentState before = state;
  mat = ActivePaintMaterial(*this, &oi, &slot);
  mat->paintLayers.erase(mat->paintLayers.begin() + index);
  if (mat->paintLayers.empty()) {
    mat->activePaintLayer = -1;
  } else if (mat->activePaintLayer >= static_cast<int>(mat->paintLayers.size())) {
    mat->activePaintLayer = static_cast<int>(mat->paintLayers.size()) - 1;
  } else if (mat->activePaintLayer > index) {
    mat->activePaintLayer--;
  } else if (mat->activePaintLayer == index) {
    mat->activePaintLayer = ClampInt(index, 0, static_cast<int>(mat->paintLayers.size()) - 1);
  }
  RefreshMaterial(state, oi, slot);
  PushUndo(before, "Remover camada de pintura");
  return true;
}

bool Document::PaintSelectLayer(int index) {
  Material* mat = ActivePaintMaterial(*this);
  if (!mat || index < 0 || index >= static_cast<int>(mat->paintLayers.size())) return false;
  mat->activePaintLayer = index;
  ++revision;
  return true;
}

bool Document::PaintUpdateLayer(int index, float opacity, int blend, bool visible, bool maskInvert,
                                float maskStrength) {
  int oi = -1;
  int slot = 0;
  Material* mat = ActivePaintMaterial(*this, &oi, &slot);
  if (!mat || index < 0 || index >= static_cast<int>(mat->paintLayers.size())) return false;
  const DocumentState before = state;
  PaintLayer& layer = mat->paintLayers[static_cast<size_t>(index)];
  layer.opacity = std::isfinite(opacity) ? Clamp(opacity, 0.0f, 1.0f) : 1.0f;
  layer.blend = ClampInt(blend, 0, kMaxPaintBlend);
  layer.visible = visible;
  layer.maskInvert = maskInvert;
  layer.maskStrength = std::isfinite(maskStrength) ? Clamp(maskStrength, 0.0f, 1.0f) : 1.0f;
  RefreshMaterial(state, oi, slot);
  PushUndo(before, "Editar camada de pintura");
  return true;
}

bool Document::PaintRenameLayer(int index, const std::string& layerName) {
  Material* mat = ActivePaintMaterial(*this);
  if (!mat || index < 0 || index >= static_cast<int>(mat->paintLayers.size())) return false;
  std::string trimmed = layerName;
  while (!trimmed.empty() && (trimmed.front() == ' ' || trimmed.front() == '\t')) trimmed.erase(trimmed.begin());
  while (!trimmed.empty() && (trimmed.back() == ' ' || trimmed.back() == '\t')) trimmed.pop_back();
  if (trimmed.empty()) return false;
  const DocumentState before = state;
  mat->paintLayers[static_cast<size_t>(index)].name = trimmed;
  PushUndo(before, "Renomear camada");
  return true;
}

bool Document::PaintMoveLayer(int index, int delta) {
  int oi = -1;
  int slot = 0;
  Material* mat = ActivePaintMaterial(*this, &oi, &slot);
  if (!mat || index < 0 || index >= static_cast<int>(mat->paintLayers.size())) return false;
  const int target = ClampInt(index + delta, 0, static_cast<int>(mat->paintLayers.size()) - 1);
  if (target == index) return false;
  const DocumentState before = state;
  PaintLayer layer = mat->paintLayers[static_cast<size_t>(index)];
  mat->paintLayers.erase(mat->paintLayers.begin() + index);
  mat->paintLayers.insert(mat->paintLayers.begin() + target, std::move(layer));
  mat->activePaintLayer = target;
  RefreshMaterial(state, oi, slot);
  PushUndo(before, "Mover camada");
  return true;
}

bool Document::PaintSetLayerMask(int index, bool enabled) {
  int oi = -1;
  int slot = 0;
  Material* mat = ActivePaintMaterial(*this, &oi, &slot);
  if (!mat || index < 0 || index >= static_cast<int>(mat->paintLayers.size())) return false;
  const DocumentState before = state;
  mat = ActivePaintMaterial(*this, &oi, &slot);
  if (enabled) {
    if (EnsureMaskInternal(state, oi, slot, index) < 0) {
      state = before;
      return false;
    }
  } else {
    mat->paintLayers[static_cast<size_t>(index)].maskImage = -1;
  }
  RefreshMaterial(state, oi, slot);
  PushUndo(before, enabled ? "Ativar m\u00e1scara da camada" : "Desativar m\u00e1scara da camada");
  return true;
}

bool Document::PaintBeginStroke(float x, float y, const Vec4& color, float radiusPx, float strength, float hardness,
                                int tool, bool mask) {
  if (!paintMode) return false;
  if (paintStroke) PaintEndStroke(true);
  Object* obj = ActiveObject();
  if (!obj || !ObjectIsVisible(state.active)) return false;
  if (tool < 0 || tool > static_cast<int>(PaintTool::Project)) return false;
  PaintStrokePtr st(new PaintStrokeState());
  st->before = state;
  st->object = state.active;
  st->slot = ClampInt(obj->activeMaterialSlot, 0, std::max(0, obj->MaterialCount() - 1));
  st->domain = paintDomain;
  st->tool = tool;
  st->mask = mask;
  st->color = color;
  st->radius = std::max(1.0f, radiusPx);
  st->strength = Clamp(strength, 0.0f, 1.0f);
  st->hardness = Clamp(hardness, 0.0f, 0.98f);
  SetCursorAt(*st, x, y);
  if (!InitializeStroke(*this, st, x, y)) {
    InvalidateEvaluation();
    InvalidateStatsCache();
    return false;
  }
  paintStroke = std::move(st);
  return true;
}

bool Document::PaintBeginProjectStroke(float x, float y, int sourceImage, float radiusPx, float strength, float scale,
                                       float offsetU, float offsetV, float rotation, bool mask) {
  if (!paintMode) return false;
  if (paintStroke) PaintEndStroke(true);
  Object* obj = ActiveObject();
  if (!obj || !ObjectIsVisible(state.active)) return false;
  PaintStrokePtr st(new PaintStrokeState());
  st->before = state;
  st->object = state.active;
  st->slot = ClampInt(obj->activeMaterialSlot, 0, std::max(0, obj->MaterialCount() - 1));
  st->domain = paintDomain;
  st->tool = static_cast<int>(PaintTool::Project);
  st->mask = mask;
  st->color = {1.0f, 1.0f, 1.0f, 1.0f};
  st->radius = std::max(1.0f, radiusPx);
  st->strength = Clamp(strength, 0.0f, 1.0f);
  st->hardness = 0.5f;
  st->sourceImage = sourceImage;
  st->scale = scale;
  st->offsetU = offsetU;
  st->offsetV = offsetV;
  st->rotation = rotation;
  SetCursorAt(*st, x, y);
  if (!InitializeStroke(*this, st, x, y)) {
    InvalidateEvaluation();
    InvalidateStatsCache();
    return false;
  }
  paintStroke = std::move(st);
  return true;
}

bool Document::PaintContinueStroke(float x, float y) {
  if (!paintStroke) return false;
  PaintStrokeState& st = *paintStroke;
  if (st.tool == static_cast<int>(PaintTool::Fill) || st.tool == static_cast<int>(PaintTool::Filter) ||
      st.tool == static_cast<int>(PaintTool::Eyedropper)) {
    SetCursorAt(st, x, y);
    return true;
  }
  const float dx = x - st.lastX;
  const float dy = y - st.lastY;
  const float dist = std::sqrt(dx * dx + dy * dy);
  const float spacing = std::max(1.0f, st.radius * 0.25f);
  const int steps = std::max(1, static_cast<int>(std::ceil(dist / spacing)));
  for (int i = 1; i <= steps; ++i) {
    const float t = static_cast<float>(i) / static_cast<float>(steps);
    ApplyPaintDab(*this, st, st.lastX + dx * t, st.lastY + dy * t);
  }
  SetCursorAt(st, x, y);
  return true;
}

bool Document::PaintEndStroke(bool commit) {
  if (!paintStroke) return false;
  const bool changed = paintStroke->changed;
  DocumentState before = std::move(paintStroke->before);
  const int object = paintStroke->object;
  const int slot = paintStroke->slot;
  const int domain = paintStroke->domain;
  paintStroke.reset();
  if (!changed) {
    state = std::move(before);
    InvalidateEvaluation();
    InvalidateStatsCache();
    ++revision;
    return false;
  }
  if (commit) {
    if (domain == static_cast<int>(PaintDomain::Texture)) RefreshMaterial(state, object, slot);
    PushUndo(before, domain == static_cast<int>(PaintDomain::Texture) ? "Pintar textura" : "Pintar v\u00e9rtices");
    return true;
  }
  state = std::move(before);
  InvalidateEvaluation();
  InvalidateStatsCache();
  ++revision;
  return true;
}

void Document::CancelPaintStroke() {
  if (!paintStroke) return;
  PaintEndStroke(false);
}

bool Document::PaintFilter(const Vec4& color, float strength, bool mask) {
  int oi = -1;
  int slot = 0;
  Material* mat = ActivePaintMaterial(*this, &oi, &slot);
  if (!mat || mat->paintLayers.empty()) return false;
  int layerIndex = mat->activePaintLayer;
  if (layerIndex < 0 || layerIndex >= static_cast<int>(mat->paintLayers.size())) layerIndex = 0;
  strength = Clamp(strength, 0.0f, 1.0f);
  if (strength <= 0.0f) return false;
  const DocumentState before = state;
  mat = ActivePaintMaterial(*this, &oi, &slot);
  PaintLayer& layer = mat->paintLayers[static_cast<size_t>(layerIndex)];
  int image = layer.image;
  if (mask) {
    image = EnsureMaskInternal(state, oi, slot, layerIndex);
    if (image < 0) {
      state = before;
      return false;
    }
  }
  RawView view;
  if (!RawAt(state, image, &view)) return false;
  const float maskValue = Luma({color.x, color.y, color.z});
  bool changed = false;
  const size_t count = static_cast<size_t>(view.w) * static_cast<size_t>(view.h);
  for (size_t i = 0; i < count; ++i) {
    uint8_t* px = view.pixels + i * 4;
    if (mask) {
      const float v = FromByte(px[0]);
      const float next = v + (maskValue - v) * strength;
      const uint8_t b = ToByte(next);
      if (px[0] != b || px[1] != b || px[2] != b || px[3] != 255) {
        px[0] = px[1] = px[2] = b;
        px[3] = 255;
        changed = true;
      }
    } else {
      if (px[3] == 0) continue;
      const uint8_t nr = ToByte(FromByte(px[0]) + (color.x - FromByte(px[0])) * strength);
      const uint8_t ng = ToByte(FromByte(px[1]) + (color.y - FromByte(px[1])) * strength);
      const uint8_t nb = ToByte(FromByte(px[2]) + (color.z - FromByte(px[2])) * strength);
      if (px[0] != nr || px[1] != ng || px[2] != nb) {
        px[0] = nr;
        px[1] = ng;
        px[2] = nb;
        changed = true;
      }
    }
  }
  if (!changed) {
    state = before;
    return false;
  }
  RefreshMaterial(state, oi, slot);
  PushUndo(before, "Filtrar camada");
  return true;
}

bool Document::PaintPickColor(float x, float y, Vec4* outColor) const {
  const Object* obj = ActiveObject();
  if (!obj || !ObjectIsVisible(state.active)) return false;
  SculptAccel accel;
  BuildPickAccel(obj->mesh, accel);
  PaintHit hit;
  if (!HitMesh(*this, *obj, obj->mesh, accel, x, y, &hit)) return false;
  const int slot = ClampInt(obj->activeMaterialSlot, 0, std::max(0, obj->MaterialCount() - 1));
  const Material& mat = obj->MaterialSlot(slot);
  Vec4 result{mat.color.x, mat.color.y, mat.color.z, mat.opacity};
  if (paintDomain == 0) {
    Vec2 uv;
    if (HitUV(obj->mesh, hit.face, hit.local, &uv, nullptr)) {
      Vec4 sampled{mat.color.x, mat.color.y, mat.color.z, mat.opacity};
      if (SampleRaw(state.images, mat.baseColorImage, uv.x, uv.y, true, &sampled)) {
        result = {sampled.x, sampled.y, sampled.z, mat.opacity};
      }
    }
  } else {
    Vec4 corner{0.0f, 0.0f, 0.0f, 0.0f};
    if (obj->mesh.cornerColor.size() == obj->mesh.CornerCount() &&
        HitUV(obj->mesh, hit.face, hit.local, nullptr, &corner)) {
      result = corner;
    } else {
      result = {mat.color.x, mat.color.y, mat.color.z, mat.opacity};
    }
  }
  if (outColor) *outColor = result;
  return true;
}

bool Document::PaintVertexFill(const Vec4& color, bool selectedOnly) {
  Object* obj = ActiveObject();
  if (!obj || obj->mesh.faces.empty()) return false;
  const DocumentState before = state;
  EnsureVertexColors(*obj);
  Mesh& mesh = obj->mesh;
  const bool faceSelection = selectedOnly && state.mode == SelectionMode::Face &&
                             state.sel.faces.size() == mesh.faces.size();
  const bool vertSelection = selectedOnly && state.mode == SelectionMode::Vertex &&
                             state.sel.verts.size() == mesh.positions.size();
  bool changed = false;
  for (int f = 0; f < mesh.FaceCount(); ++f) {
    if (faceSelection && !state.sel.faces[static_cast<size_t>(f)]) continue;
    const size_t base = CornerOffset(mesh, f);
    const Face& face = mesh.faces[static_cast<size_t>(f)];
    for (size_t i = 0; i < face.v.size(); ++i) {
      const int v = face.v[i];
      if (vertSelection && (v < 0 || !state.sel.verts[static_cast<size_t>(v)])) continue;
      Vec4& corner = mesh.cornerColor[base + i];
      if (!Near4(corner, color)) {
        corner = color;
        changed = true;
      }
    }
  }
  if (!changed) {
    state = before;
    return false;
  }
  PushUndo(before, "Preencher cor de v\u00e9rtice");
  return true;
}

void Document::PaintRefresh() {
  if (paintDomain != static_cast<int>(PaintDomain::Texture)) return;
  Object* obj = ActiveObject();
  if (!obj) return;
  const int slot = ClampInt(obj->activeMaterialSlot, 0, std::max(0, obj->MaterialCount() - 1));
  RefreshMaterial(state, state.active, slot);
}

int Document::BakeTexture(int kind, int size, const std::string& imageName, int samples) {
  Object* obj = ActiveObject();
  if (!obj) return -1;
  kind = ClampInt(kind, 0, 3);
  size = ClampInt(size, 16, 2048);
  samples = ClampInt(samples, 4, 256);
  const int oi = state.active;
  const int slot = ClampInt(obj->activeMaterialSlot, 0, std::max(0, obj->MaterialCount() - 1));
  const Mesh& mesh = obj->mesh;
  if (mesh.faces.empty()) {
    lastError = "A malha est\u00e1 vazia";
    return -1;
  }
  if (mesh.cornerUV.size() != mesh.CornerCount()) {
    lastError = "A malha precisa de UV para assar";
    return -1;
  }
  const Material& mat = obj->MaterialSlot(slot);
  const DocumentState before = state;
  std::vector<Vec3> vertexNormals = ComputeVertexNormals(mesh);
  std::vector<uint8_t> pixels(static_cast<size_t>(size) * static_cast<size_t>(size) * 4, 255);
  {
    Vec3 neutral{0.0f, 0.0f, 0.0f};
    if (kind == static_cast<int>(BakeKind::Color)) neutral = mat.color;
    else if (kind == static_cast<int>(BakeKind::Normal)) neutral = {0.5f, 0.5f, 1.0f};
    else if (kind == static_cast<int>(BakeKind::Occlusion)) neutral = {1.0f, 1.0f, 1.0f};
    for (size_t i = 0; i < static_cast<size_t>(size) * static_cast<size_t>(size); ++i) {
      pixels[i * 4] = ToByte(neutral.x);
      pixels[i * 4 + 1] = ToByte(neutral.y);
      pixels[i * 4 + 2] = ToByte(neutral.z);
      pixels[i * 4 + 3] = 255;
    }
  }

  const Mat4 world = ObjectWorldMatrix(*obj, state.objects);
  std::vector<BakeOccluder> occluders;
  if (kind == static_cast<int>(BakeKind::Occlusion)) {
    for (int index = 0; index < static_cast<int>(state.objects.size()); ++index) {
      const Object& other = state.objects[static_cast<size_t>(index)];
      if (!ObjectIsVisible(index) || other.mesh.faces.empty()) continue;
      BakeOccluder occ;
      occ.mesh = &other.mesh;
      occ.world = ObjectWorldMatrix(other, state.objects);
      if (!Mat4InvertAffine(occ.world, &occ.inv)) continue;
      BuildPickAccel(other.mesh, occ.accel);
      occluders.push_back(std::move(occ));
    }
  }
  const Aabb bounds = MeshBounds(mesh);
  const float boundsDiag = bounds.valid ? Length(bounds.max - bounds.min) : 1.0f;
  const float maxDist = std::max(0.1f, boundsDiag);

  const bool hasColor = mesh.cornerColor.size() == mesh.CornerCount();
  for (int f = 0; f < mesh.FaceCount(); ++f) {
    if (static_cast<int>(FaceMaterialAt(mesh, f)) != slot) continue;
    const Face& face = mesh.faces[static_cast<size_t>(f)];
    const size_t cornerBase = CornerOffset(mesh, f);
    const auto tris = TriangulateFace(mesh, f);
    for (const auto& tri : tris) {
      int corner[3] = {0, 0, 0};
      for (int k = 0; k < 3; ++k) {
        for (int i = 0; i < static_cast<int>(face.v.size()); ++i) {
          if (face.v[static_cast<size_t>(i)] == tri[static_cast<size_t>(k)]) {
            corner[k] = i;
            break;
          }
        }
      }
      const int va = tri[0], vb = tri[1], vc = tri[2];
      const Vec3 pa = mesh.positions[static_cast<size_t>(va)];
      const Vec3 pb = mesh.positions[static_cast<size_t>(vb)];
      const Vec3 pc = mesh.positions[static_cast<size_t>(vc)];
      const Vec2 ua = mesh.cornerUV[cornerBase + static_cast<size_t>(corner[0])];
      const Vec2 ub = mesh.cornerUV[cornerBase + static_cast<size_t>(corner[1])];
      const Vec2 uc = mesh.cornerUV[cornerBase + static_cast<size_t>(corner[2])];
      const float denom = (ub.x - ua.x) * (uc.y - ua.y) - (uc.x - ua.x) * (ub.y - ua.y);
      if (std::fabs(denom) < 1.0e-12f) continue;
      const float minU = std::min(ua.x, std::min(ub.x, uc.x));
      const float maxU = std::max(ua.x, std::max(ub.x, uc.x));
      const float minV = std::min(ua.y, std::min(ub.y, uc.y));
      const float maxV = std::max(ua.y, std::max(ub.y, uc.y));
      const int x0 = ClampInt(static_cast<int>(std::floor(minU * static_cast<float>(size))), 0, size - 1);
      const int x1 = ClampInt(static_cast<int>(std::ceil(maxU * static_cast<float>(size))), 0, size - 1);
      const int y0 = ClampInt(static_cast<int>(std::floor(minV * static_cast<float>(size))), 0, size - 1);
      const int y1 = ClampInt(static_cast<int>(std::ceil(maxV * static_cast<float>(size))), 0, size - 1);
      Vec3 na = va >= 0 && va < static_cast<int>(vertexNormals.size()) ? vertexNormals[static_cast<size_t>(va)]
                                                                      : Normalize(FaceNormal(mesh, f));
      Vec3 nb = vb >= 0 && vb < static_cast<int>(vertexNormals.size()) ? vertexNormals[static_cast<size_t>(vb)]
                                                                      : Normalize(FaceNormal(mesh, f));
      Vec3 nc = vc >= 0 && vc < static_cast<int>(vertexNormals.size()) ? vertexNormals[static_cast<size_t>(vc)]
                                                                      : Normalize(FaceNormal(mesh, f));
      Vec4 ca{1.0f, 1.0f, 1.0f, 1.0f};
      Vec4 cb{1.0f, 1.0f, 1.0f, 1.0f};
      Vec4 cc{1.0f, 1.0f, 1.0f, 1.0f};
      if (hasColor) {
        ca = mesh.cornerColor[cornerBase + static_cast<size_t>(corner[0])];
        cb = mesh.cornerColor[cornerBase + static_cast<size_t>(corner[1])];
        cc = mesh.cornerColor[cornerBase + static_cast<size_t>(corner[2])];
      }
      // Tangent frame for tangent space normal bake.
      Vec3 tangent{1.0f, 0.0f, 0.0f};
      Vec3 bitangent{0.0f, 1.0f, 0.0f};
      Vec3 faceN = Normalize(Cross(pb - pa, pc - pa));
      if (LengthSq(faceN) < 1.0e-12f) faceN = {0.0f, 1.0f, 0.0f};
      {
        const Vec3 e1 = pb - pa;
        const Vec3 e2 = pc - pa;
        const float du1 = ub.x - ua.x;
        const float dv1 = ub.y - ua.y;
        const float du2 = uc.x - ua.x;
        const float dv2 = uc.y - ua.y;
        const float det = du1 * dv2 - du2 * dv1;
        if (std::fabs(det) > 1.0e-12f) {
          Vec3 t = (e1 * dv2 - e2 * dv1) / det;
          Vec3 b = (e2 * du1 - e1 * du2) / det;
          t = t - faceN * Dot(faceN, t);
          if (LengthSq(t) > 1.0e-12f) tangent = Normalize(t);
          bitangent = Normalize(Cross(faceN, tangent));
          if (Dot(bitangent, b) < 0.0f) bitangent = bitangent * -1.0f;
        } else {
          const Vec3 axis = std::fabs(faceN.z) < 0.9f ? Vec3{0.0f, 0.0f, 1.0f} : Vec3{1.0f, 0.0f, 0.0f};
          tangent = Normalize(Cross(axis, faceN));
          bitangent = Normalize(Cross(faceN, tangent));
        }
      }
      for (int y = y0; y <= y1; ++y) {
        const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(size);
        for (int x = x0; x <= x1; ++x) {
          const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(size);
          const float w1 = ((u - ua.x) * (uc.y - ua.y) - (uc.x - ua.x) * (v - ua.y)) / denom;
          const float w2 = ((ub.x - ua.x) * (v - ua.y) - (u - ua.x) * (ub.y - ua.y)) / denom;
          const float w0 = 1.0f - w1 - w2;
          if (w0 < -1.0e-4f || w1 < -1.0e-4f || w2 < -1.0e-4f) continue;
          const float bw0 = std::max(0.0f, w0);
          const float bw1 = std::max(0.0f, w1);
          const float bw2 = std::max(0.0f, w2);
          const float sum = bw0 + bw1 + bw2;
          const float c0 = bw0 / sum, c1 = bw1 / sum, c2 = bw2 / sum;
          const size_t off = (static_cast<size_t>(y) * static_cast<size_t>(size) + static_cast<size_t>(x)) * 4;
          if (kind == static_cast<int>(BakeKind::Color)) {
            Vec4 corner{ca.x * c0 + cb.x * c1 + cc.x * c2, ca.y * c0 + cb.y * c1 + cc.y * c2,
                        ca.z * c0 + cb.z * c1 + cc.z * c2, ca.w * c0 + cb.w * c1 + cc.w * c2};
            const Vec3 albedo = SampleBaseAlbedo(state, mat, mesh, u, v, hasColor ? &corner : nullptr);
            pixels[off] = ToByte(albedo.x);
            pixels[off + 1] = ToByte(albedo.y);
            pixels[off + 2] = ToByte(albedo.z);
            pixels[off + 3] = 255;
          } else if (kind == static_cast<int>(BakeKind::Normal)) {
            const Vec3 n = Normalize(na * c0 + nb * c1 + nc * c2);
            const float tx = Dot(n, tangent);
            const float ty = Dot(n, bitangent);
            const float tz = Dot(n, faceN);
            pixels[off] = ToByte(tx * 0.5f + 0.5f);
            pixels[off + 1] = ToByte(ty * 0.5f + 0.5f);
            pixels[off + 2] = ToByte(tz * 0.5f + 0.5f);
            pixels[off + 3] = 255;
          } else {
            const Vec3 lp = pa * c0 + pb * c1 + pc * c2;
            const Vec4 wp4 = Mat4MulVec4(world, {lp.x, lp.y, lp.z, 1.0f});
            const Vec3 wp{wp4.x, wp4.y, wp4.z};
            const Vec3 ln = Normalize(na * c0 + nb * c1 + nc * c2);
            const Vec3 wn = Normalize(QuatRotate(obj->rotation, ln));
            if (kind == static_cast<int>(BakeKind::Occlusion)) {
              const Vec3 up = std::fabs(wn.z) < 0.9f ? Vec3{0.0f, 0.0f, 1.0f} : Vec3{1.0f, 0.0f, 0.0f};
              const Vec3 tAxis = Normalize(Cross(up, wn));
              const Vec3 bAxis = Cross(wn, tAxis);
              int hits = 0;
              const Vec3 origin = wp + wn * (maxDist * 1.0e-3f + 1.0e-4f);
              for (int s = 0; s < samples; ++s) {
                const float r1 = (static_cast<float>(s) + 0.5f) / static_cast<float>(samples);
                const float r2 = (static_cast<float>(s) * 0.61803398875f + 0.5f) -
                                 std::floor(static_cast<float>(s) * 0.61803398875f + 0.5f);
                const float phi = 2.0f * kPi * r2;
                const float sinT = std::sqrt(r1);
                const float cosT = std::sqrt(std::max(0.0f, 1.0f - r1));
                const Vec3 dir = tAxis * (std::cos(phi) * sinT) + bAxis * (std::sin(phi) * sinT) + wn * cosT;
                if (RaycastWorld(occluders, origin, dir, maxDist)) ++hits;
              }
              const float ao = 1.0f - static_cast<float>(hits) / static_cast<float>(samples);
              pixels[off] = pixels[off + 1] = pixels[off + 2] = ToByte(Clamp(ao, 0.0f, 1.0f));
              pixels[off + 3] = 255;
            } else {
              Vec4 corner{ca.x * c0 + cb.x * c1 + cc.x * c2, ca.y * c0 + cb.y * c1 + cc.y * c2,
                          ca.z * c0 + cb.z * c1 + cc.z * c2, ca.w * c0 + cb.w * c1 + cc.w * c2};
              const Vec3 albedo = SampleBaseAlbedo(state, mat, mesh, u, v, hasColor ? &corner : nullptr);
              const Vec3 light = EvaluateLights(state, wp, wn);
              pixels[off] = ToByte(Clamp(albedo.x * light.x, 0.0f, 1.0f));
              pixels[off + 1] = ToByte(Clamp(albedo.y * light.y, 0.0f, 1.0f));
              pixels[off + 2] = ToByte(Clamp(albedo.z * light.z, 0.0f, 1.0f));
              pixels[off + 3] = 255;
            }
          }
        }
      }
    }
  }
  static const char* kKindNames[] = {"cor", "normal", "oclusao", "luz"};
  const std::string name = imageName.empty()
                               ? (PrefixFor(oi, slot) + "_bake_" + kKindNames[kind])
                               : imageName;
  const int image = UpsertRaw(state, name, size, size, pixels);
  if (image < 0) {
    state = before;
    return -1;
  }
  PushUndo(before, "Assar textura");
  lastError.clear();
  return image;
}

}  // namespace caligo
