#pragma once

#include <cstdint>
#include <unordered_set>
#include <vector>

#include "caligo/mesh.hpp"

namespace caligo {

enum class SelectionMode : int { Object = 0, Vertex = 1, Edge = 2, Face = 3, Armature = 4, Pose = 5 };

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
bool BevelSelectedEdges(Mesh& mesh, Selection& sel, float width, int segments, bool selectionOnly,
                         float profile = 0.5f, float percent = 0.0f, float angleLimitDeg = 0.0f);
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

// Phase 3 modeling operations.
bool ExtrudeFacesAlong(Mesh& mesh, Selection& sel, const Vec3& offset, float normalScale);
bool ExtrudeFacesIndividualAlong(Mesh& mesh, Selection& sel, const Vec3& offset, float normalScale);
bool InsetFacesDepth(Mesh& mesh, Selection& sel, float amount, float depth, bool region);
bool SpinFacesEx(Mesh& mesh, Selection& sel, const Vec3& axisDir, const Vec3& pivot, float angleDeg, int steps,
                 bool duplicate, bool mergeEnds);
bool BisectMeshEx(Mesh& mesh, Selection& sel, const Vec3& planePoint, const Vec3& planeNormal, bool fill,
                  int keepSide);
bool SlideSelection(Mesh& mesh, Selection& sel, SelectionMode mode, float factor);
bool LoopCutAtEdgeEx(Mesh& mesh, Selection& sel, uint64_t edgeKey, int cuts, float slide, bool selectRing);
bool GridFillSelected(Mesh& mesh, Selection& sel);
bool BridgeEdgeLoops(Mesh& mesh, Selection& sel, int segments, bool twist);
bool BridgeSelectedFacesEx(Mesh& mesh, Selection& sel, int segments, bool twist);
bool TransformSelectedVertices(Mesh& mesh, Selection& sel, SelectionMode mode, int op, int axis, float factor);
bool RipSelection(Mesh& mesh, Selection& sel, SelectionMode mode, const Vec3& direction, float factor, bool fill);
bool SplitSelectionGeometry(Mesh& mesh, Selection& sel, SelectionMode mode);
bool SplitBySelectedEdges(Mesh& mesh, Selection& sel);
bool WeldSelected(Mesh& mesh, Selection& sel, SelectionMode mode, bool toCenter);
int RemoveDegenerateGeometry(Mesh& mesh, Selection& sel, float tolerance);
bool SelectSimilar(Mesh& mesh, Selection& sel, SelectionMode mode, int criterion, float threshold);
bool SelectBoundary(Mesh& mesh, Selection& sel, SelectionMode mode);
bool SelectNonManifold(Mesh& mesh, Selection& sel, SelectionMode mode);
bool SelectFacesBySideCount(Mesh& mesh, Selection& sel, int sides);
bool SelectShortestPath(Mesh& mesh, Selection& sel, SelectionMode mode);
bool KnifeCutMesh(Mesh& mesh, Selection& sel, const std::vector<Vec3>& points, const Vec3& viewDir);
bool KnifeProjectMesh(Mesh& mesh, Selection& sel, const Mesh& cutter, const Vec3& viewDir);

}  // namespace caligo
