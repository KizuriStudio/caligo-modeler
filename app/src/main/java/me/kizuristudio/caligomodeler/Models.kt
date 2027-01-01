package me.kizuristudio.caligomodeler

import org.json.JSONObject
import java.nio.ByteBuffer
import java.nio.ByteOrder

const val TOOL_SELECT = 0
const val TOOL_MOVE = 1
const val TOOL_ROTATE = 2
const val TOOL_SCALE = 3

const val MODE_OBJECT = 0
const val MODE_VERTEX = 1
const val MODE_EDGE = 2
const val MODE_FACE = 3
const val MODE_ARMATURE = 4
const val MODE_POSE = 5

const val SCULPT_DRAW = 0
const val SCULPT_INFLATE = 1
const val SCULPT_SMOOTH = 2
const val SCULPT_GRAB = 3
const val SCULPT_FLATTEN = 4
const val SCULPT_PINCH = 5
const val SCULPT_TWIST = 6
const val SCULPT_CLAY = 7
const val SCULPT_CREASE = 8
const val SCULPT_FOLD = 9
const val SCULPT_STRETCH = 10
const val SCULPT_PATTERN = 11
const val SCULPT_MASK = 12

const val PAINT_BRUSH = 0
const val PAINT_ERASER = 1
const val PAINT_EYEDROPPER = 2
const val PAINT_FILL = 3
const val PAINT_FILTER = 4
const val PAINT_PROJECT = 5

const val MODIFIER_MIRROR = 0
const val MODIFIER_ARRAY = 1
const val MODIFIER_SUBDIVISION = 2
const val MODIFIER_SOLIDIFY = 3
const val MODIFIER_TRIANGULATE = 4
const val MODIFIER_BEVEL = 5
const val MODIFIER_BOOLEAN = 6
const val MODIFIER_SIMPLE_DEFORM = 7
const val MODIFIER_CAST = 8
const val MODIFIER_DISPLACE = 9
const val MODIFIER_WELD = 10
const val MODIFIER_SMOOTH = 11
const val MODIFIER_SCREW = 12
const val MODIFIER_WIREFRAME = 13
const val MODIFIER_DECIMATE = 14
const val MODIFIER_SHRINKWRAP = 15
const val MODIFIER_LATTICE = 16
const val MODIFIER_CURVE = 17
const val MODIFIER_SKIN = 18
const val MODIFIER_MULTIRES = 19
const val MODIFIER_REMESH = 20

const val PRIMITIVE_BOX = 0
const val PRIMITIVE_SPHERE = 1
const val PRIMITIVE_CYLINDER = 2
const val PRIMITIVE_CONE = 3
const val PRIMITIVE_TORUS = 4
const val PRIMITIVE_PLANE = 5
const val PRIMITIVE_CIRCLE = 6
const val PRIMITIVE_GRID = 7
const val PRIMITIVE_ICOSPHERE = 8
const val PRIMITIVE_BEZIER = 9
const val PRIMITIVE_TEXT = 10
const val PRIMITIVE_ARMATURE = 11

const val EXPORT_OBJ = 0
const val EXPORT_STL = 1
const val EXPORT_GLB = 2

const val EXPORT_PNG_SCREEN = 0
const val EXPORT_PNG_2X = 1
const val EXPORT_PNG_4K = 2
const val IMPORT_GLTF = 3

val TOOL_NAMES = listOf("Selecionar", "Mover", "Girar", "Escalar")
val MODE_NAMES = listOf("Objeto", "Vértice", "Aresta", "Face", "Armadura", "Pose")
val SCULPT_BRUSH_NAMES = listOf(
    "Desenhar", "Inflar", "Suavizar", "Puxar", "Achatar", "Pinçar", "Torcer", "Camada",
    "Vinco", "Dobrar", "Esticar", "Padrão", "Máscara"
)
val PAINT_TOOL_NAMES = listOf("Pincel", "Borracha", "Conta-gotas", "Preenchimento", "Filtro", "Projeção")
val PAINT_DOMAIN_NAMES = listOf("Textura", "Vértice (canto)", "Vértice")
val PAINT_BLEND_NAMES = listOf(
    "Misturar", "Multiplicar", "Somar", "Tela", "Sobrepor", "Subtrair", "Escurecer", "Clarear"
)
val BAKE_KIND_NAMES = listOf("Cor", "Normal", "Oclusão", "Luz")
val AXIS_NAMES = listOf("Livre", "X", "Y", "Z")
val PRIMITIVE_NAMES = listOf("Cubo", "Esfera", "Cilindro", "Cone", "Toro", "Plano", "Círculo", "Grade", "Icossfera", "Curva Bézier", "Texto", "Armadura")
val MODIFIER_NAMES = listOf("Espelho", "Array", "Subdivisão", "Solidificar", "Triangular", "Bisel", "Booleano", "Deformar simples", "Moldar em forma", "Deslocar", "Fundir", "Suavizar", "Parafuso", "Arame", "Decimar", "Encolher no alvo", "Gaiola", "Curva", "Pele", "Multirresolução", "Remesh")
val LIGHT_TYPE_NAMES = listOf("Ponto", "Sol", "Spot", "Luz de \u00e1rea")
val PIVOT_MODE_NAMES = mapOf(
    0 to "Centro / Mediana",
    1 to "Cursor 3D",
    2 to "Mediana",
    3 to "Ativo",
    4 to "Caixa delimitadora",
    5 to "Origem do objeto"
)
val SNAP_TARGET_NAMES = listOf("Vértice", "Aresta", "Face", "Meio", "Incremento", "Rotação")
val VERTEX_OP_NAMES = listOf("Esfera", "Cisalhamento", "Achatamento", "Aleatorizar", "Suavizar")

data class ModifierUi(
    val type: Int,
    val enabled: Boolean,
    val params: FloatArray
)

data class ModifierPresetUi(
    val name: String,
    val stack: List<ModifierUi>
)

data class MaterialNodeUi(
    val id: Int,
    val type: Int,
    val x: Float,
    val y: Float,
    val params: FloatArray = FloatArray(8),
    val colorA: FloatArray = floatArrayOf(0.8f, 0.8f, 0.8f),
    val colorB: FloatArray = floatArrayOf(0.2f, 0.2f, 0.2f)
)

data class MaterialLinkUi(
    val fromNode: Int,
    val fromSocket: Int,
    val toNode: Int,
    val toSocket: Int
)

data class ImageUi(
    val index: Int,
    val name: String,
    val mime: String,
    val width: Int,
    val height: Int,
    val bytes: Int
)

data class PaintLayerUi(
    val name: String,
    val image: Int = -1,
    val mask: Int = -1,
    val opacity: Float = 1f,
    val blend: Int = 0,
    val visible: Boolean = true,
    val maskInvert: Boolean = false,
    val maskStrength: Float = 1f
)

data class MaterialUi(
    val colorHex: String = "#C7C7C7",
    val roughness: Float = 0.55f,
    val metalness: Float = 0f,
    val emissive: FloatArray = floatArrayOf(0f, 0f, 0f),
    val emission: Float = 0f,
    val opacity: Float = 1f,
    val image: Int = -1,
    val normalImage: Int = -1,
    val mrImage: Int = -1,
    val occlusionImage: Int = -1,
    val normalStrength: Float = 1f,
    val occlusionStrength: Float = 1f,
    val mapMode: Int = 0,
    val scaleU: Float = 1f,
    val scaleV: Float = 1f,
    val offsetU: Float = 0f,
    val offsetV: Float = 0f,
    val rotation: Float = 0f,
    val unlit: Boolean = false,
    val specularColor: FloatArray = floatArrayOf(1f, 1f, 1f),
    val glossiness: Float = 0.5f,
    val useNodes: Boolean = false,
    val nodes: List<MaterialNodeUi> = emptyList(),
    val links: List<MaterialLinkUi> = emptyList(),
    val activePaintLayer: Int = -1,
    val paintBaseImage: Int = -1,
    val paintLayers: List<PaintLayerUi> = emptyList()
)

data class CollectionUi(
    val name: String = "Cena",
    val visible: Boolean = true
)

data class ObjectUi(
    val name: String,
    val colorHex: String,
    val visible: Boolean,
    val roughness: Float,
    val metalness: Float,
    val verts: Int,
    val faces: Int,
    val pos: FloatArray,
    val rot: FloatArray,
    val scale: FloatArray,
    val shading: Int,
    val modifiers: List<ModifierUi>,
    val parent: Int = -1,
    val collection: Int = 0,
    val matCount: Int = 1,
    val matSlot: Int = 0,
    val groups: Int = 0,
    val groupNames: List<String> = emptyList(),
    val hasUV: Boolean = false,
    val uvActive: Int = 0,
    val uvLayerNames: List<String> = emptyList(),
    val uvSeams: Int = 0,
    val uvIslands: Int = 0,
    val isCurve: Boolean = false,
    val isText: Boolean = false,
    val isArmature: Boolean = false,
    val armatureBinding: Int = -1,
    val poseMode: Boolean = false,
    val currentFrame: Int = 1,
    val frameStart: Int = 1,
    val frameEnd: Int = 120,
    val fps: Float = 24f,
    val boneCount: Int = 0,
    val bones: List<BoneUi> = emptyList(),
    val activeAction: Int = -1,
    val actions: List<AnimationActionUi> = emptyList(),
    val textValue: String = "",
    val textSize: Float = 1f,
    val materials: List<MaterialUi> = emptyList()
)

data class AnimationActionUi(
    val name: String,
    val frameStart: Int,
    val frameEnd: Int,
    val fps: Float,
    val tracks: List<AnimationTrackUi>
) {
    val keyCount: Int get() = tracks.sumOf { it.keyCount }
}

data class AnimationTrackUi(val node: Int, val path: String, val keyCount: Int)

data class BoneUi(
    val name: String = "Osso",
    val parent: Int = -1,
    val head: FloatArray = floatArrayOf(0f, 0f, 0f),
    val tail: FloatArray = floatArrayOf(0f, 1f, 0f),
    val rotation: FloatArray = floatArrayOf(0f, 0f, 0f)
)

data class StatsUi(
    val verts: Int = 0,
    val edges: Int = 0,
    val faces: Int = 0,
    val tris: Int = 0,
    val mem: Long = 0L
)

val EMPTY_BUFFER: ByteBuffer = ByteBuffer.allocateDirect(0)

data class LightUi(
    val name: String = "Luz",
    val type: Int = 1,
    val pos: FloatArray = floatArrayOf(0f, 2f, 0f),
    val dir: FloatArray = floatArrayOf(0f, -1f, 0f),
    val colorHex: String = "#FFFFFF",
    val intensity: Float = 1f,
    val range: Float = 6f,
    val spot: Float = 30f,
    val areaSizeX: Float = 1f,
    val areaSizeY: Float = 1f,
    val visible: Boolean = true
)

data class SceneCameraUi(
    val target: FloatArray = floatArrayOf(0f, 0.55f, 0f),
    val yaw: Float = 0.65f,
    val pitch: Float = 0.42f,
    val distance: Float = 4.6f,
    val fov: Float = 42f,
    val ortho: Boolean = false
)

data class SceneUi(
    val name: String = "Sem título",
    val active: Int = -1,
    val mode: Int = MODE_OBJECT,
    val selectedBone: Int = -1,
    val sculpt: Boolean = false,
    val paintMode: Boolean = false,
    val paintDomain: Int = 0,
    val sculptFast: Boolean = false,
    val sculptSymmetry: Int = 1,
    val sculptDyntopo: Boolean = false,
    val multiresLevel: Int = 0,
    val multiresLevels: Int = 0,
    val canUndo: Boolean = false,
    val canRedo: Boolean = false,
    val undoLabel: String = "",
    val redoLabel: String = "",
    val undoStack: List<String> = emptyList(),
    val redoStack: List<String> = emptyList(),
    val selected: Int = 0,
    val dims: FloatArray = floatArrayOf(0f, 0f, 0f),
    val revision: Int = 0,
    val objects: List<ObjectUi> = emptyList(),
    val modifierPresets: List<ModifierPresetUi> = emptyList(),
    val lights: List<LightUi> = emptyList(),
    val activeLight: Int = -1,
    val sceneCamera: SceneCameraUi = SceneCameraUi(),
    val stats: StatsUi = StatsUi(),
    val collections: List<CollectionUi> = listOf(CollectionUi()),
    val imageCount: Int = 0,
    val images: List<ImageUi> = emptyList(),
    val cursor3D: FloatArray = floatArrayOf(0f, 0f, 0f),
    val pivotMode: Int = 0,
    val snapTargets: Int = 0,
    val snapIncrement: Float = 0.25f,
    val snapRotation: Float = 15f,
    val axisLock: Int = 0,
    val mirrorAxis: Int = 0,
    val knifeActive: Boolean = false,
    val knifePoints: FloatArray = FloatArray(0),
    val hasLastOp: Boolean = false,
    val lastOpLabel: String = "",
    val lastOpKind: String = "",
    val lastOpParams: FloatArray = FloatArray(0)
)

data class RenderPacket(
    val geometryVersion: Int = 0,
    val sculptVersion: Int = 0,
    val surfaceVerts: ByteBuffer = EMPTY_BUFFER,
    val surfaceIndices: ByteBuffer = EMPTY_BUFFER,
    val surfaceGroups: ByteBuffer = EMPTY_BUFFER,
    val objectMatrices: FloatArray = FloatArray(0),
    val overlayVersion: Int = 0,
    val sculptMeta: ByteBuffer = EMPTY_BUFFER,
    val sculptData: ByteBuffer = EMPTY_BUFFER,
    val lines: ByteBuffer = EMPTY_BUFFER,
    val points: ByteBuffer = EMPTY_BUFFER,
    val overlay: ByteBuffer = EMPTY_BUFFER,
    val bones: ByteBuffer = EMPTY_BUFFER,
    val imageVersion: Long = 0L,
    val imageCount: Int = 0,
    val imageBytesProvider: ((Int) -> ByteArray?)? = null,
    val imageMimeProvider: ((Int) -> String?)? = null,
    val viewMode: Int = 1,
    val lights: List<LightUi> = emptyList(),
    val view: FloatArray = identityMatrix(),
    val proj: FloatArray = identityMatrix(),
    val pivot: FloatArray = floatArrayOf(0f, 0f, 0f, 0f),
    val cameraDistance: Float = 4f,
    val showGrid: Boolean = true,
    val showAxes: Boolean = true,
    val showGizmo: Boolean = true,
    val showStats: Boolean = true,
    val showLightMarkers: Boolean = true,
    val showCameraMarker: Boolean = true,
    val tool: Int = TOOL_SELECT,
    val axis: Int = 0,
    val selectionMode: Int = MODE_OBJECT,
    val highlightAxis: Int = -1
) {
    companion object {
        fun identityMatrix(): FloatArray = floatArrayOf(
            1f, 0f, 0f, 0f,
            0f, 1f, 0f, 0f,
            0f, 0f, 1f, 0f,
            0f, 0f, 0f, 1f
        )
    }
}

val DEFAULT_RECENT_COLORS = listOf(
    "#CCCCCC", "#FF8C1A", "#4772B3", "#8CD627", "#E9C46A", "#E05252"
)

object GizmoSpec {
    const val MOVE_SHAFT_START = 0.10f
    const val MOVE_SHAFT_END = 0.80f
    const val MOVE_CONE_BASE = 0.78f
    const val MOVE_CONE_RADIUS = 0.075f
    const val ROTATE_RING = 0.92f
    const val ROTATE_OUTER = 1.12f
    const val SCALE_SHAFT_START = 0.10f
    const val SCALE_SHAFT_END = 0.80f
    const val SCALE_CUBE_CENTER = 0.86f
    const val SCALE_CUBE_HALF = 0.055f
    const val CENTER_RADIUS = 0.08f
    const val CENTER_HALF = 0.10f
    const val HIT_RADIUS_DP = 18f
    const val CENTER_HIT_DP = 18f
    fun length(cameraDistance: Float): Float = kotlin.math.max(0.12f, cameraDistance * 0.13f)
}

data class ProjectInfo(
    val fileName: String,
    val title: String,
    val modified: Long
)

data class UpdateInfo(
    val versionCode: Int = 0,
    val versionName: String = "",
    val packageName: String = "",
    val apkUrl: String = "",
    val sha256: String = "",
    val notes: List<String> = emptyList()
)

data class UpdateUi(
    val checking: Boolean = false,
    val downloading: Boolean = false,
    val progress: Float = 0f,
    val available: UpdateInfo? = null,
    val status: String = "",
    val error: String? = null,
    val checked: Boolean = false
)

fun parseUpdateJson(json: String): UpdateInfo? {
    return try {
        val root = JSONObject(json)
        val code = root.optInt("versionCode", 0)
        val name = root.optString("versionName", "").trim()
        val url = root.optString("apkUrl", "").trim()
        if (code <= 0 || name.isEmpty() || url.isEmpty()) return null
        val notes = ArrayList<String>()
        root.optJSONArray("notes")?.let { arr ->
            for (i in 0 until arr.length()) {
                val line = arr.optString(i, "").trim()
                if (line.isNotEmpty()) notes.add(line)
            }
        }
        UpdateInfo(
            versionCode = code,
            versionName = name,
            packageName = root.optString("packageName", "").trim(),
            apkUrl = url,
            sha256 = root.optString("sha256", "").trim().lowercase(),
            notes = notes
        )
    } catch (e: Exception) {
        null
    }
}

fun parseSceneJson(json: String): SceneUi {
    return try {
        val root = JSONObject(json)
        val objectsJson = root.optJSONArray("objects")
        val objects = ArrayList<ObjectUi>()
        if (objectsJson != null) {
            for (i in 0 until objectsJson.length()) {
                val o = objectsJson.optJSONObject(i) ?: continue
                val modifiersJson = o.optJSONArray("modifiers")
                val modifiers = ArrayList<ModifierUi>()
                if (modifiersJson != null) {
                    for (m in 0 until modifiersJson.length()) {
                        val mod = modifiersJson.optJSONObject(m) ?: continue
                        val paramsJson = mod.optJSONArray("params")
                        val params = FloatArray(4)
                        if (paramsJson != null) {
                            for (p in 0 until minOf(4, paramsJson.length())) {
                                params[p] = paramsJson.optDouble(p, 0.0).toFloat()
                            }
                        }
                        modifiers.add(
                            ModifierUi(
                                type = mod.optInt("type", 0),
                                enabled = mod.optBoolean("enabled", true),
                                params = params
                            )
                        )
                    }
                }
                val posJson = o.optJSONArray("pos")
                val pos = FloatArray(3)
                if (posJson != null) {
                    for (k in 0 until minOf(3, posJson.length())) pos[k] = posJson.optDouble(k, 0.0).toFloat()
                }
                val rotJson = o.optJSONArray("rot")
                val rot = FloatArray(3)
                if (rotJson != null) {
                    for (k in 0 until minOf(3, rotJson.length())) rot[k] = rotJson.optDouble(k, 0.0).toFloat()
                }
                val scaleJson = o.optJSONArray("scale")
                val scale = floatArrayOf(1f, 1f, 1f)
                if (scaleJson != null) {
                    for (k in 0 until minOf(3, scaleJson.length())) scale[k] = scaleJson.optDouble(k, 1.0).toFloat()
                }
                val materials = ArrayList<MaterialUi>()
                val bones = ArrayList<BoneUi>()
                o.optJSONArray("bones")?.let { arr ->
                    for (bi in 0 until arr.length()) {
                        val b = arr.optJSONObject(bi) ?: continue
                        bones.add(
                            BoneUi(
                                name = b.optString("name", "Osso"),
                                parent = b.optInt("parent", -1),
                                head = floatVec3(b.optJSONArray("head"), floatArrayOf(0f, 0f, 0f)),
                                tail = floatVec3(b.optJSONArray("tail"), floatArrayOf(0f, 1f, 0f)),
                                rotation = floatVec3(b.optJSONArray("rotation"), floatArrayOf(0f, 0f, 0f))
                            )
                        )
                    }
                }
                val actions = ArrayList<AnimationActionUi>()
                o.optJSONArray("actions")?.let { arr ->
                    for (ai in 0 until arr.length()) {
                        val action = arr.optJSONObject(ai) ?: continue
                        val tracks = ArrayList<AnimationTrackUi>()
                        action.optJSONArray("tracks")?.let { trackArray ->
                            for (ti in 0 until trackArray.length()) {
                                val track = trackArray.optJSONObject(ti) ?: continue
                                tracks.add(
                                    AnimationTrackUi(
                                        node = track.optInt("node", -1),
                                        path = track.optString("path", ""),
                                        keyCount = track.optInt("keys", 0)
                                    )
                                )
                            }
                        }
                        actions.add(
                            AnimationActionUi(
                                name = action.optString("name", "Ação"),
                                frameStart = action.optInt("frameStart", 1),
                                frameEnd = action.optInt("frameEnd", 120),
                                fps = action.optDouble("fps", 24.0).toFloat(),
                                tracks = tracks
                            )
                        )
                    }
                }
                o.optJSONArray("materials")?.let { mats ->
                    for (mi in 0 until mats.length()) {
                        val m = mats.optJSONObject(mi) ?: continue
                        val nodes = ArrayList<MaterialNodeUi>()
                        m.optJSONArray("nodes")?.let { arr ->
                            for (ni in 0 until arr.length()) {
                                val n = arr.optJSONObject(ni) ?: continue
                                nodes.add(
                                    MaterialNodeUi(
                                        id = n.optInt("id", 0),
                                        type = n.optInt("type", 0),
                                        x = n.optDouble("x", 0.0).toFloat(),
                                        y = n.optDouble("y", 0.0).toFloat(),
                                        params = floatVec(n.optJSONArray("params"), 8, 0f),
                                        colorA = floatVec3(n.optJSONArray("colorA"), floatArrayOf(0.8f, 0.8f, 0.8f)),
                                        colorB = floatVec3(n.optJSONArray("colorB"), floatArrayOf(0.2f, 0.2f, 0.2f))
                                    )
                                )
                            }
                        }
                        val links = ArrayList<MaterialLinkUi>()
                        m.optJSONArray("links")?.let { arr ->
                            for (li in 0 until arr.length()) {
                                val l = arr.optJSONObject(li) ?: continue
                                links.add(
                                    MaterialLinkUi(
                                        fromNode = l.optInt("fromNode", -1),
                                        fromSocket = l.optInt("fromSocket", 0),
                                        toNode = l.optInt("toNode", -1),
                                        toSocket = l.optInt("toSocket", 0)
                                    )
                                )
                            }
                        }
                        val paintLayers = ArrayList<PaintLayerUi>()
                        m.optJSONArray("paintLayers")?.let { arr ->
                            for (pi in 0 until arr.length()) {
                                val layer = arr.optJSONObject(pi) ?: continue
                                paintLayers.add(
                                    PaintLayerUi(
                                        name = layer.optString("name", "Camada"),
                                        image = layer.optInt("image", -1),
                                        mask = layer.optInt("mask", -1),
                                        opacity = layer.optDouble("opacity", 1.0).toFloat(),
                                        blend = layer.optInt("blend", 0),
                                        visible = layer.optBoolean("visible", true),
                                        maskInvert = layer.optBoolean("maskInvert", false),
                                        maskStrength = layer.optDouble("maskStrength", 1.0).toFloat()
                                    )
                                )
                            }
                        }
                        materials.add(
                            MaterialUi(
                                colorHex = m.optString("color", "#C7C7C7"),
                                roughness = m.optDouble("roughness", 0.55).toFloat(),
                                metalness = m.optDouble("metalness", 0.0).toFloat(),
                                emissive = floatVec3(m.optJSONArray("emissive"), floatArrayOf(0f, 0f, 0f)),
                                emission = m.optDouble("emission", 0.0).toFloat(),
                                opacity = m.optDouble("opacity", 1.0).toFloat(),
                                image = m.optInt("image", -1),
                                normalImage = m.optInt("normalImage", -1),
                                mrImage = m.optInt("mrImage", -1),
                                occlusionImage = m.optInt("occlusionImage", -1),
                                normalStrength = m.optDouble("normalStrength", 1.0).toFloat(),
                                occlusionStrength = m.optDouble("occlusionStrength", 1.0).toFloat(),
                                mapMode = m.optInt("mapMode", 0),
                                scaleU = m.optDouble("scaleU", 1.0).toFloat(),
                                scaleV = m.optDouble("scaleV", 1.0).toFloat(),
                                offsetU = m.optDouble("offsetU", 0.0).toFloat(),
                                offsetV = m.optDouble("offsetV", 0.0).toFloat(),
                                rotation = m.optDouble("rotation", 0.0).toFloat(),
                                unlit = m.optBoolean("unlit", false),
                                specularColor = floatVec3(m.optJSONArray("specularColor"), floatArrayOf(1f, 1f, 1f)),
                                glossiness = m.optDouble("glossiness", 0.5).toFloat(),
                                useNodes = m.optBoolean("useNodes", false),
                                nodes = nodes,
                                links = links,
                                activePaintLayer = m.optInt("activePaintLayer", -1),
                                paintBaseImage = m.optInt("paintBaseImage", -1),
                                paintLayers = paintLayers
                            )
                        )
                    }
                }
                objects.add(
                    ObjectUi(
                        name = o.optString("name", "Objeto"),
                        colorHex = o.optString("color", "#C7C7C7"),
                        visible = o.optBoolean("visible", true),
                        roughness = o.optDouble("roughness", 0.55).toFloat(),
                        metalness = o.optDouble("metalness", 0.0).toFloat(),
                        verts = o.optInt("verts", 0),
                        faces = o.optInt("faces", 0),
                        pos = pos,
                        rot = rot,
                        scale = scale,
                        shading = o.optInt("shading", 1),
                        modifiers = modifiers,
                        parent = o.optInt("parent", -1),
                        collection = o.optInt("collection", 0),
                        matCount = o.optInt("matCount", 1),
                        matSlot = o.optInt("matSlot", 0),
                        groups = o.optInt("groups", 0),
                        groupNames = parseStringList(o.optJSONArray("groupNames")),
                        hasUV = o.optBoolean("hasUV", false),
                        uvActive = o.optInt("uvActive", 0),
                        uvLayerNames = parseUvLayerNames(o.optJSONArray("uvLayers")),
                        uvSeams = o.optInt("uvSeams", 0),
                        uvIslands = o.optInt("uvIslands", 0),
                        isCurve = o.optBoolean("isCurve", false),
                        isText = o.optBoolean("isText", false),
                        isArmature = o.optBoolean("isArmature", false),
                        armatureBinding = o.optInt("armatureBinding", -1),
                        poseMode = o.optBoolean("poseMode", false),
                        currentFrame = o.optInt("currentFrame", 1),
                        frameStart = o.optInt("frameStart", 1),
                        frameEnd = o.optInt("frameEnd", 120),
                        fps = o.optDouble("fps", 24.0).toFloat(),
                        boneCount = o.optJSONArray("bones")?.length() ?: 0,
                        bones = bones,
                        activeAction = o.optInt("activeAction", -1),
                        actions = actions,
                        textValue = o.optString("text", ""),
                        textSize = o.optDouble("textSize", 1.0).toFloat(),
                        materials = materials
                    )
                )
            }
        }
        val images = ArrayList<ImageUi>()
        root.optJSONArray("images")?.let { arr ->
            for (ii in 0 until arr.length()) {
                val img = arr.optJSONObject(ii) ?: continue
                images.add(
                    ImageUi(
                        index = ii,
                        name = img.optString("name", "Imagem $ii"),
                        mime = img.optString("mime", ""),
                        width = img.optInt("w", 0),
                        height = img.optInt("h", 0),
                        bytes = img.optInt("bytes", 0)
                    )
                )
            }
        }
        val statsJson = root.optJSONObject("stats")
        val stats = StatsUi(
            verts = statsJson?.optInt("verts", 0) ?: 0,
            edges = statsJson?.optInt("edges", 0) ?: 0,
            faces = statsJson?.optInt("faces", 0) ?: 0,
            tris = statsJson?.optInt("tris", 0) ?: 0,
            mem = statsJson?.optLong("mem", 0L) ?: 0L
        )
        val undoStack = ArrayList<String>()
        root.optJSONArray("undoStack")?.let { arr ->
            for (i in 0 until arr.length()) undoStack.add(arr.optString(i, ""))
        }
        val redoStack = ArrayList<String>()
        root.optJSONArray("redoStack")?.let { arr ->
            for (i in 0 until arr.length()) redoStack.add(arr.optString(i, ""))
        }
        val lights = ArrayList<LightUi>()
        root.optJSONArray("lights")?.let { arr ->
            for (i in 0 until arr.length()) {
                val l = arr.optJSONObject(i) ?: continue
                val lpos = floatVec3(l.optJSONArray("pos"), floatArrayOf(0f, 2f, 0f))
                val ldir = floatVec3(l.optJSONArray("dir"), floatArrayOf(0f, -1f, 0f))
                lights.add(
                    LightUi(
                        name = l.optString("name", "Luz"),
                        type = l.optInt("type", 1),
                        pos = lpos,
                        dir = ldir,
                        colorHex = l.optString("color", "#FFFFFF"),
                        intensity = l.optDouble("intensity", 1.0).toFloat(),
                        range = l.optDouble("range", 6.0).toFloat(),
                        spot = l.optDouble("spot", 30.0).toFloat(),
                        areaSizeX = l.optDouble("areaSizeX", 1.0).toFloat(),
                        areaSizeY = l.optDouble("areaSizeY", 1.0).toFloat(),
                        visible = l.optBoolean("visible", true)
                    )
                )
            }
        }
        val camJson = root.optJSONObject("sceneCamera")
        val camTarget = floatVec3(camJson?.optJSONArray("target"), floatArrayOf(0f, 0.55f, 0f))
        val sceneCamera = SceneCameraUi(
            target = camTarget,
            yaw = camJson?.optDouble("yaw", 0.65)?.toFloat() ?: 0.65f,
            pitch = camJson?.optDouble("pitch", 0.42)?.toFloat() ?: 0.42f,
            distance = camJson?.optDouble("distance", 4.6)?.toFloat() ?: 4.6f,
            fov = camJson?.optDouble("fov", 42.0)?.toFloat() ?: 42f,
            ortho = camJson?.optBoolean("ortho", false) ?: false
        )
        val dims = floatVec3(root.optJSONArray("dims"), floatArrayOf(0f, 0f, 0f))
        val cursor3D = floatVec3(root.optJSONArray("cursor3D"), floatArrayOf(0f, 0f, 0f))
        val knifeList = ArrayList<Float>()
        root.optJSONArray("knifePoints")?.let { arr ->
            for (i in 0 until arr.length()) {
                val p = arr.optJSONArray(i) ?: continue
                knifeList.add(p.optDouble(0, 0.0).toFloat())
                knifeList.add(p.optDouble(1, 0.0).toFloat())
            }
        }
        val knifePoints = knifeList.toFloatArray()
        val lastParamsJson = root.optJSONArray("lastOpParams")
        val lastOpParams = FloatArray(lastParamsJson?.length() ?: 0) { i ->
            lastParamsJson?.optDouble(i, 0.0)?.toFloat() ?: 0f
        }
        val collections = ArrayList<CollectionUi>()
        root.optJSONArray("collections")?.let { arr ->
            for (i in 0 until arr.length()) {
                val c = arr.optJSONObject(i) ?: continue
                collections.add(CollectionUi(c.optString("name", "Cena"), c.optBoolean("visible", true)))
            }
        }
        if (collections.isEmpty()) collections.add(CollectionUi())
        val modifierPresets = ArrayList<ModifierPresetUi>()
        root.optJSONArray("modifierPresets")?.let { arr ->
            for (i in 0 until arr.length()) {
                val preset = arr.optJSONObject(i) ?: continue
                val stackJson = preset.optJSONArray("stack")
                val stack = ArrayList<ModifierUi>()
                if (stackJson != null) {
                    for (m in 0 until stackJson.length()) {
                        val mod = stackJson.optJSONObject(m) ?: continue
                        val paramsJson = mod.optJSONArray("params")
                        val params = FloatArray(4)
                        if (paramsJson != null) {
                            for (p in 0 until minOf(4, paramsJson.length())) {
                                params[p] = paramsJson.optDouble(p, 0.0).toFloat()
                            }
                        }
                        stack.add(
                            ModifierUi(
                                type = mod.optInt("type", 0),
                                enabled = mod.optBoolean("enabled", true),
                                params = params
                            )
                        )
                    }
                }
                modifierPresets.add(ModifierPresetUi(preset.optString("name", "Preset"), stack))
            }
        }
        SceneUi(
            name = root.optString("name", "Sem título"),
            active = root.optInt("active", -1),
            mode = root.optInt("mode", MODE_OBJECT),
            selectedBone = root.optInt("selectedBone", -1),
            sculpt = root.optBoolean("sculpt", false),
            paintMode = root.optBoolean("paintMode", false),
            paintDomain = root.optInt("paintDomain", 0),
            sculptFast = root.optBoolean("sculptFast", false),
            sculptSymmetry = root.optInt("sculptSymmetry", 1),
            sculptDyntopo = root.optBoolean("sculptDyntopo", false),
            multiresLevel = root.optInt("multiresLevel", 0),
            multiresLevels = root.optInt("multiresLevels", 0),
            canUndo = root.optBoolean("canUndo", false),
            canRedo = root.optBoolean("canRedo", false),
            undoLabel = root.optString("undoLabel", ""),
            redoLabel = root.optString("redoLabel", ""),
            undoStack = undoStack,
            redoStack = redoStack,
            selected = root.optInt("selected", 0),
            dims = dims,
            revision = root.optInt("revision", 0),
            objects = objects,
            modifierPresets = modifierPresets,
            lights = lights,
            activeLight = root.optInt("activeLight", -1),
            sceneCamera = sceneCamera,
            stats = stats,
            collections = collections,
            imageCount = root.optInt("imageCount", 0),
            images = images,
            cursor3D = cursor3D,
            pivotMode = root.optInt("pivotMode", 0),
            snapTargets = root.optInt("snapTargets", 0),
            snapIncrement = root.optDouble("snapIncrement", 0.25).toFloat(),
            snapRotation = root.optDouble("snapRotation", 15.0).toFloat(),
            axisLock = root.optInt("axisLock", 0),
            mirrorAxis = root.optInt("mirrorAxis", 0),
            knifeActive = root.optBoolean("knifeActive", false),
            knifePoints = knifePoints,
            hasLastOp = root.optBoolean("hasLastOp", false),
            lastOpLabel = root.optString("lastOpLabel", ""),
            lastOpKind = root.optString("lastOpKind", ""),
            lastOpParams = lastOpParams
        )
    } catch (e: Exception) {
        SceneUi()
    }
}

private fun parseStringList(arr: org.json.JSONArray?): List<String> {
    if (arr == null) return emptyList()
    val out = ArrayList<String>(arr.length())
    for (i in 0 until arr.length()) out.add(arr.optString(i, ""))
    return out
}

private fun floatVec(json: org.json.JSONArray?, count: Int, fallback: Float): FloatArray {
    val out = FloatArray(count) { fallback }
    if (json != null) {
        for (i in 0 until minOf(count, json.length())) out[i] = json.optDouble(i, fallback.toDouble()).toFloat()
    }
    return out
}

private fun floatVec3(json: org.json.JSONArray?, fallback: FloatArray): FloatArray {
    val out = floatArrayOf(fallback[0], fallback[1], fallback[2])
    if (json != null) {
        for (k in 0 until minOf(3, json.length())) out[k] = json.optDouble(k, fallback[k].toDouble()).toFloat()
    }
    return out
}

fun hexToRgb(hex: String): FloatArray {
    return try {
        val clean = hex.removePrefix("#")
        val value = clean.toInt(16)
        floatArrayOf(
            ((value shr 16) and 0xFF) / 255f,
            ((value shr 8) and 0xFF) / 255f,
            (value and 0xFF) / 255f
        )
    } catch (e: Exception) {
        floatArrayOf(0.8f, 0.8f, 0.8f)
    }
}

fun rgbToHex(r: Float, g: Float, b: Float): String {
    val ri = (r.coerceIn(0f, 1f) * 255f + 0.5f).toInt()
    val gi = (g.coerceIn(0f, 1f) * 255f + 0.5f).toInt()
    val bi = (b.coerceIn(0f, 1f) * 255f + 0.5f).toInt()
    return String.format("#%02X%02X%02X", ri, gi, bi)
}

private fun parseUvLayerNames(json: org.json.JSONArray?): List<String> {
    if (json == null) return emptyList()
    val out = ArrayList<String>(json.length())
    for (i in 0 until json.length()) {
        val layer = json.optJSONObject(i) ?: continue
        out.add(layer.optString("name", "UVMap"))
    }
    return out
}

data class UvEditorData(
    val faceCount: Int,
    val cornerCount: Int,
    val layerCount: Int,
    val activeLayer: Int,
    val seamCount: Int,
    val islandCount: Int,
    val hasUV: Boolean,
    val texelDensity: Int,
    val faceStart: IntArray,
    val faceLen: IntArray,
    val faceIsland: IntArray,
    val uvs: FloatArray,
    val stretch: FloatArray,
    val overlap: BooleanArray,
    val selected: BooleanArray,
    val uvVerts: FloatArray = FloatArray(0),
    val uvVertSelected: BooleanArray = BooleanArray(0),
    val uvEdgeCount: Int = 0,
    val uvEdges: IntArray = IntArray(0),
    val uvEdgeSelected: BooleanArray = BooleanArray(0)
) {
    val selectedFaces: Int get() = selected.count { it }
    val overlapFaces: Int get() = overlap.count { it }
    val maxStretch: Float get() = stretch.maxOrNull() ?: 0f
    val selectedVerts: Int get() = uvVertSelected.count { it }
    val selectedEdges: Int get() = uvEdgeSelected.count { it }
}

fun parseUvEditorData(buffer: ByteBuffer?): UvEditorData? {
    if (buffer == null) return null
    return try {
        val data = buffer.duplicate().order(ByteOrder.LITTLE_ENDIAN)
        if (data.remaining() < 32) return null
        val faceCount = data.int
        val cornerCount = data.int
        val layerCount = data.int
        val activeLayer = data.int
        val seamCount = data.int
        val islandCount = data.int
        val hasUV = data.int != 0
        val texelDensity = data.int
        if (faceCount < 0 || cornerCount < 0) return null
        val headerBytes = 32
        val faceStartBytes = faceCount * 4
        val faceLenBytes = faceCount * 4
        val faceIslandBytes = faceCount * 4
        val uvBytes = cornerCount * 8
        val stretchBytes = faceCount * 4
        val flagBytes = faceCount * 2
        val needed = headerBytes + faceStartBytes + faceLenBytes + faceIslandBytes + uvBytes + stretchBytes + flagBytes
        if (data.remaining() < needed - headerBytes) return null
        val faceStart = IntArray(faceCount) { data.int }
        val faceLen = IntArray(faceCount) { data.int }
        val faceIsland = IntArray(faceCount) { data.int }
        val uvs = FloatArray(cornerCount * 2) { data.float }
        val stretch = FloatArray(faceCount) { data.float }
        val overlap = BooleanArray(faceCount) { data.get() != 0.toByte() }
        val selected = BooleanArray(faceCount) { data.get() != 0.toByte() }
        val uvVertCount = if (data.remaining() >= 4) data.int else 0
        val uvVerts = if (uvVertCount > 0 && data.remaining() >= uvVertCount * 8) {
            FloatArray(uvVertCount * 2) { data.float }
        } else FloatArray(0)
        val uvVertSelected = if (uvVertCount > 0 && data.remaining() >= uvVertCount) {
            BooleanArray(uvVertCount) { data.get() != 0.toByte() }
        } else BooleanArray(0)
        val uvEdgeCount = if (data.remaining() >= 4) data.int else 0
        val uvEdges = if (uvEdgeCount > 0 && data.remaining() >= uvEdgeCount * 8) {
            IntArray(uvEdgeCount * 2) { data.int }
        } else IntArray(0)
        val uvEdgeSelected = if (uvEdgeCount > 0 && data.remaining() >= uvEdgeCount) {
            BooleanArray(uvEdgeCount) { data.get() != 0.toByte() }
        } else BooleanArray(0)
        UvEditorData(
            faceCount = faceCount,
            cornerCount = cornerCount,
            layerCount = layerCount,
            activeLayer = activeLayer,
            seamCount = seamCount,
            islandCount = islandCount,
            hasUV = hasUV,
            texelDensity = texelDensity,
            faceStart = faceStart,
            faceLen = faceLen,
            faceIsland = faceIsland,
            uvs = uvs,
            stretch = stretch,
            overlap = overlap,
            selected = selected,
            uvVerts = uvVerts,
            uvVertSelected = uvVertSelected,
            uvEdgeCount = uvEdgeCount,
            uvEdges = uvEdges,
            uvEdgeSelected = uvEdgeSelected
        )
    } catch (e: Exception) {
        null
    }
}
