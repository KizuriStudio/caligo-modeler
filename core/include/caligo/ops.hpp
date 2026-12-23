#pragma once

#include <cstdint>
#include <unordered_set>
#include <vector>

#include "caligo/mesh.hpp"

namespace caligo {

enum class SelectionMode : int { Object = 0, Vertex = 1, Edge = 2, Face = 3 };

struct Selection {
  std::vector<uint8_t> verts;
  std::vector<uint8_t> faces;
  std::unordered_set<uint64_t> edges;

  void Resize(const Mesh& mesh);
  void Clear();
  bool Empty() const;
  int VertexCount() const;
  int FaceCount() const;
  int EdgeCount() const { return static_cast<int>(edges.size()); }
};

// Face mode.
bool ExtrudeFaces(Mesh& mesh, Selection& sel, float distance);
bool ExtrudeFacesIndividual(Mesh& mesh, Selection& sel, float distance);
bool InsetFaces(Mesh& mesh, Selection& sel, float amount);
bool InsetRegionFaces(Mesh& mesh, Selection& sel, float amount);
bool SpinFaces(Mesh& mesh, Selection& sel, int axis, float angleDeg, int steps);
bool BridgeSelectedFaces(Mesh& mesh, Selection& sel);
bool SubdivideSelectedFaces(Mesh& mesh, Selection& sel);
bool DuplicateSelectedFaces(Mesh& mesh, Selection& sel);
bool DissolveSelectedFaces(Mesh& mesh, Selection& sel);

// Edge mode.
bool ExtrudeEdges(Mesh& mesh, Selection& sel, float distance);
bool LoopCutAtEdge(Mesh& mesh, Selection& sel, uint64_t edgeKey, float t);

// Whole mesh.
bool BevelAllEdges(Mesh& mesh, Selection& sel, float width, int segments = 1);
bool BevelSelectedEdges(Mesh& mesh, Selection& sel, float width, int segments, bool selectionOnly);
bool RecalculateNormals(Mesh& mesh);
bool BisectMesh(Mesh& mesh, Selection& sel, const Vec3& planePoint, const Vec3& planeNormal);

// Fill, inflate, triangulate and symmetrize.
bool FillSelectedFace(Mesh& mesh, Selection& sel, SelectionMode mode, int* outFace = nullptr);
bool InflateSelection(Mesh& mesh, Selection& sel, SelectionMode mode, float distance);
bool TriangulateSelectedFaces(Mesh& mesh, Selection& sel);
bool PokeSelectedFaces(Mesh& mesh, Selection& sel);
int FillAllHoles(Mesh& mesh);
bool SymmetrizeMesh(Mesh& mesh, int axis);

// Any mesh mode.
bool MergeSelected(Mesh& mesh, Selection& sel, SelectionMode mode, int* outVertex);
bool DeleteSelected(Mesh& mesh, Selection& sel, SelectionMode mode);

}  // namespace caligo
