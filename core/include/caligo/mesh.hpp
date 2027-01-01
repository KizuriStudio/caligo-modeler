#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "caligo/math.hpp"

namespace caligo {

struct Face {
  std::vector<int> v;
};

// Per-edge marks like seam, sharp, crease and bevel weight. Keys are EdgeKey(a, b)
// and the list stays sorted by key so undo copies and serialization are deterministic.
inline constexpr uint8_t kEdgeSeam = 1;
inline constexpr uint8_t kEdgeSharp = 2;

struct EdgeAttribute {
  uint64_t key = 0;
  uint8_t flags = 0;
  float crease = 0.0f;
  float bevelWeight = 0.0f;
};

struct VertexGroup {
  std::string name;
  // Empty means every vertex has weight zero; otherwise one weight per vertex.
  std::vector<float> weights;
};

// A named UV layer. layer 0 starts as "UVMap".

// Corner streams (UV, color, custom normal) follow face order: for face f, its
// corners start at the sum of the vertex counts of all previous faces.
struct UVLayer {
  std::string name = "UVMap";
  std::vector<Vec2> uv;
};

struct MorphTarget {
  std::string name;
  std::vector<Vec3> positionDeltas;
  std::vector<Vec3> normalDeltas;
};

struct Mesh {
  std::vector<Vec3> positions;
  std::vector<Face> faces;
  // Active UV layer. Extra layers live in uvLayers and stay aligned to corners.
  std::vector<Vec2> cornerUV;
  std::vector<UVLayer> uvLayers;
  int activeUVLayer = 0;
  std::vector<Vec4> cornerColor;
  std::vector<Vec3> cornerNormal;
  std::vector<uint16_t> faceMaterial;
  std::vector<EdgeAttribute> edgeAttributes;
  std::vector<VertexGroup> vertexGroups;
  std::vector<MorphTarget> morphTargets;
  std::vector<float> morphWeights;
  // Sculpt mask weight per vertex (0 free, 1 protected). Empty means no mask.
  std::vector<float> mask;

  bool Empty() const { return positions.empty() || faces.empty(); }
  int VertexCount() const { return static_cast<int>(positions.size()); }
  int FaceCount() const { return static_cast<int>(faces.size()); }
  size_t CornerCount() const {
    size_t total = 0;
    for (const Face& face : faces) total += face.v.size();
    return total;
  }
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

// Attribute helpers. Invalid or missing layers fall back to safe defaults so old
// projects and freshly generated primitives behave like untextured slot 0 meshes.
size_t CornerOffset(const Mesh& mesh, int face);
bool CornerUVAt(const Mesh& mesh, int face, int corner, Vec2* out);
bool CornerColorAt(const Mesh& mesh, int face, int corner, Vec4* out);
void FillCornerUV(Mesh& mesh, const Vec2& value);
void FillCornerColor(Mesh& mesh, const Vec4& value);
void GenerateBoxUVs(Mesh& mesh, float scale = 1.0f);
uint16_t FaceMaterialAt(const Mesh& mesh, int face);
void SetFaceMaterial(Mesh& mesh, int face, uint16_t slot);
const EdgeAttribute* FindEdgeAttribute(const Mesh& mesh, uint64_t key);
void SetEdgeAttribute(Mesh& mesh, uint64_t key, const EdgeAttribute& attribute);
void RemoveEdgeAttribute(Mesh& mesh, uint64_t key);
int AddVertexGroup(Mesh& mesh, const std::string& name);
int FindVertexGroup(const Mesh& mesh, const std::string& name);
void RemoveVertexGroup(Mesh& mesh, int index);
void SetVertexWeight(Mesh& mesh, int group, int vertex, float weight);
float VertexWeight(const Mesh& mesh, int group, int vertex);
// Drops or resizes layers that no longer match the face and vertex counts.
void SyncMeshAttributes(Mesh& mesh);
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
