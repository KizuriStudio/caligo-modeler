#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "caligo/mesh.hpp"
#include "caligo/ops.hpp"

namespace caligo {

// The active UV layer in Mesh::uvLayers is mirrored into Mesh::cornerUV so
// every existing modifier, renderer and exporter path keeps working with layers.
void SyncUVLayers(Mesh& mesh);
int AddUVLayer(Mesh& mesh, const std::string& name, bool copyCurrent);
bool RemoveUVLayer(Mesh& mesh, int index);
bool SetActiveUVLayer(Mesh& mesh, int index);
bool RenameUVLayer(Mesh& mesh, int index, const std::string& name);

struct UVIslandSet {
  std::vector<int> faceIsland;
  std::vector<std::vector<int>> islands;
  int count = 0;
};

// Connected face components across edges that are not marked as seams.
UVIslandSet ComputeUVIslands(const Mesh& mesh, bool ignoreSeams = false);
int CountSeamEdges(const Mesh& mesh);
// Marks edges whose adjacent face normals differ by at least angleDeg as seams.
int MarkSharpSeams(Mesh& mesh, float angleDeg);

// Fills mesh.cornerUV from scratch. mode 0 angle based, 1 conformal LSCM,
// 2 minimum stretch. Seams split the mesh into islands.
bool UnwrapMeshUV(Mesh& mesh, int mode);
// Ready-made projections. mode 0 box, 1 cylinder, 2 sphere.
void ProjectMeshUV(Mesh& mesh, int mode, float scale, int axis = 1);
// Project from a world-to-clip matrix. worldPositions mirrors mesh.positions.
void ProjectMeshUVCamera(Mesh& mesh, const std::vector<Vec3>& worldPositions, const Mat4& viewProj);

struct UVPackResult {
  bool ok = false;
  int islands = 0;
  float scale = 0.0f;
};

UVPackResult PackMeshUV(Mesh& mesh, float margin, bool allowRotate);

struct UVFaceMetrics {
  std::vector<float> stretch;   // 0 perfect, relative to the mesh median density
  std::vector<uint8_t> overlap;
  float medianDensity = 0.0f;
};

UVFaceMetrics MeasureUV(const Mesh& mesh, bool detectOverlap = true);

// Rigidly aligns islands on opposite sides of the selected seam edges so their
// UVs touch. Selected keys must be EdgeKey(a, b).
bool StitchUVSeams(Mesh& mesh, const std::vector<uint64_t>& selectedEdges);
// Averages the UV corners across the selected seam edges.
bool WeldUVSeams(Mesh& mesh, const std::vector<uint64_t>& selectedEdges);

// Scales every island (or only faces in faceMask when non-null and non-empty)
// so sqrt(UV area) / sqrt(3D area) = pixelsPerUnit / textureSize.
bool SetUVTexelDensity(Mesh& mesh, float pixelsPerUnit, float textureSize,
                       const std::vector<uint8_t>* faceMask = nullptr);
// Copies the texel density of the active/last selected island to the other
// selected islands (or to every island when all is true).
bool CopyUVTexelDensity(Mesh& mesh, bool all, const std::vector<uint8_t>* faceMask = nullptr);
// Transform helpers. The mask selects faces; an empty mask means all faces.
bool UVTransformFaces(Mesh& mesh, const std::vector<uint8_t>& faceMask, int kind, float value, int axis);
bool UVAlignFaces(Mesh& mesh, const std::vector<uint8_t>& faceMask, int axis, int mode);

float UVBoundsWidth(const Mesh& mesh);
float UVBoundsHeight(const Mesh& mesh);

// Face mask derived from the 3D selection so the UV editor follows viewport
// selection in vertex, edge and face modes.
std::vector<uint8_t> UVFaceMaskFromSelection(const Mesh& mesh, const Selection& sel, SelectionMode mode);
// Spaces selected islands evenly between the outermost selected bounds.
bool UVDistributeIslands(Mesh& mesh, const std::vector<uint8_t>& faceMask, int axis);
// Face under a UV point. tolerance is in UV units; returns -1 when nothing is hit.
int UVPickFace(const Mesh& mesh, const Vec2& uv, float tolerance);
// Exports the active UV layout as wireframe. PNG is written when png is true,
// otherwise SVG. imageSize is the output size in pixels for PNG and the SVG
// viewBox size.
bool ExportUVLayout(const Mesh& mesh, const std::string& path, bool png, int imageSize, float lineWidth,
                    bool transparent);

}  // namespace caligo
