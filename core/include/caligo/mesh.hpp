#pragma once

#include <array>
#include <cstdint>
#include <unordered_map>
#include <vector>

#include "caligo/math.hpp"

namespace caligo {

struct Face {
  std::vector<int> v;
};

struct Mesh {
  std::vector<Vec3> positions;
  std::vector<Face> faces;

  bool Empty() const { return positions.empty() || faces.empty(); }
  int VertexCount() const { return static_cast<int>(positions.size()); }
  int FaceCount() const { return static_cast<int>(faces.size()); }
};

struct Edge {
  int a = 0;
  int b = 0;
};

inline uint64_t EdgeKey(int a, int b) {
  const uint32_t lo = static_cast<uint32_t>(a < b ? a : b);
  const uint32_t hi = static_cast<uint32_t>(a < b ? b : a);
  return (static_cast<uint64_t>(lo) << 32) | static_cast<uint64_t>(hi);
}

struct Topology {
  std::vector<Edge> edges;
  std::vector<std::vector<int>> edgeFaces;
  std::vector<std::vector<int>> faceEdges;  // faceEdges[f][i] is edge (face.v[i], face.v[i+1])
  std::vector<std::vector<int>> vertexEdges;
  std::vector<std::vector<int>> vertexFaces;
  std::unordered_map<uint64_t, int> edgeMap;

  int FindEdge(int a, int b) const;
};

Topology BuildTopology(const Mesh& mesh);
Vec3 FaceNormal(const Mesh& mesh, int faceIndex);
Vec3 FaceCentroid(const Mesh& mesh, int faceIndex);
float FaceArea(const Mesh& mesh, int faceIndex);
std::vector<std::array<int, 3>> TriangulateFace(const Mesh& mesh, int faceIndex);

// Removes invalid faces (fewer than 3 vertices, repeated consecutive vertices) and
// compacts vertices that no face references.
void CompactMesh(Mesh& mesh);
// Merges vertices that fall within tolerance of each other.
void WeldVertices(Mesh& mesh, float tolerance);

// Primitives. All are placed with their base on y = 0, centered on the origin in x/z.
Mesh MakeBox(float width = 1.0f, float height = 1.0f, float depth = 1.0f);
Mesh MakePlane(float width = 2.0f, float depth = 2.0f);
Mesh MakeCylinder(float radius = 0.5f, float height = 1.0f, int segments = 32);
Mesh MakeSphere(float radius = 0.5f, int segments = 32, int rings = 16);
Mesh MakeCone(float radius = 0.5f, float height = 1.0f, int segments = 32);
Mesh MakeTorus(float majorRadius = 0.35f, float minorRadius = 0.15f, int majorSegments = 32, int minorSegments = 16);
Mesh MakeCircle(float radius = 0.5f, int segments = 32);
Mesh MakeGrid(float width = 2.0f, float depth = 2.0f, int divisions = 8);
Mesh MakeIcosphere(float radius = 0.5f, int subdivisions = 1);

struct Aabb {
  Vec3 min{0.0f, 0.0f, 0.0f};
  Vec3 max{0.0f, 0.0f, 0.0f};
  bool valid = false;
};

Aabb MeshBounds(const Mesh& mesh);

}  // namespace caligo
