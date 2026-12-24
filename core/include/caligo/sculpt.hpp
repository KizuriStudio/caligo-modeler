#pragma once

#include <vector>

#include "caligo/mesh.hpp"

namespace caligo {

struct SculptTri {
  int a = 0;
  int b = 0;
  int c = 0;
  int face = 0;
};

struct SculptBvhNode {
  Vec3 bmin;
  Vec3 bmax;
  int left = -1;
  int right = -1;
  int parent = -1;
  int start = 0;
  int count = 0;
  bool Leaf() const { return left < 0; }
};

// Cached spatial data for interactive sculpting: uniform vertex grid for brush
// queries, vertex to face adjacency for local normals and a triangle BVH for
// picking. Built once per stroke and refitted locally while the brush moves.
struct SculptAccel {
  bool valid = false;
  // Vertex grid.
  Vec3 gmin{0.0f, 0.0f, 0.0f};
  Vec3 gmax{0.0f, 0.0f, 0.0f};
  float cell = 1.0f;
  int nx = 1;
  int ny = 1;
  int nz = 1;
  std::vector<int> cellStart;
  std::vector<int> cellVerts;
  // Vertex to face adjacency.
  std::vector<int> faceStart;
  std::vector<int> vertFaces;
  // Picking BVH.
  std::vector<SculptTri> tris;
  std::vector<int> triOrder;
  std::vector<SculptBvhNode> nodes;
  std::vector<int> triLeaf;
  std::vector<int> faceTriStart;
  int root = -1;
};

enum class SculptBrush : int {
  Draw = 0,
  Inflate = 1,
  Smooth = 2,
  Grab = 3,
  Flatten = 4,
  Pinch = 5,
  Twist = 6,
  Clay = 7,
  Crease = 8,
  Fold = 9,
  Stretch = 10,
  Pattern = 11,
  Mask = 12
};

// Area-weighted vertex normals, normalized. Isolated vertices get a zero vector.
std::vector<Vec3> ComputeVertexNormals(const Mesh& mesh);

// Applies one dab for every brush except Grab. For Grab the delta is applied
// with falloff weights around center. Returns true when at least one vertex moved.
bool ApplySculptBrush(Mesh& mesh, int brush, const Vec3& center, const Vec3& normal, float radius,
                      float strength, bool subtract, const Vec3& delta = Vec3{0.0f, 0.0f, 0.0f});

void BuildSculptAccel(const Mesh& mesh, SculptAccel& accel);
// Builds only the triangle BVH used for picking, without the vertex grid or
// face adjacency needed by brushes. Used to pick objects in dense scenes.
void BuildPickAccel(const Mesh& mesh, SculptAccel& accel);
void RefitSculptAccel(const Mesh& mesh, SculptAccel& accel, const std::vector<int>& movedVerts);
bool RaycastSculptBvh(const Mesh& mesh, const SculptAccel& accel, const Vec3& origin, const Vec3& dir,
                      float* outT, int* outFace);
Vec3 LocalVertexNormal(const Mesh& mesh, const SculptAccel& accel, int vertex);

// Appends vertices near radius from center using the cached vertex grid.
void GatherNearbyVertices(const SculptAccel& accel, const Vec3& center, float radius, std::vector<int>& out);

// Same brushes as ApplySculptBrush but only visits vertices near the dab using
// the cached grid and computes normals only for the affected region.
bool ApplySculptBrushLocal(Mesh& mesh, const SculptAccel& accel, int brush, const Vec3& center,
                           const Vec3& normalIn, float radius, float strengthIn, bool subtract,
                           std::vector<int>* movedOut);

// Grab uses positions captured at stroke start and reports the touched vertices.
void ApplySculptGrabLocal(Mesh& mesh, const SculptAccel& accel, const std::vector<Vec3>& base,
                          const Vec3& anchor, const Vec3& mirrorAnchor, float radius, const Vec3& delta,
                          const Vec3& mirrorDelta, bool symmetry, std::vector<int>* movedOut);

// Rebuilds a closed surface around the mesh using a signed distance grid and
// surface nets. Returns an empty mesh when no surface can be extracted.
Mesh VoxelRemeshMesh(const Mesh& mesh, float voxelSize);

// Dynamic topology: splits triangles near center while their longest edge is
// larger than maxEdge. Returns the number of vertices added. Corner layers are
// dropped when topology changes because the original corner mapping no longer
// applies.
int DynamicSubdivideMesh(Mesh& mesh, const Vec3& center, float radius, float maxEdge, int passes = 2);

}  // namespace caligo
