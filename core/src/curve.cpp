#include "caligo/scene.hpp"

#include <algorithm>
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

}  // namespace caligo
