#include "caligo/material.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

#include "image_io.hpp"
#include "caligo/paint.hpp"

namespace caligo {
namespace {

uint32_t HashU32(uint32_t x) {
  x ^= x >> 16;
  x *= 0x7FEB352Du;
  x ^= x >> 15;
  x *= 0x846CA68Bu;
  x ^= x >> 16;
  return x;
}

float HashCell(int x, int y, int seed) {
  const uint32_t h = HashU32(static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(y) * 668265263u +
                             static_cast<uint32_t>(seed) * 1442695041u);
  return static_cast<float>(h & 0xFFFFFFu) / static_cast<float>(0xFFFFFFu);
}

float Fract(float v) { return v - std::floor(v); }

float ValueNoise(float x, float y, int seed) {
  const float fx = std::floor(x);
  const float fy = std::floor(y);
  const int ix = static_cast<int>(fx);
  const int iy = static_cast<int>(fy);
  float tx = x - fx;
  float ty = y - fy;
  tx = tx * tx * (3.0f - 2.0f * tx);
  ty = ty * ty * (3.0f - 2.0f * ty);
  const float a = HashCell(ix, iy, seed);
  const float b = HashCell(ix + 1, iy, seed);
  const float c = HashCell(ix, iy + 1, seed);
  const float d = HashCell(ix + 1, iy + 1, seed);
  return (a + (b - a) * tx) + ((c + (d - c) * tx) - (a + (b - a) * tx)) * ty;
}

float Fbm(float x, float y, int seed, int octaves, float gain, float lacunarity, bool ridged, bool turbulence) {
  float sum = 0.0f;
  float amp = 0.5f;
  float norm = 0.0f;
  for (int i = 0; i < octaves; ++i) {
    float n = ValueNoise(x, y, seed + i * 101);
    if (ridged) n = 1.0f - std::fabs(n * 2.0f - 1.0f);
    else if (turbulence) n = std::fabs(n * 2.0f - 1.0f);
    n = n * n * (ridged ? 1.6f : 1.0f);
    sum += n * amp;
    norm += amp;
    amp *= gain;
    x *= lacunarity;
    y *= lacunarity;
  }
  return norm > 0.0f ? Clamp(sum / norm, 0.0f, 1.0f) : 0.0f;
}

float VoronoiDistance(float x, float y, int seed, float* cellValue) {
  const int ix = static_cast<int>(std::floor(x));
  const int iy = static_cast<int>(std::floor(y));
  float best = 1.0e9f;
  float second = 1.0e9f;
  float bestCell = 0.0f;
  for (int dy = -1; dy <= 1; ++dy) {
    for (int dx = -1; dx <= 1; ++dx) {
      const int cx = ix + dx;
      const int cy = iy + dy;
      const float px = static_cast<float>(cx) + HashCell(cx, cy, seed);
      const float py = static_cast<float>(cy) + HashCell(cx, cy, seed + 17);
      const float ddx = px - x;
      const float ddy = py - y;
      const float d = std::sqrt(ddx * ddx + ddy * ddy);
      if (d < best) {
        second = best;
        best = d;
        bestCell = HashCell(cx, cy, seed + 31);
      } else if (d < second) {
        second = d;
      }
    }
  }
  if (cellValue) *cellValue = bestCell;
  return Clamp((second - best) * 0.9f, 0.0f, 1.0f);
}

inline uint8_t ToByte(float v) {
  return static_cast<uint8_t>(ClampInt(static_cast<int>(v * 255.0f + 0.5f), 0, 255));
}

inline float Luma(const Vec3& c) { return c.x * 0.2126f + c.y * 0.7152f + c.z * 0.0722f; }

const MaterialNode* FindNode(const Material& mat, int id) {
  for (const MaterialNode& node : mat.nodes) {
    if (node.id == id) return &node;
  }
  return nullptr;
}

int IncomingLink(const Material& mat, int toNode, int toSocket) {
  for (int i = static_cast<int>(mat.links.size()) - 1; i >= 0; --i) {
    const MaterialLink& link = mat.links[static_cast<size_t>(i)];
    if (link.toNode == toNode && link.toSocket == toSocket) return i;
  }
  return -1;
}

bool NodeHasInput(MaterialNodeType type, int socket) {
  switch (type) {
    case MaterialNodeType::Output: return socket == 0;
    case MaterialNodeType::Principled: return socket >= 0 && socket <= 7;
    case MaterialNodeType::Image: return socket == mat_socket::kImageVector;
    case MaterialNodeType::UVMap: return false;
    case MaterialNodeType::Mapping: return socket == mat_socket::kMappingVector;
    case MaterialNodeType::MixColor: return socket >= 0 && socket <= 2;
    case MaterialNodeType::ColorRamp: return socket >= 0 && socket <= 1;
    case MaterialNodeType::Math: return socket >= 0 && socket <= 1;
    case MaterialNodeType::Bump: return socket >= 0 && socket <= 1;
    case MaterialNodeType::NormalMap: return socket >= 0 && socket <= 1;
  }
  return false;
}

int NodeOutputCount(MaterialNodeType type) {
  switch (type) {
    case MaterialNodeType::Output: return 0;
    case MaterialNodeType::Image: return 2;
    case MaterialNodeType::UVMap: return 1;
    case MaterialNodeType::Principled: return 1;
    case MaterialNodeType::Mapping: return 1;
    case MaterialNodeType::MixColor: return 1;
    case MaterialNodeType::ColorRamp: return 1;
    case MaterialNodeType::Math: return 1;
    case MaterialNodeType::Bump: return 1;
    case MaterialNodeType::NormalMap: return 1;
  }
  return 0;
}

struct UvMapping {
  int mapMode = 0;
  float scaleU = 1.0f;
  float scaleV = 1.0f;
  float offsetU = 0.0f;
  float offsetV = 0.0f;
  float rotation = 0.0f;
};

void CollectMappings(const Material& mat, int nodeId, int socket, std::vector<const MaterialNode*>* out, int depth) {
  if (depth > 16) return;
  const int li = IncomingLink(mat, nodeId, socket);
  if (li < 0) return;
  const MaterialLink& link = mat.links[static_cast<size_t>(li)];
  const MaterialNode* node = FindNode(mat, link.fromNode);
  if (!node) return;
  if (node->type == MaterialNodeType::Mapping) {
    out->push_back(node);
    CollectMappings(mat, node->id, mat_socket::kMappingVector, out, depth + 1);
  } else if (node->type == MaterialNodeType::UVMap) {
    return;
  } else if (node->type == MaterialNodeType::Image) {
    CollectMappings(mat, node->id, mat_socket::kImageVector, out, depth + 1);
  }
}

UvMapping MappingForImageNode(const Material& mat, const MaterialNode& imageNode) {
  std::vector<const MaterialNode*> chain;
  CollectMappings(mat, imageNode.id, mat_socket::kImageVector, &chain, 0);
  if (chain.empty()) {
    UvMapping m;
    m.mapMode = mat.mapMode;
    m.scaleU = mat.scaleU;
    m.scaleV = mat.scaleV;
    m.offsetU = mat.offsetU;
    m.offsetV = mat.offsetV;
    m.rotation = mat.rotation;
    return m;
  }
  UvMapping result;
  result.mapMode = ClampInt(static_cast<int>(chain.front()->params[5] + 0.5f), 0, 4);
  result.scaleU = 1.0f;
  result.scaleV = 1.0f;
  result.offsetU = 0.0f;
  result.offsetV = 0.0f;
  result.rotation = 0.0f;
  // chain is ordered from the outermost mapping to the innermost one. Compose
  // innermost first so the UV passes through each mapping in graph order.
  for (size_t idx = chain.size(); idx-- > 0;) {
    const MaterialNode& n = *chain[idx];
    const float sU = n.params[0];
    const float sV = n.params[1];
    const float oU = n.params[2];
    const float oV = n.params[3];
    const float rot = n.params[4];
    const float c = std::cos(rot);
    const float s = std::sin(rot);
    const float x = result.offsetU * sU;
    const float y = result.offsetV * sV;
    result.offsetU = x * c - y * s + oU;
    result.offsetV = x * s + y * c + oV;
    result.scaleU *= sU;
    result.scaleV *= sV;
    result.rotation += rot;
  }
  return result;
}

UvMapping DefaultMapping(const Material& mat) {
  UvMapping m;
  m.mapMode = ClampInt(mat.mapMode, 0, 4);
  m.scaleU = mat.scaleU;
  m.scaleV = mat.scaleV;
  m.offsetU = mat.offsetU;
  m.offsetV = mat.offsetV;
  m.rotation = mat.rotation;
  return m;
}

void TransformUv(const UvMapping& m, float u, float v, float* outU, float* outV) {
  if (m.mapMode != 0) {
    // Non UV mappings need local position and normal; the per pixel shader does
    // the real projection. CPU bakes sample the coordinate as if it were UV.
    *outU = u;
    *outV = v;
    return;
  }
  const float x = u * m.scaleU;
  const float y = v * m.scaleV;
  const float c = std::cos(m.rotation);
  const float s = std::sin(m.rotation);
  *outU = x * c - y * s + m.offsetU;
  *outV = x * s + y * c + m.offsetV;
}

Vec3 BlendColor(int mode, float fac, const Vec3& a, const Vec3& b) {
  fac = Clamp(fac, 0.0f, 1.0f);
  Vec3 r = b;
  switch (mode) {
    case 1: r = a * b; break;
    case 2: r = a + b; break;
    case 3: r = Vec3{1.0f, 1.0f, 1.0f} - (Vec3{1.0f, 1.0f, 1.0f} - a) * (Vec3{1.0f, 1.0f, 1.0f} - b); break;
    case 4:
      r = Vec3{a.x < 0.5f ? 2.0f * a.x * b.x : 1.0f - 2.0f * (1.0f - a.x) * (1.0f - b.x),
               a.y < 0.5f ? 2.0f * a.y * b.y : 1.0f - 2.0f * (1.0f - a.y) * (1.0f - b.y),
               a.z < 0.5f ? 2.0f * a.z * b.z : 1.0f - 2.0f * (1.0f - a.z) * (1.0f - b.z)};
      break;
    case 5: r = MinVec(a, b); break;
    case 6: r = MaxVec(a, b); break;
    case 7: r = {std::fabs(a.x - b.x), std::fabs(a.y - b.y), std::fabs(a.z - b.z)}; break;
    case 8: r = a - b; break;
    default: r = b; break;
  }
  return Vec3{Clamp(a.x + (r.x - a.x) * fac, 0.0f, 4.0f), Clamp(a.y + (r.y - a.y) * fac, 0.0f, 4.0f),
              Clamp(a.z + (r.z - a.z) * fac, 0.0f, 4.0f)};
}

bool SampleRawBytes(const ImageAsset& image, float u, float v, Vec3* rgb, float* alpha) {
  int w = 0;
  int h = 0;
  const uint8_t* pixels = nullptr;
  if (!DecodeRawImage(image.mime, image.bytes, &w, &h, &pixels)) return false;
  u = u - std::floor(u);
  v = v - std::floor(v);
  const float x = u * static_cast<float>(w) - 0.5f;
  const float y = v * static_cast<float>(h) - 0.5f;
  const int x0 = static_cast<int>(std::floor(x));
  const int y0 = static_cast<int>(std::floor(y));
  const float tx = x - static_cast<float>(x0);
  const float ty = y - static_cast<float>(y0);
  auto texel = [&](int ix, int iy) -> Vec4 {
    ix = ((ix % w) + w) % w;
    iy = ((iy % h) + h) % h;
    const size_t off = (static_cast<size_t>(iy) * static_cast<size_t>(w) + static_cast<size_t>(ix)) * 4;
    return Vec4{pixels[off] / 255.0f, pixels[off + 1] / 255.0f, pixels[off + 2] / 255.0f, pixels[off + 3] / 255.0f};
  };
  const Vec4 c00 = texel(x0, y0);
  const Vec4 c10 = texel(x0 + 1, y0);
  const Vec4 c01 = texel(x0, y0 + 1);
  const Vec4 c11 = texel(x0 + 1, y0 + 1);
  auto mix = [&](float a, float b, float t) { return a + (b - a) * t; };
  const Vec4 top{mix(c00.x, c10.x, tx), mix(c00.y, c10.y, tx), mix(c00.z, c10.z, tx), mix(c00.w, c10.w, tx)};
  const Vec4 bot{mix(c01.x, c11.x, tx), mix(c01.y, c11.y, tx), mix(c01.z, c11.z, tx), mix(c01.w, c11.w, tx)};
  if (rgb) *rgb = Vec3{mix(top.x, bot.x, ty), mix(top.y, bot.y, ty), mix(top.z, bot.z, ty)};
  if (alpha) *alpha = mix(top.w, bot.w, ty);
  return true;
}

Vec3 EvalColorOutput(const DocumentState& state, const Material& mat, const MaterialNode& node, int socket, float u,
                     float v, int depth);
float EvalScalarInput(const DocumentState& state, const Material& mat, const MaterialNode& node, int socket, float u,
                      float v, int depth);

float ScalarOutput(const DocumentState& state, const Material& mat, const MaterialNode& node, int socket, float u,
                   float v, int depth) {
  if (depth > 32) return 0.0f;
  switch (node.type) {
    case MaterialNodeType::Math: {
      const float a = EvalScalarInput(state, mat, node, mat_socket::kMathA, u, v, depth + 1);
      const float b = EvalScalarInput(state, mat, node, mat_socket::kMathB, u, v, depth + 1);
      float r = a;
      const int op = static_cast<int>(node.params[0] + 0.5f);
      switch (op) {
        case 0: r = a + b; break;
        case 1: r = a - b; break;
        case 2: r = a * b; break;
        case 3: r = std::fabs(b) > 1.0e-8f ? a / b : 0.0f; break;
        case 4: r = std::pow(std::max(a, 0.0f), b); break;
        case 5: r = std::min(a, b); break;
        case 6: r = std::max(a, b); break;
        case 7: r = std::fabs(a); break;
        case 8: r = std::floor(a); break;
        case 9: r = a - std::floor(a); break;
        case 10: r = std::sin(a); break;
        case 11: r = Clamp(a, 0.0f, 1.0f); break;
        case 12: r = a < b ? 1.0f : 0.0f; break;
        case 13: r = a > b ? 1.0f : 0.0f; break;
        case 14: r = Clamp(a, 0.0f, 1.0f) * Clamp(a, 0.0f, 1.0f) * (3.0f - 2.0f * Clamp(a, 0.0f, 1.0f)); break;
        case 15: r = Clamp(a, 0.0f, 1.0f) < 0.5f ? 0.0f : 1.0f; break;
        case 16: r = std::sqrt(std::max(a, 0.0f)); break;
        default: r = a; break;
      }
      if (node.params[3] > 0.5f) r = Clamp(r, 0.0f, 1.0f);
      return r;
    }
    case MaterialNodeType::Image: {
      const int imageIndex = static_cast<int>(node.params[0] + (node.params[0] >= 0.0f ? 0.5f : -0.5f));
      Vec3 rgb{0.8f, 0.8f, 0.8f};
      float alpha = 1.0f;
      if (imageIndex >= 0 && imageIndex < static_cast<int>(state.images.size())) {
        const UvMapping m = MappingForImageNode(mat, node);
        float tu = u;
        float tv = v;
        TransformUv(m, u, v, &tu, &tv);
        SampleRawBytes(state.images[static_cast<size_t>(imageIndex)], tu, tv, &rgb, &alpha);
      }
      if (socket == mat_socket::kImageAlpha) return alpha;
      return Luma(rgb);
    }
    case MaterialNodeType::ColorRamp: {
      const float fac = EvalScalarInput(state, mat, node, mat_socket::kRampFac, u, v, depth + 1);
      const float p0 = node.params[0];
      const float p1 = node.params[1];
      const float t = std::fabs(p1 - p0) > 1.0e-6f ? Clamp((fac - p0) / (p1 - p0), 0.0f, 1.0f) : (fac >= p0 ? 1.0f : 0.0f);
      return Luma(Lerp(node.colorA, node.colorB, t));
    }
    case MaterialNodeType::Bump: {
      const float h = EvalScalarInput(state, mat, node, mat_socket::kBumpHeight, u, v, depth + 1);
      const float eps = 1.0f / 128.0f;
      const float hx = EvalScalarInput(state, mat, node, mat_socket::kBumpHeight, u + eps, v, depth + 1);
      const float hy = EvalScalarInput(state, mat, node, mat_socket::kBumpHeight, u, v + eps, depth + 1);
      const float s = node.params[0] * node.params[1] * 8.0f;
      return Clamp(0.5f + ((hx - h) + (hy - h)) * s, 0.0f, 1.0f);
    }
    default: {
      const Vec3 c = EvalColorOutput(state, mat, node, socket, u, v, depth + 1);
      return Clamp(Luma(c), 0.0f, 1.0f);
    }
  }
}

float EvalScalarInput(const DocumentState& state, const Material& mat, const MaterialNode& node, int socket, float u,
                      float v, int depth) {
  if (depth > 32) return 0.0f;
  const int li = IncomingLink(mat, node.id, socket);
  if (li >= 0) {
    const MaterialLink& link = mat.links[static_cast<size_t>(li)];
    const MaterialNode* src = FindNode(mat, link.fromNode);
    if (src) return ScalarOutput(state, mat, *src, link.fromSocket, u, v, depth + 1);
  }
  switch (node.type) {
    case MaterialNodeType::Principled:
      switch (socket) {
        case mat_socket::kPrincipledBaseColor: return Luma(node.colorA);
        case mat_socket::kPrincipledMetallic: return node.params[0];
        case mat_socket::kPrincipledRoughness: return node.params[1];
        case mat_socket::kPrincipledEmissionColor: return Luma(node.colorB);
        case mat_socket::kPrincipledEmissionStrength: return node.params[2];
        case mat_socket::kPrincipledAlpha: return node.params[3];
        case mat_socket::kPrincipledOcclusion: return node.params[4];
        default: return 0.0f;
      }
    case MaterialNodeType::Math:
      if (socket == mat_socket::kMathA) return node.params[1];
      if (socket == mat_socket::kMathB) return node.params[2];
      return 0.0f;
    case MaterialNodeType::MixColor:
      if (socket == mat_socket::kMixFac) return node.params[1];
      if (socket == mat_socket::kMixA) return Luma(node.colorA);
      if (socket == mat_socket::kMixB) return Luma(node.colorB);
      return 0.0f;
    case MaterialNodeType::ColorRamp:
      if (socket == mat_socket::kRampFac) return node.params[2];
      return 0.0f;
    case MaterialNodeType::Bump:
      if (socket == mat_socket::kBumpHeight) return node.params[2];
      if (socket == mat_socket::kBumpStrength) return node.params[0];
      return 0.0f;
    case MaterialNodeType::NormalMap:
      if (socket == mat_socket::kNormalMapStrength) return node.params[0];
      return 0.0f;
    case MaterialNodeType::Image:
      if (socket == mat_socket::kImageAlpha) return 1.0f;
      return 0.0f;
    default: return 0.0f;
  }
}

Vec3 EvalColorOutput(const DocumentState& state, const Material& mat, const MaterialNode& node, int socket, float u,
                     float v, int depth) {
  if (depth > 32) return Vec3{0.0f, 0.0f, 0.0f};
  switch (node.type) {
    case MaterialNodeType::Image: {
      if (socket == mat_socket::kImageAlpha) {
        return Vec3{ScalarOutput(state, mat, node, socket, u, v, depth), ScalarOutput(state, mat, node, socket, u, v, depth),
                    ScalarOutput(state, mat, node, socket, u, v, depth)};
      }
      const int imageIndex = static_cast<int>(node.params[0] + (node.params[0] >= 0.0f ? 0.5f : -0.5f));
      if (imageIndex < 0 || imageIndex >= static_cast<int>(state.images.size())) return Vec3{0.8f, 0.8f, 0.8f};
      const UvMapping m = MappingForImageNode(mat, node);
      float tu = u;
      float tv = v;
      TransformUv(m, u, v, &tu, &tv);
      Vec3 rgb{0.8f, 0.8f, 0.8f};
      SampleRawBytes(state.images[static_cast<size_t>(imageIndex)], tu, tv, &rgb, nullptr);
      return rgb;
    }
    case MaterialNodeType::MixColor: {
      const float fac = EvalScalarInput(state, mat, node, mat_socket::kMixFac, u, v, depth + 1);
      Vec3 a = node.colorA;
      Vec3 b = node.colorB;
      const int la = IncomingLink(mat, node.id, mat_socket::kMixA);
      if (la >= 0) {
        const MaterialLink& link = mat.links[static_cast<size_t>(la)];
        if (const MaterialNode* src = FindNode(mat, link.fromNode)) {
          a = EvalColorOutput(state, mat, *src, link.fromSocket, u, v, depth + 1);
        }
      }
      const int lb = IncomingLink(mat, node.id, mat_socket::kMixB);
      if (lb >= 0) {
        const MaterialLink& link = mat.links[static_cast<size_t>(lb)];
        if (const MaterialNode* src = FindNode(mat, link.fromNode)) {
          b = EvalColorOutput(state, mat, *src, link.fromSocket, u, v, depth + 1);
        }
      }
      return BlendColor(static_cast<int>(node.params[0] + 0.5f), fac, a, b);
    }
    case MaterialNodeType::ColorRamp: {
      const float fac = EvalScalarInput(state, mat, node, mat_socket::kRampFac, u, v, depth + 1);
      const float p0 = node.params[0];
      const float p1 = node.params[1];
      const float t = std::fabs(p1 - p0) > 1.0e-6f ? Clamp((fac - p0) / (p1 - p0), 0.0f, 1.0f) : (fac >= p0 ? 1.0f : 0.0f);
      return Lerp(node.colorA, node.colorB, t);
    }
    case MaterialNodeType::Math: {
      const float s = ScalarOutput(state, mat, node, socket, u, v, depth + 1);
      return Vec3{s, s, s};
    }
    case MaterialNodeType::UVMap: return Vec3{u, v, 0.0f};
    case MaterialNodeType::Mapping: return Vec3{u, v, 0.0f};
    case MaterialNodeType::Principled: {
      const int li = IncomingLink(mat, node.id, mat_socket::kPrincipledBaseColor);
      if (li >= 0) {
        const MaterialLink& link = mat.links[static_cast<size_t>(li)];
        if (const MaterialNode* src = FindNode(mat, link.fromNode)) {
          return EvalColorOutput(state, mat, *src, link.fromSocket, u, v, depth + 1);
        }
      }
      return node.colorA;
    }
    default: {
      const float s = ScalarOutput(state, mat, node, socket, u, v, depth + 1);
      return Vec3{s, s, s};
    }
  }
}

int UpsertBakedImage(DocumentState& state, const std::string& name, int width, int height, const std::vector<uint8_t>& pixels) {
  std::vector<uint8_t> bytes = EncodeRawImage(width, height, pixels);
  if (bytes.empty()) return -1;
  for (size_t i = 0; i < state.images.size(); ++i) {
    ImageAsset& image = state.images[i];
    if (image.name == name && image.mime == kRawImageMime) {
      if (image.bytes != bytes) image.bytes = std::move(bytes);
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

int BakeColorNode(DocumentState& state, const Material& mat, const MaterialNode& src, int outSocket,
                  const std::string& name, int size) {
  size = ClampInt(size, 16, 512);
  std::vector<uint8_t> pixels(static_cast<size_t>(size) * static_cast<size_t>(size) * 4, 255);
  for (int y = 0; y < size; ++y) {
    for (int x = 0; x < size; ++x) {
      const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(size);
      const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(size);
      const Vec3 c = EvalColorOutput(state, mat, src, outSocket, u, v, 0);
      const size_t off = (static_cast<size_t>(y) * static_cast<size_t>(size) + static_cast<size_t>(x)) * 4;
      pixels[off] = ToByte(Clamp(c.x, 0.0f, 1.0f));
      pixels[off + 1] = ToByte(Clamp(c.y, 0.0f, 1.0f));
      pixels[off + 2] = ToByte(Clamp(c.z, 0.0f, 1.0f));
      pixels[off + 3] = 255;
    }
  }
  return UpsertBakedImage(state, name, size, size, pixels);
}

int BakeScalarMap(DocumentState& state, const Material& mat, const Material& compiled, const MaterialNode& bsdf,
                  const std::string& name, int kind, int size) {
  // kind: 0 occlusion, 1 metallic roughness (G roughness, B metallic).
  size = ClampInt(size, 16, 512);
  std::vector<uint8_t> pixels(static_cast<size_t>(size) * static_cast<size_t>(size) * 4, 255);
  for (int y = 0; y < size; ++y) {
    for (int x = 0; x < size; ++x) {
      const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(size);
      const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(size);
      const size_t off = (static_cast<size_t>(y) * static_cast<size_t>(size) + static_cast<size_t>(x)) * 4;
      if (kind == 0) {
        const float occ = Clamp(EvalScalarInput(state, compiled, bsdf, mat_socket::kPrincipledOcclusion, u, v, 0), 0.0f, 1.0f);
        pixels[off] = ToByte(occ);
        pixels[off + 1] = ToByte(occ);
        pixels[off + 2] = ToByte(occ);
        pixels[off + 3] = 255;
      } else {
        const float rough = Clamp(EvalScalarInput(state, compiled, bsdf, mat_socket::kPrincipledRoughness, u, v, 0), 0.0f, 1.0f);
        const float metal = Clamp(EvalScalarInput(state, compiled, bsdf, mat_socket::kPrincipledMetallic, u, v, 0), 0.0f, 1.0f);
        pixels[off] = 255;
        pixels[off + 1] = ToByte(rough);
        pixels[off + 2] = ToByte(metal);
        pixels[off + 3] = 255;
      }
    }
  }
  return UpsertBakedImage(state, name, size, size, pixels);
}

int BakeNormalFromHeight(DocumentState& state, const std::vector<float>& height, int size, float strength,
                         const std::string& name) {
  if (size < 2 || static_cast<int>(height.size()) != size * size) return -1;
  std::vector<uint8_t> pixels(static_cast<size_t>(size) * static_cast<size_t>(size) * 4, 255);
  auto at = [&](int x, int y) {
    x = ((x % size) + size) % size;
    y = ((y % size) + size) % size;
    return height[static_cast<size_t>(y) * static_cast<size_t>(size) + static_cast<size_t>(x)];
  };
  for (int y = 0; y < size; ++y) {
    for (int x = 0; x < size; ++x) {
      const float dx = (at(x + 1, y) - at(x - 1, y)) * strength;
      const float dy = (at(x, y + 1) - at(x, y - 1)) * strength;
      Vec3 n = Normalize(Vec3{-dx, -dy, 1.0f});
      const size_t off = (static_cast<size_t>(y) * static_cast<size_t>(size) + static_cast<size_t>(x)) * 4;
      pixels[off] = ToByte(n.x * 0.5f + 0.5f);
      pixels[off + 1] = ToByte(n.y * 0.5f + 0.5f);
      pixels[off + 2] = ToByte(n.z * 0.5f + 0.5f);
      pixels[off + 3] = 255;
    }
  }
  return UpsertBakedImage(state, name, size, size, pixels);
}

int BakeNormalFromHeightImage(DocumentState& state, int imageIndex, float strength, const std::string& name) {
  if (imageIndex < 0 || imageIndex >= static_cast<int>(state.images.size())) return -1;
  const ImageAsset& image = state.images[static_cast<size_t>(imageIndex)];
  const int size = 128;
  std::vector<float> height(static_cast<size_t>(size) * static_cast<size_t>(size), 0.5f);
  for (int y = 0; y < size; ++y) {
    for (int x = 0; x < size; ++x) {
      const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(size);
      const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(size);
      Vec3 rgb{0.5f, 0.5f, 0.5f};
      if (!SampleRawBytes(image, u, v, &rgb, nullptr)) return -1;
      height[static_cast<size_t>(y) * static_cast<size_t>(size) + static_cast<size_t>(x)] = Luma(rgb);
    }
  }
  return BakeNormalFromHeight(state, height, size, strength * 24.0f, name);
}

int ReplaceIndexOrMinusOne(DocumentState& state, int imageIndex) {
  return (imageIndex >= 0 && imageIndex < static_cast<int>(state.images.size())) ? imageIndex : -1;
}

void ResolveNormal(DocumentState& state, const Material& mat, const MaterialNode& bsdf,
                   const std::string& prefix, int* outImage, float* outStrength) {
  *outImage = -1;
  *outStrength = 1.0f;
  const int li = IncomingLink(mat, bsdf.id, mat_socket::kPrincipledNormal);
  if (li < 0) return;
  const MaterialLink& link = mat.links[static_cast<size_t>(li)];
  const MaterialNode* src = FindNode(mat, link.fromNode);
  if (!src) return;
  if (src->type == MaterialNodeType::Image) {
    *outImage = ReplaceIndexOrMinusOne(state, static_cast<int>(src->params[0] + (src->params[0] >= 0.0f ? 0.5f : -0.5f)));
    return;
  }
  if (src->type == MaterialNodeType::Bump) {
    const float bumpStrength = src->params[0] * src->params[1];
    const int heightLink = IncomingLink(mat, src->id, mat_socket::kBumpHeight);
    if (heightLink >= 0) {
      const MaterialLink& hl = mat.links[static_cast<size_t>(heightLink)];
      const MaterialNode* heightSrc = FindNode(mat, hl.fromNode);
      if (heightSrc && heightSrc->type == MaterialNodeType::Image && hl.fromSocket == mat_socket::kImageColor) {
        *outImage = BakeNormalFromHeightImage(state, static_cast<int>(heightSrc->params[0] + (heightSrc->params[0] >= 0.0f ? 0.5f : -0.5f)),
                                              bumpStrength, prefix + "_bump");
      } else {
        const int size = 128;
        std::vector<float> height(static_cast<size_t>(size) * static_cast<size_t>(size), 0.5f);
        for (int y = 0; y < size; ++y) {
          for (int x = 0; x < size; ++x) {
            const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(size);
            const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(size);
            height[static_cast<size_t>(y) * static_cast<size_t>(size) + static_cast<size_t>(x)] =
                EvalScalarInput(state, mat, *src, mat_socket::kBumpHeight, u, v, 0);
          }
        }
        *outImage = BakeNormalFromHeight(state, height, size, bumpStrength * 24.0f, prefix + "_bump");
      }
    }
    return;
  }
  if (src->type == MaterialNodeType::NormalMap) {
    const float nmStrength = EvalScalarInput(state, mat, *src, mat_socket::kNormalMapStrength, 0.5f, 0.5f, 0);
    const int cl = IncomingLink(mat, src->id, mat_socket::kNormalMapColor);
    if (cl < 0) return;
    const MaterialLink& colorLink = mat.links[static_cast<size_t>(cl)];
    const MaterialNode* colorSrc = FindNode(mat, colorLink.fromNode);
    if (!colorSrc) return;
    if (colorSrc->type == MaterialNodeType::Image) {
      *outImage = ReplaceIndexOrMinusOne(state, static_cast<int>(colorSrc->params[0] + (colorSrc->params[0] >= 0.0f ? 0.5f : -0.5f)));
      *outStrength = nmStrength;
    } else if (colorSrc->type == MaterialNodeType::Bump) {
      const float bumpStrength = colorSrc->params[0] * colorSrc->params[1];
      const int heightLink = IncomingLink(mat, colorSrc->id, mat_socket::kBumpHeight);
      if (heightLink >= 0) {
        const MaterialLink& hl = mat.links[static_cast<size_t>(heightLink)];
        const MaterialNode* heightSrc = FindNode(mat, hl.fromNode);
        if (heightSrc && heightSrc->type == MaterialNodeType::Image) {
          *outImage = BakeNormalFromHeightImage(
              state, static_cast<int>(heightSrc->params[0] + (heightSrc->params[0] >= 0.0f ? 0.5f : -0.5f)),
              bumpStrength, prefix + "_bump");
          *outStrength = nmStrength;
        }
      }
    }
  }
}

}  // namespace

MaterialNode MakeMaterialNode(MaterialNodeType type, int id, float x, float y) {
  MaterialNode node;
  node.type = type;
  node.id = id;
  node.x = x;
  node.y = y;
  switch (type) {
    case MaterialNodeType::Output:
      node.colorA = {0.8f, 0.8f, 0.8f};
      break;
    case MaterialNodeType::Principled:
      node.colorA = {0.85f, 0.81f, 0.74f};
      node.colorB = {0.0f, 0.0f, 0.0f};
      node.params[0] = 0.0f;  // metallic
      node.params[1] = 0.55f; // roughness
      node.params[2] = 0.0f;  // emission strength
      node.params[3] = 1.0f;  // alpha
      node.params[4] = 1.0f;  // occlusion strength
      break;
    case MaterialNodeType::Image:
      node.params[0] = -1.0f;
      break;
    case MaterialNodeType::UVMap:
      node.params[0] = 0.0f;
      break;
    case MaterialNodeType::Mapping:
      node.params[0] = 1.0f;
      node.params[1] = 1.0f;
      node.params[2] = 0.0f;
      node.params[3] = 0.0f;
      node.params[4] = 0.0f;
      node.params[5] = 0.0f;
      break;
    case MaterialNodeType::MixColor:
      node.params[0] = 0.0f;
      node.params[1] = 0.5f;
      node.colorA = {0.8f, 0.8f, 0.8f};
      node.colorB = {0.2f, 0.2f, 0.2f};
      break;
    case MaterialNodeType::ColorRamp:
      node.params[0] = 0.0f;
      node.params[1] = 1.0f;
      node.params[2] = 0.5f;
      node.colorA = {0.05f, 0.05f, 0.05f};
      node.colorB = {0.95f, 0.95f, 0.95f};
      break;
    case MaterialNodeType::Math:
      node.params[0] = 0.0f;
      node.params[1] = 0.0f;
      node.params[2] = 1.0f;
      node.params[3] = 0.0f;
      break;
    case MaterialNodeType::Bump:
      node.params[0] = 1.0f;
      node.params[1] = 1.0f;
      node.params[2] = 0.5f;
      break;
    case MaterialNodeType::NormalMap:
      node.params[0] = 1.0f;
      break;
  }
  return node;
}

void CreateDefaultMaterialGraph(Material& material) {
  material.nodes.clear();
  material.links.clear();
  const int uvId = 1;
  const int mappingId = 2;
  const int imageId = 3;
  const int bsdfId = 4;
  const int outId = 5;
  MaterialNode uv = MakeMaterialNode(MaterialNodeType::UVMap, uvId, 0.0f, 160.0f);
  MaterialNode mapping = MakeMaterialNode(MaterialNodeType::Mapping, mappingId, 140.0f, 160.0f);
  mapping.params[0] = material.scaleU;
  mapping.params[1] = material.scaleV;
  mapping.params[2] = material.offsetU;
  mapping.params[3] = material.offsetV;
  mapping.params[4] = material.rotation;
  mapping.params[5] = static_cast<float>(ClampInt(material.mapMode, 0, 4));
  MaterialNode image = MakeMaterialNode(MaterialNodeType::Image, imageId, 300.0f, 80.0f);
  image.params[0] = static_cast<float>(material.baseColorImage);
  MaterialNode bsdf = MakeMaterialNode(MaterialNodeType::Principled, bsdfId, 480.0f, 120.0f);
  bsdf.colorA = material.color;
  bsdf.colorB = material.emissive;
  bsdf.params[0] = material.metalness;
  bsdf.params[1] = material.roughness;
  bsdf.params[2] = material.emissionStrength;
  bsdf.params[3] = material.opacity;
  bsdf.params[4] = material.occlusionStrength;
  MaterialNode out = MakeMaterialNode(MaterialNodeType::Output, outId, 760.0f, 150.0f);
  material.nodes = {uv, mapping, image, bsdf, out};
  material.links.push_back({uvId, 0, mappingId, mat_socket::kMappingVector});
  material.links.push_back({mappingId, 0, imageId, mat_socket::kImageVector});
  material.links.push_back({imageId, mat_socket::kImageColor, bsdfId, mat_socket::kPrincipledBaseColor});
  material.links.push_back({bsdfId, 0, outId, mat_socket::kOutputSurface});
}

int FindMaterialNode(const Material& material, int id) {
  for (size_t i = 0; i < material.nodes.size(); ++i) {
    if (material.nodes[i].id == id) return static_cast<int>(i);
  }
  return -1;
}

bool IsMaterialGraphValid(const Material& material) {
  if (material.nodes.empty()) return false;
  for (const MaterialNode& n : material.nodes) {
    if (static_cast<int>(n.type) < 0 || static_cast<int>(n.type) > kMaxMaterialNodeType) return false;
    for (const MaterialNode& other : material.nodes) {
      if (&n != &other && n.id == other.id) return false;
    }
  }
  for (const MaterialLink& l : material.links) {
    const MaterialNode* from = nullptr;
    const MaterialNode* to = nullptr;
    for (const MaterialNode& n : material.nodes) {
      if (n.id == l.fromNode) from = &n;
      if (n.id == l.toNode) to = &n;
    }
    if (!from || !to || from == to) return false;
    if (l.fromSocket < 0 || l.fromSocket >= NodeOutputCount(from->type)) return false;
    if (!NodeHasInput(to->type, l.toSocket)) return false;
  }
  return true;
}

bool CompileMaterialGraph(DocumentState& state, Material& material, const std::string& prefix) {
  if (!material.useNodes) return false;
  if (material.nodes.empty()) CreateDefaultMaterialGraph(material);
  const MaterialNode* outNode = nullptr;
  const MaterialNode* bsdf = nullptr;
  for (const MaterialNode& n : material.nodes) {
    if (n.type == MaterialNodeType::Output) {
      outNode = &n;
      break;
    }
  }
  if (!outNode) return false;
  const int outLink = IncomingLink(material, outNode->id, mat_socket::kOutputSurface);
  if (outLink < 0) return false;
  {
    const MaterialLink& link = material.links[static_cast<size_t>(outLink)];
    const MaterialNode* src = FindNode(material, link.fromNode);
    if (!src || src->type != MaterialNodeType::Principled) return false;
    bsdf = src;
  }
  // Keep the Principled node's unlinked sockets in sync with the basic material
  // sliders. Linked sockets are driven by the graph and are not touched.
  {
    MaterialNode* editable = nullptr;
    for (MaterialNode& n : material.nodes) {
      if (n.id == bsdf->id) editable = &n;
    }
    if (editable) {
      if (IncomingLink(material, bsdf->id, mat_socket::kPrincipledBaseColor) < 0) editable->colorA = material.color;
      if (IncomingLink(material, bsdf->id, mat_socket::kPrincipledMetallic) < 0) editable->params[0] = material.metalness;
      if (IncomingLink(material, bsdf->id, mat_socket::kPrincipledRoughness) < 0) editable->params[1] = material.roughness;
      if (IncomingLink(material, bsdf->id, mat_socket::kPrincipledEmissionColor) < 0) editable->colorB = material.emissive;
      if (IncomingLink(material, bsdf->id, mat_socket::kPrincipledEmissionStrength) < 0) editable->params[2] = material.emissionStrength;
      if (IncomingLink(material, bsdf->id, mat_socket::kPrincipledAlpha) < 0) editable->params[3] = material.opacity;
      if (IncomingLink(material, bsdf->id, mat_socket::kPrincipledOcclusion) < 0) editable->params[4] = material.occlusionStrength;
      bsdf = editable;
    }
  }

  Material compiled = material;
  // Basic fallbacks from the Principled node.
  compiled.color = bsdf->colorA;
  compiled.metalness = Clamp(bsdf->params[0], 0.0f, 1.0f);
  compiled.roughness = Clamp(bsdf->params[1], 0.0f, 1.0f);
  compiled.emissive = bsdf->colorB;
  compiled.emissionStrength = Clamp(bsdf->params[2], 0.0f, 20.0f);
  compiled.opacity = Clamp(bsdf->params[3], 0.0f, 1.0f);
  compiled.occlusionStrength = Clamp(bsdf->params[4], 0.0f, 1.0f);
  compiled.normalStrength = 1.0f;
  compiled.baseColorImage = -1;
  compiled.normalImage = -1;
  compiled.metallicRoughnessImage = -1;
  compiled.occlusionImage = -1;

  // Base color.
  const int baseLink = IncomingLink(material, bsdf->id, mat_socket::kPrincipledBaseColor);
  if (baseLink >= 0) {
    const MaterialLink& link = material.links[static_cast<size_t>(baseLink)];
    const MaterialNode* src = FindNode(material, link.fromNode);
    if (src) {
      if (src->type == MaterialNodeType::Image && link.fromSocket == mat_socket::kImageColor) {
        compiled.baseColorImage = ReplaceIndexOrMinusOne(state, static_cast<int>(src->params[0] + (src->params[0] >= 0.0f ? 0.5f : -0.5f)));
        const UvMapping m = MappingForImageNode(material, *src);
        compiled.mapMode = m.mapMode;
        compiled.scaleU = m.scaleU;
        compiled.scaleV = m.scaleV;
        compiled.offsetU = m.offsetU;
        compiled.offsetV = m.offsetV;
        compiled.rotation = m.rotation;
      } else {
        compiled.baseColorImage = BakeColorNode(state, material, *src, link.fromSocket, prefix + "_base", 256);
        compiled.mapMode = 0;
        compiled.scaleU = 1.0f;
        compiled.scaleV = 1.0f;
        compiled.offsetU = 0.0f;
        compiled.offsetV = 0.0f;
        compiled.rotation = 0.0f;
      }
    }
  } else {
    const UvMapping m = DefaultMapping(material);
    compiled.mapMode = m.mapMode;
    compiled.scaleU = m.scaleU;
    compiled.scaleV = m.scaleV;
    compiled.offsetU = m.offsetU;
    compiled.offsetV = m.offsetV;
    compiled.rotation = m.rotation;
  }

  // Normal and bump.
  ResolveNormal(state, material, *bsdf, prefix, &compiled.normalImage, &compiled.normalStrength);
  compiled.normalStrength = Clamp(compiled.normalStrength, 0.0f, 4.0f);

  // Roughness and metallic. Any graph connection bakes a combined MR map.
  const bool roughLinked = IncomingLink(material, bsdf->id, mat_socket::kPrincipledRoughness) >= 0;
  const bool metalLinked = IncomingLink(material, bsdf->id, mat_socket::kPrincipledMetallic) >= 0;
  if (roughLinked || metalLinked) {
    compiled.metallicRoughnessImage = BakeScalarMap(state, material, material, *bsdf, prefix + "_mr", 1, 256);
    compiled.roughness = 1.0f;
    compiled.metalness = 1.0f;
  }

  // Occlusion.
  const int occLink = IncomingLink(material, bsdf->id, mat_socket::kPrincipledOcclusion);
  if (occLink >= 0) {
    const MaterialLink& link = material.links[static_cast<size_t>(occLink)];
    const MaterialNode* src = FindNode(material, link.fromNode);
    if (src) {
      if (src->type == MaterialNodeType::Image && link.fromSocket == mat_socket::kImageColor) {
        compiled.occlusionImage = ReplaceIndexOrMinusOne(state, static_cast<int>(src->params[0] + (src->params[0] >= 0.0f ? 0.5f : -0.5f)));
      } else {
        compiled.occlusionImage = BakeScalarMap(state, material, material, *bsdf, prefix + "_occ", 0, 256);
      }
    }
  }

  // Emission color and strength.
  const int emLink = IncomingLink(material, bsdf->id, mat_socket::kPrincipledEmissionColor);
  if (emLink >= 0) {
    const MaterialLink& link = material.links[static_cast<size_t>(emLink)];
    if (const MaterialNode* src = FindNode(material, link.fromNode)) {
      compiled.emissive = EvalColorOutput(state, material, *src, link.fromSocket, 0.5f, 0.5f, 0);
      compiled.emissive = {Clamp(compiled.emissive.x, 0.0f, 1.0f), Clamp(compiled.emissive.y, 0.0f, 1.0f),
                           Clamp(compiled.emissive.z, 0.0f, 1.0f)};
    }
  }
  const int esLink = IncomingLink(material, bsdf->id, mat_socket::kPrincipledEmissionStrength);
  if (esLink >= 0) {
    compiled.emissionStrength = Clamp(EvalScalarInput(state, material, *bsdf, mat_socket::kPrincipledEmissionStrength, 0.5f, 0.5f, 0), 0.0f, 20.0f);
  }
  // Alpha.
  const int alphaLink = IncomingLink(material, bsdf->id, mat_socket::kPrincipledAlpha);
  if (alphaLink >= 0) {
    compiled.opacity = Clamp(EvalScalarInput(state, material, *bsdf, mat_socket::kPrincipledAlpha, 0.5f, 0.5f, 0), 0.0f, 1.0f);
  }

  // Paint layers sit on top of the graph result: they are composed over the
  // effective base color and replace the base map and its mapping.
  if (!material.paintLayers.empty()) {
    const int paintImage = ComposePaintLayers(state, material, prefix, compiled.color, compiled.baseColorImage);
    if (paintImage >= 0) {
      compiled.baseColorImage = paintImage;
      compiled.color = {1.0f, 1.0f, 1.0f};
      compiled.mapMode = 0;
      compiled.scaleU = 1.0f;
      compiled.scaleV = 1.0f;
      compiled.offsetU = 0.0f;
      compiled.offsetV = 0.0f;
      compiled.rotation = 0.0f;
    }
  }

  material = compiled;
  return true;
}

bool SampleImageAsset(const std::vector<ImageAsset>& images, int imageIndex, float u, float v, Vec3* rgb,
                      float* alpha) {
  if (imageIndex < 0 || imageIndex >= static_cast<int>(images.size())) return false;
  return SampleRawBytes(images[static_cast<size_t>(imageIndex)], u, v, rgb, alpha);
}

std::vector<uint8_t> GenerateProceduralTexture(int kind, int width, int height, int seed, float scale, Vec3 colorA,
                                               Vec3 colorB) {
  width = ClampInt(width, 8, 2048);
  height = ClampInt(height, 8, 2048);
  kind = ClampInt(kind, 0, kMaxProceduralTexture);
  scale = Clamp(scale, 0.05f, 64.0f);
  std::vector<uint8_t> pixels(static_cast<size_t>(width) * static_cast<size_t>(height) * 4, 255);
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(width);
      const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(height);
      float t = 0.0f;
      Vec3 color = colorA;
      switch (static_cast<ProceduralTexture>(kind)) {
        case ProceduralTexture::Noise:
          t = ValueNoise(u * scale * 8.0f, v * scale * 8.0f, seed);
          break;
        case ProceduralTexture::Voronoi: {
          float cell = 0.0f;
          const float edge = VoronoiDistance(u * scale * 8.0f, v * scale * 8.0f, seed, &cell);
          t = Clamp(edge + cell * 0.25f, 0.0f, 1.0f);
          break;
        }
        case ProceduralTexture::Wave:
          t = 0.5f + 0.5f * std::sin((u + v) * scale * 8.0f + static_cast<float>(seed & 255) * 0.1f);
          break;
        case ProceduralTexture::Checker: {
          const int ix = static_cast<int>(std::floor(u * scale * 8.0f));
          const int iy = static_cast<int>(std::floor(v * scale * 8.0f));
          t = ((ix + iy) & 1) == 0 ? 0.0f : 1.0f;
          break;
        }
        case ProceduralTexture::Gradient:
          t = Clamp((u * 0.35f + v * 0.65f) * scale, 0.0f, 1.0f);
          break;
        case ProceduralTexture::Musgrave:
          t = Fbm(u * scale * 6.0f, v * scale * 6.0f, seed, 5, 0.55f, 2.1f, true, false);
          break;
        case ProceduralTexture::FractalNoise:
          t = Fbm(u * scale * 6.0f, v * scale * 6.0f, seed, 6, 0.5f, 2.0f, false, true);
          break;
      }
      color = Lerp(colorA, colorB, Clamp(t, 0.0f, 1.0f));
      const size_t off = (static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)) * 4;
      pixels[off] = ToByte(color.x);
      pixels[off + 1] = ToByte(color.y);
      pixels[off + 2] = ToByte(color.z);
      pixels[off + 3] = 255;
    }
  }
  return EncodeRawImage(width, height, pixels);
}

}  // namespace caligo
