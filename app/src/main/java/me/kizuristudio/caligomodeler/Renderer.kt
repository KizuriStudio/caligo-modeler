package me.kizuristudio.caligomodeler

import android.opengl.GLES30
import android.opengl.GLSurfaceView
import java.nio.ByteBuffer
import java.nio.ByteOrder
import javax.microedition.khronos.egl.EGLConfig
import javax.microedition.khronos.opengles.GL10
import kotlin.math.abs
import kotlin.math.cos
import kotlin.math.max
import kotlin.math.sin
import kotlin.math.sqrt

class CaligoRenderer(
    private val density: Float,
    private val stateProvider: () -> RenderPacket,
    private val onSurfaceResized: (Int, Int) -> Unit
) : GLSurfaceView.Renderer {

    private var surfaceProgram = 0
    private var lineProgram = 0
    private var pointProgram = 0

    private var uSurfaceViewProj = 0
    private var uSurfaceCamPos = 0
    private var uLineViewProj = 0
    private var uPointViewProj = 0
    private var uPointScale = 0

    private var surfaceVbo = 0
    private var surfaceIbo = 0
    private var surfaceIndexCount = 0
    private var lineVbo = 0
    private var lineVertexCount = 0
    private var pointVbo = 0
    private var pointVertexCount = 0
    private var gridVbo = 0
    private var gridVertexCount = 0
    private var gizmoVbo = 0

    private var uploadedGeometry = -1
    private var viewportWidth = 1
    private var viewportHeight = 1

    private val gizmoScratch = FloatArray(8192)
    private var gizmoCount = 0

    companion object {
        private const val SURFACE_VERTEX_SHADER = """#version 300 es
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec3 aColor;
layout(location = 3) in float aRough;
layout(location = 4) in float aMetal;
uniform mat4 uViewProj;
out vec3 vPos;
out vec3 vNormal;
out vec3 vColor;
out float vRough;
out float vMetal;
void main() {
  vPos = aPos;
  vNormal = aNormal;
  vColor = aColor;
  vRough = aRough;
  vMetal = aMetal;
  gl_Position = uViewProj * vec4(aPos, 1.0);
}
"""

        private const val SURFACE_FRAGMENT_SHADER = """#version 300 es
precision highp float;
in vec3 vPos;
in vec3 vNormal;
in vec3 vColor;
in float vRough;
in float vMetal;
uniform vec3 uCamPos;
out vec4 fragColor;

vec3 shade(vec3 n, vec3 v, vec3 l, vec3 lightColor, float rough, float metal, vec3 base) {
  float ndl = max(dot(n, l), 0.0);
  vec3 h = normalize(v + l);
  float ndh = max(dot(n, h), 0.0);
  float shininess = mix(200.0, 8.0, rough * rough);
  float specStrength = mix(0.22, 1.8, metal);
  float spec = pow(ndh, shininess) * specStrength * (1.0 - rough * 0.72);
  vec3 diffuse = base * (1.0 - metal * 0.62);
  vec3 specColor = mix(vec3(1.0), base, metal);
  return (diffuse * ndl + specColor * spec * ndl) * lightColor;
}

void main() {
  vec3 n = normalize(vNormal);
  if (!gl_FrontFacing) n = -n;
  vec3 v = normalize(uCamPos - vPos);
  vec3 base = vColor;
  vec3 color = vec3(0.0);
  color += shade(n, v, normalize(vec3(0.55, 0.85, 0.45)), vec3(1.06, 0.99, 0.88), vRough, vMetal, base);
  color += shade(n, v, normalize(vec3(-0.65, 0.35, -0.55)), vec3(0.36, 0.41, 0.52), vRough, vMetal, base);
  color += shade(n, v, normalize(vec3(-0.25, -0.65, 0.6)), vec3(0.24, 0.20, 0.17), vRough, vMetal, base);
  float hemi = n.y * 0.5 + 0.5;
  vec3 ambient = mix(vec3(0.13, 0.12, 0.105), vec3(0.24, 0.225, 0.20), hemi) * base;
  color += ambient * mix(1.0, 0.62, vMetal);
  float rim = pow(1.0 - max(dot(n, v), 0.0), 3.0);
  color += rim * vec3(0.10, 0.09, 0.08);
  color = color / (color + vec3(0.82));
  color = pow(max(color, 0.0), vec3(1.0 / 2.2));
  fragColor = vec4(color, 1.0);
}
"""

        private const val LINE_VERTEX_SHADER = """#version 300 es
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec4 aColor;
uniform mat4 uViewProj;
out vec4 vColor;
void main() {
  gl_Position = uViewProj * vec4(aPos, 1.0);
  vColor = aColor;
}
"""

        private const val LINE_FRAGMENT_SHADER = """#version 300 es
precision highp float;
in vec4 vColor;
out vec4 fragColor;
void main() {
  fragColor = vColor;
}
"""

        private const val POINT_VERTEX_SHADER = """#version 300 es
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec4 aColor;
layout(location = 2) in float aSize;
uniform mat4 uViewProj;
uniform float uPointScale;
out vec4 vColor;
void main() {
  gl_Position = uViewProj * vec4(aPos, 1.0);
  gl_PointSize = max(3.0, aSize * uPointScale);
  vColor = aColor;
}
"""

        private const val POINT_FRAGMENT_SHADER = """#version 300 es
precision highp float;
in vec4 vColor;
out vec4 fragColor;
void main() {
  vec2 c = gl_PointCoord - vec2(0.5);
  float d = length(c);
  if (d > 0.5) discard;
  vec3 inner = mix(vec3(0.07, 0.06, 0.05), vColor.rgb, smoothstep(0.46, 0.30, d));
  float alpha = smoothstep(0.5, 0.42, d) * vColor.a;
  fragColor = vec4(inner, alpha);
}
"""
    }

    override fun onSurfaceCreated(gl: GL10?, config: EGLConfig?) {
        GLES30.glClearColor(0.098f, 0.088f, 0.074f, 1.0f)
        GLES30.glDisable(GLES30.GL_CULL_FACE)
        GLES30.glEnable(GLES30.GL_DEPTH_TEST)
        GLES30.glDepthFunc(GLES30.GL_LEQUAL)
        GLES30.glEnable(GLES30.GL_BLEND)
        GLES30.glBlendFunc(GLES30.GL_SRC_ALPHA, GLES30.GL_ONE_MINUS_SRC_ALPHA)

        surfaceProgram = createProgram(SURFACE_VERTEX_SHADER, SURFACE_FRAGMENT_SHADER)
        lineProgram = createProgram(LINE_VERTEX_SHADER, LINE_FRAGMENT_SHADER)
        pointProgram = createProgram(POINT_VERTEX_SHADER, POINT_FRAGMENT_SHADER)
        uSurfaceViewProj = GLES30.glGetUniformLocation(surfaceProgram, "uViewProj")
        uSurfaceCamPos = GLES30.glGetUniformLocation(surfaceProgram, "uCamPos")
        uLineViewProj = GLES30.glGetUniformLocation(lineProgram, "uViewProj")
        uPointViewProj = GLES30.glGetUniformLocation(pointProgram, "uViewProj")
        uPointScale = GLES30.glGetUniformLocation(pointProgram, "uPointScale")

        val ids = IntArray(6)
        GLES30.glGenBuffers(6, ids, 0)
        surfaceVbo = ids[0]
        surfaceIbo = ids[1]
        lineVbo = ids[2]
        pointVbo = ids[3]
        gridVbo = ids[4]
        gizmoVbo = ids[5]
        surfaceIndexCount = 0
        lineVertexCount = 0
        pointVertexCount = 0
        gizmoCount = 0
        uploadedGeometry = -1

        val grid = buildGrid()
        gridVertexCount = grid.size / 7
        GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, gridVbo)
        GLES30.glBufferData(
            GLES30.GL_ARRAY_BUFFER,
            grid.size * 4,
            floatBuffer(grid),
            GLES30.GL_STATIC_DRAW
        )
        GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, 0)
    }

    override fun onSurfaceChanged(gl: GL10?, width: Int, height: Int) {
        viewportWidth = max(1, width)
        viewportHeight = max(1, height)
        GLES30.glViewport(0, 0, viewportWidth, viewportHeight)
        onSurfaceResized(viewportWidth, viewportHeight)
    }

    override fun onDrawFrame(gl: GL10?) {
        val packet = stateProvider()
        if (packet.geometryVersion != uploadedGeometry) {
            uploadGeometry(packet)
            uploadedGeometry = packet.geometryVersion
        }

        GLES30.glViewport(0, 0, viewportWidth, viewportHeight)
        GLES30.glClearColor(0.098f, 0.088f, 0.074f, 1.0f)
        GLES30.glClear(GLES30.GL_COLOR_BUFFER_BIT or GLES30.GL_DEPTH_BUFFER_BIT)
        GLES30.glEnable(GLES30.GL_DEPTH_TEST)
        GLES30.glDepthMask(true)
        GLES30.glDisable(GLES30.GL_CULL_FACE)

        val viewProj = multiply(packet.proj, packet.view)
        val eye = eyeFromView(packet.view)

        // Grid on the ground plane.
        if (gridVertexCount > 0) {
            GLES30.glUseProgram(lineProgram)
            GLES30.glUniformMatrix4fv(uLineViewProj, 1, false, viewProj, 0)
            GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, gridVbo)
            enableLineAttribs()
            GLES30.glDrawArrays(GLES30.GL_LINES, 0, gridVertexCount)
        }

        // Shaded surfaces.
        if (surfaceIndexCount > 0) {
            GLES30.glEnable(GLES30.GL_POLYGON_OFFSET_FILL)
            GLES30.glPolygonOffset(1.0f, 1.0f)
            GLES30.glUseProgram(surfaceProgram)
            GLES30.glUniformMatrix4fv(uSurfaceViewProj, 1, false, viewProj, 0)
            GLES30.glUniform3f(uSurfaceCamPos, eye[0], eye[1], eye[2])
            GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, surfaceVbo)
            GLES30.glBindBuffer(GLES30.GL_ELEMENT_ARRAY_BUFFER, surfaceIbo)
            enableSurfaceAttribs()
            GLES30.glDrawElements(GLES30.GL_TRIANGLES, surfaceIndexCount, GLES30.GL_UNSIGNED_INT, 0)
            disableAttrib(3)
            disableAttrib(4)
            GLES30.glBindBuffer(GLES30.GL_ELEMENT_ARRAY_BUFFER, 0)
            GLES30.glDisable(GLES30.GL_POLYGON_OFFSET_FILL)
        }

        // Wireframe and selection overlays.
        if (lineVertexCount > 0) {
            GLES30.glUseProgram(lineProgram)
            GLES30.glUniformMatrix4fv(uLineViewProj, 1, false, viewProj, 0)
            GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, lineVbo)
            enableLineAttribs()
            GLES30.glDrawArrays(GLES30.GL_LINES, 0, lineVertexCount)
        }

        // Vertex dots.
        if (pointVertexCount > 0) {
            GLES30.glUseProgram(pointProgram)
            GLES30.glUniformMatrix4fv(uPointViewProj, 1, false, viewProj, 0)
            GLES30.glUniform1f(uPointScale, density * 0.9f)
            GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, pointVbo)
            enablePointAttribs()
            GLES30.glDrawArrays(GLES30.GL_POINTS, 0, pointVertexCount)
            disableAttrib(2)
        }

        // Gizmo overlay, always on top.
        buildGizmo(packet)
        if (gizmoCount > 0) {
            GLES30.glDisable(GLES30.GL_DEPTH_TEST)
            GLES30.glUseProgram(lineProgram)
            GLES30.glUniformMatrix4fv(uLineViewProj, 1, false, viewProj, 0)
            GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, gizmoVbo)
            GLES30.glBufferData(
                GLES30.GL_ARRAY_BUFFER,
                gizmoCount * 4,
                floatBuffer(gizmoScratch, gizmoCount),
                GLES30.GL_DYNAMIC_DRAW
            )
            enableLineAttribs()
            GLES30.glDrawArrays(GLES30.GL_LINES, 0, gizmoCount / 7)
            GLES30.glEnable(GLES30.GL_DEPTH_TEST)
        }
        GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, 0)
    }

    // ---- Geometry upload ---------------------------------------------------

    private fun uploadGeometry(packet: RenderPacket) {
        surfaceIndexCount = 0
        lineVertexCount = 0
        pointVertexCount = 0

        if (packet.surfaceVerts.isNotEmpty() && packet.surfaceIndices.isNotEmpty()) {
            GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, surfaceVbo)
            GLES30.glBufferData(
                GLES30.GL_ARRAY_BUFFER,
                packet.surfaceVerts.size * 4,
                floatBuffer(packet.surfaceVerts),
                GLES30.GL_STATIC_DRAW
            )
            GLES30.glBindBuffer(GLES30.GL_ELEMENT_ARRAY_BUFFER, surfaceIbo)
            GLES30.glBufferData(
                GLES30.GL_ELEMENT_ARRAY_BUFFER,
                packet.surfaceIndices.size * 4,
                intBuffer(packet.surfaceIndices),
                GLES30.GL_STATIC_DRAW
            )
            surfaceIndexCount = packet.surfaceIndices.size
        }
        if (packet.lines.isNotEmpty()) {
            GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, lineVbo)
            GLES30.glBufferData(
                GLES30.GL_ARRAY_BUFFER,
                packet.lines.size * 4,
                floatBuffer(packet.lines),
                GLES30.GL_DYNAMIC_DRAW
            )
            lineVertexCount = packet.lines.size / 7
        }
        if (packet.points.isNotEmpty()) {
            GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, pointVbo)
            GLES30.glBufferData(
                GLES30.GL_ARRAY_BUFFER,
                packet.points.size * 4,
                floatBuffer(packet.points),
                GLES30.GL_DYNAMIC_DRAW
            )
            pointVertexCount = packet.points.size / 8
        }
        GLES30.glBindBuffer(GLES30.GL_ELEMENT_ARRAY_BUFFER, 0)
        GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, 0)
    }

    // ---- Vertex attributes -------------------------------------------------

    private fun enableSurfaceAttribs() {
        val stride = 11 * 4
        GLES30.glEnableVertexAttribArray(0)
        GLES30.glVertexAttribPointer(0, 3, GLES30.GL_FLOAT, false, stride, 0)
        GLES30.glEnableVertexAttribArray(1)
        GLES30.glVertexAttribPointer(1, 3, GLES30.GL_FLOAT, false, stride, 3 * 4)
        GLES30.glEnableVertexAttribArray(2)
        GLES30.glVertexAttribPointer(2, 3, GLES30.GL_FLOAT, false, stride, 6 * 4)
        GLES30.glEnableVertexAttribArray(3)
        GLES30.glVertexAttribPointer(3, 1, GLES30.GL_FLOAT, false, stride, 9 * 4)
        GLES30.glEnableVertexAttribArray(4)
        GLES30.glVertexAttribPointer(4, 1, GLES30.GL_FLOAT, false, stride, 10 * 4)
    }

    private fun enableLineAttribs() {
        disableAttrib(2)
        disableAttrib(3)
        disableAttrib(4)
        val stride = 7 * 4
        GLES30.glEnableVertexAttribArray(0)
        GLES30.glVertexAttribPointer(0, 3, GLES30.GL_FLOAT, false, stride, 0)
        GLES30.glEnableVertexAttribArray(1)
        GLES30.glVertexAttribPointer(1, 4, GLES30.GL_FLOAT, false, stride, 3 * 4)
    }

    private fun enablePointAttribs() {
        disableAttrib(3)
        disableAttrib(4)
        val stride = 8 * 4
        GLES30.glEnableVertexAttribArray(0)
        GLES30.glVertexAttribPointer(0, 3, GLES30.GL_FLOAT, false, stride, 0)
        GLES30.glEnableVertexAttribArray(1)
        GLES30.glVertexAttribPointer(1, 4, GLES30.GL_FLOAT, false, stride, 3 * 4)
        GLES30.glEnableVertexAttribArray(2)
        GLES30.glVertexAttribPointer(2, 1, GLES30.GL_FLOAT, false, stride, 7 * 4)
    }

    private fun disableAttrib(index: Int) {
        GLES30.glDisableVertexAttribArray(index)
    }

    // ---- Grid --------------------------------------------------------------

    private fun buildGrid(): FloatArray {
        val values = ArrayList<Float>(256 * 7)
        fun addLine(
            x0: Float, y0: Float, z0: Float,
            x1: Float, y1: Float, z1: Float,
            r: Float, g: Float, b: Float, a: Float
        ) {
            values.add(x0); values.add(y0); values.add(z0)
            values.add(r); values.add(g); values.add(b); values.add(a)
            values.add(x1); values.add(y1); values.add(z1)
            values.add(r); values.add(g); values.add(b); values.add(a)
        }
        val extent = 12
        for (i in -extent..extent) {
            if (i == 0) continue
            val major = i % 5 == 0
            val alpha = if (major) 0.15f else 0.06f
            val r = if (major) 0.86f else 0.70f
            val g = if (major) 0.80f else 0.66f
            val b = if (major) 0.70f else 0.58f
            addLine(i.toFloat(), 0f, -extent.toFloat(), i.toFloat(), 0f, extent.toFloat(), r, g, b, alpha)
            addLine(-extent.toFloat(), 0f, i.toFloat(), extent.toFloat(), 0f, i.toFloat(), r, g, b, alpha)
        }
        addLine(-extent.toFloat(), 0.002f, 0f, extent.toFloat(), 0.002f, 0f, 1.0f, 0.42f, 0.24f, 0.45f)
        addLine(0f, 0.002f, -extent.toFloat(), 0f, 0.002f, extent.toFloat(), 0.38f, 0.56f, 0.96f, 0.45f)
        return values.toFloatArray()
    }

    // ---- Gizmo -------------------------------------------------------------

    private fun gLine(
        x0: Float, y0: Float, z0: Float,
        x1: Float, y1: Float, z1: Float,
        c: FloatArray
    ) {
        if (gizmoCount + 14 > gizmoScratch.size) return
        gizmoScratch[gizmoCount++] = x0
        gizmoScratch[gizmoCount++] = y0
        gizmoScratch[gizmoCount++] = z0
        gizmoScratch[gizmoCount++] = c[0]
        gizmoScratch[gizmoCount++] = c[1]
        gizmoScratch[gizmoCount++] = c[2]
        gizmoScratch[gizmoCount++] = c[3]
        gizmoScratch[gizmoCount++] = x1
        gizmoScratch[gizmoCount++] = y1
        gizmoScratch[gizmoCount++] = z1
        gizmoScratch[gizmoCount++] = c[0]
        gizmoScratch[gizmoCount++] = c[1]
        gizmoScratch[gizmoCount++] = c[2]
        gizmoScratch[gizmoCount++] = c[3]
    }

    private fun buildGizmo(packet: RenderPacket) {
        gizmoCount = 0
        if (packet.tool == TOOL_SELECT) return
        if (packet.pivot[3] < 0.5f) return
        val px = packet.pivot[0]
        val py = packet.pivot[1]
        val pz = packet.pivot[2]
        val length = max(0.14f, packet.cameraDistance * 0.16f)

        val v = packet.view
        val fwd = normalize(floatArrayOf(-v[2], -v[6], -v[10]))

        val gold = floatArrayOf(0.93f, 0.78f, 0.42f, 1f)
        val paper = floatArrayOf(0.95f, 0.92f, 0.85f, 1f)
        val axisColors = arrayOf(
            floatArrayOf(1.0f, 0.36f, 0.19f, 1f),
            floatArrayOf(0.29f, 0.71f, 0.57f, 1f),
            floatArrayOf(0.40f, 0.58f, 0.96f, 1f)
        )
        val axes = arrayOf(
            floatArrayOf(1f, 0f, 0f),
            floatArrayOf(0f, 1f, 0f),
            floatArrayOf(0f, 0f, 1f)
        )

        for (i in 0..2) {
            val ax = i + 1
            val color = if (packet.axis == ax) gold else axisColors[i]
            val dir = axes[i]
            val tx = px + dir[0] * length
            val ty = py + dir[1] * length
            val tz = pz + dir[2] * length

            when (packet.tool) {
                TOOL_MOVE -> {
                    gLine(px, py, pz, tx, ty, tz, color)
                    val perp = normalize(cross(dir, fwd))
                    val wingLen = length * 0.22f
                    val wingW = length * 0.08f
                    val bx = tx - dir[0] * wingLen
                    val by = ty - dir[1] * wingLen
                    val bz = tz - dir[2] * wingLen
                    gLine(tx, ty, tz, bx + perp[0] * wingW, by + perp[1] * wingW, bz + perp[2] * wingW, color)
                    gLine(tx, ty, tz, bx - perp[0] * wingW, by - perp[1] * wingW, bz - perp[2] * wingW, color)
                }
                TOOL_ROTATE -> {
                    val radius = length * 0.82f
                    val helper = if (abs(dir[1]) < 0.9f) floatArrayOf(0f, 1f, 0f) else floatArrayOf(1f, 0f, 0f)
                    val u = normalize(cross(dir, helper))
                    val w = cross(dir, u)
                    val segments = 44
                    var prevX = 0f
                    var prevY = 0f
                    var prevZ = 0f
                    for (s in 0..segments) {
                        val ang = (s.toFloat() / segments.toFloat()) * 2f * Math.PI.toFloat()
                        val ca = cos(ang) * radius
                        val sa = sin(ang) * radius
                        val x = px + u[0] * ca + w[0] * sa
                        val y = py + u[1] * ca + w[1] * sa
                        val z = pz + u[2] * ca + w[2] * sa
                        if (s > 0) gLine(prevX, prevY, prevZ, x, y, z, color)
                        prevX = x; prevY = y; prevZ = z
                    }
                }
                TOOL_SCALE -> {
                    val ex = px + dir[0] * length * 0.86f
                    val ey = py + dir[1] * length * 0.86f
                    val ez = pz + dir[2] * length * 0.86f
                    gLine(px, py, pz, ex, ey, ez, color)
                    drawWireCube(ex, ey, ez, length * 0.075f, color)
                }
            }
        }

        // Center handle.
        val centerColor = if (packet.axis == 0) gold else paper
        if (packet.tool == TOOL_ROTATE) {
            val radius = length * 0.15f
            val helper = if (abs(fwd[1]) < 0.9f) floatArrayOf(0f, 1f, 0f) else floatArrayOf(1f, 0f, 0f)
            val u = normalize(cross(fwd, helper))
            val w = cross(fwd, u)
            var prevX = 0f; var prevY = 0f; var prevZ = 0f
            for (s in 0..28) {
                val ang = (s.toFloat() / 28f) * 2f * Math.PI.toFloat()
                val x = px + u[0] * cos(ang) * radius + w[0] * sin(ang) * radius
                val y = py + u[1] * cos(ang) * radius + w[1] * sin(ang) * radius
                val z = pz + u[2] * cos(ang) * radius + w[2] * sin(ang) * radius
                if (s > 0) gLine(prevX, prevY, prevZ, x, y, z, centerColor)
                prevX = x; prevY = y; prevZ = z
            }
        } else {
            drawWireCube(px, py, pz, length * 0.075f, centerColor)
        }
    }

    private fun drawWireCube(cx: Float, cy: Float, cz: Float, half: Float, color: FloatArray) {
        val corners = Array(8) { idx ->
            val sx = if ((idx and 1) != 0) half else -half
            val sy = if ((idx and 2) != 0) half else -half
            val sz = if ((idx and 4) != 0) half else -half
            floatArrayOf(cx + sx, cy + sy, cz + sz)
        }
        val edges = arrayOf(
            intArrayOf(0, 1), intArrayOf(2, 3), intArrayOf(4, 5), intArrayOf(6, 7),
            intArrayOf(0, 2), intArrayOf(1, 3), intArrayOf(4, 6), intArrayOf(5, 7),
            intArrayOf(0, 4), intArrayOf(1, 5), intArrayOf(2, 6), intArrayOf(3, 7)
        )
        for (e in edges) {
            val a = corners[e[0]]
            val b = corners[e[1]]
            gLine(a[0], a[1], a[2], b[0], b[1], b[2], color)
        }
    }

    // ---- Math helpers ------------------------------------------------------

    private fun multiply(a: FloatArray, b: FloatArray): FloatArray {
        val r = FloatArray(16)
        for (c in 0..3) {
            for (row in 0..3) {
                var sum = 0f
                for (k in 0..3) sum += a[k * 4 + row] * b[c * 4 + k]
                r[c * 4 + row] = sum
            }
        }
        return r
    }

    private fun eyeFromView(m: FloatArray): FloatArray {
        return floatArrayOf(
            m[12] * m[0] + m[13] * m[1] - m[14] * m[2],
            m[12] * m[4] + m[13] * m[5] - m[14] * m[6],
            m[12] * m[8] + m[13] * m[9] - m[14] * m[10]
        )
    }

    private fun cross(a: FloatArray, b: FloatArray): FloatArray {
        return floatArrayOf(
            a[1] * b[2] - a[2] * b[1],
            a[2] * b[0] - a[0] * b[2],
            a[0] * b[1] - a[1] * b[0]
        )
    }

    private fun normalize(a: FloatArray): FloatArray {
        val length = sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2])
        if (length < 1.0e-6f) return floatArrayOf(0f, 0f, 0f)
        return floatArrayOf(a[0] / length, a[1] / length, a[2] / length)
    }

    private fun floatBuffer(data: FloatArray, count: Int = data.size) =
        ByteBuffer.allocateDirect(count * 4).order(ByteOrder.nativeOrder()).asFloatBuffer().apply {
            put(data, 0, count)
            position(0)
        }

    private fun intBuffer(data: IntArray): java.nio.IntBuffer =
        ByteBuffer.allocateDirect(data.size * 4).order(ByteOrder.nativeOrder()).asIntBuffer().apply {
            put(data)
            position(0)
        }

    // ---- Shader compilation ------------------------------------------------

    private fun compileShader(type: Int, source: String): Int {
        val shader = GLES30.glCreateShader(type)
        GLES30.glShaderSource(shader, source)
        GLES30.glCompileShader(shader)
        val status = IntArray(1)
        GLES30.glGetShaderiv(shader, GLES30.GL_COMPILE_STATUS, status, 0)
        if (status[0] == 0) {
            val log = GLES30.glGetShaderInfoLog(shader)
            GLES30.glDeleteShader(shader)
            throw RuntimeException("Falha ao compilar shader: $log")
        }
        return shader
    }

    private fun createProgram(vertexSource: String, fragmentSource: String): Int {
        val vs = compileShader(GLES30.GL_VERTEX_SHADER, vertexSource)
        val fs = compileShader(GLES30.GL_FRAGMENT_SHADER, fragmentSource)
        val program = GLES30.glCreateProgram()
        GLES30.glAttachShader(program, vs)
        GLES30.glAttachShader(program, fs)
        GLES30.glLinkProgram(program)
        val status = IntArray(1)
        GLES30.glGetProgramiv(program, GLES30.GL_LINK_STATUS, status, 0)
        GLES30.glDeleteShader(vs)
        GLES30.glDeleteShader(fs)
        if (status[0] == 0) {
            val log = GLES30.glGetProgramInfoLog(program)
            GLES30.glDeleteProgram(program)
            throw RuntimeException("Falha ao linkar programa: $log")
        }
        return program
    }
}
