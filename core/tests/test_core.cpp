#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "caligo/material.hpp"
#include "caligo/paint.hpp"
#include "caligo/scene.hpp"
#include "caligo/uv.hpp"

using namespace caligo;

namespace {

int gChecks = 0;
int gFailures = 0;

void Check(bool condition, const char* message) {
  gChecks++;
  if (!condition) {
    gFailures++;
    std::printf("FAIL: %s\n", message);
  }
}

bool Near(float a, float b, float eps = 1.0e-4f) { return std::fabs(a - b) <= eps; }

bool IsClosedManifold(const Mesh& mesh) {
  const Topology t = BuildTopology(mesh);
  for (const auto& faces : t.edgeFaces) {
    if (faces.size() != 2) return false;
  }
  return true;
}

struct WorldBounds {
  Vec3 mn{0.0f, 0.0f, 0.0f};
  Vec3 mx{0.0f, 0.0f, 0.0f};
  bool valid = false;
};

WorldBounds ComputeWorldBounds(const Document& doc, size_t fromIndex) {
  WorldBounds out;
  for (size_t i = fromIndex; i < doc.state.objects.size(); ++i) {
    const Object& o = doc.state.objects[i];
    const Mat4 world = ObjectWorldMatrix(o, doc.state.objects);
    for (const Vec3& p : o.mesh.positions) {
      const Vec4 wp = Mat4MulVec4(world, {p.x, p.y, p.z, 1.0f});
      const Vec3 v{wp.x, wp.y, wp.z};
      if (!out.valid) {
        out.mn = v;
        out.mx = v;
        out.valid = true;
      } else {
        out.mn = MinVec(out.mn, v);
        out.mx = MaxVec(out.mx, v);
      }
    }
  }
  return out;
}

void Project(const Document& doc, const Vec3& world, float* sx, float* sy) {
  const Mat4 vp = Mat4Multiply(doc.ProjMatrix(), doc.ViewMatrix());
  const Vec4 clip = Mat4MulVec4(vp, {world.x, world.y, world.z, 1.0f});
  const float nx = clip.x / clip.w;
  const float ny = clip.y / clip.w;
  *sx = (nx * 0.5f + 0.5f) * doc.viewportWidth;
  *sy = (1.0f - (ny * 0.5f + 0.5f)) * doc.viewportHeight;
}

void TestPrimitives() {
  const Mesh box = MakeBox();
  Check(box.VertexCount() == 8 && box.FaceCount() == 6, "box counts");
  const Topology boxTopo = BuildTopology(box);
  Check(boxTopo.edges.size() == 12, "box edges");
  Check(IsClosedManifold(box), "box closed manifold");
  int tris = 0;
  for (int f = 0; f < box.FaceCount(); ++f) tris += static_cast<int>(TriangulateFace(box, f).size());
  Check(tris == 12, "box triangulates to 12 triangles");
  const Vec3 center = FaceCentroid(box, 4);
  for (int f = 0; f < box.FaceCount(); ++f) {
    const Vec3 n = FaceNormal(box, f);
    const Vec3 c = FaceCentroid(box, f);
    Check(Dot(n, c - Vec3{0.0f, 0.5f, 0.0f}) > 0.0f, "box normals point outward");
  }
  (void)center;

  const Mesh sphere = MakeSphere(0.5f, 24, 12);
  Check(sphere.VertexCount() == 2 + 11 * 24, "sphere vertex count");
  Check(IsClosedManifold(sphere), "sphere closed manifold");
  Check(Dot(FaceNormal(sphere, 0), FaceCentroid(sphere, 0) - Vec3{0.0f, 0.5f, 0.0f}) > 0.0f, "sphere top normal outward");

  const Mesh cylinder = MakeCylinder(0.5f, 1.0f, 16);
  Check(cylinder.FaceCount() == 18, "cylinder faces");
  Check(IsClosedManifold(cylinder), "cylinder closed manifold");
  Check(Dot(FaceNormal(cylinder, 0), FaceCentroid(cylinder, 0) - Vec3{0.0f, 0.5f, 0.0f}) > 0.0f, "cylinder side outward");

  const Mesh cone = MakeCone(0.5f, 1.0f, 16);
  Check(cone.FaceCount() == 17, "cone faces");
  Check(IsClosedManifold(cone), "cone closed manifold");

  const Mesh torus = MakeTorus(0.35f, 0.15f, 24, 12);
  Check(torus.FaceCount() == 24 * 12, "torus faces");
  Check(IsClosedManifold(torus), "torus closed manifold");

  const Mesh plane = MakePlane();
  Check(plane.VertexCount() == 4 && plane.FaceCount() == 1, "plane counts");
  Check(FaceNormal(plane, 0).y > 0.99f, "plane normal up");
}

void TestFaceOperations() {
  {
    Mesh mesh = MakeBox();
    Selection sel;
    sel.Resize(mesh);
    sel.faces[4] = 1;  // top
    Check(ExtrudeFaces(mesh, sel, 0.5f), "extrude face ok");
    Check(mesh.VertexCount() == 12, "extrude adds 4 verts");
    Check(mesh.FaceCount() == 10, "extrude adds 4 side faces");
    Check(IsClosedManifold(mesh), "extruded box closed manifold");
    Check(Near(MeshBounds(mesh).max.y, 1.5f), "extruded height");
    Check(sel.faces[4] == 1, "extrude selects new top");
  }
  {
    Mesh mesh = MakeBox();
    Selection sel;
    sel.Resize(mesh);
    sel.faces[4] = 1;
    Check(InsetFaces(mesh, sel, 0.15f), "inset ok");
    Check(mesh.VertexCount() == 12, "inset adds 4 verts");
    Check(mesh.FaceCount() == 10, "inset adds 4 ring faces");
    Check(IsClosedManifold(mesh), "inset closed manifold");
  }
  {
    Mesh mesh = MakeBox();
    Selection sel;
    sel.Resize(mesh);
    sel.faces[4] = 1;
    Check(SubdivideSelectedFaces(mesh, sel), "subdivide ok");
    Check(mesh.VertexCount() == 13, "subdivide adds 4 edge mids + center");
    Check(mesh.FaceCount() == 9, "subdivide turns 1 quad into 4");
    Check(sel.FaceCount() == 4, "subdivide selects 4 faces");
  }
  {
    Mesh mesh = MakeBox();
    Selection sel;
    sel.Resize(mesh);
    sel.faces[0] = 1;
    sel.faces[4] = 1;
    Check(DissolveSelectedFaces(mesh, sel), "dissolve ok");
    Check(mesh.FaceCount() == 5, "dissolve merges two faces");
    int ngons = 0;
    for (const Face& f : mesh.faces) {
      if (f.v.size() == 6) ngons++;
    }
    Check(ngons == 1, "dissolve creates one 6-gon");
    Check(IsClosedManifold(mesh), "dissolved cube closed manifold");
  }
  {
    Mesh mesh = MakeBox();
    Selection sel;
    sel.Resize(mesh);
    sel.faces[4] = 1;
    Check(DuplicateSelectedFaces(mesh, sel), "duplicate face ok");
    Check(mesh.FaceCount() == 7, "duplicate adds face");
    Check(sel.FaceCount() == 1 && sel.faces[6] == 1, "duplicate selects new face");
  }
}

void TestEdgeOperations() {
  {
    Mesh mesh = MakeBox();
    const Topology t = BuildTopology(mesh);
    Selection sel;
    sel.Resize(mesh);
    sel.edges.insert(EdgeKey(t.edges[0].a, t.edges[0].b));
    Check(ExtrudeEdges(mesh, sel, 0.3f), "extrude edge ok");
    Check(mesh.FaceCount() == 7, "extrude edge adds quad");
    Check(mesh.VertexCount() == 10, "extrude edge adds 2 verts");
  }
  {
    Mesh mesh = MakeBox();
    const Topology t = BuildTopology(mesh);
    Selection sel;
    sel.Resize(mesh);
    const uint64_t key = EdgeKey(t.edges[0].a, t.edges[0].b);
    Check(LoopCutAtEdge(mesh, sel, key, 0.5f), "loop cut ok");
    Check(mesh.VertexCount() == 12, "loop cut adds 4 verts");
    Check(mesh.FaceCount() == 10, "loop cut splits 4 quads");
    Check(IsClosedManifold(mesh), "loop cut closed manifold");
    Check(sel.EdgeCount() == 4, "loop cut selects 4 new edges");
  }
  {
    Mesh mesh = MakeBox();
    Selection sel;
    sel.Resize(mesh);
    Check(BevelAllEdges(mesh, sel, 0.12f), "bevel ok");
    Check(mesh.VertexCount() == 24, "bevel cube has 24 verts");
    Check(mesh.FaceCount() == 26, "bevel cube has 26 faces");
    Check(IsClosedManifold(mesh), "bevel cube closed manifold");
    Check(mesh.FaceCount() == 26, "bevel cube face count");
  }
}

void TestMergeDelete() {
  {
    Mesh mesh = MakeBox();
    Selection sel;
    sel.Resize(mesh);
    sel.faces[4] = 1;
    int merged = -1;
    Check(MergeSelected(mesh, sel, SelectionMode::Face, &merged), "merge face verts");
    Check(mesh.VertexCount() == 5, "merge collapses 4 verts into 1");
    Check(mesh.FaceCount() == 5, "merge removes top face");
  }
  {
    Mesh mesh = MakeBox();
    Selection sel;
    sel.Resize(mesh);
    sel.faces[0] = 1;
    Check(DeleteSelected(mesh, sel, SelectionMode::Face), "delete face");
    Check(mesh.FaceCount() == 5, "delete face count");
    Check(mesh.VertexCount() == 8, "delete face keeps verts used elsewhere");
  }
  {
    Mesh mesh = MakeBox();
    Selection sel;
    sel.Resize(mesh);
    sel.verts[0] = 1;
    sel.verts[1] = 1;
    int merged = -1;
    Check(MergeSelected(mesh, sel, SelectionMode::Vertex, &merged), "merge two verts");
    Check(mesh.VertexCount() == 7, "merge verts count");
  }
}

void TestDocumentFlow() {
  Document doc;
  doc.viewportWidth = 1000.0f;
  doc.viewportHeight = 800.0f;
  Check(doc.state.objects.size() == 1 && doc.state.active == 0, "new doc has one cube");
  Check(doc.state.mode == SelectionMode::Object, "new doc starts in object mode");
  doc.SetMode(SelectionMode::Face);

  // Face pick at center hits the cube.
  Check(doc.Pick(500.0f, 400.0f, 0, 24.0f), "center pick selects face");
  Check(doc.state.sel.FaceCount() == 1, "one face selected");

  // Extrude and undo/redo.
  const int facesBefore = doc.state.objects[0].mesh.FaceCount();
  Check(doc.Extrude(0.3f), "document extrude");
  Check(doc.state.objects[0].mesh.FaceCount() == facesBefore + 4, "extrude adds 4 faces");
  Check(doc.CanUndo() && doc.UndoLabel() == "Extrudar", "undo label");
  Check(doc.Undo(), "undo");
  Check(doc.state.objects[0].mesh.FaceCount() == facesBefore, "undo restores faces");
  Check(doc.Redo(), "redo");
  Check(doc.state.objects[0].mesh.FaceCount() == facesBefore + 4, "redo restores extrusion");

  // Mode conversion.
  doc.SetMode(SelectionMode::Vertex);
  Check(doc.state.mode == SelectionMode::Vertex, "mode vertex");
  Check(doc.SelectionElementCount() > 0, "selection converts to vertices");
  doc.SetMode(SelectionMode::Face);
  doc.SetMode(SelectionMode::Object);
  Check(doc.state.sel.Empty(), "object mode clears mesh selection");

  // Object transform via numeric API.
  Check(doc.ApplyTransform(0, 1, 1.0f), "object move x");
  Check(Near(doc.state.objects[0].position.x, 1.0f), "object moved x");
  Check(doc.ApplyTransform(2, 0, 2.0f), "object uniform scale");
  Check(Near(doc.state.objects[0].scale.x, 2.0f), "object scaled");

  // Add primitive and delete.
  const int idx = doc.AddPrimitive(static_cast<int>(PrimitiveType::Sphere));
  Check(idx == 1 && doc.state.objects.size() == 2, "add sphere");
  doc.SelectObject(0);
  doc.DeleteActiveObject();
  Check(doc.state.objects.size() == 1, "delete object");
  Check(doc.Undo(), "undo delete object");
  Check(doc.state.objects.size() == 2, "undo restores object");

  // Modifiers.
  doc.SelectObject(0);
  Check(doc.AddModifier(static_cast<int>(ModifierType::Array)), "add array modifier");
  Check(doc.state.objects[0].modifiers.size() == 1, "modifier stored");
  const Mesh eval = EvaluateObject(doc.state.objects[0]);
  Check(eval.FaceCount() >= doc.state.objects[0].mesh.FaceCount() * 2, "array evaluates copies");
  Check(doc.RemoveModifier(0), "remove modifier");
}

void TestPickingAndLoopCut() {
  Document doc;
  doc.viewportWidth = 900.0f;
  doc.viewportHeight = 700.0f;
  doc.camera.target = {0.0f, 0.5f, 0.0f};
  doc.camera.distance = 4.0f;

  // Vertex pick on cube corner.
  doc.SetMode(SelectionMode::Vertex);
  float sx = 0.0f;
  float sy = 0.0f;
  const Object& obj = doc.state.objects[0];
  Project(doc, TransformPoint(obj.position, obj.rotation, obj.scale, obj.mesh.positions[7]), &sx, &sy);
  Check(doc.Pick(sx, sy, 0, 30.0f), "vertex pick");
  Check(doc.state.sel.VertexCount() == 1, "one vertex selected");

  // Edge pick at edge midpoint.
  doc.SetMode(SelectionMode::Edge);
  doc.ClearSelection();
  const Vec3 a = obj.mesh.positions[6];
  const Vec3 b = obj.mesh.positions[7];
  Project(doc, (a + b) * 0.5f, &sx, &sy);
  Check(doc.Pick(sx, sy, 0, 20.0f), "edge pick");
  Check(doc.state.sel.EdgeCount() == 1, "one edge selected");
  Check(doc.LoopCutSelected(0.5f), "loop cut selected edge");
  Check(doc.state.objects[0].mesh.FaceCount() == 10, "loop cut via document");

  // Object pick.
  doc.SetMode(SelectionMode::Object);
  Check(doc.Pick(450.0f, 350.0f, 0, 24.0f), "object pick at center");
  Check(doc.state.active == 0, "active object");

  // Box select vertices.
  doc.SetMode(SelectionMode::Vertex);
  Check(doc.BoxSelect(0.0f, 0.0f, 900.0f, 700.0f, 0), "box select all vertices");
  Check(doc.state.sel.VertexCount() == 12, "box select selects every vertex");

  // Transform via drag session on selected verts.
  Check(doc.BeginTransform(0, 1), "begin move");
  doc.DragTransform(50.0f, 0.0f);
  doc.EndTransform(true);
  Check(doc.UndoLabel() == "Mover", "drag move undo label");
  Check(doc.Undo(), "undo move");
  Check(doc.state.objects[0].mesh.VertexCount() == 12, "undo move keeps geometry");
}

void TestIO() {
  Document doc;
  doc.viewportWidth = 800.0f;
  doc.viewportHeight = 600.0f;
  doc.AddPrimitive(static_cast<int>(PrimitiveType::Cylinder));
  doc.state.objects[0].modifiers.push_back({ModifierType::Array, true, {2.0f, 0.0f, 0.0f, 0.0f}});
  doc.name = "Teste de Projeto";
  const std::string base = "/tmp/caligo_modeler_test";
  Check(doc.SaveProject(base + ".caligo"), "save project");

  Document loaded;
  loaded.viewportWidth = 800.0f;
  loaded.viewportHeight = 600.0f;
  Check(loaded.LoadProject(base + ".caligo"), "load project");
  Check(loaded.name == "Teste de Projeto", "project name roundtrip");
  Check(loaded.state.objects.size() == 2, "project objects roundtrip");
  Check(loaded.state.objects[0].mesh.VertexCount() == doc.state.objects[0].mesh.VertexCount(), "project verts roundtrip");
  Check(loaded.state.objects[0].mesh.FaceCount() == doc.state.objects[0].mesh.FaceCount(), "project faces roundtrip");
  Check(loaded.state.objects[0].modifiers.size() == 1, "project modifiers roundtrip");

  Check(doc.ExportModel(base + ".obj", 0), "export obj");
  Check(doc.ExportModel(base + ".stl", 1), "export stl");
  Check(doc.ExportModel(base + ".glb", 2), "export glb");

  {
    std::ifstream in(base + ".glb", std::ios::binary);
    char magic[4] = {};
    in.read(magic, 4);
    Check(std::memcmp(magic, "glTF", 4) == 0, "glb magic");
  }
  {
    std::ifstream in(base + ".stl", std::ios::binary);
    char header[80] = {};
    uint32_t count = 0;
    in.read(header, 80);
    in.read(reinterpret_cast<char*>(&count), 4);
    Check(count > 0, "stl has triangles");
  }

  Document importedObj;
  importedObj.viewportWidth = 800.0f;
  importedObj.viewportHeight = 600.0f;
  Check(importedObj.ImportModel(base + ".obj", 0), "import obj");
  Check(importedObj.state.objects.size() >= 1, "obj imported object");
  Check(importedObj.state.objects.back().mesh.FaceCount() > 0, "obj imported faces");
  {
    const WorldBounds bounds = ComputeWorldBounds(importedObj, 1);
    const Vec3 size = bounds.mx - bounds.mn;
    const float maxDim = std::max(size.x, std::max(size.y, size.z));
    Check(bounds.valid && std::fabs(maxDim - 2.0f) < 1.0e-3f, "obj import normalized to 2 units");
    Check(std::fabs(bounds.mn.y) < 1.0e-3f, "obj import rests on the grid");
    Check(std::fabs((bounds.mn.x + bounds.mx.x) * 0.5f) < 1.0e-3f &&
              std::fabs((bounds.mn.z + bounds.mx.z) * 0.5f) < 1.0e-3f,
          "obj import centered on xz");
  }

  Document importedStl;
  importedStl.viewportWidth = 800.0f;
  importedStl.viewportHeight = 600.0f;
  Check(importedStl.ImportModel(base + ".stl", 1), "import stl");
  Check(importedStl.state.objects.back().mesh.FaceCount() > 0, "stl imported faces");
  {
    const WorldBounds bounds = ComputeWorldBounds(importedStl, 1);
    const Vec3 size = bounds.mx - bounds.mn;
    const float maxDim = std::max(size.x, std::max(size.y, size.z));
    Check(bounds.valid && std::fabs(maxDim - 2.0f) < 1.0e-2f, "stl import normalized to 2 units");
  }
}

void TestRenderDataAndJson() {
  Document doc;
  doc.viewportWidth = 800.0f;
  doc.viewportHeight = 600.0f;
  doc.BuildSurface();
  Check(!doc.surfaceVertices.empty(), "surface vertices generated");
  Check(doc.surfaceVertices.size() % Document::kSurfaceFloats == 0, "surface stride 11");
  Check(!doc.surfaceIndices.empty() && doc.surfaceIndices.size() % 3 == 0, "surface indices triangles");
  doc.BuildLines();
  Check(!doc.lineVertices.empty() && doc.lineVertices.size() % 14 == 0, "line data generated");
  doc.SetMode(SelectionMode::Vertex);
  doc.BuildPoints();
  Check(doc.pointVertices.size() == 8 * 8, "point data 8 floats per vertex");
  const std::string json = doc.SceneJson();
  Check(json.find("\"objects\"") != std::string::npos, "scene json has objects");
  Check(json.find("\"stats\"") != std::string::npos, "scene json has stats");
  Check(json.find("\"name\":\"Cubo\"") != std::string::npos, "scene json cube name");
}

void TestCurvesAndTextPhase8() {
  Document doc;
  doc.viewportWidth = 800.0f;
  doc.viewportHeight = 600.0f;

  const int curveIndex = doc.AddPrimitive(static_cast<int>(PrimitiveType::BezierCurve));
  Check(curveIndex >= 0, "add bezier curve");
  Check(doc.state.objects[static_cast<size_t>(curveIndex)].isCurve, "bezier object keeps curve type");
  Check(doc.state.objects[static_cast<size_t>(curveIndex)].curve.points.size() == 3,
        "bezier has control points");
  const size_t baseSurfaceIndices = doc.surfaceIndices.size();
  doc.BuildSurface();
  const size_t surfaceWithCurve = doc.surfaceIndices.size();
  Check(surfaceWithCurve > 0, "base object still has surface triangles");
  doc.BuildLines();
  Check(doc.lineVertices.size() >= 2 * 7, "curve is visible as viewport lines");
  Check(surfaceWithCurve >= baseSurfaceIndices, "curve does not remove existing surfaces");
  const std::string curveJson = doc.SceneJson();
  Check(curveJson.find("\"isCurve\":true") != std::string::npos, "curve appears in scene json");

  const int textIndex = doc.AddPrimitive(static_cast<int>(PrimitiveType::Text));
  Check(textIndex >= 0, "add 3d text");
  Check(doc.state.objects[static_cast<size_t>(textIndex)].isText, "text object keeps text type");
  Check(doc.SetObjectText(textIndex, "Caligo", 2.0f), "edit 3d text");
  const Object& text = doc.state.objects[static_cast<size_t>(textIndex)];
  Check(text.textValue == "Caligo" && Near(text.textSize, 2.0f), "text properties update");
  Check(text.mesh.VertexCount() > 0 && text.mesh.FaceCount() > 0, "text geometry rebuilds");
  const Aabb textBounds = MeshBounds(text.mesh);
  Check(textBounds.valid && textBounds.max.z - textBounds.min.z > 0.02f,
        "text geometry has nonzero 3d depth");
  Check(IsClosedManifold(text.mesh), "text stroke solids are closed manifolds");
  Check(doc.SetObjectText(textIndex, "caligo 123", 2.0f), "lowercase 3d text remains editable");
  Check(doc.state.objects[static_cast<size_t>(textIndex)].mesh.VertexCount() > 0,
        "lowercase and numeric text generates geometry");
  doc.SelectObject(textIndex);
  doc.BuildSurface();
  Check(doc.surfaceIndices.size() > surfaceWithCurve, "text creates solid surface triangles");
  doc.BuildLines();
  Check(doc.lineVertices.size() >= 2 * 7, "text is visible as viewport lines");
  Check(doc.SetObjectText(textIndex, "", 1.5f), "empty text remains editable");
  Check(doc.state.objects[static_cast<size_t>(textIndex)].isText, "empty text keeps text type");

  const std::string path = "/tmp/caligo_modeler_phase8_roundtrip.caligo";
  Check(doc.SaveProject(path), "save curve and text project");
  Document loaded;
  Check(loaded.LoadProject(path), "load curve and text project");
  Check(loaded.state.objects.size() == doc.state.objects.size(), "curve and text object count roundtrip");
  const Object& loadedCurve = loaded.state.objects[static_cast<size_t>(curveIndex)];
  const Object& loadedText = loaded.state.objects[static_cast<size_t>(textIndex)];
  Check(loadedCurve.isCurve && loadedCurve.curve.points.size() == 3, "curve points roundtrip");
  Check(loadedText.isText && loadedText.textValue.empty() && Near(loadedText.textSize, 1.5f),
        "text properties roundtrip");
  const std::string loadedJson = loaded.SceneJson();
  Check(loadedJson.find("\"isText\":true") != std::string::npos, "text appears in scene json");
  std::remove(path.c_str());
}

void TestArmaturePhase9Foundation() {
  Document doc;
  doc.viewportWidth = 800.0f;
  doc.viewportHeight = 600.0f;
  const int armatureIndex = doc.AddPrimitive(static_cast<int>(PrimitiveType::Armature));
  Check(armatureIndex >= 0, "add armature");
  const Object& armature = doc.state.objects[static_cast<size_t>(armatureIndex)];
  Check(armature.isArmature && armature.armature.bones.size() == 1, "armature has root bone");
  Check(armature.armature.bones[0].name == "Osso", "root bone has name");
  Check(doc.SelectBone(0), "select root bone");
  Check(doc.state.selectedBone == 0, "selected bone is stored");
  doc.SetMode(SelectionMode::Armature);
  Check(doc.state.mode == SelectionMode::Armature, "armature mode is stored");
  const int childIndex = doc.AddBone(armatureIndex, 0, "Braco");
  Check(childIndex == 1, "extrude child bone");
  Check(doc.state.objects[static_cast<size_t>(armatureIndex)].armature.bones[1].parent == 0,
        "child bone keeps parent");
  Check(doc.state.objects[static_cast<size_t>(armatureIndex)].armature.bones[1].connected,
        "child bone is connected");
  Check(doc.SetArmaturePoseMode(armatureIndex, true), "enter pose mode");
  Check(doc.state.objects[static_cast<size_t>(armatureIndex)].armature.poseMode, "pose mode stored");
  doc.BuildLines();
  Check(doc.lineVertices.size() == 2 * 24 * 7, "armature bones draw connected outlines");
  Check(doc.boneVertices.size() == 2 * 24 * 7, "armature bones have filled octahedral geometry");
  const Bone& root = doc.state.objects[static_cast<size_t>(armatureIndex)].armature.bones[0];
  const Vec3 rootAxis = root.tail - root.head;
  const Vec3 rootDirection = Normalize(rootAxis);
  Vec3 rootSide = Cross(rootDirection, {0.0f, 1.0f, 0.0f});
  if (LengthSq(rootSide) < 1.0e-6f) rootSide = Cross(rootDirection, {1.0f, 0.0f, 0.0f});
  rootSide = Normalize(rootSide) * (Length(rootAxis) * 0.09f);
  const Vec3 shoulder = root.head + rootAxis * 0.28f + rootSide;
  const Vec4 clip = Mat4MulVec4(Mat4Multiply(doc.ProjMatrix(), doc.ViewMatrix()),
                                {shoulder.x, shoulder.y, shoulder.z, 1.0f});
  const float pickX = (clip.x / clip.w * 0.5f + 0.5f) * doc.viewportWidth;
  const float pickY = (1.0f - (clip.y / clip.w * 0.5f + 0.5f)) * doc.viewportHeight;
  int pickedBone = -1;
  Check(doc.PickBone(pickX, pickY, 1.0f, &pickedBone) && pickedBone == 0,
        "bone body hit-test matches rendered shoulder width");
  doc.FrameSelection();
  Check(doc.camera.distance > 0.0f, "armature can be framed");
  const std::string path = "/tmp/caligo_modeler_armature_roundtrip.caligo";
  Check(doc.SaveProject(path), "save armature project");
  Document loaded;
  Check(loaded.LoadProject(path), "load armature project");
  const Object& loadedArmature = loaded.state.objects[static_cast<size_t>(armatureIndex)];
  Check(loadedArmature.isArmature && loadedArmature.armature.bones.size() == 2,
        "armature bones roundtrip");
  Check(loadedArmature.armature.poseMode && loadedArmature.armature.bones[1].parent == 0,
        "armature pose and hierarchy roundtrip");
  Check(loaded.SceneJson().find("\"isArmature\":true") != std::string::npos,
        "armature appears in scene json");
  doc.SelectObject(0);
  doc.BuildLines();
  Check(doc.boneVertices.empty(), "non-armature active object clears bone geometry");
  std::remove(path.c_str());
}

void TestArmatureWeightsAndAnimation() {
  Document doc;
  const int armatureIndex = doc.AddPrimitive(static_cast<int>(PrimitiveType::Armature));
  const int meshIndex = doc.AddPrimitive(static_cast<int>(PrimitiveType::Box));
  Check(doc.BindObjectToArmature(meshIndex, armatureIndex), "bind mesh to armature");
  Check(doc.state.objects[static_cast<size_t>(meshIndex)].mesh.vertexGroups.size() == 1,
        "binding creates bone weight group");
  Check(doc.state.objects[static_cast<size_t>(meshIndex)].armatureBinding == armatureIndex,
        "binding is stored on mesh object");
  const int secondMesh = doc.AddPrimitive(static_cast<int>(PrimitiveType::Box));
  doc.state.objects[static_cast<size_t>(secondMesh)].position = {3.0f, 0.0f, 0.0f};
  Check(doc.BindObjectToArmature(secondMesh, armatureIndex), "bind second mesh independently");
  const ArmatureBinding& firstBinding = doc.state.objects[static_cast<size_t>(meshIndex)].armatureBindingData;
  const ArmatureBinding& secondBinding = doc.state.objects[static_cast<size_t>(secondMesh)].armatureBindingData;
  Check(firstBinding.armatureIndex == armatureIndex && secondBinding.armatureIndex == armatureIndex &&
            firstBinding.meshBindWorld.m[12] != secondBinding.meshBindWorld.m[12] &&
            firstBinding.inverseBind[0].m[12] != secondBinding.inverseBind[0].m[12],
        "two meshes bound to one rig retain independent bind matrices");
  const int singularMesh = doc.AddPrimitive(static_cast<int>(PrimitiveType::Box));
  doc.state.objects[static_cast<size_t>(singularMesh)].scale.x = 0.0f;
  Check(!doc.BindObjectToArmature(singularMesh, armatureIndex) &&
            doc.state.objects[static_cast<size_t>(singularMesh)].armatureBinding < 0 &&
            doc.state.objects[static_cast<size_t>(singularMesh)].mesh.vertexGroups.empty(),
        "singular mesh bind fails without partial mutation");
  MorphTarget smile;
  smile.name = "Smile";
  smile.positionDeltas.assign(doc.state.objects[static_cast<size_t>(meshIndex)].mesh.positions.size(), {0.0f, 0.25f, 0.0f});
  smile.normalDeltas.assign(doc.state.objects[static_cast<size_t>(meshIndex)].mesh.positions.size(), {0.0f, 0.0f, 0.1f});
  doc.state.objects[static_cast<size_t>(meshIndex)].mesh.morphTargets.push_back(smile);
  doc.state.objects[static_cast<size_t>(meshIndex)].mesh.morphWeights = {0.35f};
  Check(doc.SetArmaturePoseMode(armatureIndex, true), "enable pose for deformation");
  const Vec3 before = EvaluateObject(doc.state.objects[static_cast<size_t>(meshIndex)], &doc.state.objects).positions[0];
  Check(doc.SetBoneTransform(armatureIndex, 0, {0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 45.0f}, {1.0f, 1.0f, 1.0f}),
        "pose bone transform");
  const Vec3 after = EvaluateObject(doc.state.objects[static_cast<size_t>(meshIndex)], &doc.state.objects).positions[0];
  Check(!Near(before.x, after.x) || !Near(before.y, after.y), "pose deforms bound mesh");
  Check(doc.CreateArmatureAction(armatureIndex, "Action") == 0, "create action before keyframing");
  Check(doc.InsertBoneKeyframe(armatureIndex, 0, 1), "insert first bone keyframe");
  Check(doc.SetBoneTransform(armatureIndex, 0, {0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 90.0f}, {1.0f, 1.0f, 1.0f}),
        "change second pose");
  Check(doc.SetCurrentFrame(24) || doc.state.objects[static_cast<size_t>(armatureIndex)].armature.currentFrame == 24,
        "change animation frame");
  Check(doc.InsertBoneKeyframe(armatureIndex, 0, 24), "insert second bone keyframe");
  const AnimationAction& action = doc.state.objects[static_cast<size_t>(armatureIndex)].armature.actions[0];
  const auto rotationTrack = std::find_if(action.tracks.begin(), action.tracks.end(), [](const AnimationTrack& track) {
    return track.path == AnimationPath::Rotation;
  });
  Check(rotationTrack != action.tracks.end() && rotationTrack->keys.size() == 2,
        "action stores two rotation keyframes");
  Check(doc.EvaluatedMesh(meshIndex) != nullptr, "bound mesh has evaluated pose buffer");
  Check(rotationTrack != action.tracks.end() && rotationTrack->keys[0].quaternion.z < rotationTrack->keys[1].quaternion.z,
        "keyframes preserve changing pose");
  Check(doc.SetCurrentFrame(12) || doc.state.objects[static_cast<size_t>(armatureIndex)].armature.currentFrame == 12,
        "seek between keyframes");
  const Vec3 mid = EvaluateObject(doc.state.objects[static_cast<size_t>(meshIndex)], &doc.state.objects).positions[0];
  Check(mid.x != before.x || mid.y != before.y, "interpolated pose deforms mesh");
  const std::string path = "/tmp/caligo_modeler_armature_animation_roundtrip.caligo";
  Check(doc.SaveProject(path), "save armature animation project");
  Document loaded;
  Check(loaded.LoadProject(path), "load armature animation project");
  const Object& loadedMesh = loaded.state.objects[static_cast<size_t>(meshIndex)];
  const Object& loadedRig = loaded.state.objects[static_cast<size_t>(armatureIndex)];
  Check(loadedMesh.armatureBinding == armatureIndex && !loadedMesh.mesh.vertexGroups.empty(),
        "mesh binding and weights roundtrip");
  Check(loadedMesh.mesh.morphTargets.size() == 1 && loadedMesh.mesh.morphTargets[0].name == "Smile" &&
        loadedMesh.mesh.morphTargets[0].positionDeltas.size() == loadedMesh.mesh.positions.size() &&
        loadedMesh.mesh.morphTargets[0].normalDeltas.size() == loadedMesh.mesh.positions.size() &&
        loadedMesh.mesh.morphWeights.size() == 1 &&
        Near(loadedMesh.mesh.morphWeights[0], 0.35f), "morph targets and default weights roundtrip");
  Check(loadedRig.armature.actions.size() == 1 && loadedRig.armature.actions[0].name == "Action",
        "animation action roundtrip");
  const auto loadedRotation = std::find_if(loadedRig.armature.actions[0].tracks.begin(), loadedRig.armature.actions[0].tracks.end(),
      [](const AnimationTrack& track) { return track.path == AnimationPath::Rotation; });
  Check(loadedRotation != loadedRig.armature.actions[0].tracks.end() && loadedRotation->keys.size() == 2,
        "animation rotation keys roundtrip");
  std::remove(path.c_str());
}

void TestMorphActionEvaluation() {
  Document doc;
  const int armatureIndex = doc.AddPrimitive(static_cast<int>(PrimitiveType::Armature));
  const int meshIndex = doc.AddPrimitive(static_cast<int>(PrimitiveType::Box));
  Check(doc.BindObjectToArmature(meshIndex, armatureIndex), "bind mesh for morph action evaluation");
  Object& mesh = doc.state.objects[static_cast<size_t>(meshIndex)];
  MorphTarget target;
  target.name = "Raise";
  target.positionDeltas.assign(mesh.mesh.positions.size(), {0.0f, 2.0f, 0.0f});
  mesh.mesh.morphTargets.push_back(std::move(target));
  mesh.mesh.morphWeights = {0.0f};
  Armature& armature = doc.state.objects[static_cast<size_t>(armatureIndex)].armature;
  armature.frameEnd = 25;
  armature.nodes.push_back(RigNode{"Mesh", -1, {}, {}, {1.0f, 1.0f, 1.0f}, -1, meshIndex});
  Check(doc.CreateArmatureAction(armatureIndex, "Morph") == 0, "create morph action");
  AnimationTrack weights{0, AnimationPath::Weights, AnimationInterpolation::Linear, {}};
  AnimationKey start;
  start.frame = 1;
  start.weights = {0.0f};
  AnimationKey end;
  end.frame = 25;
  end.weights = {1.0f};
  weights.keys = {start, end};
  armature.actions[0].tracks.push_back(weights);
  Check(doc.CreateArmatureAction(armatureIndex, "Neutral") == 1, "create neutral action");

  doc.state.objects[static_cast<size_t>(armatureIndex)].armature.currentFrame = 13;
  Mesh posed = EvaluateObject(mesh, &doc.state.objects);
  Check(Near(posed.positions[0].y, mesh.mesh.positions[0].y), "inactive morph channel restores base weight");
  Check(doc.SetActiveArmatureAction(armatureIndex, 0), "select morph action");
  doc.state.objects[static_cast<size_t>(armatureIndex)].armature.currentFrame = 13;
  posed = EvaluateObject(mesh, &doc.state.objects);
  Check(Near(posed.positions[0].y, mesh.mesh.positions[0].y + 1.0f), "morph action interpolates midpoint weight");
  doc.state.objects[static_cast<size_t>(armatureIndex)].armature.actions[0].tracks[0].interpolation =
      AnimationInterpolation::Step;
  posed = EvaluateObject(mesh, &doc.state.objects);
  Check(Near(posed.positions[0].y, mesh.mesh.positions[0].y), "step morph action holds previous weight");
}

void TestCameraAndFrames() {
  Document doc;
  doc.viewportWidth = 800.0f;
  doc.viewportHeight = 600.0f;
  doc.Orbit(30.0f, -10.0f);
  doc.Pan(10.0f, 5.0f);
  doc.Zoom(1.2f);
  Check(doc.camera.distance > 0.0f, "camera distance valid");
  doc.SetViewPreset(1);
  Check(doc.camera.ortho, "top view orthographic");
  Check(doc.CameraEye().y > 2.0f && std::fabs(doc.CameraEye().x) < 0.05f, "top view eye above");
  doc.SetViewPreset(2);
  Check(doc.CameraEye().z > 2.0f && std::fabs(doc.CameraEye().x) < 0.05f, "front view eye on +Z");
  doc.SetViewPreset(3);
  Check(doc.CameraEye().x > 2.0f && std::fabs(doc.CameraEye().z) < 0.05f, "side view eye on +X");
  doc.SetViewPreset(4);
  Check(doc.CameraEye().z < -2.0f, "back view eye on -Z");
  doc.SetViewPreset(5);
  Check(doc.CameraEye().x < -2.0f, "left view eye on -X");
  doc.SetViewPreset(6);
  Check(doc.CameraEye().y < doc.camera.target.y - 0.5f, "bottom view eye below");
  doc.SetViewDirection(0, 1);
  const caligo::Vec3 right = doc.camera.Right();
  Check(right.z < -0.9f, "side view looks along -Z to the right");
  doc.FrameAll();
  Check(doc.camera.distance > 0.0f, "frame all");
  doc.SetViewPreset(0);
  Check(!doc.camera.ortho, "perspective preset");
}


void TestAdvancedInteraction() {
  Document doc;
  doc.viewportWidth = 1000.0f;
  doc.viewportHeight = 800.0f;

  // Editable transform: position, euler rotation and scale.
  Check(doc.ApplyTransform(0, 1, 0.5f), "move before exact transform");
  doc.SetActiveTransform({1.0f, 2.0f, 3.0f}, {0.0f, 90.0f, 0.0f}, {2.0f, 2.0f, 2.0f});
  const Object& o = doc.state.objects[0];
  Check(Near(o.position.x, 1.0f) && Near(o.position.y, 2.0f) && Near(o.position.z, 3.0f), "exact transform position");
  const Vec3 rotated = caligo::QuatRotate(o.rotation, {1.0f, 0.0f, 0.0f});
  Check(std::fabs(rotated.x) < 1.0e-3f && std::fabs(rotated.z + 1.0f) < 1.0e-3f, "euler rotation applied");
  Check(Near(o.scale.x, 2.0f) && Near(o.scale.z, 2.0f), "exact transform scale");
  const std::string json = doc.SceneJson();
  Check(json.find("\"rot\":[") != std::string::npos, "scene json exposes rotation");
  Check(doc.Undo(), "undo exact transform");
  Check(Near(doc.state.objects[0].position.x, 0.5f), "undo restores previous position");

  // Snapping during drag sessions.
  doc.SetActiveTransform({0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f});
  doc.SetSnap(true);
  Check(doc.BeginTransform(0, 1), "snap move begin");
  doc.DragTransform(37.0f, 0.0f);
  const float moveValue = doc.TransformValue();
  Check(std::fabs(moveValue - std::round(moveValue / 0.25f) * 0.25f) < 1.0e-4f, "move snapped to grid");
  doc.EndTransform(false);
  Check(doc.BeginTransform(1, 2), "snap rotate begin");
  doc.DragTransform(30.0f, 0.0f);
  Check(std::fabs(doc.TransformValue() - 15.0f) < 1.0e-3f, "rotation snapped to 15 degrees");
  doc.EndTransform(false);
  Check(doc.BeginTransform(2, 0), "snap scale begin");
  doc.DragTransform(40.0f, 0.0f);
  Check(std::fabs(doc.TransformValue() - 1.3f) < 1.0e-3f, "scale snapped to 0.1");
  doc.EndTransform(false);
  doc.SetSnap(false);

  // Selection add and subtract operations.
  doc.SetMode(SelectionMode::Vertex);
  Check(doc.BoxSelect(0.0f, 0.0f, 1000.0f, 800.0f, 1), "box add");
  Check(doc.state.sel.VertexCount() == 8, "box add all vertices");
  Check(doc.BoxSelect(0.0f, 0.0f, 1000.0f, 800.0f, 2), "box subtract");
  Check(doc.state.sel.VertexCount() == 0, "box subtract clears vertices");

  // Linked selection and grow/shrink.
  doc.SetMode(SelectionMode::Vertex);
  doc.ClearSelection();
  doc.state.sel.verts[0] = 1;
  doc.SelectLinked();
  Check(doc.state.sel.VertexCount() == 8, "select linked on cube");
  doc.ClearSelection();
  doc.state.sel.verts[0] = 1;
  doc.SelectMore();
  Check(doc.state.sel.VertexCount() == 4, "select more adds neighbors");
  doc.SelectLess();
  Check(doc.state.sel.VertexCount() == 1, "select less shrinks boundary");
  doc.SelectLess();
  Check(doc.state.sel.VertexCount() == 0, "select less clears isolated vertex");

  // Flip normals.
  doc.SetMode(SelectionMode::Face);
  doc.SelectAll();
  const Vec3 beforeNormal = FaceNormal(doc.state.objects[0].mesh, 0);
  Check(doc.FlipNormals(), "flip normals");
  const Vec3 afterNormal = FaceNormal(doc.state.objects[0].mesh, 0);
  Check(Dot(beforeNormal, afterNormal) < -0.99f, "normals reversed");
  Check(doc.Undo(), "undo flip normals");

  // Solidify and triangulate modifiers.
  doc.SetMode(SelectionMode::Object);
  doc.SelectObject(0);
  const int baseVerts = doc.state.objects[0].mesh.VertexCount();
  const int baseFaces = doc.state.objects[0].mesh.FaceCount();
  Check(doc.AddModifier(static_cast<int>(ModifierType::Triangulate)), "add triangulate modifier");
  const Mesh tri = EvaluateObject(doc.state.objects[0]);
  bool allTris = true;
  for (int f = 0; f < tri.FaceCount(); ++f) {
    if (tri.faces[f].v.size() != 3) allTris = false;
  }
  Check(allTris && tri.FaceCount() >= baseFaces * 2, "triangulate produces triangles");
  Check(doc.RemoveModifier(0), "remove triangulate");
  Check(doc.AddModifier(static_cast<int>(ModifierType::Solidify)), "add solidify modifier");
  const Mesh solid = EvaluateObject(doc.state.objects[0]);
  Check(solid.VertexCount() == baseVerts * 2, "solidify doubles vertices");
  Check(solid.FaceCount() == baseFaces * 2, "solidify duplicates closed shell faces");
  Check(doc.SetModifierParam(0, 0, 0.2f) && Near(doc.state.objects[0].modifiers[0].params[0], 0.2f), "solidify thickness");
  Check(doc.RemoveModifier(0), "remove solidify");

  // Edge ring on cube, loop on torus.
  doc.SetMode(SelectionMode::Edge);
  doc.ClearSelection();
  const Topology cubeTopo = BuildTopology(doc.state.objects[0].mesh);
  doc.state.sel.edges.insert(EdgeKey(cubeTopo.edges[0].a, cubeTopo.edges[0].b));
  Check(doc.SelectEdgeRing(), "edge ring select");
  Check(doc.state.sel.EdgeCount() == 4, "cube edge ring has four edges");
  doc.AddPrimitive(static_cast<int>(PrimitiveType::Torus));
  doc.SetMode(SelectionMode::Edge);
  doc.ClearSelection();
  const Topology torusTopo = BuildTopology(doc.state.objects[1].mesh);
  doc.state.sel.edges.insert(EdgeKey(torusTopo.edges[0].a, torusTopo.edges[0].b));
  Check(doc.SelectEdgeLoop(), "edge loop select on torus");
  Check(doc.state.sel.EdgeCount() >= 8, "torus edge loop spans edges");
}


void TestModelingToolsAndStack() {
  Document doc;
  doc.viewportWidth = 1000.0f;
  doc.viewportHeight = 800.0f;

  // Revision counter tracks edits.
  const uint64_t startRevision = doc.Revision();
  doc.ApplyTransform(0, 1, 0.5f);
  Check(doc.Revision() > startRevision, "revision increments on edit");
  const uint64_t afterEdit = doc.Revision();
  doc.Undo();
  Check(doc.Revision() > afterEdit, "revision increments on undo");
  doc.Redo();

  // Modifier reorder and apply.
  Check(doc.AddModifier(static_cast<int>(ModifierType::Mirror)), "add mirror for stack");
  Check(doc.AddModifier(static_cast<int>(ModifierType::Array)), "add array for stack");
  Check(doc.state.objects[0].modifiers[0].type == ModifierType::Mirror, "mirror first in stack");
  Check(doc.MoveModifier(1, -1), "move array up");
  Check(doc.state.objects[0].modifiers[0].type == ModifierType::Array &&
            doc.state.objects[0].modifiers[1].type == ModifierType::Mirror,
        "array now first in stack");
  Check(!doc.MoveModifier(0, -1), "cannot move past start");
  const int baseVerts = doc.state.objects[0].mesh.VertexCount();
  const Mesh evaluated = EvaluateObject(doc.state.objects[0]);
  Check(evaluated.VertexCount() > baseVerts, "evaluated stack grows mesh");
  Check(doc.ApplyModifiers(), "apply modifier stack");
  Check(doc.state.objects[0].modifiers.empty(), "apply clears stack");
  Check(doc.state.objects[0].mesh.VertexCount() == evaluated.VertexCount(), "apply bakes evaluated mesh");
  Check(doc.Undo(), "undo apply modifiers");
  Check(doc.state.objects[0].modifiers.size() == 2, "undo restores modifier stack");
  Check(doc.state.objects[0].mesh.VertexCount() == baseVerts, "undo restores base mesh");

  // Shading modes and save/load roundtrip with new modifiers.
  doc.SetObjectShading(2);
  Check(doc.state.objects[0].shading == 2, "set smooth shading");
  Check(doc.SceneJson().find("\"shading\":2") != std::string::npos, "scene json exposes shading");
  Check(doc.SceneJson().find("\"revision\":") != std::string::npos, "scene json exposes revision");
  doc.state.objects[0].modifiers.clear();
  Check(doc.AddModifier(static_cast<int>(ModifierType::Solidify)), "add solidify for roundtrip");
  Check(doc.AddModifier(static_cast<int>(ModifierType::Triangulate)), "add triangulate for roundtrip");
  const std::string path = "/tmp/caligo_modeler_test_v2.caligo";
  Check(doc.SaveProject(path), "save project v2");
  Document loaded;
  Check(loaded.LoadProject(path), "load project v2");
  Check(loaded.state.objects[0].shading == 2, "shading roundtrip");
  Check(loaded.state.objects[0].modifiers.size() == 2 &&
            loaded.state.objects[0].modifiers[0].type == ModifierType::Solidify &&
            loaded.state.objects[0].modifiers[1].type == ModifierType::Triangulate,
        "new modifier types roundtrip");

  // Smooth vertices pulls a corner inward.
  Document smoothDoc;
  smoothDoc.SetMode(SelectionMode::Vertex);
  smoothDoc.state.sel.verts[0] = 1;
  const Vec3 beforeSmooth = smoothDoc.state.objects[0].mesh.positions[0];
  Check(smoothDoc.SmoothSelection(), "smooth selection runs");
  const Vec3 afterSmooth = smoothDoc.state.objects[0].mesh.positions[0];
  Check(Length(afterSmooth) < Length(beforeSmooth), "smooth selection moves corner inward");
  Check(smoothDoc.Undo(), "undo smooth selection");

  // Solidify mesh operation.
  const int solidBaseVerts = smoothDoc.state.objects[0].mesh.VertexCount();
  Check(smoothDoc.SolidifyMeshOp(0.15f), "solidify mesh op");
  Check(smoothDoc.state.objects[0].mesh.VertexCount() == solidBaseVerts * 2, "solidify op doubles vertices");
  Check(smoothDoc.Undo(), "undo solidify op");

  // Merge by distance collapses a near-duplicate vertex.
  Document mergeDoc;
  mergeDoc.state.objects[0].mesh.positions[0] = mergeDoc.state.objects[0].mesh.positions[1];
  mergeDoc.state.objects[0].mesh.positions[0].x += 0.001f;
  Check(mergeDoc.MergeByDistance(0.01f), "merge by distance runs");
  Check(mergeDoc.state.objects[0].mesh.VertexCount() == 7, "merge by distance welds vertices");
  Check(mergeDoc.Undo(), "undo merge by distance");

  // Proportional editing falloff.
  Document propDoc;
  propDoc.SetMode(SelectionMode::Vertex);
  propDoc.state.sel.verts[0] = 1;
  const Vec3 corner = propDoc.state.objects[0].mesh.positions[0];
  const Vec3 farCorner = propDoc.state.objects[0].mesh.positions[6];
  propDoc.SetProportional(true, 3.0f);
  Check(propDoc.ApplyTransform(0, 1, 1.0f), "proportional move applies");
  const Vec3 movedCorner = propDoc.state.objects[0].mesh.positions[0];
  const Vec3 movedFar = propDoc.state.objects[0].mesh.positions[6];
  Check(Near((movedCorner - corner).x, 1.0f, 1.0e-3f), "selected vertex moves full distance");
  Check((movedFar - farCorner).x > 0.01f && (movedFar - farCorner).x < 0.99f, "neighbor moves with falloff");
  propDoc.SetProportional(false, 3.0f);
}

std::string Base64Encode(const uint8_t* data, size_t size) {
  static const char* table = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string out;
  size_t i = 0;
  while (i + 2 < size) {
    const uint32_t n = (static_cast<uint32_t>(data[i]) << 16) | (static_cast<uint32_t>(data[i + 1]) << 8) |
                       static_cast<uint32_t>(data[i + 2]);
    out += table[(n >> 18) & 63];
    out += table[(n >> 12) & 63];
    out += table[(n >> 6) & 63];
    out += table[n & 63];
    i += 3;
  }
  if (i < size) {
    uint32_t n = static_cast<uint32_t>(data[i]) << 16;
    if (i + 1 < size) n |= static_cast<uint32_t>(data[i + 1]) << 8;
    out += table[(n >> 18) & 63];
    out += table[(n >> 12) & 63];
    out += (i + 1 < size) ? table[(n >> 6) & 63] : '=';
    out += '=';
  }
  return out;
}

void TestOvernightOpsAndScene() {
  // Extrude individual.
  {
    Document doc;
    doc.SetMode(SelectionMode::Face);
    const Topology topo = BuildTopology(doc.state.objects[0].mesh);
    doc.state.sel.faces[topo.edgeFaces[0][0]] = 1;
    doc.state.sel.faces[topo.edgeFaces[0][1]] = 1;
    Check(doc.ExtrudeIndividual(0.3f), "extrude individual runs");
    Check(doc.state.objects[0].mesh.VertexCount() == 16, "extrude individual adds separate rings");
    Check(doc.state.objects[0].mesh.FaceCount() == 14, "extrude individual adds side faces");
    Check(doc.state.sel.FaceCount() == 2, "extrude individual keeps faces selected");
    Check(doc.Undo(), "undo extrude individual");
    Check(doc.state.objects[0].mesh.FaceCount() == 6, "undo restores faces after extrude individual");
  }
  // Inset region.
  {
    Document doc;
    doc.SetMode(SelectionMode::Face);
    const Topology topo = BuildTopology(doc.state.objects[0].mesh);
    doc.state.sel.faces[topo.edgeFaces[0][0]] = 1;
    doc.state.sel.faces[topo.edgeFaces[0][1]] = 1;
    Check(doc.InsetRegion(0.1f), "inset region runs");
    Check(doc.state.objects[0].mesh.VertexCount() == 14, "inset region splits boundary vertices");
    Check(doc.state.objects[0].mesh.FaceCount() == 12, "inset region adds boundary ring");
    Check(doc.state.sel.FaceCount() == 2, "inset region keeps faces selected");
    bool finite = true;
    for (const Vec3& p : doc.state.objects[0].mesh.positions) {
      if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) finite = false;
    }
    Check(finite, "inset region positions finite");
    Check(doc.Undo(), "undo inset region");
    Check(doc.state.objects[0].mesh.FaceCount() == 6, "undo restores faces after inset region");
  }
  // Bevel with segments.
  {
    Document doc;
    doc.SetMode(SelectionMode::Edge);
    Check(doc.Bevel(0.08f, 3), "bevel with segments runs");
    const Mesh& m = doc.state.objects[0].mesh;
    Check(IsClosedManifold(m), "bevel with segments stays closed manifold");
    Check(m.FaceCount() == 114, "bevel with segments face count");
    Vec3 center{0.0f, 0.0f, 0.0f};
    for (const Vec3& p : m.positions) center = center + p;
    center = center / static_cast<float>(m.positions.size());
    int bad = 0;
    for (int f = 0; f < m.FaceCount(); ++f) {
      if (Dot(FaceNormal(m, f), FaceCentroid(m, f) - center) < 0.0f) bad++;
    }
    Check(bad == 0, "bevel with segments faces point outward");
    Check(doc.Undo(), "undo bevel with segments");
    Check(doc.state.objects[0].mesh.FaceCount() == 6, "undo restores box after bevel");
  }
  // Bevel modifier.
  {
    Document doc;
    Check(doc.AddModifier(static_cast<int>(ModifierType::Bevel)), "add bevel modifier");
    Check(doc.SetModifierParam(0, 0, 0.06f), "bevel modifier width");
    Check(doc.SetModifierParam(0, 1, 2.0f), "bevel modifier segments");
    const Mesh evaluated = EvaluateObject(doc.state.objects[0]);
    Check(evaluated.FaceCount() > 6 && IsClosedManifold(evaluated), "bevel modifier evaluates closed mesh");
    Check(!doc.SetModifierParam(0, 2, 1.0f), "bevel modifier rejects extra param");
  }
  // Spin.
  {
    Document doc;
    doc.SetMode(SelectionMode::Face);
    doc.state.sel.faces[0] = 1;
    Check(doc.Spin(1, 360.0f, 8), "spin full turn runs");
    Check(doc.state.objects[0].mesh.FaceCount() == 38, "spin full turn face count");
    Check(doc.state.objects[0].mesh.VertexCount() == 16, "spin full turn welds ring");
    Document partial;
    partial.SetMode(SelectionMode::Face);
    partial.state.sel.faces[0] = 1;
    Check(partial.Spin(1, 90.0f, 3), "spin partial runs");
    Check(partial.state.objects[0].mesh.FaceCount() == 19, "spin partial adds end cap");
    Check(partial.state.sel.FaceCount() == 1, "spin partial selects end cap");
  }
  // Recalculate normals.
  {
    Document doc;
    Mesh& m = doc.state.objects[0].mesh;
    std::reverse(m.faces[2].v.begin(), m.faces[2].v.end());
    Check(doc.RecalculateNormals(), "recalculate normals fixes flipped face");
    Vec3 center{0.0f, 0.0f, 0.0f};
    for (const Vec3& p : m.positions) center = center + p;
    center = center / static_cast<float>(m.positions.size());
    int inward = 0;
    for (int f = 0; f < m.FaceCount(); ++f) {
      if (Dot(FaceNormal(m, f), FaceCentroid(m, f) - center) <= 0.0f) inward++;
    }
    Check(inward == 0, "recalculate normals all outward");
    Check(!doc.RecalculateNormals(), "recalculate normals no-op when already outward");
  }
  // Lights, scene camera, overlay and project v3.
  {
    Document doc;
    Check(doc.state.lights.size() == 3, "default three lights");
    const int idx = doc.AddLight(0);
    Check(idx == 3 && doc.state.lights.size() == 4, "add point light");
    Check(doc.state.activeLight == 3, "new light is active");
    Check(doc.SetLightPosition(3, {1.0f, 2.0f, 3.0f}), "set light position");
    Check(Near(doc.state.lights[3].position.z, 3.0f), "light position stored");
    Check(doc.SetLightType(3, 2), "set light type spot");
    Check(doc.state.lights[3].type == LightType::Spot, "light type stored");
    Check(doc.SetLightDirection(3, {0.0f, -1.0f, 0.0f}), "set light direction straight down");
    Check(Near(doc.state.lights[3].direction.y, -1.0f), "light direction normalized");
    Check(doc.SetLightColor(3, {1.0f, 0.5f, 0.25f}), "set light color");
    Check(doc.SetLightParams(3, 2.0f, 9.0f, 40.0f), "set light params");
    Check(doc.SetLightVisible(3, false), "set light visible");
    Check(doc.Undo(), "undo light visibility");
    Check(doc.state.lights[3].visible, "undo restores light visibility");
    const std::string json = doc.SceneJson();
    Check(json.find("\"lights\":[") != std::string::npos, "scene json has lights");
    Check(json.find("\"sceneCamera\":{") != std::string::npos, "scene json has scene camera");
    Check(json.find("\"undoStack\":[") != std::string::npos, "scene json has undo stack");
    doc.BuildOverlay();
    Check(!doc.overlayVertices.empty() && doc.overlayVertices.size() % 7 == 0, "overlay geometry built");
    bool overlayFinite = true;
    for (float v : doc.overlayVertices) {
      if (!std::isfinite(v)) overlayFinite = false;
    }
    Check(overlayFinite, "overlay positions finite even for straight down light");
    doc.CopyViewToSceneCamera();
    const Camera saved = doc.camera;
    doc.camera.target = {5.0f, 5.0f, 5.0f};
    doc.UseSceneCamera();
    Check(Near(doc.camera.target.x, saved.target.x) && Near(doc.camera.yaw, saved.yaw),
          "use scene camera restores saved view");
    doc.SetSceneCamera({1.0f, 1.0f, 1.0f}, 0.5f, 0.3f, 6.0f, 50.0f, true);
    Check(Near(doc.state.sceneCamera.distance, 6.0f) && doc.state.sceneCamera.ortho, "set scene camera");
    Check(doc.DeleteLight(3), "delete light");
    Check(doc.state.lights.size() == 3, "light removed");
    doc.ResetLights();
    Check(doc.state.lights.size() == 3, "reset lights restores defaults");
    Check(Near(doc.state.sceneCamera.distance, 6.0f), "reset lights keeps scene camera");

    const std::string path = "/tmp/caligo_modeler_test_v3.caligo";
    Check(doc.SaveProject(path), "save project v3");
    Document loaded;
    Check(loaded.LoadProject(path), "load project v3");
    Check(loaded.state.lights.size() == 3, "lights roundtrip");
    Check(Near(loaded.state.sceneCamera.distance, 6.0f) && loaded.state.sceneCamera.ortho,
          "scene camera roundtrip");
    Check(Near(loaded.state.sceneCamera.fovDeg, 50.0f), "scene camera fov roundtrip");
  }
}

void TestGltfImport() {
  // GLB roundtrip of an exported two-object scene with materials.
  {
    Document doc;
    doc.AddPrimitive(static_cast<int>(PrimitiveType::Cylinder));
    doc.SelectObject(0);
    doc.SetObjectColor(0.8f, 0.25f, 0.1f);
    doc.SetObjectMaterial(0.3f, 0.7f);
    doc.state.objects[1].material.color = {0.2f, 0.5f, 0.9f};
    MorphTarget blink;
    blink.name = "Blink";
    blink.positionDeltas.assign(doc.state.objects[0].mesh.positions.size(), {0.0f, 0.1f, 0.0f});
    doc.state.objects[0].mesh.morphTargets.push_back(blink);
    doc.state.objects[0].mesh.morphWeights = {0.4f};
    const std::string path = "/tmp/caligo_modeler_test_roundtrip.glb";
    Check(doc.ExportModel(path, 2), "export glb for import test");
    Document imported;
    imported.viewportWidth = 800.0f;
    imported.viewportHeight = 600.0f;
    const size_t baseCount = imported.state.objects.size();
    Check(imported.ImportModel(path, 2), "import glb");
    Check(imported.state.objects.size() == baseCount + 3, "glb import adds root and two objects");
    if (imported.state.objects.size() == baseCount + 3) {
      Check(imported.state.objects[baseCount].mesh.Empty() && imported.state.objects[baseCount].parent == -1,
            "glb import creates empty main root");
      Check(imported.state.objects[baseCount + 1].parent == static_cast<int>(baseCount) &&
                imported.state.objects[baseCount + 2].parent == static_cast<int>(baseCount),
            "glb import parents top-level nodes under main root");
      Check(imported.state.objects[baseCount + 1].material.color.x > 0.75f &&
                imported.state.objects[baseCount + 1].material.color.y < 0.3f,
            "glb import keeps material color");
      Check(Near(imported.state.objects[baseCount + 1].material.roughness, 0.3f, 1.0e-2f) &&
                Near(imported.state.objects[baseCount + 1].material.metalness, 0.7f, 1.0e-2f),
            "glb import keeps roughness and metalness");
      Check(imported.state.objects[baseCount + 2].material.color.z > 0.85f, "glb import second object color");
      Check(imported.state.objects[baseCount + 1].mesh.morphTargets.size() == 1 &&
                imported.state.objects[baseCount + 1].mesh.morphTargets[0].name == "Blink" &&
                Near(imported.state.objects[baseCount + 1].mesh.morphWeights[0], 0.4f),
            "glb morph target and default weight roundtrip");
      const WorldBounds bounds = ComputeWorldBounds(imported, baseCount);
      const Vec3 size = bounds.mx - bounds.mn;
      const float maxDim = std::max(size.x, std::max(size.y, size.z));
      Check(std::fabs(maxDim - 2.0f) < 1.0e-2f, "glb import normalized to 2 units");
      Check(std::fabs(bounds.mn.y) < 1.0e-2f, "glb import rests on the grid");
    }
  }
  // Hand-built GLTF with embedded base64 buffer and two nodes sharing one mesh.
  {
    std::vector<uint8_t> bytes;
    auto pushFloat = [&](float v) {
      uint8_t b[4];
      std::memcpy(b, &v, 4);
      bytes.insert(bytes.end(), b, b + 4);
    };
    pushFloat(0.0f); pushFloat(0.0f); pushFloat(0.0f);
    pushFloat(1.0f); pushFloat(0.0f); pushFloat(0.0f);
    pushFloat(0.0f); pushFloat(1.0f); pushFloat(0.0f);
    auto pushU16 = [&](uint16_t v) {
      uint8_t b[2];
      std::memcpy(b, &v, 2);
      bytes.insert(bytes.end(), b, b + 2);
    };
    pushU16(0); pushU16(1); pushU16(2);
    bytes.push_back(0); bytes.push_back(0);
    for (int i = 0; i < 9; ++i) pushFloat(i % 3 == 1 ? 0.5f : 0.0f);
    const std::string b64 = Base64Encode(bytes.data(), bytes.size());
    const std::string gltf =
        "{\"asset\":{\"version\":\"2.0\"},\"scene\":0,\"scenes\":[{\"nodes\":[0,1]}],"
        "\"nodes\":[{\"name\":\"A\",\"mesh\":0},{\"name\":\"B\",\"mesh\":0,\"translation\":[2,0,0]}],"
        "\"meshes\":[{\"name\":\"Tri\",\"weights\":[0.25],\"extras\":{\"targetNames\":[\"Raise\"]},"
        "\"primitives\":[{\"attributes\":{\"POSITION\":0},\"indices\":1,\"targets\":[{\"POSITION\":2}],"
        "\"material\":0}]}],"
        "\"materials\":[{\"name\":\"Vermelho\",\"pbrMetallicRoughness\":{\"baseColorFactor\":[0.9,0.1,0.05,1],"
        "\"roughnessFactor\":0.4,\"metallicFactor\":0.2}}],"
        "\"accessors\":[{\"bufferView\":0,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\"},"
        "{\"bufferView\":1,\"componentType\":5123,\"count\":3,\"type\":\"SCALAR\"},"
        "{\"bufferView\":2,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\"}],"
        "\"bufferViews\":[{\"buffer\":0,\"byteOffset\":0,\"byteLength\":36},"
        "{\"buffer\":0,\"byteOffset\":36,\"byteLength\":6},"
        "{\"buffer\":0,\"byteOffset\":44,\"byteLength\":36}],"
        "\"buffers\":[{\"byteLength\":80,\"uri\":\"data:application/octet-stream;base64," +
        b64 + "\"}]}";
    const std::string path = "/tmp/caligo_modeler_test_embedded.gltf";
    {
      std::ofstream out(path, std::ios::binary);
      out << gltf;
    }
    Document imported;
    imported.viewportWidth = 800.0f;
    imported.viewportHeight = 600.0f;
    const size_t baseCount = imported.state.objects.size();
    Check(imported.ImportModel(path, 3), "import gltf with data uri");
    Check(imported.state.objects.size() == baseCount + 3, "gltf import adds main root and two nodes");
    if (imported.state.objects.size() == baseCount + 3) {
      Check(imported.state.objects[baseCount].mesh.Empty() &&
                imported.state.objects[baseCount + 1].parent == static_cast<int>(baseCount) &&
                imported.state.objects[baseCount + 2].parent == static_cast<int>(baseCount),
            "gltf import groups top-level nodes under main root");
      Check(imported.state.objects[baseCount + 1].mesh.FaceCount() == 1 &&
                imported.state.objects[baseCount + 1].mesh.VertexCount() == 3,
            "gltf imported triangle");
      Check(imported.state.objects[baseCount + 1].mesh.morphTargets.size() == 1 &&
                imported.state.objects[baseCount + 1].mesh.morphTargets[0].name == "Raise" &&
                imported.state.objects[baseCount + 1].mesh.morphTargets[0].positionDeltas.size() == 3 &&
                Near(imported.state.objects[baseCount + 1].mesh.morphWeights[0], 0.25f),
            "gltf morph target name, deltas and default weight imported");
      Check(imported.state.objects[baseCount + 1].material.color.x > 0.85f &&
                imported.state.objects[baseCount + 1].material.color.y < 0.15f,
            "gltf import keeps base color linear");
      Check(Near(imported.state.objects[baseCount + 1].material.roughness, 0.4f, 1.0e-2f), "gltf import roughness");
      const WorldBounds bounds = ComputeWorldBounds(imported, baseCount);
      const Vec3 size = bounds.mx - bounds.mn;
      const float maxDim = std::max(size.x, std::max(size.y, size.z));
      Check(std::fabs(maxDim - 2.0f) < 1.0e-2f, "gltf import normalized to 2 units");
      Check(std::fabs(bounds.mn.y) < 1.0e-2f, "gltf import rests on the grid");
      // Node B keeps its local translation inside the hierarchy; world positions differ.
      Check(Near(imported.state.objects[baseCount + 1].position.x, 0.0f, 1.0e-4f) &&
                imported.state.objects[baseCount + 2].position.x > 0.0f,
            "gltf node local transform preserved");
    }
  }
  {
    Document missing;
    Check(!missing.ImportModel("/tmp/caligo_modeler_missing.glb", 2), "missing glb fails cleanly");
  }
  for (const std::string& resource : {std::string("\"buffers\":[{\"byteLength\":1,\"uri\":\"../outside.bin\"}]"),
                                      std::string("\"images\":[{\"uri\":\"/outside.png\"}]" )}) {
    const std::string path = "/tmp/caligo_modeler_external_uri.gltf";
    {
      std::ofstream out(path, std::ios::binary);
      out << "{\"asset\":{\"version\":\"2.0\"}," << resource << "}";
    }
    Document unchanged;
    const size_t objectCount = unchanged.state.objects.size();
    Check(!unchanged.ImportModel(path, 3), "external gltf resource uri rejected");
    Check(unchanged.state.objects.size() == objectCount && unchanged.lastError.find("URI externa") != std::string::npos,
          "external uri rejection preserves scene with actionable error");
    std::remove(path.c_str());
  }
}

void TestHeavyMeshesAndErrors() {
  // Smooth shading shares one surface vertex per mesh vertex.
  {
    Document doc;
    doc.state.objects[0].mesh = MakeSphere(0.5f, 32, 16);
    doc.state.objects[0].shading = 2;
    doc.BuildSurface();
    Check(doc.surfaceVertices.size() / Document::kSurfaceFloats == static_cast<size_t>(doc.state.objects[0].mesh.VertexCount()),
          "smooth surface shares mesh vertices");
    Check(doc.surfaceIndices.size() % 3 == 0 && !doc.surfaceIndices.empty(), "smooth surface has indices");
    doc.state.objects[0].shading = 0;
    doc.BuildSurface();
    Check(doc.surfaceVertices.size() > static_cast<size_t>(doc.state.objects[0].mesh.VertexCount()) * 2,
          "flat surface expands to one vertex per corner");
  }
  // Auto smooth keeps cube faces flat and tint keeps the same count.
  {
    Document doc;
    doc.BuildSurface();
    Check(doc.surfaceVertices.size() / Document::kSurfaceFloats == 24, "auto smooth cube has 24 surface vertices");
    Check(doc.surfaceIndices.size() == 36, "auto smooth cube has 12 triangles");
    doc.SetMode(SelectionMode::Face);
    doc.state.sel.faces[4] = 1;
    doc.BuildSurface();
    Check(doc.surfaceVertices.size() / Document::kSurfaceFloats == 24, "selected face tint keeps flat cube count");
    doc.state.objects[0].shading = 2;
    doc.BuildSurface();
    const size_t tinted = doc.surfaceVertices.size() / Document::kSurfaceFloats;
    Check(tinted == 8 + 4, "face tint duplicates smooth vertices only for the selected face");
    doc.state.sel.faces[4] = 0;
    doc.BuildSurface();
    Check(doc.surfaceVertices.size() / Document::kSurfaceFloats == 8, "smooth cube uses eight shared vertices");
  }
  // Large grid mesh: surface stays compact and overlays are dropped or limited.
  {
    Document doc;
    Mesh grid;
    const int n = 350;
    grid.positions.reserve(static_cast<size_t>(n + 1) * (n + 1));
    for (int z = 0; z <= n; ++z) {
      for (int x = 0; x <= n; ++x) grid.positions.push_back({x * 0.01f, 0.0f, z * 0.01f});
    }
    grid.faces.reserve(static_cast<size_t>(n) * n);
    for (int z = 0; z < n; ++z) {
      for (int x = 0; x < n; ++x) {
        const int a = z * (n + 1) + x;
        grid.faces.push_back(Face{{a, a + n + 1, a + n + 2, a + 1}});
      }
    }
    doc.state.objects[0].mesh = std::move(grid);
    doc.SetMode(SelectionMode::Face);
    doc.BuildSurface();
    Check(doc.surfaceVertices.size() / Document::kSurfaceFloats <= static_cast<size_t>(n + 1) * (n + 1),
          "large grid surface stays indexed");
    Check(doc.surfaceIndices.size() == static_cast<size_t>(n) * n * 6, "large grid triangulates every quad");
    // With a tight memory budget, overlays fall back to selected elements instead of
    // allocating an oversized wire buffer. The mesh itself still renders in full.
    doc.SetMemoryBudget(doc.EstimateStateBytes() + 2ull * 1024ull * 1024ull);
    doc.BuildLines();
    Check(doc.lineVertices.empty(), "large mesh hides unselected wire overlay under tight budget");
    doc.state.sel.faces[0] = 1;
    doc.BuildLines();
    Check(doc.lineVertices.size() == 4 * 2 * 7, "large mesh draws selected face outline");
    doc.SetMode(SelectionMode::Vertex);
    doc.ClearSelection();
    doc.BuildPoints();
    Check(doc.pointVertices.empty(), "large mesh hides vertex points without selection under tight budget");
    doc.state.sel.verts[3] = 1;
    doc.BuildPoints();
    Check(doc.pointVertices.size() == 8, "large mesh draws selected vertex point");
    Check(!doc.SculptSubdivide() && doc.LastError().find("Mem") != std::string::npos,
          "memory budget blocks oversized subdivision with a clear error");
    const std::string json = doc.SceneJson();
    Check(json.find("\"mem\":") != std::string::npos, "scene json reports memory estimate");
    Check(doc.EstimateStateBytes() > 100000, "memory estimate grows with mesh size");
  }
  // Import failure reports a readable error instead of throwing.
  {
    Document doc;
    Check(!doc.ImportModel("/tmp/caligo_missing_file_xyz.glb", 2), "missing glb import fails");
    Check(!doc.LastError().empty(), "failed import sets last error");
    Check(doc.state.objects.size() == 1, "failed import leaves scene untouched");
  }
}

void TestPartialBevel() {
  auto volume = [](const Mesh& mesh) {
    float total = 0.0f;
    for (int f = 0; f < mesh.FaceCount(); ++f) {
      const auto& v = mesh.faces[f].v;
      for (size_t i = 1; i + 1 < v.size(); ++i) {
        total += Dot(mesh.positions[v[0]], Cross(mesh.positions[v[i]], mesh.positions[v[i + 1]])) / 6.0f;
      }
    }
    return std::fabs(total);
  };
  // Bevel one selected edge of a cube: one strip, two corner caps, closed mesh.
  {
    Mesh mesh = MakeBox(1.0f, 1.0f, 1.0f);
    Selection sel;
    sel.Resize(mesh);
    sel.edges.insert(EdgeKey(0, 1));
    Check(BevelSelectedEdges(mesh, sel, 0.1f, 1, true), "partial bevel single edge");
    Check(IsClosedManifold(mesh), "single edge bevel is closed");
    Check(mesh.VertexCount() == 10, "single edge bevel adds two rail vertices");
    Check(mesh.FaceCount() == 7, "single edge bevel adds one strip");
    const float vol = volume(mesh);
    Check(vol > 0.95f && vol < 1.0f, "single edge bevel removes a small wedge");
  }
  // Multi segment on a single edge.
  {
    Mesh mesh = MakeBox(1.0f, 1.0f, 1.0f);
    Selection sel;
    sel.Resize(mesh);
    sel.edges.insert(EdgeKey(0, 1));
    Check(BevelSelectedEdges(mesh, sel, 0.12f, 3, true), "partial bevel single edge with segments");
    Check(IsClosedManifold(mesh), "segmented partial bevel is closed");
    const float vol = volume(mesh);
    Check(vol > 0.92f && vol < 1.0f, "segmented partial bevel volume");
  }
  // Bevel the perimeter of the top face in face mode.
  {
    Mesh mesh = MakeBox(1.0f, 1.0f, 1.0f);
    int topFace = -1;
    for (int f = 0; f < mesh.FaceCount(); ++f) {
      if (FaceCentroid(mesh, f).y > 0.9f) topFace = f;
    }
    Check(topFace >= 0, "cube has a top face");
    Selection sel;
    sel.Resize(mesh);
    sel.faces[topFace] = 1;
    Check(BevelSelectedEdges(mesh, sel, 0.12f, 2, true), "partial bevel face perimeter");
    Check(IsClosedManifold(mesh), "face perimeter bevel is closed");
    const float vol = volume(mesh);
    Check(vol > 0.85f && vol < 1.0f, "face perimeter bevel volume");
    Check(mesh.FaceCount() > 10, "face perimeter bevel adds faces");
  }
  // Bevel the four bottom edges: every touched vertex has two beveled edges.
  {
    Mesh mesh = MakeBox(1.0f, 1.0f, 1.0f);
    Selection sel;
    sel.Resize(mesh);
    for (int i = 0; i < 4; ++i) sel.edges.insert(EdgeKey(i, (i + 1) % 4));
    Check(BevelSelectedEdges(mesh, sel, 0.1f, 2, true), "partial bevel bottom loop");
    Check(IsClosedManifold(mesh), "bottom loop bevel is closed");
    const float vol = volume(mesh);
    Check(vol > 0.85f && vol < 1.0f, "bottom loop bevel volume");
  }
  // Bevel a two edge chain: middle vertex has two beveled edges, ends have one.
  {
    Mesh mesh = MakeBox(1.0f, 1.0f, 1.0f);
    Selection sel;
    sel.Resize(mesh);
    sel.edges.insert(EdgeKey(0, 1));
    sel.edges.insert(EdgeKey(1, 2));
    Check(BevelSelectedEdges(mesh, sel, 0.1f, 2, true), "partial bevel two edge chain");
    Check(IsClosedManifold(mesh), "two edge chain bevel is closed");
    const float vol = volume(mesh);
    Check(vol > 0.85f && vol < 1.0f, "two edge chain bevel volume");
  }
  // No selection falls back to beveling all edges.
  {
    Mesh mesh = MakeBox(1.0f, 1.0f, 1.0f);
    Selection sel;
    sel.Resize(mesh);
    Check(BevelSelectedEdges(mesh, sel, 0.08f, 2, true), "empty selection bevels all edges");
    Check(IsClosedManifold(mesh), "empty selection bevel is closed");
  }
  // Document bevel respects the selected edge in edge mode.
  {
    Document doc;
    doc.SetMode(SelectionMode::Edge);
    doc.ClearSelection();
    doc.state.sel.edges.insert(EdgeKey(0, 1));
    Check(doc.Bevel(0.08f, 1), "document bevel on selected edge");
    Check(doc.state.objects[0].mesh.FaceCount() == 7, "document bevel only touched the selected edge");
    Check(doc.Undo() && doc.state.objects[0].mesh.FaceCount() == 6, "undo partial bevel");
  }
}

void TestBisect() {
  // Bisect a unit cube with a vertical plane at x = 0.25: volume is preserved and faces are split.
  {
    Mesh mesh = MakeBox(1.0f, 1.0f, 1.0f);
    Selection sel;
    sel.Resize(mesh);
    const int before = mesh.FaceCount();
    Check(BisectMesh(mesh, sel, {0.25f, 0.5f, 0.0f}, {1.0f, 0.0f, 0.0f}), "bisect cube");
    Check(mesh.FaceCount() > before, "bisect adds faces");
    float total = 0.0f;
    for (int f = 0; f < mesh.FaceCount(); ++f) {
      const auto& v = mesh.faces[f].v;
      for (size_t i = 1; i + 1 < v.size(); ++i) {
        total += Dot(mesh.positions[v[0]], Cross(mesh.positions[v[i]], mesh.positions[v[i + 1]])) / 6.0f;
      }
    }
    Check(Near(total, 1.0f, 1.0e-3f), "bisect preserves cube volume");
    bool anyOnPlane = false;
    for (const Vec3& p : mesh.positions) {
      if (std::fabs(p.x - 0.25f) < 1.0e-4f) anyOnPlane = true;
    }
    Check(anyOnPlane, "bisect creates vertices on the cutting plane");
    // A second cut on the same plane changes nothing.
    Selection sel2;
    sel2.Resize(mesh);
    Check(!BisectMesh(mesh, sel2, {0.25f, 0.5f, 0.0f}, {1.0f, 0.0f, 0.0f}), "bisect twice is a no-op");
  }
  // Diagonal plane through the cube splits triangles and keeps volume.
  {
    Mesh mesh = MakeBox(1.0f, 1.0f, 1.0f);
    Selection sel;
    sel.Resize(mesh);
    Check(BisectMesh(mesh, sel, {0.0f, 0.5f, 0.0f}, {1.0f, 0.0f, 1.0f}), "bisect cube diagonally");
    float total = 0.0f;
    for (int f = 0; f < mesh.FaceCount(); ++f) {
      const auto& v = mesh.faces[f].v;
      for (size_t i = 1; i + 1 < v.size(); ++i) {
        total += Dot(mesh.positions[v[0]], Cross(mesh.positions[v[i]], mesh.positions[v[i + 1]])) / 6.0f;
      }
    }
    Check(Near(total, 1.0f, 1.0e-3f), "diagonal bisect preserves volume");
  }
  // Screen-space bisect through the active object with undo.
  {
    Document doc;
    doc.viewportWidth = 1000.0f;
    doc.viewportHeight = 800.0f;
    doc.SetMode(SelectionMode::Face);
    const int before = doc.state.objects[0].mesh.FaceCount();
    Check(doc.BisectScreen(200.0f, 400.0f, 800.0f, 400.0f), "screen bisect cuts active object");
    Check(doc.state.objects[0].mesh.FaceCount() > before, "screen bisect splits faces");
    Check(doc.UndoLabel() == "Cortar malha", "bisect undo label");
    Check(doc.Undo() && doc.state.objects[0].mesh.FaceCount() == before, "undo bisect restores mesh");
    Check(!doc.BisectScreen(500.0f, 400.0f, 500.0f, 400.0f), "zero length bisect line is rejected");
  }
}

void TestBooleanBridgeAndClip() {
  // Mirror clipping keeps geometry on the positive side of the mirror plane.
  {
    Mesh mesh = MakeBox(1.0f, 1.0f, 1.0f);
    for (Vec3& p : mesh.positions) p.x += 0.2f;
    const Mesh open = MirrorMesh(mesh, 1, false);
    const Mesh clipped = MirrorMesh(mesh, 1, true);
    bool openHasCrossing = false;
    bool clipHasCrossing = false;
    for (const Vec3& p : open.positions) {
      if (std::fabs(std::fabs(p.x) - 0.3f) < 1.0e-3f) openHasCrossing = true;
    }
    for (const Vec3& p : clipped.positions) {
      if (std::fabs(std::fabs(p.x) - 0.3f) < 1.0e-3f) clipHasCrossing = true;
    }
    Check(openHasCrossing, "mirror without clip keeps geometry crossing the plane");
    Check(!clipHasCrossing, "mirror clip flattens geometry onto the plane");
  }

  auto volume = [](const Mesh& mesh) {
    float total = 0.0f;
    for (int f = 0; f < mesh.FaceCount(); ++f) {
      const auto& v = mesh.faces[f].v;
      for (size_t i = 1; i + 1 < v.size(); ++i) {
        const Vec3& a = mesh.positions[v[0]];
        const Vec3& b = mesh.positions[v[i]];
        const Vec3& c = mesh.positions[v[i + 1]];
        total += Dot(a, Cross(b, c)) / 6.0f;
      }
    }
    return std::fabs(total);
  };

  // Boolean modifier: two unit boxes overlapping by half on X.
  {
    Document doc;
    doc.AddPrimitive(static_cast<int>(PrimitiveType::Box));
    doc.SetActiveTransform({0.5f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f});
    doc.SelectObject(0);
    Check(doc.AddModifier(static_cast<int>(ModifierType::Boolean)), "add boolean modifier");
    Check(Near(doc.state.objects[0].modifiers[0].params[1], 1.0f), "boolean defaults to the other object");
    const float expected[3] = {1.5f, 0.5f, 0.5f};
    const char* names[3] = {"boolean union volume", "boolean difference volume", "boolean intersect volume"};
    for (int op = 0; op < 3; ++op) {
      Check(doc.SetModifierParam(0, 0, static_cast<float>(op)), "boolean set operation");
      const Mesh result = EvaluateObject(doc.state.objects[0], &doc.state.objects);
      Check(!result.faces.empty(), "boolean result has faces");
      Check(Near(volume(result), expected[op], 2.0e-2f), names[op]);
    }
    // Union bounds reach the shifted operand.
    doc.SetModifierParam(0, 0, 0.0f);
    const Mesh uni = EvaluateObject(doc.state.objects[0], &doc.state.objects);
    float maxX = -1.0e9f;
    for (const Vec3& p : uni.positions) maxX = std::max(maxX, p.x);
    Check(Near(maxX, 1.0f, 1.0e-2f), "boolean union uses target world transform");
    // Deleting the target disables the boolean without leaving a stale index.
    doc.SelectObject(1);
    doc.DeleteActiveObject();
    Check(Near(doc.state.objects[0].modifiers[0].params[1], -1.0f), "deleting target clears boolean reference");
    const Mesh solo = EvaluateObject(doc.state.objects[0], &doc.state.objects);
    Check(Near(volume(solo), 1.0f, 1.0e-2f), "boolean without target keeps base mesh");
  }

  // Bridge two separate quads into a closed box.
  {
    Mesh mesh;
    mesh.positions = {{-0.5f, 0.0f, -0.5f}, {0.5f, 0.0f, -0.5f}, {0.5f, 0.0f, 0.5f}, {-0.5f, 0.0f, 0.5f},
                      {-0.5f, 1.0f, -0.5f}, {0.5f, 1.0f, -0.5f}, {0.5f, 1.0f, 0.5f}, {-0.5f, 1.0f, 0.5f}};
    mesh.faces = {{{0, 1, 2, 3}}, {{4, 5, 6, 7}}};
    Selection sel;
    sel.Resize(mesh);
    sel.faces[0] = 1;
    sel.faces[1] = 1;
    Check(BridgeSelectedFaces(mesh, sel), "bridge faces succeeds");
    Check(mesh.FaceCount() == 4 && mesh.VertexCount() == 8, "bridge replaces two faces with four side quads");
    float area = 0.0f;
    bool outward = true;
    for (int f = 0; f < mesh.FaceCount(); ++f) {
      area += FaceArea(mesh, f);
      const Vec3 n = FaceNormal(mesh, f);
      const Vec3 c = FaceCentroid(mesh, f);
      if (Dot(n, Vec3{c.x, 0.0f, c.z}) <= 0.0f) outward = false;
    }
    Check(Near(area, 4.0f, 1.0e-3f), "bridge quads cover the four sides");
    Check(outward, "bridge quads face outward");
  }

  // Document level bridge op and undo.
  {
    Document doc;
    Mesh mesh;
    mesh.positions = {{-0.5f, 0.0f, -0.5f}, {0.5f, 0.0f, -0.5f}, {0.5f, 0.0f, 0.5f}, {-0.5f, 0.0f, 0.5f},
                      {-0.5f, 1.0f, -0.5f}, {0.5f, 1.0f, -0.5f}, {0.5f, 1.0f, 0.5f}, {-0.5f, 1.0f, 0.5f}};
    mesh.faces = {{{0, 1, 2, 3}}, {{4, 5, 6, 7}}};
    doc.state.objects[0].mesh = mesh;
    doc.SetMode(SelectionMode::Face);
    doc.SelectAll();
    Check(doc.BridgeFaces(), "document bridge faces");
    Check(doc.state.objects[0].mesh.FaceCount() == 4, "document bridge creates four side quads");
    Check(doc.UndoLabel() == "Criar ponte", "bridge undo label");
    Check(doc.Undo() && doc.state.objects[0].mesh.FaceCount() == 2, "undo bridge restores two faces");
  }
}

void TestModelingUpdate() {
  // New primitives.
  {
    const Mesh circle = MakeCircle(0.5f, 32);
    Check(circle.VertexCount() == 32 && circle.FaceCount() == 1, "circle counts");
    Check(FaceNormal(circle, 0).y > 0.99f, "circle faces up");
    const Aabb cb = MeshBounds(circle);
    Check(Near(cb.max.x, 0.5f, 1.0e-3f) && Near(cb.min.z, -0.5f, 1.0e-3f), "circle bounds");

    const Mesh grid = MakeGrid(2.0f, 2.0f, 4);
    Check(grid.VertexCount() == 25 && grid.FaceCount() == 16, "grid counts");
    Check(FaceNormal(grid, 0).y > 0.99f, "grid faces up");
    Check(IsClosedManifold(grid) == false, "grid is an open surface");

    const Mesh ico = MakeIcosphere(0.5f, 1);
    Check(ico.VertexCount() == 42 && ico.FaceCount() == 80, "icosphere counts");
    Check(IsClosedManifold(ico), "icosphere closed manifold");
    const Aabb ib = MeshBounds(ico);
    Check(Near(ib.min.y, 0.0f, 1.0e-3f) && Near(ib.max.y, 1.0f, 1.0e-3f), "icosphere rests on ground");
    bool radiusOk = true;
    for (const Vec3& p : ico.positions) {
      if (!Near(Length(p - Vec3{0.0f, 0.5f, 0.0f}), 0.5f, 1.0e-3f)) radiusOk = false;
    }
    Check(radiusOk, "icosphere points on radius");
    bool outward = true;
    for (int f = 0; f < ico.FaceCount(); ++f) {
      if (Dot(FaceNormal(ico, f), FaceCentroid(ico, f) - Vec3{0.0f, 0.5f, 0.0f}) <= 0.0f) outward = false;
    }
    Check(outward, "icosphere normals outward");
  }

  // Fill face from a boundary edge loop.
  {
    Mesh mesh = MakeBox();
    Selection sel;
    sel.Resize(mesh);
    sel.faces[4] = 1;
    Check(DeleteSelected(mesh, sel, SelectionMode::Face), "open box top");
    Check(mesh.FaceCount() == 5, "box has open hole");
    const Topology topo = BuildTopology(mesh);
    sel.Resize(mesh);
    int topEdges = 0;
    for (const Edge& e : topo.edges) {
      if (mesh.positions[e.a].y > 0.99f && mesh.positions[e.b].y > 0.99f) {
        sel.edges.insert(EdgeKey(e.a, e.b));
        topEdges++;
      }
    }
    Check(topEdges == 4, "hole boundary has four edges");
    int newFace = -1;
    Check(FillSelectedFace(mesh, sel, SelectionMode::Edge, &newFace), "fill face from edges");
    Check(mesh.FaceCount() == 6 && IsClosedManifold(mesh), "filled box closed manifold");
    Check(newFace >= 0 && FaceNormal(mesh, newFace).y > 0.9f, "filled face points up");
    Check(sel.FaceCount() == 1, "filled face selected");
  }
  {
    Mesh mesh = MakeBox();
    Selection sel;
    sel.Resize(mesh);
    sel.faces[4] = 1;
    Check(DeleteSelected(mesh, sel, SelectionMode::Face), "open box top for vertex fill");
    sel.Resize(mesh);
    for (int v = 0; v < mesh.VertexCount(); ++v) {
      if (mesh.positions[v].y > 0.99f) sel.verts[v] = 1;
    }
    sel.faces.assign(mesh.faces.size(), 0);
    Check(FillSelectedFace(mesh, sel, SelectionMode::Vertex), "fill face from vertices");
    Check(mesh.FaceCount() == 6 && IsClosedManifold(mesh), "vertex filled box manifold");
  }

  // Inflate selection along vertex normals.
  {
    Mesh mesh = MakeBox();
    Selection sel;
    sel.Resize(mesh);
    sel.faces[4] = 1;
    Check(InflateSelection(mesh, sel, SelectionMode::Face, 0.1f), "inflate selection runs");
    const Aabb b = MeshBounds(mesh);
    Check(b.max.y > 1.01f && b.max.y < 1.2f, "inflate moves top up");
    Check(IsClosedManifold(mesh), "inflated box manifold");
  }

  // Triangulate selected faces.
  {
    Mesh mesh = MakeBox();
    Selection sel;
    sel.Resize(mesh);
    sel.faces[4] = 1;
    Check(TriangulateSelectedFaces(mesh, sel), "triangulate selected runs");
    Check(mesh.FaceCount() == 7 && mesh.VertexCount() == 8, "triangulate turns one quad into two");
    Check(sel.FaceCount() == 2, "triangulate selects new triangles");
    Check(IsClosedManifold(mesh), "triangulated box manifold");
  }

  // Symmetrize an asymmetric mesh on X.
  {
    Mesh mesh = MakeBox();
    mesh.positions[4].x = -1.0f;
    Check(SymmetrizeMesh(mesh, 0), "symmetrize runs");
    const Aabb b = MeshBounds(mesh);
    Check(Near(b.min.x, -b.max.x, 1.0e-3f), "symmetrize mirrors bounds on x");
    Check(Near(b.max.x, 0.5f, 1.0e-3f), "symmetrize keeps positive side");
    Check(IsClosedManifold(mesh), "symmetrized mesh closed manifold");
  }

  // Document wrappers for new primitives and mesh operations.
  {
    Document doc;
    doc.AddPrimitive(static_cast<int>(PrimitiveType::Circle));
    Check(doc.state.objects.size() == 2 && doc.state.objects[1].name == "Círculo", "document adds circle");
    doc.AddPrimitive(static_cast<int>(PrimitiveType::Grid));
    Check(doc.state.objects.size() == 3 && doc.state.objects[2].name == "Grade", "document adds grid");
    doc.AddPrimitive(static_cast<int>(PrimitiveType::Icosphere));
    Check(doc.state.objects.size() == 4 && doc.state.objects[3].name == "Icossfera", "document adds icosphere");
    Check(doc.state.objects[3].mesh.VertexCount() == 42, "document icosphere vertex count");

    doc.SelectObject(0);
    doc.SetMode(SelectionMode::Face);
    doc.SelectAll();
    Check(doc.Inflate(0.1f), "document inflate runs");
    Check(doc.UndoLabel() == "Inflar seleção", "document inflate undo label");
    Check(doc.TriangulateFaces(), "document triangulate faces runs");
    Check(doc.state.objects[0].mesh.FaceCount() == 12, "document triangulate makes 12 faces");
    Check(doc.UndoLabel() == "Triangular faces", "document triangulate undo label");
    Check(doc.Undo() && doc.state.objects[0].mesh.FaceCount() == 6, "undo document triangulate");

    doc.SetMode(SelectionMode::Vertex);
    doc.state.objects[0].mesh.positions[4].x = -1.0f;
    Check(doc.Symmetrize(), "document symmetrize runs");
    Check(doc.UndoLabel() == "Simetrizar em X", "document symmetrize undo label");
    const Aabb sym = MeshBounds(doc.state.objects[0].mesh);
    Check(Near(sym.min.x, -sym.max.x, 1.0e-3f), "document symmetrize bounds match");
  }

  // Apply object transform bakes position, rotation and scale.
  {
    Document doc;
    Check(!doc.ApplyObjectTransform(), "identity transform is not applied");
    doc.SetActiveTransform({1.0f, 2.0f, 3.0f}, {0.0f, 90.0f, 0.0f}, {2.0f, 2.0f, 2.0f});
    Check(doc.ApplyObjectTransform(), "apply object transform runs");
    const Object& o = doc.state.objects[0];
    Check(LengthSq(o.position) < 1.0e-8f, "apply resets position");
    Check(Near(o.scale.x, 1.0f) && Near(o.scale.y, 1.0f) && Near(o.scale.z, 1.0f), "apply resets scale");
    Check(Near(o.rotation.w, 1.0f), "apply resets rotation");
    const Aabb b = MeshBounds(o.mesh);
    Check(Near(b.min.x, 0.0f, 1.0e-3f) && Near(b.max.x, 2.0f, 1.0e-3f), "apply bakes x bounds");
    Check(Near(b.min.y, 2.0f, 1.0e-3f) && Near(b.max.y, 4.0f, 1.0e-3f), "apply bakes y bounds");
    Check(Near(b.min.z, 2.0f, 1.0e-3f) && Near(b.max.z, 4.0f, 1.0e-3f), "apply bakes z bounds");
    Check(doc.Undo() && Near(doc.state.objects[0].position.y, 2.0f) && Near(doc.state.objects[0].scale.x, 2.0f),
          "undo apply transform");
  }

  // Center origin keeps geometry in place.
  {
    Document doc;
    Check(doc.CenterOriginToGeometry(), "center origin runs");
    const Object& o = doc.state.objects[0];
    const Aabb b = MeshBounds(o.mesh);
    Check(Near(b.min.x, -0.5f, 1.0e-3f) && Near(b.max.y, 0.5f, 1.0e-3f), "center origin moves mesh bounds");
    Check(Near(o.position.y, 0.5f, 1.0e-3f), "center origin compensates position");
  }

  // Drop to ground.
  {
    Document doc;
    doc.SetActiveTransform({1.0f, 3.0f, 2.0f}, {0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f});
    Check(doc.DropToGround(), "drop to ground runs");
    Check(Near(doc.state.objects[0].position.y, 0.0f, 1.0e-3f), "drop sets position y");
    Check(!doc.DropToGround(), "second drop is no-op");
  }

  // Dimensions set and expose in JSON.
  {
    Document doc;
    Check(doc.SetObjectDimensions(2.0f, 3.0f, 4.0f), "set object dimensions runs");
    const Object& o = doc.state.objects[0];
    Check(Near(o.scale.x, 2.0f) && Near(o.scale.y, 3.0f) && Near(o.scale.z, 4.0f), "dimensions set scale");
    const std::string json = doc.SceneJson();
    Check(json.find("\"dims\":[2.000,3.000,4.000]") != std::string::npos, "scene json exposes dimensions");
  }

  // Join visible objects and separate loose parts.
  {
    Document doc;
    doc.AddPrimitive(static_cast<int>(PrimitiveType::Sphere));
    doc.SetActiveTransform({2.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f});
    doc.SelectObject(0);
    const int cubeVerts = doc.state.objects[0].mesh.VertexCount();
    const int sphereVerts = doc.state.objects[1].mesh.VertexCount();
    const int sphereFaces = doc.state.objects[1].mesh.FaceCount();
    Check(doc.JoinVisibleObjects(), "join visible objects runs");
    Check(doc.state.objects.size() == 1 && doc.state.active == 0, "join leaves one object");
    Check(doc.state.objects[0].mesh.VertexCount() == cubeVerts + sphereVerts, "join merges vertices");
    Check(doc.state.objects[0].mesh.FaceCount() == 6 + sphereFaces, "join merges faces");
    const Aabb joined = MeshBounds(doc.state.objects[0].mesh);
    Check(joined.max.x > 2.2f, "join keeps world placement");
    Check(doc.Undo() && doc.state.objects.size() == 2, "undo join restores objects");

    Document sep;
    sep.AddPrimitive(static_cast<int>(PrimitiveType::Sphere));
    sep.SelectObject(0);
    Check(sep.JoinVisibleObjects(), "join before separate");
    Check(sep.SeparateLooseParts(), "separate loose parts runs");
    Check(sep.state.objects.size() == 2, "separate splits into two objects");
    Check(sep.state.objects[0].mesh.VertexCount() == cubeVerts, "separate keeps one part per object");
    Check(sep.state.objects[1].mesh.VertexCount() == sphereVerts, "separate copies loose part");
    Check(sep.Undo() && sep.state.objects.size() == 1, "undo separate restores single object");
  }
}

void TestModelingUpdateTwo() {
  // Poke faces.
  {
    Mesh mesh = MakeBox();
    Selection sel;
    sel.Resize(mesh);
    sel.faces[4] = 1;
    Check(PokeSelectedFaces(mesh, sel), "poke selected faces runs");
    Check(mesh.VertexCount() == 9 && mesh.FaceCount() == 9, "poke quad adds center and four tris");
    Check(sel.FaceCount() == 4, "poke selects new triangles");
    Check(IsClosedManifold(mesh), "poked box manifold");
    Check(DeleteSelected(mesh, sel, SelectionMode::Face) && mesh.FaceCount() == 5, "delete poked triangles");
  }

  // Fill holes.
  {
    Mesh box = MakeBox();
    Selection sel;
    sel.Resize(box);
    sel.faces[4] = 1;
    Check(DeleteSelected(box, sel, SelectionMode::Face), "open box for hole fill");
    Check(FillAllHoles(box) == 1, "fill holes adds one face");
    Check(box.FaceCount() == 6 && IsClosedManifold(box), "filled box closed manifold");
    Mesh plane = MakePlane(2.0f, 2.0f);
    Check(FillAllHoles(plane) == 0, "fill holes skips existing face");
  }

  // Separate selection into a new object.
  {
    Document doc;
    doc.SetMode(SelectionMode::Face);
    doc.state.sel.Resize(doc.state.objects[0].mesh);
    doc.state.sel.faces[4] = 1;
    Check(doc.SeparateSelection(), "separate selection runs");
    Check(doc.state.objects.size() == 2 && doc.state.active == 0, "separate creates one new object");
    Check(doc.state.objects[0].mesh.FaceCount() == 5, "separate keeps remaining faces");
    Check(doc.state.objects[1].mesh.FaceCount() == 1, "separate moves selected face");
    Check(doc.UndoLabel() == "Separar seleção", "separate undo label");
    Check(doc.Undo() && doc.state.objects.size() == 1 && doc.state.objects[0].mesh.FaceCount() == 6,
          "undo separate selection");
    doc.SelectAll();
    Check(!doc.SeparateSelection(), "separate refuses all faces");
  }

  // Modifiers: simple deform, cast, displace, weld and smooth.
  {
    Object obj;
    obj.mesh = MakeBox();
    Modifier twist;
    twist.type = ModifierType::SimpleDeform;
    twist.params = {0.0f, 1.0f, 90.0f, 0.0f};
    obj.modifiers = {twist};
    const Mesh twisted = EvaluateObject(obj, nullptr);
    Check(twisted.VertexCount() == 8, "twist keeps vertex count");
    float moved = 0.0f;
    for (int i = 0; i < 8; ++i) moved = std::max(moved, Length(twisted.positions[i] - obj.mesh.positions[i]));
    Check(moved > 0.1f, "twist moves vertices around axis");
    Check(Near(MeshBounds(twisted).max.y, 1.0f, 1.0e-3f), "twist keeps height");
    Modifier taper;
    taper.type = ModifierType::SimpleDeform;
    taper.params = {1.0f, 1.0f, 0.5f, 0.0f};
    obj.modifiers = {taper};
    const Mesh tapered = EvaluateObject(obj, nullptr);
    float topWidth = 0.0f;
    float bottomWidth = 0.0f;
    for (const Vec3& p : tapered.positions) {
      if (p.y > 0.99f) topWidth = std::max(topWidth, std::fabs(p.x));
      if (p.y < 0.01f) bottomWidth = std::max(bottomWidth, std::fabs(p.x));
    }
    Check(topWidth > bottomWidth + 0.05f, "taper widens top and narrows bottom");

    Modifier cast;
    cast.type = ModifierType::Cast;
    cast.params = {0.0f, 1.0f, 0.0f, 0.0f};
    obj.modifiers = {cast};
    const Mesh casted = EvaluateObject(obj, nullptr);
    bool onSphere = true;
    for (const Vec3& p : casted.positions) {
      if (!Near(Length(p - Vec3{0.0f, 0.5f, 0.0f}), 0.5f, 1.0e-3f)) onSphere = false;
    }
    Check(onSphere, "cast maps cube to sphere of same radius");

    Modifier displace;
    displace.type = ModifierType::Displace;
    displace.params = {0.1f, 0.0f, 0.0f, 0.0f};
    obj.modifiers = {displace};
    const Mesh displaced = EvaluateObject(obj, nullptr);
    const Aabb db = MeshBounds(displaced);
    float displacedMax = 0.0f;
    for (int i = 0; i < displaced.VertexCount(); ++i) {
      displacedMax = std::max(displacedMax, Length(displaced.positions[i] - obj.mesh.positions[i]));
    }
    Check(displacedMax > 0.005f && displacedMax <= 0.1f + 1.0e-3f, "displace moves along normals by up to strength");
    Check(db.max.y <= 1.1f + 1.0e-3f && db.min.y >= -0.1f - 1.0e-3f, "displace respects strength bounds");

    Mesh weld;
    weld.positions = {{0.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 1.0f},
                      {0.001f, 0.0f, 0.0f}, {1.001f, 0.0f, 0.0f}, {1.001f, 0.0f, 1.0f}, {0.001f, 0.0f, 1.0f}};
    weld.faces = {{{0, 1, 2, 3}}, {{4, 5, 6, 7}}};
    Object weldObj;
    weldObj.mesh = weld;
    Modifier weldMod;
    weldMod.type = ModifierType::Weld;
    weldMod.params = {0.01f, 0.0f, 0.0f, 0.0f};
    weldObj.modifiers = {weldMod};
    const Mesh welded = EvaluateObject(weldObj, nullptr);
    Check(welded.VertexCount() == 4, "weld modifier merges close vertices");

    Modifier smooth;
    smooth.type = ModifierType::Smooth;
    smooth.params = {2.0f, 0.5f, 0.0f, 0.0f};
    obj.modifiers = {smooth};
    const Mesh smoothed = EvaluateObject(obj, nullptr);
    const Aabb sb = MeshBounds(smoothed);
    Check(sb.max.x < 0.5f && sb.min.x > -0.5f && sb.max.y < 1.0f, "smooth modifier relaxes corners");
    Check(smoothed.VertexCount() == 8 && smoothed.FaceCount() == 6, "smooth keeps topology");

    Document doc;
    Check(doc.AddModifier(static_cast<int>(ModifierType::SimpleDeform)), "document adds simple deform");
    Check(doc.state.objects[0].modifiers.size() == 1 && Near(doc.state.objects[0].modifiers[0].params[2], 90.0f),
          "simple deform defaults to twist 90");
    Check(doc.SetModifierParam(0, 0, 1.0f) && Near(doc.state.objects[0].modifiers[0].params[2], 0.2f),
          "switching to taper resets factor");
    Check(doc.SetModifierParam(0, 2, 0.5f) && Near(doc.state.objects[0].modifiers[0].params[2], 0.5f),
          "taper factor accepted");
    Check(doc.AddModifier(static_cast<int>(ModifierType::Smooth)) && doc.ApplyModifiers() &&
              doc.state.objects[0].modifiers.empty(),
          "apply new modifiers");
  }

  // Document poke and fill holes wrappers.
  {
    Document doc;
    doc.SetMode(SelectionMode::Face);
    doc.SelectAll();
    Check(doc.PokeFaces(), "document poke runs");
    Check(doc.state.objects[0].mesh.FaceCount() == 24 && doc.UndoLabel() == "Poke faces", "document poke result");
    Check(doc.Undo() && doc.state.objects[0].mesh.FaceCount() == 6, "undo document poke");
    doc.state.objects[0].mesh.positions[0].x = 0.0f;
    Selection sel;
    sel.Resize(doc.state.objects[0].mesh);
    sel.faces[4] = 1;
    Check(DeleteSelected(doc.state.objects[0].mesh, sel, SelectionMode::Face), "open doc box for fill holes");
    Check(doc.FillHoles(), "document fill holes runs");
    Check(doc.UndoLabel() == "Preencher buracos", "document fill holes undo label");
  }
}

void TestSculpting() {
  // Vertex normals.
  {
    const Mesh box = MakeBox();
    const std::vector<Vec3> normals = ComputeVertexNormals(box);
    Check(normals.size() == box.positions.size(), "vertex normals count");
    const Vec3 center{0.0f, 0.5f, 0.0f};
    for (int i = 0; i < box.VertexCount(); ++i) {
      Check(Near(Length(normals[i]), 1.0f, 1.0e-3f), "vertex normals normalized");
      Check(Dot(normals[i], box.positions[i] - center) > 0.0f, "box vertex normals outward");
    }
  }

  // Draw and subtract on a grid.
  {
    Mesh grid = MakeGrid(2.0f, 2.0f, 8);
    int centerVertex = -1;
    for (int i = 0; i < grid.VertexCount(); ++i) {
      const Vec3& p = grid.positions[i];
      if (std::fabs(p.x) < 1.0e-3f && std::fabs(p.z) < 1.0e-3f) centerVertex = i;
    }
    Check(centerVertex >= 0, "grid center vertex exists");
    const Vec3 center = grid.positions[centerVertex];
    const float farBefore = grid.positions[0].y;
    Check(ApplySculptBrush(grid, static_cast<int>(SculptBrush::Draw), center, {0.0f, 1.0f, 0.0f}, 0.5f, 1.0f, false),
          "draw brush moves vertices");
    Check(grid.positions[centerVertex].y > 0.02f, "draw raises center");
    Check(Near(grid.positions[0].y, farBefore), "draw keeps far vertices");
    const float afterDraw = grid.positions[centerVertex].y;
    Check(ApplySculptBrush(grid, static_cast<int>(SculptBrush::Draw), center, {0.0f, 1.0f, 0.0f}, 0.5f, 1.0f, true),
          "subtract draw moves vertices");
    Check(grid.positions[centerVertex].y < afterDraw, "subtract lowers center");
  }

  // Inflate, smooth, flatten, pinch, twist, clay and grab.
  {
    Mesh box = MakeBox();
    Check(ApplySculptBrush(box, static_cast<int>(SculptBrush::Inflate), {0.5f, 0.5f, 0.5f}, {1.0f, 0.0f, 0.0f},
                           2.0f, 1.0f, false),
          "inflate brush moves vertices");
    const Aabb inflated = MeshBounds(box);
    Check(inflated.max.x > 0.5f && inflated.min.x < -0.5f, "inflate grows box bounds");

    Mesh smoothBox = MakeBox();
    Check(ApplySculptBrush(smoothBox, static_cast<int>(SculptBrush::Smooth), {0.0f, 0.5f, 0.0f},
                           {0.0f, 1.0f, 0.0f}, 2.0f, 1.0f, false),
          "smooth brush runs");
    const Aabb smoothed = MeshBounds(smoothBox);
    Check(smoothed.max.x < 0.5f && smoothed.min.x > -0.5f && smoothed.max.y < 1.0f, "smooth relaxes box");

    Mesh flatGrid = MakeGrid(2.0f, 2.0f, 4);
    for (Vec3& p : flatGrid.positions) {
      if (std::fabs(p.x) < 0.01f && std::fabs(p.z) < 0.01f) p.y = 0.4f;
    }
    Check(ApplySculptBrush(flatGrid, static_cast<int>(SculptBrush::Flatten), {0.0f, 0.0f, 0.0f},
                           {0.0f, 1.0f, 0.0f}, 1.0f, 1.0f, false),
          "flatten brush runs");
    float maxY = 0.0f;
    for (const Vec3& p : flatGrid.positions) maxY = std::max(maxY, p.y);
    Check(maxY < 0.4f, "flatten lowers spike");

    Mesh pinchGrid = MakeGrid(2.0f, 2.0f, 8);
    float radiusBefore = 0.0f;
    float radiusAfter = 0.0f;
    Check(ApplySculptBrush(pinchGrid, static_cast<int>(SculptBrush::Pinch), {0.0f, 0.0f, 0.0f},
                           {0.0f, 1.0f, 0.0f}, 1.0f, 1.0f, false),
          "pinch brush runs");
    for (const Vec3& p : pinchGrid.positions) {
      const float rr = std::sqrt(p.x * p.x + p.z * p.z);
      if (rr < 0.88f) radiusAfter = std::max(radiusAfter, rr);
    }
    const Mesh freshGrid = MakeGrid(2.0f, 2.0f, 8);
    for (const Vec3& p : freshGrid.positions) {
      const float rr = std::sqrt(p.x * p.x + p.z * p.z);
      if (rr < 0.88f) radiusBefore = std::max(radiusBefore, rr);
    }
    Check(radiusAfter < radiusBefore, "pinch gathers vertices toward center");

    Mesh twistBox = MakeBox();
    const Vec3 beforeCorner = twistBox.positions[0];
    Check(ApplySculptBrush(twistBox, static_cast<int>(SculptBrush::Twist), {0.0f, 0.5f, 0.0f},
                           {0.0f, 1.0f, 0.0f}, 2.0f, 1.0f, false),
          "twist brush runs");
    Check(Length(twistBox.positions[0] - beforeCorner) > 0.05f, "twist rotates vertices");
    Check(Near(twistBox.positions[0].y, beforeCorner.y), "twist keeps height");

    Mesh clayGrid = MakeGrid(2.0f, 2.0f, 8);
    int clayCenter = 0;
    for (int i = 0; i < clayGrid.VertexCount(); ++i) {
      if (std::fabs(clayGrid.positions[i].x) < 1.0e-3f && std::fabs(clayGrid.positions[i].z) < 1.0e-3f) clayCenter = i;
    }
    Check(ApplySculptBrush(clayGrid, static_cast<int>(SculptBrush::Clay), {0.0f, 0.0f, 0.0f},
                           {0.0f, 1.0f, 0.0f}, 0.5f, 1.0f, false),
          "clay brush runs");
    Check(clayGrid.positions[clayCenter].y > 0.01f, "clay raises center");

    Mesh grabBox = MakeBox();
    Check(ApplySculptBrush(grabBox, static_cast<int>(SculptBrush::Grab), {0.0f, 1.0f, 0.0f},
                           {0.0f, 1.0f, 0.0f}, 1.0f, 1.0f, false, {0.0f, 0.4f, 0.0f}),
          "grab brush runs");
    float topY = 0.0f;
    float bottomY = 2.0f;
    for (const Vec3& p : grabBox.positions) {
      topY = std::max(topY, p.y);
      bottomY = std::min(bottomY, p.y);
    }
    Check(topY > 1.05f && Near(bottomY, 0.0f), "grab pulls top and keeps bottom");
  }

  // Voxel remesh produces a closed, outward oriented surface.
  {
    const Mesh remeshed = VoxelRemeshMesh(MakeBox(1.0f, 1.0f, 1.0f), 0.25f);
    Check(!remeshed.Empty(), "voxel remesh produces mesh");
    Check(IsClosedManifold(remeshed), "voxel remesh closed manifold");
    Check(remeshed.VertexCount() > 8 && remeshed.FaceCount() > 6, "voxel remesh adds detail");
    const Aabb bounds = MeshBounds(remeshed);
    Check(bounds.min.x < -0.35f && bounds.max.x > 0.35f && bounds.max.y > 0.85f && bounds.min.y < 0.15f,
          "voxel remesh keeps shape bounds");
    const Vec3 center{0.0f, 0.5f, 0.0f};
    bool outward = true;
    for (int f = 0; f < remeshed.FaceCount(); ++f) {
      if (Dot(FaceNormal(remeshed, f), FaceCentroid(remeshed, f) - center) <= 0.0f) outward = false;
    }
    Check(outward, "voxel remesh faces point outward");
    const Mesh sphereRemesh = VoxelRemeshMesh(MakeSphere(0.5f, 16, 8), 0.2f);
    Check(!sphereRemesh.Empty() && IsClosedManifold(sphereRemesh), "voxel remesh sphere closed");
  }

  // Document sculpt stroke, symmetry and undo.
  {
    Document doc;
    doc.viewportWidth = 800.0f;
    doc.viewportHeight = 600.0f;
    doc.state.objects[0].mesh = MakeGrid(2.0f, 2.0f, 16);
    doc.state.active = 0;
    doc.FrameAll();
    doc.SetSculptMode(true);
    Check(doc.SculptMode(), "sculpt mode toggles on");
    Check(doc.SceneJson().find("\"sculpt\":true") != std::string::npos, "scene json reports sculpt mode");
    Mesh& mesh = doc.state.objects[0].mesh;
    int rightIndex = -1;
    int leftIndex = -1;
    for (int i = 0; i < mesh.VertexCount(); ++i) {
      const Vec3& p = mesh.positions[i];
      if (std::fabs(p.z) < 1.0e-4f && std::fabs(p.x - 0.5f) < 1.0e-3f) rightIndex = i;
      if (std::fabs(p.z) < 1.0e-4f && std::fabs(p.x + 0.5f) < 1.0e-3f) leftIndex = i;
    }
    Check(rightIndex >= 0 && leftIndex >= 0, "grid has symmetric vertices");
    float sx = 0.0f;
    float sy = 0.0f;
    Project(doc, mesh.positions[rightIndex], &sx, &sy);
    const float radiusPx = 34.0f * 3.0f;
    Check(doc.BeginSculptStroke(sx, sy, static_cast<int>(SculptBrush::Draw), radiusPx, 1.0f, false, true),
          "document sculpt stroke starts on surface");
    Check(doc.SculptStroke(sx + 1.0f, sy, static_cast<int>(SculptBrush::Draw), radiusPx, 1.0f, false, true),
          "document sculpt stroke continues");
    const bool changed = doc.EndSculptStroke(true);
    Check(changed, "document sculpt stroke changes mesh");
    Check(mesh.positions[rightIndex].y > 0.005f, "sculpt raises touched right vertex");
    Check(Near(mesh.positions[leftIndex].y, mesh.positions[rightIndex].y, 1.0e-3f),
          "sculpt symmetry mirrors displacement");
    Check(doc.UndoLabel() == "Esculpir", "sculpt undo label");
    Check(doc.Undo(), "undo sculpt stroke");
    Check(Near(doc.state.objects[0].mesh.positions[rightIndex].y, 0.0f) &&
              Near(doc.state.objects[0].mesh.positions[leftIndex].y, 0.0f),
          "undo restores sculpt vertices");
    doc.SetSculptMode(false);
    Check(!doc.SculptMode(), "sculpt mode toggles off");

    doc.state.objects[0].mesh = MakeGrid(2.0f, 2.0f, 16);
    doc.state.objects[0].position = {0.0f, 0.0f, 0.0f};
    doc.FrameAll();
    doc.SetSculptMode(true);
    Mesh& grid = doc.state.objects[0].mesh;
    for (int i = 0; i < grid.VertexCount(); ++i) {
      const Vec3& p = grid.positions[i];
      if (std::fabs(p.z) < 1.0e-4f && std::fabs(p.x - 0.5f) < 1.0e-3f) rightIndex = i;
      if (std::fabs(p.z) < 1.0e-4f && std::fabs(p.x + 0.5f) < 1.0e-3f) leftIndex = i;
    }
    Project(doc, grid.positions[rightIndex], &sx, &sy);
    Check(doc.BeginSculptStroke(sx, sy, static_cast<int>(SculptBrush::Grab), radiusPx, 1.0f, false, true),
          "grab stroke starts");
    Check(doc.SculptStroke(sx, sy - 24.0f, static_cast<int>(SculptBrush::Grab), radiusPx, 1.0f, false, true),
          "grab stroke drags");
    Check(doc.EndSculptStroke(true), "grab stroke commits");
    Check(doc.state.objects[0].mesh.positions[rightIndex].z < -0.01f, "grab moves right vertex forward");
    Check(doc.state.objects[0].mesh.positions[leftIndex].z < -0.01f, "grab keeps drag direction on mirrored side");
    Check(doc.Undo() && Near(doc.state.objects[0].mesh.positions[rightIndex].z, 0.0f), "undo grab stroke");
    doc.SetSculptMode(false);

    // Remesh and subdivide document operations.
    Document remeshDoc;
    remeshDoc.SetSculptMode(true);
    Check(remeshDoc.SculptRemesh(0.25f), "document sculpt remesh runs");
    Check(remeshDoc.state.objects[0].mesh.FaceCount() > 6 && remeshDoc.UndoLabel() == "Remalhagem por voxels",
          "document sculpt remesh commits");
    Check(remeshDoc.Undo() && remeshDoc.state.objects[0].mesh.FaceCount() == 6, "undo sculpt remesh");
    Check(remeshDoc.SculptSubdivide(), "document sculpt subdivide runs");
    Check(remeshDoc.state.objects[0].mesh.FaceCount() == 24 &&
              remeshDoc.UndoLabel() == "Subdividir para escultura",
          "document sculpt subdivide commits");
    Check(remeshDoc.Undo() && remeshDoc.state.objects[0].mesh.FaceCount() == 6, "undo sculpt subdivide");
  }

  // Overlay ring and clean lines in sculpt mode.
  {
    Document doc;
    doc.viewportWidth = 800.0f;
    doc.viewportHeight = 600.0f;
    doc.SetSculptMode(true);
    doc.BuildLines();
    Check(doc.lineVertices.empty(), "sculpt mode hides wireframe lines");
    doc.BuildPoints();
    Check(doc.pointVertices.empty(), "sculpt mode hides vertex points");
    float sx = 0.0f;
    float sy = 0.0f;
    Project(doc, {0.0f, 0.5f, 0.0f}, &sx, &sy);
    doc.state.objects[0].mesh = MakeBox();
    doc.FrameAll();
    Project(doc, {0.0f, 1.0f, 0.0f}, &sx, &sy);
    doc.state.objects[0].position = {0.0f, 0.0f, 0.0f};
    Check(doc.BeginSculptStroke(sx, sy, static_cast<int>(SculptBrush::Draw), 60.0f, 0.5f, false, false),
          "sculpt starts for overlay test");
    doc.BuildOverlay();
    Check(!doc.overlayVertices.empty(), "sculpt overlay ring is emitted");
    doc.EndSculptStroke(false);
    doc.SetSculptMode(false);
    doc.BuildLines();
    Check(!doc.lineVertices.empty(), "leaving sculpt mode restores wireframe");
  }
}

template <typename T>
void TestWritePod(std::ostream& out, const T& value) {
  out.write(reinterpret_cast<const char*>(&value), sizeof(T));
}

void TestWriteString(std::ostream& out, const std::string& text) {
  const uint32_t len = static_cast<uint32_t>(text.size());
  TestWritePod(out, len);
  out.write(text.data(), static_cast<std::streamsize>(len));
}

void WriteLegacyProject(const std::string& path, uint32_t version, bool legacyArmature = false) {
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  const char magic[8] = {'C', 'A', 'L', 'I', 'G', 'O', '1', '\0'};
  out.write(magic, 8);
  TestWritePod(out, version);
  TestWriteString(out, "Legado");
  const uint32_t objectCount = 1;
  TestWritePod(out, objectCount);
  TestWriteString(out, "Tri");
  const float f = 0.0f;
  if (version >= 9) {
    TestWriteString(out, "");
    TestWritePod(out, 1.0f);  // text size
    if (version >= 10) TestWritePod(out, static_cast<int32_t>(-1));
    TestWritePod(out, static_cast<uint8_t>(0));  // text
    if (version >= 10) {
      TestWritePod(out, static_cast<uint8_t>(legacyArmature ? 1 : 0));  // armature
      TestWritePod(out, static_cast<uint8_t>(0));  // pose mode
      TestWritePod(out, static_cast<int32_t>(1));  // current frame
      TestWritePod(out, static_cast<int32_t>(1));  // frame start
      TestWritePod(out, static_cast<int32_t>(120)); // frame end
      TestWritePod(out, 24.0f);                    // FPS
      const uint32_t boneCount = legacyArmature ? 1u : 0u;
      TestWritePod(out, boneCount);
      if (legacyArmature) {
        TestWriteString(out, "LegacyRoot");
        const float headTail[6] = {0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f};
        for (float value : headTail) TestWritePod(out, value);
        const float rotationScale[6] = {10.0f, 20.0f, 30.0f, 1.0f, 1.0f, 1.0f};
        for (float value : rotationScale) TestWritePod(out, value);
        TestWritePod(out, static_cast<int32_t>(-1));
        TestWritePod(out, static_cast<uint8_t>(0));
        if (version >= 11) {
          TestWritePod(out, static_cast<uint8_t>(1));  // skin matrices
          for (int matrix = 0; matrix < 3; ++matrix) {
            for (int i = 0; i < 16; ++i) TestWritePod(out, (i % 5) == 0 ? 1.0f : 0.0f);
          }
          TestWritePod(out, 0.0f); TestWritePod(out, 0.0f); TestWritePod(out, 0.0f);
          TestWritePod(out, 0.0f); TestWritePod(out, 0.0f); TestWritePod(out, 0.0f); TestWritePod(out, 1.0f);
          TestWritePod(out, 1.0f); TestWritePod(out, 1.0f); TestWritePod(out, 1.0f);
        }
      }
      TestWritePod(out, static_cast<uint32_t>(legacyArmature ? 1 : 0)); // legacy animation track count
      if (legacyArmature) {
        TestWritePod(out, static_cast<uint32_t>(1)); // keys
        TestWritePod(out, static_cast<int32_t>(7));
        TestWritePod(out, 10.0f); TestWritePod(out, 20.0f); TestWritePod(out, 30.0f);
        TestWritePod(out, 3.0f); TestWritePod(out, 4.0f); TestWritePod(out, 5.0f);
        TestWritePod(out, 1.0f); TestWritePod(out, 1.0f); TestWritePod(out, 1.0f);
        if (version >= 11) {
          TestWritePod(out, static_cast<uint8_t>(1));
          TestWritePod(out, 0.0f); TestWritePod(out, 0.0f); TestWritePod(out, 0.0f); TestWritePod(out, 1.0f);
        }
      }
    }
  }
  if (version >= 9) {
    TestWritePod(out, static_cast<uint8_t>(0)); // isCurve
    TestWritePod(out, static_cast<uint8_t>(0)); // curveClosed
    TestWritePod(out, static_cast<int32_t>(12));
    TestWritePod(out, static_cast<int32_t>(6));
    TestWritePod(out, static_cast<uint32_t>(0)); // curve points
  }
  for (int i = 0; i < 3; ++i) TestWritePod(out, f);
  TestWritePod(out, f); TestWritePod(out, f); TestWritePod(out, f); TestWritePod(out, 1.0f);
  TestWritePod(out, 1.0f); TestWritePod(out, 1.0f); TestWritePod(out, 1.0f);
  TestWritePod(out, 0.8f); TestWritePod(out, 0.7f); TestWritePod(out, 0.6f);
  TestWritePod(out, 0.5f); TestWritePod(out, 0.1f);
  const uint8_t visible = 1;
  TestWritePod(out, visible);
  if (version >= 2) {
    const uint8_t shading = 1;
    TestWritePod(out, shading);
  }
  const uint32_t modifierCount = 0;
  TestWritePod(out, modifierCount);
  const uint32_t vertexCount = 3;
  TestWritePod(out, vertexCount);
  const float verts[9] = {0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f};
  for (float v : verts) TestWritePod(out, v);
  const uint32_t faceCount = 1;
  TestWritePod(out, faceCount);
  const uint32_t n = 3;
  TestWritePod(out, n);
  for (int32_t i = 0; i < 3; ++i) TestWritePod(out, i);
  if (version >= 4) {
    const int32_t parent = -1;
    TestWritePod(out, parent);
    TestWritePod(out, static_cast<uint32_t>(0));  // collection
    TestWritePod(out, static_cast<uint32_t>(0));  // active material slot
    TestWritePod(out, static_cast<uint32_t>(0));  // extra materials
    TestWritePod(out, static_cast<uint32_t>(0));  // corner UV
    TestWritePod(out, static_cast<uint32_t>(0));  // corner colors
    TestWritePod(out, static_cast<uint32_t>(0));  // corner normals
    if (version >= 6) {
      TestWritePod(out, static_cast<uint32_t>(0));  // UV layers
      TestWritePod(out, static_cast<int32_t>(0));   // active UV layer
    }
    TestWritePod(out, static_cast<uint32_t>(0));  // face material
    TestWritePod(out, static_cast<uint32_t>(0));  // edge attributes
    TestWritePod(out, static_cast<uint32_t>(0));  // vertex groups
  }
  if (version >= 7) {
    for (int i = 0; i < 3; ++i) TestWritePod(out, f);  // emissive
    TestWritePod(out, 0.0f);                            // emission strength
    TestWritePod(out, 1.0f);                            // opacity
    for (int i = 0; i < 4; ++i) TestWritePod(out, static_cast<int32_t>(-1));  // images
    TestWritePod(out, 1.0f);                            // normal strength
    TestWritePod(out, 1.0f);                            // occlusion strength
    TestWritePod(out, static_cast<int32_t>(0));         // map mode
    TestWritePod(out, 1.0f); TestWritePod(out, 1.0f);   // scale
    TestWritePod(out, 0.0f); TestWritePod(out, 0.0f);   // offset
    TestWritePod(out, 0.0f);                            // rotation
    const uint8_t useNodes = 0;
    TestWritePod(out, useNodes);
    TestWritePod(out, static_cast<uint32_t>(0));  // nodes
    TestWritePod(out, static_cast<uint32_t>(0));  // links
  }
  if (version >= 8) {
    TestWritePod(out, static_cast<int32_t>(-1));  // active paint layer
    TestWritePod(out, 0.8f); TestWritePod(out, 0.7f); TestWritePod(out, 0.6f);  // base color
    TestWritePod(out, static_cast<int32_t>(-1));  // base image
    TestWritePod(out, static_cast<uint32_t>(0));  // paint layers
  }
  const uint32_t active = 0;
  const uint32_t mode = 0;
  TestWritePod(out, active);
  TestWritePod(out, mode);
  for (int i = 0; i < 3; ++i) TestWritePod(out, f);
  TestWritePod(out, 0.65f); TestWritePod(out, 0.48f); TestWritePod(out, 4.2f); TestWritePod(out, 45.0f);
  const uint8_t ortho = 0;
  TestWritePod(out, ortho);
  if (version >= 3) {
    for (int i = 0; i < 3; ++i) TestWritePod(out, f);
    TestWritePod(out, 0.6f); TestWritePod(out, 0.4f); TestWritePod(out, 5.0f); TestWritePod(out, 42.0f);
    const uint8_t sceneOrtho = 0;
    TestWritePod(out, sceneOrtho);
    const int32_t activeLight = -1;
    TestWritePod(out, activeLight);
    const uint32_t lightCount = 0;
    TestWritePod(out, lightCount);
  }
  if (version >= 4) {
    TestWritePod(out, static_cast<uint32_t>(1));  // collections
    TestWriteString(out, "Cena");
    const uint8_t collectionVisible = 1;
    TestWritePod(out, collectionVisible);
    TestWritePod(out, static_cast<uint32_t>(0));  // images
  }
  if (version >= 5) {
    TestWritePod(out, static_cast<uint32_t>(0));  // modifier presets
  }
}

void TestPhase2SculptAndHierarchy() {
  // Hierarchy with an empty root and two nested mesh children survives GLB export/import.
  {
    Document doc;
    doc.state.objects[0] = Object{};
    doc.state.objects[0].name = "Raiz";
    doc.state.objects[0].position = {1.0f, 0.0f, 0.0f};
    Object corpo;
    corpo.name = "Corpo";
    corpo.mesh = MakeBox();
    corpo.parent = 0;
    corpo.position = {0.0f, 2.0f, 0.0f};
    doc.state.objects.push_back(corpo);
    Object filho;
    filho.name = "Filho";
    filho.mesh = MakeSphere(0.5f, 8, 4);
    filho.parent = 1;
    filho.position = {0.5f, 0.0f, 0.0f};
    doc.state.objects.push_back(filho);
    doc.state.active = 1;
    const std::string path = "/tmp/caligo_modeler_phase2_hierarchy.glb";
    Check(doc.ExportModel(path, 2), "phase2 export hierarchy glb");
    Document imported;
    imported.viewportWidth = 800.0f;
    imported.viewportHeight = 600.0f;
    const size_t base = imported.state.objects.size();
    Check(imported.ImportModel(path, 2), "phase2 import hierarchy glb");
    Check(imported.state.objects.size() == base + 4, "hierarchy import keeps empty root and children under main root");
    if (imported.state.objects.size() == base + 4) {
      const Object& mainRoot = imported.state.objects[base];
      const Object& root = imported.state.objects[base + 1];
      const Object& body = imported.state.objects[base + 2];
      const Object& child = imported.state.objects[base + 3];
      Check(mainRoot.mesh.Empty() && root.name == "Raiz" && root.mesh.Empty(),
            "empty hierarchy node imported under main root");
      Check(root.parent == static_cast<int>(base) && body.parent == static_cast<int>(base + 1) &&
                child.parent == static_cast<int>(base + 2),
            "imported hierarchy keeps parent links");
      Check(Near(body.position.y, 2.0f, 1.0e-2f) && Near(child.position.x, 0.5f, 1.0e-2f),
            "imported hierarchy keeps local transforms");
      Check(body.mesh.FaceCount() == 12 && child.mesh.FaceCount() > 0, "imported hierarchy keeps meshes");
      const WorldBounds bounds = ComputeWorldBounds(imported, base);
      const Vec3 size = bounds.mx - bounds.mn;
      const float maxDim = std::max(size.x, std::max(size.y, size.z));
      Check(bounds.valid && std::fabs(maxDim - 2.0f) < 1.0e-2f, "hierarchy normalization uses world bounds");
    }
  }

  // Multi-primitive glTF node merges primitives into one object with material slots.
  {
    std::vector<uint8_t> bytes;
    auto pushFloat = [&](float v) {
      uint8_t b[4];
      std::memcpy(b, &v, 4);
      bytes.insert(bytes.end(), b, b + 4);
    };
    auto pushU16 = [&](uint16_t v) {
      uint8_t b[2];
      std::memcpy(b, &v, 2);
      bytes.insert(bytes.end(), b, b + 2);
    };
    const float verts[6][3] = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {2, 0, 0}, {3, 0, 0}, {2, 1, 0}};
    for (const auto& v : verts) {
      pushFloat(v[0]);
      pushFloat(v[1]);
      pushFloat(v[2]);
    }
    for (uint16_t i = 0; i < 3; ++i) pushU16(i);
    const std::string b64 = Base64Encode(bytes.data(), bytes.size());
    const std::string gltf =
        "{\"asset\":{\"version\":\"2.0\"},\"scene\":0,\"scenes\":[{\"nodes\":[0]}],"
        "\"nodes\":[{\"name\":\"Combinado\",\"mesh\":0}],"
        "\"meshes\":[{\"name\":\"DuasPartes\",\"primitives\":["
        "{\"attributes\":{\"POSITION\":0},\"indices\":2,\"material\":0},"
        "{\"attributes\":{\"POSITION\":1},\"indices\":2,\"material\":1}]}],"
        "\"materials\":[{\"pbrMetallicRoughness\":{\"baseColorFactor\":[0.9,0.1,0.1,1]}},"
        "{\"pbrMetallicRoughness\":{\"baseColorFactor\":[0.1,0.1,0.9,1]}}],"
        "\"accessors\":["
        "{\"bufferView\":0,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\"},"
        "{\"bufferView\":1,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\"},"
        "{\"bufferView\":2,\"componentType\":5123,\"count\":3,\"type\":\"SCALAR\"}],"
        "\"bufferViews\":[{\"buffer\":0,\"byteOffset\":0,\"byteLength\":36},"
        "{\"buffer\":0,\"byteOffset\":36,\"byteLength\":36},"
        "{\"buffer\":0,\"byteOffset\":72,\"byteLength\":6}],"
        "\"buffers\":[{\"byteLength\":78,\"uri\":\"data:application/octet-stream;base64," + b64 + "\"}]}";
    const std::string path = "/tmp/caligo_modeler_phase2_multiprim.gltf";
    {
      std::ofstream out(path, std::ios::binary);
      out << gltf;
    }
    Document imported;
    imported.viewportWidth = 800.0f;
    imported.viewportHeight = 600.0f;
    const size_t base = imported.state.objects.size();
    Check(imported.ImportModel(path, 3), "multi-primitive gltf imports");
    Check(imported.state.objects.size() == base + 2, "multi-primitive node becomes one object under main root");
    if (imported.state.objects.size() == base + 2) {
      const Object& obj = imported.state.objects[base + 1];
      Check(imported.state.objects[base].mesh.Empty() && obj.parent == static_cast<int>(base),
            "multi-primitive node parented to main root");
      Check(obj.name == "Combinado", "merged object keeps node name");
      Check(obj.mesh.FaceCount() == 2 && obj.mesh.VertexCount() == 6, "merged object has both primitives");
      Check(obj.MaterialCount() == 2, "merged object keeps two material slots");
      Check(obj.mesh.faceMaterial.size() == 2 && obj.mesh.faceMaterial[0] == 0 && obj.mesh.faceMaterial[1] == 1,
            "merged faces reference their material slots");
      Check(obj.material.color.x > 0.8f && obj.extraMaterials.size() == 1 && obj.extraMaterials[0].color.z > 0.8f,
            "merged material slots keep colors");
    }
  }

  // Hierarchy-aware delete and duplicate.
  {
    Document doc;
    doc.state.objects[0].mesh = MakeBox();
    doc.state.objects[0].name = "Pai";
    Object filho;
    filho.name = "Filho";
    filho.mesh = MakeBox();
    filho.parent = 0;
    filho.position = {1.0f, 0.0f, 0.0f};
    doc.state.objects.push_back(filho);
    doc.state.active = 0;
    doc.DuplicateActiveObject();
    Check(doc.state.objects.size() == 4, "duplicate adds parent and child");
    if (doc.state.objects.size() == 4) {
      Check(doc.state.objects[2].name == "Pai c\u00f3pia" && doc.state.objects[3].name == "Filho c\u00f3pia",
            "duplicated subtree keeps names");
      Check(doc.state.objects[3].parent == 2, "duplicated child points to duplicated parent");
      Check(doc.state.objects[2].parent == -1, "duplicated parent is root");
    }
    doc.state.active = 0;
    doc.DeleteActiveObject();
    Check(doc.state.objects.size() == 3, "delete removes only active parent");
    bool foundChild = false;
    for (const Object& o : doc.state.objects) {
      if (o.name == "Filho" && o.parent == -1) foundChild = true;
    }
    Check(foundChild, "deleting parent reparents child to root");
  }

  // Symmetry Z, pressure, mask brush and mask operations.
  {
    auto setup = [](Document& doc) {
      doc.viewportWidth = 800.0f;
      doc.viewportHeight = 600.0f;
      doc.state.objects[0].mesh = MakeGrid(2.0f, 2.0f, 16);
      doc.state.objects[0].position = {0.0f, 0.0f, 0.0f};
      doc.state.active = 0;
      doc.FrameAll();
      doc.SetSculptMode(true);
    };
    Document doc;
    setup(doc);
    Mesh& mesh = doc.state.objects[0].mesh;
    int posZ = -1;
    int negZ = -1;
    int right = -1;
    for (int i = 0; i < mesh.VertexCount(); ++i) {
      const Vec3& p = mesh.positions[i];
      if (std::fabs(p.x - 0.5f) < 1.0e-3f && std::fabs(p.z - 0.5f) < 1.0e-3f) posZ = i;
      if (std::fabs(p.x - 0.5f) < 1.0e-3f && std::fabs(p.z + 0.5f) < 1.0e-3f) negZ = i;
      if (std::fabs(p.x - 0.5f) < 1.0e-3f && std::fabs(p.z) < 1.0e-3f) right = i;
    }
    Check(posZ >= 0 && negZ >= 0 && right >= 0, "phase2 grid has symmetric z vertices");
    float sx = 0.0f;
    float sy = 0.0f;
    Project(doc, mesh.positions[posZ], &sx, &sy);
    Check(doc.BeginSculptStroke(sx, sy, static_cast<int>(SculptBrush::Draw), 30.0f * 3.0f, 1.0f, false, 4),
          "z symmetry stroke starts");
    Check(doc.EndSculptStroke(true), "z symmetry stroke commits");
    Check(mesh.positions[posZ].y > 0.005f && Near(mesh.positions[posZ].y, mesh.positions[negZ].y, 1.0e-3f),
          "z symmetry mirrors displacement");
    Check(Near(mesh.positions[right].y, 0.0f, 1.0e-4f), "z symmetry leaves middle untouched");
    Check(doc.Undo() && Near(doc.state.objects[0].mesh.positions[posZ].y, 0.0f), "z symmetry undo restores");
    doc.SetSculptMode(false);

    Document light;
    Document heavy;
    setup(light);
    setup(heavy);
    int lightIndex = -1;
    for (int i = 0; i < light.state.objects[0].mesh.VertexCount(); ++i) {
      const Vec3& p = light.state.objects[0].mesh.positions[i];
      if (std::fabs(p.x - 0.5f) < 1.0e-3f && std::fabs(p.z) < 1.0e-3f) lightIndex = i;
    }
    Project(light, light.state.objects[0].mesh.positions[lightIndex], &sx, &sy);
    Check(light.BeginSculptStroke(sx, sy, static_cast<int>(SculptBrush::Draw), 90.0f, 1.0f, false, 1, 0.25f,
                                  0.0f, 0.0f),
          "low pressure stroke starts");
    Check(light.EndSculptStroke(true), "low pressure stroke commits");
    Check(heavy.BeginSculptStroke(sx, sy, static_cast<int>(SculptBrush::Draw), 90.0f, 1.0f, false, 1, 1.0f,
                                  0.0f, 0.0f),
          "full pressure stroke starts");
    Check(heavy.EndSculptStroke(true), "full pressure stroke commits");
    const float lowY = light.state.objects[0].mesh.positions[lightIndex].y;
    const float fullY = heavy.state.objects[0].mesh.positions[lightIndex].y;
    Check(lowY > 0.001f && fullY > lowY * 2.0f, "stylus pressure scales brush strength");
    light.SetSculptMode(false);
    heavy.SetSculptMode(false);

    Document masked;
    setup(masked);
    masked.BuildSurface();
    Check(masked.sculptSurfaceActive, "sculpt fast surface becomes active");
    Mesh& mm = masked.state.objects[0].mesh;
    int center = -1;
    for (int i = 0; i < mm.VertexCount(); ++i) {
      if (std::fabs(mm.positions[i].x) < 1.0e-3f && std::fabs(mm.positions[i].z) < 1.0e-3f) center = i;
    }
    Project(masked, mm.positions[center], &sx, &sy);
    const size_t surfaceBefore = masked.surfaceVertices.size();
    Check(masked.BeginSculptStroke(sx, sy, static_cast<int>(SculptBrush::Mask), 90.0f, 1.0f, false, 1),
          "mask stroke starts");
    Check(!masked.surfacePatchData.empty() && masked.surfaceVertices.size() == surfaceBefore,
          "mask dab patches surface sparsely");
    Check(masked.EndSculptStroke(true), "mask stroke commits");
    Check(masked.state.objects[0].mesh.mask.size() == masked.state.objects[0].mesh.positions.size() &&
              masked.state.objects[0].mesh.mask[static_cast<size_t>(center)] > 0.05f,
          "mask brush stores mask values");
    Check(masked.Undo(), "mask stroke undo runs");
    Check(masked.state.objects[0].mesh.mask.empty() ||
              masked.state.objects[0].mesh.mask[static_cast<size_t>(center)] < 0.01f,
          "mask stroke undo restores mask");
    Check(masked.Redo() && masked.state.objects[0].mesh.mask[static_cast<size_t>(center)] > 0.05f,
          "mask stroke redo restores mask");
    Check(masked.SculptInvertMask(), "invert mask runs");
    Check(masked.state.objects[0].mesh.mask[static_cast<size_t>(center)] < 0.95f &&
              masked.state.objects[0].mesh.mask[static_cast<size_t>(center)] > 0.01f,
          "invert mask flips values");
    Check(masked.SculptClearMask(), "clear mask runs");
    bool anyMask = false;
    for (float v : masked.state.objects[0].mesh.mask) {
      if (v > 0.01f) anyMask = true;
    }
    Check(!anyMask, "clear mask removes all mask values");
    Check(masked.SceneJson().find("\"sculptSymmetry\":1") != std::string::npos,
          "scene json reports sculpt symmetry");
    masked.SetSculptMode(false);
  }

  // Dynamic topology adds detail and full snapshot undo restores the mesh.
  {
    Document doc;
    doc.viewportWidth = 800.0f;
    doc.viewportHeight = 600.0f;
    doc.state.objects[0].mesh = MakeGrid(2.0f, 2.0f, 2);
    doc.state.active = 0;
    doc.SetMode(SelectionMode::Face);
    doc.SelectAll();
    Check(doc.TriangulateFaces(), "triangulate grid for dyntopo");
    doc.SetSculptMode(true);
    doc.FrameAll();
    const int vertsBefore = doc.state.objects[0].mesh.VertexCount();
    const int facesBefore = doc.state.objects[0].mesh.FaceCount();
    float sx = 0.0f;
    float sy = 0.0f;
    Project(doc, {0.0f, 0.0f, 0.0f}, &sx, &sy);
    doc.SetSculptDynamicTopology(true, 0.9f);
    Check(doc.SculptDynamicTopology(), "dynamic topology flag stored");
    Check(doc.BeginSculptStroke(sx, sy, static_cast<int>(SculptBrush::Draw), 110.0f, 0.8f, false, 1),
          "dyntopo stroke starts");
    Check(doc.state.objects[0].mesh.VertexCount() > vertsBefore &&
              doc.state.objects[0].mesh.FaceCount() > facesBefore,
          "dynamic topology refines brush area");
    Check(doc.SceneJson().find("\"sculptDyntopo\":true") != std::string::npos, "scene json reports dyntopo");
    Check(doc.EndSculptStroke(true), "dyntopo stroke commits");
    Check(doc.Undo() && doc.state.objects[0].mesh.VertexCount() == vertsBefore &&
              doc.state.objects[0].mesh.FaceCount() == facesBefore,
          "dyntopo undo restores original topology");
    doc.SetSculptMode(false);
  }

  // Multiresolution levels store and switch meshes.
  {
    Document doc;
    doc.viewportWidth = 800.0f;
    doc.viewportHeight = 600.0f;
    doc.state.active = 0;
    doc.SetSculptMode(true);
    const int baseFaces = doc.state.objects[0].mesh.FaceCount();
    Check(doc.MultiresSubdivide(), "multires first subdivision");
    Check(doc.MultiresLevel() == 1 && doc.MultiresLevelCount() == 2, "multires level bookkeeping");
    Check(doc.state.objects[0].mesh.FaceCount() > baseFaces, "multires adds faces");
    const int highFaces = doc.state.objects[0].mesh.FaceCount();
    Check(doc.MultiresStep(-1) && doc.state.objects[0].mesh.FaceCount() == baseFaces, "multires step down");
    Check(doc.MultiresStep(1) && doc.state.objects[0].mesh.FaceCount() == highFaces, "multires step up");
    Check(doc.SceneJson().find("\"multiresLevel\":1") != std::string::npos &&
              doc.SceneJson().find("\"multiresLevels\":2") != std::string::npos,
          "scene json reports multires levels");
    Check(doc.Undo() && doc.state.objects[0].mesh.FaceCount() == baseFaces, "multires undo restores base");
    doc.SetSculptMode(false);
  }

  // Per-object local surface buffers and dense viewport LOD.
  {
    Document doc;
    doc.viewportWidth = 800.0f;
    doc.viewportHeight = 600.0f;
    doc.state.objects[0].mesh = MakeBox();
    doc.state.objects[0].position = {5.0f, 0.0f, 0.0f};
    doc.BuildSurface();
    Check(!doc.surfaceGroups.empty() && doc.surfaceGroups[0].object == 0, "surface group records object index");
    float minX = 1.0e9f;
    float maxX = -1.0e9f;
    for (size_t i = 0; i + Document::kSurfaceFloats <= doc.surfaceVertices.size(); i += Document::kSurfaceFloats) {
      minX = std::min(minX, doc.surfaceVertices[i]);
      maxX = std::max(maxX, doc.surfaceVertices[i]);
    }
    Check(minX < -0.4f && maxX > 0.4f && maxX < 1.0f, "surface vertices stay in object local space");
    const Mat4 world = ObjectWorldMatrix(doc.state.objects[0], doc.state.objects);
    Check(Near(world.m[12], 5.0f), "object world matrix carries translation");
  }
  {
    Document doc;
    doc.viewportWidth = 800.0f;
    doc.viewportHeight = 600.0f;
    const int n = 448;
    const int row = n + 1;
    Mesh dense;
    dense.positions.reserve(static_cast<size_t>(row) * static_cast<size_t>(row));
    for (int r = 0; r < row; ++r) {
      for (int c = 0; c < row; ++c) {
        dense.positions.push_back({-1.0f + 2.0f * static_cast<float>(c) / static_cast<float>(n), 0.0f,
                                   -1.0f + 2.0f * static_cast<float>(r) / static_cast<float>(n)});
      }
    }
    dense.faces.reserve(static_cast<size_t>(n) * static_cast<size_t>(n));
    for (int r = 0; r < n; ++r) {
      for (int c = 0; c < n; ++c) {
        const int a = r * row + c;
        dense.faces.push_back(Face{{a, a + 1, a + row + 1, a + row}});
      }
    }
    doc.state.objects[0].mesh = std::move(dense);
    doc.state.active = 0;
    doc.FrameAll();
    Check(doc.state.objects[0].mesh.FaceCount() > 200000, "dense grid exceeds wire LOD threshold");
    doc.SetMode(SelectionMode::Object);
    doc.BuildLines();
    Check(doc.lineVertices.size() == 12 * 2 * 7, "dense object mode draws bounding box only");
    doc.SetMode(SelectionMode::Face);
    doc.ClearSelection();
    doc.BuildLines();
    Check(doc.lineVertices.empty(), "dense face mode without selection draws no full wire");
    float sx = 0.0f;
    float sy = 0.0f;
    Project(doc, {0.0f, 0.0f, 0.0f}, &sx, &sy);
    Check(doc.Pick(sx, sy, 0, 12.0f), "dense mesh face pick succeeds");
    doc.SetMode(SelectionMode::Object);
  }
}

void TestPhase1Foundation() {
  // Attribute layers survive compacting and welding.
  {
    Mesh mesh = MakeBox();
    GenerateBoxUVs(mesh, 1.0f);
    Check(mesh.cornerUV.size() == mesh.CornerCount(), "box UV fills every corner");
    FillCornerColor(mesh, {0.2f, 0.4f, 0.6f, 1.0f});
    AddVertexGroup(mesh, "Peso");
    SetVertexWeight(mesh, 0, 0, 0.75f);
    Check(Near(VertexWeight(mesh, 0, 0), 0.75f), "vertex group weight stored");
    const Topology topo = BuildTopology(mesh);
    const uint64_t key = EdgeKey(topo.edges[0].a, topo.edges[0].b);
    EdgeAttribute attr;
    attr.key = key;
    attr.flags = kEdgeSeam | kEdgeSharp;
    attr.crease = 0.4f;
    attr.bevelWeight = 0.25f;
    SetEdgeAttribute(mesh, key, attr);
    Check(FindEdgeAttribute(mesh, key) != nullptr, "edge attribute found");
    Mesh welded = mesh;
    WeldVertices(welded, 0.0001f);
    Check(welded.cornerUV.size() == (welded.cornerUV.empty() ? 0 : welded.CornerCount()),
          "weld keeps UV layer aligned");
    Check(welded.cornerColor.size() == (welded.cornerColor.empty() ? 0 : welded.CornerCount()),
          "weld keeps color layer aligned");
    Check(welded.vertexGroups.size() == 1 && welded.vertexGroups[0].weights.size() == welded.positions.size(),
          "weld keeps vertex group size");
    CompactMesh(welded);
    Check(welded.cornerUV.empty() || welded.cornerUV.size() == welded.CornerCount(), "compact keeps UV aligned");
  }

  // Multiple material slots produce separate render groups.
  {
    Document doc;
    doc.viewportWidth = 800.0f;
    doc.viewportHeight = 600.0f;
    Check(doc.AddMaterialSlot() == 1, "add material slot");
    Material red;
    red.color = {1.0f, 0.0f, 0.0f};
    red.emissive = {0.1f, 0.0f, 0.0f};
    red.emissionStrength = 1.5f;
    red.opacity = 0.6f;
    Check(doc.SetMaterialSlot(1, red), "set material slot");
    doc.SetMode(SelectionMode::Face);
    doc.ClearSelection();
    doc.state.sel.faces[0] = 1;
    doc.SyncSelectionCounts();
    Check(doc.AssignMaterialSlot(1, true), "assign slot to selected faces");
    Check(FaceMaterialAt(doc.state.objects[0].mesh, 0) == 1, "face 0 uses slot 1");
    Check(FaceMaterialAt(doc.state.objects[0].mesh, 1) == 0, "other faces stay on slot 0");
    doc.ClearSelection();
    doc.SetMode(SelectionMode::Object);
    doc.BuildSurface();
    Check(doc.surfaceGroups.size() == 2, "multi-material surface has two groups");
    size_t groupIndices = 0;
    for (const Document::SurfaceGroup& g : doc.surfaceGroups) groupIndices += g.indexCount;
    Check(groupIndices == doc.surfaceIndices.size(), "surface groups cover all indices");
    bool sawRed = false;
    for (size_t v = 0; v + Document::kSurfaceFloats <= doc.surfaceVertices.size(); v += Document::kSurfaceFloats) {
      if (doc.surfaceVertices[v + 6] > 0.99f && doc.surfaceVertices[v + 7] < 0.01f &&
          doc.surfaceVertices[v + 8] < 0.01f && std::fabs(doc.surfaceVertices[v + 9] - 0.6f) < 0.01f &&
          doc.surfaceVertices[v + 14] > 0.1f) {
        sawRed = true;
        break;
      }
    }
    Check(sawRed, "surface carries per-material color, alpha and emissive");
    Check(doc.RemoveMaterialSlot(1) && doc.state.objects[0].MaterialCount() == 1, "remove material slot");
    Check(FaceMaterialAt(doc.state.objects[0].mesh, 0) == 0, "removed slot remaps faces to slot 0");
  }

  // Vertex groups, edge marks and corner colors through the document API.
  {
    Document doc;
    Check(doc.AddActiveVertexGroup("Base") == 0, "add vertex group");
    doc.SetMode(SelectionMode::Vertex);
    doc.ClearSelection();
    doc.state.sel.verts[2] = 1;
    doc.SyncSelectionCounts();
    Check(doc.AssignSelectionToVertexGroup(0, 0.5f), "assign selection to group");
    Check(Near(VertexWeight(doc.state.objects[0].mesh, 0, 2), 0.5f), "assigned weight stored");
    doc.SetMode(SelectionMode::Edge);
    const Topology topo = BuildTopology(doc.state.objects[0].mesh);
    doc.state.sel.edges.clear();
    doc.state.sel.edges.insert(EdgeKey(topo.edges[0].a, topo.edges[0].b));
    Check(doc.SetSelectedEdgesMark(kEdgeSeam, true), "mark selected edge seam");
    Check(doc.SetSelectedEdgesCrease(0.8f), "set selected edge crease");
    const EdgeAttribute* found = FindEdgeAttribute(doc.state.objects[0].mesh, EdgeKey(topo.edges[0].a, topo.edges[0].b));
    Check(found && (found->flags & kEdgeSeam) && Near(found->crease, 0.8f), "edge mark and crease stored");
    Check(doc.FillActiveCornerColor(0.9f, 0.1f, 0.2f, 1.0f), "fill corner color");
    Check(doc.state.objects[0].mesh.cornerColor.size() == doc.state.objects[0].mesh.CornerCount(),
          "corner color layer sized");
  }

  // Hierarchy, collections and visibility.
  {
    Document doc;
    doc.AddPrimitive(static_cast<int>(PrimitiveType::Box));
    doc.state.objects[0].position = {0.0f, 1.0f, 0.0f};
    doc.state.objects[1].position = {2.0f, 0.0f, 0.0f};
    Check(doc.SetObjectParent(0, 1), "set parent");
    Check(!doc.SetObjectParent(1, 0), "reject circular parent");
    const Mat4 world = ObjectWorldMatrix(doc.state.objects[0], doc.state.objects);
    const Vec4 wp = Mat4MulVec4(world, {0.0f, 0.0f, 0.0f, 1.0f});
    Check(Near(wp.x, 2.0f, 1e-4f) && Near(wp.y, 1.0f, 1e-4f), "child inherits parent translation");
    const int coll = doc.AddCollection("Detalhes");
    Check(coll == 1, "add collection");
    Check(doc.RenameCollection(coll, "Detalhes finos"), "rename collection");
    Check(doc.SetObjectCollection(0, coll), "move object to collection");
    Check(doc.SetCollectionVisible(coll, false), "hide collection");
    Check(!doc.ObjectIsVisible(0), "hidden collection hides object");
    doc.BuildSurface();
    bool hiddenMesh = doc.surfaceIndices.empty();
    Check(!hiddenMesh, "parent object still rendered while child hidden");
    Check(doc.SetCollectionVisible(coll, true) && doc.ObjectIsVisible(0), "show collection again");
  }

  // Evaluated mesh cache invalidates on edits and undo.
  {
    Document doc;
    doc.AddModifier(static_cast<int>(ModifierType::Array));
    const Mesh* first = doc.EvaluatedMesh(0);
    const Mesh* second = doc.EvaluatedMesh(0);
    Check(first != nullptr && first == second, "evaluated mesh cached");
    const int facesBefore = first ? first->FaceCount() : 0;
    doc.SetModifierParam(0, 0, 4.0f);
    const Mesh* third = doc.EvaluatedMesh(0);
    Check(third != nullptr && third->FaceCount() > facesBefore, "cache refreshes after param change");
  }

  // Sculpt fast path records 1:1 slots, emits sparse patches and picks via BVH.
  {
    Document doc;
    doc.viewportWidth = 800.0f;
    doc.viewportHeight = 600.0f;
    doc.state.objects[0].mesh = MakeSphere(0.6f, 32, 16);
    doc.FrameAll();
    doc.SetSculptMode(true);
    doc.BuildSurface();
    const int verts = doc.state.objects[0].mesh.VertexCount();
    Check(doc.sculptSurfaceActive, "sculpt surface fast path active");
    Check(static_cast<int>(doc.sculptSlotOfVertex.size()) == verts, "sculpt slot per vertex");
    float sx = 0.0f;
    float sy = 0.0f;
    Project(doc, {0.0f, 0.6f, 0.0f}, &sx, &sy);
    Vec3 lp;
    Vec3 wp;
    Vec3 ln;
    float wpp = 0.0f;
    Check(doc.SculptPick(doc.state.objects[0], sx, sy, &lp, &wp, &ln, &wpp), "BVH sculpt pick hits sphere");
    Check(wpp > 0.0f && Dot(ln, ln) > 0.5f, "sculpt pick returns normal and scale");
    Check(doc.BeginSculptStroke(sx, sy, static_cast<int>(SculptBrush::Draw), 48.0f, 0.6f, false, false),
          "fast sculpt stroke starts");
    Check(doc.sculptPatchValid && !doc.surfacePatchMeta.empty(), "sculpt dab produces sparse patch");
    int changed = 0;
    const int slot0 = doc.sculptSlotOfVertex[0];
    (void)slot0;
    for (size_t v = 0; v + Document::kSurfaceFloats <= doc.surfaceVertices.size(); v += Document::kSurfaceFloats) {
      const Vec3 p{doc.surfaceVertices[v], doc.surfaceVertices[v + 1], doc.surfaceVertices[v + 2]};
      for (const Vec3& mp : doc.state.objects[0].mesh.positions) {
        if (LengthSq(p - mp) < 1.0e-10f) {
          ++changed;
          break;
        }
      }
    }
    Check(changed == verts, "patched surface positions match mesh positions");
    Check(doc.EndSculptStroke(true), "fast sculpt stroke commits");
    doc.SetSculptMode(false);
  }

  // Version 4 roundtrip preserves every Phase 1 layer.
  {
    Document doc;
    doc.viewportWidth = 800.0f;
    doc.viewportHeight = 600.0f;
    const int image = doc.AddImageAsset("tinta", "image/png", {1, 2, 3, 4, 5});
    Check(image == 0, "add image asset");
    doc.AddMaterialSlot();
    Material mat;
    mat.color = {0.9f, 0.2f, 0.1f};
    mat.roughness = 0.3f;
    mat.metalness = 0.8f;
    mat.emissive = {0.2f, 0.3f, 0.4f};
    mat.emissionStrength = 2.0f;
    mat.opacity = 0.7f;
    mat.baseColorImage = image;
    doc.SetMaterialSlot(1, mat);
    doc.SetMode(SelectionMode::Face);
    doc.ClearSelection();
    doc.state.sel.faces[0] = 1;
    doc.SyncSelectionCounts();
    doc.AssignMaterialSlot(1, true);
    doc.state.mode = SelectionMode::Face;
    GenerateBoxUVs(doc.state.objects[0].mesh, 1.0f);
    doc.FillActiveCornerColor(0.1f, 0.2f, 0.3f, 1.0f);
    doc.AddActiveVertexGroup("Peso");
    doc.state.mode = SelectionMode::Vertex;
    doc.state.sel.verts[1] = 1;
    doc.SyncSelectionCounts();
    doc.AssignSelectionToVertexGroup(0, 0.4f);
    doc.state.mode = SelectionMode::Edge;
    const Topology topo = BuildTopology(doc.state.objects[0].mesh);
    doc.state.sel.edges.clear();
    doc.state.sel.edges.insert(EdgeKey(topo.edges[0].a, topo.edges[0].b));
    doc.SetSelectedEdgesMark(kEdgeSharp, true);
    doc.SetSelectedEdgesBevelWeight(0.35f);
    const int coll = doc.AddCollection("Camada");
    doc.SetObjectCollection(0, coll);
    doc.AddPrimitive(static_cast<int>(PrimitiveType::Box));
    doc.SetObjectParent(0, 1);
    const std::string path = "/tmp/caligo_modeler_test_v4.caligo";
    Check(doc.SaveProject(path), "save project v4");
    Document loaded;
    loaded.viewportWidth = 800.0f;
    loaded.viewportHeight = 600.0f;
    Check(loaded.LoadProject(path), "load project v4");
    const Object* obj = &loaded.state.objects[0];
    Check(obj->MaterialCount() == 2, "v4 material slots roundtrip");
    Check(Near(obj->MaterialSlot(1).color.x, 0.9f) && Near(obj->MaterialSlot(1).opacity, 0.7f) &&
              Near(obj->MaterialSlot(1).emissionStrength, 2.0f) && obj->MaterialSlot(1).baseColorImage == 0,
          "v4 material properties roundtrip");
    Check(FaceMaterialAt(obj->mesh, 0) == 1 && FaceMaterialAt(obj->mesh, 1) == 0, "v4 face materials roundtrip");
    Check(obj->mesh.cornerUV.size() == obj->mesh.CornerCount(), "v4 corner UV roundtrip");
    Check(obj->mesh.cornerColor.size() == obj->mesh.CornerCount(), "v4 corner color roundtrip");
    Check(obj->mesh.vertexGroups.size() == 1 && Near(VertexWeight(obj->mesh, 0, 1), 0.4f),
          "v4 vertex group roundtrip");
    const EdgeAttribute* found = FindEdgeAttribute(obj->mesh, EdgeKey(topo.edges[0].a, topo.edges[0].b));
    Check(found && (found->flags & kEdgeSharp) && Near(found->bevelWeight, 0.35f), "v4 edge attributes roundtrip");
    Check(obj->parent == 1 && obj->collection == 1, "v4 hierarchy and collection roundtrip");
    Check(loaded.state.collections.size() == 2 && loaded.state.collections[1].name == "Camada",
          "v4 collections roundtrip");
    Check(loaded.state.images.size() == 1 && loaded.state.images[0].bytes.size() == 5 &&
              loaded.state.images[0].bytes[4] == 5,
          "v4 image bytes roundtrip");
  }

  // Legacy v1, v2 and v3 files still load with safe defaults.
  for (uint32_t version : {1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u, 10u, 11u}) {
    const std::string path = "/tmp/opencode/caligo_modeler_legacy_v" + std::to_string(version) + ".caligo";
    WriteLegacyProject(path, version);
    Document legacy;
    legacy.viewportWidth = 800.0f;
    legacy.viewportHeight = 600.0f;
    Check(legacy.LoadProject(path), "legacy project loads");
    Check(legacy.name == "Legado" && legacy.state.objects.size() == 1, "legacy project content");
    Check(legacy.state.objects[0].mesh.VertexCount() == 3 && legacy.state.objects[0].mesh.FaceCount() == 1,
          "legacy mesh content");
    Check(legacy.state.objects[0].MaterialCount() == 1 && legacy.state.objects[0].parent == -1,
          "legacy defaults for new fields");
    Check(legacy.state.collections.size() == 1 && legacy.state.images.empty(), "legacy scene defaults");
    const std::string migratedPath = path + ".v12";
    Document migrated;
    Check(legacy.SaveProject(migratedPath) && migrated.LoadProject(migratedPath), "legacy project saves and reopens as v12");
    Check(migrated.state.objects.size() == 1 && migrated.state.objects[0].mesh.VertexCount() == 3 &&
              migrated.state.objects[0].mesh.morphTargets.empty(), "v1-v11 migration keeps mesh and empty morph defaults");
  }
  for (uint32_t version : {10u, 11u}) {
    const std::string path = "/tmp/opencode/caligo_modeler_legacy_rig_v" + std::to_string(version) + ".caligo";
    WriteLegacyProject(path, version, true);
    Document legacy;
    const bool loaded = legacy.LoadProject(path);
    Check(loaded, "legacy rig fixture loads");
    if (!loaded || legacy.state.objects.empty()) continue;
    const Object& armature = legacy.state.objects[0];
    Check(armature.isArmature && armature.armature.bones.size() == 1 && armature.armature.actions.size() == 1,
          "legacy rig migrates bones and animation to Action");
    if (armature.armature.actions.size() == 1 && !armature.armature.actions[0].tracks.empty()) {
      const AnimationTrack& translation = armature.armature.actions[0].tracks[0];
      Check(translation.path == AnimationPath::Translation && translation.keys.size() == 1 &&
                translation.keys[0].vector.x == 3.0f && translation.keys[0].vector.y == 4.0f &&
                translation.keys[0].vector.z == 5.0f,
            "legacy v10/v11 translation values preserved exactly");
      Check(armature.armature.actions[0].frameStart == 1 && armature.armature.actions[0].frameEnd == 120 &&
                armature.armature.actions[0].fps == 24.0f,
            "legacy v10/v11 action metadata preserved");
    }
    if (version == 11) {
      Check(armature.armature.bones[0].hasSkinMatrices && armature.armature.animation[0][0].hasQuaternion,
            "legacy v11 skin matrices and valid quaternion preserved");
    }
    const std::string migratedPath = path + ".v12";
    Document migrated;
    Check(legacy.SaveProject(migratedPath) && migrated.LoadProject(migratedPath), "legacy rig saves and reopens as v12");
    if (!migrated.state.objects.empty() && !migrated.state.objects[0].armature.actions.empty() &&
        !migrated.state.objects[0].armature.actions[0].tracks.empty()) {
      const AnimationTrack& translation = migrated.state.objects[0].armature.actions[0].tracks[0];
      Check(translation.keys.size() == 1 && translation.keys[0].vector.x == 3.0f &&
                translation.keys[0].vector.y == 4.0f && translation.keys[0].vector.z == 5.0f,
            "v10/v11 translation survives v12 save/reopen exactly");
    }
  }

  // Memory budget produces a readable error instead of a hard cap.
  {
    Document doc;
    doc.SetMemoryBudget(1024);
    Check(!doc.SculptSubdivide() && doc.LastError().find("Mem") != std::string::npos,
          "memory budget reports clear error");
  }
}

}  // namespace

void TestSculptUpdateRegression() {
  auto setup = [](Document& doc) {
    doc.viewportWidth = 800.0f;
    doc.viewportHeight = 600.0f;
    doc.state.objects[0].mesh = MakeGrid(2.0f, 2.0f, 8);
    doc.state.objects[0].position = {0.0f, 0.0f, 0.0f};
    doc.state.active = 0;
    doc.FrameAll();
    doc.SetSculptMode(true);
  };

  // Retained surface mirror, sparse patches and cached sculpt acceleration across strokes.
  {
    Document doc;
    setup(doc);
    Mesh& mesh = doc.state.objects[0].mesh;
    int center = -1;
    for (int i = 0; i < mesh.VertexCount(); ++i) {
      const Vec3& p = mesh.positions[i];
      if (std::fabs(p.x) < 1.0e-3f && std::fabs(p.z) < 1.0e-3f) center = i;
    }
    Check(center >= 0, "regression grid center exists");
    float sx = 0.0f;
    float sy = 0.0f;
    Project(doc, mesh.positions[center], &sx, &sy);
    doc.BuildSurface();
    Check(doc.sculptSurfaceActive, "regression sculpt fast surface active");
    const size_t mirrorFloats = doc.surfaceVertices.size();
    Check(!doc.surfaceVertices.empty(), "regression surface mirror populated");
    const int buildsBefore = doc.SculptAccelBuilds();
    const Vec3 beforeFirst = mesh.positions[center];
    Check(doc.BeginSculptStroke(sx, sy, static_cast<int>(SculptBrush::Draw), 90.0f, 1.0f, false, 1),
          "regression first stroke starts");
    Check(doc.SculptAccelBuilds() == buildsBefore + 1, "regression first stroke builds sculpt accel once");
    Check(doc.surfaceVertices.size() == mirrorFloats, "regression surface mirror retained during stroke");
    Check(!doc.surfacePatchData.empty() && doc.surfacePatchMeta.size() % 3 == 0,
          "regression stroke emits sparse patch records");
    const Vec3 moved = mesh.positions[center];
    Check(LengthSq(moved - beforeFirst) > 1.0e-8f, "regression draw stroke moves center vertex");
    bool mirrorMoved = false;
    for (size_t i = 0; i + static_cast<size_t>(Document::kSurfaceFloats) <= doc.surfaceVertices.size();
         i += static_cast<size_t>(Document::kSurfaceFloats)) {
      if (std::fabs(doc.surfaceVertices[i + 0] - moved.x) < 1.0e-5f &&
          std::fabs(doc.surfaceVertices[i + 1] - moved.y) < 1.0e-5f &&
          std::fabs(doc.surfaceVertices[i + 2] - moved.z) < 1.0e-5f) {
        mirrorMoved = true;
        break;
      }
    }
    Check(mirrorMoved, "regression surface mirror receives sparse position update");
    const int buildsAfterFirst = doc.SculptAccelBuilds();
    Check(doc.EndSculptStroke(true), "regression first stroke commits");
    Check(doc.surfaceVertices.size() == mirrorFloats, "regression surface mirror survives commit");
    const Vec3 beforeCancel = mesh.positions[center];
    Check(doc.BeginSculptStroke(sx, sy, static_cast<int>(SculptBrush::Draw), 60.0f, 1.0f, false, 1),
          "regression second stroke starts");
    Check(doc.SculptAccelBuilds() == buildsAfterFirst, "regression sculpt accel reused across strokes");
    Check(doc.EndSculptStroke(false), "regression cancelling changed stroke reports change");
    Check(LengthSq(mesh.positions[center] - beforeCancel) < 1.0e-10f,
          "regression sparse base restores cancelled stroke");
    Check(doc.SculptAccelBuilds() == buildsAfterFirst, "regression cancel keeps sculpt accel valid");
    doc.SetSculptMode(false);
  }

  // Clearing the mirror or corrupting slots disables the fast path instead of leaving stale data.
  {
    Document doc;
    setup(doc);
    Mesh& mesh = doc.state.objects[0].mesh;
    int center = -1;
    for (int i = 0; i < mesh.VertexCount(); ++i) {
      const Vec3& p = mesh.positions[i];
      if (std::fabs(p.x) < 1.0e-3f && std::fabs(p.z) < 1.0e-3f) center = i;
    }
    float sx = 0.0f;
    float sy = 0.0f;
    Project(doc, mesh.positions[center], &sx, &sy);
    doc.BuildSurface();
    Check(doc.sculptSurfaceActive, "regression active before mirror clear");
    doc.surfaceVertices.clear();
    doc.surfaceVertices.shrink_to_fit();
    Check(doc.BeginSculptStroke(sx, sy, static_cast<int>(SculptBrush::Draw), 60.0f, 1.0f, false, 1),
          "regression stroke starts after mirror clear");
    Check(!doc.sculptSurfaceActive && doc.sculptSlotStart.empty(), "regression missing mirror deactivates fast path");
    Check(doc.EndSculptStroke(false), "regression stroke after mirror clear cancels");

    doc.BuildSurface();
    Check(doc.sculptSurfaceActive, "regression active before slot corruption");
    for (int& slot : doc.sculptSlotIndices) slot = 1000000;
    Check(doc.BeginSculptStroke(sx, sy, static_cast<int>(SculptBrush::Draw), 60.0f, 1.0f, false, 1),
          "regression stroke starts with corrupt slots");
    Check(!doc.sculptSurfaceActive && doc.sculptSlotStart.empty(), "regression invalid slots deactivate fast path");
    Check(doc.EndSculptStroke(false), "regression stroke with corrupt slots cancels");
    doc.SetSculptMode(false);
  }

  // Dynamic topology rebuilds the cached acceleration and full-state undo invalidates it.
  {
    Document doc;
    setup(doc);
    doc.SetSculptMode(false);
    doc.SetMode(SelectionMode::Face);
    doc.SelectAll();
    Check(doc.TriangulateFaces(), "regression triangulates grid for dyntopo");
    doc.SetMode(SelectionMode::Object);
    doc.SetSculptMode(true);
    Mesh& mesh = doc.state.objects[0].mesh;
    int center = -1;
    for (int i = 0; i < mesh.VertexCount(); ++i) {
      const Vec3& p = mesh.positions[i];
      if (std::fabs(p.x) < 1.0e-3f && std::fabs(p.z) < 1.0e-3f) center = i;
    }
    float sx = 0.0f;
    float sy = 0.0f;
    Project(doc, mesh.positions[center], &sx, &sy);
    doc.BuildSurface();
    Check(doc.BeginSculptStroke(sx, sy, static_cast<int>(SculptBrush::Draw), 60.0f, 0.4f, false, 1),
          "regression warmup stroke starts");
    Check(doc.EndSculptStroke(true), "regression warmup stroke commits");
    const int buildsWarm = doc.SculptAccelBuilds();
    doc.SetSculptDynamicTopology(true, 0.9f);
    Check(doc.BeginSculptStroke(sx, sy, static_cast<int>(SculptBrush::Draw), 110.0f, 0.6f, false, 1),
          "regression dyntopo stroke starts");
    Check(doc.SculptAccelBuilds() > buildsWarm, "regression dyntopo rebuilds sculpt accel");
    Check(doc.EndSculptStroke(true), "regression dyntopo stroke commits");
    Check(doc.Undo(), "regression dyntopo undo restores topology");
    const int buildsAfterUndo = doc.SculptAccelBuilds();
    doc.SetSculptDynamicTopology(false, 0.5f);
    Check(doc.BeginSculptStroke(sx, sy, static_cast<int>(SculptBrush::Draw), 60.0f, 0.4f, false, 1),
          "regression stroke after undo starts");
    Check(doc.SculptAccelBuilds() > buildsAfterUndo, "regression full undo forces accel rebuild");
    Check(doc.EndSculptStroke(false), "regression stroke after undo cancels");
    doc.SetSculptMode(false);
  }
}

void TestPhase3Modeling() {
  // Extrude along vector plus last-operation adjust.
  {
    Document doc;
    doc.SetMode(SelectionMode::Face);
    doc.state.sel.faces[4] = 1;
    const Aabb before = MeshBounds(doc.state.objects[0].mesh);
    Check(doc.ExtrudeAlong(0.0f, 1.0f, 0.0f, 0.0f, false), "phase3 extrude along runs");
    Check(doc.UndoLabel() == "Extrudar ao longo", "phase3 extrude along label");
    Check(doc.state.objects[0].mesh.FaceCount() == 10 && doc.state.objects[0].mesh.VertexCount() == 12,
          "phase3 extrude along geometry");
    Aabb after = MeshBounds(doc.state.objects[0].mesh);
    Check(Near(after.max.y, before.max.y + 1.0f, 1.0e-3f), "phase3 extrude along offset");
    Check(doc.HasLastOperation(), "phase3 last operation recorded");
    Check(doc.AdjustLastOperation(1, 2.0f), "phase3 adjust last operation runs");
    const Aabb adjusted = MeshBounds(doc.state.objects[0].mesh);
    Check(Near(adjusted.max.y, before.max.y + 2.0f, 1.0e-3f), "phase3 adjusted extrude height");
    Check(doc.HasLastOperation(), "phase3 adjust keeps operation adjustable");
    Check(doc.AdjustLastOperation(1, 1.5f), "phase3 repeat adjust runs");
    Check(Near(MeshBounds(doc.state.objects[0].mesh).max.y, before.max.y + 1.5f, 1.0e-3f),
          "phase3 repeat adjust geometry");
    Check(doc.Undo(), "phase3 adjust is undoable");
    Check(doc.SceneJson().find("\"hasLastOp\"") != std::string::npos, "phase3 scene json last op");
    Check(doc.SceneJson().find("\"cursor3D\"") != std::string::npos, "phase3 scene json cursor");
  }
  // Last-operation adjust must not survive unrelated edits or mode switches.
  {
    Document doc;
    doc.SetMode(SelectionMode::Face);
    doc.state.sel.faces[4] = 1;
    Check(doc.ExtrudeAlong(0.0f, 0.5f, 0.0f, 0.0f, false), "phase3 stale setup extrude");
    Check(doc.HasLastOperation(), "phase3 stale setup valid");
    doc.SetActiveTransform({1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f});
    Check(!doc.HasLastOperation(), "phase3 unrelated edit invalidates last op");
    Check(!doc.AdjustLastOperation(1, 1.0f), "phase3 stale adjust rejected after edit");
    Document mode;
    mode.SetMode(SelectionMode::Face);
    mode.state.sel.faces[4] = 1;
    Check(mode.ExtrudeAlong(0.0f, 0.5f, 0.0f, 0.0f, false), "phase3 mode setup extrude");
    mode.SetMode(SelectionMode::Object);
    Check(!mode.HasLastOperation(), "phase3 mode switch invalidates last op");
    Check(!mode.AdjustLastOperation(1, 1.0f), "phase3 stale adjust rejected after mode switch");
    Document undone;
    undone.SetMode(SelectionMode::Face);
    undone.state.sel.faces[4] = 1;
    Check(undone.ExtrudeAlong(0.0f, 0.5f, 0.0f, 0.0f, false), "phase3 undo setup extrude");
    Check(undone.Undo(), "phase3 undo setup runs");
    Check(!undone.HasLastOperation(), "phase3 undo invalidates last op");
  }
  // Inset with depth and region mode.
  {
    Document doc;
    doc.SetMode(SelectionMode::Face);
    doc.state.sel.faces[4] = 1;
    Check(doc.InsetDepth(0.2f, 0.15f, false), "phase3 inset depth runs");
    Check(doc.state.objects[0].mesh.FaceCount() == 10, "phase3 inset depth faces");
    Check(doc.UndoLabel().find("profundidade") != std::string::npos, "phase3 inset depth label");
    Document region;
    region.SetMode(SelectionMode::Face);
    region.state.sel.faces[4] = 1;
    region.state.sel.faces[5] = 1;
    Check(region.InsetDepth(0.1f, 0.05f, true), "phase3 region inset depth runs");
  }
  // Bevel profile, percent and angle limit.
  {
    Document doc;
    doc.SetMode(SelectionMode::Edge);
    doc.state.sel.faces.assign(doc.state.objects[0].mesh.faces.size(), 1);
    Check(doc.BevelEx(0.08f, 2, 0.85f, 0.0f, 0.0f), "phase3 bevel profile runs");
    Check(doc.state.objects[0].mesh.FaceCount() > 6 && IsClosedManifold(doc.state.objects[0].mesh),
          "phase3 bevel profile manifold");
    Check(doc.UndoLabel() == "Bisel", "phase3 bevel label");
    Document percent;
    percent.SetMode(SelectionMode::Edge);
    percent.state.sel.faces.assign(percent.state.objects[0].mesh.faces.size(), 1);
    Check(percent.BevelEx(0.05f, 1, 0.5f, 8.0f, 45.0f), "phase3 bevel percent angle limit runs");
    Check(percent.state.objects[0].mesh.FaceCount() > 6, "phase3 bevel percent geometry");
  }
  // Spin with custom axis, duplicate and merge ends.
  {
    Document doc;
    doc.SetMode(SelectionMode::Face);
    doc.state.sel.faces[4] = 1;
    Check(doc.SpinEx(0.0f, 1.0f, 0.0f, 360.0f, 8, false, true), "phase3 spin ex full turn runs");
    Check(doc.state.objects[0].mesh.FaceCount() > 6, "phase3 spin ex full turn faces");
    Document dup;
    dup.SetMode(SelectionMode::Face);
    dup.state.sel.faces[4] = 1;
    Check(dup.SpinEx(0.0f, 1.0f, 0.0f, 90.0f, 2, true, false), "phase3 spin ex duplicate runs");
    Check(dup.state.objects[0].mesh.FaceCount() > 8, "phase3 spin ex duplicate adds faces");
  }
  // Bisect plane fill and keep side.
  {
    Document doc;
    Check(doc.BisectPlane({0.0f, 0.5f, 0.0f}, {0.0f, 1.0f, 0.0f}, true, 1), "phase3 bisect plane runs");
    Check(doc.UndoLabel() == "Cortar malha", "phase3 bisect label");
    const Aabb bounds = MeshBounds(doc.state.objects[0].mesh);
    Check(bounds.min.y >= 0.49f, "phase3 bisect keeps positive side");
    Check(doc.state.objects[0].mesh.FaceCount() >= 6 && IsClosedManifold(doc.state.objects[0].mesh),
          "phase3 bisect fills cap");
    Document screen;
    screen.viewportWidth = 800.0f;
    screen.viewportHeight = 600.0f;
    screen.FrameAll();
    Check(screen.BisectScreenEx(0.0f, 300.0f, 800.0f, 300.0f, true, 0), "phase3 bisect screen ex runs");
    Check(screen.state.objects[0].mesh.FaceCount() > 6, "phase3 bisect screen geometry");
  }
  // Loop cut with multiple cuts, slide and ring selection.
  {
    Document doc;
    doc.SetMode(SelectionMode::Edge);
    const Topology topo = BuildTopology(doc.state.objects[0].mesh);
    doc.state.sel.edges.insert(EdgeKey(topo.edges[0].a, topo.edges[0].b));
    Check(doc.LoopCutSelectedEx(3, 0.1f, false), "phase3 loop cut ex runs");
    Check(doc.state.objects[0].mesh.FaceCount() > 6, "phase3 loop cut ex geometry");
    Check(doc.state.sel.edges.size() >= 3, "phase3 loop cut ex selection");
    Document slide;
    slide.SetMode(SelectionMode::Edge);
    const Topology stopo = BuildTopology(slide.state.objects[0].mesh);
    slide.state.sel.edges.insert(EdgeKey(stopo.edges[0].a, stopo.edges[0].b));
    Check(slide.SlideSelectionOp(0.3f), "phase3 edge slide runs");
    Check(slide.UndoLabel() == "Deslizar", "phase3 slide label");
  }
  // Grid fill on a removed quad loop.
  {
    Document doc;
    Mesh grid = MakeGrid(3.0f, 3.0f, 3);
    const Face removed = grid.faces[4];
    grid.faces.erase(grid.faces.begin() + 4);
    doc.state.objects[0].mesh = grid;
    doc.SetMode(SelectionMode::Edge);
    const Topology topo = BuildTopology(doc.state.objects[0].mesh);
    std::unordered_set<int> rv(removed.v.begin(), removed.v.end());
    for (const Edge& e : topo.edges) {
      if (rv.count(e.a) && rv.count(e.b)) {
        const int idx = topo.FindEdge(e.a, e.b);
        if (idx >= 0 && topo.edgeFaces[idx].size() == 1) doc.state.sel.edges.insert(EdgeKey(e.a, e.b));
      }
    }
    const int facesBefore = doc.state.objects[0].mesh.FaceCount();
    Check(doc.GridFill(), "phase3 grid fill runs");
    Check(doc.state.objects[0].mesh.FaceCount() == facesBefore + 1, "phase3 grid fill adds quad");
  }
  // Bridge edge loops with segments and twist.
  {
    Document doc;
    Mesh mesh;
    auto addSquare = [&](float y) {
      const int b = mesh.VertexCount();
      mesh.positions.push_back({-0.5f, y, -0.5f});
      mesh.positions.push_back({0.5f, y, -0.5f});
      mesh.positions.push_back({0.5f, y, 0.5f});
      mesh.positions.push_back({-0.5f, y, 0.5f});
      mesh.faces.push_back({{b, b + 3, b + 2, b + 1}});
    };
    addSquare(0.0f);
    addSquare(1.0f);
    doc.state.objects[0].mesh = mesh;
    doc.SetMode(SelectionMode::Edge);
    const Topology topo = BuildTopology(mesh);
    for (const Edge& e : topo.edges) doc.state.sel.edges.insert(EdgeKey(e.a, e.b));
    Check(doc.BridgeLoops(2, false), "phase3 bridge loops runs");
    Check(doc.state.objects[0].mesh.FaceCount() == 10, "phase3 bridge loops faces");
    Check(doc.UndoLabel() == "Criar ponte entre loops", "phase3 bridge loops label");
  }
  // Bridge selected faces.
  {
    Document doc;
    doc.SetMode(SelectionMode::Face);
    doc.state.sel.faces[4] = 1;
    doc.state.sel.faces[5] = 1;
    Check(doc.BridgeFacesEx(2, false), "phase3 bridge faces ex runs");
    Check(doc.state.objects[0].mesh.FaceCount() == 12, "phase3 bridge faces ex count");
    Check(doc.state.sel.FaceCount() == 8, "phase3 bridge faces selects strips");
  }
  // Vertex operations.
  {
    Document doc;
    doc.SetMode(SelectionMode::Vertex);
    std::fill(doc.state.sel.verts.begin(), doc.state.sel.verts.end(), static_cast<uint8_t>(1));
    Check(doc.VertexTransform(0, 1, 1.0f), "phase3 to sphere runs");
    Check(doc.VertexTransform(1, 0, 0.5f), "phase3 shear runs");
    Check(doc.VertexTransform(2, 1, 1.0f), "phase3 flatten runs");
    const Aabb flat = MeshBounds(doc.state.objects[0].mesh);
    Check(Near(flat.max.y, flat.min.y, 1.0e-3f), "phase3 flatten axis");
    Check(doc.VertexTransform(3, 1, 0.1f), "phase3 randomize runs");
    Check(doc.VertexTransform(4, 1, 0.5f), "phase3 smooth vertices runs");
  }
  // Rip, split, weld, remove doubles and degenerates.
  {
    Document doc;
    doc.SetMode(SelectionMode::Edge);
    const Topology topo = BuildTopology(doc.state.objects[0].mesh);
    doc.state.sel.edges.insert(EdgeKey(topo.edges[0].a, topo.edges[0].b));
    const int vertsBefore = doc.state.objects[0].mesh.VertexCount();
    Check(doc.Rip(0.0f, 1.0f, 0.0f, 0.2f, true), "phase3 rip runs");
    Check(doc.state.objects[0].mesh.VertexCount() > vertsBefore, "phase3 rip duplicates vertices");
    Check(doc.UndoLabel() == "Rasgar", "phase3 rip label");

    Document split;
    split.SetMode(SelectionMode::Edge);
    const Topology stopo = BuildTopology(split.state.objects[0].mesh);
    split.state.sel.edges.insert(EdgeKey(stopo.edges[0].a, stopo.edges[0].b));
    Check(split.SplitByEdgeOp(), "phase3 split by edge runs");
    Check(split.UndoLabel() == "Dividir por aresta", "phase3 split edge label");

    Document weld;
    weld.SetMode(SelectionMode::Vertex);
    weld.state.sel.verts[0] = 1;
    weld.state.sel.verts[1] = 1;
    Check(weld.WeldSelection(true), "phase3 weld selection runs");
    Check(weld.state.objects[0].mesh.VertexCount() == 7, "phase3 weld reduces vertices");
    Check(weld.state.sel.VertexCount() == 1, "phase3 weld selects result");

    Document gen;
    Mesh m = gen.state.objects[0].mesh;
    m.faces.push_back({{0, 0, 1}});
    gen.state.objects[0].mesh = m;
    gen.SetMode(SelectionMode::Face);
    Check(gen.RemoveDegenerate(0.001f), "phase3 remove degenerate runs");
    Check(gen.state.objects[0].mesh.FaceCount() == 6, "phase3 remove degenerate drops face");
  }
  // Selection helpers.
  {
    Document doc;
    doc.SetMode(SelectionMode::Face);
    doc.state.sel.faces[4] = 1;
    Check(doc.SelectBySides(4), "phase3 select by sides runs");
    Check(doc.state.sel.FaceCount() == 6, "phase3 select by sides selects quads");
    doc.state.sel.Clear();
    doc.state.sel.faces[4] = 1;
    Check(doc.SelectSimilarOp(0, 1.0f), "phase3 select similar sides runs");
    Check(doc.state.sel.FaceCount() == 6, "phase3 select similar selects matching sides");
    doc.state.sel.Clear();
    doc.state.sel.faces[4] = 1;
    Check(doc.SelectSimilarOp(1, 5.0f), "phase3 select similar normal runs");
    Check(doc.state.sel.FaceCount() == 1, "phase3 select similar normal picks parallel");

    Document edges;
    edges.SetMode(SelectionMode::Edge);
    const Topology topo = BuildTopology(edges.state.objects[0].mesh);
    edges.state.sel.edges.insert(EdgeKey(topo.edges[0].a, topo.edges[0].b));
    Check(edges.SelectSimilarOp(2, 5.0f), "phase3 select similar edge length runs");
    Check(edges.state.sel.EdgeCount() == 12, "phase3 select similar edges picks equal lengths");

    Document path;
    path.SetMode(SelectionMode::Vertex);
    const Topology ptopo = BuildTopology(path.state.objects[0].mesh);
    int far = 0;
    float farDist = -1.0f;
    for (int v = 0; v < path.state.objects[0].mesh.VertexCount(); ++v) {
      const float d = LengthSq(path.state.objects[0].mesh.positions[v] - path.state.objects[0].mesh.positions[0]);
      if (d > farDist) {
        farDist = d;
        far = v;
      }
    }
    (void)ptopo;
    path.state.sel.verts[0] = 1;
    path.state.sel.verts[far] = 1;
    Check(path.SelectShortestPathOp(), "phase3 select shortest path runs");
    Check(path.state.sel.VertexCount() >= 4, "phase3 shortest path includes intermediate vertices");

    Document open;
    open.state.objects[0].mesh = MakePlane();
    open.SetMode(SelectionMode::Edge);
    Check(open.SelectBoundaryOp(), "phase3 select boundary runs");
    Check(open.state.sel.EdgeCount() == 4, "phase3 boundary edge count");
    Check(open.SelectNonManifoldOp(), "phase3 select non manifold runs");
  }
  // Precision: cursor pivot, snap, axis lock and mirror axis transform.
  {
    Document doc;
    doc.SetMode(SelectionMode::Vertex);
    std::fill(doc.state.sel.verts.begin(), doc.state.sel.verts.end(), static_cast<uint8_t>(1));
    doc.SetCursor3D({1.0f, 0.0f, 0.0f});
    doc.SetPivotMode(1);
    Check(doc.ApplyTransform(2, 1, 2.0f), "phase3 cursor pivot scale runs");
    const Aabb scaled = MeshBounds(doc.state.objects[0].mesh);
    Check(Near(scaled.min.x, -2.0f, 1.0e-3f) && Near(scaled.max.x, 0.0f, 1.0e-3f),
          "phase3 cursor pivot scales around cursor");

    Document locked;
    locked.SetAxisLock(1);
    Check(locked.BeginTransform(0, 0), "phase3 axis lock transform begins");
    locked.DragTransform(35.0f, 20.0f);
    locked.EndTransform(true);
    const Aabb movedObj = MeshBounds(locked.state.objects[0].mesh);
    Check(Near(movedObj.min.x, MeshBounds(MakeBox()).min.x, 1.0e-5f), "phase3 edit transform keeps local mesh");
    Check(locked.state.objects[0].position.x != 0.0f &&
              Near(locked.state.objects[0].position.y, 0.0f) && Near(locked.state.objects[0].position.z, 0.0f),
          "phase3 axis lock restricts drag to X");

    Document snapped;
    snapped.viewportWidth = 800.0f;
    snapped.viewportHeight = 600.0f;
    snapped.FrameAll();
    snapped.SetCursor3D({0.0f, 0.0f, 0.0f});
    snapped.SetSnapConfig(1, 0.25f, 15.0f);
    float sx = 0.0f;
    float sy = 0.0f;
    const Vec3 target = snapped.state.objects[0].mesh.positions[0];
    Project(snapped, target, &sx, &sy);
    Vec3 hit{0.0f, 0.0f, 0.0f};
    Check(snapped.SnapWorldAt(sx, sy, &hit), "phase3 snap to vertex finds target");
    Check(Length(hit - target) < 1.0e-2f, "phase3 snap returns vertex position");
    Check(snapped.SceneJson().find("\"snapTargets\":1") != std::string::npos, "phase3 scene json snap config");

    Document mirror;
    mirror.SetMode(SelectionMode::Vertex);
    int rightVert = -1;
    int leftVert = -1;
    for (int v = 0; v < mirror.state.objects[0].mesh.VertexCount(); ++v) {
      const Vec3& p = mirror.state.objects[0].mesh.positions[v];
      if (p.x > 0.49f && std::fabs(p.y) < 0.01f && p.z > 0.49f) rightVert = v;
      if (p.x < -0.49f && std::fabs(p.y) < 0.01f && p.z > 0.49f) leftVert = v;
    }
    if (rightVert < 0 || leftVert < 0) {
      for (int v = 0; v < mirror.state.objects[0].mesh.VertexCount(); ++v) {
        const Vec3& p = mirror.state.objects[0].mesh.positions[v];
        if (p.x > 0.49f && rightVert < 0) rightVert = v;
        if (p.x < -0.49f && leftVert < 0) leftVert = v;
      }
    }
    mirror.SetMirrorAxis(1);
    mirror.state.sel.verts[rightVert] = 1;
    const float leftBefore = mirror.state.objects[0].mesh.positions[leftVert].y;
    Check(mirror.ApplyTransform(0, 2, 0.5f), "phase3 mirror axis transform runs");
    Check(Near(mirror.state.objects[0].mesh.positions[rightVert].y, 0.5f, 1.0e-3f),
          "phase3 mirror moves selected vertex");
    Check(Near(mirror.state.objects[0].mesh.positions[leftVert].y, leftBefore + 0.5f, 1.0e-3f),
          "phase3 mirror moves counterpart vertex");

    Document cursorOverlay;
    cursorOverlay.viewportWidth = 800.0f;
    cursorOverlay.viewportHeight = 600.0f;
    cursorOverlay.FrameAll();
    cursorOverlay.SetCursor3D({5.0f, 0.0f, 0.0f});
    cursorOverlay.BuildOverlay();
    bool markerNearCursor = false;
    for (size_t i = 0; i + 6 < cursorOverlay.overlayVertices.size(); i += 7) {
      if (std::fabs(cursorOverlay.overlayVertices[i] - 5.0f) < 0.5f &&
          std::fabs(cursorOverlay.overlayVertices[i + 1]) < 0.5f &&
          std::fabs(cursorOverlay.overlayVertices[i + 2]) < 0.5f) {
        markerNearCursor = true;
        break;
      }
    }
    Check(markerNearCursor, "phase3 cursor overlay marker follows cursor position");
  }
  // Knife cut and Knife Project.
  {
    Document doc;
    doc.viewportWidth = 800.0f;
    doc.viewportHeight = 600.0f;
    doc.FrameAll();
    const Vec3 a{-0.5f, 0.0f, 0.5f};
    const Vec3 b{0.5f, 1.0f, 0.5f};
    float ax = 0.0f, ay = 0.0f, bx = 0.0f, by = 0.0f;
    Project(doc, a, &ax, &ay);
    Project(doc, b, &bx, &by);
    doc.KnifeBegin(ax, ay);
    doc.KnifeAddPoint((ax + bx) * 0.5f, (ay + by) * 0.5f);
    doc.KnifeAddPoint(bx, by);
    Check(doc.SceneJson().find("\"knifeActive\":true") != std::string::npos, "phase3 knife session exposed");
    Check(doc.KnifeFinish(), "phase3 knife cut runs");
    Check(doc.UndoLabel() == "Faca", "phase3 knife label");
    Check(doc.state.objects[0].mesh.FaceCount() > 6, "phase3 knife splits faces");
    doc.KnifeBegin(100.0f, 100.0f);
    doc.KnifeCancel();
    Check(doc.SceneJson().find("\"knifeActive\":false") != std::string::npos, "phase3 knife cancel clears session");

    Document proj;
    proj.viewportWidth = 800.0f;
    proj.viewportHeight = 600.0f;
    proj.FrameAll();
    Object cutter;
    cutter.name = "Cortador";
    cutter.mesh = MakeSphere(0.2f, 12, 6);
    cutter.position = {0.0f, 0.5f, 0.0f};
    proj.state.objects.push_back(cutter);
    Check(proj.KnifeProjectObject(1), "phase3 knife project runs");
    Check(proj.UndoLabel() == "Knife Project", "phase3 knife project label");
    Check(proj.state.objects[0].mesh.FaceCount() > 6, "phase3 knife project cuts mesh");
  }
}

void TestPhase4Modifiers() {
  const Mesh box = MakeBox();

  // Screw: full turn merges the end ring, half turn keeps it, pitch lifts along the axis.
  {
    Mesh profile = MakePlane(0.5f, 1.0f);
    for (Vec3& p : profile.positions) p.x += 1.0f;
    const Mesh full = ScrewMesh(profile, 1, 8, 360.0f, 0.0f, true);
    Check(full.VertexCount() == 32, "phase4 screw full turn merged vertex count");
    Check(full.FaceCount() == 32, "phase4 screw full turn face count");
    Check(IsClosedManifold(full), "phase4 screw full turn closed manifold");
    const Mesh half = ScrewMesh(profile, 1, 8, 180.0f, 0.0f, false);
    Check(half.VertexCount() == 36, "phase4 screw half turn keeps end ring");
    const Mesh pitched = ScrewMesh(profile, 1, 8, 360.0f, 0.5f, false);
    const Aabb pb = MeshBounds(pitched);
    Check(Near(pb.max.y - pb.min.y, 0.5f, 1.0e-3f), "phase4 screw pitch lifts end ring");
  }

  // Wireframe: one strip per edge, fixed and relative thickness.
  {
    const Mesh fixed = WireframeMesh(box, 0.05f, false);
    Check(fixed.VertexCount() == 48 && fixed.FaceCount() == 12, "phase4 wireframe edge strips");
    const Aabb fb = MeshBounds(fixed);
    Check(fb.max.x - fb.min.x > 1.03f && fb.max.x - fb.min.x < 1.04f, "phase4 wireframe fixed thickness");
    const Mesh relative = WireframeMesh(box, 0.1f, true);
    const Aabb rb = MeshBounds(relative);
    Check(rb.max.x - rb.min.x > 1.06f && rb.max.x - rb.min.x > fb.max.x - fb.min.x + 0.02f, "phase4 wireframe relative thickness");
  }

  // Decimate: QEM collapse, planar mode, and triangle target.
  {
    const Mesh sphere = MakeSphere(0.5f, 16, 8);
    const int origV = sphere.VertexCount();
    const int origF = sphere.FaceCount();
    const Mesh dec = DecimateMesh(sphere, 0, 0.5f, 5.0f, 0.0f);
    Check(dec.VertexCount() < origV && dec.VertexCount() >= 3, "phase4 decimate collapse reduces vertices");
    Check(dec.FaceCount() > 0 && dec.FaceCount() < origF, "phase4 decimate collapse reduces faces");
    bool valid = true;
    for (const Face& f : dec.faces) {
      if (f.v.size() < 3) valid = false;
      for (int v : f.v) {
        if (v < 0 || v >= dec.VertexCount()) valid = false;
      }
    }
    Check(valid, "phase4 decimate keeps valid face indices");
    Check(IsClosedManifold(dec), "phase4 decimate collapse keeps closed manifold");

    Mesh grid = MakeGrid(2.0f, 2.0f, 4);
    for (Vec3& p : grid.positions) p.y += 5.0f;
    const int gridV = grid.VertexCount();
    const Mesh planar = DecimateMesh(grid, 1, 0.6f, 5.0f, 0.0f);
    Check(planar.VertexCount() < gridV && planar.FaceCount() > 0, "phase4 decimate planar reduces mesh");
    bool flat = true;
    for (const Vec3& p : planar.positions) {
      if (std::fabs(p.y - 5.0f) > 1.0e-3f) flat = false;
    }
    Check(flat, "phase4 decimate planar preserves plane height");

    const Mesh boxPlanar = DecimateMesh(box, 1, 0.5f, 5.0f, 0.0f);
    Check(boxPlanar.VertexCount() == 8, "phase4 decimate planar skips sharp angles");

    const Mesh limited = DecimateMesh(sphere, 0, 0.9f, 5.0f, 30.0f);
    float tris = 0.0f;
    for (const Face& f : limited.faces) tris += static_cast<float>(std::max(0, static_cast<int>(f.v.size()) - 2));
    Check(tris <= 30.0f && limited.FaceCount() > 0, "phase4 decimate respects triangle target");
  }

  // Shrinkwrap: surface projection, nearest vertex and ray along normal.
  {
    const Mesh target = MakePlane(2.0f, 2.0f);
    Mesh floating = MakePlane(1.0f, 1.0f);
    for (Vec3& p : floating.positions) p.y += 1.0f;
    const Mesh wrapped = ShrinkwrapMesh(floating, target, 0, 0.0f);
    bool onPlane = true;
    for (const Vec3& p : wrapped.positions) {
      if (std::fabs(p.y) > 1.0e-3f) onPlane = false;
    }
    Check(onPlane, "phase4 shrinkwrap surface projects onto target");

    const Mesh vertexWrapped = ShrinkwrapMesh(floating, target, 1, 0.0f);
    bool atTargetVertex = true;
    for (const Vec3& p : vertexWrapped.positions) {
      bool found = false;
      for (const Vec3& q : target.positions) {
        if (Length(p - q) < 1.0e-3f) found = true;
      }
      if (!found) atTargetVertex = false;
    }
    Check(atTargetVertex, "phase4 shrinkwrap nearest vertex snaps to target vertices");

    Mesh high = MakePlane(2.0f, 2.0f);
    for (Vec3& p : high.positions) p.y += 2.0f;
    Mesh lower = MakePlane(1.0f, 1.0f);
    const Mesh rayWrapped = ShrinkwrapMesh(lower, high, 2, 0.25f);
    bool onOffsetPlane = true;
    for (const Vec3& p : rayWrapped.positions) {
      if (std::fabs(p.y - 2.25f) > 1.0e-3f) onOffsetPlane = false;
    }
    Check(onOffsetPlane, "phase4 shrinkwrap normal ray adds offset");
  }

  // Lattice: moved control point deforms the matching region of the mesh.
  {
    Mesh lattice = MakeBox();
    lattice.positions[6] = {0.25f, 0.75f, 0.25f};
    const Mesh deformed = LatticeMesh(box, lattice);
    Check(Near(deformed.positions[6].x, 0.25f, 1.0e-3f) && Near(deformed.positions[6].y, 0.75f, 1.0e-3f) &&
              Near(deformed.positions[6].z, 0.25f, 1.0e-3f),
          "phase4 lattice moves region by control point");
    Check(Near(deformed.positions[0].x, -0.5f, 1.0e-3f) && Near(deformed.positions[0].y, 0.0f, 1.0e-3f),
          "phase4 lattice leaves untouched corner");
  }

  // Curve: bend along a straight path and stretch along the same path.
  {
    Mesh path;
    path.positions = {{0.0f, 0.0f, 0.0f}, {2.0f, 0.0f, 0.0f}};
    const Mesh bent = CurveModifierMesh(box, path, 0, 1.0f, 0);
    const Aabb bb = MeshBounds(bent);
    Check(Near(bb.min.x, 0.0f, 1.0e-3f) && Near(bb.max.x, 2.0f, 1.0e-3f), "phase4 curve maps extent along path");
    Check(Near(bb.max.y - bb.min.y, 1.0f, 1.0e-3f) && Near(bb.max.z - bb.min.z, 1.0f, 1.0e-3f),
          "phase4 curve bend keeps cross section");
    const Mesh stretched = CurveModifierMesh(box, path, 1, 1.0f, 0);
    const Aabb sb = MeshBounds(stretched);
    Check(Near(sb.max.x, 2.0f, 1.0e-3f) && Near(sb.max.y - sb.min.y, 2.0f, 1.0e-3f),
          "phase4 curve stretch scales cross section");
  }

  // Skin: rings around edges, original faces replaced, closed loop tube.
  {
    const Mesh planed = SkinMesh(MakePlane(1.0f, 1.0f), 0.05f, 0);
    Check(planed.VertexCount() == 4 + 4 * 6, "phase4 skin ring per vertex");
    Check(planed.FaceCount() == 4 * 6, "phase4 skin quads replace original faces");
    Check(IsClosedManifold(planed), "phase4 skin closed loop is manifold");
    const Mesh skinned = SkinMesh(box, 0.05f, 0);
    Check(skinned.VertexCount() == 8 + 8 * 6, "phase4 skin cube vertex count");
    Check(skinned.FaceCount() == 12 * 6, "phase4 skin cube face count");
    const Aabb kb = MeshBounds(skinned);
    Check(kb.min.x < -0.5f || kb.max.x > 0.5f || kb.min.y < 0.0f || kb.max.y > 1.0f,
          "phase4 skin expands around edges");
    const Mesh skinnedSmooth = SkinMesh(box, 0.05f, 1);
    Check(skinnedSmooth.VertexCount() == skinned.VertexCount() && skinnedSmooth.FaceCount() == skinned.FaceCount(),
          "phase4 skin smoothing keeps topology");
  }

  // Subdivision creases and keep corners.
  {
    Topology topo = BuildTopology(box);
    Mesh creasedMesh = box;
    creasedMesh.edgeAttributes.clear();
    for (const Edge& e : topo.edges) {
      EdgeAttribute attr;
      attr.key = EdgeKey(e.a, e.b);
      attr.crease = 1.0f;
      SetEdgeAttribute(creasedMesh, attr.key, attr);
    }
    const Mesh smoothCC = CatmullClark(box, 1);
    const Mesh creasedKeep = CatmullClarkCreased(creasedMesh, 1, true);
    const Mesh creasedFree = CatmullClarkCreased(creasedMesh, 1, false);
    Check(Length(smoothCC.positions[0] - box.positions[0]) > 0.01f, "phase4 subdivision smooths corner");
    Check(Near(Length(creasedKeep.positions[0] - box.positions[0]), 0.0f, 1.0e-4f),
          "phase4 creased subdivision keeps fully creased corner");
    Check(Length(creasedFree.positions[0] - box.positions[0]) > 0.01f,
          "phase4 creased subdivision without keep corners smooths corner");
    const int nv = box.VertexCount();
    bool edgeMid = true;
    for (const Edge& e : topo.edges) {
      const uint64_t key = EdgeKey(e.a, e.b);
      const auto it = topo.edgeMap.find(key);
      const int index = it == topo.edgeMap.end() ? -1 : it->second;
      if (index < 0) {
        edgeMid = false;
        continue;
      }
      const Vec3 mid = (box.positions[e.a] + box.positions[e.b]) * 0.5f;
      if (Length(creasedKeep.positions[nv + index] - mid) > 1.0e-4f) edgeMid = false;
    }
    Check(edgeMid, "phase4 creased subdivision keeps creased edge midpoints");
  }

  // Bend, stretch, cast axis and displace modes.
  {
    const Mesh stretched = BendOrStretchMesh(box, 3, 1, 0.5f);
    const Aabb sb = MeshBounds(stretched);
    Check(Near(sb.min.y, 0.25f, 1.0e-3f) && Near(sb.max.y, 1.25f, 1.0e-3f), "phase4 stretch scales along axis");
    const Mesh bent = BendOrStretchMesh(box, 2, 1, 90.0f);
    float bentMax = 0.0f;
    for (int i = 0; i < bent.VertexCount(); ++i) {
      bentMax = std::max(bentMax, Length(bent.positions[i] - box.positions[i]));
    }
    Check(bentMax > 0.1f, "phase4 bend moves vertices around chosen axis");

    Object castObj;
    castObj.mesh = box;
    Modifier castMod;
    castMod.type = ModifierType::Cast;
    castMod.params = {1.0f, 1.0f, 3.0f, 0.0f};
    castObj.modifiers = {castMod};
    const Mesh castZ = EvaluateObject(castObj, nullptr);
    bool onCylinder = true;
    bool zUnchanged = true;
    for (int i = 0; i < castZ.VertexCount(); ++i) {
      const Vec3 rel{castZ.positions[i].x, castZ.positions[i].y - 0.5f, 0.0f};
      if (std::fabs(Length(rel) - 0.5f) > 1.0e-3f) onCylinder = false;
      if (std::fabs(castZ.positions[i].z - box.positions[i].z) > 1.0e-4f) zUnchanged = false;
    }
    Check(onCylinder && zUnchanged, "phase4 cast cylinder uses selected axis");

    auto evalDisplace = [](const Mesh& source, float strength, int direction, int coords, int texture) {
      Object obj;
      obj.mesh = source;
      Modifier mod;
      mod.type = ModifierType::Displace;
      mod.params = {strength, static_cast<float>(direction), static_cast<float>(coords), static_cast<float>(texture)};
      obj.modifiers = {mod};
      return EvaluateObject(obj, nullptr);
    };
    const Mesh noiseX = evalDisplace(box, 0.1f, 1, 0, 0);
    const Mesh voronoiX = evalDisplace(box, 0.1f, 1, 0, 1);
    bool onlyX = true;
    bool axisMoved = false;
    float noiseVoronoiDiff = 0.0f;
    for (int i = 0; i < box.VertexCount(); ++i) {
      if (std::fabs(noiseX.positions[i].y - box.positions[i].y) > 1.0e-4f ||
          std::fabs(noiseX.positions[i].z - box.positions[i].z) > 1.0e-4f) {
        onlyX = false;
      }
      if (std::fabs(noiseX.positions[i].x - box.positions[i].x) > 1.0e-3f) axisMoved = true;
      noiseVoronoiDiff = std::max(noiseVoronoiDiff,
                                  std::fabs(noiseX.positions[i].x - voronoiX.positions[i].x));
    }
    Check(onlyX && axisMoved, "phase4 displace noise follows chosen axis");
    Check(noiseVoronoiDiff > 1.0e-3f, "phase4 displace voronoi differs from value noise");

    Mesh colorBox = MakeBox();
    colorBox.cornerColor.assign(colorBox.CornerCount(), Vec4{1.0f, 1.0f, 1.0f, 1.0f});
    const Mesh white = evalDisplace(colorBox, 0.1f, 0, 0, 2);
    const Aabb wb = MeshBounds(white);
    Check(wb.max.y > 1.05f && wb.min.y < -0.05f, "phase4 displace image mode uses vertex color luminance");
    colorBox.cornerColor.assign(colorBox.CornerCount(), Vec4{0.0f, 0.0f, 0.0f, 1.0f});
    const Mesh black = evalDisplace(colorBox, 0.1f, 0, 0, 2);
    bool blackUnchanged = true;
    for (int i = 0; i < box.VertexCount(); ++i) {
      if (Length(black.positions[i] - box.positions[i]) > 1.0e-4f) blackUnchanged = false;
    }
    Check(blackUnchanged, "phase4 displace image mode black color is neutral");

    Mesh uvBox = MakeBox();
    uvBox.cornerUV.resize(uvBox.CornerCount());
    for (size_t i = 0; i < uvBox.cornerUV.size(); ++i) {
      uvBox.cornerUV[i] = {static_cast<float>(i % 4) * 0.25f, static_cast<float>(i / 4) * 0.25f};
    }
    const Mesh uvDisplaced = evalDisplace(uvBox, 0.1f, 0, 1, 0);
    float uvMax = 0.0f;
    for (int i = 0; i < uvBox.VertexCount(); ++i) {
      uvMax = std::max(uvMax, Length(uvDisplaced.positions[i] - uvBox.positions[i]));
    }
    Check(uvMax > 0.005f && uvMax <= 0.1f + 1.0e-3f, "phase4 displace UV coordinates sample noise");
  }

  // Weld centroid mode.
  {
    Mesh weld;
    weld.positions = {{0.0f, 0.0f, 0.0f},   {1.0f, 0.0f, 0.0f},   {1.0f, 0.0f, 1.0f},
                      {0.0f, 0.0f, 1.0f},   {0.001f, 0.0f, 0.0f}, {1.001f, 0.0f, 0.0f},
                      {1.001f, 0.0f, 1.0f}, {0.001f, 0.0f, 1.0f}};
    weld.faces = {{{0, 1, 2, 3}}, {{4, 5, 6, 7}}};
    WeldVerticesMode(weld, 0.01f, 1);
    Check(weld.VertexCount() == 4, "phase4 weld centroid merges close vertices");
    Check(Near(weld.positions[0].x, 0.0005f, 1.0e-5f), "phase4 weld centroid averages cluster");
  }

  // Boolean collection mode and tolerance.
  {
    Document doc;
    Object second;
    second.name = "Segundo";
    second.mesh = MakeBox();
    second.position = {0.5f, 0.0f, 0.0f};
    second.collection = 1;
    doc.state.objects.push_back(second);
    Object far;
    far.name = "Distante";
    far.mesh = MakeBox();
    far.position = {2.0f, 0.0f, 0.0f};
    far.collection = 0;
    doc.state.objects.push_back(far);
    doc.SelectObject(0);
    doc.state.objects[0].modifiers.clear();
    Check(doc.AddModifier(static_cast<int>(ModifierType::Boolean)), "phase4 add boolean for collection");
    Check(doc.SetModifierParam(0, 2, 1.0f), "phase4 boolean accepts collection index");
    Check(doc.SetModifierParam(0, 3, 0.01f) && Near(doc.state.objects[0].modifiers[0].params[3], 0.01f),
          "phase4 boolean accepts tolerance");
    const Mesh result = EvaluateObject(doc.state.objects[0], &doc.state.objects);
    Check(!result.faces.empty(), "phase4 boolean collection result has faces");
    float maxX = -1.0e9f;
    for (const Vec3& p : result.positions) maxX = std::max(maxX, p.x);
    Check(Near(maxX, 1.0f, 2.0e-2f), "phase4 boolean collection uses only matching objects");
    const Mesh tol = BooleanMeshTol(MakeBox(), [] {
      Mesh moved = MakeBox();
      for (Vec3& p : moved.positions) p.x += 0.5f;
      return moved;
    }(), 0, 0.005f);
    Check(!tol.faces.empty(), "phase4 boolean tolerance returns faces");
  }

  // Document defaults and parameter clamps for the new modifiers.
  {
    Document doc;
    auto clearStack = [&doc]() { doc.state.objects[0].modifiers.clear(); };

    clearStack();
    Check(!doc.AddModifier(-1) && !doc.AddModifier(99), "phase4 rejects invalid modifier types");
    Check(doc.AddModifier(static_cast<int>(ModifierType::Screw)), "phase4 add screw");
    Check(Near(doc.state.objects[0].modifiers[0].params[0], 1.0f) &&
              Near(doc.state.objects[0].modifiers[0].params[1], 24.0f) &&
              Near(doc.state.objects[0].modifiers[0].params[2], 360.0f),
          "phase4 screw defaults");
    Check(doc.SetModifierParam(0, 0, 2.0f) && Near(doc.state.objects[0].modifiers[0].params[0], 2.0f),
          "phase4 screw axis param");
    Check(doc.SetModifierParam(0, 1, 500.0f) && Near(doc.state.objects[0].modifiers[0].params[1], 128.0f),
          "phase4 screw steps clamp");
    Check(doc.SetModifierParam(0, 2, -900.0f) && Near(doc.state.objects[0].modifiers[0].params[2], -720.0f),
          "phase4 screw angle clamp");
    Check(doc.SetModifierParam(0, 3, 5.0f) && Near(doc.state.objects[0].modifiers[0].params[3], 2.0f),
          "phase4 screw pitch clamp");

    clearStack();
    Check(doc.AddModifier(static_cast<int>(ModifierType::Wireframe)), "phase4 add wireframe");
    Check(Near(doc.state.objects[0].modifiers[0].params[0], 0.05f), "phase4 wireframe default thickness");
    Check(doc.SetModifierParam(0, 0, 0.0f) && Near(doc.state.objects[0].modifiers[0].params[0], 0.001f),
          "phase4 wireframe thickness clamp");
    Check(doc.SetModifierParam(0, 1, 1.0f) && Near(doc.state.objects[0].modifiers[0].params[1], 1.0f),
          "phase4 wireframe relative param");

    clearStack();
    Check(doc.AddModifier(static_cast<int>(ModifierType::Decimate)), "phase4 add decimate");
    Check(doc.SetModifierParam(0, 0, 1.0f) && Near(doc.state.objects[0].modifiers[0].params[0], 1.0f),
          "phase4 decimate mode");
    Check(doc.SetModifierParam(0, 1, 0.0f) && Near(doc.state.objects[0].modifiers[0].params[1], 0.05f),
          "phase4 decimate ratio clamp");
    Check(doc.SetModifierParam(0, 2, 200.0f) && Near(doc.state.objects[0].modifiers[0].params[2], 90.0f),
          "phase4 decimate angle clamp");
    Check(doc.SetModifierParam(0, 3, 500.0f) && Near(doc.state.objects[0].modifiers[0].params[3], 500.0f),
          "phase4 decimate triangle target param");

    clearStack();
    Check(doc.AddModifier(static_cast<int>(ModifierType::Shrinkwrap)), "phase4 add shrinkwrap");
    Check(Near(doc.state.objects[0].modifiers[0].params[2], -1.0f), "phase4 shrinkwrap default no target");
    Check(doc.SetModifierParam(0, 2, 1.0f) && Near(doc.state.objects[0].modifiers[0].params[2], 1.0f),
          "phase4 shrinkwrap target param");
    Check(doc.SetModifierParam(0, 1, -5.0f) && Near(doc.state.objects[0].modifiers[0].params[1], -1.0f),
          "phase4 shrinkwrap offset clamp");

    clearStack();
    Check(doc.AddModifier(static_cast<int>(ModifierType::Lattice)), "phase4 add lattice");
    Check(Near(doc.state.objects[0].modifiers[0].params[0], -1.0f), "phase4 lattice default no cage");
    Check(doc.SetModifierParam(0, 0, 2.0f) && Near(doc.state.objects[0].modifiers[0].params[0], 2.0f),
          "phase4 lattice target param");

    clearStack();
    Check(doc.AddModifier(static_cast<int>(ModifierType::Curve)), "phase4 add curve");
    Check(doc.SetModifierParam(0, 0, 1.0f) && Near(doc.state.objects[0].modifiers[0].params[0], 1.0f),
          "phase4 curve mode param");
    Check(doc.SetModifierParam(0, 1, 2.0f) && Near(doc.state.objects[0].modifiers[0].params[1], 2.0f),
          "phase4 curve path target param");
    Check(doc.SetModifierParam(0, 2, 0.0f) && Near(doc.state.objects[0].modifiers[0].params[2], 0.01f),
          "phase4 curve factor clamp");
    Check(doc.SetModifierParam(0, 3, 9.0f) && Near(doc.state.objects[0].modifiers[0].params[3], 2.0f),
          "phase4 curve axis clamp");

    clearStack();
    Check(doc.AddModifier(static_cast<int>(ModifierType::Skin)), "phase4 add skin");
    Check(doc.SetModifierParam(0, 0, 5.0f) && Near(doc.state.objects[0].modifiers[0].params[0], 2.0f),
          "phase4 skin radius clamp");
    Check(doc.SetModifierParam(0, 1, 9.0f) && Near(doc.state.objects[0].modifiers[0].params[1], 4.0f),
          "phase4 skin smoothing clamp");

    clearStack();
    Check(doc.AddModifier(static_cast<int>(ModifierType::Multires)), "phase4 add multires");
    Check(doc.SetModifierParam(0, 0, 0.0f) && Near(doc.state.objects[0].modifiers[0].params[0], 1.0f),
          "phase4 multires level min clamp");
    Check(doc.SetModifierParam(0, 0, 9.0f) && Near(doc.state.objects[0].modifiers[0].params[0], 4.0f),
          "phase4 multires level max clamp");
    const Mesh multires = EvaluateObject(doc.state.objects[0], nullptr);
    Check(multires.VertexCount() > doc.state.objects[0].mesh.VertexCount(), "phase4 multires subdivides mesh");

    clearStack();
    Check(doc.AddModifier(static_cast<int>(ModifierType::Subdivision)), "phase4 add subdivision");
    Check(doc.SetModifierParam(0, 0, 0.0f) && Near(doc.state.objects[0].modifiers[0].params[0], 0.0f),
          "phase4 subdivision accepts level zero");
    Check(doc.SetModifierParam(0, 2, 1.0f) && Near(doc.state.objects[0].modifiers[0].params[2], 1.0f),
          "phase4 subdivision keep corners param");

    clearStack();
    Check(doc.AddModifier(static_cast<int>(ModifierType::SimpleDeform)), "phase4 add simple deform");
    Check(doc.SetModifierParam(0, 0, 2.0f) && Near(doc.state.objects[0].modifiers[0].params[2], 90.0f),
          "phase4 bend resets angle");
    Check(doc.SetModifierParam(0, 0, 3.0f) && Near(doc.state.objects[0].modifiers[0].params[2], 90.0f),
          "phase4 stretch resets factor");
    Check(doc.SetModifierParam(0, 2, 5.0f) && Near(doc.state.objects[0].modifiers[0].params[2], 1.0f),
          "phase4 stretch factor clamp");

    clearStack();
    Check(doc.AddModifier(static_cast<int>(ModifierType::Cast)), "phase4 add cast");
    Check(Near(doc.state.objects[0].modifiers[0].params[1], 0.5f), "phase4 cast default intensity");
    Check(doc.SetModifierParam(0, 2, 3.0f) && Near(doc.state.objects[0].modifiers[0].params[2], 3.0f),
          "phase4 cast axis param");

    clearStack();
    Check(doc.AddModifier(static_cast<int>(ModifierType::Displace)), "phase4 add displace");
    Check(doc.SetModifierParam(0, 2, 2.0f) && Near(doc.state.objects[0].modifiers[0].params[2], 2.0f),
          "phase4 displace coordinates param");
    Check(doc.SetModifierParam(0, 3, 1.0f) && Near(doc.state.objects[0].modifiers[0].params[3], 1.0f),
          "phase4 displace texture param");

    clearStack();
    Check(doc.AddModifier(static_cast<int>(ModifierType::Weld)), "phase4 add weld");
    Check(doc.SetModifierParam(0, 1, 1.0f) && Near(doc.state.objects[0].modifiers[0].params[1], 1.0f),
          "phase4 weld centroid param");
  }

  // Shrinkwrap evaluated through the document with target world transform.
  {
    Document doc;
    doc.state.objects[0].mesh = MakeBox();
    doc.state.objects[0].modifiers.clear();
    Object plane;
    plane.name = "Plano alvo";
    plane.mesh = MakePlane(2.0f, 2.0f);
    plane.position = {0.0f, -1.0f, 0.0f};
    doc.state.objects.push_back(plane);
    doc.SelectObject(0);
    Check(doc.AddModifier(static_cast<int>(ModifierType::Shrinkwrap)), "phase4 document shrinkwrap add");
    Check(doc.SetModifierParam(0, 2, 1.0f), "phase4 document shrinkwrap target");
    const Mesh wrapped = EvaluateObject(doc.state.objects[0], &doc.state.objects);
    bool flat = true;
    for (const Vec3& p : wrapped.positions) {
      if (std::fabs(p.y + 1.0f) > 1.0e-3f) flat = false;
    }
    Check(flat, "phase4 document shrinkwrap uses target world position");
  }

  // Applying stack prefix, copying and presets.
  {
    Document doc;
    doc.state.objects[0].mesh = MakeBox();
    doc.state.objects[0].modifiers.clear();
    Check(doc.AddModifier(static_cast<int>(ModifierType::Array)), "phase4 apply test add array");
    Check(doc.AddModifier(static_cast<int>(ModifierType::Triangulate)), "phase4 apply test add triangulate");
    Check(!doc.ApplyModifier(5), "phase4 apply modifier rejects invalid index");
    Check(doc.ApplyModifier(0), "phase4 apply first modifier");
    Check(doc.state.objects[0].modifiers.size() == 1 &&
              doc.state.objects[0].modifiers[0].type == ModifierType::Triangulate,
          "phase4 apply keeps suffix modifiers");
    Check(doc.state.objects[0].mesh.VertexCount() == 16, "phase4 apply bakes prefix only");
    bool quads = true;
    for (const Face& f : doc.state.objects[0].mesh.faces) {
      if (f.v.size() != 4) quads = false;
    }
    Check(quads, "phase4 apply does not bake later modifiers");
    Check(doc.UndoLabel() == "Aplicar modificador", "phase4 apply modifier undo label");
    Check(doc.ApplyModifier(0), "phase4 apply remaining modifier");
    Check(doc.state.objects[0].modifiers.empty() && doc.state.objects[0].mesh.FaceCount() == 24,
          "phase4 apply final modifier triangulates");
    Check(!doc.ApplyModifier(0), "phase4 apply modifier fails on empty stack");
  }
  {
    Document doc;
    doc.state.objects[0].modifiers.clear();
    doc.AddModifier(static_cast<int>(ModifierType::Array));
    doc.AddModifier(static_cast<int>(ModifierType::Smooth));
    doc.AddPrimitive(static_cast<int>(PrimitiveType::Box));
    doc.SelectObject(0);
    Check(!doc.CopyModifiersToObject(0), "phase4 copy modifiers rejects self");
    Check(!doc.CopyModifiersToObject(9), "phase4 copy modifiers rejects invalid target");
    Check(doc.CopyModifiersToObject(1), "phase4 copy modifiers to other object");
    Check(doc.state.objects[1].modifiers.size() == 2 &&
              doc.state.objects[1].modifiers[0].type == ModifierType::Array &&
              doc.state.objects[1].modifiers[1].type == ModifierType::Smooth,
          "phase4 copied modifier stack matches");
    Check(doc.UndoLabel() == "Copiar modificadores", "phase4 copy modifiers undo label");
    Check(doc.Undo() && doc.state.objects[1].modifiers.empty(), "phase4 undo copy modifiers");
  }
  {
    Document doc;
    doc.state.objects[0].modifiers.clear();
    doc.AddModifier(static_cast<int>(ModifierType::Bevel));
    doc.AddModifier(static_cast<int>(ModifierType::Triangulate));
    Check(doc.SaveModifierPreset("Base chanfrada") == 0, "phase4 save modifier preset");
    Check(doc.ModifierPresetCount() == 1 && doc.ModifierPresetAt(0).name == "Base chanfrada" &&
              doc.ModifierPresetAt(0).stack.size() == 2,
          "phase4 preset stores name and stack");
    Check(doc.SaveModifierPreset("") == 1 && doc.ModifierPresetAt(1).name == "Preset 2",
          "phase4 preset auto name");
    Check(doc.SaveModifierPreset("Base chanfrada") == 0 && doc.ModifierPresetCount() == 2,
          "phase4 preset same name overwrites");
    doc.state.objects[0].modifiers.clear();
    Check(doc.ApplyModifierPreset(0), "phase4 apply modifier preset");
    Check(doc.state.objects[0].modifiers.size() == 2 &&
              doc.state.objects[0].modifiers[0].type == ModifierType::Bevel &&
              doc.state.objects[0].modifiers[1].type == ModifierType::Triangulate,
          "phase4 preset restores full stack");
    Check(doc.UndoLabel() == "Aplicar preset", "phase4 apply preset undo label");
    Check(!doc.ApplyModifierPreset(-1) && !doc.ApplyModifierPreset(99), "phase4 apply preset rejects invalid");
    const std::string json = doc.SceneJson();
    Check(json.find("\"modifierPresets\":[") != std::string::npos &&
              json.find("Base chanfrada") != std::string::npos,
          "phase4 scene json exposes modifier presets");
    Check(doc.DeleteModifierPreset(0) && doc.ModifierPresetCount() == 1, "phase4 delete modifier preset");
    Check(doc.ModifierPresetAt(0).name == "Preset 2", "phase4 delete preset shifts remaining");
    Check(doc.SaveModifierPreset("") == 1 && doc.ModifierPresetAt(1).name == "Preset 3",
          "phase4 preset auto name avoids existing names");
    Check(doc.DeleteModifierPreset(1) && doc.ModifierPresetCount() == 1, "phase4 delete second preset");
    Check(!doc.DeleteModifierPreset(99), "phase4 delete preset rejects invalid");
    Check(doc.ModifierPresetAt(99).stack.empty(), "phase4 preset at invalid index is empty");
  }

  // Project v5 roundtrip with high modifier types and presets.
  {
    Document doc;
    doc.name = "Projeto Fase 4";
    doc.state.objects[0].modifiers.clear();
    doc.state.objects[0].modifiers.push_back({ModifierType::Screw, true, {2.0f, 12.0f, 360.0f, 0.25f}});
    doc.state.objects[0].modifiers.push_back({ModifierType::Decimate, false, {1.0f, 0.4f, 10.0f, 0.0f}});
    doc.SaveModifierPreset("Industrial");
    const std::string path = "/tmp/caligo_modeler_test_v5.caligo";
    Check(doc.SaveProject(path), "phase4 save project v5");
    Document loaded;
    Check(loaded.LoadProject(path), "phase4 load project v5");
    Check(loaded.name == "Projeto Fase 4", "phase4 project name roundtrip");
    Check(loaded.state.objects[0].modifiers.size() == 2 &&
              loaded.state.objects[0].modifiers[0].type == ModifierType::Screw &&
              Near(loaded.state.objects[0].modifiers[0].params[3], 0.25f) &&
              loaded.state.objects[0].modifiers[1].type == ModifierType::Decimate &&
              !loaded.state.objects[0].modifiers[1].enabled,
          "phase4 high modifier types roundtrip");
    Check(loaded.ModifierPresetCount() == 1 && loaded.ModifierPresetAt(0).name == "Industrial" &&
              loaded.ModifierPresetAt(0).stack.size() == 2 &&
              loaded.ModifierPresetAt(0).stack[0].type == ModifierType::Screw,
          "phase4 modifier presets roundtrip");
  }
}

void TestImportHierarchy() {
  const std::string objPath = "/tmp/caligo_modeler_hierarchy_import.obj";
  {
    std::ofstream out(objPath);
    out << "o Corpo\n"
           "v 0 0 0\nv 1 0 0\nv 0 1 0\n"
           "f 1 2 3\n"
           "o Tampa\n"
           "v 2 0 0\nv 3 0 0\nv 2 1 0\n"
           "f 4 5 6\n";
  }
  Document doc;
  doc.viewportWidth = 800.0f;
  doc.viewportHeight = 600.0f;
  const size_t base = doc.state.objects.size();
  Check(doc.ImportModel(objPath, 0), "hierarchy obj import");
  Check(doc.state.objects.size() == base + 3, "obj import creates main root and two parts");
  if (doc.state.objects.size() == base + 3) {
    const Object& root = doc.state.objects[base];
    Check(root.name == "caligo_modeler_hierarchy_import" && root.mesh.Empty() && root.parent == -1,
          "obj import root is empty and top level");
    Check(doc.state.objects[base + 1].name == "Corpo" &&
              doc.state.objects[base + 1].parent == static_cast<int>(base) &&
              doc.state.objects[base + 2].name == "Tampa" &&
              doc.state.objects[base + 2].parent == static_cast<int>(base),
          "obj groups become children of main root");
    Check(doc.state.active == static_cast<int>(base), "imported main root starts active");
    const Mat4 worldCorpoBefore = ObjectWorldMatrix(doc.state.objects[base + 1], doc.state.objects);
    const Mat4 worldTampaBefore = ObjectWorldMatrix(doc.state.objects[base + 2], doc.state.objects);
    const Vec3 corpoBefore{worldCorpoBefore.m[12], worldCorpoBefore.m[13], worldCorpoBefore.m[14]};
    const Vec3 tampaBefore{worldTampaBefore.m[12], worldTampaBefore.m[13], worldTampaBefore.m[14]};
    doc.SelectObject(static_cast<int>(base));
    Check(doc.ApplyTransform(0, 1, 1.0f), "move imported root");
    const Mat4 worldCorpoAfter = ObjectWorldMatrix(doc.state.objects[base + 1], doc.state.objects);
    const Mat4 worldTampaAfter = ObjectWorldMatrix(doc.state.objects[base + 2], doc.state.objects);
    Check(Near(worldCorpoAfter.m[12], corpoBefore.x + 1.0f, 1.0e-4f) &&
              Near(worldTampaAfter.m[12], tampaBefore.x + 1.0f, 1.0e-4f),
          "moving main root moves every imported part");
    Check(doc.Undo(), "undo imported root move");

    doc.SelectObject(static_cast<int>(base));
    Check(doc.ApplyTransform(2, 0, 2.0f), "scale imported root");
    doc.SelectObject(static_cast<int>(base + 1));
    const Mat4 worldChild = ObjectWorldMatrix(doc.state.objects[base + 1], doc.state.objects);
    const Aabb childBox = MeshBounds(doc.state.objects[base + 1].mesh);
    const Vec3 localCenter = (childBox.min + childBox.max) * 0.5f;
    const Vec4 worldCenter =
        Mat4MulVec4(worldChild, {localCenter.x, localCenter.y, localCenter.z, 1.0f});
    const Vec3 expectedPivot{worldCenter.x, worldCenter.y, worldCenter.z};
    bool pivotVisible = false;
    const Vec3 pivot = doc.SelectionPivot(&pivotVisible);
    Check(pivotVisible && Near(pivot.x, expectedPivot.x, 1.0e-4f) &&
              Near(pivot.y, expectedPivot.y, 1.0e-4f) &&
              Near(pivot.z, expectedPivot.z, 1.0e-4f),
          "selection pivot follows parent hierarchy at geometry center");
    const Vec3 childBefore{worldChild.m[12], worldChild.m[13], worldChild.m[14]};
    Check(doc.ApplyTransform(0, 1, 1.0f), "move child under scaled parent");
    const Mat4 worldChildAfter = ObjectWorldMatrix(doc.state.objects[base + 1], doc.state.objects);
    Check(Near(worldChildAfter.m[12], childBefore.x + 1.0f, 1.0e-4f) &&
              Near(worldChildAfter.m[13], childBefore.y, 1.0e-4f) &&
              Near(worldChildAfter.m[14], childBefore.z, 1.0e-4f),
          "child object move applies world delta through parent scale");

    doc.SelectObject(static_cast<int>(base));
    doc.FrameSelection();
    const WorldBounds importedBounds = ComputeWorldBounds(doc, base);
    const Vec3 expectedCenter = (importedBounds.mn + importedBounds.mx) * 0.5f;
    Check(Near(doc.camera.target.x, expectedCenter.x, 1.0e-3f) &&
              Near(doc.camera.target.y, expectedCenter.y, 1.0e-3f) &&
              Near(doc.camera.target.z, expectedCenter.z, 1.0e-3f),
          "frame selection on empty root uses descendants");
  }

  Document exported;
  exported.state.objects.clear();
  Object root;
  root.name = "Raiz";
  root.position = {5.0f, 0.0f, 0.0f};
  root.scale = {2.0f, 2.0f, 2.0f};
  exported.state.objects.push_back(root);
  Object child;
  child.name = "Filho";
  child.parent = 0;
  child.mesh = MakeBox();
  exported.state.objects.push_back(child);
  exported.state.active = 1;
  const std::string exportedObj = "/tmp/caligo_modeler_hierarchy_export.obj";
  Check(exported.ExportModel(exportedObj, 0), "export hierarchy obj");
  std::ifstream in(exportedObj);
  std::string line;
  float firstX = 0.0f;
  bool gotVertex = false;
  while (std::getline(in, line)) {
    if (line.rfind("v ", 0) == 0) {
      std::istringstream ss(line.substr(2));
      ss >> firstX;
      gotVertex = true;
      break;
    }
  }
  Check(gotVertex && firstX > 3.5f, "obj export applies parent hierarchy transform");
}

void TestObjectPivotRemeshSubdivisionExact() {
  auto volume = [](const Mesh& mesh) {
    float total = 0.0f;
    for (int f = 0; f < mesh.FaceCount(); ++f) {
      const auto& v = mesh.faces[f].v;
      for (size_t i = 1; i + 1 < v.size(); ++i) {
        const Vec3& a = mesh.positions[v[0]];
        const Vec3& b = mesh.positions[v[i]];
        const Vec3& c = mesh.positions[v[i + 1]];
        total += Dot(a, Cross(b, c)) / 6.0f;
      }
    }
    return std::fabs(total);
  };

  // Bounding box center of the evaluated geometry in object mode.
  {
    Document doc;
    Object& obj = doc.state.objects[0];
    obj.mesh = MakeBox(1.0f, 1.0f, 1.0f);
    for (Vec3& p : obj.mesh.positions) p.x += 0.5f;
    obj.position = {0.0f, 0.0f, 0.0f};
    obj.rotation = {0.0f, 0.0f, 0.0f, 1.0f};
    obj.scale = {1.0f, 1.0f, 1.0f};
    doc.SetPivotMode(0);
    bool visible = false;
    const Vec3 pivot = doc.SelectionPivot(&visible);
    Check(visible && Near(pivot.x, 0.5f, 1.0e-4f) && Near(pivot.y, 0.5f, 1.0e-4f) &&
              Near(pivot.z, 0.0f, 1.0e-4f),
          "object pivot at geometry center");
    Check(doc.ApplyTransform(1, 2, 90.0f), "rotate object around geometry center");
    const Mat4 rotatedWorld = ObjectWorldMatrix(doc.state.objects[0], doc.state.objects);
    const Vec4 rotatedCenter = Mat4MulVec4(rotatedWorld, {0.5f, 0.5f, 0.0f, 1.0f});
    Check(Near(rotatedCenter.x, 0.5f, 1.0e-4f) && Near(rotatedCenter.y, 0.5f, 1.0e-4f) &&
              Near(rotatedCenter.z, 0.0f, 1.0e-4f),
          "object rotation keeps geometry center fixed");
    Check(Near(obj.position.x, 0.5f, 1.0e-4f) && Near(obj.position.y, 0.0f, 1.0e-4f) &&
              Near(obj.position.z, 0.5f, 1.0e-4f),
          "object rotation orbits origin around geometry center");
    Check(doc.Undo(), "undo object rotation around center");
    Check(doc.ApplyTransform(2, 0, 2.0f), "scale object around geometry center");
    const Mat4 scaledWorld = ObjectWorldMatrix(doc.state.objects[0], doc.state.objects);
    const Vec4 scaledCenter = Mat4MulVec4(scaledWorld, {0.5f, 0.5f, 0.0f, 1.0f});
    Check(Near(scaledCenter.x, 0.5f, 1.0e-4f) && Near(scaledCenter.y, 0.5f, 1.0e-4f) &&
              Near(doc.state.objects[0].position.x, -0.5f, 1.0e-4f) &&
              Near(doc.state.objects[0].position.y, -0.5f, 1.0e-4f) &&
              Near(doc.state.objects[0].scale.x, 2.0f, 1.0e-4f),
          "object scale keeps geometry center fixed and moves origin");
    Check(doc.Undo(), "undo object scale around center");
    doc.SetPivotMode(5);
    const Vec3 originPivot = doc.SelectionPivot(&visible);
    Check(visible && Near(originPivot.x, 0.0f, 1.0e-4f) && Near(originPivot.y, 0.0f, 1.0e-4f) &&
              Near(originPivot.z, 0.0f, 1.0e-4f),
          "origin pivot mode keeps object origin");
    Check(doc.ApplyTransform(1, 2, 90.0f), "rotate object around origin");
    Check(Near(doc.state.objects[0].position.x, 0.0f, 1.0e-4f) &&
              Near(doc.state.objects[0].position.z, 0.0f, 1.0e-4f),
          "origin pivot rotates in place");
    doc.SetCursor3D({2.0f, 0.0f, 0.0f});
    doc.SetPivotMode(1);
    const Vec3 cursorPivot = doc.SelectionPivot(&visible);
    Check(visible && Near(cursorPivot.x, 2.0f, 1.0e-4f) && Near(cursorPivot.y, 0.0f, 1.0e-4f) &&
              Near(cursorPivot.z, 0.0f, 1.0e-4f),
          "cursor pivot follows cursor in object mode");
    doc.SetPivotMode(0);
  }

  // Remesh modifier: voxels, blocks and smoothing.
  {
    Document doc;
    Check(doc.AddModifier(static_cast<int>(ModifierType::Remesh)), "add remesh modifier");
    Check(doc.state.objects[0].modifiers.size() == 1 &&
              doc.state.objects[0].modifiers[0].type == ModifierType::Remesh,
          "remesh modifier stored");
    const Modifier& mod = doc.state.objects[0].modifiers[0];
    Check(Near(mod.params[0], 0.0f) && Near(mod.params[1], 0.1f) && Near(mod.params[2], 2.0f),
          "remesh modifier defaults");
    Check(doc.SetModifierParam(0, 1, 0.25f) && Near(doc.state.objects[0].modifiers[0].params[1], 0.25f),
          "remesh voxel size");
    Check(doc.SetModifierParam(0, 2, 3.0f) && Near(doc.state.objects[0].modifiers[0].params[2], 3.0f),
          "remesh smooth iterations");
    Check(doc.SetModifierParam(0, 0, 9.0f) && Near(doc.state.objects[0].modifiers[0].params[0], 2.0f),
          "remesh mode clamps");
    Check(!doc.SetModifierParam(0, 3, 1.0f), "remesh rejects unused param");
    const Mesh smoothed = EvaluateObject(doc.state.objects[0], nullptr, 0, false);
    Check(!smoothed.Empty() && IsClosedManifold(smoothed), "remesh smoothing mode closed");
    doc.SetModifierParam(0, 0, 0.0f);
    const Mesh voxels = EvaluateObject(doc.state.objects[0], nullptr, 0, false);
    Check(!voxels.Empty() && IsClosedManifold(voxels), "remesh voxel mode closed");
    doc.SetModifierParam(0, 0, 1.0f);
    const Mesh blocks = EvaluateObject(doc.state.objects[0], nullptr, 0, false);
    Check(!blocks.Empty() && IsClosedManifold(blocks), "remesh block mode closed");
    bool allQuads = true;
    for (const Face& face : blocks.faces) {
      if (face.v.size() != 4) allQuads = false;
    }
    Check(allQuads, "remesh block mode outputs quads");

    const Mesh directBlocks = BlockRemeshMesh(MakeBox(1.0f, 1.0f, 1.0f), 0.25f);
    Check(!directBlocks.Empty(), "block remesh direct produces mesh");
    const Aabb bounds = MeshBounds(directBlocks);
    Check(bounds.max.x - bounds.min.x > 0.9f && bounds.max.x - bounds.min.x < 1.6f,
          "block remesh keeps bounds");
    const Mesh directVoxels = RemeshModifierMesh(MakeBox(1.0f, 1.0f, 1.0f), 0, 0.25f, 2);
    Check(!directVoxels.Empty() && IsClosedManifold(directVoxels), "remesh helper voxel mode");
    const Mesh directSmooth = RemeshModifierMesh(MakeBox(1.0f, 1.0f, 1.0f), 2, 0.25f, 2);
    Check(!directSmooth.Empty() && IsClosedManifold(directSmooth), "remesh helper smooth mode");
  }

  // Subdivision viewport and render levels.
  {
    Object obj;
    obj.mesh = MakeBox(1.0f, 1.0f, 1.0f);
    obj.modifiers.push_back({ModifierType::Subdivision, true, {1.0f, 2.0f, 0.0f, 0.0f}});
    const Mesh viewport = EvaluateObject(obj, nullptr, 0, false);
    const Mesh render = EvaluateObject(obj, nullptr, 0, true);
    Check(viewport.FaceCount() == 24, "subdivision viewport level used by default");
    Check(render.FaceCount() == 96, "subdivision render level used for exports");
    obj.modifiers[0].params[0] = 0.0f;
    Check(EvaluateObject(obj, nullptr, 0, false).FaceCount() == 6,
          "subdivision viewport level zero keeps cage");
    Check(EvaluateObject(obj, nullptr, 0, true).FaceCount() == 96,
          "subdivision render level independent from viewport");

    Document doc;
    doc.state.objects[0].modifiers.push_back({ModifierType::Subdivision, true, {0.0f, 1.0f, 0.0f, 0.0f}});
    const std::string objPath = "/tmp/caligo_modeler_render_level.obj";
    Check(doc.ExportModel(objPath, static_cast<int>(ExportFormat::Obj)), "export obj with render level");
    std::ifstream in(objPath);
    int vertexLines = 0;
    int faceLines = 0;
    std::string line;
    while (std::getline(in, line)) {
      if (line.rfind("v ", 0) == 0) ++vertexLines;
      if (line.rfind("f ", 0) == 0) ++faceLines;
    }
    Check(vertexLines == 26 && faceLines == 24, "obj export uses subdivision render level");
  }

  // Exact rational boolean: volumes, coplanar faces and shared faces.
  {
    const Mesh box = MakeBox(1.0f, 1.0f, 1.0f);
    Mesh shifted = box;
    for (Vec3& p : shifted.positions) p.x += 0.25f;
    const Mesh uni = BooleanMeshExact(box, shifted, 0, 1.0e-5f);
    const Mesh diff = BooleanMeshExact(box, shifted, 1, 1.0e-5f);
    const Mesh inter = BooleanMeshExact(box, shifted, 2, 1.0e-5f);
    Check(Near(volume(uni), 1.25f, 1.0e-3f), "exact boolean union volume");
    Check(Near(volume(diff), 0.25f, 1.0e-3f), "exact boolean difference volume");
    Check(Near(volume(inter), 0.75f, 1.0e-3f), "exact boolean intersection volume");
    Check(IsClosedManifold(uni) && IsClosedManifold(diff) && IsClosedManifold(inter),
          "exact boolean results are closed manifolds");

    const Mesh sameUnion = BooleanMeshExact(box, box, 0, 1.0e-5f);
    const Mesh sameDiff = BooleanMeshExact(box, box, 1, 1.0e-5f);
    Check(Near(volume(sameUnion), 1.0f, 1.0e-3f), "exact boolean coplanar identical union volume");
    Check(sameDiff.Empty() || volume(sameDiff) < 1.0e-4f, "exact boolean identical difference is empty");

    Mesh touching = box;
    for (Vec3& p : touching.positions) p.x += 1.0f;
    const Mesh touchUnion = BooleanMeshExact(box, touching, 0, 1.0e-5f);
    Check(Near(volume(touchUnion), 2.0f, 1.0e-3f), "exact boolean touching shared face union volume");

    const Mesh tolResult = BooleanMeshTol(box, shifted, 0, 1.0e-5f);
    Check(Near(volume(tolResult), 1.25f, 1.0e-3f), "boolean modifier path uses exact solver on small meshes");
  }
}

void TestUVPhase5() {
  // UV layers, seams, unwrap, packing and editor data.
  {
    Document doc;
    doc.AddPrimitive(0);
    auto meshOf = [&]() -> Mesh& { return doc.state.objects.at(static_cast<size_t>(doc.state.active)).mesh; };
    Check(doc.ActiveObject() != nullptr, "uv: active object exists");
    Check(doc.UVProject(0, 1.0f, 1), "uv: box projection");
    Check(meshOf().cornerUV.size() == meshOf().CornerCount(), "uv: box projection fills corners");
    Check(meshOf().uvLayers.size() == 1 && meshOf().uvLayers[0].uv.size() == meshOf().CornerCount(),
          "uv: layer zero mirrors corners");
    const int layer = doc.UVAddLayer("Detalhe", true);
    Check(layer == 1 && meshOf().uvLayers.size() == 2, "uv: add copied layer");
    Check(meshOf().activeUVLayer == 1 && meshOf().cornerUV.size() == meshOf().uvLayers[1].uv.size() &&
              Near(meshOf().cornerUV[0].x, meshOf().uvLayers[1].uv[0].x),
          "uv: new layer becomes active");
    Check(doc.UVRenameLayer(1, "Costura"), "uv: rename layer");
    Check(meshOf().uvLayers[1].name == "Costura", "uv: renamed");
    Check(doc.UVSetActiveLayer(0), "uv: set active layer zero");
    Check(meshOf().activeUVLayer == 0, "uv: active layer zero");
    Check(doc.UVRemoveLayer(1), "uv: remove extra layer");
    Check(meshOf().uvLayers.size() == 1, "uv: one layer left");
    Check(!doc.UVRemoveLayer(0), "uv: last layer protected");
    Check(doc.Undo(), "uv: undo remove layer");
    Check(meshOf().uvLayers.size() == 2, "uv: undo restores layer");
    Check(!doc.UVDistribute(0), "uv: distribute needs at least three islands");

    // Whole closed box is one island until seams split it.
    const UVIslandSet closed = ComputeUVIslands(meshOf());
    Check(closed.count == 1, "uv: closed box without seams is one island");
    const int marked = doc.UVMarkSharpSeams(30.0f);
    Check(marked == 12, "uv: sharp seams mark all box edges");
    Check(CountSeamEdges(meshOf()) == 12, "uv: seam count");
    Check(ComputeUVIslands(meshOf()).count == 6, "uv: box with seams has six islands");
    const std::string json = doc.SceneJson();
    Check(json.find("\"uvSeams\":12") != std::string::npos, "uv: scene json exposes seams");
    Check(json.find("\"uvLayers\":[{\"name\":\"UVMap\"},{\"name\":\"Costura\"}]") != std::string::npos,
          "uv: scene json exposes layers");
    Check(doc.UVSetActiveLayer(0), "uv: back to layer zero for unwrap");

    Check(doc.UVUnwrap(0), "uv: angle unwrap");
    Check(meshOf().cornerUV.size() == meshOf().CornerCount(), "uv: unwrap fills corners");
    bool finite = true;
    for (const Vec2& p : meshOf().cornerUV) finite = finite && std::isfinite(p.x) && std::isfinite(p.y);
    Check(finite, "uv: unwrap coordinates finite");
    Check(doc.UVPack(0.02f, true), "uv: pack islands");
    float mnU = 1.0e9f, mxU = -1.0e9f, mnV = 1.0e9f, mxV = -1.0e9f;
    for (const Vec2& p : meshOf().cornerUV) {
      mnU = std::min(mnU, p.x);
      mxU = std::max(mxU, p.x);
      mnV = std::min(mnV, p.y);
      mxV = std::max(mxV, p.y);
    }
    Check(mnU >= -1.0e-4f && mnV >= -1.0e-4f && mxU <= 1.0001f && mxV <= 1.0001f, "uv: packed inside zero to one");
    Check(mxU - mnU > 0.5f || mxV - mnV > 0.5f, "uv: pack uses the texture space");
    for (int mode = 1; mode <= 2; ++mode) {
      Check(doc.UVUnwrap(mode), mode == 1 ? "uv: conformal unwrap" : "uv: minimum stretch unwrap");
      finite = true;
      for (const Vec2& p : meshOf().cornerUV) finite = finite && std::isfinite(p.x) && std::isfinite(p.y);
      Check(finite, "uv: conformal unwrap finite");
      Check(doc.UVPack(0.01f, true), "uv: pack conformal islands");
    }

    // Stretch, overlap and density metrics.
    const UVFaceMetrics metrics = MeasureUV(meshOf(), true);
    bool anyOverlap = false;
    for (uint8_t v : metrics.overlap) anyOverlap = anyOverlap || v != 0;
    Check(!anyOverlap, "uv: packed islands do not overlap");
    Check(doc.UVSetTexelDensity(128.0f, 512.0f), "uv: set texel density");
    const UVFaceMetrics after = MeasureUV(meshOf(), false);
    Check(std::fabs(1.0f / std::max(after.medianDensity, 1.0e-9f) - 512.0f / 128.0f) < 0.05f,
          "uv: texel density matches target");
    Check(CopyUVTexelDensity(meshOf(), true, nullptr), "uv: copy texel density to all islands");

    // Transform, align, distribute and mirror.
    doc.state.mode = SelectionMode::Object;
    const Vec2 beforeTransform = meshOf().cornerUV[0];
    Check(doc.UVTransform(0, 0.05f, 0), "uv: move all uvs");
    Check(Near(meshOf().cornerUV[0].x, beforeTransform.x + 0.05f), "uv: moved as expected");
    Check(doc.UVAlign(0, 0), "uv: align left");
    Check(doc.UVDistribute(0), "uv: distribute islands");
    Check(doc.UVMirror(0), "uv: mirror uvs");
    Check(doc.UVTransform(2, 45.0f, 0), "uv: rotate uvs");
    Check(doc.UVTransform(3, 0.9f, 0), "uv: scale uvs");
    Check(doc.UVPack(0.01f, false), "uv: repack after transforms");

    // Projections.
    Check(doc.UVProject(1, 1.0f, 1), "uv: cylinder projection");
    Check(doc.UVProject(2, 1.0f, 1), "uv: sphere projection");
    Check(doc.UVProject(0, 1.0f, 1), "uv: box projection again");
    doc.camera = Camera{};
    Check(doc.UVProjectFromView(), "uv: project from view");
    finite = true;
    for (const Vec2& p : meshOf().cornerUV) finite = finite && std::isfinite(p.x) && std::isfinite(p.y);
    Check(finite, "uv: camera projection finite");

    // Picking and selection sync with the 3D selection.
    Check(doc.UVProject(0, 2.0f, 1), "uv: reset box projection for picking");
    doc.state.mode = SelectionMode::Object;
    doc.state.sel.Resize(meshOf());
    const Vec2 pickPoint = meshOf().cornerUV[0];
    Check(doc.UVEditorPick(pickPoint.x, pickPoint.y, 2, 0, 0.02f), "uv: pick face in editor");
    int selectedFaces = 0;
    for (uint8_t s : doc.state.sel.faces) selectedFaces += s ? 1 : 0;
    Check(selectedFaces >= 1, "uv: pick selects face for 3D sync");
    Check(doc.state.mode == SelectionMode::Face, "uv: pick switches selection to faces");
    Check(doc.UVEditorBoxSelect(-2.5f, -2.5f, 2.5f, 2.5f, 3, 0), "uv: box select islands");
    selectedFaces = 0;
    for (uint8_t s : doc.state.sel.faces) selectedFaces += s ? 1 : 0;
    Check(selectedFaces == 6, "uv: box select island mode selects all");
    Check(doc.UVEditorBoxSelect(20.0f, 20.0f, 20.1f, 20.1f, 2, 0), "uv: empty box select clears");
    selectedFaces = 0;
    for (uint8_t s : doc.state.sel.faces) selectedFaces += s ? 1 : 0;
    Check(selectedFaces == 0, "uv: empty box clears selection");

    // Stitch and weld selected seams on the unwrapped layer.
    Check(doc.UVSetActiveLayer(0), "uv: layer zero active for stitch");
    Check(doc.UVUnwrap(0), "uv: unwrap before stitch");
    Check(doc.UVPack(0.02f, true), "uv: pack before stitch");
    doc.state.sel.edges.clear();
    const Topology topo = BuildTopology(meshOf());
    uint64_t seamKey = 0;
    for (size_t e = 0; e < topo.edges.size(); ++e) {
      const uint64_t key = EdgeKey(topo.edges[e].a, topo.edges[e].b);
      const EdgeAttribute* attr = FindEdgeAttribute(meshOf(), key);
      if (attr && (attr->flags & kEdgeSeam) && topo.edgeFaces[e].size() == 2) {
        seamKey = key;
        break;
      }
    }
    Check(seamKey != 0, "uv: box has seam edge between two faces");
    doc.state.sel.edges.insert(seamKey);
    const int islandsBeforeStitch = ComputeUVIslands(meshOf()).count;
    Check(doc.UVStitchSelected(), "uv: stitch selected seam");
    Check(ComputeUVIslands(meshOf()).count == islandsBeforeStitch - 1, "uv: stitch merges two islands");
    uint64_t otherSeam = 0;
    for (size_t e = 0; e < topo.edges.size(); ++e) {
      const uint64_t key = EdgeKey(topo.edges[e].a, topo.edges[e].b);
      if (key == seamKey) continue;
      const EdgeAttribute* attr = FindEdgeAttribute(meshOf(), key);
      if (attr && (attr->flags & kEdgeSeam) && topo.edgeFaces[e].size() == 2) {
        otherSeam = key;
        break;
      }
    }
    Check(otherSeam != 0, "uv: second seam edge available");
    doc.state.sel.edges.clear();
    doc.state.sel.edges.insert(otherSeam);
    Check(doc.UVWeldSelected(), "uv: weld selected seam");

    // Editor data buffer.
    const std::vector<uint8_t> data = doc.BuildUVEditorData();
    Check(data.size() >= 32, "uv: editor data header present");
    if (data.size() >= 32) {
      int32_t header[8] = {};
      std::memcpy(header, data.data(), sizeof(header));
      Check(header[0] == 6 && header[1] == 24, "uv: editor data counts");
      Check(header[2] == 2 && header[6] == 1, "uv: editor data layers and hasUV flag");
      Check(header[3] == 0 && header[4] == 10, "uv: editor data active layer and seams");
    }

    // Export layout files.
    const std::string svgPath = "/tmp/caligo_modeler_uv_test.svg";
    const std::string pngPath = "/tmp/caligo_modeler_uv_test.png";
    Check(doc.ExportUVLayoutToFile(svgPath, false, 256, 1.0f, false), "uv: export svg layout");
    Check(doc.ExportUVLayoutToFile(pngPath, true, 256, 1.0f, true), "uv: export png layout");
    std::ifstream svg(svgPath);
    std::string svgText((std::istreambuf_iterator<char>(svg)), std::istreambuf_iterator<char>());
    Check(svgText.find("<svg") != std::string::npos && svgText.find("<polygon") != std::string::npos,
          "uv: svg layout has polygons");
    std::ifstream png(pngPath, std::ios::binary);
    std::vector<char> pngHead(8, 0);
    png.read(pngHead.data(), 8);
    Check(pngHead.size() == 8 && static_cast<unsigned char>(pngHead[0]) == 0x89 && pngHead[1] == 'P' &&
              pngHead[2] == 'N' && pngHead[3] == 'G',
          "uv: png layout signature");
    std::remove(svgPath.c_str());
    std::remove(pngPath.c_str());
  }

  // Project round trip keeps UV layers and the new project version loads.
  {
    const std::string path = "/tmp/caligo_modeler_uv_project.caligo";
    {
      Document doc;
      doc.AddPrimitive(0);
      doc.UVProject(0, 1.0f, 1);
      doc.UVAddLayer("Camada B", false);
      doc.UVRenameLayer(1, "Casco");
      doc.UVMarkSharpSeams(30.0f);
      doc.UVUnwrap(1);
      doc.UVPack(0.02f, true);
      Check(doc.SaveProject(path), "uv: save project v6");
    }
    {
      Document doc;
      Check(doc.LoadProject(path), "uv: load project v6");
      const Object* obj = doc.ActiveObject();
      Check(obj != nullptr && obj->mesh.uvLayers.size() == 2, "uv: layers survive save");
      if (obj && obj->mesh.uvLayers.size() == 2) {
        Check(obj->mesh.uvLayers[1].name == "Casco", "uv: layer name survives save");
        Check(obj->mesh.activeUVLayer == 1, "uv: active layer survives save");
        Check(obj->mesh.cornerUV.size() == obj->mesh.CornerCount(), "uv: corners survive save");
        Check(CountSeamEdges(obj->mesh) == 12, "uv: seams survive save");
      }
    }
    std::remove(path.c_str());
  }

  // Conformal unwrap on an open plane grid produces finite coordinates.
  {
    Mesh grid = MakeGrid(2.0f, 2.0f, 4);
    const bool ok = UnwrapMeshUV(grid, 1);
    Check(ok, "uv: conformal unwrap on open grid");
    bool finite = true;
    for (const Vec2& p : grid.cornerUV) finite = finite && std::isfinite(p.x) && std::isfinite(p.y);
    Check(finite && grid.cornerUV.size() == grid.CornerCount(), "uv: open grid corners valid");
  }
}


void TestPhase6Materials() {
  // Procedural textures: every kind creates a raw RGBA image and undo works.
  {
    Document doc;
    doc.state.objects.clear();
    doc.state.active = -1;
    doc.AddPrimitive(0);
    const size_t baseImages = doc.state.images.size();
    for (int kind = 0; kind <= kMaxProceduralTexture; ++kind) {
      const int index = doc.AddProceduralTexture(kind, 32, 16, 7 + kind, 2.0f, {0.9f, 0.8f, 0.7f},
                                                 {0.1f, 0.2f, 0.3f});
      Check(index >= 0 && index == static_cast<int>(baseImages) + kind, "material: procedural texture added");
    }
    Check(doc.state.images.size() == baseImages + 7, "material: all seven procedural kinds");
    bool valid = true;
    bool different = false;
    for (size_t i = baseImages; i < doc.state.images.size(); ++i) {
      const ImageAsset& img = doc.state.images[i];
      const size_t expected = 8 + 32u * 16u * 4u;
      const bool headerOk = img.bytes.size() == expected && img.bytes[0] == 32 && img.bytes[1] == 0 &&
                            img.bytes[2] == 0 && img.bytes[3] == 0 && img.bytes[4] == 16 && img.bytes[5] == 0 &&
                            img.bytes[6] == 0 && img.bytes[7] == 0;
      valid = valid && img.mime == "image/x-caligo-rgba" && headerOk && img.name.rfind("Procedural ", 0) == 0;
      if (i > baseImages && img.bytes != doc.state.images[i - 1].bytes) different = true;
    }
    Check(valid, "material: procedural images use raw RGBA header");
    Check(different, "material: procedural kinds produce different pixels");
    Vec3 rgb{0.0f, 0.0f, 0.0f};
    float alpha = 0.0f;
    Check(SampleImageAsset(doc.state.images, static_cast<int>(baseImages), 0.3f, 0.6f, &rgb, &alpha),
          "material: sample raw image");
    Check(rgb.x >= 0.0f && rgb.x <= 1.0f && rgb.y >= 0.0f && rgb.y <= 1.0f && rgb.z >= 0.0f && rgb.z <= 1.0f &&
              Near(alpha, 1.0f),
          "material: sampled color in range");
    Check(!SampleImageAsset(doc.state.images, 999, 0.5f, 0.5f, &rgb, &alpha),
          "material: sample out of range fails");
    const int extra = doc.AddProceduralTexture(0, 16, 16, 3, 1.0f, {1.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 0.0f});
    Check(extra == static_cast<int>(baseImages) + 7, "material: extra procedural index");
    Check(doc.Undo(), "material: undo procedural texture");
    Check(doc.state.images.size() == baseImages + 7, "material: undo removes procedural texture");
    Check(doc.Redo(), "material: redo procedural texture");
    Check(doc.state.images.size() == baseImages + 8, "material: redo restores procedural texture");
  }

  // Full basic material fields reach SurfaceGroup and the scene JSON.
  {
    Document doc;
    doc.state.objects.clear();
    doc.state.active = -1;
    doc.AddPrimitive(0);
    const size_t baseImages = doc.state.images.size();
    for (int kind = 0; kind <= 4; ++kind) {
      doc.AddProceduralTexture(kind, 16, 16, 11 + kind, 1.5f, {0.8f, 0.8f, 0.8f}, {0.2f, 0.2f, 0.2f});
    }
    const int base = static_cast<int>(baseImages);
    Material mat = doc.ActiveObject()->material;
    mat.color = {0.2f, 0.4f, 0.6f};
    mat.roughness = 0.4f;
    mat.metalness = 0.25f;
    mat.emissive = {0.1f, 0.2f, 0.3f};
    mat.emissionStrength = 1.5f;
    mat.opacity = 0.75f;
    mat.baseColorImage = base;
    mat.normalImage = base + 1;
    mat.metallicRoughnessImage = base + 2;
    mat.occlusionImage = base + 3;
    mat.normalStrength = 0.6f;
    mat.occlusionStrength = 0.8f;
    mat.mapMode = 1;
    mat.scaleU = 2.0f;
    mat.scaleV = 3.0f;
    mat.offsetU = 0.1f;
    mat.offsetV = -0.2f;
    mat.rotation = 0.3f;
    Check(doc.SetMaterialSlot(0, mat), "material: set full slot");
    doc.BuildSurface();
    Check(doc.surfaceGroups.size() == 1, "material: one surface group");
    if (doc.surfaceGroups.size() == 1) {
      const auto& g = doc.surfaceGroups[0];
      Check(g.baseImage == base && g.normalImage == base + 1 && g.mrImage == base + 2 && g.occlusionImage == base + 3,
            "material: surface group carries four images");
      Check(g.mapMode == 1 && Near(g.scaleU, 2.0f) && Near(g.scaleV, 3.0f) && Near(g.offsetU, 0.1f) &&
                Near(g.offsetV, -0.2f) && Near(g.rotation, 0.3f),
            "material: surface group carries mapping");
      Check(Near(g.normalStrength, 0.6f) && Near(g.occlusionStrength, 0.8f),
            "material: surface group carries strengths");
    }
    const std::string json = doc.SceneJson();
    Check(json.find("\"normalImage\":") != std::string::npos &&
              json.find("\"mrImage\":") != std::string::npos &&
              json.find("\"occlusionImage\":") != std::string::npos,
          "material: scene json exposes maps");
    Check(json.find("\"normalStrength\":") != std::string::npos &&
              json.find("\"occlusionStrength\":") != std::string::npos &&
              json.find("\"mapMode\":1") != std::string::npos,
          "material: scene json exposes strengths and mapping");
    Check(json.find("\"images\":[") != std::string::npos && json.find("Procedural ") != std::string::npos,
          "material: scene json lists images");
    Check(json.find("\"useNodes\":false") != std::string::npos, "material: scene json exposes node flag");

    // Graph compilation: default graph, bump normal map, math driven roughness.
    Check(doc.SetMaterialNodesEnabled(true), "material: enable nodes");
    const Material& afterEnable = doc.ActiveObject()->material;
    Check(afterEnable.useNodes && afterEnable.nodes.size() == 5, "material: default graph has five nodes");
    Check(afterEnable.baseColorImage == base, "material: default graph uses base image");
    Check(afterEnable.mapMode == 1 && Near(afterEnable.scaleU, 2.0f) && Near(afterEnable.scaleV, 3.0f),
          "material: default graph carries mapping");
    int bsdfId = -1;
    int imageId = -1;
    int outputId = -1;
    for (const MaterialNode& node : afterEnable.nodes) {
      if (node.type == MaterialNodeType::Principled) bsdfId = node.id;
      if (node.type == MaterialNodeType::Image) imageId = node.id;
      if (node.type == MaterialNodeType::Output) outputId = node.id;
    }
    Check(bsdfId > 0 && imageId > 0 && outputId > 0, "material: default graph node types found");
    const int bumpId = doc.MaterialAddNode(MaterialNodeType::Bump, 220.0f, 300.0f);
    Check(bumpId > 0, "material: add bump node");
    Check(doc.MaterialAddLink(imageId, mat_socket::kImageColor, bumpId, mat_socket::kBumpHeight),
          "material: link image to bump height");
    Check(doc.MaterialAddLink(bumpId, 0, bsdfId, mat_socket::kPrincipledNormal),
          "material: link bump to principled normal");
    {
      const Material& m = doc.ActiveObject()->material;
      const bool hasBump = m.normalImage >= 0 && m.normalImage < static_cast<int>(doc.state.images.size()) &&
                           doc.state.images[static_cast<size_t>(m.normalImage)].name.find("_bump") != std::string::npos;
      Check(hasBump, "material: bump bakes a normal map");
    }
    const int mathId = doc.MaterialAddNode(MaterialNodeType::Math, 220.0f, 430.0f);
    Check(mathId > 0, "material: add math node");
    MaterialNode mathNode;
    bool mathFound = false;
    for (const MaterialNode& node : doc.ActiveObject()->material.nodes) {
      if (node.id == mathId) {
        mathNode = node;
        mathFound = true;
      }
    }
    mathNode.params[0] = 2.0f;  // multiply
    mathNode.params[1] = 2.0f;
    mathNode.params[2] = 0.5f;
    Check(mathFound && doc.MaterialUpdateNode(mathNode), "material: update math node");
    Check(doc.MaterialAddLink(mathId, 0, bsdfId, mat_socket::kPrincipledRoughness),
          "material: link math to roughness");
    {
      const Material& m = doc.ActiveObject()->material;
      const bool hasMr = m.metallicRoughnessImage >= 0 &&
                         m.metallicRoughnessImage < static_cast<int>(doc.state.images.size()) &&
                         doc.state.images[static_cast<size_t>(m.metallicRoughnessImage)].name.find("_mr") !=
                             std::string::npos;
      Check(hasMr && Near(m.roughness, 1.0f) && Near(m.metalness, 1.0f), "material: graph bakes MR map");
    }
    Check(!doc.MaterialAddLink(mathId, 0, mathId, mat_socket::kMathA), "material: self link rejected");
    Check(!doc.MaterialAddLink(bsdfId, 0, mathId, mat_socket::kMathA), "material: cycle link rejected");
    Check(!doc.MaterialRemoveNode(bsdfId), "material: principled node protected");
    Check(!doc.MaterialRemoveNode(outputId), "material: output node protected");
    Check(doc.MaterialRemoveNode(bumpId), "material: remove bump node");
    {
      const Material& m = doc.ActiveObject()->material;
      Check(m.normalImage == -1, "material: removing bump clears compiled normal map");
    }
    doc.BuildSurface();
    Check(!doc.surfaceGroups.empty() && doc.surfaceGroups[0].mrImage >= 0,
          "material: compiled MR map reaches surface group");
    Check(doc.MaterialResetGraph(), "material: reset graph");
    Check(IsMaterialGraphValid(doc.ActiveObject()->material) && doc.ActiveObject()->material.nodes.size() == 5,
          "material: reset graph restores default nodes");
    Check(doc.SetMaterialNodesEnabled(false), "material: disable nodes");
    Check(!doc.ActiveObject()->material.useNodes, "material: nodes disabled");
  }

  // Project version 7 round trip for full slot zero material fields.
  {
    const std::string path = "/tmp/caligo_modeler_material_v7.caligo";
    ImageAsset firstImage;
    {
      Document doc;
      doc.state.objects.clear();
      doc.state.active = -1;
      doc.AddPrimitive(0);
      for (int kind = 0; kind <= 3; ++kind) {
        doc.AddProceduralTexture(kind, 16, 16, 5 + kind, 1.2f, {0.7f, 0.7f, 0.7f}, {0.25f, 0.25f, 0.25f});
      }
      Material mat = doc.ActiveObject()->material;
      mat.color = {0.3f, 0.5f, 0.7f};
      mat.roughness = 0.35f;
      mat.metalness = 0.45f;
      mat.emissive = {0.1f, 0.2f, 0.3f};
      mat.emissionStrength = 1.25f;
      mat.opacity = 0.6f;
      mat.baseColorImage = 0;
      mat.normalImage = 1;
      mat.metallicRoughnessImage = 2;
      mat.occlusionImage = 3;
      mat.normalStrength = 0.5f;
      mat.occlusionStrength = 0.7f;
      mat.mapMode = 3;
      mat.scaleU = 2.5f;
      mat.scaleV = -1.0f;
      mat.offsetU = 0.3f;
      mat.offsetV = -0.4f;
      mat.rotation = 0.2f;
      Check(doc.SetMaterialSlot(0, mat), "material: configure slot zero for save");
      firstImage = doc.state.images[0];
      Check(doc.SaveProject(path), "material: save project v7");
    }
    {
      Document doc;
      Check(doc.LoadProject(path), "material: load project v7");
      const Object* obj = doc.ActiveObject();
      Check(obj != nullptr, "material: loaded object exists");
      if (obj) {
        const Material& m = obj->material;
        Check(m.baseColorImage == 0 && m.normalImage == 1 && m.metallicRoughnessImage == 2 && m.occlusionImage == 3,
              "material: v7 keeps slot zero images");
        Check(Near(m.emissive.x, 0.1f) && Near(m.emissive.y, 0.2f) && Near(m.emissive.z, 0.3f) &&
                  Near(m.emissionStrength, 1.25f) && Near(m.opacity, 0.6f),
              "material: v7 keeps slot zero emission and opacity");
        Check(Near(m.normalStrength, 0.5f) && Near(m.occlusionStrength, 0.7f) && m.mapMode == 3 &&
                  Near(m.scaleU, 2.5f) && Near(m.scaleV, -1.0f) && Near(m.offsetU, 0.3f) &&
                  Near(m.offsetV, -0.4f) && Near(m.rotation, 0.2f),
              "material: v7 keeps strengths and mapping");
        Check(!m.useNodes, "material: v7 keeps node flag off");
      }
      Check(doc.state.images.size() == 4 && doc.state.images[0].bytes == firstImage.bytes &&
                doc.state.images[0].mime == "image/x-caligo-rgba",
            "material: v7 keeps raw images");
    }
    std::remove(path.c_str());
  }

  // Project version 7 round trip for a node graph.
  {
    const std::string path = "/tmp/caligo_modeler_material_graph_v7.caligo";
    {
      Document doc;
      doc.state.objects.clear();
      doc.state.active = -1;
      doc.AddPrimitive(0);
      doc.AddProceduralTexture(0, 16, 16, 9, 1.0f, {0.8f, 0.8f, 0.8f}, {0.2f, 0.2f, 0.2f});
      Material mat = doc.ActiveObject()->material;
      mat.baseColorImage = 0;
      Check(doc.SetMaterialSlot(0, mat), "material: base image for graph save");
      Check(doc.SetMaterialNodesEnabled(true), "material: enable graph for save");
      int bsdfId = -1;
      for (const MaterialNode& node : doc.ActiveObject()->material.nodes) {
        if (node.type == MaterialNodeType::Principled) bsdfId = node.id;
      }
      const int mathId = doc.MaterialAddNode(MaterialNodeType::Math, 180.0f, 360.0f);
      Check(mathId > 0 && bsdfId > 0, "material: graph save nodes");
      Check(doc.MaterialAddLink(mathId, 0, bsdfId, mat_socket::kPrincipledRoughness),
            "material: graph save link");
      Check(doc.SaveProject(path), "material: save project graph v7");
    }
    {
      Document doc;
      Check(doc.LoadProject(path), "material: load project graph v7");
      const Object* obj = doc.ActiveObject();
      Check(obj != nullptr, "material: graph loaded object exists");
      if (obj) {
        const Material& m = obj->material;
        Check(m.useNodes && m.nodes.size() == 6 && m.links.size() == 5, "material: v7 keeps nodes and links");
        Check(IsMaterialGraphValid(m), "material: v7 graph remains valid");
        const bool hasMr = m.metallicRoughnessImage >= 0 &&
                           m.metallicRoughnessImage < static_cast<int>(doc.state.images.size()) &&
                           doc.state.images[static_cast<size_t>(m.metallicRoughnessImage)].name.find("_mr") !=
                               std::string::npos;
        Check(hasMr && Near(m.roughness, 1.0f) && Near(m.metalness, 1.0f),
              "material: v7 recompiles graph on load");
      }
    }
    std::remove(path.c_str());
  }
}

void TestPhase6PaintAndBake() {
  auto rawHeader = [](const ImageAsset& img, int* w, int* h, const uint8_t** px) -> bool {
    if (img.mime != "image/x-caligo-rgba" || img.bytes.size() < 8) return false;
    const uint8_t* b = img.bytes.data();
    *w = static_cast<int>(b[0] | (b[1] << 8) | (b[2] << 16) | (b[3] << 24));
    *h = static_cast<int>(b[4] | (b[5] << 8) | (b[6] << 16) | (b[7] << 24));
    if (*w <= 0 || *h <= 0) return false;
    if (img.bytes.size() != 8u + static_cast<size_t>(*w) * static_cast<size_t>(*h) * 4u) return false;
    *px = b + 8;
    return true;
  };
  auto findVisibleFace = [](Document& doc, float* sx, float* sy) -> bool {
    if (doc.state.objects.empty()) return false;
    const Object& obj = doc.state.objects[0];
    const Mesh& mesh = obj.mesh;
    const Mat4 world = ObjectWorldMatrix(obj, doc.state.objects);
    for (int f = 0; f < mesh.FaceCount(); ++f) {
      const Vec3 c = FaceCentroid(mesh, f);
      const Vec4 wp = Mat4MulVec4(world, {c.x, c.y, c.z, 1.0f});
      const Vec3 n = Normalize(QuatRotate(obj.rotation, FaceNormal(mesh, f)));
      const Vec3 toEye = Normalize(doc.camera.Eye() - Vec3{wp.x, wp.y, wp.z});
      if (Dot(n, toEye) > 0.25f) {
        Project(doc, {wp.x, wp.y, wp.z}, sx, sy);
        return true;
      }
    }
    return false;
  };
  auto setupBox = [](Document& doc, bool withUV) {
    doc.state.objects.clear();
    doc.state.active = -1;
    doc.AddPrimitive(0);
    doc.state.objects[0].material.color = {0.8f, 0.2f, 0.1f};
    doc.viewportWidth = 800.0f;
    doc.viewportHeight = 600.0f;
    doc.FrameAll();
    if (withUV) doc.UVProject(0, 1.0f, 1);
  };
  // Texture layers: add, paint, eraser, fill, filter, mask, projection, pick, update, move, remove.
  {
    Document doc;
    setupBox(doc, true);
    doc.SetPaintMode(true);
    Check(doc.paintMode, "paint: mode enabled");
    const int layer = doc.PaintAddLayer("Base", 64);
    Check(layer == 0, "paint: first layer added");
    Object* obj = doc.ActiveObject();
    Check(obj != nullptr && obj->material.paintLayers.size() == 1, "paint: layer stored on material");
    Check(Near(obj->material.paintBaseColor.x, 0.8f) && Near(obj->material.paintBaseColor.y, 0.2f),
          "paint: base color captured");
    Check(obj->material.baseColorImage >= 0 && obj->material.baseColorImage < static_cast<int>(doc.state.images.size()),
          "paint: simple material gets composed base image");
    Check(doc.state.images[static_cast<size_t>(obj->material.baseColorImage)].name.find("_paint") != std::string::npos,
          "paint: composed image uses paint suffix");
    const int layerImage = obj->material.paintLayers[0].image;
    int lw = 0, lh = 0;
    const uint8_t* lpx = nullptr;
    Check(rawHeader(doc.state.images[static_cast<size_t>(layerImage)], &lw, &lh, &lpx) && lw == 64 && lh == 64,
          "paint: layer image is raw RGBA");

    float sx = 0.0f, sy = 0.0f;
    Check(findVisibleFace(doc, &sx, &sy), "paint: visible face found");
    Check(doc.PaintBeginStroke(sx, sy, {1.0f, 0.0f, 0.0f, 1.0f}, 18.0f, 1.0f, 0.9f, 0, false),
          "paint: brush stroke starts");
    Check(doc.PaintEndStroke(true), "paint: brush stroke commits");
    obj = doc.ActiveObject();
    int alphaMax = 0;
    int redCount = 0;
    for (int i = 0; i < lw * lh; ++i) {
      const uint8_t* p = lpx + i * 4;
      alphaMax = std::max(alphaMax, static_cast<int>(p[3]));
      if (p[3] > 200 && p[0] > 200 && p[1] < 40 && p[2] < 40) redCount++;
    }
    Check(alphaMax > 200 && redCount > 0, "paint: brush writes red pixels to layer");
    Check(doc.PaintPickColor(sx, sy, nullptr), "paint: color pick hits surface");
    Vec4 picked{0, 0, 0, 0};
    Check(doc.PaintPickColor(sx, sy, &picked) && picked.x > 0.85f && picked.y < 0.2f, "paint: picked painted red");

    // Eraser reduces alpha at the painted spot.
    Check(doc.PaintBeginStroke(sx, sy, {1.0f, 1.0f, 1.0f, 1.0f}, 26.0f, 1.0f, 0.95f, 1, false),
          "paint: eraser stroke starts");
    Check(doc.PaintEndStroke(true), "paint: eraser commits");
    obj = doc.ActiveObject();
    lpx = doc.state.images[static_cast<size_t>(layerImage)].bytes.data() + 8;
    int alphaAfterErase = 0;
    for (int i = 0; i < lw * lh; ++i) alphaAfterErase = std::max(alphaAfterErase, static_cast<int>(lpx[i * 4 + 3]));
    Check(alphaAfterErase < alphaMax, "paint: eraser lowers layer alpha");
    Check(doc.Undo(), "paint: undo eraser");
    obj = doc.ActiveObject();
    lpx = doc.state.images[static_cast<size_t>(layerImage)].bytes.data() + 8;
    int alphaRestored = 0;
    for (int i = 0; i < lw * lh; ++i) alphaRestored = std::max(alphaRestored, static_cast<int>(lpx[i * 4 + 3]));
    Check(alphaRestored == alphaMax, "paint: undo restores erased pixels");

    // Flood fill layer.
    const int fillLayer = doc.PaintAddLayer("Preenchimento", 64);
    Check(fillLayer == 1, "paint: second layer added");
    obj = doc.ActiveObject();
    const int fillImage = obj->material.paintLayers[1].image;
    Check(doc.PaintBeginStroke(sx, sy, {1.0f, 1.0f, 0.0f, 1.0f}, 10.0f, 1.0f, 0.5f, 3, false),
          "paint: fill tool starts");
    Check(doc.PaintEndStroke(true), "paint: fill tool commits");
    obj = doc.ActiveObject();
    const uint8_t* fpx = nullptr;
    Check(rawHeader(doc.state.images[static_cast<size_t>(fillImage)], &lw, &lh, &fpx), "paint: fill image raw");
    bool allYellow = true;
    for (int i = 0; i < lw * lh; ++i) {
      const uint8_t* p = fpx + i * 4;
      if (p[0] < 250 || p[1] < 250 || p[2] > 5 || p[3] != 255) allYellow = false;
    }
    Check(allYellow, "paint: flood fill covers the layer");
    Vec4 pickedYellow{0, 0, 0, 0};
    Check(doc.PaintPickColor(sx, sy, &pickedYellow) && pickedYellow.x > 0.9f && pickedYellow.y > 0.9f &&
              pickedYellow.z < 0.1f,
          "paint: pick sees filled yellow layer");

    // Color filter changes painted pixels.
    Check(doc.PaintFilter({0.0f, 0.0f, 1.0f, 1.0f}, 1.0f, false), "paint: color filter applies");
    obj = doc.ActiveObject();
    fpx = doc.state.images[static_cast<size_t>(fillImage)].bytes.data() + 8;
    bool allBlue = true;
    for (int i = 0; i < lw * lh; ++i) {
      const uint8_t* p = fpx + i * 4;
      if (p[0] > 5 || p[1] > 5 || p[2] < 250 || p[3] != 255) allBlue = false;
    }
    Check(allBlue, "paint: filter recolors layer");

    // Layer mask hides and inverted mask reveals.
    Check(doc.PaintSetLayerMask(1, true), "paint: layer mask enabled");
    obj = doc.ActiveObject();
    Check(obj->material.paintLayers[1].maskImage >= 0, "paint: mask image created");
    Check(doc.PaintFilter({0.0f, 0.0f, 0.0f, 1.0f}, 1.0f, true), "paint: mask filter paints black");
    obj = doc.ActiveObject();
    const int composed = obj->material.baseColorImage;
    const int cw = 64;
    const int ch = 64;
    int compW = 0, compH = 0;
    const uint8_t* compPx = nullptr;
    Check(composed >= 0 && rawHeader(doc.state.images[static_cast<size_t>(composed)], &compW, &compH, &compPx) &&
              compW == cw && compH == ch,
          "paint: composed image readable");
    bool baseVisible = false;
    for (int i = 0; i < cw * ch; ++i) {
      const uint8_t* p = compPx + i * 4;
      if (p[0] > 190 && p[0] < 220 && p[1] > 35 && p[1] < 70 && p[2] < 50) baseVisible = true;
    }
    Check(baseVisible, "paint: black mask hides layer and reveals base color");
    Check(doc.PaintUpdateLayer(1, 1.0f, 0, true, true, 1.0f), "paint: invert mask");
    obj = doc.ActiveObject();
    compPx = doc.state.images[static_cast<size_t>(obj->material.baseColorImage)].bytes.data() + 8;
    bool blueVisible = false;
    for (int i = 0; i < cw * ch; ++i) {
      const uint8_t* p = compPx + i * 4;
      if (p[2] > 240 && p[0] < 20) blueVisible = true;
    }
    Check(blueVisible, "paint: inverted mask reveals layer again");
    Check(doc.PaintUpdateLayer(1, 0.5f, 1, true, false, 0.5f), "paint: layer opacity blend mask props update");
    obj = doc.ActiveObject();
    Check(Near(obj->material.paintLayers[1].opacity, 0.5f) && obj->material.paintLayers[1].blend == 1 &&
              !obj->material.paintLayers[1].maskInvert && Near(obj->material.paintLayers[1].maskStrength, 0.5f),
          "paint: layer properties stored");
    Check(doc.PaintRenameLayer(1, "Azul"), "paint: rename layer");
    Check(doc.PaintMoveLayer(1, -1), "paint: move layer down");
    obj = doc.ActiveObject();
    Check(obj->material.paintLayers[0].name == "Azul" && obj->material.activePaintLayer == 0,
          "paint: move reorders layers");
    Check(doc.PaintRemoveLayer(0), "paint: remove layer");
    obj = doc.ActiveObject();
    Check(obj->material.paintLayers.size() == 1, "paint: layer removed");
    Check(doc.PaintRemoveLayer(0), "paint: remove last layer");
    obj = doc.ActiveObject();
    Check(obj->material.paintLayers.empty() && Near(obj->material.color.x, 0.8f) && Near(obj->material.color.y, 0.2f) &&
              obj->material.baseColorImage == -1,
          "paint: removing all layers restores base material");
    Check(doc.Undo(), "paint: undo remove last layer");
    obj = doc.ActiveObject();
    Check(obj->material.paintLayers.size() == 1, "paint: undo restores layer");

    // Projection paint samples a source image.
    const int source = doc.AddProceduralTexture(0, 32, 32, 5, 4.0f, {1.0f, 0.5f, 0.2f}, {0.1f, 0.2f, 0.8f});
    const int projLayer = doc.PaintAddLayer("Projecao", 64);
    obj = doc.ActiveObject();
    const int projImage = obj->material.paintLayers[static_cast<size_t>(projLayer)].image;
    Check(source >= 0 && doc.PaintBeginProjectStroke(sx, sy, source, 20.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, false),
          "paint: projection stroke starts");
    Check(doc.PaintEndStroke(true), "paint: projection stroke commits");
    obj = doc.ActiveObject();
    const uint8_t* ppx = nullptr;
    Check(rawHeader(doc.state.images[static_cast<size_t>(projImage)], &lw, &lh, &ppx), "paint: projection layer raw");
    bool projected = false;
    for (int i = 0; i < lw * lh; ++i) {
      if (ppx[i * 4 + 3] > 100) projected = true;
    }
    Check(projected, "paint: projection writes sampled pixels");
  }
  // Vertex paint domains, fill and selection.
  {
    Document doc;
    setupBox(doc, false);
doc.SetPaintMode(true);
    doc.SetPaintDomain(1);
    float sx = 0.0f, sy = 0.0f;
Check(findVisibleFace(doc, &sx, &sy), "paint: vertex paint visible face");
Check(doc.PaintBeginStroke(sx, sy, {0.0f, 1.0f, 0.0f, 1.0f}, 320.0f, 1.0f, 0.5f, 0, false),
          "paint: corner vertex stroke starts");
Check(doc.PaintEndStroke(true), "paint: corner vertex stroke commits");
    Object* obj = doc.ActiveObject();
    Check(obj->mesh.cornerColor.size() == obj->mesh.CornerCount(), "paint: corner colors allocated");
    bool hasGreen = false;
    for (const Vec4& c : obj->mesh.cornerColor) {
      if (c.y > c.x + 0.1f) hasGreen = true;
    }
    Check(hasGreen, "paint: vertex stroke writes green corners");
Check(doc.PaintVertexFill({0.0f, 0.0f, 1.0f, 1.0f}, false), "paint: vertex fill all");
    obj = doc.ActiveObject();
    bool allBlue = true;
    for (const Vec4& c : obj->mesh.cornerColor) {
      if (!Near(c.x, 0.0f) || !Near(c.y, 0.0f) || !Near(c.z, 1.0f)) allBlue = false;
    }
    Check(allBlue, "paint: vertex fill colors all corners");
    doc.state.mode = SelectionMode::Face;
    doc.state.sel.Resize(obj->mesh);
    doc.state.sel.faces[0] = 1;
Check(doc.PaintVertexFill({1.0f, 0.0f, 0.0f, 1.0f}, true), "paint: vertex fill selected faces");
    obj = doc.ActiveObject();
    const size_t base0 = CornerOffset(obj->mesh, 0);
    bool selectedRed = true;
    for (size_t i = 0; i < obj->mesh.faces[0].v.size(); ++i) {
      const Vec4& c = obj->mesh.cornerColor[base0 + i];
      if (!Near(c.x, 1.0f) || !Near(c.z, 0.0f)) selectedRed = false;
    }
    bool othersBlue = true;
    for (int f = 1; f < obj->mesh.FaceCount(); ++f) {
      const size_t base = CornerOffset(obj->mesh, f);
      for (size_t i = 0; i < obj->mesh.faces[static_cast<size_t>(f)].v.size(); ++i) {
        const Vec4& c = obj->mesh.cornerColor[base + i];
        if (!Near(c.z, 1.0f)) othersBlue = false;
      }
    }
    Check(selectedRed && othersBlue, "paint: selected fill keeps other faces");

    // Shared vertex domain keeps all corners of a vertex equal.
Document shared;
    setupBox(shared, false);
    shared.SetPaintMode(true);
    shared.SetPaintDomain(2);
    float sx2 = 0.0f, sy2 = 0.0f;
    Check(findVisibleFace(shared, &sx2, &sy2), "paint: shared domain visible face");
Check(shared.PaintBeginStroke(sx2, sy2, {1.0f, 0.0f, 0.0f, 1.0f}, 320.0f, 1.0f, 0.5f, 0, false),
          "paint: shared vertex stroke starts");
Check(shared.PaintEndStroke(true), "paint: shared vertex stroke commits");
    Object* sobj = shared.ActiveObject();
    std::vector<std::vector<Vec4>> byVertex(sobj->mesh.positions.size());
    for (int f = 0; f < sobj->mesh.FaceCount(); ++f) {
      const size_t base = CornerOffset(sobj->mesh, f);
      const Face& face = sobj->mesh.faces[static_cast<size_t>(f)];
      for (size_t i = 0; i < face.v.size(); ++i) {
        byVertex[static_cast<size_t>(face.v[i])].push_back(sobj->mesh.cornerColor[base + i]);
      }
    }
    bool synced = true;
    bool anyRed = false;
    for (const auto& list : byVertex) {
      if (list.size() < 2) continue;
      for (size_t i = 1; i < list.size(); ++i) {
        if (!Near(list[0].x, list[i].x) || !Near(list[0].y, list[i].y) || !Near(list[0].z, list[i].z)) {
          synced = false;
        }
      }
      if (list[0].x > 0.5f) anyRed = true;
    }
    Check(synced && anyRed, "paint: shared vertex domain syncs corners");
  }
  // Mode exclusivity and scene JSON.
  {
    Document doc;
    setupBox(doc, true);
    doc.SetPaintMode(true);
    Check(doc.SceneJson().find("\"paintMode\":true") != std::string::npos, "paint: scene json paint mode");
    doc.SetSculptMode(true);
    Check(!doc.paintMode && doc.sculptMode, "paint: sculpt mode turns paint off");
    doc.SetPaintMode(true);
    Check(doc.paintMode && !doc.sculptMode, "paint: paint mode turns sculpt off");
    doc.PaintAddLayer("Camada", 32);
    const std::string json = doc.SceneJson();
    Check(json.find("\"activePaintLayer\":0") != std::string::npos && json.find("\"paintLayers\":[") != std::string::npos,
          "paint: scene json exposes layers");
  }
  // Bake color, normal, occlusion and light; requires UVs.
  {
    Document doc;
    setupBox(doc, true);
    Check(doc.ActiveObject() != nullptr, "bake: object exists");
    for (int kind = 0; kind <= 3; ++kind) {
      const size_t before = doc.state.images.size();
      const int image = doc.BakeTexture(kind, 32, std::string(), 8);
      Check(image >= 0 && image == static_cast<int>(before), kind == 0 ? "bake: color image created" :
                                                                          "bake: map image created");
      if (image >= 0) {
        int w = 0, h = 0;
        const uint8_t* px = nullptr;
        Check(rawHeader(doc.state.images[static_cast<size_t>(image)], &w, &h, &px) && w == 32 && h == 32,
              "bake: raw image dimensions");
        bool alphaOk = true;
        int minV = 255, maxV = 0, colored = 0;
        for (int i = 0; i < 32 * 32; ++i) {
          const uint8_t* p = px + i * 4;
          if (p[3] != 255) alphaOk = false;
          const int v = (p[0] + p[1] + p[2]) / 3;
          minV = std::min(minV, v);
          maxV = std::max(maxV, v);
          if (kind == 0 && p[0] > 180 && p[1] < 100) colored++;
          if (kind == 1 && p[2] > p[0] && p[2] > p[1]) colored++;
          if (kind == 2 && v >= 200) colored++;
          if (kind == 3 && v > 15) colored++;
        }
        Check(alphaOk, "bake: opaque alpha");
        if (kind == 0) Check(colored > 0, "bake: color matches base albedo");
        if (kind == 1) Check(colored > 0, "bake: normal map is tangent space blue");
        if (kind == 2) Check(colored > 0 && minV >= 0 && maxV <= 255, "bake: occlusion within range");
        if (kind == 3) Check(colored > 0, "bake: light bake receives scene lights");
      }
      Check(doc.Undo(), "bake: undo baked image");
      Check(doc.state.images.size() == before, "bake: undo removes baked image");
    }
    Object* obj = doc.ActiveObject();
    obj->mesh.cornerUV.clear();
    obj->mesh.uvLayers.clear();
    const int failed = doc.BakeTexture(0, 32, "SemUV", 8);
    Check(failed < 0 && doc.LastError().find("UV") != std::string::npos, "bake: requires UV coordinates");
  }
  // GLB export with UVs, vertex colors, multiple materials and embedded PNG textures.
  {
    Document doc;
    setupBox(doc, true);
    Object& obj = doc.state.objects[0];
    const int imgBase = doc.AddProceduralTexture(0, 16, 16, 9, 3.0f, {0.9f, 0.8f, 0.7f}, {0.2f, 0.1f, 0.4f});
    const int imgNormal = doc.AddProceduralTexture(1, 16, 16, 4, 2.0f, {0.5f, 0.5f, 1.0f}, {0.1f, 0.1f, 0.1f});
    const int imgMr = doc.AddProceduralTexture(2, 16, 16, 2, 1.0f, {1.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 0.0f});
    const int imgOcc = doc.AddProceduralTexture(3, 16, 16, 6, 2.0f, {1.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 0.0f});
    obj.material.color = {0.2f, 0.4f, 0.6f};
    obj.material.baseColorImage = imgBase;
    obj.material.normalImage = imgNormal;
    obj.material.metallicRoughnessImage = imgMr;
    obj.material.occlusionImage = imgOcc;
    obj.material.normalStrength = 0.8f;
    obj.material.occlusionStrength = 0.6f;
    obj.material.emissive = {1.0f, 0.5f, 0.0f};
    obj.material.emissionStrength = 2.0f;
    obj.material.opacity = 0.5f;
    Material second;
    second.color = {0.9f, 0.1f, 0.1f};
    second.roughness = 0.2f;
    second.metalness = 0.7f;
    obj.extraMaterials.push_back(second);
    obj.mesh.faceMaterial.assign(static_cast<size_t>(obj.mesh.FaceCount()), 0);
    for (int f = 0; f < 3 && f < obj.mesh.FaceCount(); ++f) obj.mesh.faceMaterial[static_cast<size_t>(f)] = 1;
    obj.mesh.cornerColor.assign(static_cast<size_t>(obj.mesh.CornerCount()), Vec4{1.0f, 0.5f, 0.25f, 1.0f});
    SyncMeshAttributes(obj.mesh);
    const std::string path = "/tmp/caligo_modeler_phase6_paint.glb";
    Check(doc.ExportModel(path, 2), "glb: export painted multi material");
    std::ifstream in(path, std::ios::binary);
    std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    Check(bytes.rfind("glTF", 0) == 0, "glb: header magic");
    Check(bytes.find("TEXCOORD_0") != std::string::npos, "glb: exports UV attribute");
    Check(bytes.find("COLOR_0") != std::string::npos, "glb: exports vertex color attribute");
    Check(bytes.find("\"images\":[") != std::string::npos && bytes.find("\"mimeType\":\"image/png\"") != std::string::npos,
          "glb: embeds PNG textures");
    Check(bytes.find("\"baseColorTexture\"") != std::string::npos && bytes.find("\"metallicRoughnessTexture\"") != std::string::npos &&
              bytes.find("\"normalTexture\"") != std::string::npos && bytes.find("\"occlusionTexture\"") != std::string::npos,
          "glb: exports material texture slots");
    Check(bytes.find("\"emissiveFactor\"") != std::string::npos &&
              bytes.find("KHR_materials_emissive_strength") != std::string::npos &&
              bytes.find("\"alphaMode\":\"BLEND\"") != std::string::npos,
          "glb: exports emission extension and alpha blend");
    Check(bytes.find("\"material\":0") != std::string::npos && bytes.find("\"material\":1") != std::string::npos,
          "glb: exports primitives for both material slots");
    bool pngMagic = false;
    for (size_t i = 0; i + 8 <= bytes.size(); ++i) {
      const unsigned char* p = reinterpret_cast<const unsigned char*>(bytes.data() + i);
      if (p[0] == 0x89 && p[1] == 'P' && p[2] == 'N' && p[3] == 'G') {
        pngMagic = true;
        break;
      }
    }
    Check(pngMagic, "glb: buffer contains PNG image bytes");
    Document imported;
    imported.viewportWidth = 800.0f;
    imported.viewportHeight = 600.0f;
    const size_t importedBase = imported.state.objects.size();
    Check(imported.ImportModel(path, 2), "glb: import painted multi material");
    const Object* found = nullptr;
    for (size_t i = importedBase; i < imported.state.objects.size(); ++i) {
      if (!imported.state.objects[i].mesh.faces.empty()) {
        found = &imported.state.objects[i];
        break;
      }
    }
    Check(found != nullptr, "glb: imported mesh exists");
    if (found) {
      Check(found->MaterialCount() == 2, "glb: import keeps two material slots");
      Check(found->mesh.cornerUV.size() == found->mesh.CornerCount(), "glb: import keeps UVs");
      Check(found->mesh.cornerColor.size() == found->mesh.CornerCount(), "glb: import keeps vertex colors");
      bool texOk = false;
      bool emissiveOk = false;
      bool blendOk = false;
      for (int slot = 0; slot < found->MaterialCount(); ++slot) {
        const Material& m = found->MaterialSlot(slot);
        if (m.baseColorImage >= 0 && m.baseColorImage < static_cast<int>(imported.state.images.size())) {
          const ImageAsset& img = imported.state.images[static_cast<size_t>(m.baseColorImage)];
          if (img.mime == "image/png" && img.bytes.size() > 8 && img.bytes[0] == 0x89 && img.bytes[1] == 'P') texOk = true;
        }
        if (m.emissionStrength > 1.9f && m.emissive.x > 0.9f) emissiveOk = true;
        if (Near(m.opacity, 0.5f)) blendOk = true;
      }
      Check(texOk, "glb: import reads embedded PNG base color");
      Check(emissiveOk, "glb: import reads emission strength extension");
      Check(blendOk, "glb: import reads alpha blend opacity");
    }
    std::remove(path.c_str());
  }
  // Project version 8 roundtrip keeps paint layers, masks and base capture.
  {
    Document doc;
    setupBox(doc, true);
    doc.name = "Pintura";
    doc.SetPaintMode(true);
    doc.PaintAddLayer("Camada A", 32);
    float sx = 0.0f, sy = 0.0f;
    Check(findVisibleFace(doc, &sx, &sy), "paint: roundtrip visible face");
    Check(doc.PaintBeginStroke(sx, sy, {0.3f, 0.6f, 0.9f, 1.0f}, 18.0f, 1.0f, 0.8f, 0, false),
          "paint: roundtrip stroke starts");
    Check(doc.PaintEndStroke(true), "paint: roundtrip stroke commits");
    Check(doc.PaintSetLayerMask(0, true), "paint: roundtrip mask enabled");
    Check(doc.PaintUpdateLayer(0, 0.75f, 3, true, true, 0.4f), "paint: roundtrip layer update");
    Check(doc.PaintRenameLayer(0, "Tinta"), "paint: roundtrip rename");
    const std::string path = "/tmp/caligo_modeler_phase6_paint_v8.caligo";
    Check(doc.SaveProject(path), "paint: save project v8");
    Document loaded;
    Check(loaded.LoadProject(path), "paint: load project v8");
    const Object* obj = loaded.ActiveObject();
    Check(obj != nullptr, "paint: loaded active object");
    if (obj) {
      const Material& m = obj->material;
      Check(m.paintLayers.size() == 1 && m.paintLayers[0].name == "Tinta", "paint: v8 layer name roundtrip");
      Check(m.paintLayers[0].maskImage >= 0 && m.activePaintLayer == 0, "paint: v8 mask and active layer roundtrip");
      Check(Near(m.paintLayers[0].opacity, 0.75f) && m.paintLayers[0].blend == 3 && m.paintLayers[0].maskInvert &&
                Near(m.paintLayers[0].maskStrength, 0.4f),
            "paint: v8 layer properties roundtrip");
      Check(Near(m.paintBaseColor.x, 0.8f) && Near(m.paintBaseColor.y, 0.2f) && m.paintBaseImage == -1,
            "paint: v8 base capture roundtrip");
      Check(m.baseColorImage >= 0 && m.baseColorImage < static_cast<int>(loaded.state.images.size()),
            "paint: v8 recomposes base image on load");
    }
    std::remove(path.c_str());
  }
}

void TestGlbRiggedAnimationExport() {
  Document doc;
  Object meshObject;
  meshObject.name = "SkinMesh";
  meshObject.mesh.positions = {{-1.0f, 0.0f, -1.0f}, {0.0f, 0.0f, 0.0f}, {1.0f, 0.0f, -1.0f}};
  meshObject.mesh.faces = {Face{{0, 1, 2}}};
  MorphTarget morph;
  morph.name = "Lift";
  morph.positionDeltas = {{0.0f, 0.0f, 0.0f}, {0.0f, 2.0f, 0.0f}, {0.0f, 0.0f, 0.0f}};
  morph.normalDeltas = {{0.0f, 0.0f, 0.0f}, {0.0f, 0.25f, 0.0f}, {0.0f, 0.0f, 0.0f}};
  meshObject.mesh.morphTargets.push_back(morph);
  meshObject.mesh.morphWeights = {0.0f};
  meshObject.mesh.vertexGroups = {VertexGroup{"Root", {1.0f, 0.0f, 1.0f}}, VertexGroup{"Tip", {0.0f, 1.0f, 0.0f}}};
  SyncMeshAttributes(meshObject.mesh);
  doc.state.objects.clear();
  doc.state.objects.push_back(std::move(meshObject));

  Object armatureObject;
  armatureObject.name = "Rig";
  armatureObject.isArmature = true;
  armatureObject.armature.bones = {Bone{}, Bone{}};
  armatureObject.armature.bones[0].name = "Root";
  armatureObject.armature.bones[0].nodeIndex = 0;
  armatureObject.armature.bones[0].parent = -1;
  armatureObject.armature.bones[0].tail = {0.0f, 1.0f, 0.0f};
  armatureObject.armature.bones[1].name = "Tip";
  armatureObject.armature.bones[1].nodeIndex = 1;
  armatureObject.armature.bones[1].parent = -1;
  armatureObject.armature.bones[1].head = {0.0f, 1.0f, 0.0f};
  armatureObject.armature.bones[1].tail = {0.0f, 2.0f, 0.0f};
  armatureObject.armature.nodes = {
      RigNode{"Root", -1, {}, QuatIdentity(), {1.0f, 1.0f, 1.0f}, 0, -1},
      RigNode{"Tip", -1, {}, QuatIdentity(), {1.0f, 1.0f, 1.0f}, 1, -1},
      RigNode{"MorphMesh", -1, {}, QuatIdentity(), {1.0f, 1.0f, 1.0f}, -1, 0}};
  doc.state.objects.push_back(std::move(armatureObject));
  Object& boundMesh = doc.state.objects[0];
  boundMesh.armatureBinding = 1;
  boundMesh.armatureBindingData.armatureIndex = 1;
  boundMesh.armatureBindingData.meshBindWorld = Mat4Identity();
  boundMesh.armatureBindingData.skinJointOrder = {0, 1};
  boundMesh.armatureBindingData.inverseBind = {Mat4Identity(), Mat4Identity()};

  auto makeAction = [](const std::string& name, Quat endingRotation, bool withMorph) {
    AnimationAction action;
    action.name = name;
    action.frameStart = 1;
    action.frameEnd = 25;
    action.fps = 24.0f;
    AnimationTrack rotation{0, AnimationPath::Rotation, AnimationInterpolation::Linear, {}};
    AnimationKey first;
    first.frame = 1;
    first.quaternion = QuatIdentity();
    AnimationKey last;
    last.frame = 25;
    last.quaternion = endingRotation;
    rotation.keys = {first, last};
    action.tracks.push_back(std::move(rotation));
    if (withMorph) {
      AnimationTrack weights{2, AnimationPath::Weights, AnimationInterpolation::Linear, {}};
      AnimationKey weightStart;
      weightStart.frame = 1;
      weightStart.weights = {0.0f};
      AnimationKey weightEnd;
      weightEnd.frame = 25;
      weightEnd.weights = {1.0f};
      weights.keys = {weightStart, weightEnd};
      action.tracks.push_back(std::move(weights));
    }
    return action;
  };
  Armature& rig = doc.state.objects[1].armature;
  rig.actions.push_back(makeAction("Walk", QuatFromAxisAngle({0.0f, 0.0f, 1.0f}, 1.57079632679f), true));
  rig.actions.push_back(makeAction("Idle", QuatIdentity(), false));
  rig.activeAction = 0;

  const std::string path = "/tmp/opencode/caligo_modeler_animation_roundtrip.glb";
  Check(doc.ExportModel(path, static_cast<int>(ExportFormat::Glb)), "export skinned animation and morph fixture");
  Document imported;
  imported.viewportWidth = 800.0f;
  imported.viewportHeight = 600.0f;
  Check(imported.ImportModel(path, 2), "reimport skinned animation fixture");
  const auto armature = std::find_if(imported.state.objects.begin(), imported.state.objects.end(),
                                     [](const Object& object) { return object.isArmature; });
  const auto importedMesh = std::find_if(imported.state.objects.begin(), imported.state.objects.end(),
                                         [](const Object& object) { return !object.isArmature &&
                                                                            object.armatureBindingData.armatureIndex >= 0; });
  Check(armature != imported.state.objects.end(), "GLB roundtrip restores armature");
  Check(importedMesh != imported.state.objects.end() && armature != imported.state.objects.end() &&
            importedMesh->armatureBindingData.armatureIndex == static_cast<int>(armature - imported.state.objects.begin()) &&
            importedMesh->armatureBindingData.skinJointOrder == std::vector<int>({0, 1}) &&
            importedMesh->armatureBindingData.inverseBind.size() == 2,
        "GLB import restores per-mesh joint order and inverse bind matrices");
  Check(importedMesh != imported.state.objects.end() && importedMesh->mesh.morphTargets.size() == 1 &&
            importedMesh->mesh.morphTargets[0].normalDeltas.size() == importedMesh->mesh.positions.size(),
        "GLB roundtrip restores morph normal deltas");
  {
    std::ifstream input(path, std::ios::binary);
    std::vector<char> bytes((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    const std::string token = "\"path\":\"rotation\"";
    const auto found = std::search(bytes.begin(), bytes.end(), token.begin(), token.end());
    Check(found != bytes.end(), "GLB fixture exposes animation target path for negative test");
    if (found != bytes.end()) {
      std::copy_n("invalid_", 8, found + static_cast<std::ptrdiff_t>(token.find("rotation")));
      const std::string badPath = path + ".bad";
      std::ofstream output(badPath, std::ios::binary | std::ios::trunc);
      output.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
      output.close();
      Document unchanged;
      const size_t countBefore = unchanged.state.objects.size();
      const int activeBefore = unchanged.state.active;
      Check(!unchanged.ImportModel(badPath, 2) && unchanged.state.objects.size() == countBefore &&
                unchanged.state.active == activeBefore && unchanged.lastError.find("não suportado") != std::string::npos,
            "unsupported animation path rejects transactionally");
      std::remove(badPath.c_str());
    }
  }
  if (armature != imported.state.objects.end()) {
    Check(armature->armature.bones.size() == 2 && armature->armature.actions.size() == 2,
          "GLB roundtrip restores joints and all actions");
    if (armature->armature.actions.size() == 2) {
      Check(armature->armature.actions[0].name == "Walk" && armature->armature.actions[1].name == "Idle",
            "GLB roundtrip action names and order");
      Check(armature->armature.actions[0].frameStart == 1 && armature->armature.actions[0].frameEnd == 25 &&
                Near(armature->armature.actions[0].fps, 24.0f), "GLB roundtrip action timing metadata");
      Check(armature->armature.actions[0].tracks.size() == 2 &&
                armature->armature.actions[0].tracks[0].keys.size() == 2 &&
                armature->armature.actions[0].tracks[1].path == AnimationPath::Weights,
            "GLB roundtrip TRS and morph tracks");
    }
  }
  const std::string projectPath = "/tmp/opencode/caligo_modeler_animation_binding_v12.caligo";
  Check(doc.SaveProject(projectPath), "save mesh-specific binding to caligo v12");
  Document projectRoundtrip;
  Check(projectRoundtrip.LoadProject(projectPath), "load mesh-specific binding from caligo v12");
  if (!projectRoundtrip.state.objects.empty()) {
    const ArmatureBinding& binding = projectRoundtrip.state.objects[0].armatureBindingData;
    Check(binding.armatureIndex == 1 && binding.skinJointOrder == std::vector<int>({0, 1}) &&
              binding.inverseBind.size() == 2 && Near(binding.inverseBind[0].m[0], 1.0f) &&
              Near(binding.inverseBind[0].m[5], 1.0f) && Near(binding.inverseBind[0].m[10], 1.0f) &&
              Near(binding.inverseBind[0].m[15], 1.0f),
          "caligo v12 preserves mesh binding joint order and inverse binds");
  }
  std::remove(projectPath.c_str());
  const char* output = std::getenv("CALIGO_TEST_GLTF_OUT");
  if (output && *output) Check(doc.ExportModel(output, static_cast<int>(ExportFormat::Glb)), "write deterministic Blender fixture");
  std::remove(path.c_str());
}

int main() {
  std::filesystem::create_directories("/tmp/opencode");
  TestPrimitives();
  TestFaceOperations();
  TestEdgeOperations();
  TestMergeDelete();
  TestDocumentFlow();
  TestPickingAndLoopCut();
  TestIO();
  TestImportHierarchy();
  TestRenderDataAndJson();
  TestCurvesAndTextPhase8();
  TestArmaturePhase9Foundation();
  TestArmatureWeightsAndAnimation();
  TestMorphActionEvaluation();
  TestGlbRiggedAnimationExport();
  TestCameraAndFrames();
  TestAdvancedInteraction();
  TestModelingToolsAndStack();
  TestOvernightOpsAndScene();
  TestGltfImport();
  TestBooleanBridgeAndClip();
  TestBisect();
  TestPartialBevel();
  TestHeavyMeshesAndErrors();
  TestModelingUpdate();
  TestModelingUpdateTwo();
  TestSculpting();
  TestPhase1Foundation();
  TestPhase2SculptAndHierarchy();
  TestSculptUpdateRegression();
  TestPhase3Modeling();
  TestPhase4Modifiers();
  TestObjectPivotRemeshSubdivisionExact();
  TestUVPhase5();
  TestPhase6Materials();
  TestPhase6PaintAndBake();
  std::printf("%d checks, %d failures\n", gChecks, gFailures);
  return gFailures == 0 ? 0 : 1;
}
