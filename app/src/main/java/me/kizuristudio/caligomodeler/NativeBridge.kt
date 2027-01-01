package me.kizuristudio.caligomodeler

import java.nio.ByteBuffer

object NativeBridge {
    init {
        System.loadLibrary("caligo_modeler")
    }

    external fun create(): Long
    external fun destroy(handle: Long)
    external fun newDocument(handle: Long)
    external fun setDocumentName(handle: Long, name: String)
    external fun setViewport(handle: Long, width: Int, height: Int)
    external fun setCameraPreset(handle: Long, preset: Int)
    external fun snapView(handle: Long, axis: Int, sign: Int)
    external fun setOrtho(handle: Long, ortho: Boolean)
    external fun frameAll(handle: Long)
    external fun frameSelection(handle: Long)
    external fun orbit(handle: Long, dx: Float, dy: Float)
    external fun pan(handle: Long, dx: Float, dy: Float)
    external fun zoom(handle: Long, factor: Float)
    external fun getViewMatrix(handle: Long): FloatArray
    external fun getProjectionMatrix(handle: Long): FloatArray
    external fun getSceneCameraView(handle: Long): FloatArray
    external fun getSceneCameraProjection(handle: Long, aspect: Float): FloatArray
    external fun getCameraInfo(handle: Long): FloatArray
    external fun getViewCamera(handle: Long): FloatArray
    external fun setViewCamera(
        handle: Long,
        tx: Float, ty: Float, tz: Float,
        yaw: Float, pitch: Float, distance: Float,
        fovDeg: Float, ortho: Boolean
    )

    external fun pick(handle: Long, x: Float, y: Float, op: Int, threshold: Float): Boolean
    external fun boxSelect(
        handle: Long, x0: Float, y0: Float, x1: Float, y1: Float, op: Int
    ): Boolean

    external fun setSelectionMode(handle: Long, mode: Int)
    external fun selectAll(handle: Long)
    external fun clearSelection(handle: Long)
    external fun invertSelection(handle: Long)
    external fun selectLinked(handle: Long)
    external fun selectMore(handle: Long)
    external fun selectLess(handle: Long)
    external fun selectEdgeLoop(handle: Long): Boolean
    external fun selectEdgeRing(handle: Long): Boolean

    external fun addPrimitive(handle: Long, type: Int): Int
    external fun addBone(handle: Long, armatureIndex: Int, parentIndex: Int, name: String): Int
    external fun setArmaturePoseMode(handle: Long, armatureIndex: Int, enabled: Boolean): Boolean
    external fun selectBone(handle: Long, boneIndex: Int): Boolean
    external fun bindObjectToArmature(handle: Long, objectIndex: Int, armatureIndex: Int): Boolean
    external fun createArmatureAction(handle: Long, armatureIndex: Int, name: String): Int
    external fun setActiveArmatureAction(handle: Long, armatureIndex: Int, actionIndex: Int): Boolean
    external fun insertBoneKeyframe(handle: Long, armatureIndex: Int, boneIndex: Int, frame: Int): Boolean
    external fun setBoneTransform(
        handle: Long, armatureIndex: Int, boneIndex: Int,
        hx: Float, hy: Float, hz: Float, tx: Float, ty: Float, tz: Float,
        rx: Float, ry: Float, rz: Float, sx: Float, sy: Float, sz: Float
    ): Boolean
    external fun setCurrentFrame(handle: Long, frame: Int): Boolean
    external fun setObjectText(handle: Long, objectIndex: Int, text: String, size: Float): Boolean
    external fun deleteSelection(handle: Long): Boolean
    external fun duplicateSelection(handle: Long): Boolean
    external fun extrude(handle: Long, distance: Float): Boolean
    external fun inset(handle: Long, amount: Float): Boolean
    external fun bevel(handle: Long, width: Float): Boolean
    external fun bevelSegments(handle: Long, width: Float, segments: Int): Boolean
    external fun extrudeIndividual(handle: Long, distance: Float): Boolean
    external fun insetRegion(handle: Long, amount: Float): Boolean
    external fun spinSelection(handle: Long, axis: Int, angleDeg: Float, steps: Int): Boolean
    external fun recalculateNormals(handle: Long): Boolean

    external fun bridgeFaces(handle: Long): Boolean

    external fun bisectScreen(handle: Long, x0: Float, y0: Float, x1: Float, y1: Float): Boolean
    external fun subdivide(handle: Long): Boolean
    external fun flipNormals(handle: Long): Boolean
    external fun mergeSelection(handle: Long): Boolean
    external fun dissolveSelection(handle: Long): Boolean
    external fun loopCutAt(handle: Long, x: Float, y: Float, threshold: Float, position: Float): Boolean
    external fun loopCutSelected(handle: Long, position: Float): Boolean

    external fun beginTransform(handle: Long, kind: Int, axis: Int): Boolean
    external fun dragTransform(handle: Long, dx: Float, dy: Float)
    external fun endTransform(handle: Long, commit: Boolean)
    external fun applyTransform(handle: Long, kind: Int, axis: Int, value: Float): Boolean
    external fun setSnap(handle: Long, snap: Boolean)
    external fun getTransformValue(handle: Long): Float

    external fun undo(handle: Long): Boolean
    external fun redo(handle: Long): Boolean

    external fun setObjectColor(handle: Long, r: Float, g: Float, b: Float)
    external fun setObjectMaterial(handle: Long, roughness: Float, metalness: Float)
    external fun renameActiveObject(handle: Long, name: String)
    external fun resetActiveTransform(handle: Long)
    external fun smoothSelection(handle: Long): Boolean
    external fun solidifyMesh(handle: Long, thickness: Float): Boolean
    external fun mergeByDistance(handle: Long, tolerance: Float): Boolean
    external fun fillFace(handle: Long): Boolean
    external fun symmetrizeMesh(handle: Long): Boolean
    external fun inflateSelection(handle: Long, distance: Float): Boolean
    external fun triangulateFaces(handle: Long): Boolean
    external fun pokeFaces(handle: Long): Boolean
    external fun fillHoles(handle: Long): Boolean
    external fun separateSelection(handle: Long): Boolean
    external fun setSculptMode(handle: Long, on: Boolean)
    external fun sculptBegin(
        handle: Long,
        x: Float, y: Float,
        brush: Int,
        radiusPx: Float,
        strength: Float,
        subtract: Boolean,
        symmetryMask: Int,
        pressure: Float,
        tiltX: Float,
        tiltY: Float
    ): Boolean
    external fun sculptStroke(
        handle: Long,
        x: Float, y: Float,
        brush: Int,
        radiusPx: Float,
        strength: Float,
        subtract: Boolean,
        symmetryMask: Int,
        pressure: Float,
        tiltX: Float,
        tiltY: Float
    ): Boolean
    external fun sculptEnd(handle: Long, commit: Boolean): Boolean
    external fun sculptInvertMask(handle: Long): Boolean
    external fun sculptClearMask(handle: Long): Boolean
    external fun sculptSetDynamicTopology(handle: Long, enabled: Boolean, detail: Float)
    external fun sculptMultiresSubdivide(handle: Long): Boolean
    external fun sculptMultiresStep(handle: Long, delta: Int): Boolean
    external fun sculptRemesh(handle: Long, voxelSize: Float): Boolean
    external fun sculptSubdivide(handle: Long): Boolean
    external fun joinObjects(handle: Long): Boolean
    external fun separateLooseParts(handle: Long): Boolean
    external fun applyObjectTransform(handle: Long): Boolean
    external fun centerOrigin(handle: Long): Boolean
    external fun dropToGround(handle: Long): Boolean
    external fun setObjectDimensions(handle: Long, x: Float, y: Float, z: Float): Boolean
    external fun setProportional(handle: Long, on: Boolean, radius: Float)
    external fun setObjectShading(handle: Long, mode: Int)
    external fun getRevision(handle: Long): Int
    external fun moveModifier(handle: Long, index: Int, delta: Int): Boolean
    external fun applyModifiers(handle: Long): Boolean
    external fun setActiveTransform(
        handle: Long,
        px: Float, py: Float, pz: Float,
        rx: Float, ry: Float, rz: Float,
        sx: Float, sy: Float, sz: Float
    )
    external fun toggleObjectVisibility(handle: Long, index: Int)
    external fun selectObject(handle: Long, index: Int)
    external fun deleteObject(handle: Long, index: Int)
    external fun duplicateObject(handle: Long, index: Int)

    external fun addModifier(handle: Long, type: Int): Boolean
    external fun removeModifier(handle: Long, index: Int): Boolean
    external fun setModifierParam(handle: Long, index: Int, param: Int, value: Float): Boolean
    external fun setModifierEnabled(handle: Long, index: Int, enabled: Boolean): Boolean
    external fun applyModifier(handle: Long, index: Int): Boolean
    external fun copyModifiersToObject(handle: Long, target: Int): Boolean
    external fun saveModifierPreset(handle: Long, name: String): Int
    external fun applyModifierPreset(handle: Long, index: Int): Boolean
    external fun deleteModifierPreset(handle: Long, index: Int): Boolean

    external fun getSceneJson(handle: Long): String
    external fun getObjectMatrices(handle: Long): FloatArray?
    external fun buildRenderBuffers(handle: Long): Array<ByteBuffer?>?
    external fun buildOverlayBuffers(handle: Long): Array<ByteBuffer?>?
    external fun buildSculptUpdate(handle: Long): Array<ByteBuffer?>?
    external fun getImageSignature(handle: Long): Long
    external fun getImageCount(handle: Long): Int
    external fun getImageBytes(handle: Long, index: Int): ByteArray?
    external fun getImageMime(handle: Long, index: Int): String?
    external fun setMemoryBudget(handle: Long, bytes: Long)
    external fun addMaterialSlot(handle: Long): Int
    external fun removeMaterialSlot(handle: Long, slot: Int): Boolean
    external fun setMaterialSlot(
        handle: Long,
        slot: Int,
        r: Float, g: Float, b: Float,
        roughness: Float, metalness: Float,
        er: Float, eg: Float, eb: Float,
        emission: Float, opacity: Float,
        baseImage: Int, normalImage: Int, mrImage: Int
    ): Boolean
    external fun setMaterialSlotFull(
        handle: Long,
        slot: Int,
        r: Float, g: Float, b: Float,
        roughness: Float, metalness: Float,
        er: Float, eg: Float, eb: Float,
        emission: Float, opacity: Float,
        baseImage: Int, normalImage: Int, mrImage: Int, occlusionImage: Int,
        normalStrength: Float, occlusionStrength: Float,
        mapMode: Int,
        scaleU: Float, scaleV: Float, offsetU: Float, offsetV: Float, rotation: Float
    ): Boolean
    external fun addImageRgba(handle: Long, name: String, width: Int, height: Int, rgba: ByteArray): Int
    external fun addProceduralTexture(
        handle: Long, kind: Int, width: Int, height: Int, seed: Int, scale: Float,
        ar: Float, ag: Float, ab: Float, br: Float, bg: Float, bb: Float
    ): Int
    external fun materialSetNodesEnabled(handle: Long, enabled: Boolean): Boolean
    external fun materialResetGraph(handle: Long): Boolean
    external fun materialAddNode(handle: Long, type: Int, x: Float, y: Float): Int
    external fun materialRemoveNode(handle: Long, nodeId: Int): Boolean
    external fun materialUpdateNode(handle: Long, nodeId: Int, params: FloatArray, colorA: FloatArray, colorB: FloatArray): Boolean
    external fun materialMoveNode(handle: Long, nodeId: Int, x: Float, y: Float): Boolean
    external fun materialAddLink(handle: Long, fromNode: Int, fromSocket: Int, toNode: Int, toSocket: Int): Boolean
    external fun materialRemoveLink(handle: Long, linkIndex: Int): Boolean
    external fun assignMaterialSlot(handle: Long, slot: Int, selectedOnly: Boolean): Boolean
    external fun setActiveMaterialSlot(handle: Long, slot: Int): Boolean
    external fun addCollection(handle: Long, name: String): Int
    external fun setCollectionVisible(handle: Long, index: Int, visible: Boolean): Boolean
    external fun renameCollection(handle: Long, index: Int, name: String): Boolean
    external fun setObjectCollection(handle: Long, objectIndex: Int, collectionIndex: Int): Boolean
    external fun setObjectParent(handle: Long, childIndex: Int, parentIndex: Int): Boolean
    external fun setSelectedEdgesMark(handle: Long, flag: Int, enabled: Boolean): Boolean
    external fun setSelectedEdgesCrease(handle: Long, crease: Float): Boolean
    external fun setSelectedEdgesBevelWeight(handle: Long, weight: Float): Boolean
    external fun clearSelectedEdgeMarks(handle: Long): Boolean
    external fun addVertexGroup(handle: Long, name: String): Int
    external fun removeVertexGroup(handle: Long, index: Int): Boolean
    external fun assignVertexGroup(handle: Long, group: Int, weight: Float): Boolean
    external fun fillCornerColor(handle: Long, r: Float, g: Float, b: Float, a: Float): Boolean
    external fun generateBoxUVs(handle: Long, scale: Float): Boolean
    external fun getLastError(handle: Long): String
    external fun getPivot(handle: Long): FloatArray

    external fun setCursor3D(handle: Long, x: Float, y: Float, z: Float)
    external fun getCursor3D(handle: Long): FloatArray
    external fun setPivotMode(handle: Long, mode: Int)
    external fun setSnapConfig(handle: Long, targets: Int, increment: Float, rotationDeg: Float)
    external fun setAxisLock(handle: Long, axis: Int)
    external fun setMirrorAxis(handle: Long, axis: Int)
    external fun snapWorldAt(handle: Long, x: Float, y: Float): FloatArray
    external fun adjustLastOperation(handle: Long, paramIndex: Int, value: Float): Boolean

    external fun knifeBegin(handle: Long, x: Float, y: Float)
    external fun knifeAddPoint(handle: Long, x: Float, y: Float)
    external fun knifeFinish(handle: Long): Boolean
    external fun knifeCancel(handle: Long)
    external fun knifeProjectObject(handle: Long, cutterIndex: Int): Boolean

    external fun extrudeAlong(
        handle: Long, dx: Float, dy: Float, dz: Float, normalScale: Float, individual: Boolean
    ): Boolean
    external fun insetDepth(handle: Long, amount: Float, depth: Float, region: Boolean): Boolean
    external fun bevelEx(
        handle: Long, width: Float, segments: Int, profile: Float, percent: Float, angleLimitDeg: Float
    ): Boolean
    external fun spinEx(
        handle: Long, ax: Float, ay: Float, az: Float, angleDeg: Float, steps: Int,
        duplicate: Boolean, mergeEnds: Boolean
    ): Boolean
    external fun bisectPlane(
        handle: Long, px: Float, py: Float, pz: Float, nx: Float, ny: Float, nz: Float,
        fill: Boolean, keepSide: Int
    ): Boolean
    external fun bisectScreenEx(
        handle: Long, x0: Float, y0: Float, x1: Float, y1: Float, fill: Boolean, keepSide: Int
    ): Boolean
    external fun slideSelection(handle: Long, factor: Float): Boolean
    external fun loopCutSelectedEx(handle: Long, cuts: Int, slide: Float, selectRing: Boolean): Boolean
    external fun gridFill(handle: Long): Boolean
    external fun bridgeLoops(handle: Long, segments: Int, twist: Boolean): Boolean
    external fun bridgeFacesEx(handle: Long, segments: Int, twist: Boolean): Boolean
    external fun vertexTransform(handle: Long, op: Int, axis: Int, factor: Float): Boolean
    external fun rip(handle: Long, dx: Float, dy: Float, dz: Float, factor: Float, fill: Boolean): Boolean
    external fun splitSelection(handle: Long): Boolean
    external fun splitByEdge(handle: Long): Boolean
    external fun weldSelection(handle: Long, toCenter: Boolean): Boolean
    external fun removeDoublesSelection(handle: Long, tolerance: Float): Boolean
    external fun removeDegenerate(handle: Long, tolerance: Float): Boolean
    external fun selectSimilar(handle: Long, criterion: Int, threshold: Float): Boolean
    external fun selectBoundary(handle: Long): Boolean
    external fun selectNonManifold(handle: Long): Boolean
    external fun selectBySides(handle: Long, sides: Int): Boolean
    external fun selectShortestPath(handle: Long): Boolean

    external fun uvAddLayer(handle: Long, name: String, copy: Boolean): Int
    external fun uvRemoveLayer(handle: Long, index: Int): Boolean
    external fun uvSetActiveLayer(handle: Long, index: Int): Boolean
    external fun uvRenameLayer(handle: Long, index: Int, name: String): Boolean
    external fun uvUnwrap(handle: Long, mode: Int): Boolean
    external fun uvProject(handle: Long, mode: Int, scale: Float, axis: Int): Boolean
    external fun uvProjectFromView(handle: Long): Boolean
    external fun uvMarkSharpSeams(handle: Long, angle: Float): Int
    external fun uvClearSeams(handle: Long): Boolean
    external fun uvPack(handle: Long, margin: Float, rotate: Boolean): Boolean
    external fun uvStitch(handle: Long): Boolean
    external fun uvWeld(handle: Long): Boolean
    external fun uvSetTexelDensity(handle: Long, pixelsPerUnit: Float, textureSize: Float): Boolean
    external fun uvCopyTexelDensity(handle: Long, all: Boolean): Boolean
    external fun uvTransform(handle: Long, kind: Int, value: Float, axis: Int): Boolean
    external fun uvAlign(handle: Long, axis: Int, mode: Int): Boolean
    external fun uvDistribute(handle: Long, axis: Int): Boolean
    external fun uvMirror(handle: Long, axis: Int): Boolean
    external fun uvEditorPick(handle: Long, u: Float, v: Float, mode: Int, op: Int, tolerance: Float): Boolean
    external fun uvEditorBoxSelect(
        handle: Long, u0: Float, v0: Float, u1: Float, v1: Float, mode: Int, op: Int
    ): Boolean
    external fun uvEditorPickVertex(handle: Long, u: Float, v: Float, op: Int, tolerance: Float): Boolean
    external fun uvEditorBoxSelectVertex(
        handle: Long, u0: Float, v0: Float, u1: Float, v1: Float, op: Int
    ): Boolean
    external fun uvEditorPickEdge(handle: Long, u: Float, v: Float, op: Int, tolerance: Float): Boolean
    external fun uvEditorBoxSelectEdge(
        handle: Long, u0: Float, v0: Float, u1: Float, v1: Float, op: Int
    ): Boolean
    external fun uvEditorPickIsland(handle: Long, u: Float, v: Float, op: Int): Boolean
    external fun uvIslandStats(handle: Long): String?
    external fun curveToMesh(handle: Long, thickness: Float): Boolean
    external fun exportUVLayout(
        handle: Long, path: String, png: Boolean, size: Int, lineWidth: Float, transparent: Boolean
    ): Boolean
    external fun getUVEditorData(handle: Long): ByteBuffer?

    external fun saveProject(handle: Long, path: String): Boolean
    external fun loadProject(handle: Long, path: String): Boolean
    external fun exportModel(handle: Long, path: String, format: Int): Boolean
    external fun importModel(handle: Long, path: String, format: Int): Boolean

    external fun addLight(handle: Long, type: Int): Int
    external fun selectLight(handle: Long, index: Int)
    external fun deleteLight(handle: Long, index: Int): Boolean
    external fun setLightType(handle: Long, index: Int, type: Int): Boolean
    external fun setLightAreaSize(handle: Long, index: Int, sizeX: Float, sizeY: Float): Boolean
    external fun setLightPosition(handle: Long, index: Int, x: Float, y: Float, z: Float): Boolean
    external fun setLightDirection(handle: Long, index: Int, x: Float, y: Float, z: Float): Boolean
    external fun setLightColor(handle: Long, index: Int, r: Float, g: Float, b: Float): Boolean
    external fun setLightParams(handle: Long, index: Int, intensity: Float, range: Float, spotAngle: Float): Boolean
    external fun setLightVisible(handle: Long, index: Int, visible: Boolean): Boolean
    external fun resetLights(handle: Long)
    external fun setSceneCamera(
        handle: Long,
        tx: Float, ty: Float, tz: Float,
        yaw: Float, pitch: Float, distance: Float,
        fovDeg: Float, ortho: Boolean
    )
    external fun copyViewToSceneCamera(handle: Long)
    external fun useSceneCamera(handle: Long)

    external fun setPaintMode(handle: Long, on: Boolean)
    external fun setPaintDomain(handle: Long, domain: Int)
    external fun paintAddLayer(handle: Long, name: String, size: Int): Int
    external fun paintRemoveLayer(handle: Long, index: Int): Boolean
    external fun paintSelectLayer(handle: Long, index: Int): Boolean
    external fun paintUpdateLayer(
        handle: Long, index: Int, opacity: Float, blend: Int, visible: Boolean, maskInvert: Boolean,
        maskStrength: Float
    ): Boolean
    external fun paintRenameLayer(handle: Long, index: Int, name: String): Boolean
    external fun paintMoveLayer(handle: Long, index: Int, delta: Int): Boolean
    external fun paintSetLayerMask(handle: Long, index: Int, enabled: Boolean): Boolean
    external fun paintBegin(
        handle: Long, x: Float, y: Float, r: Float, g: Float, b: Float, a: Float, radiusPx: Float,
        strength: Float, hardness: Float, tool: Int, mask: Boolean
    ): Boolean
    external fun paintBeginProject(
        handle: Long, x: Float, y: Float, sourceImage: Int, radiusPx: Float, strength: Float,
        scale: Float, offsetU: Float, offsetV: Float, rotation: Float, mask: Boolean
    ): Boolean
    external fun paintStroke(handle: Long, x: Float, y: Float): Boolean
    external fun paintEnd(handle: Long, commit: Boolean): Boolean
    external fun paintCancel(handle: Long)
    external fun paintFilter(
        handle: Long, r: Float, g: Float, b: Float, a: Float, strength: Float, mask: Boolean
    ): Boolean
    external fun paintPickColor(handle: Long, x: Float, y: Float, out: FloatArray): Boolean
    external fun paintVertexFill(
        handle: Long, r: Float, g: Float, b: Float, a: Float, selectedOnly: Boolean
    ): Boolean
    external fun paintPreview(handle: Long)
    external fun bakeTexture(handle: Long, kind: Int, size: Int, name: String, samples: Int): Int
}
