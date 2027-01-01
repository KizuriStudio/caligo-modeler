#pragma once

#include <array>
#include <cstdint>
#include <memory>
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
  Smooth = 11,
  Screw = 12,
  Wireframe = 13,
  Decimate = 14,
  Shrinkwrap = 15,
  Lattice = 16,
  Curve = 17,
  Skin = 18,
  Multires = 19,
  Remesh = 20
};

// Highest numeric value accepted when loading modifier types from files.
inline constexpr int kMaxModifierType = 20;

struct Modifier {
  ModifierType type = ModifierType::Mirror;
  bool enabled = true;
  std::array<float, 4> params{1.0f, 0.0f, 0.0f, 0.0f};
};

// A named, reusable modifier stack kept outside the undoable scene state.
struct ModifierPreset {
  std::string name;
  std::vector<Modifier> stack;
};

enum class MaterialNodeType : int {
  Output = 0,
  Principled = 1,
  Image = 2,
  UVMap = 3,
  Mapping = 4,
  MixColor = 5,
  ColorRamp = 6,
  Math = 7,
  Bump = 8,
  NormalMap = 9
};

inline constexpr int kMaxMaterialNodeType = 9;

// One node in the material graph. Socket indices stay fixed for each type:
// Output in 0 Surface. Principled in 0 Base Color, 1 Metallic, 2 Roughness,
// 3 Emission Color, 4 Emission Strength, 5 Alpha, 6 Normal, 7 Occlusion; out 0 BSDF.
// Image in 0 Vector, out 0 Color and 1 Alpha. UVMap out 0 UV.
// Mapping in 0 Vector, out 0 Vector. MixColor in 0 Fac, 1 A, 2 B; out 0 Color.
// ColorRamp in 0 Fac, 1 Color; out 0 Color. Math in 0 A, 1 B; out 0 Value.
// Bump in 0 Height, 1 Strength; out 0 Normal. NormalMap in 0 Color, 1 Strength; out 0 Normal.
struct MaterialNode {
  int id = 0;
  MaterialNodeType type = MaterialNodeType::Principled;
  float x = 0.0f;
  float y = 0.0f;
  std::array<float, 8> params{0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
  Vec3 colorA{0.8f, 0.8f, 0.8f};
  Vec3 colorB{0.2f, 0.2f, 0.2f};
};

struct MaterialLink {
  int fromNode = -1;
  int fromSocket = 0;
  int toNode = -1;
  int toSocket = 0;
};

// One paintable texture layer. image and maskImage are raw RGBA assets in
// DocumentState::images. blend uses the PaintBlend values from paint.hpp.
struct PaintLayer {
  std::string name;
  int image = -1;
  int maskImage = -1;
  float opacity = 1.0f;
  int blend = 0;
  bool visible = true;
  bool maskInvert = false;
  float maskStrength = 1.0f;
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
  int occlusionImage = -1;
  float normalStrength = 1.0f;
  float occlusionStrength = 1.0f;
  // 0 UV, 1 box, 2 sphere, 3 cylinder, 4 object coordinates.
  int mapMode = 0;
  float scaleU = 1.0f;
  float scaleV = 1.0f;
  float offsetU = 0.0f;
  float offsetV = 0.0f;
  float rotation = 0.0f;
  bool useNodes = false;
  // KHR_materials_unlit: ignora iluminação do viewport.
  bool unlit = false;
  // KHR_materials_pbrSpecularGlossiness: fluxo de trabalho alternativo PBR.
  Vec3 specularColor{1.0f, 1.0f, 1.0f};
  float glossiness = 0.5f;
  std::vector<MaterialNode> nodes;
  std::vector<MaterialLink> links;
  // Phase 6 paint layers. The first layer captures the base color and base
  // image so removing the last layer restores the unpainted material.
  std::vector<PaintLayer> paintLayers;
  int activePaintLayer = -1;
  Vec3 paintBaseColor{0.85f, 0.81f, 0.74f};
  int paintBaseImage = -1;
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

// Um ponto de controle de curva B�zier com al�as (handles) para interpola��o.
struct CurvePoint {
  Vec3 position{0.0f, 0.0f, 0.0f};
  Vec3 handleLeft{0.0f, 0.0f, 0.0f};
  Vec3 handleRight{0.0f, 0.0f, 0.0f};
  bool handleFree = false;  // true permite al�as independentes, false mant�m simetria.
};

// Uma curva B�zier composta por segmentos c�bicos entre pontos de controle.
struct Curve {
  std::vector<CurvePoint> points;
  bool closed = false;
  int renderResolution = 12;  // v�rtices por segmento para renderiza��o.
  int viewportResolution = 6;  // v�rtices por segmento no viewport.
};

struct Bone {
  std::string name;
  Vec3 head{0.0f, 0.0f, 0.0f};
  Vec3 tail{0.0f, 1.0f, 0.0f};
  Vec3 rotation{0.0f, 0.0f, 0.0f};
  Vec3 scale{1.0f, 1.0f, 1.0f};
  int parent = -1;
  bool connected = false;
  // Runtime skinning data for glTF/Blender-compatible imports. These fields
  // are intentionally not part of the old project-file format yet.
  Mat4 bindMatrix = Mat4Identity();
  Mat4 localBindMatrix = Mat4Identity();
  Mat4 inverseBindMatrix = Mat4Identity();
  bool hasSkinMatrices = false;
  Vec3 localPosition{0.0f, 0.0f, 0.0f};
  Quat localRotation{0.0f, 0.0f, 0.0f, 1.0f};
  Vec3 localScale{1.0f, 1.0f, 1.0f};
  int nodeIndex = -1;
};

struct BoneKeyframe {
  int frame = 1;
  Vec3 rotation{0.0f, 0.0f, 0.0f};
  Vec3 position{0.0f, 0.0f, 0.0f};
  Vec3 scale{1.0f, 1.0f, 1.0f};
  Quat rotationQuat{0.0f, 0.0f, 0.0f, 1.0f};
  bool hasQuaternion = false;
};

enum class AnimationPath : uint8_t { Translation, Rotation, Scale, Weights };
enum class AnimationInterpolation : uint8_t { Linear, Step };

struct RigNode {
  std::string name;
  int parent = -1;
  Vec3 translation{0.0f, 0.0f, 0.0f};
  Quat rotation{0.0f, 0.0f, 0.0f, 1.0f};
  Vec3 scale{1.0f, 1.0f, 1.0f};
  int jointIndex = -1;
  int objectIndex = -1;
};

struct AnimationKey {
  int frame = 1;
  Vec3 vector{0.0f, 0.0f, 0.0f};
  Quat quaternion{0.0f, 0.0f, 0.0f, 1.0f};
  std::vector<float> weights;
};

struct AnimationTrack {
  int nodeIndex = -1;
  AnimationPath path = AnimationPath::Translation;
  AnimationInterpolation interpolation = AnimationInterpolation::Linear;
  std::vector<AnimationKey> keys;
};

struct AnimationAction {
  std::string name;
  int frameStart = 1;
  int frameEnd = 120;
  float fps = 24.0f;
  std::vector<AnimationTrack> tracks;
};

struct Armature {
  std::vector<Bone> bones;
  std::vector<std::vector<BoneKeyframe>> animation;
  std::vector<RigNode> nodes;
  std::vector<AnimationAction> actions;
  int activeAction = -1;
  bool poseMode = false;
  int currentFrame = 1;
  int frameStart = 1;
  int frameEnd = 120;
  float fps = 24.0f;
};

struct ArmatureBinding {
  int armatureIndex = -1;
  Mat4 meshBindWorld = Mat4Identity();
  std::vector<int> skinJointOrder;
  std::vector<Mat4> inverseBind;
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
  // Se verdadeiro, este objeto � uma curva B�zier e curve cont�m os dados.
  // Quando false, mesh cont�m a malha poligonal.
  bool isCurve = false;
  Curve curve;
  bool isText = false;
  // Texto do objeto de texto 3D. Vazio para objetos normais.
  std::string textValue;
  float textSize = 1.0f;
  bool isArmature = false;
  Armature armature;
  // Runtime/native bind data; armatureBinding remains the serialized legacy index.
  ArmatureBinding armatureBindingData;
  int armatureBinding = -1;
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

enum class LightType : int { Point = 0, Sun = 1, Spot = 2, Area = 3 };

struct Light {
  std::string name;
  LightType type = LightType::Point;
  Vec3 position{2.0f, 2.5f, 2.0f};
  Vec3 direction{0.0f, -1.0f, 0.0f};  // Direction the light travels.
  Vec3 color{1.0f, 1.0f, 1.0f};
  float intensity = 1.0f;
  float range = 8.0f;
  float spotAngle = 35.0f;  // Half angle in degrees for spot lights.
  float areaSizeX = 1.0f;   // Largura da luz de área (retângulo).
  float areaSizeY = 1.0f;   // Altura da luz de área.
  bool visible = true;
};

struct DocumentState {
  std::vector<Object> objects;
  int active = -1;
  SelectionMode mode = SelectionMode::Object;
  int selectedBone = -1;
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
  // Sculpt strokes store only the vertices they changed instead of a full
  // scene snapshot, keeping undo memory proportional to the stroke.
  bool vertexDelta = false;
  int objectIndex = -1;
  std::vector<int> verts;
  std::vector<Vec3> beforePositions;
  std::vector<Vec3> afterPositions;
  std::vector<float> beforeMask;
  std::vector<float> afterMask;
  bool hasMask = false;
};

struct TransformSession {
  bool active = false;
  int kind = 0;  // 0 move, 1 rotate, 2 scale
  int axis = 0;  // 0 free, 1 X, 2 Y, 3 Z
  float accumX = 0.0f;
  float accumY = 0.0f;
  DocumentState base;
};

enum class PrimitiveType : int { Box = 0, Sphere = 1, Cylinder = 2, Cone = 3, Torus = 4, Plane = 5, Circle = 6, Grid = 7, Icosphere = 8, BezierCurve = 9, Text = 10, Armature = 11 };
enum class ExportFormat : int { Obj = 0, Stl = 1, Glb = 2 };

std::vector<Light> DefaultLights();

// Evaluates the modifier stack. render selects Subdivision render levels for
// exports and other offline renders; the viewport uses the viewport levels.
Mesh EvaluateObject(const Object& object, const std::vector<Object>* scene = nullptr, int depth = 0,
                    bool render = false);
Mesh DeformMeshWithArmature(const Mesh& mesh, const Object& armature, int frame,
                            const Mat4& meshWorld = Mat4Identity(),
                            const Mat4& armatureWorld = Mat4Identity());
Mesh SolidifyMesh(const Mesh& mesh, float thickness);
Mesh TriangulateMesh(const Mesh& mesh);
Mesh MirrorMesh(const Mesh& mesh, int axisMask, bool clip = false);
Mesh BooleanMesh(const Mesh& a, const Mesh& b, int operation);
Mesh BooleanMeshTol(const Mesh& a, const Mesh& b, int operation, float tolerance);
// Exact boolean solver using rational arithmetic on homogeneous coordinates.
Mesh BooleanMeshExact(const Mesh& a, const Mesh& b, int operation, float tolerance);

// Avalia uma curva B�zier e gera uma malha de linhas (linhas de aresta)
// para renderiza��o no viewport. resolution � v�rtices por segmento.
Mesh EvaluateCurve(const Curve& curve, int resolution);

// Converte uma curva B�zier em malha de linhas finas (extrus�o opcional).
Mesh CurveToMesh(const Curve& curve, float thickness = 0.02f);

// Gera uma malha simples de texto 3D usando fonte de traço (stroke).
// O texto � gerado na dire��o X, com espa�amento entre caracteres.
Mesh MakeText(const std::string& text, float size);
Mesh ArrayMesh(const Mesh& mesh, int count, const Vec3& offset);
Mesh CatmullClark(const Mesh& mesh, int levels);
// Same as CatmullClark, but edge crease attributes sharpen the surface and
// keepCorners leaves fully creased vertices in their original position.
Mesh CatmullClarkCreased(const Mesh& mesh, int levels, bool keepCorners);
// Phase 4 modifiers.
Mesh ScrewMesh(const Mesh& input, int axis, int steps, float angleDeg, float screwOffset, bool mergeEnds);
Mesh WireframeMesh(const Mesh& input, float thickness, bool relative);
Mesh DecimateMesh(const Mesh& input, int mode, float ratio, float angleDeg, float maxTriangles);
Mesh ShrinkwrapMesh(const Mesh& input, const Mesh& target, int mode, float offset);
Mesh LatticeMesh(const Mesh& input, const Mesh& lattice);
Mesh CurveModifierMesh(const Mesh& input, const Mesh& path, int mode, float factor, int axis);
Mesh SkinMesh(const Mesh& input, float radius, int smoothIterations);
// Remesh modifier. mode 0 voxels, 1 blocks, 2 voxels with smoothing.
Mesh RemeshModifierMesh(const Mesh& input, int mode, float voxelSize, int smoothIterations);
Mesh BlockRemeshMesh(const Mesh& input, float voxelSize);
Mesh BendOrStretchMesh(const Mesh& input, int mode, int axis, float amount);
// Welds vertices within tolerance. mode 0 keeps the first vertex of each
// cluster, mode 1 moves them to the cluster centroid.
void WeldVerticesMode(Mesh& mesh, float tolerance, int mode);
Camera DefaultSceneCamera();

struct EvalCacheEntry {
  bool valid = false;
  uint64_t epoch = 0;
  uint64_t signature = 0;
  Mesh mesh;
};

struct PaintStrokeState;
struct PaintStrokeDeleter {
  void operator()(PaintStrokeState* state) const;
};
using PaintStrokePtr = std::unique_ptr<PaintStrokeState, PaintStrokeDeleter>;

class Document {
 public:
  Document();
  ~Document();
  Document(const Document&) = delete;
  Document& operator=(const Document&) = delete;
  void NewDocument();
  void SetName(const std::string& newName);

  DocumentState state;
  Camera camera;
  std::string name = "Sem t\u00edtulo";
  std::vector<UndoEntry> undoStack;
  std::vector<UndoEntry> redoStack;
  std::vector<ModifierPreset> modifierPresets;
  TransformSession session;
  bool snapEnabled = false;
  bool proportionalEditing = false;
  float proportionalRadius = 1.0f;
  // Phase 3 precision state.
  Vec3 cursor3D{0.0f, 0.0f, 0.0f};
  int pivotMode = 0;  // 0 median, 1 3D cursor, 2 individual, 3 active, 4 bounding box, 5 object origin
  int snapTargets = 0;  // bit 0 vertex, 1 edge, 2 face, 3 midpoint, 4 increment, 5 rotation
  float snapIncrement = 0.25f;
  float snapRotationDeg = 15.0f;
  int axisLock = 0;  // 0 off, 1 X, 2 Y, 3 Z
  int mirrorAxis = 0;  // 0 off, 1 X, 2 Y, 3 Z
  bool knifeActive = false;
  std::vector<Vec2> knifeScreen;
  std::vector<Vec3> knifeWorld;
  struct LastOperation {
    bool valid = false;
    std::string kind;
    std::string label;
    int paramCount = 0;
    std::array<float, 12> params{0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    DocumentState before;
    uint64_t atRevision = 0;
  };
  LastOperation lastOp;
  bool LastOperationValid() const { return lastOp.valid && lastOp.atRevision == revision; }
  uint64_t revision = 0;
  float viewportWidth = 1.0f;
  float viewportHeight = 1.0f;
  bool sculptMode = false;
  bool paintMode = false;
  int paintDomain = 0;  // 0 texture, 1 vertex per corner, 2 vertex
  bool sculptCursorVisible = false;
  Vec3 sculptCursorWorld{0.0f, 0.0f, 0.0f};
  float sculptCursorRadius = 0.25f;

  Object* ActiveObject();
  const Object* ActiveObject() const;
  const Mesh* EvaluatedMesh(int index) const;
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
  bool ApplyModifier(int index);
  bool SetModifierParam(int index, int param, float value);
  bool SetModifierEnabled(int index, bool enabled);
  bool CopyModifiersToObject(int targetIndex);
  int SaveModifierPreset(const std::string& name);
  bool ApplyModifierPreset(int index);
  bool DeleteModifierPreset(int index);
  int ModifierPresetCount() const { return static_cast<int>(modifierPresets.size()); }
  const ModifierPreset& ModifierPresetAt(int index) const;

  // Hierarchy, collections and materials.
  bool SetObjectParent(int childIndex, int parentIndex);
  // Atualiza o texto e o tamanho de um objeto de texto 3D.
  bool SetObjectText(int objectIndex, const std::string& text, float size);
  int AddBone(int armatureIndex, int parentIndex, const std::string& name);
  bool SetBoneTransform(int armatureIndex, int boneIndex, const Vec3& head, const Vec3& tail,
                        const Vec3& rotationDeg, const Vec3& scale);
  bool SetArmaturePoseMode(int armatureIndex, bool enabled);
  bool SelectBone(int boneIndex);
  bool PickBone(float screenX, float screenY, float thresholdPx, int* outBone) const;
  bool SetCurrentFrame(int frame);
  int CreateArmatureAction(int armatureIndex, const std::string& name);
  bool SetActiveArmatureAction(int armatureIndex, int actionIndex);
  bool InsertBoneKeyframe(int armatureIndex, int boneIndex, int frame);
  bool SetArmatureFrameRange(int armatureIndex, int start, int end, float fps);
  bool BindObjectToArmature(int objectIndex, int armatureIndex);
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
  int AddImageAssetUndo(const std::string& name, const std::string& mime, std::vector<uint8_t> bytes);
  // kind: 0 noise, 1 voronoi, 2 wave, 3 checker, 4 gradient, 5 musgrave, 6 fractal noise.
  int AddProceduralTexture(int kind, int width, int height, int seed, float scale, Vec3 colorA, Vec3 colorB);
  bool SetMaterialNodesEnabled(bool enabled);
  bool SetMaterialGraph(std::vector<MaterialNode> nodes, std::vector<MaterialLink> links);
  bool MaterialResetGraph();
  int MaterialAddNode(MaterialNodeType type, float x, float y);
  bool MaterialRemoveNode(int nodeId);
  bool MaterialUpdateNode(const MaterialNode& node);
  bool MaterialMoveNode(int nodeId, float x, float y);
  bool MaterialAddLink(int fromNode, int fromSocket, int toNode, int toSocket);
  bool MaterialRemoveLink(int linkIndex);

  // Phase 5 UV tools for the active object. All of them record undo.
  int UVAddLayer(const std::string& layerName, bool copyCurrent);
  bool UVRemoveLayer(int index);
  bool UVSetActiveLayer(int index);
  bool UVRenameLayer(int index, const std::string& layerName);
  bool UVUnwrap(int mode);
  bool UVProject(int mode, float scale, int axis);
  bool UVProjectFromView();
  int UVMarkSharpSeams(float angleDeg);
  bool UVClearSeams();
  bool UVPack(float margin, bool allowRotate);
  bool UVStitchSelected();
  bool UVWeldSelected();
  bool UVSetTexelDensity(float pixelsPerUnit, float textureSize);
  bool UVCopyTexelDensity(bool all);
  bool UVTransform(int kind, float value, int axis);
  bool UVAlign(int axis, int mode);
  bool UVDistribute(int axis);
  bool UVMirror(int axis);
  bool UVEditorPick(float u, float v, int mode, int op, float tolerance);
  bool UVEditorBoxSelect(float u0, float v0, float u1, float v1, int mode, int op);
  // Seleção de vértice UV por ponto ou retângulo no espaço UV.
  bool UVEditorPickVertex(float u, float v, int op, float tolerance);
  bool UVEditorBoxSelectVertex(float u0, float v0, float u1, float v1, int op);
  bool UVEditorPickEdge(float u, float v, int op, float tolerance);
  bool UVEditorBoxSelectEdge(float u0, float v0, float u1, float v1, int op);
  bool UVEditorPickIsland(float u, float v, int op);
  // Estatísticas detalhadas de cada ilha UV para "averiguar ilhas".
  struct UvIslandInfo {
    int faceCount = 0;
    float uvArea = 0.0f;
    float area3D = 0.0f;
    float stretch = 0.0f;
    bool overlap = false;
  };
  std::vector<UvIslandInfo> UvIslandStats() const;
  bool ExportUVLayoutToFile(const std::string& path, bool png, int size, float lineWidth, bool transparent);
  // Packed UV editor buffer: header, face tables, UV corners, stretch and
  // selection used by the 2D UV canvas.
  std::vector<uint8_t> BuildUVEditorData() const;

  // Attribute tools for the active object.
  // Phase 3 precision, snapping and history.
  void SetCursor3D(const Vec3& value);
  void SetPivotMode(int mode);
  void SetSnapConfig(int targets, float increment, float rotationDeg);
  void SetAxisLock(int axis);
  void SetMirrorAxis(int axis);
  bool SnapWorldAt(float screenX, float screenY, Vec3* outWorld) const;
  bool HasLastOperation() const { return LastOperationValid(); }
  const LastOperation& LastOp() const { return lastOp; }
  bool AdjustLastOperation(int paramIndex, float value);
  void RecordLastOperation(const std::string& kind, const std::string& label,
                           const std::array<float, 12>& params, int paramCount, const DocumentState& before);

  bool SetSelectedEdgesMark(uint8_t flag, bool enabled);
  bool SetSelectedEdgesCrease(float crease);
  bool SetSelectedEdgesBevelWeight(float weight);
  bool ClearSelectedEdgeMarks();
  int AddActiveVertexGroup(const std::string& name);
  bool AssignSelectionToVertexGroup(int group, float weight);
  bool FillActiveCornerColor(float r, float g, float b, float a);

  // Phase 6 texture and vertex painting, layers and bake for the active object
  // and active material slot. All committed operations record undo.
  bool PaintMode() const { return paintMode; }
  void SetPaintMode(bool on);
  int PaintDomain() const { return paintDomain; }
  void SetPaintDomain(int domain);
  int PaintAddLayer(const std::string& layerName, int size);
  bool PaintRemoveLayer(int index);
  bool PaintSelectLayer(int index);
  bool PaintUpdateLayer(int index, float opacity, int blend, bool visible, bool maskInvert, float maskStrength);
  bool PaintRenameLayer(int index, const std::string& layerName);
  bool PaintMoveLayer(int index, int delta);
  bool PaintSetLayerMask(int index, bool enabled);
  bool PaintBeginStroke(float x, float y, const Vec4& color, float radiusPx, float strength, float hardness, int tool,
                        bool mask);
  bool PaintBeginProjectStroke(float x, float y, int sourceImage, float radiusPx, float strength, float scale,
                               float offsetU, float offsetV, float rotation, bool mask);
  bool PaintContinueStroke(float x, float y);
  bool PaintEndStroke(bool commit);
  void CancelPaintStroke();
  bool PaintFilter(const Vec4& color, float strength, bool mask);
  bool PaintPickColor(float x, float y, Vec4* outColor) const;
  bool PaintVertexFill(const Vec4& color, bool selectedOnly);
  void PaintRefresh();
  int BakeTexture(int kind, int size, const std::string& imageName, int samples = 24);

  // Evaluated mesh cache.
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
  bool SetLightAreaSize(int index, float sizeX, float sizeY);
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
  bool LoopCutSelectedEx(int cuts, float slide, bool selectRing);

  // Phase 3 mesh operations.
  bool ExtrudeAlong(float dx, float dy, float dz, float normalScale, bool individual);
  bool InsetDepth(float amount, float depth, bool region);
  bool BevelEx(float width, int segments, float profile, float percent, float angleLimitDeg);
  bool SpinEx(float ax, float ay, float az, float angleDeg, int steps, bool duplicate, bool mergeEnds);
  bool BisectPlane(const Vec3& point, const Vec3& normal, bool fill, int keepSide);
  bool BisectScreenEx(float x0, float y0, float x1, float y1, bool fill, int keepSide);
  bool SlideSelectionOp(float factor);
  bool GridFill();
  bool BridgeLoops(int segments, bool twist);
  bool BridgeFacesEx(int segments, bool twist);
  bool VertexTransform(int op, int axis, float factor);
  bool Rip(float dx, float dy, float dz, float factor, bool fill);
  bool SplitSelection();
  bool SplitByEdgeOp();
  bool WeldSelection(bool toCenter);
  bool RemoveDoublesInSelection(float tolerance);
  bool RemoveDegenerate(float tolerance);
  bool SelectSimilarOp(int criterion, float threshold);
  bool SelectBoundaryOp();
  bool SelectNonManifoldOp();
  bool SelectBySides(int sides);
  bool SelectShortestPathOp();
  void KnifeBegin(float screenX, float screenY);
  void KnifeAddPoint(float screenX, float screenY);
  bool KnifeFinish();
  void KnifeCancel();
  bool KnifeProjectObject(int cutterIndex);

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
                         int symmetryMask = 1, float pressure = 1.0f, float tiltX = 0.0f, float tiltY = 0.0f);
  bool SculptStroke(float x, float y, int brush, float radiusPx, float strength, bool subtract,
                    int symmetryMask = 1, float pressure = 1.0f, float tiltX = 0.0f, float tiltY = 0.0f);
  bool EndSculptStroke(bool commit);
  bool SculptRemesh(float voxelSize);
  bool SculptSubdivide();
  bool SculptInvertMask();
  bool SculptClearMask();
  void SetSculptDynamicTopology(bool enabled, float detail = 0.5f);
  bool SculptDynamicTopology() const { return sculptDynamicTopology; }
  float SculptDynamicDetail() const { return sculptDynamicDetail; }
  bool MultiresSubdivide();
  bool MultiresStep(int delta);
  int MultiresLevel() const { return multiresObject == state.active ? multiresLevel : 0; }
  int MultiresLevelCount() const { return multiresObject == state.active ? static_cast<int>(multiresLevels.size()) : 0; }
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
  int SculptAccelBuilds() const { return sculptAccelBuilds; }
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
  // Surface group record: kSurfaceGroupInts ints followed by kSurfaceGroupFloats floats.
  // Ints: indexOffset, indexCount, baseImage, normalImage, occlusionImage, mrImage, object, mapMode, unlit.
  // Floats: scaleU, scaleV, offsetU, offsetV, rotationRadians, normalStrength, occlusionStrength.
  static constexpr int kSurfaceGroupInts = 9;
  static constexpr int kSurfaceGroupFloats = 7;
  static constexpr int kSurfaceGroupStrideInts = kSurfaceGroupInts + kSurfaceGroupFloats;
  struct SurfaceGroup {
    uint32_t indexOffset = 0;
    uint32_t indexCount = 0;
    int baseImage = -1;
    int normalImage = -1;
    int occlusionImage = -1;
    int mrImage = -1;
    int object = -1;
    int mapMode = 0;
    int unlit = 0;
    float scaleU = 1.0f;
    float scaleV = 1.0f;
    float offsetU = 0.0f;
    float offsetV = 0.0f;
    float rotation = 0.0f;
    float normalStrength = 1.0f;
    float occlusionStrength = 1.0f;
  };
  std::vector<uint32_t> surfaceIndices;
  std::vector<float> surfaceVertices;
  std::vector<SurfaceGroup> surfaceGroups;
  std::vector<float> lineVertices;
  std::vector<float> pointVertices;
  std::vector<float> overlayVertices;
  // Solid armature wedges use a separate triangle stream; lineVertices remains
  // reserved for wireframe and selection overlays.
  std::vector<float> boneVertices;
  // Sculpt fast path: surface vertices bound one to one with mesh vertices and
  // dirty/sparse updates reported as byte ranges into surfaceVertices.
  std::vector<int> sculptSlotOfVertex;
  // CSR list of surface vertex slots for every mesh vertex when the active
  // object uses the fast sculpt path. Supports UVs, colors and material slots.
  std::vector<int> sculptSlotStart;
  std::vector<int> sculptSlotIndices;
  // Previous mask weight per mesh vertex used to update mask tint in place.
  std::vector<float> sculptPrevMask;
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
  Vec3 PivotLocal(const Object& object, const Mesh& mesh) const;
  void ApplyMirrorCounterparts(const Object& object, Mesh& mesh, const std::vector<int>& selected,
                               int kind, const Vec3& delta, float angle, const Vec3& axis, float factor,
                               int scaleAxis, const Vec3& pivot);
  bool ResolveKnifeWorld(float screenX, float screenY, Vec3* outWorld) const;
  bool ExecuteLastOperation();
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
                      int symmetryMask);
  void UpdateSculptGrab(float x, float y, int symmetryMask);
  void PushSculptDelta(int objectIndex, const std::string& label);
  void ResetMultiresCache();
  void ClearSculptStroke();
  void RefreshSculptSurface(const std::vector<int>& movedVerts);
  void DeactivateSculptSurface();
  bool SculptAccelCurrent(const Object& object, int objectIndex) const;
  void EnsureSculptAccel(const Object& object, int objectIndex) const;
  void CaptureSculptStrokeBase(const std::vector<int>& verts);
  bool sculptStrokeActive = false;
  bool sculptStrokeChanged = false;
  bool sculptTopologyChanged = false;
  std::vector<int> sculptStrokeTouched;
  mutable uint64_t evalEpoch = 1;
  mutable std::vector<EvalCacheEntry> evalCache;
  mutable size_t memoryBudget = 0;
  DocumentState sculptBase;
  std::vector<Vec3> sculptStrokeBasePositions;
  std::vector<float> sculptStrokeBaseMask;
  std::vector<uint32_t> sculptBaseStamp;
  uint32_t sculptBaseGeneration = 0;
  bool sculptStrokeHasMask = false;
  bool sculptDynamicTopology = false;
  float sculptDynamicDetail = 0.5f;
  float sculptPressure = 1.0f;
  float sculptTiltX = 0.0f;
  float sculptTiltY = 0.0f;
  int sculptSymmetryMask = 1;
  std::vector<Mesh> multiresLevels;
  int multiresLevel = 0;
  int multiresObject = -1;
  struct PickCache {
    uint64_t revision = 0;
    int object = -1;
    size_t verts = 0;
    size_t faces = 0;
    SculptAccel accel;
  };
  mutable std::vector<PickCache> pickCaches;
  void ResetPaintState();
  PaintStrokePtr paintStroke;
  bool sculptGrab = false;
  Vec3 sculptGrabAnchor{0.0f, 0.0f, 0.0f};
  Vec3 sculptGrabWorldAnchor{0.0f, 0.0f, 0.0f};
  float sculptGrabRadius = 0.1f;
  float sculptGrabWorldPerPixel = 0.001f;
  float sculptGrabDownX = 0.0f;
  float sculptGrabDownY = 0.0f;
  std::vector<int> sculptGrabTouched;
  mutable SculptAccel sculptAccel;
  mutable bool sculptAccelReady = false;
  mutable int sculptAccelObject = -1;
  mutable int sculptAccelVertexCount = -1;
  mutable int sculptAccelFaceCount = -1;
  mutable int sculptAccelBuilds = 0;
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
  mutable bool dimsCached = false;
  mutable uint64_t dimsRevision = 0;
  mutable int dimsActive = -2;
  mutable size_t dimsVerts = 0;
  mutable size_t dimsFaces = 0;
  mutable Vec3 dimsCache{0.0f, 0.0f, 0.0f};
};

}  // namespace caligo
