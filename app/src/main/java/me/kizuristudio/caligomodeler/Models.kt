package me.kizuristudio.caligomodeler

import org.json.JSONObject

const val TOOL_SELECT = 0
const val TOOL_MOVE = 1
const val TOOL_ROTATE = 2
const val TOOL_SCALE = 3

const val MODE_OBJECT = 0
const val MODE_VERTEX = 1
const val MODE_EDGE = 2
const val MODE_FACE = 3

const val MODIFIER_MIRROR = 0
const val MODIFIER_ARRAY = 1
const val MODIFIER_SUBDIVISION = 2
const val MODIFIER_SOLIDIFY = 3
const val MODIFIER_TRIANGULATE = 4

const val PRIMITIVE_BOX = 0
const val PRIMITIVE_SPHERE = 1
const val PRIMITIVE_CYLINDER = 2
const val PRIMITIVE_CONE = 3
const val PRIMITIVE_TORUS = 4
const val PRIMITIVE_PLANE = 5

const val EXPORT_OBJ = 0
const val EXPORT_STL = 1
const val EXPORT_GLB = 2

val TOOL_NAMES = listOf("Selecionar", "Mover", "Girar", "Escalar")
val MODE_NAMES = listOf("Objeto", "Vértice", "Aresta", "Face")
val AXIS_NAMES = listOf("Livre", "X", "Y", "Z")
val PRIMITIVE_NAMES = listOf("Cubo", "Esfera", "Cilindro", "Cone", "Toro", "Plano")
val MODIFIER_NAMES = listOf("Espelho", "Array", "Subdivisão", "Solidificar", "Triangular")

data class ModifierUi(
    val type: Int,
    val enabled: Boolean,
    val params: FloatArray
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
    val modifiers: List<ModifierUi>
)

data class StatsUi(
    val verts: Int = 0,
    val edges: Int = 0,
    val faces: Int = 0,
    val tris: Int = 0
)

data class SceneUi(
    val name: String = "Sem título",
    val active: Int = -1,
    val mode: Int = MODE_OBJECT,
    val canUndo: Boolean = false,
    val canRedo: Boolean = false,
    val undoLabel: String = "",
    val redoLabel: String = "",
    val selected: Int = 0,
    val revision: Int = 0,
    val objects: List<ObjectUi> = emptyList(),
    val stats: StatsUi = StatsUi()
)

data class RenderPacket(
    val geometryVersion: Int = 0,
    val surfaceVerts: FloatArray = FloatArray(0),
    val surfaceIndices: IntArray = IntArray(0),
    val lines: FloatArray = FloatArray(0),
    val points: FloatArray = FloatArray(0),
    val view: FloatArray = identityMatrix(),
    val proj: FloatArray = identityMatrix(),
    val pivot: FloatArray = floatArrayOf(0f, 0f, 0f, 0f),
    val cameraDistance: Float = 4f,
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
    const val CENTER_HALF = 0.06f
    const val HIT_RADIUS_DP = 18f
    const val CENTER_HIT_DP = 14f
    fun length(cameraDistance: Float): Float = kotlin.math.max(0.12f, cameraDistance * 0.13f)
}

data class ProjectInfo(
    val fileName: String,
    val title: String,
    val modified: Long
)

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
                objects.add(
                    ObjectUi(
                        name = o.optString("name", "Objeto"),
                        colorHex = o.optString("color", "#D9CFBD"),
                        visible = o.optBoolean("visible", true),
                        roughness = o.optDouble("roughness", 0.55).toFloat(),
                        metalness = o.optDouble("metalness", 0.0).toFloat(),
                        verts = o.optInt("verts", 0),
                        faces = o.optInt("faces", 0),
                        pos = pos,
                        rot = rot,
                        scale = scale,
                        shading = o.optInt("shading", 1),
                        modifiers = modifiers
                    )
                )
            }
        }
        val statsJson = root.optJSONObject("stats")
        val stats = StatsUi(
            verts = statsJson?.optInt("verts", 0) ?: 0,
            edges = statsJson?.optInt("edges", 0) ?: 0,
            faces = statsJson?.optInt("faces", 0) ?: 0,
            tris = statsJson?.optInt("tris", 0) ?: 0
        )
        SceneUi(
            name = root.optString("name", "Sem título"),
            active = root.optInt("active", -1),
            mode = root.optInt("mode", MODE_OBJECT),
            canUndo = root.optBoolean("canUndo", false),
            canRedo = root.optBoolean("canRedo", false),
            undoLabel = root.optString("undoLabel", ""),
            redoLabel = root.optString("redoLabel", ""),
            selected = root.optInt("selected", 0),
            revision = root.optInt("revision", 0),
            objects = objects,
            stats = stats
        )
    } catch (e: Exception) {
        SceneUi()
    }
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
