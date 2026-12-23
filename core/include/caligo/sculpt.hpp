#pragma once

#include <vector>

#include "caligo/mesh.hpp"

namespace caligo {

enum class SculptBrush : int {
  Draw = 0,
  Inflate = 1,
  Smooth = 2,
  Grab = 3,
  Flatten = 4,
  Pinch = 5,
  Twist = 6,
  Clay = 7
};

// Area-weighted vertex normals, normalized. Isolated vertices get a zero vector.
std::vector<Vec3> ComputeVertexNormals(const Mesh& mesh);

// Applies one dab for every brush except Grab. For Grab the delta is applied
// with falloff weights around center. Returns true when at least one vertex moved.
bool ApplySculptBrush(Mesh& mesh, int brush, const Vec3& center, const Vec3& normal, float radius,
                      float strength, bool subtract, const Vec3& delta = Vec3{0.0f, 0.0f, 0.0f});

// Rebuilds a closed surface around the mesh using a signed distance grid and
// surface nets. Returns an empty mesh when no surface can be extracted.
Mesh VoxelRemeshMesh(const Mesh& mesh, float voxelSize);

}  // namespace caligo
