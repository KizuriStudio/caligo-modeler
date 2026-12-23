#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "caligo/ops.hpp"
#include "caligo/sculpt.hpp"

namespace caligo {

enum class ModifierType : int {
  Mirror = 0,
  Array = 1,
  Subdivision = 2,
  Solidify = 3,
  Triangulate = 4,
  Bevel = 5,
  Boolean = 6,
  SimpleDeform = 7,
  Cast = 8,
  Displace = 9,
  Weld = 10,
  Smooth = 11
};

struct Modifier {
  ModifierType type = ModifierType::Mirror;
  bool enabled = true;
  std::array<float, 4> params{1.0f, 0.0f, 0.0f, 0.0f};
};

struct Material {
  Vec3 color{0.85f, 0.81f, 0.74f};
  float roughness = 0.55f;
  float metalness = 0.0f;
  Vec3 emissive{0.0f, 0.0f, 0.0f};
  float emissionStrength = 0.0f;
  float opacity = 1.0f;
  int baseColorImage = -1;
  int normalImage = -1;
  int metallicRoughnessImage = -1;
};

struct ImageAsset {
  std::string name;
  std::string mime;
  std::vector<uint8_t> bytes;
};

struct Collection {
  std::string name = "Cena";
  bool visible = true;
};

struct Object {
  std::string name;
  Mesh mesh;
  Vec3 position{0.0f, 0.0f, 0.0f};
  Quat rotation{0.0f, 0.0f, 0.0f, 1.0f};
  Vec3 scale{1.0f, 1.0f, 1.0f};
  // Slot 0 lives in material so older code keeps working. Extra slots live in
  // extraMaterials and faces reference them through Mesh::faceMaterial.
  Material material;
  std::vector<Material> extraMaterials;
  int activeMaterialSlot = 0;
  bool visible = true;
  // 0 flat, 1 auto smooth (40 degree limit), 2 smooth.
  int shading = 1;
  int parent = -1;
  int collection = 0;
  std::vector<Modifier> modifiers;

  bool HasEnabledModifiers() const {
    for (const Modifier& m : modifiers) {
      if (m.enabled) return true;
    }
    return false;
  }
  int MaterialCount() const { return 1 + static_cast<int>(extraMaterials.size()); }
  Material& MaterialSlot(int slot) {
    if (slot <= 0 || slot >= MaterialCount()) return material;
    return extraMaterials[static_cast<size_t>(slot - 1)];
  }
  const Material& MaterialSlot(int slot) const {
    if (slot <= 0 || slot >= MaterialCount()) return material;
    return extraMaterials[static_cast<size_t>(slot - 1)];
  }
};

Mat4 ObjectLocalMatrix(const Object& object);
Mat4 ObjectWorldMatrix(const Object& object, const std::vector<Object>& objects, int* depth = nullptr);
bool ObjectEffectivelyVisible(const Object& object, const std::vector<Object>& objects,
                              const std::vector<Collection>& collections);

struct Camera {
  Vec3 target{0.0f, 0.5f, 0.0f};
  float yaw = 0.65f;
  float pitch = 0.48f;
  float distance = 4.2f;
  float fovDeg = 45.0f;
  bool ortho = false;

  Vec3 Eye() const;
  Vec3 Forward() const;
  Vec3 Right() const;
  Vec3 Up() const;
  Mat4 View() const;
  Mat4 Proj(float aspect) const;
};

enum class LightType : int { Point = 0, Sun = 1, Spot = 2 };

struct Light {
  std::string name;
  LightType type = LightType::Point;
  Vec3 position{2.0f, 2.5f, 2.0f};
  Vec3 direction{0.0f, -1.0f, 0.0f};  // Direction the light travels.
  Vec3 color{1.0f, 1.0f, 1.0f};
  float intensity = 1.0f;
  float range = 8.0f;
  float spotAngle = 35.0f;  // Half angle in degrees for spot lights.
  bool visible = true;
};

struct DocumentState {
  std::vector<Object> objects;
  int active = -1;
  SelectionMode mode = SelectionMode::Object;
  Selection sel;
  std::vector<Light> lights;
  int activeLight = -1;
  Camera sceneCamera;
  std::vector<Collection> collections = {Collection{}};
  std::vector<ImageAsset> images;
};

struct UndoEntry {
  DocumentState state;
  std::string label;
};

struct TransformSession {
  bool active = false;
  int kind = 0;  // 0 move, 1 rotate, 2 scale
  int axis = 0;  // 0 free, 1 X, 2 Y, 3 Z
  float accumX = 0.0f;
  float accumY = 0.0f;
  DocumentState base;
};

enum class PrimitiveType : int { Box = 0, Sphere = 1, Cylinder = 2, Cone = 3, Torus = 4, Plane = 5, Circle = 6, Grid = 7, Icosphere = 8 };
enum class ExportFormat : int { Obj = 0, Stl = 1, Glb = 2 };
std::vector<Light> DefaultLights();

Mesh EvaluateObject(const Object& object, const std::vector<Object>* scene = nullptr, int depth = 0);
Mesh SolidifyMesh(const Mesh& mesh, float thickness);
Mesh TriangulateMesh(const Mesh& mesh);
Mesh MirrorMesh(const Mesh& mesh, int axisMask, bool clip = false);
Mesh BooleanMesh(const Mesh& a, const Mesh& b, int operation);
Mesh ArrayMesh(const Mesh& mesh, int count, const Vec3& offset);
Mesh CatmullClark(const Mesh& mesh, int levels);
Camera DefaultSceneCamera();

struct EvalCacheEntry {
  bool valid = false;
  uint64_t epoch = 0;
  uint64_t signature = 0;
  Mesh mesh;
};

class Document {
 public:
  Document();
  void NewDocument();
  void SetName(const std::string& newName);

  DocumentState state;
  Camera camera;
  std::string name = "Sem t\u00edtulo";
  std::vector<UndoEntry> undoStack;
  std::vector<UndoEntry> redoStack;
  TransformSession session;
  bool snapEnabled = false;
  bool proportionalEditing = false;
  float proportionalRadius = 1.0f;
  uint64_t revision = 0;
  float viewportWidth = 1.0f;
  float viewportHeight = 1.0f;
  bool sculptMode = false;
  bool sculptCursorVisible = false;
  Vec3 sculptCursorWorld{0.0f, 0.0f, 0.0f};
  float sculptCursorRadius = 0.25f;

  Object* ActiveObject();
  const Object* ActiveObject() const;
  bool ActiveVisible() const;

  void PushUndo(const DocumentState& before, const std::string& label);
  bool Undo();
  bool Redo();
  bool CanUndo() const { return !undoStack.empty(); }
  bool CanRedo() const { return !redoStack.empty(); }
  std::string UndoLabel() const { return undoStack.empty() ? std::string() : undoStack.back().label; }
  std::string RedoLabel() const { return redoStack.empty() ? std::string() : redoStack.back().label; }

  // Camera.
  void Orbit(float dx, float dy);
  void Pan(float dx, float dy);
  void Zoom(float factor);
  void FrameAll();
  void FrameSelection();
  void SetViewPreset(int preset);
  void SetViewDirection(int axis, int sign);
  void SetOrtho(bool ortho) { camera.ortho = ortho; }
  bool IsOrtho() const { return camera.ortho; }
  Mat4 ViewMatrix() const { return camera.View(); }
  Mat4 ProjMatrix() const;
  Vec3 CameraEye() const { return camera.Eye(); }
  Vec3 CameraForward() const { return camera.Forward(); }
  float Aspect() const { return viewportWidth / (viewportHeight > 1.0f ? viewportHeight : 1.0f); }

  // Selection.
  void SetMode(SelectionMode mode);
  void SelectAll();
  void ClearSelection();
  void InvertSelection();
  void SyncSelectionCounts();
  std::vector<int> SelectedVertexIndices() const;
  int SelectionElementCount() const;
  void SelectLinked();
  void SelectMore();
  void SelectLess();
  bool SelectEdgeLoop();
  bool SelectEdgeRing();

  // Scene objects.
  int AddPrimitive(int type);
  void SelectObject(int index);
  void DeleteActiveObject();
  void DuplicateActiveObject();
  void ToggleObjectVisibility(int index);
  void SetObjectColor(float r, float g, float b);
  void SetObjectMaterial(float roughness, float metalness);
  void RenameActiveObject(const std::string& newName);
  void SetObjectShading(int mode);
  void ResetActiveTransform();
  void SetActiveTransform(const Vec3& position, const Vec3& rotationDeg, const Vec3& scale);
  bool AddModifier(int type);
  bool RemoveModifier(int index);
  bool MoveModifier(int index, int delta);
  bool ApplyModifiers();
  bool SetModifierParam(int index, int param, float value);
  bool SetModifierEnabled(int index, bool enabled);

  // Hierarchy, collections and materials.
  bool SetObjectParent(int childIndex, int parentIndex);
  int AddCollection(const std::string& name);
  bool SetCollectionVisible(int index, bool visible);
  bool RenameCollection(int index, const std::string& newName);
  bool SetObjectCollection(int objectIndex, int collectionIndex);
  bool ObjectIsVisible(int index) const;
  bool ObjectHasChildren(int index) const;
  Mat4 ActiveWorldMatrix() const;
  int AddMaterialSlot();
  bool RemoveMaterialSlot(int slot);
  bool SetMaterialSlot(int slot, const Material& value);
  bool AssignMaterialSlot(int slot, bool selectedFacesOnly);
  bool SetActiveMaterialSlot(int slot);
  int AddImageAsset(const std::string& name, const std::string& mime, std::vector<uint8_t> bytes);

  // Attribute tools for the active object.
  bool SetSelectedEdgesMark(uint8_t flag, bool enabled);
  bool SetSelectedEdgesCrease(float crease);
  bool SetSelectedEdgesBevelWeight(float weight);
  bool ClearSelectedEdgeMarks();
  int AddActiveVertexGroup(const std::string& name);
  bool AssignSelectionToVertexGroup(int group, float weight);
  bool FillActiveCornerColor(float r, float g, float b, float a);

  // Evaluated mesh cache.
  const Mesh* EvaluatedMesh(int index) const;
  void InvalidateEvaluation();

  // Explicit memory budget (0 disables the check and lets the allocator set the limit).
  void SetMemoryBudget(size_t bytes) { memoryBudget = bytes; }
  size_t MemoryBudget() const { return memoryBudget; }
  bool CheckMemoryBudget(size_t extraBytes, const char* what);

  // Lights and scene camera.
  int AddLight(int type);
  void SelectLight(int index);
  bool DeleteLight(int index);
  bool SetLightType(int index, int type);
  bool SetLightPosition(int index, const Vec3& pos);
  bool SetLightDirection(int index, const Vec3& dir);
  bool SetLightColor(int index, const Vec3& color);
  bool SetLightParams(int index, float intensity, float range, float spotAngle);
  bool SetLightVisible(int index, bool visible);
  void ResetLights();
  void SetSceneCamera(const Vec3& target, float yaw, float pitch, float distance, float fovDeg, bool ortho);
  void CopyViewToSceneCamera();
  void UseSceneCamera();

  // Picking and tools. op: 0 replace, 1 add, 2 subtract.
  bool Pick(float screenX, float screenY, int op, float thresholdPx);
  bool BoxSelect(float x0, float y0, float x1, float y1, int op);
  bool LoopCutAt(float screenX, float screenY, float thresholdPx, float t);
  bool LoopCutSelected(float t);

  // Mesh operations (use current selection mode).
  bool Extrude(float distance);
  bool Inset(float amount);
  bool Bevel(float width, int segments = 1);
  bool ExtrudeIndividual(float distance);
  bool InsetRegion(float amount);
  bool Spin(int axis, float angleDeg, int steps);
  bool RecalculateNormals();
  bool BridgeFaces();
  bool BisectScreen(float x0, float y0, float x1, float y1);
  bool Subdivide();
  bool Merge();
  bool Dissolve();
  bool DeleteSelection();
  bool DuplicateSelection();
  bool FlipNormals();
  bool SmoothSelection();
  bool SolidifyMeshOp(float thickness);
  bool MergeByDistance(float tolerance);
  bool FillFace();
  bool Symmetrize();
  bool Inflate(float distance);
  bool TriangulateFaces();
  bool PokeFaces();
  bool FillHoles();
  bool SeparateSelection();
  bool JoinVisibleObjects();
  bool SeparateLooseParts();
  bool ApplyObjectTransform();
  bool CenterOriginToGeometry();
  bool DropToGround();
  bool SetObjectDimensions(float x, float y, float z);

  // Sculpting.
  bool SculptMode() const { return sculptMode; }
  void SetSculptMode(bool on);
  bool BeginSculptStroke(float x, float y, int brush, float radiusPx, float strength, bool subtract,
                         bool symmetryX);
  bool SculptStroke(float x, float y, int brush, float radiusPx, float strength, bool subtract,
                    bool symmetryX);
  bool EndSculptStroke(bool commit);
  bool SculptRemesh(float voxelSize);
  bool SculptSubdivide();
  bool SculptPick(const Object& object, float x, float y, Vec3* localPoint, Vec3* worldPoint,
                  Vec3* localNormal, float* worldPerPixel) const;

  // Transforms.
  bool BeginTransform(int kind, int axis);
  void DragTransform(float dxPixels, float dyPixels);
  void EndTransform(bool commit);
  bool ApplyTransform(int kind, int axis, float value);
  void SetSnap(bool on) { snapEnabled = on; }
  bool SnapEnabled() const { return snapEnabled; }
  void SetProportional(bool on, float radius) {
    proportionalEditing = on;
    proportionalRadius = Clamp(radius, 0.05f, 50.0f);
  }
  bool ProportionalEnabled() const { return proportionalEditing; }
  float ProportionalRadius() const { return proportionalRadius; }
  uint64_t Revision() const { return revision; }
  float TransformValue() const;
  Vec3 SelectionPivot(bool* visible) const;
  Vec3 SelectionCenterWorld(bool* visible) const;

  // IO.
  bool SaveProject(const std::string& path);
  bool LoadProject(const std::string& path);
  bool ExportModel(const std::string& path, int format);
  bool ImportModel(const std::string& path, int format);
  std::string lastError;
  std::string LastError() const { return lastError; }
  size_t EstimateStateBytes() const;
  static size_t EstimateMemoryBytes(const DocumentState& st);

  // Render data.
  void BuildSurface();
  void BuildLines();
  void BuildPoints();
  void BuildOverlay();
  // Interleaved surface vertex: pos(3) normal(3) color(4 RGBA) uv(2) rough(1) metal(1) emissive(3).
  static constexpr int kSurfaceFloats = 17;
  struct SurfaceGroup {
    uint32_t indexOffset = 0;
    uint32_t indexCount = 0;
    int image = -1;
  };
  std::vector<uint32_t> surfaceIndices;
  std::vector<float> surfaceVertices;
  std::vector<SurfaceGroup> surfaceGroups;
  std::vector<float> lineVertices;
  std::vector<float> pointVertices;
  std::vector<float> overlayVertices;
  // Sculpt fast path: surface vertices bound one to one with mesh vertices and
  // dirty/sparse updates reported as byte ranges into surfaceVertices.
  std::vector<int> sculptSlotOfVertex;
  bool sculptSurfaceActive = false;
  // Triples per dirty run: byte offset in the surface VBO, byte length and byte
  // offset into surfacePatchData.
  std::vector<uint32_t> surfacePatchMeta;
  std::vector<float> surfacePatchData;
  bool sculptPatchValid = false;

  // UI state.
  std::string SceneJson() const;
  int CountTriangles(const Mesh& mesh) const;

 private:
  bool CommitOp(const DocumentState& before, const std::string& label, bool ok);
  void ApplyMove(const Vec3& delta);
  void ApplyRotate(float angle, const Vec3& axis);
  void ApplyScale(float factor, int axis);
  Vec3 WorldPoint(const Object& object, const Vec3& local) const;
  Vec3 WorldNormal(const Object& object, const Vec3& local) const;
  bool PickEdge(float x, float y, float thresholdPx, uint64_t* outKey) const;
  bool PickVertex(float x, float y, float thresholdPx, int* outVertex) const;
  bool PickFace(float x, float y, int* outFace) const;
  int PickObjectIndex(float x, float y) const;
  bool ProjectPoint(const Vec3& world, float* sx, float* sy, float* depth) const;
  bool MakeRay(float x, float y, Vec3* origin, Vec3* dir) const;
  void FrameBox(const Vec3& minPoint, const Vec3& maxPoint);
  void TrimUndoStacks();
  void InvalidateStatsCache() const;
  bool ApplySculptDab(bool first, float x, float y, int brush, float radiusPx, float strength, bool subtract,
                      bool symmetryX);
  void UpdateSculptGrab(float x, float y, bool symmetryX);
  void ClearSculptStroke();
  void RefreshSculptSurface(const std::vector<int>& movedVerts);
  bool sculptStrokeActive = false;
  bool sculptStrokeChanged = false;
  mutable uint64_t evalEpoch = 1;
  mutable std::vector<EvalCacheEntry> evalCache;
  mutable size_t memoryBudget = 0;
  DocumentState sculptBase;
  bool sculptGrab = false;
  Vec3 sculptGrabAnchor{0.0f, 0.0f, 0.0f};
  Vec3 sculptGrabWorldAnchor{0.0f, 0.0f, 0.0f};
  float sculptGrabRadius = 0.1f;
  float sculptGrabWorldPerPixel = 0.001f;
  float sculptGrabDownX = 0.0f;
  float sculptGrabDownY = 0.0f;
  std::vector<Vec3> sculptGrabBase;
  std::vector<int> sculptGrabTouched;
  mutable SculptAccel sculptAccel;
  mutable bool sculptAccelReady = false;
  Mat4 sculptSurfaceWorld = Mat4Identity();
  std::vector<int> sculptMovedScratch;
  std::vector<int> sculptAffectedScratch;
  std::vector<int> sculptSlotsScratch;
  std::vector<uint32_t> sculptMovedMark;
  std::vector<uint32_t> sculptAffectedMark;
  uint32_t sculptMarkStamp = 0;
  mutable bool statsCached = false;
  mutable uint64_t statsSig = 0;
  mutable int statsEdges = 0;
  mutable int statsTris = 0;
};

}  // namespace caligo
