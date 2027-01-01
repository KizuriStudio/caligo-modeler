#include "caligo/scene.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <queue>
#include <unordered_map>
#include <vector>

namespace caligo {

namespace {
bool InvertAffine(const Mat4& m, Mat4* out) {
  const Vec3 c0{m.m[0], m.m[1], m.m[2]};
  const Vec3 c1{m.m[4], m.m[5], m.m[6]};
  const Vec3 c2{m.m[8], m.m[9], m.m[10]};
  const float det = Dot(c0, Cross(c1, c2));
  if (std::fabs(det) < 1.0e-14f) return false;
  const float invDet = 1.0f / det;
  const Vec3 r0 = Cross(c1, c2) * invDet;
  const Vec3 r1 = Cross(c2, c0) * invDet;
  const Vec3 r2 = Cross(c0, c1) * invDet;
  const Vec3 t{m.m[12], m.m[13], m.m[14]};
  Mat4 r;
  r.m[0] = r0.x; r.m[4] = r0.y; r.m[8] = r0.z; r.m[12] = -Dot(r0, t);
  r.m[1] = r1.x; r.m[5] = r1.y; r.m[9] = r1.z; r.m[13] = -Dot(r1, t);
  r.m[2] = r2.x; r.m[6] = r2.y; r.m[10] = r2.z; r.m[14] = -Dot(r2, t);
  r.m[3] = r.m[7] = r.m[11] = 0.0f; r.m[15] = 1.0f;
  if (out) *out = r;
  return true;
}

Quat EulerQuaternion(const Vec3& euler) {
  const Quat qx = QuatFromAxisAngle({1.0f, 0.0f, 0.0f}, euler.x * kPi / 180.0f);
  const Quat qy = QuatFromAxisAngle({0.0f, 1.0f, 0.0f}, euler.y * kPi / 180.0f);
  const Quat qz = QuatFromAxisAngle({0.0f, 0.0f, 1.0f}, euler.z * kPi / 180.0f);
  return QuatNormalize(QuatMultiply(qz, QuatMultiply(qy, qx)));
}

BoneKeyframe BonePoseAt(const Bone& bone, const Armature& armature, size_t boneIndex, int frame) {
  BoneKeyframe base;
  base.rotation = bone.rotation;
  base.position = bone.hasSkinMatrices ? bone.localPosition : bone.head;
  base.scale = bone.hasSkinMatrices ? bone.localScale : bone.scale;
  base.rotationQuat = bone.hasSkinMatrices ? bone.localRotation : EulerQuaternion(bone.rotation);
  base.hasQuaternion = true;
  if (boneIndex >= armature.animation.size() || armature.animation[boneIndex].empty()) return base;
  const auto& keys = armature.animation[boneIndex];
  if (frame <= keys.front().frame) return keys.front();
  if (frame >= keys.back().frame) return keys.back();
  for (size_t i = 1; i < keys.size(); ++i) {
    if (frame <= keys[i].frame) {
      const BoneKeyframe& a = keys[i - 1];
      const BoneKeyframe& b = keys[i];
      const float t = static_cast<float>(frame - a.frame) / static_cast<float>(b.frame - a.frame);
      BoneKeyframe result;
      result.frame = frame;
      result.rotation = Lerp(a.rotation, b.rotation, t);
      result.position = Lerp(a.position, b.position, t);
      result.scale = Lerp(a.scale, b.scale, t);
      const Quat fallback = bone.hasSkinMatrices ? bone.localRotation : EulerQuaternion(bone.rotation);
      result.rotationQuat = QuatSlerp(a.hasQuaternion ? a.rotationQuat : fallback,
                                      b.hasQuaternion ? b.rotationQuat : fallback, t);
      result.hasQuaternion = true;
      return result;
    }
  }
  return base;
}

struct TrackSample {
  const AnimationKey* before = nullptr;
  const AnimationKey* after = nullptr;
  float t = 0.0f;
};

TrackSample SampleAt(const AnimationTrack& track, int frame) {
  TrackSample sample;
  for (const AnimationKey& key : track.keys) {
    if (key.frame <= frame && (!sample.before || key.frame > sample.before->frame)) sample.before = &key;
    if (key.frame >= frame && (!sample.after || key.frame < sample.after->frame)) sample.after = &key;
  }
  if (!sample.before) sample.before = sample.after;
  if (!sample.after) sample.after = sample.before;
  if (sample.before && sample.after && sample.after->frame > sample.before->frame) {
    sample.t = static_cast<float>(frame - sample.before->frame) /
               static_cast<float>(sample.after->frame - sample.before->frame);
  }
  return sample;
}

Vec3 SampleVector(const AnimationTrack& track, const TrackSample& sample) {
  if (!sample.before) return {};
  if (track.interpolation == AnimationInterpolation::Step || !sample.after) return sample.before->vector;
  return Lerp(sample.before->vector, sample.after->vector, sample.t);
}

Quat SampleQuaternion(const AnimationTrack& track, const TrackSample& sample) {
  if (!sample.before) return QuatIdentity();
  if (track.interpolation == AnimationInterpolation::Step || !sample.after) return sample.before->quaternion;
  return QuatSlerp(sample.before->quaternion, sample.after->quaternion, sample.t);
}

bool HasActionTrs(const Armature& armature, const AnimationAction** outAction) {
  if (armature.activeAction < 0 || armature.activeAction >= static_cast<int>(armature.actions.size())) return false;
  const AnimationAction& action = armature.actions[static_cast<size_t>(armature.activeAction)];
  bool hasTrs = false;
  for (const AnimationTrack& track : action.tracks) {
    if (track.nodeIndex >= 0 && track.nodeIndex < static_cast<int>(armature.nodes.size()) &&
        !track.keys.empty() && track.path != AnimationPath::Weights) {
      hasTrs = true;
      break;
    }
  }
  if (outAction) *outAction = &action;
  return hasTrs;
}

std::vector<Mat4> ActionNodeWorldPose(const Armature& armature, const AnimationAction& action, int frame) {
  const size_t count = armature.nodes.size();
  std::vector<Vec3> translations(count);
  std::vector<Quat> rotations(count);
  std::vector<Vec3> scales(count);
  for (size_t i = 0; i < count; ++i) {
    translations[i] = armature.nodes[i].translation;
    rotations[i] = armature.nodes[i].rotation;
    scales[i] = armature.nodes[i].scale;
  }
  for (const AnimationTrack& track : action.tracks) {
    if (track.nodeIndex < 0 || track.nodeIndex >= static_cast<int>(count) || track.keys.empty()) continue;
    const size_t nodeIndex = static_cast<size_t>(track.nodeIndex);
    const TrackSample sample = SampleAt(track, frame);
    if (track.path == AnimationPath::Translation) translations[nodeIndex] = SampleVector(track, sample);
    else if (track.path == AnimationPath::Rotation) rotations[nodeIndex] = SampleQuaternion(track, sample);
    else if (track.path == AnimationPath::Scale) scales[nodeIndex] = SampleVector(track, sample);
  }

  std::vector<Mat4> world(count);
  std::vector<uint8_t> ready(count, 0);
  std::vector<uint8_t> visiting(count, 0);
  std::vector<size_t> chain;
  for (size_t start = 0; start < count; ++start) {
    if (ready[start]) continue;
    chain.clear();
    size_t current = start;
    while (current < count && !ready[current] && !visiting[current]) {
      visiting[current] = 1;
      chain.push_back(current);
      const int parent = armature.nodes[current].parent;
      if (parent < 0 || parent >= static_cast<int>(count)) break;
      current = static_cast<size_t>(parent);
    }
    while (!chain.empty()) {
      const size_t index = chain.back();
      chain.pop_back();
      const RigNode& node = armature.nodes[index];
      const Mat4 local = Mat4FromTRS(translations[index], rotations[index], scales[index]);
      if (node.parent >= 0 && node.parent < static_cast<int>(count) && ready[static_cast<size_t>(node.parent)]) {
        world[index] = Mat4Multiply(world[static_cast<size_t>(node.parent)], local);
      } else {
        world[index] = local;
      }
      ready[index] = 1;
      visiting[index] = 0;
    }
  }
  return world;
}

std::vector<Mat4> NativeBoneBindPose(const Armature& armature) {
  const size_t count = armature.bones.size();
  std::vector<Mat4> world(count);
  std::vector<uint8_t> ready(count, 0);
  std::vector<size_t> chain;
  for (size_t start = 0; start < count; ++start) {
    if (ready[start]) continue;
    chain.clear();
    size_t current = start;
    while (current < count && !ready[current]) {
      chain.push_back(current);
      const int parent = armature.bones[current].parent;
      if (parent < 0 || parent >= static_cast<int>(count)) break;
      current = static_cast<size_t>(parent);
      if (std::find(chain.begin(), chain.end(), current) != chain.end()) break;
    }
    while (!chain.empty()) {
      const size_t index = chain.back();
      chain.pop_back();
      const Bone& bone = armature.bones[index];
      const Vec3 direction = Normalize(bone.tail - bone.head);
      const float dot = Clamp(direction.y, -1.0f, 1.0f);
      Quat align;
      if (dot < -0.999999f) align = QuatFromAxisAngle({1.0f, 0.0f, 0.0f}, kPi);
      else {
        const Vec3 cross = Cross({0.0f, 1.0f, 0.0f}, direction);
        align = QuatNormalize({cross.x, cross.y, cross.z, 1.0f + dot});
      }
      const Mat4 desiredWorld = Mat4FromTRS(bone.head,
          QuatMultiply(align, EulerQuaternion(bone.rotation)), bone.scale);
      Mat4 local = desiredWorld;
      if (bone.parent >= 0 && bone.parent < static_cast<int>(count)) {
        Mat4 inverseParent;
        if (InvertAffine(world[static_cast<size_t>(bone.parent)], &inverseParent)) {
          local = Mat4Multiply(inverseParent, desiredWorld);
        }
      }
      world[index] = bone.parent >= 0 && bone.parent < static_cast<int>(count)
                         ? Mat4Multiply(world[static_cast<size_t>(bone.parent)], local)
                         : local;
      ready[index] = 1;
    }
  }
  return world;
}

Mesh ApplyMorphTargets(const Mesh& input, const Armature* armature, int objectIndex, int frame) {
  Mesh out = input;
  if (out.morphTargets.empty()) return out;
  std::vector<float> weights(out.morphTargets.size(), 0.0f);
  for (size_t i = 0; i < weights.size() && i < out.morphWeights.size(); ++i) weights[i] = out.morphWeights[i];
  const AnimationAction* action = nullptr;
  if (armature && armature->activeAction >= 0 && armature->activeAction < static_cast<int>(armature->actions.size())) {
    action = &armature->actions[static_cast<size_t>(armature->activeAction)];
  }
  if (action && objectIndex >= 0) {
    for (const AnimationTrack& track : action->tracks) {
      if (track.path != AnimationPath::Weights || track.nodeIndex < 0 ||
          track.nodeIndex >= static_cast<int>(armature->nodes.size()) || track.keys.empty() ||
          armature->nodes[static_cast<size_t>(track.nodeIndex)].objectIndex != objectIndex) {
        continue;
      }
      const TrackSample sample = SampleAt(track, frame);
      if (!sample.before) continue;
      for (size_t i = 0; i < weights.size(); ++i) {
        const bool hasBefore = i < sample.before->weights.size();
        const bool hasAfter = sample.after && i < sample.after->weights.size();
        if (!hasBefore) continue;
        float value = sample.before->weights[i];
        if (track.interpolation == AnimationInterpolation::Linear && hasAfter) {
          value += (sample.after->weights[i] - value) * sample.t;
        }
        if (std::isfinite(value)) weights[i] = value;
      }
    }
  }

  for (size_t targetIndex = 0; targetIndex < out.morphTargets.size(); ++targetIndex) {
    const float weight = weights[targetIndex];
    if (!std::isfinite(weight) || weight == 0.0f) continue;
    const MorphTarget& target = out.morphTargets[targetIndex];
    if (target.positionDeltas.size() == out.positions.size()) {
      for (size_t vertex = 0; vertex < out.positions.size(); ++vertex) {
        out.positions[vertex] += target.positionDeltas[vertex] * weight;
      }
    }
    if (out.cornerNormal.size() == out.CornerCount() && target.normalDeltas.size() == out.positions.size()) {
      size_t corner = 0;
      for (const Face& face : out.faces) {
        for (int vertex : face.v) {
          if (vertex >= 0 && vertex < static_cast<int>(target.normalDeltas.size())) {
            out.cornerNormal[corner] += target.normalDeltas[static_cast<size_t>(vertex)] * weight;
          }
          ++corner;
        }
      }
    }
  }
  for (Vec3& normal : out.cornerNormal) {
    const float length = Length(normal);
    if (length > 1.0e-8f) normal = normal / length;
  }
  return out;
}

Mat4 PoseMatrix(const Armature& armature, size_t index, int frame, std::vector<Mat4>& cache,
                std::vector<bool>& ready) {
  if (index >= armature.bones.size()) return Mat4Identity();
  if (ready[index]) return cache[index];
  const Bone& bone = armature.bones[index];
  const BoneKeyframe pose = BonePoseAt(bone, armature, index, frame);
  const Mat4 local = Mat4FromTRS(pose.position, pose.rotationQuat, pose.scale);
  if (bone.parent >= 0) {
    cache[index] = Mat4Multiply(PoseMatrix(armature, static_cast<size_t>(bone.parent), frame, cache, ready), local);
  } else if (bone.hasSkinMatrices) {
    // glTF joint nodes may be below non-joint nodes. Keep those fixed ancestors
    // while replacing only the animated joint's local transform.
    Mat4 external = Mat4Identity();
    Mat4 inverseLocal = Mat4Identity();
    if (InvertAffine(bone.localBindMatrix, &inverseLocal)) {
      external = Mat4Multiply(bone.bindMatrix, inverseLocal);
    }
    cache[index] = Mat4Multiply(external, local);
  } else {
    cache[index] = local;
  }
  ready[index] = true;
  return cache[index];
}
}

Mesh DeformMeshWithArmature(const Mesh& mesh, const Object& armature, const ArmatureBinding* binding, int frame,
                            const Mat4& meshWorld, const Mat4& armatureWorld) {
  Mesh out = mesh;
  if (!armature.isArmature || armature.armature.bones.empty() || mesh.vertexGroups.empty()) return out;
  const AnimationAction* action = nullptr;
  const bool useActionTrs = HasActionTrs(armature.armature, &action);
  const std::vector<Mat4> nodeWorld = useActionTrs
                                          ? ActionNodeWorldPose(armature.armature, *action, frame)
                                          : std::vector<Mat4>{};
  const bool hasMeshBinding = binding && binding->armatureIndex >= 0 &&
                              binding->skinJointOrder.size() == binding->inverseBind.size();
  const std::vector<Mat4> nativeBindPose = hasMeshBinding ? NativeBoneBindPose(armature.armature) : std::vector<Mat4>{};
  std::vector<int> inverseBindSlot(armature.armature.bones.size(), -1);
  if (hasMeshBinding) {
    for (size_t slot = 0; slot < binding->skinJointOrder.size(); ++slot) {
      const int boneIndex = binding->skinJointOrder[slot];
      if (boneIndex >= 0 && boneIndex < static_cast<int>(inverseBindSlot.size())) {
        inverseBindSlot[static_cast<size_t>(boneIndex)] = static_cast<int>(slot);
      }
    }
  }
  std::vector<Vec3> result(mesh.positions.size(), Vec3{0.0f, 0.0f, 0.0f});
  std::vector<float> totals(mesh.positions.size(), 0.0f);
  std::vector<Mat4> poseMatrices(armature.armature.bones.size());
  std::vector<bool> poseReady(armature.armature.bones.size(), false);
  Mat4 inverseMeshWorld = Mat4Identity();
  if (!InvertAffine(meshWorld, &inverseMeshWorld)) return out;
  for (size_t bi = 0; bi < armature.armature.bones.size() && bi < mesh.vertexGroups.size(); ++bi) {
    const Bone& bone = armature.armature.bones[bi];
    int nodeIndex = bone.nodeIndex;
    if (nodeIndex < 0 || nodeIndex >= static_cast<int>(nodeWorld.size())) {
      nodeIndex = -1;
      for (size_t ni = 0; ni < armature.armature.nodes.size(); ++ni) {
        if (armature.armature.nodes[ni].jointIndex == static_cast<int>(bi)) {
          nodeIndex = static_cast<int>(ni);
          break;
        }
      }
    }
    const bool hasActionNode = useActionTrs && nodeIndex >= 0 && nodeIndex < static_cast<int>(nodeWorld.size());
    Mat4 poseMatrix;
    if (hasMeshBinding && bi < nativeBindPose.size()) {
      poseMatrix = hasActionNode ? nodeWorld[static_cast<size_t>(nodeIndex)] : nativeBindPose[bi];
    } else {
      poseMatrix = hasActionNode ? nodeWorld[static_cast<size_t>(nodeIndex)]
                                 : PoseMatrix(armature.armature, bi, frame, poseMatrices, poseReady);
    }
    const int bindSlot = hasMeshBinding ? inverseBindSlot[bi] : -1;
    if (bindSlot >= 0 || bone.hasSkinMatrices) {
      const Mat4& inverseBind = bindSlot >= 0
                                    ? binding->inverseBind[static_cast<size_t>(bindSlot)]
                                    : bone.inverseBindMatrix;
      const Mat4 skin = Mat4Multiply(
          inverseMeshWorld, Mat4Multiply(armatureWorld, Mat4Multiply(poseMatrix, inverseBind)));
      const auto& weights = mesh.vertexGroups[bi].weights;
      for (size_t vi = 0; vi < mesh.positions.size() && vi < weights.size(); ++vi) {
        const float w = Clamp(weights[vi], 0.0f, 1.0f);
        if (w <= 0.0f) continue;
        const Vec4 p = Mat4MulVec4(skin, {mesh.positions[vi].x, mesh.positions[vi].y, mesh.positions[vi].z, 1.0f});
        result[vi] += Vec3{p.x, p.y, p.z} * w;
        totals[vi] += w;
      }
      continue;
    }
    const auto& weights = mesh.vertexGroups[bi].weights;
    for (size_t vi = 0; vi < mesh.positions.size() && vi < weights.size(); ++vi) {
      const float w = Clamp(weights[vi], 0.0f, 1.0f);
      if (w <= 0.0f) continue;
      const Vec4 transformed4 = Mat4MulVec4(poseMatrix, {mesh.positions[vi].x, mesh.positions[vi].y, mesh.positions[vi].z, 1.0f});
      const Vec3 transformed{transformed4.x, transformed4.y, transformed4.z};
      result[vi] += transformed * w;
      totals[vi] += w;
    }
  }
  for (size_t vi = 0; vi < out.positions.size(); ++vi) {
    if (totals[vi] > 1.0e-5f) out.positions[vi] = result[vi] / totals[vi];
  }
  return out;
}

Mesh MirrorMesh(const Mesh& input, int axisMask, bool clip) {
  Mesh current = input;
  for (int axis = 0; axis < 3; ++axis) {
    if (!(axisMask & (1 << axis))) continue;
    if (clip) {
      for (Vec3& p : current.positions) {
        if (axis == 0 && p.x < 0.0f) p.x = 0.0f;
        if (axis == 1 && p.y < 0.0f) p.y = 0.0f;
        if (axis == 2 && p.z < 0.0f) p.z = 0.0f;
      }
    }
    Mesh out = current;
    const int offset = static_cast<int>(current.positions.size());
    out.positions.reserve(current.positions.size() * 2);
    for (const Vec3& p : current.positions) {
      Vec3 q = p;
      q[axis] = -q[axis];
      out.positions.push_back(q);
    }
    out.faces.reserve(current.faces.size() * 2);
    for (const Face& f : current.faces) {
      Face nf;
      nf.v.reserve(f.v.size());
      for (int i = static_cast<int>(f.v.size()) - 1; i >= 0; --i) nf.v.push_back(offset + f.v[i]);
      out.faces.push_back(std::move(nf));
    }
    WeldVertices(out, 1.0e-4f);
    current = std::move(out);
  }
  return current;
}

Mesh ArrayMesh(const Mesh& mesh, int count, const Vec3& offset) {
  count = ClampInt(count, 2, 64);
  Mesh out;
  const int nv = mesh.VertexCount();
  const int nf = mesh.FaceCount();
  out.positions.reserve(static_cast<size_t>(nv) * count);
  out.faces.reserve(static_cast<size_t>(nf) * count);
  for (int k = 0; k < count; ++k) {
    const int base = static_cast<int>(out.positions.size());
    const Vec3 shift = offset * static_cast<float>(k);
    for (const Vec3& p : mesh.positions) out.positions.push_back(p + shift);
    for (const Face& f : mesh.faces) {
      Face nf2;
      nf2.v.reserve(f.v.size());
      for (int v : f.v) nf2.v.push_back(base + v);
      out.faces.push_back(std::move(nf2));
    }
  }
  return out;
}

static Mesh CatmullClarkOnce(const Mesh& mesh) {
  Topology t = BuildTopology(mesh);
  const int nv = mesh.VertexCount();
  const int ne = static_cast<int>(t.edges.size());
  const int nf = mesh.FaceCount();
  if (nv == 0 || nf == 0) return mesh;

  std::vector<Vec3> facePoints(nf);
  for (int f = 0; f < nf; ++f) facePoints[f] = FaceCentroid(mesh, f);

  std::vector<Vec3> edgePoints(ne);
  for (int e = 0; e < ne; ++e) {
    const int a = t.edges[e].a;
    const int b = t.edges[e].b;
    if (t.edgeFaces[e].size() == 2) {
      edgePoints[e] =
          (mesh.positions[a] + mesh.positions[b] + facePoints[t.edgeFaces[e][0]] + facePoints[t.edgeFaces[e][1]]) * 0.25f;
    } else {
      edgePoints[e] = (mesh.positions[a] + mesh.positions[b]) * 0.5f;
    }
  }

  std::vector<Vec3> vertPoints(nv);
  for (int v = 0; v < nv; ++v) {
    const Vec3& p = mesh.positions[v];
    const auto& incidentFaces = t.vertexFaces[v];
    const auto& incidentEdges = t.vertexEdges[v];
    if (incidentFaces.empty()) {
      vertPoints[v] = p;
      continue;
    }
    std::vector<int> boundaryEdges;
    for (int e : incidentEdges) {
      if (t.edgeFaces[e].size() == 1) boundaryEdges.push_back(e);
    }
    if (!boundaryEdges.empty()) {
      Vec3 sum = p;
      for (int e : boundaryEdges) {
        const int other = t.edges[e].a == v ? t.edges[e].b : t.edges[e].a;
        sum += (p + mesh.positions[other]) * 0.5f;
      }
      vertPoints[v] = sum / static_cast<float>(1 + static_cast<int>(boundaryEdges.size()));
    } else {
      Vec3 F{0.0f, 0.0f, 0.0f};
      for (int f : incidentFaces) F += facePoints[f];
      F = F / static_cast<float>(incidentFaces.size());
      Vec3 R{0.0f, 0.0f, 0.0f};
      for (int e : incidentEdges) {
        const int a = t.edges[e].a;
        const int b = t.edges[e].b;
        R += (mesh.positions[a] + mesh.positions[b]) * 0.5f;
      }
      R = R / static_cast<float>(incidentEdges.size());
      const float n = static_cast<float>(incidentFaces.size());
      vertPoints[v] = (F + R * 2.0f + p * (n - 3.0f)) / n;
    }
  }

  Mesh out;
  out.positions.reserve(nv + ne + nf);
  for (const Vec3& p : vertPoints) out.positions.push_back(p);
  const int edgeBase = static_cast<int>(out.positions.size());
  for (const Vec3& p : edgePoints) out.positions.push_back(p);
  const int faceBase = static_cast<int>(out.positions.size());
  for (const Vec3& p : facePoints) out.positions.push_back(p);

  for (int f = 0; f < nf; ++f) {
    const auto& verts = mesh.faces[f].v;
    const int n = static_cast<int>(verts.size());
    if (n < 3) continue;
    for (int i = 0; i < n; ++i) {
      const int v = verts[i];
      const int eNext = t.faceEdges[f][i];
      const int ePrev = t.faceEdges[f][(i + n - 1) % n];
      Face q;
      q.v = {v, edgeBase + eNext, faceBase + f, edgeBase + ePrev};
      out.faces.push_back(std::move(q));
    }
  }
  return out;
}

Mesh CatmullClark(const Mesh& mesh, int levels) {
  levels = ClampInt(levels, 1, 4);
  Mesh current = mesh;
  for (int i = 0; i < levels; ++i) current = CatmullClarkOnce(current);
  return current;
}

Mesh TriangulateMesh(const Mesh& mesh) {
  Mesh out = mesh;
  out.faces.clear();
  out.faces.reserve(mesh.FaceCount() * 2);
  for (int f = 0; f < mesh.FaceCount(); ++f) {
    const auto tris = TriangulateFace(mesh, f);
    for (const auto& tri : tris) {
      Face face;
      face.v = {tri[0], tri[1], tri[2]};
      out.faces.push_back(std::move(face));
    }
  }
  return out;
}

Mesh SolidifyMesh(const Mesh& mesh, float thickness) {
  if (mesh.Empty() || std::fabs(thickness) < 1.0e-5f) return mesh;
  const int nv = mesh.VertexCount();
  std::vector<Vec3> normals(nv, Vec3{0.0f, 0.0f, 0.0f});
  for (int f = 0; f < mesh.FaceCount(); ++f) {
    const Vec3 weighted = FaceNormal(mesh, f) * FaceArea(mesh, f);
    for (int v : mesh.faces[f].v) {
      if (v >= 0 && v < nv) normals[v] += weighted;
    }
  }
  for (int v = 0; v < nv; ++v) {
    const Vec3& n = normals[v];
    const float len = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
    normals[v] = len > 1.0e-8f ? n / len : Vec3{0.0f, 1.0f, 0.0f};
  }
  Mesh out;
  out.positions.reserve(nv * 2);
  out.faces.reserve(mesh.FaceCount() * 2 + 32);
  for (int v = 0; v < nv; ++v) out.positions.push_back(mesh.positions[v]);
  for (int v = 0; v < nv; ++v) out.positions.push_back(mesh.positions[v] - normals[v] * thickness);
  for (const Face& f : mesh.faces) out.faces.push_back(f);
  for (const Face& f : mesh.faces) {
    Face inner;
    inner.v.reserve(f.v.size());
    for (int i = static_cast<int>(f.v.size()) - 1; i >= 0; --i) inner.v.push_back(nv + f.v[i]);
    out.faces.push_back(std::move(inner));
  }
  const Topology topo = BuildTopology(mesh);
  for (int e = 0; e < static_cast<int>(topo.edges.size()); ++e) {
    if (topo.edgeFaces[e].size() != 1) continue;
    const int f = topo.edgeFaces[e][0];
    const auto& fv = mesh.faces[f].v;
    const int n = static_cast<int>(fv.size());
    int a = topo.edges[e].a;
    int b = topo.edges[e].b;
    for (int i = 0; i < n; ++i) {
      const int u = fv[i];
      const int v = fv[(i + 1) % n];
      if (EdgeKey(u, v) == EdgeKey(topo.edges[e].a, topo.edges[e].b)) {
        a = u;
        b = v;
        break;
      }
    }
    Face rim;
    rim.v = {b, a, nv + a, nv + b};
    out.faces.push_back(std::move(rim));
  }
  return out;
}


namespace {

// Procedural texture fields used by Displace and Shrinkwrap helpers. Declared
// here and defined later in this translation unit.
float ValueNoise3D(const Vec3& p);
float VoronoiNoise3D(const Vec3& p, float cellSize);

struct CsgPolygon {
  std::vector<Vec3> verts;
  Vec3 normal{0.0f, 0.0f, 1.0f};
  float w = 0.0f;
};

bool CsgPlaneFromVerts(const std::vector<Vec3>& verts, Vec3* normal, float* w) {
  Vec3 n{0.0f, 0.0f, 0.0f};
  const int count = static_cast<int>(verts.size());
  for (int i = 0; i < count; ++i) {
    const Vec3& a = verts[i];
    const Vec3& b = verts[(i + 1) % count];
    n.x += (a.y - b.y) * (a.z + b.z);
    n.y += (a.z - b.z) * (a.x + b.x);
    n.z += (a.x - b.x) * (a.y + b.y);
  }
  const float len = Length(n);
  if (len < 1.0e-9f) return false;
  *normal = n / len;
  Vec3 c{0.0f, 0.0f, 0.0f};
  for (const Vec3& p : verts) c += p;
  c = c / static_cast<float>(count);
  *w = Dot(*normal, c);
  return true;
}

void CsgSplitPolygon(const Vec3& pn, float pw, const CsgPolygon& poly, std::vector<CsgPolygon>& coplanarFront,
                     std::vector<CsgPolygon>& coplanarBack, std::vector<CsgPolygon>& front,
                     std::vector<CsgPolygon>& back) {
  constexpr int COPLANAR = 0, FRONT = 1, BACK = 2, SPANNING = 3;
  const int n = static_cast<int>(poly.verts.size());
  int polygonType = 0;
  std::vector<int> types(n);
  for (int i = 0; i < n; ++i) {
    const float t = Dot(pn, poly.verts[i]) - pw;
    const int type = t < -1.0e-5f ? BACK : (t > 1.0e-5f ? FRONT : COPLANAR);
    polygonType |= type;
    types[i] = type;
  }
  if (polygonType == COPLANAR) {
    (Dot(pn, poly.normal) > 0.0f ? coplanarFront : coplanarBack).push_back(poly);
  } else if (polygonType == FRONT) {
    front.push_back(poly);
  } else if (polygonType == BACK) {
    back.push_back(poly);
  } else {
    std::vector<Vec3> f;
    std::vector<Vec3> b;
    for (int i = 0; i < n; ++i) {
      const int j = (i + 1) % n;
      const int ti = types[i];
      const int tj = types[j];
      const Vec3& vi = poly.verts[i];
      const Vec3& vj = poly.verts[j];
      if (ti != BACK) f.push_back(vi);
      if (ti != FRONT) b.push_back(vi);
      if ((ti | tj) == SPANNING) {
        const float denom = Dot(pn, vj - vi);
        const float t = std::fabs(denom) > 1.0e-12f ? (pw - Dot(pn, vi)) / denom : 0.5f;
        const Vec3 v = Lerp(vi, vj, Clamp(t, 0.0f, 1.0f));
        f.push_back(v);
        b.push_back(v);
      }
    }
    if (f.size() >= 3) {
      CsgPolygon pf;
      pf.verts = std::move(f);
      pf.normal = poly.normal;
      pf.w = poly.w;
      front.push_back(std::move(pf));
    }
    if (b.size() >= 3) {
      CsgPolygon pb;
      pb.verts = std::move(b);
      pb.normal = poly.normal;
      pb.w = poly.w;
      back.push_back(std::move(pb));
    }
  }
}

struct CsgNode {
  bool hasPlane = false;
  Vec3 planeNormal{0.0f, 0.0f, 1.0f};
  float planeW = 0.0f;
  std::unique_ptr<CsgNode> front;
  std::unique_ptr<CsgNode> back;
  std::vector<CsgPolygon> polygons;

  void Build(const std::vector<CsgPolygon>& polys) {
    if (polys.empty()) return;
    if (!hasPlane) {
      hasPlane = true;
      planeNormal = polys[0].normal;
      planeW = polys[0].w;
    }
    std::vector<CsgPolygon> f;
    std::vector<CsgPolygon> b;
    for (const CsgPolygon& p : polys) CsgSplitPolygon(planeNormal, planeW, p, polygons, polygons, f, b);
    if (!f.empty()) {
      if (!front) front = std::make_unique<CsgNode>();
      front->Build(f);
    }
    if (!b.empty()) {
      if (!back) back = std::make_unique<CsgNode>();
      back->Build(b);
    }
  }

  void ClipPolygons(const std::vector<CsgPolygon>& polys, std::vector<CsgPolygon>& out) const {
    if (!hasPlane) {
      out.insert(out.end(), polys.begin(), polys.end());
      return;
    }
    std::vector<CsgPolygon> f;
    std::vector<CsgPolygon> b;
    for (const CsgPolygon& p : polys) CsgSplitPolygon(planeNormal, planeW, p, f, b, f, b);
    if (front) front->ClipPolygons(f, out);
    else out.insert(out.end(), f.begin(), f.end());
    if (back) back->ClipPolygons(b, out);
  }

  void ClipTo(const CsgNode& other) {
    std::vector<CsgPolygon> clipped;
    other.ClipPolygons(polygons, clipped);
    polygons = std::move(clipped);
    if (front) front->ClipTo(other);
    if (back) back->ClipTo(other);
  }

  void Invert() {
    for (CsgPolygon& p : polygons) {
      p.normal = p.normal * -1.0f;
      p.w = -p.w;
      std::reverse(p.verts.begin(), p.verts.end());
    }
    planeNormal = planeNormal * -1.0f;
    planeW = -planeW;
    if (front) front->Invert();
    if (back) back->Invert();
    std::swap(front, back);
  }

  void AllPolygons(std::vector<CsgPolygon>& out) const {
    out.insert(out.end(), polygons.begin(), polygons.end());
    if (front) front->AllPolygons(out);
    if (back) back->AllPolygons(out);
  }
};

std::vector<CsgPolygon> MeshToCsgPolygons(const Mesh& mesh) {
  std::vector<CsgPolygon> polys;
  for (int f = 0; f < mesh.FaceCount(); ++f) {
    const auto& verts = mesh.faces[f].v;
    if (verts.size() < 3) continue;
    for (int i = 1; i + 1 < static_cast<int>(verts.size()); ++i) {
      CsgPolygon poly;
      poly.verts = {mesh.positions[verts[0]], mesh.positions[verts[i]], mesh.positions[verts[i + 1]]};
      if (!CsgPlaneFromVerts(poly.verts, &poly.normal, &poly.w)) continue;
      polys.push_back(std::move(poly));
    }
  }
  return polys;
}

Mesh CsgPolygonsToMesh(const std::vector<CsgPolygon>& polys, float tolerance) {
  Mesh out;
  for (const CsgPolygon& poly : polys) {
    if (poly.verts.size() < 3) continue;
    Face face;
    const int base = static_cast<int>(out.positions.size());
    for (const Vec3& v : poly.verts) {
      face.v.push_back(base + static_cast<int>(face.v.size()));
      out.positions.push_back(v);
    }
    out.faces.push_back(std::move(face));
  }
  WeldVertices(out, tolerance > 1.0e-6f ? tolerance : 1.0e-5f);
  return out;
}

// Tolerant BSP path used for dense meshes, where the exact rational solver
// would allocate too many big integers to stay interactive on devices.
Mesh BooleanMeshFastTol(const Mesh& a, const Mesh& b, int operation, float tolerance) {
  if (a.faces.empty()) return operation == 0 ? b : a;
  if (b.faces.empty()) return operation == 2 ? Mesh{} : a;
  CsgNode nodeA;
  CsgNode nodeB;
  nodeA.Build(MeshToCsgPolygons(a));
  nodeB.Build(MeshToCsgPolygons(b));
  if (operation == 0) {
    nodeA.ClipTo(nodeB);
    nodeB.ClipTo(nodeA);
    nodeB.Invert();
    nodeB.ClipTo(nodeA);
    nodeB.Invert();
    std::vector<CsgPolygon> extra;
    nodeB.AllPolygons(extra);
    nodeA.Build(extra);
  } else if (operation == 1) {
    nodeA.Invert();
    nodeA.ClipTo(nodeB);
    nodeB.ClipTo(nodeA);
    nodeB.Invert();
    nodeB.ClipTo(nodeA);
    nodeB.Invert();
    std::vector<CsgPolygon> extra;
    nodeB.AllPolygons(extra);
    nodeA.Build(extra);
    nodeA.Invert();
  } else {
    nodeA.Invert();
    nodeB.ClipTo(nodeA);
    nodeB.Invert();
    nodeA.ClipTo(nodeB);
    nodeB.ClipTo(nodeA);
    std::vector<CsgPolygon> extra;
    nodeB.AllPolygons(extra);
    nodeA.Build(extra);
    nodeA.Invert();
  }
  std::vector<CsgPolygon> result;
  nodeA.AllPolygons(result);
  return CsgPolygonsToMesh(result, tolerance);
}

int BooleanTriangleCount(const Mesh& mesh) {
  int triangles = 0;
  for (const Face& face : mesh.faces) {
    const int sides = static_cast<int>(face.v.size());
    if (sides >= 3) triangles += sides - 2;
  }
  return triangles;
}

Mesh SimpleDeformMesh(const Mesh& input, int mode, int axis, float amount) {
  Mesh out = input;
  if (out.positions.empty()) return out;
  axis = ClampInt(axis, 0, 2);
  const Aabb box = MeshBounds(out);
  if (!box.valid) return out;
  const float extent = box.max[axis] - box.min[axis];
  if (extent < 1.0e-5f) return out;
  const int a1 = (axis + 1) % 3;
  const int a2 = (axis + 2) % 3;
  const float centerCoord = (box.min[axis] + box.max[axis]) * 0.5f;
  const float mid1 = (box.min[a1] + box.max[a1]) * 0.5f;
  const float mid2 = (box.min[a2] + box.max[a2]) * 0.5f;
  for (Vec3& p : out.positions) {
    const float t = (p[axis] - centerCoord) / extent;
    if (mode == 0) {
      const float angle = amount * (kPi / 180.0f) * t;
      const float c = std::cos(angle);
      const float s = std::sin(angle);
      const float u = p[a1] - mid1;
      const float v = p[a2] - mid2;
      p[a1] = mid1 + c * u - s * v;
      p[a2] = mid2 + s * u + c * v;
    } else {
      const float s = Clamp(1.0f + amount * t * 2.0f, 0.05f, 10.0f);
      p[a1] = mid1 + (p[a1] - mid1) * s;
      p[a2] = mid2 + (p[a2] - mid2) * s;
    }
  }
  return out;
}

Mesh CastMeshAxis(const Mesh& input, int type, float factor, int axis) {
  Mesh out = input;
  if (out.positions.empty()) return out;
  factor = Clamp(factor, 0.0f, 1.0f);
  if (factor <= 1.0e-5f) return out;
  const Aabb box = MeshBounds(out);
  if (!box.valid) return out;
  const Vec3 center = (box.min + box.max) * 0.5f;
  const Vec3 half = (box.max - box.min) * 0.5f;
  const float radius = std::max(half.x, std::max(half.y, half.z));
  if (radius < 1.0e-5f) return out;
  axis = ClampInt(axis, 0, 3);
  int u = 0;
  int v = 2;
  if (axis == 1) {
    u = 1;
    v = 2;
  } else if (axis == 2) {
    u = 0;
    v = 2;
  } else if (axis == 3) {
    u = 0;
    v = 1;
  }
  for (Vec3& p : out.positions) {
    const Vec3 rel = p - center;
    Vec3 target = rel;
    if (type == 0) {
      const float len = Length(rel);
      if (len > 1.0e-6f) target = rel * (radius / len);
    } else if (type == 1) {
      const float radial = std::sqrt(rel[u] * rel[u] + rel[v] * rel[v]);
      if (radial > 1.0e-6f) {
        target[u] = rel[u] * (radius / radial);
        target[v] = rel[v] * (radius / radial);
      }
    } else {
      const float m = std::max(std::fabs(rel.x), std::max(std::fabs(rel.y), std::fabs(rel.z)));
      if (m > 1.0e-6f) target = rel * (radius / m);
    }
    p += (target - rel) * factor;
  }
  return out;
}

Mesh DisplaceMeshFull(const Mesh& input, float strength, int direction, int coords, int texture) {
  Mesh out = input;
  if (out.positions.empty() || std::fabs(strength) < 1.0e-7f) return out;
  direction = ClampInt(direction, 0, 3);
  coords = ClampInt(coords, 0, 2);
  texture = ClampInt(texture, 0, 2);
  std::vector<Vec3> normals(out.positions.size(), Vec3{0.0f, 0.0f, 0.0f});
  for (int f = 0; f < out.FaceCount(); ++f) {
    const Vec3 fn = FaceNormal(out, f) * FaceArea(out, f);
    for (int v : out.faces[f].v) {
      if (v >= 0 && v < static_cast<int>(normals.size())) normals[v] += fn;
    }
  }
  for (size_t i = 0; i < out.positions.size(); ++i) {
    const float len = Length(normals[i]);
    if (len < 1.0e-12f) continue;
    normals[i] = normals[i] / len;
  }
  auto fieldAt = [&](const Vec3& sample, int vertexIndex) {
    if (texture == 1) return Clamp(VoronoiNoise3D(sample, 1.5f), 0.0f, 1.0f);
    if (texture == 2) {
      // Image mode samples the vertex color layer as luminance, so it works
      // without decoding image bytes; painted or imported colors displace.
      Vec4 color{0.85f, 0.85f, 0.85f, 1.0f};
      if (out.cornerColor.size() == out.CornerCount()) {
        size_t offset = 0;
        bool found = false;
        for (int f = 0; f < out.FaceCount() && !found; ++f) {
          for (size_t c = 0; c < out.faces[static_cast<size_t>(f)].v.size(); ++c) {
            if (out.faces[static_cast<size_t>(f)].v[c] == vertexIndex) {
              color = out.cornerColor[offset + c];
              found = true;
              break;
            }
          }
          offset += out.faces[static_cast<size_t>(f)].v.size();
        }
      }
      const float luma = 0.2126f * color.x + 0.7152f * color.y + 0.0722f * color.z;
      return Clamp(luma * 0.5f + 0.5f, 0.0f, 1.0f);
    }
    return Clamp(ValueNoise3D(sample * 2.0f) * 0.7f + 0.15f, 0.0f, 1.0f);
  };
  for (size_t i = 0; i < out.positions.size(); ++i) {
    Vec3 sample = out.positions[i];
    if (coords == 1 && out.cornerUV.size() == out.CornerCount()) {
      size_t offset = 0;
      bool found = false;
      for (int f = 0; f < out.FaceCount() && !found; ++f) {
        for (size_t c = 0; c < out.faces[static_cast<size_t>(f)].v.size(); ++c) {
          if (out.faces[static_cast<size_t>(f)].v[c] == static_cast<int>(i)) {
            sample = {out.cornerUV[offset + c].x, out.cornerUV[offset + c].y, 0.0f};
            found = true;
            break;
          }
        }
        offset += out.faces[static_cast<size_t>(f)].v.size();
      }
    }
    const float value = fieldAt(sample, static_cast<int>(i));
    const float delta = (value - 0.5f) * 2.0f * strength;
    if (direction == 0) {
      out.positions[i] += normals[i] * delta;
    } else {
      out.positions[i][direction - 1] += delta;
    }
  }
  return out;
}

}  // namespace

Mesh BooleanMeshTol(const Mesh& a, const Mesh& b, int operation, float tolerance) {
  constexpr int kExactTriangleBudget = 320;
  if (BooleanTriangleCount(a) + BooleanTriangleCount(b) <= kExactTriangleBudget) {
    return BooleanMeshExact(a, b, operation, tolerance);
  }
  return BooleanMeshFastTol(a, b, operation, tolerance);
}

Mesh BooleanMesh(const Mesh& a, const Mesh& b, int operation) {
  return BooleanMeshTol(a, b, operation, 1.0e-5f);
}

namespace {

std::vector<Vec3> VertexAreaNormals(const Mesh& mesh) {
  std::vector<Vec3> normals(mesh.VertexCount(), Vec3{0.0f, 0.0f, 0.0f});
  for (int f = 0; f < mesh.FaceCount(); ++f) {
    const Vec3 weighted = FaceNormal(mesh, f) * FaceArea(mesh, f);
    for (int v : mesh.faces[f].v) {
      if (v >= 0 && v < mesh.VertexCount()) normals[v] += weighted;
    }
  }
  for (Vec3& n : normals) {
    const float len = Length(n);
    n = len > 1.0e-8f ? n / len : Vec3{0.0f, 1.0f, 0.0f};
  }
  return normals;
}

Vec3 ClosestPointOnTriangle(const Vec3& p, const Vec3& a, const Vec3& b, const Vec3& c) {
  const Vec3 ab = b - a;
  const Vec3 ac = c - a;
  const Vec3 ap = p - a;
  const float d1 = Dot(ab, ap);
  const float d2 = Dot(ac, ap);
  if (d1 <= 0.0f && d2 <= 0.0f) return a;
  const Vec3 bp = p - b;
  const float d3 = Dot(ab, bp);
  const float d4 = Dot(ac, bp);
  if (d3 >= 0.0f && d4 <= d3) return b;
  const float vc = d1 * d4 - d3 * d2;
  if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f) {
    const float v = d1 / (d1 - d3);
    return a + ab * v;
  }
  const Vec3 cp = p - c;
  const float d5 = Dot(ab, cp);
  const float d6 = Dot(ac, cp);
  if (d6 >= 0.0f && d5 <= d6) return c;
  const float vb = d5 * d2 - d1 * d6;
  if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f) {
    const float w = d2 / (d2 - d6);
    return a + ac * w;
  }
  const float va = d3 * d6 - d5 * d4;
  float w = va / (va + vb + vc);
  const float v = vb / (va + vb + vc);
  return a + ab * v + ac * w;
}

float HashFloat3(float x, float y, float z) {
  float n = std::sin(x * 127.1f + y * 311.7f + z * 74.7f) * 43758.5453f;
  n -= std::floor(n);
  return n;
}

float ValueNoise3D(const Vec3& p) {
  const int xi = static_cast<int>(std::floor(p.x));
  const int yi = static_cast<int>(std::floor(p.y));
  const int zi = static_cast<int>(std::floor(p.z));
  const float fx = p.x - static_cast<float>(xi);
  const float fy = p.y - static_cast<float>(yi);
  const float fz = p.z - static_cast<float>(zi);
  const float sx = fx * fx * (3.0f - 2.0f * fx);
  const float sy = fy * fy * (3.0f - 2.0f * fy);
  const float sz = fz * fz * (3.0f - 2.0f * fz);
  const float c000 = HashFloat3(static_cast<float>(xi), static_cast<float>(yi), static_cast<float>(zi));
  const float c100 = HashFloat3(static_cast<float>(xi + 1), static_cast<float>(yi), static_cast<float>(zi));
  const float c010 = HashFloat3(static_cast<float>(xi), static_cast<float>(yi + 1), static_cast<float>(zi));
  const float c110 = HashFloat3(static_cast<float>(xi + 1), static_cast<float>(yi + 1), static_cast<float>(zi));
  const float c001 = HashFloat3(static_cast<float>(xi), static_cast<float>(yi), static_cast<float>(zi + 1));
  const float c101 = HashFloat3(static_cast<float>(xi + 1), static_cast<float>(yi), static_cast<float>(zi + 1));
  const float c011 = HashFloat3(static_cast<float>(xi), static_cast<float>(yi + 1), static_cast<float>(zi + 1));
  const float c111 = HashFloat3(static_cast<float>(xi + 1), static_cast<float>(yi + 1), static_cast<float>(zi + 1));
  const auto mixf = [](float a, float b, float t) { return a + (b - a) * t; };
  const float x00 = mixf(c000, c100, sx);
  const float x10 = mixf(c010, c110, sx);
  const float x01 = mixf(c001, c101, sx);
  const float x11 = mixf(c011, c111, sx);
  return mixf(mixf(x00, x10, sy), mixf(x01, x11, sy), sz);
}

float VoronoiNoise3D(const Vec3& p, float cellSize) {
  const float inv = 1.0f / cellSize;
  const Vec3 q = {p.x * inv, p.y * inv, p.z * inv};
  int best[3] = {0, 0, 0};
  float bestDist = 1.0e9f;
  const int xi = static_cast<int>(std::floor(q.x));
  const int yi = static_cast<int>(std::floor(q.y));
  const int zi = static_cast<int>(std::floor(q.z));
  for (int dz = -1; dz <= 1; ++dz) {
    for (int dy = -1; dy <= 1; ++dy) {
      for (int dx = -1; dx <= 1; ++dx) {
        const float hx = HashFloat3(static_cast<float>(xi + dx), static_cast<float>(yi + dy), static_cast<float>(zi + dz));
        const float hy = HashFloat3(static_cast<float>(xi + dx) * 1.7f, static_cast<float>(yi + dy) * 3.1f,
                                    static_cast<float>(zi + dz) * 2.3f);
        const float hz = HashFloat3(static_cast<float>(xi + dx) * 4.3f, static_cast<float>(yi + dy) * 1.9f,
                                    static_cast<float>(zi + dz) * 3.7f);
        const float cx = static_cast<float>(xi + dx) + hx;
        const float cy = static_cast<float>(yi + dy) + hy;
        const float cz = static_cast<float>(zi + dz) + hz;
        const float dxv = cx - q.x;
        const float dyv = cy - q.y;
        const float dzv = cz - q.z;
        const float dist = dxv * dxv + dyv * dyv + dzv * dzv;
        if (dist < bestDist) {
          bestDist = dist;
          best[0] = xi + dx;
          best[1] = yi + dy;
          best[2] = zi + dz;
        }
      }
    }
  }
  const float seed = HashFloat3(static_cast<float>(best[0]), static_cast<float>(best[1]), static_cast<float>(best[2]));
  return 0.75f * (seed - 0.5f) * 2.0f + 0.25f * (bestDist - 0.5f) * 2.0f;
}

// Clusters vertices that fall within tolerance. mode 0 keeps the first vertex
// of each cluster, mode 1 collapses to the cluster centroid.
struct UnionFind {
  std::vector<int> parent;
  explicit UnionFind(int n) : parent(static_cast<size_t>(n), -1) {}
  int Find(int i) {
    int root = i;
    while (parent[static_cast<size_t>(root)] >= 0) root = parent[static_cast<size_t>(root)];
    while (i != root) {
      const int next = parent[static_cast<size_t>(i)];
      parent[static_cast<size_t>(i)] = root;
      i = next;
    }
    return root;
  }
  void Unite(int i, int j) {
    const int ri = Find(i);
    const int rj = Find(j);
    if (ri != rj) parent[static_cast<size_t>(ri)] = rj;
  }
};

using CellKey = std::array<int, 3>;
struct CellHash {
  size_t operator()(const CellKey& key) const {
    return static_cast<size_t>(static_cast<uint32_t>(key[0]) * 73856093u ^
                               static_cast<uint32_t>(key[1]) * 19349663u ^ static_cast<uint32_t>(key[2]) * 83492791u);
  }
};

}  // namespace

void WeldVerticesMode(Mesh& mesh, float tolerance, int mode) {
  const int n = mesh.VertexCount();
  if (n == 0 || tolerance <= 1.0e-6f) return;
  UnionFind uf(n);
  std::unordered_map<CellKey, std::vector<int>, CellHash> cells;
  auto CellOf = [tolerance](const Vec3& p) -> CellKey {
    return {{static_cast<int>(std::floor(p.x / tolerance)), static_cast<int>(std::floor(p.y / tolerance)),
             static_cast<int>(std::floor(p.z / tolerance))}};
  };
  for (int i = 0; i < n; ++i) cells[CellOf(mesh.positions[static_cast<size_t>(i)])].push_back(i);
  for (int i = 0; i < n; ++i) {
    const CellKey center = CellOf(mesh.positions[static_cast<size_t>(i)]);
    for (int dz = -1; dz <= 1; ++dz) {
      for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
          const CellKey cell = {{center[0] + dx, center[1] + dy, center[2] + dz}};
          const auto it = cells.find(cell);
          if (it == cells.end()) continue;
          for (int j : it->second) {
            if (j <= i) continue;
            const Vec3 d = mesh.positions[static_cast<size_t>(i)] - mesh.positions[static_cast<size_t>(j)];
            if (d.x * d.x + d.y * d.y + d.z * d.z <= tolerance * tolerance) uf.Unite(i, j);
          }
        }
      }
    }
  }
  // Canonical root of each cluster is its smallest vertex index, so "keep first"
  // is deterministic and never rewires the union-find into a cycle.
  std::vector<int> root(static_cast<size_t>(n), -1);
  for (int i = 0; i < n; ++i) root[static_cast<size_t>(i)] = uf.Find(i);
  std::vector<int> canonical(static_cast<size_t>(n), -1);
  for (int i = 0; i < n; ++i) {
    const int r = root[static_cast<size_t>(i)];
    if (canonical[static_cast<size_t>(r)] < 0) canonical[static_cast<size_t>(r)] = i;
  }
  for (int i = 0; i < n; ++i) root[static_cast<size_t>(i)] = canonical[static_cast<size_t>(root[static_cast<size_t>(i)])];
  std::vector<Vec3> sum(static_cast<size_t>(n), Vec3{0.0f, 0.0f, 0.0f});
  std::vector<int> count(static_cast<size_t>(n), 0);
  for (int i = 0; i < n; ++i) {
    const int r = root[static_cast<size_t>(i)];
    sum[static_cast<size_t>(r)] += mesh.positions[static_cast<size_t>(i)];
    count[static_cast<size_t>(r)]++;
  }
  std::vector<int> remap(static_cast<size_t>(n), -1);
  std::vector<Vec3> outPositions;
  outPositions.reserve(static_cast<size_t>(n));
  for (int i = 0; i < n; ++i) {
    const int r = root[static_cast<size_t>(i)];
    if (remap[static_cast<size_t>(r)] >= 0) continue;
    remap[static_cast<size_t>(r)] = static_cast<int>(outPositions.size());
    if (mode == 1 && count[static_cast<size_t>(r)] > 1) {
      outPositions.push_back(sum[static_cast<size_t>(r)] / static_cast<float>(count[static_cast<size_t>(r)]));
    } else {
      outPositions.push_back(mesh.positions[static_cast<size_t>(r)]);
    }
  }
  Mesh out;
  out.positions = std::move(outPositions);
  for (const Face& face : mesh.faces) {
    Face rebuilt;
    for (int v : face.v) {
      if (v < 0 || v >= n) continue;
      const int mapped = remap[static_cast<size_t>(root[static_cast<size_t>(v)])];
      if (mapped < 0) continue;
      if (!rebuilt.v.empty() && rebuilt.v.back() == mapped) continue;
      rebuilt.v.push_back(mapped);
    }
    if (rebuilt.v.size() >= 3) out.faces.push_back(std::move(rebuilt));
  }
  out.positions.shrink_to_fit();
  mesh = std::move(out);
}

Mesh SmoothMeshAxis(const Mesh& input, int iterations, float factor, int axis) {
  Mesh out = input;
  if (out.positions.empty()) return out;
  iterations = ClampInt(iterations, 0, 20);
  factor = Clamp(factor, 0.01f, 1.0f);
  axis = ClampInt(axis, 0, 3);
  if (iterations == 0) return out;
  const Topology topo = BuildTopology(out);
  const int n = out.VertexCount();
  std::vector<Vec3> sum(static_cast<size_t>(n), Vec3{0.0f, 0.0f, 0.0f});
  std::vector<int> count(static_cast<size_t>(n), 0);
  for (int it = 0; it < iterations; ++it) {
    std::fill(sum.begin(), sum.end(), Vec3{0.0f, 0.0f, 0.0f});
    std::fill(count.begin(), count.end(), 0);
    for (const Edge& e : topo.edges) {
      if (e.a < 0 || e.b < 0 || e.a >= n || e.b >= n) continue;
      sum[static_cast<size_t>(e.a)] += out.positions[static_cast<size_t>(e.b)];
      sum[static_cast<size_t>(e.b)] += out.positions[static_cast<size_t>(e.a)];
      count[static_cast<size_t>(e.a)]++;
      count[static_cast<size_t>(e.b)]++;
    }
    std::vector<Vec3> next = out.positions;
    for (int i = 0; i < n; ++i) {
      if (count[static_cast<size_t>(i)] <= 0) continue;
      const Vec3 avg = sum[static_cast<size_t>(i)] / static_cast<float>(count[static_cast<size_t>(i)]);
      const Vec3 delta = (avg - out.positions[static_cast<size_t>(i)]) * factor;
      if (axis == 0) {
        next[static_cast<size_t>(i)] += delta;
      } else {
        next[static_cast<size_t>(i)][axis - 1] += delta[axis - 1];
      }
    }
    out.positions.swap(next);
  }
  return out;
}

Mesh RemeshModifierMesh(const Mesh& input, int mode, float voxelSize, int smoothIterations) {
  if (input.Empty()) return input;
  mode = ClampInt(mode, 0, 2);
  voxelSize = Clamp(voxelSize, 0.005f, 2.0f);
  smoothIterations = ClampInt(smoothIterations, 0, 10);
  Mesh out = mode == 1 ? BlockRemeshMesh(input, voxelSize) : VoxelRemeshMesh(input, voxelSize);
  if (out.Empty()) return input;
  if (mode == 2 && smoothIterations > 0) out = SmoothMeshAxis(out, smoothIterations, 0.5f, 0);
  return out;
}

Mesh BendOrStretchMesh(const Mesh& input, int mode, int axis, float amount) {
  Mesh out = input;
  if (out.positions.empty()) return out;
  axis = ClampInt(axis, 0, 2);
  const Aabb box = MeshBounds(out);
  if (!box.valid) return out;
  const float extent = box.max[axis] - box.min[axis];
  if (extent < 1.0e-5f) return out;
  const int a1 = (axis + 1) % 3;
  const int a2 = (axis + 2) % 3;
  const float centerAxis = (box.min[axis] + box.max[axis]) * 0.5f;
  const float mid1 = (box.min[a1] + box.max[a1]) * 0.5f;
  const float mid2 = (box.min[a2] + box.max[a2]) * 0.5f;
  for (Vec3& p : out.positions) {
    const float t = (p[axis] - centerAxis) / extent;
    if (mode == 2) {
      const float angle = amount * (kPi / 180.0f) * t;
      const float c = std::cos(angle);
      const float s = std::sin(angle);
      const float u = p[axis] - centerAxis;
      const float v = p[a1] - mid1;
      p[axis] = centerAxis + c * u - s * v;
      p[a1] = mid1 + s * u + c * v;
    } else if (mode == 3) {
      const float s = 1.0f + Clamp(amount * t * 2.0f, -0.95f, 10.0f);
      p[axis] = centerAxis + (p[axis] - centerAxis) * s;
      p[a1] = mid1 + (p[a1] - mid1) * (1.0f / s);
      p[a2] = mid2 + (p[a2] - mid2) * (1.0f / s);
    }
  }
  return out;
}

Mesh ScrewMesh(const Mesh& input, int axis, int steps, float angleDeg, float screwOffset, bool mergeEnds) {
  Mesh out = input;
  if (out.positions.empty()) return out;
  axis = ClampInt(axis, 0, 2);
  steps = ClampInt(steps, 3, 128);
  const int nv = out.VertexCount();
  const Topology topo = BuildTopology(out);
  const Vec3 e = axis == 0 ? Vec3{1.0f, 0.0f, 0.0f} : (axis == 1 ? Vec3{0.0f, 1.0f, 0.0f} : Vec3{0.0f, 0.0f, 1.0f});
  auto rotate = [&](const Vec3& p, float deg) {
    const float rad = deg * (kPi / 180.0f);
    const float c = std::cos(rad);
    const float s = std::sin(rad);
    const Vec3 cross = {e.y * p.z - e.z * p.y, e.z * p.x - e.x * p.z, e.x * p.y - e.y * p.x};
    const float dot = e.x * p.x + e.y * p.y + e.z * p.z;
    return p * c + cross * s + e * (dot * (1.0f - c));
  };
  Mesh result;
  std::vector<int> ringBase(static_cast<size_t>(steps + 1), 0);
  for (int k = 0; k <= steps; ++k) {
    const float deg = angleDeg * static_cast<float>(k) / static_cast<float>(steps);
    ringBase[static_cast<size_t>(k)] = static_cast<int>(result.positions.size());
    const float lift = screwOffset * (deg / 360.0f);
    for (const Vec3& p : out.positions) {
      Vec3 q = rotate(p, deg);
      q[axis] += lift;
      result.positions.push_back(q);
    }
  }
  result.faces.reserve(static_cast<size_t>(nv) * static_cast<size_t>(steps));
  for (int k = 0; k < steps; ++k) {
    const int base0 = ringBase[static_cast<size_t>(k)];
    const int base1 = ringBase[static_cast<size_t>(k + 1)];
    for (const Edge& edge : topo.edges) {
      const int a = edge.a;
      const int b = edge.b;
      Face quad;
      quad.v = {base0 + a, base0 + b, base1 + b, base1 + a};
      result.faces.push_back(std::move(quad));
    }
  }
  if (mergeEnds && std::fabs(angleDeg - 360.0f) < 1.0e-3f && std::fabs(screwOffset) < 1.0e-3f) {
    WeldVerticesMode(result, 1.0e-4f, 0);
  }
  return result;
}

Mesh WireframeMesh(const Mesh& input, float thickness, bool relative) {
  Mesh out = input;
  if (out.positions.empty()) return out;
  float t = std::fabs(thickness);
  if (relative) {
    const Aabb box = MeshBounds(out);
    if (box.valid) t *= std::max(box.max.x - box.min.x, std::max(box.max.y - box.min.y, box.max.z - box.min.z));
  }
  const float half = t * 0.5f;
  if (half < 1.0e-6f) return out;
  const Topology topo = BuildTopology(out);
  const std::vector<Vec3> normals = VertexAreaNormals(out);
  Mesh result;
  result.faces.reserve(topo.edges.size());
  for (const Edge& edge : topo.edges) {
    const Vec3 a = out.positions[static_cast<size_t>(edge.a)];
    const Vec3 b = out.positions[static_cast<size_t>(edge.b)];
    const Vec3 dir = b - a;
    const float len = Length(dir);
    if (len < 1.0e-6f) continue;
    const Vec3 n = normals[static_cast<size_t>(edge.a)];
    Vec3 side = Cross(dir / len, n);
    const float sideLen = Length(side);
    if (sideLen < 1.0e-6f) side = Vec3{0.0f, 0.0f, 1.0f};
    else side = side / sideLen;
    const int base = static_cast<int>(result.positions.size());
    result.positions.push_back(a - side * half);
    result.positions.push_back(b - side * half);
    result.positions.push_back(b + side * half);
    result.positions.push_back(a + side * half);
    Face quad;
    quad.v = {base, base + 1, base + 2, base + 3};
    result.faces.push_back(std::move(quad));
  }
  return result;
}

Mesh DecimateMesh(const Mesh& input, int mode, float ratio, float angleDeg, float maxTriangles) {
  Mesh out = input;
  if (out.Empty()) return out;
  ratio = Clamp(ratio, 0.05f, 1.0f);
  mode = ClampInt(mode, 0, 1);
  int nv = out.VertexCount();
  int target = ClampInt(static_cast<int>(std::lround(static_cast<float>(nv) * ratio)), 3, nv - 1);
  if (ratio < 1.0f - 1.0e-4f && target < nv) {
    // Combined quadric error metric: one pass over planes, then edge collapses.
    auto quadric = [](std::array<float, 10>& q, const Vec3& n, float d, float weight) {
      q[0] += n.x * n.x * weight;
      q[1] += n.x * n.y * weight;
      q[2] += n.x * n.z * weight;
      q[3] += n.x * d * weight;
      q[4] += n.y * n.y * weight;
      q[5] += n.y * n.z * weight;
      q[6] += n.y * d * weight;
      q[7] += n.z * n.z * weight;
      q[8] += n.z * d * weight;
      q[9] += d * d * weight;
    };
    auto errorAt = [](const std::array<float, 10>& q, const Vec3& p) {
      const float x = p.x;
      const float y = p.y;
      const float z = p.z;
      return q[0] * x * x + 2.0f * q[1] * x * y + 2.0f * q[2] * x * z + 2.0f * q[3] * x + q[4] * y * y +
             2.0f * q[5] * y * z + 2.0f * q[6] * y + q[7] * z * z + 2.0f * q[8] * z + q[9];
    };
    auto combine = [&](const std::array<float, 10>& qa, const std::array<float, 10>& qb) {
      std::array<float, 10> q{};
      for (int i = 0; i < 10; ++i) q[static_cast<size_t>(i)] = qa[static_cast<size_t>(i)] + qb[static_cast<size_t>(i)];
      return q;
    };
    auto optimalPoint = [](const std::array<float, 10>& q, const Vec3& fallback) {
      const float det = q[0] * (q[4] * q[7] - q[5] * q[5]) - q[1] * (q[1] * q[7] - q[5] * q[2]) +
                        q[2] * (q[1] * q[5] - q[4] * q[2]);
      if (std::fabs(det) < 1.0e-12f) return fallback;
      const float inv = 1.0f / det;
      const float a11 = (q[4] * q[7] - q[5] * q[5]) * inv;
      const float a12 = (q[2] * q[5] - q[1] * q[7]) * inv;
      const float a13 = (q[1] * q[5] - q[2] * q[4]) * inv;
      const float a22 = (q[0] * q[7] - q[2] * q[2]) * inv;
      const float a23 = (q[1] * q[2] - q[0] * q[5]) * inv;
      const float a33 = (q[0] * q[4] - q[1] * q[1]) * inv;
      const Vec3 p{-(a11 * q[3] + a12 * q[6] + a13 * q[8]), -(a12 * q[3] + a22 * q[6] + a23 * q[8]),
                   -(a13 * q[3] + a23 * q[6] + a33 * q[8])};
      if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return fallback;
      return p;
    };
    struct QEdge {
      float err = 0.0f;
      int a = 0;
      int b = 0;
      uint64_t key = 0;
      bool operator>(const QEdge& other) const { return err > other.err; }
    };
    const int facesPerAttempt = 6;
    for (int attempt = 0; attempt < facesPerAttempt && nv > target; ++attempt) {
      Topology topo = BuildTopology(out);
      const int ne = static_cast<int>(topo.edges.size());
      const int nf = out.FaceCount();
      std::vector<std::array<float, 10>> q(static_cast<size_t>(nv), std::array<float, 10>{});
      for (int f = 0; f < nf; ++f) {
        const Vec3 n = FaceNormal(out, f);
        const Vec3 p0 = out.positions[static_cast<size_t>(out.faces[static_cast<size_t>(f)].v[0])];
        const float d = -Dot(n, p0);
        const float area = FaceArea(out, f);
        for (int v : out.faces[static_cast<size_t>(f)].v) {
          if (v >= 0 && v < nv) quadric(q[static_cast<size_t>(v)], n, d, area);
        }
      }
      std::priority_queue<QEdge, std::vector<QEdge>, std::greater<QEdge>> heap;
      std::vector<uint8_t> edgeAlive(static_cast<size_t>(ne), 1);
      std::vector<uint8_t> vertAlive(static_cast<size_t>(nv), 1);
      std::vector<uint64_t> edgeKey(static_cast<size_t>(ne), 0);
      for (int e = 0; e < ne; ++e) {
        const int a = topo.edges[static_cast<size_t>(e)].a;
        const int b = topo.edges[static_cast<size_t>(e)].b;
        edgeKey[static_cast<size_t>(e)] = EdgeKey(a, b);
        const std::array<float, 10> qc = combine(q[static_cast<size_t>(a)], q[static_cast<size_t>(b)]);
        const Vec3 mid = (out.positions[static_cast<size_t>(a)] + out.positions[static_cast<size_t>(b)]) * 0.5f;
        heap.push({errorAt(qc, optimalPoint(qc, mid)), a, b, edgeKey[static_cast<size_t>(e)]});
      }
      std::vector<int> rep(static_cast<size_t>(nv));
      for (int i = 0; i < nv; ++i) rep[static_cast<size_t>(i)] = i;
      int aliveCount = nv;
      int skipped = 0;
      const int targetNow = attempt == 0 ? target : static_cast<int>(std::max(3, nv / 2));
      while (aliveCount > targetNow && !heap.empty() && skipped < ne * 4 + nv) {
        const QEdge entry = heap.top();
        heap.pop();
        const int a = entry.a;
        const int b = entry.b;
        if (a < 0 || a >= nv || b < 0 || b >= nv) continue;
        if (!vertAlive[static_cast<size_t>(a)] || !vertAlive[static_cast<size_t>(b)]) continue;
        const uint64_t key = entry.key;
        const auto keyIt = topo.edgeMap.find(key);
        if (keyIt == topo.edgeMap.end()) continue;
        const int edgeIndex = keyIt->second;
        if (edgeKey[static_cast<size_t>(edgeIndex)] != key) continue;
        if (!edgeAlive[static_cast<size_t>(edgeIndex)]) continue;
        if (mode == 1) {
          float dihedral = 0.0f;
          const auto& facesOfEdge = topo.edgeFaces[static_cast<size_t>(edgeIndex)];
          if (facesOfEdge.size() >= 2) {
            const Vec3 n1 = FaceNormal(out, facesOfEdge[0]);
            const Vec3 n2 = FaceNormal(out, facesOfEdge[1]);
            const float dot = Clamp(Dot(n1, n2), -1.0f, 1.0f);
            dihedral = std::acos(dot) * (180.0f / kPi);
          }
          if (dihedral > angleDeg) {
            ++skipped;
            continue;
          }
        }
        // In a closed triangulation the endpoints of an edge normally share
        // the two opposite vertices of its incident triangles. More than two
        // shared neighbors means the collapse could create non-manifold or
        // duplicate faces, so skip that edge.
        int common = 0;
        for (int ea : topo.vertexEdges[static_cast<size_t>(a)]) {
          if (!edgeAlive[static_cast<size_t>(ea)]) continue;
          const int na = topo.edges[static_cast<size_t>(ea)].a == a ? topo.edges[static_cast<size_t>(ea)].b
                                                                    : topo.edges[static_cast<size_t>(ea)].a;
          if (!vertAlive[static_cast<size_t>(na)]) continue;
          for (int eb : topo.vertexEdges[static_cast<size_t>(b)]) {
            if (!edgeAlive[static_cast<size_t>(eb)]) continue;
            const int nb = topo.edges[static_cast<size_t>(eb)].a == b ? topo.edges[static_cast<size_t>(eb)].b
                                                                      : topo.edges[static_cast<size_t>(eb)].a;
            if (na == nb && vertAlive[static_cast<size_t>(nb)]) ++common;
          }
        }
        if (common > 2) {
          ++skipped;
          continue;
        }
        const std::array<float, 10> qc = combine(q[static_cast<size_t>(a)], q[static_cast<size_t>(b)]);
        const Vec3 mid = (out.positions[static_cast<size_t>(a)] + out.positions[static_cast<size_t>(b)]) * 0.5f;
        const Vec3 best = optimalPoint(qc, mid);
        out.positions[static_cast<size_t>(a)] = best;
        q[static_cast<size_t>(a)] = qc;
        vertAlive[static_cast<size_t>(b)] = 0;
        edgeAlive[static_cast<size_t>(edgeIndex)] = 0;
        for (int i = 0; i < nv; ++i) {
          if (rep[static_cast<size_t>(i)] == b) rep[static_cast<size_t>(i)] = a;
        }
        // Relabel edges of b toward a, dropping duplicates.
        const std::vector<int> bEdges = topo.vertexEdges[static_cast<size_t>(b)];
        for (int eb : bEdges) {
          if (!edgeAlive[static_cast<size_t>(eb)]) continue;
          const int other = topo.edges[static_cast<size_t>(eb)].a == b ? topo.edges[static_cast<size_t>(eb)].b
                                                                       : topo.edges[static_cast<size_t>(eb)].a;
          if (!vertAlive[static_cast<size_t>(other)]) continue;
          if (other == a) {
            edgeAlive[static_cast<size_t>(eb)] = 0;
            continue;
          }
          const uint64_t newKey = EdgeKey(a, other);
          const auto existing = topo.edgeMap.find(newKey);
          if (existing != topo.edgeMap.end() && edgeAlive[static_cast<size_t>(existing->second)]) {
            edgeAlive[static_cast<size_t>(eb)] = 0;
            continue;
          }
          topo.edgeMap.erase(edgeKey[static_cast<size_t>(eb)]);
          topo.edgeMap[newKey] = eb;
          topo.edges[static_cast<size_t>(eb)].a = a;
          edgeKey[static_cast<size_t>(eb)] = newKey;
          topo.vertexEdges[static_cast<size_t>(a)].push_back(eb);
        }
        --aliveCount;
        // Push fresh candidates for edges around a.
        for (int ea : topo.vertexEdges[static_cast<size_t>(a)]) {
          if (!edgeAlive[static_cast<size_t>(ea)]) continue;
          const int na = topo.edges[static_cast<size_t>(ea)].a == a ? topo.edges[static_cast<size_t>(ea)].b
                                                                    : topo.edges[static_cast<size_t>(ea)].a;
          if (na < 0 || na >= nv || !vertAlive[static_cast<size_t>(na)]) continue;
          const std::array<float, 10> qe = combine(q[static_cast<size_t>(a)], q[static_cast<size_t>(na)]);
          const Vec3 mid2 = (out.positions[static_cast<size_t>(a)] + out.positions[static_cast<size_t>(na)]) * 0.5f;
          heap.push({errorAt(qe, optimalPoint(qe, mid2)), a, na, edgeKey[static_cast<size_t>(ea)]});
        }
        skipped = 0;
      }
      // Rebuild mesh from alive vertices, redirecting collapsed vertices to survivors.
      std::vector<int> remap(static_cast<size_t>(nv), -1);
      std::vector<Vec3> positions;
      positions.reserve(static_cast<size_t>(aliveCount));
      for (int i = 0; i < nv; ++i) {
        if (!vertAlive[static_cast<size_t>(i)]) continue;
        remap[static_cast<size_t>(i)] = static_cast<int>(positions.size());
        positions.push_back(out.positions[static_cast<size_t>(i)]);
      }
      Mesh rebuilt;
      rebuilt.positions = std::move(positions);
      for (const Face& face : out.faces) {
        Face next;
        for (int v : face.v) {
          if (v < 0 || v >= nv) continue;
          const int alive = rep[static_cast<size_t>(v)];
          if (alive < 0 || alive >= nv || !vertAlive[static_cast<size_t>(alive)]) continue;
          const int mapped = remap[static_cast<size_t>(alive)];
          if (mapped < 0) continue;
          if (!next.v.empty() && next.v.back() == mapped) continue;
          next.v.push_back(mapped);
        }
        if (next.v.size() >= 2 && next.v.front() == next.v.back()) next.v.pop_back();
        if (next.v.size() >= 3) rebuilt.faces.push_back(std::move(next));
      }
      CompactMesh(rebuilt);
      out = std::move(rebuilt);
      nv = out.VertexCount();
      if (nv <= target) break;
    }
  }
  if (maxTriangles > 0.0f) {
    const float limit = maxTriangles;
    float tris = 0.0f;
    for (const Face& face : out.faces) tris += static_cast<float>(std::max(0, static_cast<int>(face.v.size()) - 2));
    int guard = 0;
    while (tris > limit && guard < 8) {
      const Mesh reduced = DecimateMesh(out, 0, 0.7f, angleDeg, 0.0f);
      if (reduced.VertexCount() >= out.VertexCount()) break;
      out = reduced;
      tris = 0.0f;
      for (const Face& face : out.faces) tris += static_cast<float>(std::max(0, static_cast<int>(face.v.size()) - 2));
      ++guard;
    }
  }
  return out;
}

Mesh ShrinkwrapMesh(const Mesh& input, const Mesh& target, int mode, float offset) {
  Mesh out = input;
  if (out.positions.empty() || target.positions.empty()) return out;
  mode = ClampInt(mode, 0, 2);
  std::vector<std::array<Vec3, 3>> tris;
  for (const Face& face : target.faces) {
    if (face.v.size() < 3) continue;
    for (int c = 1; c + 1 < static_cast<int>(face.v.size()); ++c) {
      tris.push_back({target.positions[static_cast<size_t>(face.v[0])], target.positions[static_cast<size_t>(face.v[c])],
                      target.positions[static_cast<size_t>(face.v[c + 1])]});
    }
  }
  if (mode == 1) {
    for (Vec3& p : out.positions) {
      float bestDist = 1.0e30f;
      Vec3 best = p;
      for (const Vec3& q : target.positions) {
        const float dx = p.x - q.x;
        const float dy = p.y - q.y;
        const float dz = p.z - q.z;
        const float d2 = dx * dx + dy * dy + dz * dz;
        if (d2 < bestDist) {
          bestDist = d2;
          best = q;
        }
      }
      p = best;
    }
    return out;
  }
  std::vector<Vec3> normals = VertexAreaNormals(out);
  for (int i = 0; i < out.VertexCount(); ++i) {
    Vec3& p = out.positions[static_cast<size_t>(i)];
    if (mode == 0) {
      float bestDist = 1.0e30f;
      Vec3 best = p;
      for (const auto& tri : tris) {
        const Vec3 close = ClosestPointOnTriangle(p, tri[0], tri[1], tri[2]);
        const float dx = p.x - close.x;
        const float dy = p.y - close.y;
        const float dz = p.z - close.z;
        const float d2 = dx * dx + dy * dy + dz * dz;
        if (d2 < bestDist) {
          bestDist = d2;
          best = close;
        }
      }
      p = best + normals[static_cast<size_t>(i)] * offset;
    } else {
      const Vec3& origin = p;
      const Vec3& dir = normals[static_cast<size_t>(i)];
      float bestT = 1.0e30f;
      Vec3 bestNormal{0.0f, 0.0f, 1.0f};
      bool hit = false;
      for (const auto& tri : tris) {
        const Vec3 e1 = tri[1] - tri[0];
        const Vec3 e2 = tri[2] - tri[0];
        const Vec3 pvec = Cross(dir, e2);
        const float det = Dot(e1, pvec);
        if (std::fabs(det) < 1.0e-9f) continue;
        const float invDet = 1.0f / det;
        const Vec3 tvec = origin - tri[0];
        const float u = Dot(tvec, pvec) * invDet;
        if (u < -1.0e-6f || u > 1.0f + 1.0e-6f) continue;
        const Vec3 qvec = Cross(tvec, e1);
        const float v = Dot(dir, qvec) * invDet;
        if (v < -1.0e-6f || u + v > 1.0f + 1.0e-6f) continue;
        const float t = Dot(e2, qvec) * invDet;
        if (t < -1.0e-6f || t > bestT) continue;
        bestT = t;
        hit = true;
        bestNormal = Normalize(Cross(e1, e2));
      }
      if (hit) {
        p = origin + dir * bestT + bestNormal * offset;
      } else {
        p = origin + dir * offset;
      }
    }
  }
  return out;
}

Mesh LatticeMesh(const Mesh& input, const Mesh& lattice) {
  Mesh out = input;
  if (out.positions.empty() || lattice.positions.empty()) return out;
  Aabb box = MeshBounds(lattice);
  if (!box.valid) return out;
  const Vec3 sizeFull = box.max - box.min;
  for (int a = 0; a < 3; ++a) {
    if (sizeFull[a] < 1.0e-6f) box.min[a] -= 1.0f;
  }
  const Vec3 sizeFull2 = box.max - box.min;
  const Vec3 inv = {1.0f / sizeFull2.x, 1.0f / sizeFull2.y, 1.0f / sizeFull2.z};
  std::vector<Vec3> samples;
  std::array<std::vector<float>, 3> coords;
  for (const Vec3& p : lattice.positions) {
    Vec3 s = {(p.x - box.min.x) * inv.x, (p.y - box.min.y) * inv.y, (p.z - box.min.z) * inv.z};
    for (int a = 0; a < 3; ++a) s[a] = Clamp(s[a], 0.0f, 1.0f);
    samples.push_back(s);
    for (int a = 0; a < 3; ++a) coords[static_cast<size_t>(a)].push_back(s[a]);
  }
  std::array<int, 3> resolution{2, 2, 2};
  for (int a = 0; a < 3; ++a) {
    std::vector<float>& vals = coords[static_cast<size_t>(a)];
    std::sort(vals.begin(), vals.end());
    int unique = 1;
    for (size_t i = 1; i < vals.size(); ++i) {
      if (vals[i] - vals[i - 1] > 1.0e-4f) ++unique;
    }
    resolution[static_cast<size_t>(a)] = ClampInt(unique, 1, 64);
  }
  auto basis = [](float delta, int res) {
    return res <= 1 ? 1.0f : std::max(0.0f, 1.0f - std::fabs(delta) * static_cast<float>(res - 1));
  };
  for (Vec3& p : out.positions) {
    const Vec3 t = {(p.x - box.min.x) * inv.x, (p.y - box.min.y) * inv.y, (p.z - box.min.z) * inv.z};
    Vec3 acc{0.0f, 0.0f, 0.0f};
    float weight = 0.0f;
    for (size_t i = 0; i < samples.size(); ++i) {
      const float w = basis(t.x - samples[i].x, resolution[0]) * basis(t.y - samples[i].y, resolution[1]) *
                      basis(t.z - samples[i].z, resolution[2]);
      if (w > 1.0e-6f) {
        acc += lattice.positions[i] * w;
        weight += w;
      }
    }
    if (weight > 1.0e-6f) p = acc / weight;
  }
  return out;
}

Mesh CurveModifierMesh(const Mesh& input, const Mesh& path, int mode, float factor, int axis) {
  Mesh out = input;
  if (out.positions.empty() || path.positions.size() < 2) return out;
  mode = ClampInt(mode, 0, 1);
  axis = ClampInt(axis, 0, 2);
  const int np = static_cast<int>(path.positions.size());
  std::vector<float> lengths(static_cast<size_t>(np), 0.0f);
  for (int i = 1; i < np; ++i) {
    lengths[static_cast<size_t>(i)] =
        lengths[static_cast<size_t>(i - 1)] +
        Length(path.positions[static_cast<size_t>(i)] - path.positions[static_cast<size_t>(i - 1)]);
  }
  const float total = lengths[static_cast<size_t>(np - 1)];
  if (total < 1.0e-6f) return out;
  const Aabb box = MeshBounds(out);
  const float extent = box.valid ? box.max[axis] - box.min[axis] : 0.0f;
  if (extent < 1.0e-5f) return out;
  const int a1 = (axis + 1) % 3;
  const int a2 = (axis + 2) % 3;
  const float mid1 = (box.min[a1] + box.max[a1]) * 0.5f;
  const float mid2 = (box.min[a2] + box.max[a2]) * 0.5f;
  const float usage = Clamp(factor, 0.0f, 10.0f);
  auto eval = [&](float s, Vec3* point, Vec3* tangent) {
    s = Clamp(s, 0.0f, total);
    int seg = 0;
    while (seg + 1 < np && lengths[static_cast<size_t>(seg + 1)] < s) ++seg;
    const float segLen = lengths[static_cast<size_t>(seg + 1)] - lengths[static_cast<size_t>(seg)];
    const float t = segLen > 1.0e-9f ? (s - lengths[static_cast<size_t>(seg)]) / segLen : 0.0f;
    const Vec3 a = path.positions[static_cast<size_t>(seg)];
    const Vec3 b = path.positions[static_cast<size_t>(seg + 1)];
    *point = Lerp(a, b, Clamp(t, 0.0f, 1.0f));
    *tangent = Normalize(b - a);
  };
  const Vec3 up0{0.0f, 1.0f, 0.0f};
  const Vec3 up1{0.0f, 0.0f, 1.0f};
  const float scale = usage > 1.0e-6f ? total / (extent * usage) : 1.0f;
  for (Vec3& p : out.positions) {
    const float s = (p[axis] - box.min[axis]) * scale;
    Vec3 point{0.0f, 0.0f, 0.0f};
    Vec3 tangent{1.0f, 0.0f, 0.0f};
    eval(s, &point, &tangent);
    Vec3 up = up0;
    if (std::fabs(Dot(tangent, up0)) > 0.99f) up = up1;
    Vec3 normal = Cross(up, tangent);
    const float nLen = Length(normal);
    if (nLen < 1.0e-6f) normal = Vec3{0.0f, 0.0f, 1.0f};
    else normal = normal / nLen;
    const Vec3 binormal = Cross(tangent, normal);
    const float oy = p[a1] - mid1;
    const float oz = p[a2] - mid2;
    if (mode == 0) {
      p = point + normal * oz + binormal * oy;
    } else {
      const float stretch = std::max(0.001f, total / extent);
      p = point + normal * (oz * stretch * usage) + binormal * (oy * stretch * usage);
    }
  }
  return out;
}

Mesh SkinMesh(const Mesh& input, float radius, int smoothIterations) {
  Mesh out = input;
  if (out.positions.empty()) return out;
  const float r = std::fabs(radius);
  if (r < 1.0e-6f) return out;
  const int nv = out.VertexCount();
  const Topology topo = BuildTopology(out);
  const std::vector<Vec3> normals = VertexAreaNormals(out);
  std::vector<Vec3> tangent(static_cast<size_t>(nv));
  std::vector<Vec3> bitangent(static_cast<size_t>(nv));
  for (int i = 0; i < nv; ++i) {
    const Vec3& n = normals[static_cast<size_t>(i)];
    Vec3 t = Cross(n, Vec3{0.0f, 1.0f, 0.0f});
    if (Length(t) < 1.0e-6f) t = Cross(n, Vec3{1.0f, 0.0f, 0.0f});
    tangent[static_cast<size_t>(i)] = Normalize(t);
    bitangent[static_cast<size_t>(i)] = Cross(n, tangent[static_cast<size_t>(i)]);
  }
  constexpr int kRing = 6;
  std::vector<uint64_t> ringBase(static_cast<size_t>(nv), 0);
  for (int i = 0; i < nv; ++i) {
    ringBase[static_cast<size_t>(i)] = static_cast<uint64_t>(out.positions.size());
    const Vec3& p = out.positions[static_cast<size_t>(i)];
    for (int k = 0; k < kRing; ++k) {
      const float ang = static_cast<float>(k) / static_cast<float>(kRing) * 2.0f * kPi;
      out.positions.push_back(p + tangent[static_cast<size_t>(i)] * (std::cos(ang) * r) +
                               bitangent[static_cast<size_t>(i)] * (std::sin(ang) * r));
    }
  }
  out.faces.clear();
  std::vector<int> degree(static_cast<size_t>(nv), 0);
  for (const Edge& edge : topo.edges) {
    degree[static_cast<size_t>(edge.a)]++;
    degree[static_cast<size_t>(edge.b)]++;
  }
  for (const Edge& edge : topo.edges) {
    const uint64_t ba = ringBase[static_cast<size_t>(edge.a)];
    const uint64_t bb = ringBase[static_cast<size_t>(edge.b)];
    for (int k = 0; k < kRing; ++k) {
      const int k2 = (k + 1) % kRing;
      Face quad;
      quad.v = {static_cast<int>(ba + static_cast<uint64_t>(k)), static_cast<int>(bb + static_cast<uint64_t>(k)),
                static_cast<int>(bb + static_cast<uint64_t>(k2)), static_cast<int>(ba + static_cast<uint64_t>(k2))};
      out.faces.push_back(std::move(quad));
    }
  }
  for (int i = 0; i < nv; ++i) {
    if (degree[static_cast<size_t>(i)] > 1) continue;
    const uint64_t base = ringBase[static_cast<size_t>(i)];
    const int center = static_cast<int>(out.positions.size());
    out.positions.push_back(out.positions[static_cast<size_t>(i)]);
    for (int k = 0; k < kRing; ++k) {
      const int k2 = (k + 1) % kRing;
      Face fan;
      fan.v = {center, static_cast<int>(base + static_cast<uint64_t>(k2)), static_cast<int>(base + static_cast<uint64_t>(k))};
      out.faces.push_back(std::move(fan));
    }
  }
  if (smoothIterations > 0) out = SmoothMeshAxis(out, ClampInt(smoothIterations, 1, 4), 0.5f, 0);
  return out;
}

static Mesh CatmullClarkCreasedOnce(const Mesh& mesh, bool keepCorners) {
  Topology t = BuildTopology(mesh);
  const int nv = mesh.VertexCount();
  const int ne = static_cast<int>(t.edges.size());
  const int nf = mesh.FaceCount();
  if (nv == 0 || nf == 0) return mesh;

  std::vector<Vec3> facePoints(nf);
  for (int f = 0; f < nf; ++f) facePoints[f] = FaceCentroid(mesh, f);

  std::vector<Vec3> edgePoints(ne);
  std::vector<float> vertexSharp(static_cast<size_t>(nv), 0.0f);
  for (int e = 0; e < ne; ++e) {
    const int a = t.edges[e].a;
    const int b = t.edges[e].b;
    float crease = 0.0f;
    const EdgeAttribute* attr = FindEdgeAttribute(mesh, EdgeKey(a, b));
    if (attr) crease = Clamp(attr->crease, 0.0f, 1.0f);
    const Vec3 mid = (mesh.positions[a] + mesh.positions[b]) * 0.5f;
    Vec3 standard;
    if (t.edgeFaces[e].size() == 2) {
      standard = (mesh.positions[a] + mesh.positions[b] + facePoints[t.edgeFaces[e][0]] + facePoints[t.edgeFaces[e][1]]) *
                 0.25f;
    } else {
      standard = mid;
    }
    edgePoints[e] = Lerp(standard, mid, crease);
    if (crease > vertexSharp[static_cast<size_t>(a)]) vertexSharp[static_cast<size_t>(a)] = crease;
    if (crease > vertexSharp[static_cast<size_t>(b)]) vertexSharp[static_cast<size_t>(b)] = crease;
  }

  std::vector<Vec3> vertPoints(nv);
  for (int v = 0; v < nv; ++v) {
    if (keepCorners && vertexSharp[static_cast<size_t>(v)] >= 0.999f) {
      vertPoints[v] = mesh.positions[static_cast<size_t>(v)];
      continue;
    }
    const Vec3& p = mesh.positions[static_cast<size_t>(v)];
    const auto& incidentFaces = t.vertexFaces[v];
    const auto& incidentEdges = t.vertexEdges[v];
    if (incidentFaces.empty()) {
      vertPoints[v] = p;
      continue;
    }
    std::vector<int> boundaryEdges;
    for (int e : incidentEdges) {
      if (t.edgeFaces[e].size() == 1) boundaryEdges.push_back(e);
    }
    if (!boundaryEdges.empty()) {
      Vec3 sum = p;
      for (int e : boundaryEdges) {
        const int other = t.edges[e].a == v ? t.edges[e].b : t.edges[e].a;
        sum += (p + mesh.positions[other]) * 0.5f;
      }
      vertPoints[v] = sum / static_cast<float>(1 + static_cast<int>(boundaryEdges.size()));
    } else {
      Vec3 F{0.0f, 0.0f, 0.0f};
      for (int f : incidentFaces) F += facePoints[f];
      F = F / static_cast<float>(incidentFaces.size());
      Vec3 R{0.0f, 0.0f, 0.0f};
      for (int e : incidentEdges) {
        const int a = t.edges[e].a;
        const int b = t.edges[e].b;
        R += (mesh.positions[a] + mesh.positions[b]) * 0.5f;
      }
      R = R / static_cast<float>(incidentEdges.size());
      const float n = static_cast<float>(incidentFaces.size());
      vertPoints[v] = (F + R * 2.0f + p * (n - 3.0f)) / n;
    }
  }

  Mesh out;
  out.positions.reserve(nv + ne + nf);
  for (const Vec3& p : vertPoints) out.positions.push_back(p);
  const int edgeBase = static_cast<int>(out.positions.size());
  for (const Vec3& p : edgePoints) out.positions.push_back(p);
  const int faceBase = static_cast<int>(out.positions.size());
  for (const Vec3& p : facePoints) out.positions.push_back(p);

  for (int f = 0; f < nf; ++f) {
    const auto& verts = mesh.faces[f].v;
    const int n = static_cast<int>(verts.size());
    if (n < 3) continue;
    for (int i = 0; i < n; ++i) {
      const int v = verts[i];
      const int eNext = t.faceEdges[f][i];
      const int ePrev = t.faceEdges[f][(i + n - 1) % n];
      Face q;
      q.v = {v, edgeBase + eNext, faceBase + f, edgeBase + ePrev};
      out.faces.push_back(std::move(q));
    }
  }
  return out;
}

Mesh CatmullClarkCreased(const Mesh& mesh, int levels, bool keepCorners) {
  levels = ClampInt(levels, 1, 4);
  Mesh current = mesh;
  for (int i = 0; i < levels; ++i) current = CatmullClarkCreasedOnce(current, keepCorners);
  return current;
}

Mesh EvaluateObject(const Object& object, const std::vector<Object>* scene, int depth, bool render) {
  if (object.isCurve) {
    const int resolution = render ? object.curve.renderResolution : object.curve.viewportResolution;
    return EvaluateCurve(object.curve, resolution);
  }
  Mesh mesh = object.mesh;
  bool appliedMorphs = false;
  if (scene && object.armatureBinding >= 0 && object.armatureBinding < static_cast<int>(scene->size())) {
    const Object& armature = (*scene)[static_cast<size_t>(object.armatureBinding)];
    if (armature.isArmature) {
      int objectIndex = -1;
      for (size_t i = 0; i < scene->size(); ++i) {
        if (&(*scene)[i] == &object) {
          objectIndex = static_cast<int>(i);
          break;
        }
      }
      mesh = ApplyMorphTargets(mesh, &armature.armature, objectIndex, armature.armature.currentFrame);
      appliedMorphs = true;
      const Mat4 meshWorld = ObjectWorldMatrix(object, *scene);
      const Mat4 armatureWorld = ObjectWorldMatrix(armature, *scene);
      const ArmatureBinding* binding = object.armatureBindingData.armatureIndex == object.armatureBinding
                                           ? &object.armatureBindingData : nullptr;
      mesh = DeformMeshWithArmature(mesh, armature, binding, armature.armature.currentFrame,
                                    meshWorld, armatureWorld);
    }
  }
  if (!appliedMorphs) mesh = ApplyMorphTargets(mesh, nullptr, -1, 1);
  auto toSelfLocal = [&](const Object& other, Mesh operand) {
    const auto safeScale = [](const Vec3& sc) {
      return Vec3{std::fabs(sc.x) > 1.0e-6f ? sc.x : 1.0f, std::fabs(sc.y) > 1.0e-6f ? sc.y : 1.0f,
                  std::fabs(sc.z) > 1.0e-6f ? sc.z : 1.0f};
    };
    const Vec3 selfScale = safeScale(object.scale);
    Quat invRotation = QuatNormalize(object.rotation);
    invRotation = {-invRotation.x, -invRotation.y, -invRotation.z, invRotation.w};
    for (Vec3& p : operand.positions) {
      const Vec3 world = TransformPoint(other.position, other.rotation, other.scale, p);
      const Vec3 local = QuatRotate(invRotation, world - object.position);
      p = {local.x / selfScale.x, local.y / selfScale.y, local.z / selfScale.z};
    }
    return operand;
  };
  auto evalOther = [&](int index) {
    if (!scene || depth >= 2 || index < 0 || index >= static_cast<int>(scene->size())) return Mesh{};
    const Object& other = (*scene)[static_cast<size_t>(index)];
    if (&other == &object) return Mesh{};
    Mesh piece = EvaluateObject(other, nullptr, depth + 1, render);
    if (piece.positions.empty()) return piece;
    return toSelfLocal(other, std::move(piece));
  };
  for (const Modifier& modifier : object.modifiers) {
    if (!modifier.enabled) continue;
    switch (modifier.type) {
      case ModifierType::Mirror: {
        const int mask = static_cast<int>(modifier.params[0] + 0.5f);
        const bool clip = modifier.params[1] > 0.5f;
        if (mask > 0) mesh = MirrorMesh(mesh, mask, clip);
        break;
      }
      case ModifierType::Array: {
        const int count = static_cast<int>(modifier.params[0] + 0.5f);
        if (count > 1) mesh = ArrayMesh(mesh, count, {modifier.params[1], modifier.params[2], modifier.params[3]});
        break;
      }
      case ModifierType::Subdivision: {
        const int level = static_cast<int>((render ? modifier.params[1] : modifier.params[0]) + 0.5f);
        if (level > 0) mesh = CatmullClarkCreased(mesh, ClampInt(level, 0, 4), modifier.params[2] > 0.5f);
        break;
      }
      case ModifierType::Solidify: {
        mesh = SolidifyMesh(mesh, modifier.params[0]);
        break;
      }
      case ModifierType::Triangulate: {
        mesh = TriangulateMesh(mesh);
        break;
      }
      case ModifierType::Bevel: {
        Selection bevelSel;
        bevelSel.Resize(mesh);
        const int segments = static_cast<int>(modifier.params[1] + 0.5f);
        BevelAllEdges(mesh, bevelSel, modifier.params[0], segments);
        break;
      }
      case ModifierType::SimpleDeform: {
        const int mode = ClampInt(static_cast<int>(modifier.params[0] + 0.5f), 0, 3);
        const int axis = ClampInt(static_cast<int>(modifier.params[1] + 0.5f), 0, 2);
        mesh = mode <= 1 ? SimpleDeformMesh(mesh, mode, axis, modifier.params[2])
                         : BendOrStretchMesh(mesh, mode, axis, modifier.params[2]);
        break;
      }
      case ModifierType::Cast: {
        mesh = CastMeshAxis(mesh, static_cast<int>(modifier.params[0] + 0.5f), modifier.params[1],
                            static_cast<int>(modifier.params[2] + 0.5f));
        break;
      }
      case ModifierType::Displace: {
        mesh = DisplaceMeshFull(mesh, modifier.params[0], static_cast<int>(modifier.params[1] + 0.5f),
                                static_cast<int>(modifier.params[2] + 0.5f),
                                static_cast<int>(modifier.params[3] + 0.5f));
        break;
      }
      case ModifierType::Weld: {
        WeldVerticesMode(mesh, modifier.params[0], static_cast<int>(modifier.params[1] + 0.5f));
        break;
      }
      case ModifierType::Smooth: {
        mesh = SmoothMeshAxis(mesh, static_cast<int>(modifier.params[0] + 0.5f), modifier.params[1],
                              static_cast<int>(modifier.params[2] + 0.5f));
        break;
      }
      case ModifierType::Boolean: {
        if (!scene || depth >= 2) break;
        const int operation = ClampInt(static_cast<int>(modifier.params[0] + 0.5f), 0, 2);
        const float tolerance = Clamp(modifier.params[3], 1.0e-6f, 0.1f);
        std::vector<Mesh> operands;
        const int collectionIndex = static_cast<int>(modifier.params[2] + (modifier.params[2] >= 0.0f ? 0.5f : -0.5f));
        if (collectionIndex >= 0) {
          for (int i = 0; i < static_cast<int>(scene->size()); ++i) {
            const Object& other = (*scene)[static_cast<size_t>(i)];
            if (&other == &object || other.collection != collectionIndex) continue;
            Mesh piece = EvaluateObject(other, nullptr, depth + 1, render);
            if (!piece.positions.empty()) operands.push_back(toSelfLocal(other, std::move(piece)));
          }
        } else {
          const int targetIndex = static_cast<int>(modifier.params[1] + (modifier.params[1] >= 0.0f ? 0.5f : -0.5f));
          if (targetIndex < 0 || targetIndex >= static_cast<int>(scene->size())) break;
          const Object& target = (*scene)[static_cast<size_t>(targetIndex)];
          if (&target == &object) break;
          Mesh piece = EvaluateObject(target, nullptr, depth + 1, render);
          if (!piece.positions.empty()) operands.push_back(toSelfLocal(target, std::move(piece)));
        }
        for (Mesh& piece : operands) mesh = BooleanMeshTol(mesh, piece, operation, tolerance);
        break;
      }
      case ModifierType::Screw: {
        const bool merge = std::fabs(modifier.params[2] - 360.0f) < 1.0e-3f && std::fabs(modifier.params[3]) < 1.0e-3f;
        mesh = ScrewMesh(mesh, static_cast<int>(modifier.params[0] + 0.5f),
                         static_cast<int>(modifier.params[1] + 0.5f), modifier.params[2], modifier.params[3], merge);
        break;
      }
      case ModifierType::Wireframe: {
        mesh = WireframeMesh(mesh, modifier.params[0], modifier.params[1] > 0.5f);
        break;
      }
      case ModifierType::Decimate: {
        mesh = DecimateMesh(mesh, static_cast<int>(modifier.params[0] + 0.5f), modifier.params[1], modifier.params[2],
                            modifier.params[3]);
        break;
      }
      case ModifierType::Shrinkwrap: {
        const Mesh target = evalOther(static_cast<int>(modifier.params[2] + (modifier.params[2] >= 0.0f ? 0.5f : -0.5f)));
        if (!target.positions.empty()) {
          mesh = ShrinkwrapMesh(mesh, target, static_cast<int>(modifier.params[0] + 0.5f), modifier.params[1]);
        }
        break;
      }
      case ModifierType::Lattice: {
        const Mesh lattice = evalOther(static_cast<int>(modifier.params[0] + 0.5f));
        if (!lattice.positions.empty()) mesh = LatticeMesh(mesh, lattice);
        break;
      }
      case ModifierType::Curve: {
        const Mesh path = evalOther(static_cast<int>(modifier.params[1] + (modifier.params[1] >= 0.0f ? 0.5f : -0.5f)));
        if (path.positions.size() >= 2) {
          mesh = CurveModifierMesh(mesh, path, static_cast<int>(modifier.params[0] + 0.5f), modifier.params[2],
                                   static_cast<int>(modifier.params[3] + 0.5f));
        }
        break;
      }
      case ModifierType::Skin: {
        mesh = SkinMesh(mesh, modifier.params[0], static_cast<int>(modifier.params[1] + 0.5f));
        break;
      }
      case ModifierType::Multires: {
        const int level = static_cast<int>(modifier.params[0] + 0.5f);
        if (level > 0) mesh = CatmullClark(mesh, ClampInt(level, 1, 4));
        break;
      }
      case ModifierType::Remesh: {
        const int mode = ClampInt(static_cast<int>(modifier.params[0] + 0.5f), 0, 2);
        mesh = RemeshModifierMesh(mesh, mode, modifier.params[1],
                                  static_cast<int>(modifier.params[2] + 0.5f));
        break;
      }
    }
  }
  return mesh;
}

}  // namespace caligo
