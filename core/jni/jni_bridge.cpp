#include <jni.h>

#include <algorithm>
#include <cstring>
#include <exception>
#include <functional>
#include <new>
#include <string>
#include <vector>

#include "caligo/material.hpp"
#include "caligo/scene.hpp"
#include "../src/image_io.hpp"

using caligo::Document;
using caligo::Object;
using caligo::DocumentState;

namespace {

Document* Get(jlong handle) { return reinterpret_cast<Document*>(static_cast<uintptr_t>(handle)); }

jlong Put(Document* doc) { return static_cast<jlong>(reinterpret_cast<uintptr_t>(doc)); }

jobject MakeDirectBuffer(JNIEnv* env, const void* data, size_t bytes) {
  jclass bufferClass = env->FindClass("java/nio/ByteBuffer");
  if (!bufferClass) return nullptr;
  jmethodID allocate = env->GetStaticMethodID(bufferClass, "allocateDirect", "(I)Ljava/nio/ByteBuffer;");
  if (!allocate) return nullptr;
  jobject buffer = env->CallStaticObjectMethod(bufferClass, allocate, static_cast<jint>(bytes));
  if (env->ExceptionCheck()) {
    env->ExceptionClear();
    return nullptr;
  }
  if (buffer && bytes > 0 && data) {
    void* dst = env->GetDirectBufferAddress(buffer);
    if (dst) std::memcpy(dst, data, bytes);
  }
  return buffer;
}

template <typename T>
jobject TakeDirectBuffer(JNIEnv* env, std::vector<T>& values) {
  const size_t bytes = values.size() * sizeof(T);
  jobject buffer = MakeDirectBuffer(env, values.empty() ? nullptr : values.data(), bytes);
  std::vector<T>().swap(values);
  return buffer;
}

// Copies without releasing the source. The sculpt fast path keeps the native
// surface mirror alive so sparse patches can update it between uploads.
template <typename T>
jobject CopyDirectBuffer(JNIEnv* env, const std::vector<T>& values) {
  const size_t bytes = values.size() * sizeof(T);
  return MakeDirectBuffer(env, values.empty() ? nullptr : values.data(), bytes);
}

std::string ToStd(JNIEnv* env, jstring value) {
  if (!value) return {};
  const char* chars = env->GetStringUTFChars(value, nullptr);
  std::string out = chars ? chars : "";
  if (chars) env->ReleaseStringUTFChars(value, chars);
  return out;
}

}  // namespace

extern "C" {

JNIEXPORT jlong JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_create(JNIEnv*, jobject) {
  return Put(new Document());
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_destroy(JNIEnv*, jobject, jlong handle) {
  delete Get(handle);
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_newDocument(JNIEnv*, jobject, jlong handle) {
  Get(handle)->NewDocument();
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_setDocumentName(JNIEnv* env, jobject,
                                                                                           jlong handle, jstring name) {
  Get(handle)->SetName(ToStd(env, name));
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_setViewport(JNIEnv*, jobject, jlong handle, jint width,
                                                                                   jint height) {
  Document* doc = Get(handle);
  doc->viewportWidth = width > 1 ? static_cast<float>(width) : 1.0f;
  doc->viewportHeight = height > 1 ? static_cast<float>(height) : 1.0f;
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_setCameraPreset(JNIEnv*, jobject, jlong handle,
                                                                                       jint preset) {
  Get(handle)->SetViewPreset(preset);
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_setOrtho(JNIEnv*, jobject, jlong handle,
                                                                                jboolean ortho) {
  Get(handle)->SetOrtho(ortho == JNI_TRUE);
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_snapView(JNIEnv*, jobject, jlong handle,
                                                                                jint axis, jint sign) {
  Get(handle)->SetViewDirection(static_cast<int>(axis), static_cast<int>(sign));
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_frameAll(JNIEnv*, jobject, jlong handle) {
  Get(handle)->FrameAll();
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_frameSelection(JNIEnv*, jobject, jlong handle) {
  Get(handle)->FrameSelection();
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_orbit(JNIEnv*, jobject, jlong handle, jfloat dx,
                                                                              jfloat dy) {
  Get(handle)->Orbit(dx, dy);
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_pan(JNIEnv*, jobject, jlong handle, jfloat dx,
                                                                            jfloat dy) {
  Get(handle)->Pan(dx, dy);
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_zoom(JNIEnv*, jobject, jlong handle,
                                                                             jfloat factor) {
  Get(handle)->Zoom(factor);
}

JNIEXPORT jfloatArray JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_getViewMatrix(JNIEnv* env, jobject,
                                                                                            jlong handle) {
  const caligo::Mat4 m = Get(handle)->ViewMatrix();
  jfloatArray arr = env->NewFloatArray(16);
  if (arr) env->SetFloatArrayRegion(arr, 0, 16, m.m);
  return arr;
}

JNIEXPORT jfloatArray JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_getProjectionMatrix(JNIEnv* env, jobject,
                                                                                                  jlong handle) {
  const caligo::Mat4 m = Get(handle)->ProjMatrix();
  jfloatArray arr = env->NewFloatArray(16);
  if (arr) env->SetFloatArrayRegion(arr, 0, 16, m.m);
  return arr;
}

JNIEXPORT jfloatArray JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_getSceneCameraView(JNIEnv* env, jobject,
                                                                                                 jlong handle) {
  const caligo::Mat4 m = Get(handle)->state.sceneCamera.View();
  jfloatArray arr = env->NewFloatArray(16);
  if (arr) env->SetFloatArrayRegion(arr, 0, 16, m.m);
  return arr;
}

JNIEXPORT jfloatArray JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_getSceneCameraProjection(
    JNIEnv* env, jobject, jlong handle, jfloat aspect) {
  const caligo::Mat4 m = Get(handle)->state.sceneCamera.Proj(aspect > 0.0001f ? aspect : 1.0f);
  jfloatArray arr = env->NewFloatArray(16);
  if (arr) env->SetFloatArrayRegion(arr, 0, 16, m.m);
  return arr;
}

JNIEXPORT jfloatArray JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_getCameraInfo(JNIEnv* env, jobject,
                                                                                            jlong handle) {
  Document* doc = Get(handle);
  const caligo::Vec3 eye = doc->CameraEye();
  jfloatArray arr = env->NewFloatArray(5);
  if (arr) {
    const jfloat values[5] = {eye.x, eye.y, eye.z, doc->camera.distance, doc->IsOrtho() ? 1.0f : 0.0f};
    env->SetFloatArrayRegion(arr, 0, 5, values);
  }
  return arr;
}

JNIEXPORT jfloatArray JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_getViewCamera(JNIEnv* env, jobject,
                                                                                            jlong handle) {
  const caligo::Camera& c = Get(handle)->camera;
  jfloatArray arr = env->NewFloatArray(8);
  if (arr) {
    const jfloat values[8] = {c.target.x, c.target.y, c.target.z, c.yaw, c.pitch, c.distance, c.fovDeg,
                              c.ortho ? 1.0f : 0.0f};
    env->SetFloatArrayRegion(arr, 0, 8, values);
  }
  return arr;
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_setViewCamera(
    JNIEnv*, jobject, jlong handle, jfloat tx, jfloat ty, jfloat tz, jfloat yaw, jfloat pitch, jfloat distance,
    jfloat fovDeg, jboolean ortho) {
  caligo::Camera& c = Get(handle)->camera;
  c.target = {tx, ty, tz};
  c.yaw = yaw;
  c.pitch = pitch;
  c.distance = distance;
  c.fovDeg = fovDeg;
  c.ortho = ortho == JNI_TRUE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_pick(JNIEnv*, jobject, jlong handle,
                                                                                jfloat x, jfloat y, jint op,
                                                                                jfloat threshold) {
  return Get(handle)->Pick(x, y, static_cast<int>(op), threshold) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_boxSelect(JNIEnv*, jobject, jlong handle,
                                                                                     jfloat x0, jfloat y0, jfloat x1,
                                                                                     jfloat y1, jint op) {
  return Get(handle)->BoxSelect(x0, y0, x1, y1, static_cast<int>(op)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_setSelectionMode(JNIEnv*, jobject, jlong handle,
                                                                                        jint mode) {
  Get(handle)->SetMode(static_cast<caligo::SelectionMode>(mode));
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_selectAll(JNIEnv*, jobject, jlong handle) {
  Get(handle)->SelectAll();
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_clearSelection(JNIEnv*, jobject, jlong handle) {
  Get(handle)->ClearSelection();
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_invertSelection(JNIEnv*, jobject, jlong handle) {
  Get(handle)->InvertSelection();
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_selectLinked(JNIEnv*, jobject, jlong handle) {
  Get(handle)->SelectLinked();
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_selectMore(JNIEnv*, jobject, jlong handle) {
  Get(handle)->SelectMore();
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_selectLess(JNIEnv*, jobject, jlong handle) {
  Get(handle)->SelectLess();
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_selectEdgeLoop(JNIEnv*, jobject, jlong handle) {
  return Get(handle)->SelectEdgeLoop() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_selectEdgeRing(JNIEnv*, jobject, jlong handle) {
  return Get(handle)->SelectEdgeRing() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jint JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_addPrimitive(JNIEnv*, jobject, jlong handle,
                                                                                     jint type) {
  return Get(handle)->AddPrimitive(type);
}

JNIEXPORT jint JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_addBone(
    JNIEnv* env, jobject, jlong handle, jint armatureIndex, jint parentIndex, jstring name) {
  return Get(handle)->AddBone(static_cast<int>(armatureIndex), static_cast<int>(parentIndex), ToStd(env, name));
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_setArmaturePoseMode(
    JNIEnv*, jobject, jlong handle, jint armatureIndex, jboolean enabled) {
  return Get(handle)->SetArmaturePoseMode(static_cast<int>(armatureIndex), enabled == JNI_TRUE) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_selectBone(
    JNIEnv*, jobject, jlong handle, jint boneIndex) {
  return Get(handle)->SelectBone(static_cast<int>(boneIndex)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_bindObjectToArmature(
    JNIEnv*, jobject, jlong handle, jint objectIndex, jint armatureIndex) {
  return Get(handle)->BindObjectToArmature(static_cast<int>(objectIndex), static_cast<int>(armatureIndex)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jint JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_createArmatureAction(
    JNIEnv* env, jobject, jlong handle, jint armatureIndex, jstring name) {
  return Get(handle)->CreateArmatureAction(static_cast<int>(armatureIndex), ToStd(env, name));
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_setActiveArmatureAction(
    JNIEnv*, jobject, jlong handle, jint armatureIndex, jint actionIndex) {
  return Get(handle)->SetActiveArmatureAction(static_cast<int>(armatureIndex), static_cast<int>(actionIndex))
             ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_insertBoneKeyframe(
    JNIEnv*, jobject, jlong handle, jint armatureIndex, jint boneIndex, jint frame) {
  return Get(handle)->InsertBoneKeyframe(static_cast<int>(armatureIndex), static_cast<int>(boneIndex), static_cast<int>(frame)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_setBoneTransform(
    JNIEnv*, jobject, jlong handle, jint armatureIndex, jint boneIndex,
    jfloat hx, jfloat hy, jfloat hz, jfloat tx, jfloat ty, jfloat tz,
    jfloat rx, jfloat ry, jfloat rz, jfloat sx, jfloat sy, jfloat sz) {
  return Get(handle)->SetBoneTransform(static_cast<int>(armatureIndex), static_cast<int>(boneIndex),
                                       {hx, hy, hz}, {tx, ty, tz}, {rx, ry, rz}, {sx, sy, sz})
             ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_setCurrentFrame(
    JNIEnv*, jobject, jlong handle, jint frame) {
  return Get(handle)->SetCurrentFrame(static_cast<int>(frame)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_setObjectText(
    JNIEnv* env, jobject, jlong handle, jint objectIndex, jstring text, jfloat size) {
  return Get(handle)->SetObjectText(static_cast<int>(objectIndex), ToStd(env, text), size) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_deleteSelection(JNIEnv*, jobject, jlong handle) {
  return Get(handle)->DeleteSelection() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_duplicateSelection(JNIEnv*, jobject,
                                                                                              jlong handle) {
  return Get(handle)->DuplicateSelection() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_extrude(JNIEnv*, jobject, jlong handle,
                                                                                   jfloat distance) {
  return Get(handle)->Extrude(distance) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_inset(JNIEnv*, jobject, jlong handle,
                                                                                 jfloat amount) {
  return Get(handle)->Inset(amount) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_bevel(JNIEnv*, jobject, jlong handle,
                                                                                 jfloat width) {
  return Get(handle)->Bevel(width) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_extrudeIndividual(JNIEnv*, jobject,
                                                                                             jlong handle,
                                                                                             jfloat distance) {
  return Get(handle)->ExtrudeIndividual(distance) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_insetRegion(JNIEnv*, jobject, jlong handle,
                                                                                       jfloat amount) {
  return Get(handle)->InsetRegion(amount) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_bevelSegments(JNIEnv*, jobject, jlong handle,
                                                                                         jfloat width,
                                                                                         jint segments) {
  return Get(handle)->Bevel(width, static_cast<int>(segments)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_spinSelection(JNIEnv*, jobject, jlong handle,
                                                                                         jint axis, jfloat angleDeg,
                                                                                         jint steps) {
  return Get(handle)->Spin(static_cast<int>(axis), angleDeg, static_cast<int>(steps)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_recalculateNormals(JNIEnv*, jobject,
                                                                                              jlong handle) {
  return Get(handle)->RecalculateNormals() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_bisectScreen(JNIEnv*, jobject, jlong handle,
                                                                                         jfloat x0, jfloat y0, jfloat x1,
                                                                                         jfloat y1) {
  return Get(handle)->BisectScreen(x0, y0, x1, y1) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_bridgeFaces(JNIEnv*, jobject, jlong handle) {
  return Get(handle)->BridgeFaces() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_subdivide(JNIEnv*, jobject, jlong handle) {
  return Get(handle)->Subdivide() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_flipNormals(JNIEnv*, jobject, jlong handle) {
  return Get(handle)->FlipNormals() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_mergeSelection(JNIEnv*, jobject, jlong handle) {
  return Get(handle)->Merge() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_dissolveSelection(JNIEnv*, jobject,
                                                                                             jlong handle) {
  return Get(handle)->Dissolve() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_loopCutAt(JNIEnv*, jobject, jlong handle,
                                                                                     jfloat x, jfloat y, jfloat threshold,
                                                                                     jfloat position) {
  return Get(handle)->LoopCutAt(x, y, threshold, position) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_loopCutSelected(JNIEnv*, jobject, jlong handle,
                                                                                           jfloat position) {
  return Get(handle)->LoopCutSelected(position) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_beginTransform(JNIEnv*, jobject, jlong handle,
                                                                                          jint kind, jint axis) {
  return Get(handle)->BeginTransform(kind, axis) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_dragTransform(JNIEnv*, jobject, jlong handle,
                                                                                     jfloat dx, jfloat dy) {
  Get(handle)->DragTransform(dx, dy);
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_endTransform(JNIEnv*, jobject, jlong handle,
                                                                                    jboolean commit) {
  Get(handle)->EndTransform(commit == JNI_TRUE);
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_applyTransform(JNIEnv*, jobject, jlong handle,
                                                                                          jint kind, jint axis,
                                                                                          jfloat value) {
  return Get(handle)->ApplyTransform(kind, axis, value) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_setSnap(JNIEnv*, jobject, jlong handle,
                                                                               jboolean snap) {
  Get(handle)->SetSnap(snap == JNI_TRUE);
}

JNIEXPORT jfloat JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_getTransformValue(JNIEnv*, jobject,
                                                                                           jlong handle) {
  return static_cast<jfloat>(Get(handle)->TransformValue());
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_undo(JNIEnv*, jobject, jlong handle) {
  return Get(handle)->Undo() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_redo(JNIEnv*, jobject, jlong handle) {
  return Get(handle)->Redo() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_setObjectColor(JNIEnv*, jobject, jlong handle,
                                                                                      jfloat r, jfloat g, jfloat b) {
  Get(handle)->SetObjectColor(r, g, b);
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_setObjectMaterial(JNIEnv*, jobject, jlong handle,
                                                                                         jfloat roughness,
                                                                                         jfloat metalness) {
  Get(handle)->SetObjectMaterial(roughness, metalness);
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_renameActiveObject(JNIEnv* env, jobject,
                                                                                          jlong handle, jstring name) {
  Get(handle)->RenameActiveObject(ToStd(env, name));
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_resetActiveTransform(JNIEnv*, jobject,
                                                                                            jlong handle) {
  Get(handle)->ResetActiveTransform();
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_smoothSelection(JNIEnv*, jobject,
                                                                                           jlong handle) {
  return Get(handle)->SmoothSelection() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_solidifyMesh(JNIEnv*, jobject, jlong handle,
                                                                                       jfloat thickness) {
  return Get(handle)->SolidifyMeshOp(thickness) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_mergeByDistance(JNIEnv*, jobject,
                                                                                          jlong handle,
                                                                                          jfloat tolerance) {
  return Get(handle)->MergeByDistance(tolerance) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_fillFace(JNIEnv*, jobject, jlong handle) {
  return Get(handle)->FillFace() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_symmetrizeMesh(JNIEnv*, jobject,
                                                                                          jlong handle) {
  return Get(handle)->Symmetrize() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_inflateSelection(JNIEnv*, jobject,
                                                                                            jlong handle,
                                                                                            jfloat distance) {
  return Get(handle)->Inflate(distance) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_triangulateFaces(JNIEnv*, jobject,
                                                                                            jlong handle) {
  return Get(handle)->TriangulateFaces() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_pokeFaces(JNIEnv*, jobject,
                                                                                       jlong handle) {
  return Get(handle)->PokeFaces() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_fillHoles(JNIEnv*, jobject,
                                                                                       jlong handle) {
  return Get(handle)->FillHoles() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_separateSelection(JNIEnv*, jobject,
                                                                                              jlong handle) {
  return Get(handle)->SeparateSelection() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_setSculptMode(JNIEnv*, jobject,
                                                                                      jlong handle, jboolean on) {
  Get(handle)->SetSculptMode(on == JNI_TRUE);
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_sculptBegin(
    JNIEnv*, jobject, jlong handle, jfloat x, jfloat y, jint brush, jfloat radiusPx, jfloat strength,
    jboolean subtract, jint symmetryMask, jfloat pressure, jfloat tiltX, jfloat tiltY) {
  return Get(handle)->BeginSculptStroke(x, y, brush, radiusPx, strength, subtract == JNI_TRUE,
                                        static_cast<int>(symmetryMask), pressure, tiltX, tiltY)
             ? JNI_TRUE
             : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_sculptStroke(
    JNIEnv*, jobject, jlong handle, jfloat x, jfloat y, jint brush, jfloat radiusPx, jfloat strength,
    jboolean subtract, jint symmetryMask, jfloat pressure, jfloat tiltX, jfloat tiltY) {
  return Get(handle)->SculptStroke(x, y, brush, radiusPx, strength, subtract == JNI_TRUE,
                                   static_cast<int>(symmetryMask), pressure, tiltX, tiltY)
             ? JNI_TRUE
             : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_sculptInvertMask(JNIEnv*, jobject,
                                                                                           jlong handle) {
  return Get(handle)->SculptInvertMask() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_sculptClearMask(JNIEnv*, jobject,
                                                                                          jlong handle) {
  return Get(handle)->SculptClearMask() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_sculptSetDynamicTopology(
    JNIEnv*, jobject, jlong handle, jboolean enabled, jfloat detail) {
  Get(handle)->SetSculptDynamicTopology(enabled == JNI_TRUE, detail);
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_sculptMultiresSubdivide(
    JNIEnv*, jobject, jlong handle) {
  Document* doc = Get(handle);
  try {
    return doc->MultiresSubdivide() ? JNI_TRUE : JNI_FALSE;
  } catch (const std::bad_alloc&) {
    doc->lastError = "Mem\u00f3ria insuficiente para subdividir multirresolu\u00e7\u00e3o";
    return JNI_FALSE;
  }
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_sculptMultiresStep(
    JNIEnv*, jobject, jlong handle, jint delta) {
  return Get(handle)->MultiresStep(static_cast<int>(delta)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_sculptEnd(JNIEnv*, jobject,
                                                                                     jlong handle,
                                                                                     jboolean commit) {
  return Get(handle)->EndSculptStroke(commit == JNI_TRUE) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_sculptRemesh(JNIEnv*, jobject,
                                                                                        jlong handle,
                                                                                        jfloat voxelSize) {
  Document* doc = Get(handle);
  try {
    return doc->SculptRemesh(voxelSize) ? JNI_TRUE : JNI_FALSE;
  } catch (const std::bad_alloc&) {
    doc->lastError = "Mem\u00f3ria insuficiente para remalhar a malha";
    return JNI_FALSE;
  }
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_sculptSubdivide(JNIEnv*, jobject,
                                                                                           jlong handle) {
  Document* doc = Get(handle);
  try {
    return doc->SculptSubdivide() ? JNI_TRUE : JNI_FALSE;
  } catch (const std::bad_alloc&) {
    doc->lastError = "Mem\u00f3ria insuficiente para subdividir a malha";
    return JNI_FALSE;
  }
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_joinObjects(JNIEnv*, jobject,
                                                                                       jlong handle) {
  return Get(handle)->JoinVisibleObjects() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_separateLooseParts(JNIEnv*, jobject,
                                                                                              jlong handle) {
  return Get(handle)->SeparateLooseParts() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_applyObjectTransform(JNIEnv*, jobject,
                                                                                                jlong handle) {
  return Get(handle)->ApplyObjectTransform() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_centerOrigin(JNIEnv*, jobject,
                                                                                        jlong handle) {
  return Get(handle)->CenterOriginToGeometry() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_dropToGround(JNIEnv*, jobject,
                                                                                        jlong handle) {
  return Get(handle)->DropToGround() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_setObjectDimensions(
    JNIEnv*, jobject, jlong handle, jfloat x, jfloat y, jfloat z) {
  return Get(handle)->SetObjectDimensions(x, y, z) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_setProportional(JNIEnv*, jobject, jlong handle,
                                                                                      jboolean on, jfloat radius) {
  Get(handle)->SetProportional(on == JNI_TRUE, radius);
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_setObjectShading(JNIEnv*, jobject,
                                                                                       jlong handle, jint mode) {
  Get(handle)->SetObjectShading(static_cast<int>(mode));
}

JNIEXPORT jint JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_getRevision(JNIEnv*, jobject, jlong handle) {
  return static_cast<jint>(Get(handle)->Revision());
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_moveModifier(JNIEnv*, jobject, jlong handle,
                                                                                       jint index, jint delta) {
  return Get(handle)->MoveModifier(static_cast<int>(index), static_cast<int>(delta)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_applyModifiers(JNIEnv*, jobject,
                                                                                         jlong handle) {
  return Get(handle)->ApplyModifiers() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_setActiveTransform(
    JNIEnv*, jobject, jlong handle, jfloat px, jfloat py, jfloat pz, jfloat rx, jfloat ry, jfloat rz,
    jfloat sx, jfloat sy, jfloat sz) {
  Get(handle)->SetActiveTransform({px, py, pz}, {rx, ry, rz}, {sx, sy, sz});
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_toggleObjectVisibility(JNIEnv*, jobject,
                                                                                              jlong handle, jint index) {
  Get(handle)->ToggleObjectVisibility(index);
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_selectObject(JNIEnv*, jobject, jlong handle,
                                                                                    jint index) {
  Get(handle)->SelectObject(index);
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_deleteObject(JNIEnv*, jobject, jlong handle,
                                                                                    jint index) {
  Document* doc = Get(handle);
  if (index >= 0 && index < static_cast<int>(doc->state.objects.size())) {
    doc->SelectObject(index);
    doc->DeleteActiveObject();
  }
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_duplicateObject(JNIEnv*, jobject, jlong handle,
                                                                                       jint index) {
  Document* doc = Get(handle);
  if (index >= 0 && index < static_cast<int>(doc->state.objects.size())) {
    doc->SelectObject(index);
    doc->DuplicateActiveObject();
  }
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_addModifier(JNIEnv*, jobject, jlong handle,
                                                                                       jint type) {
  return Get(handle)->AddModifier(type) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_removeModifier(JNIEnv*, jobject, jlong handle,
                                                                                          jint index) {
  return Get(handle)->RemoveModifier(index) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_setModifierParam(JNIEnv*, jobject,
                                                                                            jlong handle, jint index,
                                                                                            jint param, jfloat value) {
  return Get(handle)->SetModifierParam(index, param, value) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_setModifierEnabled(JNIEnv*, jobject,
                                                                                              jlong handle, jint index,
                                                                                              jboolean enabled) {
  return Get(handle)->SetModifierEnabled(index, enabled == JNI_TRUE) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_applyModifier(JNIEnv*, jobject, jlong handle,
                                                                                         jint index) {
  return Get(handle)->ApplyModifier(index) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_copyModifiersToObject(JNIEnv*, jobject,
                                                                                                 jlong handle,
                                                                                                 jint target) {
  return Get(handle)->CopyModifiersToObject(target) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jint JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_saveModifierPreset(JNIEnv* env, jobject,
                                                                                          jlong handle, jstring name) {
  return Get(handle)->SaveModifierPreset(ToStd(env, name));
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_applyModifierPreset(JNIEnv*, jobject,
                                                                                              jlong handle, jint index) {
  return Get(handle)->ApplyModifierPreset(index) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_deleteModifierPreset(JNIEnv*, jobject,
                                                                                                jlong handle,
                                                                                                jint index) {
  return Get(handle)->DeleteModifierPreset(index) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jint JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_addLight(JNIEnv*, jobject, jlong handle,
                                                                                 jint type) {
  return Get(handle)->AddLight(static_cast<int>(type));
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_selectLight(JNIEnv*, jobject, jlong handle,
                                                                                   jint index) {
  Get(handle)->SelectLight(static_cast<int>(index));
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_deleteLight(JNIEnv*, jobject, jlong handle,
                                                                                       jint index) {
  return Get(handle)->DeleteLight(static_cast<int>(index)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_setLightType(JNIEnv*, jobject, jlong handle,
                                                                                        jint index, jint type) {
  return Get(handle)->SetLightType(static_cast<int>(index), static_cast<int>(type)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_setLightAreaSize(
    JNIEnv*, jobject, jlong handle, jint index, jfloat sizeX, jfloat sizeY) {
  return Get(handle)->SetLightAreaSize(static_cast<int>(index), sizeX, sizeY) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_setLightPosition(
    JNIEnv*, jobject, jlong handle, jint index, jfloat x, jfloat y, jfloat z) {
  return Get(handle)->SetLightPosition(static_cast<int>(index), {x, y, z}) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_setLightDirection(
    JNIEnv*, jobject, jlong handle, jint index, jfloat x, jfloat y, jfloat z) {
  return Get(handle)->SetLightDirection(static_cast<int>(index), {x, y, z}) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_setLightColor(
    JNIEnv*, jobject, jlong handle, jint index, jfloat r, jfloat g, jfloat b) {
  return Get(handle)->SetLightColor(static_cast<int>(index), {r, g, b}) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_setLightParams(
    JNIEnv*, jobject, jlong handle, jint index, jfloat intensity, jfloat range, jfloat spotAngle) {
  return Get(handle)->SetLightParams(static_cast<int>(index), intensity, range, spotAngle) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_setLightVisible(
    JNIEnv*, jobject, jlong handle, jint index, jboolean visible) {
  return Get(handle)->SetLightVisible(static_cast<int>(index), visible == JNI_TRUE) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_resetLights(JNIEnv*, jobject, jlong handle) {
  Get(handle)->ResetLights();
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_setSceneCamera(
    JNIEnv*, jobject, jlong handle, jfloat tx, jfloat ty, jfloat tz, jfloat yaw, jfloat pitch, jfloat distance,
    jfloat fovDeg, jboolean ortho) {
  Get(handle)->SetSceneCamera({tx, ty, tz}, yaw, pitch, distance, fovDeg, ortho == JNI_TRUE);
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_copyViewToSceneCamera(JNIEnv*, jobject,
                                                                                              jlong handle) {
  Get(handle)->CopyViewToSceneCamera();
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_useSceneCamera(JNIEnv*, jobject, jlong handle) {
  Get(handle)->UseSceneCamera();
}

JNIEXPORT jfloatArray JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_getObjectMatrices(
    JNIEnv* env, jobject, jlong handle) {
  const Document* doc = Get(handle);
  const size_t count = doc->state.objects.size();
  jfloatArray result = env->NewFloatArray(static_cast<jsize>(count * 16));
  if (!result) return nullptr;
  std::vector<float> values(count * 16, 0.0f);
  for (size_t i = 0; i < count; ++i) {
    const caligo::Mat4 world = caligo::ObjectWorldMatrix(doc->state.objects[i], doc->state.objects);
    for (int k = 0; k < 16; ++k) values[i * 16 + static_cast<size_t>(k)] = world.m[k];
  }
  if (count > 0) {
    env->SetFloatArrayRegion(result, 0, static_cast<jsize>(values.size()), values.data());
  }
  return result;
}

JNIEXPORT jstring JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_getSceneJson(JNIEnv* env, jobject,
                                                                                       jlong handle) {
  const std::string json = Get(handle)->SceneJson();
  return env->NewStringUTF(json.c_str());
}

JNIEXPORT jobjectArray JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_buildRenderBuffers(JNIEnv* env, jobject,
                                                                                                    jlong handle) {
  Document* doc = Get(handle);
  jclass bufferClass = env->FindClass("java/nio/ByteBuffer");
  if (!bufferClass) return nullptr;
  jobjectArray result = env->NewObjectArray(7, bufferClass, nullptr);
  if (!result) return nullptr;
  try {
    doc->BuildSurface();
    if (doc->sculptSurfaceActive) {
      env->SetObjectArrayElement(result, 0, CopyDirectBuffer(env, doc->surfaceVertices));
    } else {
      env->SetObjectArrayElement(result, 0, TakeDirectBuffer(env, doc->surfaceVertices));
    }
    env->SetObjectArrayElement(result, 1, TakeDirectBuffer(env, doc->surfaceIndices));
    doc->BuildLines();
    env->SetObjectArrayElement(result, 2, TakeDirectBuffer(env, doc->lineVertices));
    env->SetObjectArrayElement(result, 6, TakeDirectBuffer(env, doc->boneVertices));
    doc->BuildPoints();
    env->SetObjectArrayElement(result, 3, TakeDirectBuffer(env, doc->pointVertices));
    doc->BuildOverlay();
    env->SetObjectArrayElement(result, 4, TakeDirectBuffer(env, doc->overlayVertices));
    env->SetObjectArrayElement(result, 5, TakeDirectBuffer(env, doc->surfaceGroups));
  } catch (const std::bad_alloc&) {
    doc->lastError = "Mem\u00f3ria insuficiente para preparar a cena";
    return nullptr;
  } catch (const std::exception&) {
    doc->lastError = "Falha ao preparar os dados da cena";
    return nullptr;
  } catch (...) {
    doc->lastError = "Falha ao preparar os dados da cena";
    return nullptr;
  }
  return result;
}

JNIEXPORT jobjectArray JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_buildOverlayBuffers(
    JNIEnv* env, jobject, jlong handle) {
  Document* doc = Get(handle);
  jclass bufferClass = env->FindClass("java/nio/ByteBuffer");
  if (!bufferClass) return nullptr;
  jobjectArray result = env->NewObjectArray(4, bufferClass, nullptr);
  if (!result) return nullptr;
  try {
    doc->BuildLines();
    env->SetObjectArrayElement(result, 0, TakeDirectBuffer(env, doc->lineVertices));
    env->SetObjectArrayElement(result, 3, TakeDirectBuffer(env, doc->boneVertices));
    doc->BuildPoints();
    env->SetObjectArrayElement(result, 1, TakeDirectBuffer(env, doc->pointVertices));
    doc->BuildOverlay();
    env->SetObjectArrayElement(result, 2, TakeDirectBuffer(env, doc->overlayVertices));
  } catch (const std::bad_alloc&) {
    doc->lastError = "Mem\u00f3ria insuficiente para atualizar os overlays";
    return nullptr;
  }
  return result;
}

JNIEXPORT jobjectArray JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_buildSculptUpdate(
    JNIEnv* env, jobject, jlong handle) {
  Document* doc = Get(handle);
  if (!doc->sculptSurfaceActive) return nullptr;
  const caligo::Object* active = doc->ActiveObject();
  if (!active || doc->surfaceVertices.empty() ||
      doc->sculptSlotStart.size() != active->mesh.positions.size() + 1) {
    // Without the retained surface mirror the sparse patch cannot be applied;
    // the Kotlin side then falls back to a full geometry rebuild.
    doc->sculptSurfaceActive = false;
    doc->sculptSlotStart.clear();
    doc->sculptSlotIndices.clear();
    doc->sculptSlotOfVertex.clear();
    return nullptr;
  }
  jclass bufferClass = env->FindClass("java/nio/ByteBuffer");
  if (!bufferClass) return nullptr;
  jobjectArray result = env->NewObjectArray(3, bufferClass, nullptr);
  if (!result) return nullptr;
  try {
    doc->BuildOverlay();
    env->SetObjectArrayElement(result, 0, TakeDirectBuffer(env, doc->surfacePatchMeta));
    env->SetObjectArrayElement(result, 1, TakeDirectBuffer(env, doc->surfacePatchData));
    env->SetObjectArrayElement(result, 2, TakeDirectBuffer(env, doc->overlayVertices));
    doc->sculptPatchValid = false;
  } catch (const std::bad_alloc&) {
    doc->lastError = "Mem\u00f3ria insuficiente para atualizar a escultura";
    return nullptr;
  }
  return result;
}

JNIEXPORT jlong JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_getImageSignature(JNIEnv*, jobject,
                                                                                          jlong handle) {
  const Document* doc = Get(handle);
  uint64_t hash = 1469598103934665603ull;
  auto mix = [&](uint64_t value) { hash = (hash ^ value) * 1099511628211ull; };
  mix(doc->state.images.size());
  for (const caligo::ImageAsset& image : doc->state.images) {
    mix(image.bytes.size());
    mix(std::hash<std::string>{}(image.name));
    mix(std::hash<std::string>{}(image.mime));
    for (size_t i = 0; i < image.bytes.size(); ++i) mix(image.bytes[i]);
  }
  return static_cast<jlong>(hash);
}

JNIEXPORT jint JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_getImageCount(JNIEnv*, jobject, jlong handle) {
  return static_cast<jint>(Get(handle)->state.images.size());
}

JNIEXPORT jstring JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_getImageMime(JNIEnv* env, jobject,
                                                                                       jlong handle, jint index) {
  const Document* doc = Get(handle);
  if (index < 0 || index >= static_cast<int>(doc->state.images.size())) return nullptr;
  const std::string& mime = doc->state.images[static_cast<size_t>(index)].mime;
  return env->NewStringUTF(mime.c_str());
}

JNIEXPORT jbyteArray JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_getImageBytes(JNIEnv* env, jobject,
                                                                                           jlong handle, jint index) {
  const Document* doc = Get(handle);
  if (index < 0 || index >= static_cast<int>(doc->state.images.size())) return nullptr;
  const std::vector<uint8_t>& bytes = doc->state.images[static_cast<size_t>(index)].bytes;
  jbyteArray arr = env->NewByteArray(static_cast<jsize>(bytes.size()));
  if (arr && !bytes.empty()) {
    env->SetByteArrayRegion(arr, 0, static_cast<jsize>(bytes.size()),
                            reinterpret_cast<const jbyte*>(bytes.data()));
  }
  return arr;
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_setMemoryBudget(JNIEnv*, jobject,
                                                                                       jlong handle,
                                                                                       jlong bytes) {
  Get(handle)->SetMemoryBudget(bytes > 0 ? static_cast<size_t>(bytes) : 0);
}

JNIEXPORT jint JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_addMaterialSlot(JNIEnv*, jobject,
                                                                                       jlong handle) {
  return static_cast<jint>(Get(handle)->AddMaterialSlot());
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_removeMaterialSlot(
    JNIEnv*, jobject, jlong handle, jint slot) {
  return Get(handle)->RemoveMaterialSlot(static_cast<int>(slot)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_setMaterialSlot(
    JNIEnv*, jobject, jlong handle, jint slot, jfloat r, jfloat g, jfloat b, jfloat roughness, jfloat metalness,
    jfloat er, jfloat eg, jfloat eb, jfloat emission, jfloat opacity, jint baseImage, jint normalImage,
    jint mrImage) {
  caligo::Material material;
  material.color = {r, g, b};
  material.roughness = roughness;
  material.metalness = metalness;
  material.emissive = {er, eg, eb};
  material.emissionStrength = emission;
  material.opacity = opacity;
  material.baseColorImage = baseImage;
  material.normalImage = normalImage;
  material.metallicRoughnessImage = mrImage;
  return Get(handle)->SetMaterialSlot(static_cast<int>(slot), material) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_assignMaterialSlot(
    JNIEnv*, jobject, jlong handle, jint slot, jboolean selectedOnly) {
  return Get(handle)->AssignMaterialSlot(static_cast<int>(slot), selectedOnly == JNI_TRUE) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_setActiveMaterialSlot(
    JNIEnv*, jobject, jlong handle, jint slot) {
  return Get(handle)->SetActiveMaterialSlot(static_cast<int>(slot)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jint JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_addCollection(JNIEnv* env, jobject,
                                                                                     jlong handle, jstring name) {
  return static_cast<jint>(Get(handle)->AddCollection(ToStd(env, name)));
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_setCollectionVisible(
    JNIEnv*, jobject, jlong handle, jint index, jboolean visible) {
  return Get(handle)->SetCollectionVisible(static_cast<int>(index), visible == JNI_TRUE) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_renameCollection(
    JNIEnv* env, jobject, jlong handle, jint index, jstring name) {
  return Get(handle)->RenameCollection(static_cast<int>(index), ToStd(env, name)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_setObjectCollection(
    JNIEnv*, jobject, jlong handle, jint objectIndex, jint collectionIndex) {
  return Get(handle)->SetObjectCollection(static_cast<int>(objectIndex), static_cast<int>(collectionIndex))
             ? JNI_TRUE
             : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_setObjectParent(
    JNIEnv*, jobject, jlong handle, jint childIndex, jint parentIndex) {
  return Get(handle)->SetObjectParent(static_cast<int>(childIndex), static_cast<int>(parentIndex)) ? JNI_TRUE
                                                                                                    : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_setSelectedEdgesMark(
    JNIEnv*, jobject, jlong handle, jint flag, jboolean enabled) {
  return Get(handle)->SetSelectedEdgesMark(static_cast<uint8_t>(flag), enabled == JNI_TRUE) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_setSelectedEdgesCrease(
    JNIEnv*, jobject, jlong handle, jfloat crease) {
  return Get(handle)->SetSelectedEdgesCrease(crease) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_setSelectedEdgesBevelWeight(
    JNIEnv*, jobject, jlong handle, jfloat weight) {
  return Get(handle)->SetSelectedEdgesBevelWeight(weight) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_clearSelectedEdgeMarks(
    JNIEnv*, jobject, jlong handle) {
  return Get(handle)->ClearSelectedEdgeMarks() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jint JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_addVertexGroup(JNIEnv* env, jobject,
                                                                                      jlong handle, jstring name) {
  return static_cast<jint>(Get(handle)->AddActiveVertexGroup(ToStd(env, name)));
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_removeVertexGroup(JNIEnv*, jobject,
                                                                                            jlong handle, jint index) {
  Document* doc = Get(handle);
  caligo::Object* obj = doc->ActiveObject();
  if (!obj || index < 0 || index >= static_cast<int>(obj->mesh.vertexGroups.size())) return JNI_FALSE;
  const caligo::DocumentState before = doc->state;
  caligo::RemoveVertexGroup(obj->mesh, static_cast<int>(index));
  doc->PushUndo(before, "Remover grupo de v\u00e9rtices");
  return JNI_TRUE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_assignVertexGroup(
    JNIEnv*, jobject, jlong handle, jint group, jfloat weight) {
  return Get(handle)->AssignSelectionToVertexGroup(static_cast<int>(group), weight) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_fillCornerColor(
    JNIEnv*, jobject, jlong handle, jfloat r, jfloat g, jfloat b, jfloat a) {
  return Get(handle)->FillActiveCornerColor(r, g, b, a) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_generateBoxUVs(
    JNIEnv*, jobject, jlong handle, jfloat scale) {
  Document* doc = Get(handle);
  caligo::Object* obj = doc->ActiveObject();
  if (!obj || obj->mesh.Empty()) return JNI_FALSE;
  const caligo::DocumentState before = doc->state;
  caligo::GenerateBoxUVs(obj->mesh, scale > 1.0e-5f ? scale : 1.0f);
  doc->PushUndo(before, "UV em caixa");
  return JNI_TRUE;
}

JNIEXPORT jstring JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_getLastError(JNIEnv* env, jobject,
                                                                                        jlong handle) {
  const std::string& error = Get(handle)->LastError();
  return env->NewStringUTF(error.c_str());
}

JNIEXPORT jfloatArray JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_getPivot(JNIEnv* env, jobject,
                                                                                       jlong handle) {
  bool visible = false;
  const caligo::Vec3 pivot = Get(handle)->SelectionPivot(&visible);
  jfloatArray arr = env->NewFloatArray(4);
  if (arr) {
    const jfloat values[4] = {pivot.x, pivot.y, pivot.z, visible ? 1.0f : 0.0f};
    env->SetFloatArrayRegion(arr, 0, 4, values);
  }
  return arr;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_saveProject(JNIEnv* env, jobject,
                                                                                       jlong handle, jstring path) {
  try {
    return Get(handle)->SaveProject(ToStd(env, path)) ? JNI_TRUE : JNI_FALSE;
  } catch (const std::bad_alloc&) {
    return JNI_FALSE;
  }
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_loadProject(JNIEnv* env, jobject,
                                                                                       jlong handle, jstring path) {
  try {
    return Get(handle)->LoadProject(ToStd(env, path)) ? JNI_TRUE : JNI_FALSE;
  } catch (const std::bad_alloc&) {
    Get(handle)->lastError = "Mem\u00f3ria insuficiente para abrir o projeto";
    return JNI_FALSE;
  }
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_exportModel(JNIEnv* env, jobject,
                                                                                        jlong handle, jstring path,
                                                                                        jint format) {
  return Get(handle)->ExportModel(ToStd(env, path), format) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_importModel(JNIEnv* env, jobject,
                                                                                        jlong handle, jstring path,
                                                                                        jint format) {
  try {
    return Get(handle)->ImportModel(ToStd(env, path), format) ? JNI_TRUE : JNI_FALSE;
  } catch (const std::bad_alloc&) {
    Get(handle)->lastError = "Mem\u00f3ria insuficiente para importar este modelo";
    return JNI_FALSE;
  } catch (...) {
    Get(handle)->lastError = "Falha inesperada ao importar o modelo";
    return JNI_FALSE;
  }
}


JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_setCursor3D(
    JNIEnv*, jobject, jlong handle, jfloat x, jfloat y, jfloat z) {
  Get(handle)->SetCursor3D({x, y, z});
}

JNIEXPORT jfloatArray JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_getCursor3D(
    JNIEnv* env, jobject, jlong handle) {
  const caligo::Vec3 c = Get(handle)->cursor3D;
  jfloatArray arr = env->NewFloatArray(3);
  if (arr) {
    const jfloat values[3] = {c.x, c.y, c.z};
    env->SetFloatArrayRegion(arr, 0, 3, values);
  }
  return arr;
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_setPivotMode(
    JNIEnv*, jobject, jlong handle, jint mode) {
  Get(handle)->SetPivotMode(static_cast<int>(mode));
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_setSnapConfig(
    JNIEnv*, jobject, jlong handle, jint targets, jfloat increment, jfloat rotationDeg) {
  Get(handle)->SetSnapConfig(static_cast<int>(targets), increment, rotationDeg);
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_setAxisLock(
    JNIEnv*, jobject, jlong handle, jint axis) {
  Get(handle)->SetAxisLock(static_cast<int>(axis));
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_setMirrorAxis(
    JNIEnv*, jobject, jlong handle, jint axis) {
  Get(handle)->SetMirrorAxis(static_cast<int>(axis));
}

JNIEXPORT jfloatArray JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_snapWorldAt(
    JNIEnv* env, jobject, jlong handle, jfloat x, jfloat y) {
  caligo::Vec3 world{0.0f, 0.0f, 0.0f};
  const bool ok = Get(handle)->SnapWorldAt(x, y, &world);
  jfloatArray arr = env->NewFloatArray(4);
  if (arr) {
    const jfloat values[4] = {world.x, world.y, world.z, ok ? 1.0f : 0.0f};
    env->SetFloatArrayRegion(arr, 0, 4, values);
  }
  return arr;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_adjustLastOperation(
    JNIEnv*, jobject, jlong handle, jint paramIndex, jfloat value) {
  return Get(handle)->AdjustLastOperation(static_cast<int>(paramIndex), value) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_knifeBegin(
    JNIEnv*, jobject, jlong handle, jfloat x, jfloat y) {
  Get(handle)->KnifeBegin(x, y);
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_knifeAddPoint(
    JNIEnv*, jobject, jlong handle, jfloat x, jfloat y) {
  Get(handle)->KnifeAddPoint(x, y);
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_knifeFinish(
    JNIEnv*, jobject, jlong handle) {
  return Get(handle)->KnifeFinish() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_knifeCancel(
    JNIEnv*, jobject, jlong handle) {
  Get(handle)->KnifeCancel();
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_knifeProjectObject(
    JNIEnv*, jobject, jlong handle, jint cutterIndex) {
  return Get(handle)->KnifeProjectObject(static_cast<int>(cutterIndex)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_extrudeAlong(
    JNIEnv*, jobject, jlong handle, jfloat dx, jfloat dy, jfloat dz, jfloat normalScale, jboolean individual) {
  return Get(handle)->ExtrudeAlong(dx, dy, dz, normalScale, individual == JNI_TRUE) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_insetDepth(
    JNIEnv*, jobject, jlong handle, jfloat amount, jfloat depth, jboolean region) {
  return Get(handle)->InsetDepth(amount, depth, region == JNI_TRUE) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_bevelEx(
    JNIEnv*, jobject, jlong handle, jfloat width, jint segments, jfloat profile, jfloat percent,
    jfloat angleLimitDeg) {
  return Get(handle)->BevelEx(width, static_cast<int>(segments), profile, percent, angleLimitDeg) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_spinEx(
    JNIEnv*, jobject, jlong handle, jfloat ax, jfloat ay, jfloat az, jfloat angleDeg, jint steps,
    jboolean duplicate, jboolean mergeEnds) {
  return Get(handle)->SpinEx(ax, ay, az, angleDeg, static_cast<int>(steps), duplicate == JNI_TRUE,
                             mergeEnds == JNI_TRUE) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_bisectPlane(
    JNIEnv*, jobject, jlong handle, jfloat px, jfloat py, jfloat pz, jfloat nx, jfloat ny, jfloat nz,
    jboolean fill, jint keepSide) {
  return Get(handle)->BisectPlane({px, py, pz}, {nx, ny, nz}, fill == JNI_TRUE, static_cast<int>(keepSide))
             ? JNI_TRUE
             : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_bisectScreenEx(
    JNIEnv*, jobject, jlong handle, jfloat x0, jfloat y0, jfloat x1, jfloat y1, jboolean fill, jint keepSide) {
  return Get(handle)->BisectScreenEx(x0, y0, x1, y1, fill == JNI_TRUE, static_cast<int>(keepSide)) ? JNI_TRUE
                                                                                                  : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_slideSelection(
    JNIEnv*, jobject, jlong handle, jfloat factor) {
  return Get(handle)->SlideSelectionOp(factor) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_loopCutSelectedEx(
    JNIEnv*, jobject, jlong handle, jint cuts, jfloat slide, jboolean selectRing) {
  return Get(handle)->LoopCutSelectedEx(static_cast<int>(cuts), slide, selectRing == JNI_TRUE) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_gridFill(
    JNIEnv*, jobject, jlong handle) {
  return Get(handle)->GridFill() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_bridgeLoops(
    JNIEnv*, jobject, jlong handle, jint segments, jboolean twist) {
  return Get(handle)->BridgeLoops(static_cast<int>(segments), twist == JNI_TRUE) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_bridgeFacesEx(
    JNIEnv*, jobject, jlong handle, jint segments, jboolean twist) {
  return Get(handle)->BridgeFacesEx(static_cast<int>(segments), twist == JNI_TRUE) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_vertexTransform(
    JNIEnv*, jobject, jlong handle, jint op, jint axis, jfloat factor) {
  return Get(handle)->VertexTransform(static_cast<int>(op), static_cast<int>(axis), factor) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_rip(
    JNIEnv*, jobject, jlong handle, jfloat dx, jfloat dy, jfloat dz, jfloat factor, jboolean fill) {
  return Get(handle)->Rip(dx, dy, dz, factor, fill == JNI_TRUE) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_splitSelection(
    JNIEnv*, jobject, jlong handle) {
  return Get(handle)->SplitSelection() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_splitByEdge(
    JNIEnv*, jobject, jlong handle) {
  return Get(handle)->SplitByEdgeOp() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_weldSelection(
    JNIEnv*, jobject, jlong handle, jboolean toCenter) {
  return Get(handle)->WeldSelection(toCenter == JNI_TRUE) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_removeDoublesSelection(
    JNIEnv*, jobject, jlong handle, jfloat tolerance) {
  return Get(handle)->RemoveDoublesInSelection(tolerance) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_removeDegenerate(
    JNIEnv*, jobject, jlong handle, jfloat tolerance) {
  return Get(handle)->RemoveDegenerate(tolerance) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_selectSimilar(
    JNIEnv*, jobject, jlong handle, jint criterion, jfloat threshold) {
  return Get(handle)->SelectSimilarOp(static_cast<int>(criterion), threshold) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_selectBoundary(
    JNIEnv*, jobject, jlong handle) {
  return Get(handle)->SelectBoundaryOp() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_selectNonManifold(
    JNIEnv*, jobject, jlong handle) {
  return Get(handle)->SelectNonManifoldOp() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_selectBySides(
    JNIEnv*, jobject, jlong handle, jint sides) {
  return Get(handle)->SelectBySides(static_cast<int>(sides)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_selectShortestPath(
    JNIEnv*, jobject, jlong handle) {
  return Get(handle)->SelectShortestPathOp() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jint JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_uvAddLayer(JNIEnv* env, jobject, jlong handle,
                                                                                   jstring name, jboolean copy) {
  return static_cast<jint>(Get(handle)->UVAddLayer(ToStd(env, name), copy == JNI_TRUE));
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_uvRemoveLayer(JNIEnv*, jobject,
                                                                                         jlong handle, jint index) {
  return Get(handle)->UVRemoveLayer(static_cast<int>(index)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_uvSetActiveLayer(JNIEnv*, jobject,
                                                                                            jlong handle,
                                                                                            jint index) {
  return Get(handle)->UVSetActiveLayer(static_cast<int>(index)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_uvRenameLayer(JNIEnv* env, jobject,
                                                                                         jlong handle, jint index,
                                                                                         jstring name) {
  return Get(handle)->UVRenameLayer(static_cast<int>(index), ToStd(env, name)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_uvUnwrap(JNIEnv*, jobject, jlong handle,
                                                                                    jint mode) {
  return Get(handle)->UVUnwrap(static_cast<int>(mode)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_uvProject(JNIEnv*, jobject, jlong handle,
                                                                                     jint mode, jfloat scale,
                                                                                     jint axis) {
  return Get(handle)->UVProject(static_cast<int>(mode), scale, static_cast<int>(axis)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_uvProjectFromView(JNIEnv*, jobject,
                                                                                             jlong handle) {
  return Get(handle)->UVProjectFromView() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jint JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_uvMarkSharpSeams(JNIEnv*, jobject,
                                                                                       jlong handle, jfloat angle) {
  return static_cast<jint>(Get(handle)->UVMarkSharpSeams(angle));
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_uvClearSeams(JNIEnv*, jobject,
                                                                                       jlong handle) {
  return Get(handle)->UVClearSeams() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_uvPack(JNIEnv*, jobject, jlong handle,
                                                                                  jfloat margin, jboolean rotate) {
  return Get(handle)->UVPack(margin, rotate == JNI_TRUE) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_uvStitch(JNIEnv*, jobject, jlong handle) {
  return Get(handle)->UVStitchSelected() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_uvWeld(JNIEnv*, jobject, jlong handle) {
  return Get(handle)->UVWeldSelected() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_uvSetTexelDensity(JNIEnv*, jobject,
                                                                                             jlong handle,
                                                                                             jfloat pixelsPerUnit,
                                                                                             jfloat textureSize) {
  return Get(handle)->UVSetTexelDensity(pixelsPerUnit, textureSize) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_uvCopyTexelDensity(JNIEnv*, jobject,
                                                                                              jlong handle,
                                                                                              jboolean all) {
  return Get(handle)->UVCopyTexelDensity(all == JNI_TRUE) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_uvTransform(JNIEnv*, jobject,
                                                                                       jlong handle, jint kind,
                                                                                       jfloat value, jint axis) {
  return Get(handle)->UVTransform(static_cast<int>(kind), value, static_cast<int>(axis)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_uvAlign(JNIEnv*, jobject, jlong handle,
                                                                                   jint axis, jint mode) {
  return Get(handle)->UVAlign(static_cast<int>(axis), static_cast<int>(mode)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_uvDistribute(JNIEnv*, jobject,
                                                                                       jlong handle, jint axis) {
  return Get(handle)->UVDistribute(static_cast<int>(axis)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_uvMirror(JNIEnv*, jobject, jlong handle,
                                                                                   jint axis) {
  return Get(handle)->UVMirror(static_cast<int>(axis)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_uvEditorPick(JNIEnv*, jobject,
                                                                                       jlong handle, jfloat u,
                                                                                       jfloat v, jint mode, jint op,
                                                                                       jfloat tolerance) {
  return Get(handle)->UVEditorPick(u, v, static_cast<int>(mode), static_cast<int>(op), tolerance) ? JNI_TRUE
                                                                                                 : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_uvEditorBoxSelect(
    JNIEnv*, jobject, jlong handle, jfloat u0, jfloat v0, jfloat u1, jfloat v1, jint mode, jint op) {
  return Get(handle)->UVEditorBoxSelect(u0, v0, u1, v1, static_cast<int>(mode), static_cast<int>(op)) ? JNI_TRUE
                                                                                                      : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_uvEditorPickVertex(
    JNIEnv*, jobject, jlong handle, jfloat u, jfloat v, jint op, jfloat tolerance) {
  return Get(handle)->UVEditorPickVertex(u, v, static_cast<int>(op), tolerance) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_uvEditorBoxSelectVertex(
    JNIEnv*, jobject, jlong handle, jfloat u0, jfloat v0, jfloat u1, jfloat v1, jint op) {
  return Get(handle)->UVEditorBoxSelectVertex(u0, v0, u1, v1, static_cast<int>(op)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_uvEditorPickEdge(
    JNIEnv*, jobject, jlong handle, jfloat u, jfloat v, jint op, jfloat tolerance) {
  return Get(handle)->UVEditorPickEdge(u, v, static_cast<int>(op), tolerance) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_uvEditorBoxSelectEdge(
    JNIEnv*, jobject, jlong handle, jfloat u0, jfloat v0, jfloat u1, jfloat v1, jint op) {
  return Get(handle)->UVEditorBoxSelectEdge(u0, v0, u1, v1, static_cast<int>(op)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_uvEditorPickIsland(
    JNIEnv*, jobject, jlong handle, jfloat u, jfloat v, jint op) {
  return Get(handle)->UVEditorPickIsland(u, v, static_cast<int>(op)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_curveToMesh(
    JNIEnv*, jobject, jlong handle, jfloat thickness) {
  Document* doc = Get(handle);
  Object* obj = doc->ActiveObject();
  if (!obj || !obj->isCurve) return JNI_FALSE;
  const DocumentState before = doc->state;
  obj->mesh = CurveToMesh(obj->curve, thickness);
  obj->isCurve = false;
  SyncMeshAttributes(obj->mesh);
  doc->state.sel.Resize(obj->mesh);
  doc->PushUndo(before, "Converter curva em malha");
  return JNI_TRUE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_exportUVLayout(
    JNIEnv* env, jobject, jlong handle, jstring path, jboolean png, jint size, jfloat lineWidth,
    jboolean transparent) {
  return Get(handle)->ExportUVLayoutToFile(ToStd(env, path), png == JNI_TRUE, static_cast<int>(size), lineWidth,
                                           transparent == JNI_TRUE)
             ? JNI_TRUE
             : JNI_FALSE;
}

JNIEXPORT jobject JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_getUVEditorData(JNIEnv* env, jobject,
                                                                                          jlong handle) {
  const std::vector<uint8_t> data = Get(handle)->BuildUVEditorData();
  return MakeDirectBuffer(env, data.empty() ? nullptr : data.data(), data.size());
}

JNIEXPORT jstring JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_uvIslandStats(JNIEnv* env, jobject,
                                                                                         jlong handle) {
  Document* doc = Get(handle);
  auto stats = doc->UvIslandStats();
  std::string json = "[";
  for (size_t i = 0; i < stats.size(); ++i) {
    if (i > 0) json += ",";
    json += "{\"faceCount\":" + std::to_string(stats[i].faceCount) +
            ",\"uvArea\":" + std::to_string(stats[i].uvArea) +
            ",\"area3D\":" + std::to_string(stats[i].area3D) +
            ",\"stretch\":" + std::to_string(stats[i].stretch) +
            ",\"overlap\":" + (stats[i].overlap ? "true" : "false") + "}";
  }
  json += "]";
  return env->NewStringUTF(json.c_str());
}


JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_setMaterialSlotFull(
    JNIEnv*, jobject, jlong handle, jint slot, jfloat r, jfloat g, jfloat b, jfloat roughness, jfloat metalness,
    jfloat er, jfloat eg, jfloat eb, jfloat emission, jfloat opacity, jint baseImage, jint normalImage, jint mrImage,
    jint occlusionImage, jfloat normalStrength, jfloat occlusionStrength, jint mapMode, jfloat scaleU, jfloat scaleV,
    jfloat offsetU, jfloat offsetV, jfloat rotation) {
  Document* doc = Get(handle);
  const caligo::Object* active = doc->ActiveObject();
  if (!active || slot < 0 || slot >= active->MaterialCount()) return JNI_FALSE;
  caligo::Material material = active->MaterialSlot(static_cast<int>(slot));
  material.color = {r, g, b};
  material.roughness = roughness;
  material.metalness = metalness;
  material.emissive = {er, eg, eb};
  material.emissionStrength = emission;
  material.opacity = opacity;
  material.baseColorImage = static_cast<int>(baseImage);
  material.normalImage = static_cast<int>(normalImage);
  material.metallicRoughnessImage = static_cast<int>(mrImage);
  material.occlusionImage = static_cast<int>(occlusionImage);
  material.normalStrength = normalStrength;
  material.occlusionStrength = occlusionStrength;
  material.mapMode = static_cast<int>(mapMode);
  material.scaleU = scaleU;
  material.scaleV = scaleV;
  material.offsetU = offsetU;
  material.offsetV = offsetV;
  material.rotation = rotation;
  return doc->SetMaterialSlot(static_cast<int>(slot), material) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jint JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_addImageRgba(
    JNIEnv* env, jobject, jlong handle, jstring name, jint width, jint height, jbyteArray rgba) {
  if (width <= 0 || height <= 0 || width > 8192 || height > 8192 || !rgba) return -1;
  const size_t expected = static_cast<size_t>(width) * static_cast<size_t>(height) * 4;
  if (static_cast<size_t>(env->GetArrayLength(rgba)) != expected) return -1;
  std::vector<uint8_t> pixels(expected);
  env->GetByteArrayRegion(rgba, 0, static_cast<jsize>(expected), reinterpret_cast<jbyte*>(pixels.data()));
  if (env->ExceptionCheck()) {
    env->ExceptionClear();
    return -1;
  }
  std::vector<uint8_t> bytes = caligo::EncodeRawImage(static_cast<int>(width), static_cast<int>(height), pixels);
  if (bytes.empty()) return -1;
  std::string assetName = ToStd(env, name);
  if (assetName.empty()) assetName = "Imagem";
  return static_cast<jint>(Get(handle)->AddImageAssetUndo(assetName, caligo::kRawImageMime, std::move(bytes)));
}

JNIEXPORT jint JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_addProceduralTexture(
    JNIEnv*, jobject, jlong handle, jint kind, jint width, jint height, jint seed, jfloat scale, jfloat ar, jfloat ag,
    jfloat ab, jfloat br, jfloat bg, jfloat bb) {
  return static_cast<jint>(Get(handle)->AddProceduralTexture(static_cast<int>(kind), static_cast<int>(width),
                                                             static_cast<int>(height), static_cast<int>(seed),
                                                             scale, {ar, ag, ab}, {br, bg, bb}));
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_materialSetNodesEnabled(
    JNIEnv*, jobject, jlong handle, jboolean enabled) {
  return Get(handle)->SetMaterialNodesEnabled(enabled == JNI_TRUE) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_materialResetGraph(
    JNIEnv*, jobject, jlong handle) {
  return Get(handle)->MaterialResetGraph() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jint JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_materialAddNode(
    JNIEnv*, jobject, jlong handle, jint type, jfloat x, jfloat y) {
  if (type < 0 || type > caligo::kMaxMaterialNodeType) return -1;
  return static_cast<jint>(Get(handle)->MaterialAddNode(static_cast<caligo::MaterialNodeType>(type), x, y));
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_materialRemoveNode(
    JNIEnv*, jobject, jlong handle, jint nodeId) {
  return Get(handle)->MaterialRemoveNode(static_cast<int>(nodeId)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_materialUpdateNode(
    JNIEnv* env, jobject, jlong handle, jint nodeId, jfloatArray params, jfloatArray colorA, jfloatArray colorB) {
  Document* doc = Get(handle);
  const caligo::Object* active = doc->ActiveObject();
  if (!active || !params || !colorA || !colorB) return JNI_FALSE;
  const caligo::Material& mat = active->MaterialSlot(active->activeMaterialSlot);
  caligo::MaterialNode node;
  bool found = false;
  for (const caligo::MaterialNode& n : mat.nodes) {
    if (n.id == static_cast<int>(nodeId)) {
      node = n;
      found = true;
      break;
    }
  }
  if (!found) return JNI_FALSE;
  const jsize paramLen = env->GetArrayLength(params);
  const jsize colorALen = env->GetArrayLength(colorA);
  const jsize colorBLen = env->GetArrayLength(colorB);
  jfloat buffer[8] = {0, 0, 0, 0, 0, 0, 0, 0};
  env->GetFloatArrayRegion(params, 0, std::min<jsize>(paramLen, 8), buffer);
  for (jsize i = 0; i < 8; ++i) node.params[static_cast<size_t>(i)] = buffer[i];
  env->GetFloatArrayRegion(colorA, 0, std::min<jsize>(colorALen, 3), buffer);
  node.colorA = {buffer[0], buffer[1], buffer[2]};
  env->GetFloatArrayRegion(colorB, 0, std::min<jsize>(colorBLen, 3), buffer);
  node.colorB = {buffer[0], buffer[1], buffer[2]};
  if (env->ExceptionCheck()) {
    env->ExceptionClear();
    return JNI_FALSE;
  }
  return doc->MaterialUpdateNode(node) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_materialMoveNode(
    JNIEnv*, jobject, jlong handle, jint nodeId, jfloat x, jfloat y) {
  return Get(handle)->MaterialMoveNode(static_cast<int>(nodeId), x, y) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_materialAddLink(
    JNIEnv*, jobject, jlong handle, jint fromNode, jint fromSocket, jint toNode, jint toSocket) {
  return Get(handle)->MaterialAddLink(static_cast<int>(fromNode), static_cast<int>(fromSocket),
                                      static_cast<int>(toNode), static_cast<int>(toSocket))
             ? JNI_TRUE
             : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_materialRemoveLink(
    JNIEnv*, jobject, jlong handle, jint linkIndex) {
  return Get(handle)->MaterialRemoveLink(static_cast<int>(linkIndex)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_setPaintMode(JNIEnv*, jobject,
                                                                                   jlong handle, jboolean on) {
  Get(handle)->SetPaintMode(on == JNI_TRUE);
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_setPaintDomain(JNIEnv*, jobject, jlong handle,
                                                                                     jint domain) {
  Get(handle)->SetPaintDomain(static_cast<int>(domain));
}

JNIEXPORT jint JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_paintAddLayer(JNIEnv* env, jobject,
                                                                                     jlong handle, jstring name,
                                                                                     jint size) {
  return static_cast<jint>(Get(handle)->PaintAddLayer(ToStd(env, name), static_cast<int>(size)));
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_paintRemoveLayer(JNIEnv*, jobject,
                                                                                            jlong handle,
                                                                                            jint index) {
  return Get(handle)->PaintRemoveLayer(static_cast<int>(index)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_paintSelectLayer(JNIEnv*, jobject,
                                                                                            jlong handle,
                                                                                            jint index) {
  return Get(handle)->PaintSelectLayer(static_cast<int>(index)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_paintUpdateLayer(
    JNIEnv*, jobject, jlong handle, jint index, jfloat opacity, jint blend, jboolean visible, jboolean maskInvert,
    jfloat maskStrength) {
  return Get(handle)->PaintUpdateLayer(static_cast<int>(index), opacity, static_cast<int>(blend),
                                       visible == JNI_TRUE, maskInvert == JNI_TRUE, maskStrength)
             ? JNI_TRUE
             : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_paintRenameLayer(JNIEnv* env, jobject,
                                                                                            jlong handle,
                                                                                            jint index,
                                                                                            jstring name) {
  return Get(handle)->PaintRenameLayer(static_cast<int>(index), ToStd(env, name)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_paintMoveLayer(JNIEnv*, jobject,
                                                                                          jlong handle, jint index,
                                                                                          jint delta) {
  return Get(handle)->PaintMoveLayer(static_cast<int>(index), static_cast<int>(delta)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_paintSetLayerMask(JNIEnv*, jobject,
                                                                                             jlong handle,
                                                                                             jint index,
                                                                                             jboolean enabled) {
  return Get(handle)->PaintSetLayerMask(static_cast<int>(index), enabled == JNI_TRUE) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_paintBegin(
    JNIEnv*, jobject, jlong handle, jfloat x, jfloat y, jfloat r, jfloat g, jfloat b, jfloat a, jfloat radiusPx,
    jfloat strength, jfloat hardness, jint tool, jboolean mask) {
  return Get(handle)->PaintBeginStroke(x, y, {r, g, b, a}, radiusPx, strength, hardness, static_cast<int>(tool),
                                       mask == JNI_TRUE)
             ? JNI_TRUE
             : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_paintBeginProject(
    JNIEnv*, jobject, jlong handle, jfloat x, jfloat y, jint sourceImage, jfloat radiusPx, jfloat strength,
    jfloat scale, jfloat offsetU, jfloat offsetV, jfloat rotation, jboolean mask) {
  return Get(handle)->PaintBeginProjectStroke(x, y, static_cast<int>(sourceImage), radiusPx, strength, scale, offsetU,
                                              offsetV, rotation, mask == JNI_TRUE)
             ? JNI_TRUE
             : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_paintStroke(JNIEnv*, jobject,
                                                                                       jlong handle, jfloat x,
                                                                                       jfloat y) {
  return Get(handle)->PaintContinueStroke(x, y) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_paintEnd(JNIEnv*, jobject, jlong handle,
                                                                                    jboolean commit) {
  return Get(handle)->PaintEndStroke(commit == JNI_TRUE) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_paintCancel(JNIEnv*, jobject, jlong handle) {
  Get(handle)->CancelPaintStroke();
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_paintFilter(
    JNIEnv*, jobject, jlong handle, jfloat r, jfloat g, jfloat b, jfloat a, jfloat strength, jboolean mask) {
  return Get(handle)->PaintFilter({r, g, b, a}, strength, mask == JNI_TRUE) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_paintPickColor(JNIEnv* env, jobject,
                                                                                           jlong handle, jfloat x,
                                                                                           jfloat y,
                                                                                           jfloatArray out) {
  caligo::Vec4 color{0.0f, 0.0f, 0.0f, 1.0f};
  if (!Get(handle)->PaintPickColor(x, y, &color)) return JNI_FALSE;
  if (out && env->GetArrayLength(out) >= 4) {
    const jfloat values[4] = {color.x, color.y, color.z, color.w};
    env->SetFloatArrayRegion(out, 0, 4, values);
  }
  return JNI_TRUE;
}

JNIEXPORT jboolean JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_paintVertexFill(
    JNIEnv*, jobject, jlong handle, jfloat r, jfloat g, jfloat b, jfloat a, jboolean selectedOnly) {
  return Get(handle)->PaintVertexFill({r, g, b, a}, selectedOnly == JNI_TRUE) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_paintPreview(JNIEnv*, jobject,
                                                                                     jlong handle) {
  Get(handle)->PaintRefresh();
}

JNIEXPORT jint JNICALL Java_me_kizuristudio_caligomodeler_NativeBridge_bakeTexture(
    JNIEnv* env, jobject, jlong handle, jint kind, jint size, jstring name, jint samples) {
  return static_cast<jint>(
      Get(handle)->BakeTexture(static_cast<int>(kind), static_cast<int>(size), ToStd(env, name),
                               static_cast<int>(samples)));
}

}  // extern "C"
