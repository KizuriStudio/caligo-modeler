#include "caligo/scene.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace caligo {

// Avalia um segmento c�bico de B�zier entre p0 e p3 com al�as h0 (de p0) e h1 (de p3).
// t varia de 0 a 1.
static Vec3 EvalBezierSegment(const Vec3& p0, const Vec3& h0, const Vec3& h1, const Vec3& p3, float t) {
  const float omt = 1.0f - t;
  const float omt2 = omt * omt;
  const float omt3 = omt2 * omt;
  const float t2 = t * t;
  const float t3 = t2 * t;
  return p0 * omt3 + h0 * (3.0f * omt2 * t) + h1 * (3.0f * omt * t2) + p3 * t3;
}

Mesh EvaluateCurve(const Curve& curve, int resolution) {
  Mesh mesh;
  if (curve.points.size() < 2) return mesh;

  const int pointCount = static_cast<int>(curve.points.size());
  const int segmentCount = curve.closed ? pointCount : pointCount - 1;
  const int totalVerts = segmentCount * resolution;
  mesh.positions.reserve(static_cast<size_t>(totalVerts));

  for (int seg = 0; seg < segmentCount; ++seg) {
    const int p0Index = seg;
    const int p3Index = curve.closed ? (seg + 1) % pointCount : seg + 1;
    const CurvePoint& p0 = curve.points[static_cast<size_t>(p0Index)];
    const CurvePoint& p3 = curve.points[static_cast<size_t>(p3Index)];
    const Vec3 h0 = p0.handleFree ? p0.position + p0.handleRight : p0.position;
    const Vec3 h1 = p3.handleFree ? p3.position + p3.handleLeft : p3.position;

    for (int i = 0; i < resolution; ++i) {
      const float t = static_cast<float>(i) / static_cast<float>(resolution);
      mesh.positions.push_back(EvalBezierSegment(p0.position, h0, h1, p3.position, t));
    }
  }

  // Gera linhas conectando os v�rtices consecutivos.
  mesh.faces.reserve(static_cast<size_t>(segmentCount * resolution));
  for (int seg = 0; seg < segmentCount; ++seg) {
    for (int i = 0; i < resolution; ++i) {
      const int a = seg * resolution + i;
      const int b = seg * resolution + ((i + 1) % resolution);
      if (a != b) {
        mesh.faces.push_back(Face{{a, b, -1}});  // Face de 2 v�rtices (linha)
      }
    }
    if (curve.closed) {
      // Fecha o segmento conectando o �ltimo ponto ao primeiro do pr�ximo segmento.
      const int last = seg * resolution + (resolution - 1);
      const int first = ((seg + 1) % segmentCount) * resolution;
      if (last != first) {
        mesh.faces.push_back(Face{{last, first, -1}});
      }
    }
  }

  return mesh;
}

// ---- Font de traço simples para texto 3D ----------------------------------
// Cada caractere é definido por uma série de segmentos de linha no espaço UV
// normalizado (0..1). Os segmentos são escalados pelo parâmetro size.

namespace {

struct StrokeChar {
  char ch;
  // Lista de pares (x1,y1,x2,y2) definindo segmentos.
  const float* segs;
  int segCount;
  float advance;  // largura do caractere em unidades normalizadas.
};

// Segmentos para cada caractere (coordenadas normalizadas 0..1).
// Apenas os mais comuns para manter o código enxuto.

static const float seg_space[] = { 0.0f, 0.0f, 0.0f, 0.0f };
static const float seg_excl[] = { 0.5f, 0.15f, 0.5f, 0.85f };
static const float seg_quote[] = { 0.35f, 0.85f, 0.45f, 0.95f, 0.45f, 0.95f, 0.55f, 0.85f };
static const float seg_hash[] = {
  0.25f, 0.15f, 0.25f, 0.85f, 0.75f, 0.15f, 0.75f, 0.85f,
  0.15f, 0.45f, 0.85f, 0.45f, 0.15f, 0.55f, 0.85f, 0.55f
};
static const float seg_dollar[] = {
  0.5f, 0.15f, 0.5f, 0.85f, 0.5f, 0.5f, 0.85f, 0.5f, 0.5f, 0.5f, 0.15f, 0.5f,
  0.5f, 0.85f, 0.5f, 1.0f, 0.15f, 1.0f, 0.15f, 0.85f
};
static const float seg_percent[] = {
  0.25f, 0.15f, 0.5f, 0.5f, 0.75f, 0.85f,
  0.75f, 0.15f, 0.5f, 0.5f, 0.25f, 0.85f,
  0.25f, 0.85f, 0.75f, 0.15f
};
static const float seg_ampersand[] = {
  0.4f, 0.2f, 0.5f, 0.3f, 0.6f, 0.4f, 0.6f, 0.5f, 0.5f, 0.6f, 0.4f, 0.7f,
  0.4f, 0.7f, 0.4f, 0.5f, 0.5f, 0.4f, 0.6f, 0.3f
};
static const float seg_A[] = {
  0.3f, 0.15f, 0.5f, 0.85f, 0.7f, 0.15f,
  0.35f, 0.5f, 0.65f, 0.5f
};
static const float seg_B[] = {
  0.3f, 0.15f, 0.3f, 0.85f, 0.6f, 0.5f, 0.3f, 0.5f,
  0.6f, 0.85f, 0.3f, 0.85f
};
static const float seg_C[] = {
  0.7f, 0.15f, 0.3f, 0.15f, 0.3f, 0.85f, 0.7f, 0.85f
};
static const float seg_D[] = {
  0.3f, 0.15f, 0.3f, 0.85f, 0.7f, 0.85f, 0.7f, 0.15f, 0.3f, 0.15f
};
static const float seg_E[] = {
  0.7f, 0.15f, 0.3f, 0.15f, 0.3f, 0.5f, 0.6f, 0.5f, 0.3f, 0.5f, 0.3f, 0.85f, 0.7f, 0.85f
};
static const float seg_F[] = {
  0.7f, 0.15f, 0.3f, 0.15f, 0.3f, 0.5f, 0.6f, 0.5f, 0.3f, 0.5f
};
static const float seg_G[] = {
  0.7f, 0.15f, 0.3f, 0.15f, 0.3f, 0.5f, 0.6f, 0.5f, 0.6f, 0.85f, 0.3f, 0.85f
};
static const float seg_H[] = {
  0.3f, 0.15f, 0.3f, 0.85f, 0.3f, 0.5f, 0.7f, 0.5f, 0.7f, 0.15f, 0.7f, 0.85f
};
static const float seg_I[] = {
  0.5f, 0.15f, 0.5f, 0.85f
};
static const float seg_J[] = {
  0.7f, 0.15f, 0.7f, 0.75f, 0.5f, 0.85f, 0.3f, 0.85f
};
static const float seg_K[] = {
  0.3f, 0.15f, 0.3f, 0.85f, 0.3f, 0.5f, 0.7f, 0.15f, 0.3f, 0.5f, 0.7f, 0.85f
};
static const float seg_L[] = {
  0.3f, 0.15f, 0.3f, 0.85f, 0.7f, 0.85f
};
static const float seg_M[] = {
  0.3f, 0.15f, 0.3f, 0.85f, 0.5f, 0.5f, 0.7f, 0.85f, 0.7f, 0.15f
};
static const float seg_N[] = {
  0.3f, 0.15f, 0.3f, 0.85f, 0.3f, 0.85f, 0.7f, 0.15f, 0.7f, 0.15f, 0.7f, 0.85f
};
static const float seg_O[] = {
  0.3f, 0.5f, 0.5f, 0.15f, 0.7f, 0.5f, 0.5f, 0.85f, 0.3f, 0.5f
};
static const float seg_P[] = {
  0.3f, 0.15f, 0.3f, 0.5f, 0.6f, 0.5f, 0.6f, 0.15f, 0.3f, 0.15f
};
static const float seg_Q[] = {
  0.3f, 0.5f, 0.5f, 0.15f, 0.7f, 0.5f, 0.5f, 0.85f, 0.3f, 0.5f, 0.6f, 0.7f, 0.8f, 0.9f
};
static const float seg_R[] = {
  0.3f, 0.15f, 0.3f, 0.5f, 0.6f, 0.5f, 0.6f, 0.15f, 0.3f, 0.15f, 0.6f, 0.5f, 0.7f, 0.85f
};
static const float seg_S[] = {
  0.7f, 0.2f, 0.4f, 0.2f, 0.4f, 0.5f, 0.6f, 0.5f, 0.6f, 0.8f, 0.3f, 0.8f
};
static const float seg_T[] = {
  0.3f, 0.15f, 0.7f, 0.15f, 0.5f, 0.15f, 0.5f, 0.85f
};
static const float seg_U[] = {
  0.3f, 0.15f, 0.3f, 0.75f, 0.5f, 0.85f, 0.7f, 0.75f, 0.7f, 0.15f
};
static const float seg_V[] = {
  0.3f, 0.15f, 0.5f, 0.85f, 0.7f, 0.15f
};
static const float seg_W[] = {
  0.3f, 0.15f, 0.45f, 0.85f, 0.55f, 0.15f, 0.65f, 0.85f, 0.7f, 0.15f
};
static const float seg_X[] = {
  0.3f, 0.15f, 0.7f, 0.85f, 0.7f, 0.15f, 0.3f, 0.85f
};
static const float seg_Y[] = {
  0.3f, 0.15f, 0.5f, 0.5f, 0.7f, 0.15f, 0.5f, 0.5f, 0.5f, 0.85f
};
static const float seg_Z[] = {
  0.7f, 0.15f, 0.3f, 0.15f, 0.7f, 0.85f, 0.3f, 0.85f
};
static const float seg_0[] = {
  0.5f, 0.85f, 0.3f, 0.5f, 0.5f, 0.15f, 0.7f, 0.5f, 0.5f, 0.85f
};
static const float seg_1[] = {
  0.5f, 0.15f, 0.6f, 0.85f, 0.4f, 0.85f
};
static const float seg_2[] = {
  0.7f, 0.15f, 0.4f, 0.15f, 0.5f, 0.5f, 0.6f, 0.5f, 0.3f, 0.85f, 0.7f, 0.85f
};
static const float seg_3[] = {
  0.7f, 0.15f, 0.5f, 0.15f, 0.5f, 0.5f, 0.7f, 0.5f, 0.5f, 0.85f, 0.7f, 0.85f
};
static const float seg_4[] = {
  0.3f, 0.15f, 0.3f, 0.5f, 0.7f, 0.5f, 0.7f, 0.85f, 0.7f, 0.15f
};
static const float seg_5[] = {
  0.7f, 0.15f, 0.3f, 0.15f, 0.3f, 0.5f, 0.6f, 0.5f, 0.6f, 0.85f, 0.3f, 0.85f
};
static const float seg_6[] = {
  0.7f, 0.5f, 0.3f, 0.5f, 0.3f, 0.15f, 0.6f, 0.15f, 0.6f, 0.35f, 0.5f, 0.5f,
  0.7f, 0.5f, 0.7f, 0.85f, 0.3f, 0.85f
};
static const float seg_7[] = {
  0.7f, 0.15f, 0.3f, 0.85f
};
static const float seg_8[] = {
  0.5f, 0.15f, 0.3f, 0.35f, 0.5f, 0.5f, 0.7f, 0.35f, 0.5f, 0.85f,
  0.5f, 0.5f, 0.3f, 0.65f, 0.5f, 0.85f
};
static const float seg_9[] = {
  0.3f, 0.85f, 0.5f, 0.5f, 0.7f, 0.85f, 0.7f, 0.5f, 0.5f, 0.5f, 0.5f, 0.15f
};

// Tabela de caracteres.
static const StrokeChar kChars[] = {
  {' ', seg_space, 0, 0.6f},
  {'!', seg_excl, 1, 0.6f},
  {'\'', seg_quote, 2, 0.6f},
  {'#', seg_hash, 8, 0.6f},
  {'$', seg_dollar, 10, 0.6f},
  {'%', seg_percent, 6, 0.6f},
  {'&', seg_ampersand, 12, 0.7f},
  {'A', seg_A, 6, 0.7f},
  {'B', seg_B, 6, 0.7f},
  {'C', seg_C, 4, 0.7f},
  {'D', seg_D, 4, 0.7f},
  {'E', seg_E, 7, 0.7f},
  {'F', seg_F, 5, 0.7f},
  {'G', seg_G, 6, 0.7f},
  {'H', seg_H, 6, 0.7f},
  {'I', seg_I, 1, 0.5f},
  {'J', seg_J, 4, 0.7f},
  {'K', seg_K, 6, 0.7f},
  {'L', seg_L, 3, 0.7f},
  {'M', seg_M, 6, 0.8f},
  {'N', seg_N, 6, 0.7f},
  {'O', seg_O, 5, 0.7f},
  {'P', seg_P, 5, 0.7f},
  {'Q', seg_Q, 6, 0.8f},
  {'R', seg_R, 7, 0.7f},
  {'S', seg_S, 6, 0.7f},
  {'T', seg_T, 4, 0.7f},
  {'U', seg_U, 5, 0.7f},
  {'V', seg_V, 3, 0.7f},
  {'W', seg_W, 7, 0.8f},
  {'X', seg_X, 4, 0.7f},
  {'Y', seg_Y, 5, 0.7f},
  {'Z', seg_Z, 4, 0.7f},
  {'0', seg_0, 5, 0.7f},
  {'1', seg_1, 3, 0.6f},
  {'2', seg_2, 7, 0.7f},
  {'3', seg_3, 6, 0.7f},
  {'4', seg_4, 5, 0.7f},
  {'5', seg_5, 6, 0.7f},
  {'6', seg_6, 12, 0.7f},
  {'7', seg_7, 2, 0.7f},
  {'8', seg_8, 10, 0.7f},
  {'9', seg_9, 6, 0.7f},
};

const StrokeChar* FindChar(char ch) {
  for (const StrokeChar& c : kChars) {
    if (c.ch == ch) return &c;
  }
  return nullptr;
}

}  // namespace

Mesh MakeText(const std::string& text, float size) {
  Mesh mesh;
  float cursorX = 0.0f;
  const float depth = std::max(0.02f, size * 0.08f);

  for (char ch : text) {
    if (ch == ' ') {
      cursorX += 0.6f * size;
      continue;
    }
    // The built-in stroke alphabet is stored in uppercase. Text input is
    // commonly lowercase, so normalize ASCII letters before lookup instead of
    // silently producing an empty-looking object.
    const char lookup = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    const StrokeChar* fc = FindChar(lookup);
    if (!fc) {
      cursorX += 0.6f * size;
      continue;
    }
    for (int s = 0; s < fc->segCount; ++s) {
      const float* seg = &fc->segs[s * 4];
      const Vec3 p0{cursorX + seg[0] * size, seg[1] * size, -depth * 0.5f};
      const Vec3 p1{cursorX + seg[2] * size, seg[3] * size, -depth * 0.5f};
      const Vec3 tangent = Normalize(p1 - p0);
      const Vec3 normal{-tangent.y, tangent.x, 0.0f};
      const float width = std::max(size * 0.075f, depth * 0.5f);
      const Vec3 a = p0 + normal * width;
      const Vec3 b = p0 - normal * width;
      const Vec3 c = p1 - normal * width;
      const Vec3 d = p1 + normal * width;
      const int base = static_cast<int>(mesh.positions.size());
      mesh.positions.insert(mesh.positions.end(), {a, b, c, d,
          a + Vec3{0.0f, 0.0f, depth}, b + Vec3{0.0f, 0.0f, depth},
          c + Vec3{0.0f, 0.0f, depth}, d + Vec3{0.0f, 0.0f, depth}});
      mesh.faces.push_back(Face{{base, base + 3, base + 2, base + 1}});
      mesh.faces.push_back(Face{{base + 4, base + 5, base + 6, base + 7}});
      mesh.faces.push_back(Face{{base, base + 1, base + 5, base + 4}});
      mesh.faces.push_back(Face{{base + 1, base + 2, base + 6, base + 5}});
      mesh.faces.push_back(Face{{base + 2, base + 3, base + 7, base + 6}});
      mesh.faces.push_back(Face{{base + 3, base, base + 4, base + 7}});
    }
    cursorX += fc->advance * size;
  }

  return mesh;
}

Mesh CurveToMesh(const Curve& curve, float thickness) {
  Mesh mesh = EvaluateCurve(curve, 16);
  if (thickness <= 0.0f || mesh.positions.size() < 2) return mesh;

  // Extrude a linha para um tubo simples usando quadrados ao redor de cada segmento.
  std::vector<Vec3> newPositions;
  std::vector<Face> newFaces;

  for (size_t i = 0; i + 1 < mesh.positions.size(); ++i) {
    const Vec3& p0 = mesh.positions[i];
    const Vec3& p1 = mesh.positions[i + 1];
    Vec3 dir = {p1.x - p0.x, p1.y - p0.y, p1.z - p0.z};
    float len = std::sqrt(dir.x * dir.x + dir.y * dir.y + dir.z * dir.z);
    if (len < 1.0e-6f) continue;
    dir = {dir.x / len, dir.y / len, dir.z / len};

    // Vetor perpendicular arbitrário.
    Vec3 up{0.0f, 1.0f, 0.0f};
    if (std::fabs(dir.y) > 0.9f) up = {0.0f, 0.0f, 1.0f};
    Vec3 right = Cross(dir, up);
    float rlen = std::sqrt(right.x * right.x + right.y * right.y + right.z * right.z);
    if (rlen < 1.0e-6f) continue;
    right = {right.x / rlen, right.y / rlen, right.z / rlen};
    Vec3 perp = Cross(dir, right);

    float h = thickness * 0.5f;
    Vec3 o0 = {p0.x + right.x * h + perp.x * h, p0.y + right.y * h + perp.y * h, p0.z + right.z * h + perp.z * h};
    Vec3 o1 = {p0.x - right.x * h + perp.x * h, p0.y - right.y * h + perp.y * h, p0.z - right.z * h + perp.z * h};
    Vec3 o2 = {p1.x - right.x * h - perp.x * h, p1.y - right.y * h - perp.y * h, p1.z - right.z * h - perp.z * h};
    Vec3 o3 = {p1.x + right.x * h - perp.x * h, p1.y + right.y * h - perp.y * h, p1.z + right.z * h - perp.z * h};

    int base = static_cast<int>(newPositions.size());
    newPositions.push_back(o0);
    newPositions.push_back(o1);
    newPositions.push_back(o2);
    newPositions.push_back(o3);
    newFaces.push_back(Face{{base, base + 1, base + 2}});
    newFaces.push_back(Face{{base, base + 2, base + 3}});
  }

  mesh.positions = std::move(newPositions);
  mesh.faces = std::move(newFaces);
  return mesh;
}

}  // namespace caligo
