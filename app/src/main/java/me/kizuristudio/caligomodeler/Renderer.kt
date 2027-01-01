package me.kizuristudio.caligomodeler

import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.opengl.GLES30
import android.opengl.GLUtils
import android.opengl.GLSurfaceView
import android.os.Handler
import android.os.Looper
import java.nio.ByteBuffer
import java.nio.ByteOrder
import javax.microedition.khronos.egl.EGLConfig
import javax.microedition.khronos.opengles.GL10
import kotlin.math.abs
import kotlin.math.cos
import kotlin.math.max
import kotlin.math.sin
import kotlin.math.sqrt

data class ExportRequest(
    val width: Int,
    val height: Int,
    val transparent: Boolean,
    val view: FloatArray? = null,
    val proj: FloatArray? = null
)

private val IDENTITY_NORMAL = floatArrayOf(1f, 0f, 0f, 0f, 1f, 0f, 0f, 0f, 1f)

class CaligoRenderer(
    private val density: Float,
    private val stateProvider: () -> RenderPacket,
    private val onSurfaceResized: (Int, Int) -> Unit
) : GLSurfaceView.Renderer {

    private var bgProgram = 0
    private var surfaceProgram = 0
    private var lineProgram = 0
    private var pointProgram = 0

    private var uBgTop = 0
    private var uBgBottom = 0
    private var uSurfaceViewProj = 0
    private var uSurfaceModel = 0
    private var uSurfaceNormalModel = 0
    private var uSurfaceCamPos = 0
    private var uSurfaceBaseTex = 0
    private var uSurfaceNormalTex = 0
    private var uSurfaceOccTex = 0
    private var uSurfaceMrTex = 0
    private var uSurfaceHasBase = 0
    private var uSurfaceHasNormal = 0
    private var uSurfaceHasOcc = 0
    private var uSurfaceHasMr = 0
    private var uSurfaceUnlit = 0
    private var uSurfaceMapMode = 0
    private var uSurfaceScaleU = 0
    private var uSurfaceScaleV = 0
    private var uSurfaceOffsetU = 0
    private var uSurfaceOffsetV = 0
    private var uSurfaceRotation = 0
    private var uSurfaceNormalStrength = 0
    private var uSurfaceOccStrength = 0
    private var uSurfaceViewMode = 0
    private var uLineViewProj = 0
    private var uPointViewProj = 0
    private var uPointScale = 0
    private var uLightCount = 0
    private val uLightType = IntArray(8)
    private val uLightPos = IntArray(8)
    private val uLightDir = IntArray(8)
    private val uLightColor = IntArray(8)
    private val uLightParams = IntArray(8)

    @Volatile
    private var exportRequest: ExportRequest? = null

    @Volatile
    var onExportFinished: ((Bitmap?, String?) -> Unit)? = null

    var onRenderRequested: (() -> Unit)? = null

    private var surfaceVbo = 0
    private var surfaceIbo = 0
    private var surfaceIndexCount = 0
    private var groupOffsets = IntArray(0)
    private var groupCounts = IntArray(0)
    private var groupBaseImages = IntArray(0)
    private var groupNormalImages = IntArray(0)
    private var groupOccImages = IntArray(0)
    private var groupMrImages = IntArray(0)
    private var groupObjects = IntArray(0)
    private var groupMapModes = IntArray(0)
    private var groupUnlit = IntArray(0)
    private var groupScaleU = FloatArray(0)
    private var groupScaleV = FloatArray(0)
    private var groupOffsetU = FloatArray(0)
    private var groupOffsetV = FloatArray(0)
    private var groupRotation = FloatArray(0)
    private var groupNormalStrength = FloatArray(0)
    private var groupOccStrength = FloatArray(0)
    private val textureIds = HashMap<Int, Int>()
    private var lineVbo = 0
    private var lineVertexCount = 0
    private var pointVbo = 0
    private var pointVertexCount = 0
    private var gridVbo = 0
    private var gridVertexCount = 0
    private var gizmoVbo = 0
    private var overlayVbo = 0
    private var boneVbo = 0
    private var boneVertexCount = 0
    private var overlayVertexCount = 0

    private var uploadedGeometry = -1
    private var uploadedOverlayVersion = -1
    private var uploadedSculptVersion = -1
    private var uploadedImageVersion = -1L
    private var viewportWidth = 1
    private var viewportHeight = 1

    private val gizmoScratch = FloatArray(48000)
    private var gizmoCount = 0

    companion object {
        private const val BG_VERTEX_SHADER = """#version 300 es
out vec2 vUv;
void main() {
  vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
  vUv = p;
  gl_Position = vec4(p * 2.0 - 1.0, 0.999, 1.0);
}
"""

        private const val BG_FRAGMENT_SHADER = """#version 300 es
precision highp float;
in vec2 vUv;
uniform vec3 uTop;
uniform vec3 uBottom;
out vec4 fragColor;
void main() {
  float t = clamp(vUv.y, 0.0, 1.0);
  fragColor = vec4(mix(uBottom, uTop, t), 1.0);
}
"""

        private const val SURFACE_VERTEX_SHADER = """#version 300 es
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec4 aColor;
layout(location = 3) in vec2 aUv;
layout(location = 4) in float aRough;
layout(location = 5) in float aMetal;
layout(location = 6) in vec3 aEmissive;
uniform mat4 uViewProj;
uniform mat4 uModel;
uniform mat3 uNormalModel;
out vec3 vPos;
out vec3 vLocalPos;
out vec3 vNormal;
out vec3 vLocalNormal;
out vec4 vColor;
out vec2 vUv;
out float vRough;
out float vMetal;
out vec3 vEmissive;
void main() {
  vec4 world = uModel * vec4(aPos, 1.0);
  vPos = world.xyz;
  vLocalPos = aPos;
  vLocalNormal = aNormal;
  vNormal = uNormalModel * aNormal;
  vColor = aColor;
  vUv = aUv;
  vRough = aRough;
  vMetal = aMetal;
  vEmissive = aEmissive;
  gl_Position = uViewProj * world;
}
"""

        private const val SURFACE_FRAGMENT_SHADER = """#version 300 es
precision highp float;
in vec3 vPos;
in vec3 vLocalPos;
in vec3 vNormal;
in vec3 vLocalNormal;
in vec4 vColor;
in vec2 vUv;
in float vRough;
in float vMetal;
in vec3 vEmissive;
uniform vec3 uCamPos;
uniform int uLightCount;
uniform int uLightType[8];
uniform vec3 uLightPos[8];
uniform vec3 uLightDir[8];
uniform vec3 uLightColor[8];
uniform vec3 uLightParams[8];
uniform sampler2D uBaseTex;
uniform sampler2D uNormalTex;
uniform sampler2D uOccTex;
uniform sampler2D uMrTex;
uniform int uHasBase;
uniform int uHasNormal;
uniform int uHasOcc;
uniform int uHasMr;
uniform int uUnlit;
uniform int uMapMode;
uniform int uViewMode;
uniform float uScaleU;
uniform float uScaleV;
uniform float uOffsetU;
uniform float uOffsetV;
uniform float uRotation;
uniform float uNormalStrength;
uniform float uOccStrength;
out vec4 fragColor;

vec2 mappedUv(vec3 p, vec3 n) {
  vec2 uv = vUv;
  if (uMapMode == 1) {
    vec3 an = abs(n);
    if (an.y >= an.x && an.y >= an.z) uv = p.xz;
    else if (an.x >= an.z) uv = p.zy;
    else uv = p.xy;
  } else if (uMapMode == 2) {
    vec3 d = normalize(p);
    uv = vec2(atan(d.z, d.x) / 6.2831853 + 0.5, asin(clamp(d.y, -1.0, 1.0)) / 3.14159265 + 0.5);
  } else if (uMapMode == 3) {
    uv = vec2(atan(p.z, p.x) / 6.2831853 + 0.5, p.y);
  } else if (uMapMode == 4) {
    uv = vec2(p.x, p.z) * 0.5 + 0.5;
  }
  uv *= vec2(uScaleU, uScaleV);
  float c = cos(uRotation);
  float s = sin(uRotation);
  uv = mat2(c, -s, s, c) * uv;
  return uv + vec2(uOffsetU, uOffsetV);
}

vec3 perturbNormal(vec3 N, vec3 p, vec2 uv, vec3 mapN) {
  vec3 dp1 = dFdx(p);
  vec3 dp2 = dFdy(p);
  vec2 duv1 = dFdx(uv);
  vec2 duv2 = dFdy(uv);
  vec3 dp2perp = cross(dp2, N);
  vec3 dp1perp = cross(N, dp1);
  vec3 T = dp2perp * duv1.x + dp1perp * duv2.x;
  vec3 B = dp2perp * duv1.y + dp1perp * duv2.y;
  float invmax = inversesqrt(max(dot(T, T), dot(B, B)) + 1.0e-8);
  mat3 tbn = mat3(T * invmax, B * invmax, N);
  return normalize(tbn * mapN);
}

vec3 shade(vec3 n, vec3 v, vec3 l, vec3 lightColor, float rough, float metal, vec3 base) {
  float ndl = max(dot(n, l), 0.0);
  vec3 h = normalize(v + l);
  float ndh = max(dot(n, h), 0.0);
  float shininess = mix(180.0, 10.0, rough * rough);
  float specStrength = mix(0.14, 1.5, metal);
  float spec = pow(ndh, shininess) * specStrength * (1.0 - rough * 0.75);
  vec3 diffuse = base * (1.0 - metal * 0.6);
  vec3 specColor = mix(vec3(1.0), base, metal);
  return (diffuse * ndl + specColor * spec * ndl) * lightColor;
}

void main() {
  vec3 n = normalize(vNormal);
  if (!gl_FrontFacing) n = -n;
  vec3 v = normalize(uCamPos - vPos);
  vec2 uv = mappedUv(vLocalPos, normalize(vLocalNormal));
  float mode = float(uViewMode);
  vec3 base = vColor.rgb;
  float texAlpha = 1.0;
  if (mode > 0.5 && uHasBase == 1) {
    vec4 tex = texture(uBaseTex, uv);
    base *= tex.rgb;
    texAlpha = tex.a;
  }
  float rough = vRough;
  float metal = vMetal;
  if (mode > 0.5 && uHasMr == 1) {
    vec3 mr = texture(uMrTex, uv).rgb;
    rough = clamp(rough * mr.g, 0.03, 1.0);
    metal = clamp(metal * mr.b, 0.0, 1.0);
  }
  float ao = 1.0;
  if (mode > 0.5 && uHasOcc == 1) {
    ao = mix(1.0, texture(uOccTex, uv).r, clamp(uOccStrength, 0.0, 1.0));
  }
  if (mode > 0.5 && uHasNormal == 1) {
    vec3 mapN = texture(uNormalTex, uv).xyz * 2.0 - 1.0;
    mapN.xy *= uNormalStrength;
    n = perturbNormal(n, vPos, uv, normalize(mapN));
  }
  vec3 color;
  if (uUnlit == 1) {
    color = base * ao;
  } else {
    color = vec3(0.0);
    for (int i = 0; i < 8; i++) {
      if (i >= uLightCount) break;
      vec3 l;
      float att = 1.0;
      if (uLightType[i] == 1) {
        l = normalize(-uLightDir[i]);
      } else {
        vec3 toLight = uLightPos[i] - vPos;
        float d = length(toLight);
        l = toLight / max(d, 0.0001);
        float falloff = clamp(1.0 - d / max(uLightParams[i].x, 0.01), 0.0, 1.0);
        att = falloff * falloff;
        if (uLightType[i] == 2) {
          float cd = dot(-l, normalize(uLightDir[i]));
          att *= smoothstep(uLightParams[i].y, uLightParams[i].z, cd);
        }
      }
      color += shade(n, v, l, uLightColor[i], rough, metal, base) * att;
      if (uLightType[i] == 3) {
        // Luz de area: aproxima a iluminacao usando o ponto mais proximo do
        // retangulo de area, suavizando a transicao nas bordas.
        vec3 areaRight = normalize(cross(uLightDir[i], vec3(0.0, 1.0, 0.0)));
        if (length(areaRight) < 0.0001) areaRight = vec3(1.0, 0.0, 0.0);
        vec3 areaUp = normalize(cross(areaRight, uLightDir[i]));
        float halfX = uLightParams[i].y * 0.5;
        float halfY = uLightParams[i].z * 0.5;
        vec3 toLightCenter = uLightPos[i] - vPos;
        float centerDist = dot(toLightCenter, -uLightDir[i]);
        vec3 centerPoint = uLightPos[i] + uLightDir[i] * centerDist;
        vec3 offset = centerPoint - vPos;
        float localX = clamp(dot(offset, areaRight), -halfX, halfX);
        float localY = clamp(dot(offset, areaUp), -halfY, halfY);
        vec3 nearestPoint = centerPoint + areaRight * localX + areaUp * localY;
        vec3 areaL = normalize(nearestPoint - vPos);
        float areaAtt = pow(clamp(1.0 - length(nearestPoint - centerPoint) / max(length(uLightPos[i] - vPos), 0.001), 0.0, 1.0), 2.0);
        color += shade(n, v, areaL, uLightColor[i], rough, metal, base) * att * areaAtt * 0.5;
      }
    }
    vec3 ambient = vec3(0.08) * base * ao;
    color += ambient;
  }
  color += vEmissive;
  // Modo wireframe: desenha apenas as arestas com a cor do material, sem
  // iluminacao. Usa a coordenada UV para detectar proximidade a bordas do
  // triângulo e simular linhas de aresta.
  if (mode > 2.5) {
    vec2 uvf = fract(vUv);
    vec2 edge = min(uvf, vec2(1.0) - uvf);
    float edgeDist = min(edge.x, edge.y);
    float line = smoothstep(0.01, 0.03, edgeDist);
    color = mix(vec3(0.35), base, 1.0 - line);
  }
  color = pow(max(color, 0.0), vec3(1.0 / 2.2));
  fragColor = vec4(color, clamp(vColor.a * texAlpha, 0.0, 1.0));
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
  vec3 col = mix(vec3(0.015), vColor.rgb, smoothstep(0.44, 0.32, d));
  float alpha = smoothstep(0.5, 0.44, d) * vColor.a;
  fragColor = vec4(col, alpha);
}
"""
    }

    override fun onSurfaceCreated(gl: GL10?, config: EGLConfig?) {
        GLES30.glClearColor(0.17f, 0.17f, 0.17f, 1.0f)
        GLES30.glDisable(GLES30.GL_CULL_FACE)
        GLES30.glDisable(GLES30.GL_DITHER)
        GLES30.glDepthFunc(GLES30.GL_LEQUAL)
        GLES30.glBlendFunc(GLES30.GL_SRC_ALPHA, GLES30.GL_ONE_MINUS_SRC_ALPHA)

        bgProgram = createProgram(BG_VERTEX_SHADER, BG_FRAGMENT_SHADER)
        surfaceProgram = createProgram(SURFACE_VERTEX_SHADER, SURFACE_FRAGMENT_SHADER)
        lineProgram = createProgram(LINE_VERTEX_SHADER, LINE_FRAGMENT_SHADER)
        pointProgram = createProgram(POINT_VERTEX_SHADER, POINT_FRAGMENT_SHADER)
        uBgTop = GLES30.glGetUniformLocation(bgProgram, "uTop")
        uBgBottom = GLES30.glGetUniformLocation(bgProgram, "uBottom")
        uSurfaceViewProj = GLES30.glGetUniformLocation(surfaceProgram, "uViewProj")
        uSurfaceModel = GLES30.glGetUniformLocation(surfaceProgram, "uModel")
        uSurfaceNormalModel = GLES30.glGetUniformLocation(surfaceProgram, "uNormalModel")
        uSurfaceCamPos = GLES30.glGetUniformLocation(surfaceProgram, "uCamPos")
        uSurfaceBaseTex = GLES30.glGetUniformLocation(surfaceProgram, "uBaseTex")
        uSurfaceNormalTex = GLES30.glGetUniformLocation(surfaceProgram, "uNormalTex")
        uSurfaceOccTex = GLES30.glGetUniformLocation(surfaceProgram, "uOccTex")
        uSurfaceMrTex = GLES30.glGetUniformLocation(surfaceProgram, "uMrTex")
        uSurfaceHasBase = GLES30.glGetUniformLocation(surfaceProgram, "uHasBase")
        uSurfaceHasNormal = GLES30.glGetUniformLocation(surfaceProgram, "uHasNormal")
        uSurfaceHasOcc = GLES30.glGetUniformLocation(surfaceProgram, "uHasOcc")
        uSurfaceHasMr = GLES30.glGetUniformLocation(surfaceProgram, "uHasMr")
        uSurfaceUnlit = GLES30.glGetUniformLocation(surfaceProgram, "uUnlit")
        uSurfaceMapMode = GLES30.glGetUniformLocation(surfaceProgram, "uMapMode")
        uSurfaceViewMode = GLES30.glGetUniformLocation(surfaceProgram, "uViewMode")
        uSurfaceScaleU = GLES30.glGetUniformLocation(surfaceProgram, "uScaleU")
        uSurfaceScaleV = GLES30.glGetUniformLocation(surfaceProgram, "uScaleV")
        uSurfaceOffsetU = GLES30.glGetUniformLocation(surfaceProgram, "uOffsetU")
        uSurfaceOffsetV = GLES30.glGetUniformLocation(surfaceProgram, "uOffsetV")
        uSurfaceRotation = GLES30.glGetUniformLocation(surfaceProgram, "uRotation")
        uSurfaceNormalStrength = GLES30.glGetUniformLocation(surfaceProgram, "uNormalStrength")
        uSurfaceOccStrength = GLES30.glGetUniformLocation(surfaceProgram, "uOccStrength")
        uLineViewProj = GLES30.glGetUniformLocation(lineProgram, "uViewProj")
        uPointViewProj = GLES30.glGetUniformLocation(pointProgram, "uViewProj")
        uPointScale = GLES30.glGetUniformLocation(pointProgram, "uPointScale")
        uLightCount = GLES30.glGetUniformLocation(surfaceProgram, "uLightCount")
        for (i in 0 until 8) {
            uLightType[i] = GLES30.glGetUniformLocation(surfaceProgram, "uLightType[$i]")
            uLightPos[i] = GLES30.glGetUniformLocation(surfaceProgram, "uLightPos[$i]")
            uLightDir[i] = GLES30.glGetUniformLocation(surfaceProgram, "uLightDir[$i]")
            uLightColor[i] = GLES30.glGetUniformLocation(surfaceProgram, "uLightColor[$i]")
            uLightParams[i] = GLES30.glGetUniformLocation(surfaceProgram, "uLightParams[$i]")
        }

        val ids = IntArray(8)
        GLES30.glGenBuffers(ids.size, ids, 0)
        surfaceVbo = ids[0]
        surfaceIbo = ids[1]
        lineVbo = ids[2]
        pointVbo = ids[3]
        gridVbo = ids[4]
        gizmoVbo = ids[5]
        overlayVbo = ids[6]
        boneVbo = ids[7]
        surfaceIndexCount = 0
        lineVertexCount = 0
        pointVertexCount = 0
        overlayVertexCount = 0
        boneVertexCount = 0
        gizmoCount = 0
        uploadedGeometry = -1
        uploadedSculptVersion = -1
        uploadedImageVersion = -1L
        resetGroups()
        textureIds.clear()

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

    fun requestExport(request: ExportRequest) {
        exportRequest = request
        onRenderRequested?.invoke()
    }

    override fun onDrawFrame(gl: GL10?) {
        val packet = stateProvider()
        val pendingExport = exportRequest
        if (pendingExport != null) exportRequest = null
        if (packet.geometryVersion != uploadedGeometry) {
            uploadGeometry(packet)
            uploadedGeometry = packet.geometryVersion
            uploadedOverlayVersion = packet.overlayVersion
            uploadedSculptVersion = packet.sculptVersion
        } else {
            if (packet.overlayVersion != uploadedOverlayVersion) {
                uploadOverlays(packet)
                uploadedOverlayVersion = packet.overlayVersion
            }
            if (packet.sculptVersion != uploadedSculptVersion) {
                applySculptUpdate(packet)
                uploadedSculptVersion = packet.sculptVersion
            }
        }
        if (packet.imageVersion != uploadedImageVersion) {
            uploadTextures(packet)
            uploadedImageVersion = packet.imageVersion
        }

        GLES30.glViewport(0, 0, viewportWidth, viewportHeight)
        GLES30.glClearColor(0.17f, 0.17f, 0.17f, 1.0f)
        GLES30.glClear(GLES30.GL_COLOR_BUFFER_BIT or GLES30.GL_DEPTH_BUFFER_BIT)

        val viewProj = multiply(packet.proj, packet.view)
        val eye = eyeFromView(packet.view)

        // Viewport background gradient.
        GLES30.glDisable(GLES30.GL_DEPTH_TEST)
        GLES30.glDisable(GLES30.GL_BLEND)
        GLES30.glDepthMask(false)
        for (i in 0..6) GLES30.glDisableVertexAttribArray(i)
        GLES30.glUseProgram(bgProgram)
        GLES30.glUniform3f(uBgTop, 0.238f, 0.238f, 0.238f)
        GLES30.glUniform3f(uBgBottom, 0.152f, 0.152f, 0.152f)
        GLES30.glDrawArrays(GLES30.GL_TRIANGLES, 0, 3)

        GLES30.glEnable(GLES30.GL_BLEND)
        GLES30.glEnable(GLES30.GL_DEPTH_TEST)
        GLES30.glDepthMask(true)

        // Floor grid.
        if (packet.showGrid && gridVertexCount > 0) {
            GLES30.glUseProgram(lineProgram)
            GLES30.glUniformMatrix4fv(uLineViewProj, 1, false, viewProj, 0)
            GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, gridVbo)
            enableLineAttribs()
            GLES30.glDrawArrays(GLES30.GL_LINES, 0, gridVertexCount)
        }

        // Shaded surfaces.
        drawSurfaces(packet, viewProj, eye)

        // Wireframe and selection overlays.
        if (lineVertexCount > 0) {
            GLES30.glDepthMask(false)
            GLES30.glUseProgram(lineProgram)
            GLES30.glUniformMatrix4fv(uLineViewProj, 1, false, viewProj, 0)
            GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, lineVbo)
            enableLineAttribs()
            GLES30.glDrawArrays(GLES30.GL_LINES, 0, lineVertexCount)
        }

        if (boneVertexCount > 0) {
            GLES30.glDepthMask(false)
            GLES30.glUseProgram(lineProgram)
            GLES30.glUniformMatrix4fv(uLineViewProj, 1, false, viewProj, 0)
            GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, boneVbo)
            enableLineAttribs()
            GLES30.glDrawArrays(GLES30.GL_TRIANGLES, 0, boneVertexCount)
        }

        // Vertex dots.
        if (pointVertexCount > 0) {
            GLES30.glDepthMask(false)
            GLES30.glUseProgram(pointProgram)
            GLES30.glUniformMatrix4fv(uPointViewProj, 1, false, viewProj, 0)
            GLES30.glUniform1f(uPointScale, density * 0.55f)
            GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, pointVbo)
            enablePointAttribs()
            GLES30.glDrawArrays(GLES30.GL_POINTS, 0, pointVertexCount)
            disableAttrib(2)
        }
        GLES30.glDepthMask(true)

        // Scene markers: lights and camera frustum.
        if (overlayVertexCount > 0) {
            GLES30.glDisable(GLES30.GL_DEPTH_TEST)
            GLES30.glDepthMask(false)
            GLES30.glUseProgram(lineProgram)
            GLES30.glUniformMatrix4fv(uLineViewProj, 1, false, viewProj, 0)
            GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, overlayVbo)
            enableLineAttribs()
            GLES30.glDrawArrays(GLES30.GL_LINES, 0, overlayVertexCount)
            GLES30.glDepthMask(true)
            GLES30.glEnable(GLES30.GL_DEPTH_TEST)
        }

        // Gizmo on top of everything.
        if (packet.showGizmo) {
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
                GLES30.glDrawArrays(GLES30.GL_TRIANGLES, 0, gizmoCount / 7)
                GLES30.glEnable(GLES30.GL_DEPTH_TEST)
            }
        }
        GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, 0)
        if (pendingExport != null) renderExport(packet, pendingExport)
    }

    private fun objectMatrix(packet: RenderPacket, objectIndex: Int): FloatArray? {
        if (objectIndex < 0) return null
        val offset = objectIndex * 16
        if (offset < 0 || offset + 16 > packet.objectMatrices.size) return null
        return packet.objectMatrices.copyOfRange(offset, offset + 16)
    }

    private fun normalMatrix(m: FloatArray): FloatArray {
        val a00 = m[0]; val a01 = m[4]; val a02 = m[8]
        val a10 = m[1]; val a11 = m[5]; val a12 = m[9]
        val a20 = m[2]; val a21 = m[6]; val a22 = m[10]
        val c00 = a11 * a22 - a12 * a21
        val c01 = a12 * a20 - a10 * a22
        val c02 = a10 * a21 - a11 * a20
        val c10 = a02 * a21 - a01 * a22
        val c11 = a00 * a22 - a02 * a20
        val c12 = a01 * a20 - a00 * a21
        val c20 = a01 * a12 - a02 * a11
        val c21 = a02 * a10 - a00 * a12
        val c22 = a00 * a11 - a01 * a10
        val det = a00 * c00 + a01 * c01 + a02 * c02
        if (kotlin.math.abs(det) < 1.0e-12f) return IDENTITY_NORMAL
        val inv = 1f / det
        return floatArrayOf(
            c00 * inv, c10 * inv, c20 * inv,
            c01 * inv, c11 * inv, c21 * inv,
            c02 * inv, c12 * inv, c22 * inv
        )
    }

    private fun resetGroups() {
        groupOffsets = IntArray(0)
        groupCounts = IntArray(0)
        groupBaseImages = IntArray(0)
        groupNormalImages = IntArray(0)
        groupOccImages = IntArray(0)
        groupMrImages = IntArray(0)
        groupObjects = IntArray(0)
        groupMapModes = IntArray(0)
        groupUnlit = IntArray(0)
        groupScaleU = FloatArray(0)
        groupScaleV = FloatArray(0)
        groupOffsetU = FloatArray(0)
        groupOffsetV = FloatArray(0)
        groupRotation = FloatArray(0)
        groupNormalStrength = FloatArray(0)
        groupOccStrength = FloatArray(0)
    }

    private fun drawSurfaces(packet: RenderPacket, viewProj: FloatArray, eye: FloatArray) {
        if (surfaceIndexCount <= 0) return
        GLES30.glEnable(GLES30.GL_POLYGON_OFFSET_FILL)
        GLES30.glPolygonOffset(1.0f, 1.0f)
        GLES30.glUseProgram(surfaceProgram)
        GLES30.glUniformMatrix4fv(uSurfaceViewProj, 1, false, viewProj, 0)
        GLES30.glUniform3f(uSurfaceCamPos, eye[0], eye[1], eye[2])
        GLES30.glUniform1i(uSurfaceBaseTex, 0)
        GLES30.glUniform1i(uSurfaceNormalTex, 1)
        GLES30.glUniform1i(uSurfaceOccTex, 2)
        GLES30.glUniform1i(uSurfaceMrTex, 3)
        GLES30.glUniform1i(uSurfaceViewMode, packet.viewMode.coerceIn(0, 3))
        applyLights(packet)
        GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, surfaceVbo)
        GLES30.glBindBuffer(GLES30.GL_ELEMENT_ARRAY_BUFFER, surfaceIbo)
        enableSurfaceAttribs()
        val identity = RenderPacket.identityMatrix()
        if (groupOffsets.isNotEmpty()) {
            for (i in groupOffsets.indices) {
                val baseTex = textureIds[groupBaseImages[i]] ?: 0
                val normalTex = if (packet.viewMode > 0) textureIds[groupNormalImages[i]] ?: 0 else 0
                val occTex = if (packet.viewMode > 0) textureIds[groupOccImages[i]] ?: 0 else 0
                val mrTex = if (packet.viewMode > 0) textureIds[groupMrImages[i]] ?: 0 else 0
                GLES30.glActiveTexture(GLES30.GL_TEXTURE0)
                GLES30.glBindTexture(GLES30.GL_TEXTURE_2D, baseTex)
                GLES30.glUniform1i(uSurfaceHasBase, if (baseTex != 0) 1 else 0)
                GLES30.glActiveTexture(GLES30.GL_TEXTURE1)
                GLES30.glBindTexture(GLES30.GL_TEXTURE_2D, normalTex)
                GLES30.glUniform1i(uSurfaceHasNormal, if (normalTex != 0) 1 else 0)
                GLES30.glActiveTexture(GLES30.GL_TEXTURE2)
                GLES30.glBindTexture(GLES30.GL_TEXTURE_2D, occTex)
                GLES30.glUniform1i(uSurfaceHasOcc, if (occTex != 0) 1 else 0)
                GLES30.glActiveTexture(GLES30.GL_TEXTURE3)
                GLES30.glBindTexture(GLES30.GL_TEXTURE_2D, mrTex)
                GLES30.glUniform1i(uSurfaceHasMr, if (mrTex != 0) 1 else 0)
                GLES30.glUniform1i(uSurfaceUnlit, groupUnlit[i])
                GLES30.glActiveTexture(GLES30.GL_TEXTURE0)
                GLES30.glUniform1i(uSurfaceMapMode, groupMapModes[i])
                GLES30.glUniform1f(uSurfaceScaleU, groupScaleU[i])
                GLES30.glUniform1f(uSurfaceScaleV, groupScaleV[i])
                GLES30.glUniform1f(uSurfaceOffsetU, groupOffsetU[i])
                GLES30.glUniform1f(uSurfaceOffsetV, groupOffsetV[i])
                GLES30.glUniform1f(uSurfaceRotation, groupRotation[i])
                GLES30.glUniform1f(uSurfaceNormalStrength, groupNormalStrength[i])
                GLES30.glUniform1f(uSurfaceOccStrength, groupOccStrength[i])
                val objectIndex = if (i < groupObjects.size) groupObjects[i] else -1
                val matrix = objectMatrix(packet, objectIndex) ?: identity
                GLES30.glUniformMatrix4fv(uSurfaceModel, 1, false, matrix, 0)
                GLES30.glUniformMatrix3fv(uSurfaceNormalModel, 1, false, normalMatrix(matrix), 0)
                GLES30.glDrawElements(
                    GLES30.GL_TRIANGLES,
                    groupCounts[i],
                    GLES30.GL_UNSIGNED_INT,
                    groupOffsets[i] * 4
                )
            }
        } else {
            GLES30.glUniformMatrix4fv(uSurfaceModel, 1, false, identity, 0)
            GLES30.glUniformMatrix3fv(uSurfaceNormalModel, 1, false, IDENTITY_NORMAL, 0)
            GLES30.glUniform1i(uSurfaceHasBase, 0)
            GLES30.glUniform1i(uSurfaceHasNormal, 0)
            GLES30.glUniform1i(uSurfaceHasOcc, 0)
            GLES30.glUniform1i(uSurfaceHasMr, 0)
            GLES30.glUniform1i(uSurfaceMapMode, 0)
            GLES30.glDrawElements(GLES30.GL_TRIANGLES, surfaceIndexCount, GLES30.GL_UNSIGNED_INT, 0)
        }
        for (unit in 3 downTo 0) {
            GLES30.glActiveTexture(GLES30.GL_TEXTURE0 + unit)
            GLES30.glBindTexture(GLES30.GL_TEXTURE_2D, 0)
        }
        GLES30.glActiveTexture(GLES30.GL_TEXTURE0)
        for (i in 2..6) disableAttrib(i)
        GLES30.glBindBuffer(GLES30.GL_ELEMENT_ARRAY_BUFFER, 0)
        GLES30.glDisable(GLES30.GL_POLYGON_OFFSET_FILL)
    }

    private fun uploadTextures(packet: RenderPacket) {
        for (id in textureIds.values) {
            GLES30.glDeleteTextures(1, intArrayOf(id), 0)
        }
        textureIds.clear()
        val provider = packet.imageBytesProvider ?: return
        for (index in 0 until packet.imageCount) {
            val bytes = try {
                provider(index)
            } catch (e: Throwable) {
                null
            } ?: continue
            val mime = try {
                packet.imageMimeProvider?.invoke(index)
            } catch (e: Throwable) {
                null
            }
            val ids = IntArray(1)
            GLES30.glGenTextures(1, ids, 0)
            if (ids[0] != 0) {
                GLES30.glBindTexture(GLES30.GL_TEXTURE_2D, ids[0])
                GLES30.glTexParameteri(GLES30.GL_TEXTURE_2D, GLES30.GL_TEXTURE_MIN_FILTER, GLES30.GL_LINEAR_MIPMAP_LINEAR)
                GLES30.glTexParameteri(GLES30.GL_TEXTURE_2D, GLES30.GL_TEXTURE_MAG_FILTER, GLES30.GL_LINEAR)
                GLES30.glTexParameteri(GLES30.GL_TEXTURE_2D, GLES30.GL_TEXTURE_WRAP_S, GLES30.GL_REPEAT)
                GLES30.glTexParameteri(GLES30.GL_TEXTURE_2D, GLES30.GL_TEXTURE_WRAP_T, GLES30.GL_REPEAT)
                var uploaded = false
                if (mime == "image/x-caligo-rgba" && bytes.size >= 8) {
                    val w = (bytes[0].toInt() and 0xFF) or ((bytes[1].toInt() and 0xFF) shl 8) or
                        ((bytes[2].toInt() and 0xFF) shl 16) or ((bytes[3].toInt() and 0xFF) shl 24)
                    val h = (bytes[4].toInt() and 0xFF) or ((bytes[5].toInt() and 0xFF) shl 8) or
                        ((bytes[6].toInt() and 0xFF) shl 16) or ((bytes[7].toInt() and 0xFF) shl 24)
                    if (w > 0 && h > 0 && w <= 8192 && h <= 8192 && bytes.size == 8 + w * h * 4) {
                        val buffer = ByteBuffer.allocateDirect(w * h * 4).order(ByteOrder.nativeOrder())
                        buffer.put(bytes, 8, w * h * 4)
                        buffer.position(0)
                        GLES30.glTexImage2D(
                            GLES30.GL_TEXTURE_2D, 0, GLES30.GL_RGBA, w, h, 0,
                            GLES30.GL_RGBA, GLES30.GL_UNSIGNED_BYTE, buffer
                        )
                        uploaded = true
                    }
                } else {
                    val bitmap = try {
                        BitmapFactory.decodeByteArray(bytes, 0, bytes.size)
                    } catch (e: Throwable) {
                        null
                    }
                    if (bitmap != null) {
                        GLUtils.texImage2D(GLES30.GL_TEXTURE_2D, 0, bitmap, 0)
                        bitmap.recycle()
                        uploaded = true
                    }
                }
                if (uploaded) {
                    GLES30.glGenerateMipmap(GLES30.GL_TEXTURE_2D)
                    textureIds[index] = ids[0]
                } else {
                    GLES30.glDeleteTextures(1, ids, 0)
                }
            }
        }
        GLES30.glActiveTexture(GLES30.GL_TEXTURE0)
        GLES30.glBindTexture(GLES30.GL_TEXTURE_2D, 0)
    }

    private fun applySculptUpdate(packet: RenderPacket) {
        val meta = packet.sculptMeta
        if (meta.remaining() >= 12) {
            val metaDup = meta.duplicate()
            metaDup.order(ByteOrder.nativeOrder())
            metaDup.position(0)
            val ints = metaDup.asIntBuffer()
            val count = ints.remaining() / 3
            val data = packet.sculptData.duplicate()
            data.order(ByteOrder.nativeOrder())
            data.position(0)
            GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, surfaceVbo)
            for (i in 0 until count) {
                val vboOffset = ints.get(i * 3)
                val byteLength = ints.get(i * 3 + 1)
                val dataOffset = ints.get(i * 3 + 2)
                if (byteLength <= 0 || dataOffset < 0 || dataOffset + byteLength > data.limit()) continue
                val slice = data.duplicate()
                slice.position(dataOffset)
                slice.limit(dataOffset + byteLength)
                GLES30.glBufferSubData(GLES30.GL_ARRAY_BUFFER, vboOffset, byteLength, slice)
            }
            GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, 0)
        }
        if (packet.overlay.remaining() > 0) {
            val ob = packet.overlay.duplicate()
            ob.position(0)
            GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, overlayVbo)
            GLES30.glBufferData(GLES30.GL_ARRAY_BUFFER, ob.remaining(), ob, GLES30.GL_DYNAMIC_DRAW)
            overlayVertexCount = packet.overlay.remaining() / (7 * 4)
            GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, 0)
        } else {
            overlayVertexCount = 0
        }
        val bones = packet.bones.duplicate()
        if (bones.remaining() > 0) {
            GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, boneVbo)
            GLES30.glBufferData(GLES30.GL_ARRAY_BUFFER, bones.remaining(), bones, GLES30.GL_DYNAMIC_DRAW)
            boneVertexCount = bones.remaining() / (7 * 4)
        } else {
            boneVertexCount = 0
        }
    }

    private fun applyLights(packet: RenderPacket) {
        var count = 0
        for (light in packet.lights) {
            if (count >= 8) break
            if (!light.visible || light.intensity <= 0.0001f) continue
            val rgb = hexToRgb(light.colorHex)
            val dx = light.dir[0]
            val dy = light.dir[1]
            val dz = light.dir[2]
            val dl = sqrt(dx * dx + dy * dy + dz * dz)
            val nx = if (dl > 1.0e-5f) dx / dl else 0f
            val ny = if (dl > 1.0e-5f) dy / dl else -1f
            val nz = if (dl > 1.0e-5f) dz / dl else 0f
            val spot = light.spot.coerceIn(2f, 88f)
            val cosOuter = cos(Math.toRadians(spot.toDouble())).toFloat()
            val cosInner = cos(Math.toRadians((spot * 0.65f).toDouble())).toFloat()
            GLES30.glUniform1i(uLightType[count], light.type)
            GLES30.glUniform3f(uLightPos[count], light.pos[0], light.pos[1], light.pos[2])
            GLES30.glUniform3f(uLightDir[count], nx, ny, nz)
            GLES30.glUniform3f(uLightColor[count], rgb[0] * light.intensity, rgb[1] * light.intensity, rgb[2] * light.intensity)
            if (light.type == 3) {
                GLES30.glUniform3f(uLightParams[count], light.range.coerceAtLeast(0.05f), light.areaSizeX, light.areaSizeY)
            } else {
                GLES30.glUniform3f(uLightParams[count], light.range.coerceAtLeast(0.05f), cosOuter, cosInner)
            }
            count++
        }
        GLES30.glUniform1i(uLightCount, count)
    }

    private data class ExportTarget(
        val fbo: Int,
        val resolveFbo: Int,
        val resolveColor: Int,
        val color: Int,
        val depth: Int,
        val multisampled: Boolean
    )

    private fun renderExport(packet: RenderPacket, request: ExportRequest) {
        val w = request.width
        val h = request.height
        if (w <= 0 || h <= 0 || w.toLong() * h.toLong() > 48_000_000L) {
            finishExport(null, "Resolução de exportação inválida")
            return
        }
        val prevFbo = IntArray(1)
        val prevViewport = IntArray(4)
        GLES30.glGetIntegerv(GLES30.GL_FRAMEBUFFER_BINDING, prevFbo, 0)
        GLES30.glGetIntegerv(GLES30.GL_VIEWPORT, prevViewport, 0)

        val target = createExportTarget(w, h)
        if (target == null) {
            finishExport(null, "Não foi possível preparar a renderização da imagem")
            return
        }

        val view = request.view ?: packet.view
        val proj = request.proj ?: packet.proj
        val viewProj = multiply(proj, view)
        val eye = eyeFromView(view)

        try {
            GLES30.glBindFramebuffer(GLES30.GL_FRAMEBUFFER, target.fbo)
            GLES30.glViewport(0, 0, w, h)
            if (request.transparent) {
                GLES30.glClearColor(0f, 0f, 0f, 0f)
            } else {
                GLES30.glClearColor(0.17f, 0.17f, 0.17f, 1f)
            }
            GLES30.glDepthMask(true)
            GLES30.glClear(GLES30.GL_COLOR_BUFFER_BIT or GLES30.GL_DEPTH_BUFFER_BIT)

            if (!request.transparent) {
                GLES30.glDisable(GLES30.GL_DEPTH_TEST)
                GLES30.glDisable(GLES30.GL_BLEND)
                GLES30.glDepthMask(false)
                for (i in 0..6) GLES30.glDisableVertexAttribArray(i)
                GLES30.glUseProgram(bgProgram)
                GLES30.glUniform3f(uBgTop, 0.238f, 0.238f, 0.238f)
                GLES30.glUniform3f(uBgBottom, 0.152f, 0.152f, 0.152f)
                GLES30.glDrawArrays(GLES30.GL_TRIANGLES, 0, 3)
            }

            GLES30.glEnable(GLES30.GL_DEPTH_TEST)
            GLES30.glEnable(GLES30.GL_BLEND)
            GLES30.glDepthMask(true)

            // Apenas a superficie iluminada: sem grade, wireframe, selecao, marcadores ou gizmo.
            drawSurfaces(packet, viewProj, eye)
            GLES30.glDepthMask(true)
            GLES30.glDisable(GLES30.GL_BLEND)

            if (target.multisampled) {
                GLES30.glBindFramebuffer(GLES30.GL_READ_FRAMEBUFFER, target.fbo)
                GLES30.glBindFramebuffer(GLES30.GL_DRAW_FRAMEBUFFER, target.resolveFbo)
                GLES30.glBlitFramebuffer(
                    0, 0, w, h,
                    0, 0, w, h,
                    GLES30.GL_COLOR_BUFFER_BIT,
                    GLES30.GL_NEAREST
                )
            }
            GLES30.glBindFramebuffer(GLES30.GL_FRAMEBUFFER, target.resolveFbo)
            GLES30.glPixelStorei(GLES30.GL_PACK_ALIGNMENT, 1)
            val raw = ByteBuffer.allocateDirect(w * h * 4).order(ByteOrder.nativeOrder())
            GLES30.glReadPixels(0, 0, w, h, GLES30.GL_RGBA, GLES30.GL_UNSIGNED_BYTE, raw)
            raw.rewind()

            val bitmap = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888)
            val row = ByteArray(w * 4)
            val rowPixels = IntArray(w)
            for (y in 0 until h) {
                raw.position((h - 1 - y) * w * 4)
                raw.get(row, 0, w * 4)
                for (x in 0 until w) {
                    val o = x * 4
                    var r = row[o].toInt() and 0xFF
                    var g = row[o + 1].toInt() and 0xFF
                    var b = row[o + 2].toInt() and 0xFF
                    val a = row[o + 3].toInt() and 0xFF
                    if (request.transparent && a in 1..254) {
                        r = (r * 255 / a).coerceAtMost(255)
                        g = (g * 255 / a).coerceAtMost(255)
                        b = (b * 255 / a).coerceAtMost(255)
                    }
                    rowPixels[x] = (a shl 24) or (r shl 16) or (g shl 8) or b
                }
                bitmap.setPixels(rowPixels, 0, w, 0, y, w, 1)
            }
            finishExport(bitmap, null)
        } catch (e: Exception) {
            finishExport(null, e.message ?: "erro desconhecido")
        } finally {
            releaseExportTarget(target)
            GLES30.glBindFramebuffer(GLES30.GL_FRAMEBUFFER, prevFbo[0])
            GLES30.glViewport(prevViewport[0], prevViewport[1], prevViewport[2], prevViewport[3])
            GLES30.glDepthMask(true)
            GLES30.glEnable(GLES30.GL_DEPTH_TEST)
            GLES30.glEnable(GLES30.GL_BLEND)
        }
    }

    private fun createExportTarget(w: Int, h: Int): ExportTarget? {
        val fbos = IntArray(2)
        val rbs = IntArray(3)
        GLES30.glGenFramebuffers(2, fbos, 0)
        GLES30.glGenRenderbuffers(3, rbs, 0)
        val resolveFbo = fbos[0]
        val msaaFbo = fbos[1]
        val resolveColor = rbs[0]
        val msaaColor = rbs[1]
        val depth = rbs[2]

        GLES30.glBindRenderbuffer(GLES30.GL_RENDERBUFFER, resolveColor)
        GLES30.glRenderbufferStorage(GLES30.GL_RENDERBUFFER, GLES30.GL_RGBA8, w, h)
        GLES30.glBindFramebuffer(GLES30.GL_FRAMEBUFFER, resolveFbo)
        GLES30.glFramebufferRenderbuffer(
            GLES30.GL_FRAMEBUFFER,
            GLES30.GL_COLOR_ATTACHMENT0,
            GLES30.GL_RENDERBUFFER,
            resolveColor
        )

        val maxSamples = IntArray(1)
        GLES30.glGetIntegerv(GLES30.GL_MAX_SAMPLES, maxSamples, 0)
        val samples = minOf(4, maxSamples[0].coerceAtLeast(0))
        if (samples > 1) {
            GLES30.glBindRenderbuffer(GLES30.GL_RENDERBUFFER, msaaColor)
            GLES30.glRenderbufferStorageMultisample(GLES30.GL_RENDERBUFFER, samples, GLES30.GL_RGBA8, w, h)
            GLES30.glBindRenderbuffer(GLES30.GL_RENDERBUFFER, depth)
            GLES30.glRenderbufferStorageMultisample(
                GLES30.GL_RENDERBUFFER,
                samples,
                GLES30.GL_DEPTH_COMPONENT24,
                w,
                h
            )
            GLES30.glBindFramebuffer(GLES30.GL_FRAMEBUFFER, msaaFbo)
            GLES30.glFramebufferRenderbuffer(
                GLES30.GL_FRAMEBUFFER,
                GLES30.GL_COLOR_ATTACHMENT0,
                GLES30.GL_RENDERBUFFER,
                msaaColor
            )
            GLES30.glFramebufferRenderbuffer(
                GLES30.GL_FRAMEBUFFER,
                GLES30.GL_DEPTH_ATTACHMENT,
                GLES30.GL_RENDERBUFFER,
                depth
            )
            val msaaStatus = GLES30.glCheckFramebufferStatus(GLES30.GL_FRAMEBUFFER)
            if (msaaStatus == GLES30.GL_FRAMEBUFFER_COMPLETE) {
                return ExportTarget(msaaFbo, resolveFbo, resolveColor, msaaColor, depth, true)
            }
        }

        GLES30.glBindRenderbuffer(GLES30.GL_RENDERBUFFER, depth)
        GLES30.glRenderbufferStorage(GLES30.GL_RENDERBUFFER, GLES30.GL_DEPTH_COMPONENT24, w, h)
        GLES30.glBindFramebuffer(GLES30.GL_FRAMEBUFFER, resolveFbo)
        GLES30.glFramebufferRenderbuffer(
            GLES30.GL_FRAMEBUFFER,
            GLES30.GL_DEPTH_ATTACHMENT,
            GLES30.GL_RENDERBUFFER,
            depth
        )
        val status = GLES30.glCheckFramebufferStatus(GLES30.GL_FRAMEBUFFER)
        if (status == GLES30.GL_FRAMEBUFFER_COMPLETE) {
            return ExportTarget(resolveFbo, resolveFbo, resolveColor, resolveColor, depth, false)
        }
        GLES30.glBindFramebuffer(GLES30.GL_FRAMEBUFFER, 0)
        GLES30.glDeleteFramebuffers(2, fbos, 0)
        GLES30.glDeleteRenderbuffers(3, rbs, 0)
        return null
    }

    private fun releaseExportTarget(target: ExportTarget) {
        if (target.fbo == target.resolveFbo) {
            GLES30.glDeleteFramebuffers(1, intArrayOf(target.fbo), 0)
        } else {
            GLES30.glDeleteFramebuffers(2, intArrayOf(target.fbo, target.resolveFbo), 0)
        }
        if (target.color == target.resolveColor) {
            GLES30.glDeleteRenderbuffers(2, intArrayOf(target.resolveColor, target.depth), 0)
        } else {
            GLES30.glDeleteRenderbuffers(3, intArrayOf(target.resolveColor, target.color, target.depth), 0)
        }
    }

    private fun finishExport(bitmap: Bitmap?, error: String?) {
        val callback = onExportFinished ?: return
        Handler(Looper.getMainLooper()).post { callback(bitmap, error) }
    }

    // ---- Geometry upload ---------------------------------------------------

    private fun uploadOverlays(packet: RenderPacket) {
        lineVertexCount = 0
        pointVertexCount = 0
        overlayVertexCount = 0
        boneVertexCount = 0
        if (packet.lines.remaining() > 0) {
            val lb = packet.lines.duplicate()
            lb.position(0)
            GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, lineVbo)
            GLES30.glBufferData(GLES30.GL_ARRAY_BUFFER, lb.remaining(), lb, GLES30.GL_DYNAMIC_DRAW)
            lineVertexCount = packet.lines.remaining() / (7 * 4)
        }
        if (packet.points.remaining() > 0) {
            val pb = packet.points.duplicate()
            pb.position(0)
            GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, pointVbo)
            GLES30.glBufferData(GLES30.GL_ARRAY_BUFFER, pb.remaining(), pb, GLES30.GL_DYNAMIC_DRAW)
            pointVertexCount = packet.points.remaining() / (8 * 4)
        }
        if (packet.overlay.remaining() > 0) {
            val ob = packet.overlay.duplicate()
            ob.position(0)
            GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, overlayVbo)
            GLES30.glBufferData(GLES30.GL_ARRAY_BUFFER, ob.remaining(), ob, GLES30.GL_DYNAMIC_DRAW)
            overlayVertexCount = packet.overlay.remaining() / (7 * 4)
        }
        if (packet.bones.remaining() > 0) {
            val bb = packet.bones.duplicate()
            bb.position(0)
            GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, boneVbo)
            GLES30.glBufferData(GLES30.GL_ARRAY_BUFFER, bb.remaining(), bb, GLES30.GL_DYNAMIC_DRAW)
            boneVertexCount = packet.bones.remaining() / (7 * 4)
        }
        GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, 0)
    }

    private fun uploadGeometry(packet: RenderPacket) {
        surfaceIndexCount = 0
        lineVertexCount = 0
        pointVertexCount = 0
        overlayVertexCount = 0
        boneVertexCount = 0
        resetGroups()

        val surfaceVerts = packet.surfaceVerts
        val surfaceIndices = packet.surfaceIndices
        if (surfaceVerts.remaining() > 0 && surfaceIndices.remaining() > 0) {
            val vb = surfaceVerts.duplicate()
            vb.position(0)
            GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, surfaceVbo)
            GLES30.glBufferData(GLES30.GL_ARRAY_BUFFER, vb.remaining(), vb, GLES30.GL_STATIC_DRAW)
            val ib = surfaceIndices.duplicate()
            ib.position(0)
            GLES30.glBindBuffer(GLES30.GL_ELEMENT_ARRAY_BUFFER, surfaceIbo)
            GLES30.glBufferData(GLES30.GL_ELEMENT_ARRAY_BUFFER, ib.remaining(), ib, GLES30.GL_DYNAMIC_DRAW)
            surfaceIndexCount = surfaceIndices.remaining() / 4
            val groups = packet.surfaceGroups
            val stride = 16
            if (groups.remaining() >= stride * 4) {
                val gb = groups.duplicate()
                gb.order(ByteOrder.nativeOrder())
                gb.position(0)
                val ints = gb.asIntBuffer()
                val count = ints.remaining() / stride
                groupOffsets = IntArray(count)
                groupCounts = IntArray(count)
                groupBaseImages = IntArray(count)
                groupNormalImages = IntArray(count)
                groupOccImages = IntArray(count)
                groupMrImages = IntArray(count)
                groupObjects = IntArray(count)
                groupMapModes = IntArray(count)
                groupUnlit = IntArray(count)
                groupScaleU = FloatArray(count)
                groupScaleV = FloatArray(count)
                groupOffsetU = FloatArray(count)
                groupOffsetV = FloatArray(count)
                groupRotation = FloatArray(count)
                groupNormalStrength = FloatArray(count)
                groupOccStrength = FloatArray(count)
                for (i in 0 until count) {
                    val base = i * stride
                    groupOffsets[i] = ints.get(base)
                    groupCounts[i] = ints.get(base + 1)
                    groupBaseImages[i] = ints.get(base + 2)
                    groupNormalImages[i] = ints.get(base + 3)
                    groupOccImages[i] = ints.get(base + 4)
                    groupMrImages[i] = ints.get(base + 5)
                    groupObjects[i] = ints.get(base + 6)
                    groupMapModes[i] = ints.get(base + 7)
                    groupUnlit[i] = ints.get(base + 8)
                    groupScaleU[i] = Float.fromBits(ints.get(base + 9))
                    groupScaleV[i] = Float.fromBits(ints.get(base + 10))
                    groupOffsetU[i] = Float.fromBits(ints.get(base + 11))
                    groupOffsetV[i] = Float.fromBits(ints.get(base + 12))
                    groupRotation[i] = Float.fromBits(ints.get(base + 13))
                    groupNormalStrength[i] = Float.fromBits(ints.get(base + 14))
                    groupOccStrength[i] = Float.fromBits(ints.get(base + 15))
                }
            }
        }
        if (packet.lines.remaining() > 0) {
            val lb = packet.lines.duplicate()
            lb.position(0)
            GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, lineVbo)
            GLES30.glBufferData(GLES30.GL_ARRAY_BUFFER, lb.remaining(), lb, GLES30.GL_DYNAMIC_DRAW)
            lineVertexCount = packet.lines.remaining() / (7 * 4)
        }
        if (packet.points.remaining() > 0) {
            val pb = packet.points.duplicate()
            pb.position(0)
            GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, pointVbo)
            GLES30.glBufferData(GLES30.GL_ARRAY_BUFFER, pb.remaining(), pb, GLES30.GL_DYNAMIC_DRAW)
            pointVertexCount = packet.points.remaining() / (8 * 4)
        }
        if (packet.overlay.remaining() > 0) {
            val ob = packet.overlay.duplicate()
            ob.position(0)
            GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, overlayVbo)
            GLES30.glBufferData(GLES30.GL_ARRAY_BUFFER, ob.remaining(), ob, GLES30.GL_DYNAMIC_DRAW)
            overlayVertexCount = packet.overlay.remaining() / (7 * 4)
        }
        if (packet.bones.remaining() > 0) {
            val bb = packet.bones.duplicate()
            bb.position(0)
            GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, boneVbo)
            GLES30.glBufferData(GLES30.GL_ARRAY_BUFFER, bb.remaining(), bb, GLES30.GL_DYNAMIC_DRAW)
            boneVertexCount = packet.bones.remaining() / (7 * 4)
        }
        GLES30.glBindBuffer(GLES30.GL_ELEMENT_ARRAY_BUFFER, 0)
        GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, 0)
    }

    // ---- Vertex attributes -------------------------------------------------

    private fun enableSurfaceAttribs() {
        val stride = 17 * 4
        GLES30.glEnableVertexAttribArray(0)
        GLES30.glVertexAttribPointer(0, 3, GLES30.GL_FLOAT, false, stride, 0)
        GLES30.glEnableVertexAttribArray(1)
        GLES30.glVertexAttribPointer(1, 3, GLES30.GL_FLOAT, false, stride, 3 * 4)
        GLES30.glEnableVertexAttribArray(2)
        GLES30.glVertexAttribPointer(2, 4, GLES30.GL_FLOAT, false, stride, 6 * 4)
        GLES30.glEnableVertexAttribArray(3)
        GLES30.glVertexAttribPointer(3, 2, GLES30.GL_FLOAT, false, stride, 10 * 4)
        GLES30.glEnableVertexAttribArray(4)
        GLES30.glVertexAttribPointer(4, 1, GLES30.GL_FLOAT, false, stride, 12 * 4)
        GLES30.glEnableVertexAttribArray(5)
        GLES30.glVertexAttribPointer(5, 1, GLES30.GL_FLOAT, false, stride, 13 * 4)
        GLES30.glEnableVertexAttribArray(6)
        GLES30.glVertexAttribPointer(6, 3, GLES30.GL_FLOAT, false, stride, 14 * 4)
    }

    private fun enableLineAttribs() {
        for (i in 2..6) disableAttrib(i)
        val stride = 7 * 4
        GLES30.glEnableVertexAttribArray(0)
        GLES30.glVertexAttribPointer(0, 3, GLES30.GL_FLOAT, false, stride, 0)
        GLES30.glEnableVertexAttribArray(1)
        GLES30.glVertexAttribPointer(1, 4, GLES30.GL_FLOAT, false, stride, 3 * 4)
    }

    private fun enablePointAttribs() {
        for (i in 3..6) disableAttrib(i)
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
        val values = ArrayList<Float>(512 * 7)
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
        val extent = 16
        for (i in -extent..extent) {
            if (i == 0) continue
            val major = i % 5 == 0
            val alpha = if (major) 0.34f else 0.20f
            val shade = if (major) 0.50f else 0.40f
            addLine(i.toFloat(), 0f, -extent.toFloat(), i.toFloat(), 0f, extent.toFloat(), shade, shade, shade, alpha)
            addLine(-extent.toFloat(), 0f, i.toFloat(), extent.toFloat(), 0f, i.toFloat(), shade, shade, shade, alpha)
        }
        addLine(-extent.toFloat(), 0.001f, 0f, extent.toFloat(), 0.001f, 0f, 0.78f, 0.22f, 0.22f, 0.85f)
        addLine(0f, 0.001f, -extent.toFloat(), 0f, 0.001f, extent.toFloat(), 0.20f, 0.52f, 0.90f, 0.85f)
        return values.toFloatArray()
    }

    // ---- Gizmo -------------------------------------------------------------

    private fun gVert(x: Float, y: Float, z: Float, c: FloatArray) {
        if (gizmoCount + 7 > gizmoScratch.size) return
        gizmoScratch[gizmoCount++] = x
        gizmoScratch[gizmoCount++] = y
        gizmoScratch[gizmoCount++] = z
        gizmoScratch[gizmoCount++] = c[0]
        gizmoScratch[gizmoCount++] = c[1]
        gizmoScratch[gizmoCount++] = c[2]
        gizmoScratch[gizmoCount++] = c[3]
    }

    private fun gTri(a: FloatArray, b: FloatArray, c: FloatArray, color: FloatArray) {
        gVert(a[0], a[1], a[2], color)
        gVert(b[0], b[1], b[2], color)
        gVert(c[0], c[1], c[2], color)
    }

    private fun gQuad(a: FloatArray, b: FloatArray, c: FloatArray, d: FloatArray, color: FloatArray) {
        gTri(a, b, c, color)
        gTri(a, c, d, color)
    }

    private fun gRibbon(p0: FloatArray, p1: FloatArray, halfWidth: Float, color: FloatArray, eye: FloatArray) {
        val dir = sub3(p1, p0)
        val mid = floatArrayOf((p0[0] + p1[0]) * 0.5f, (p0[1] + p1[1]) * 0.5f, (p0[2] + p1[2]) * 0.5f)
        val view = normalize(sub3(eye, mid))
        val side = normalize(cross(dir, view))
        if (length3(side) < 1.0e-5f) return
        val sx = side[0] * halfWidth
        val sy = side[1] * halfWidth
        val sz = side[2] * halfWidth
        val a = floatArrayOf(p0[0] + sx, p0[1] + sy, p0[2] + sz)
        val b = floatArrayOf(p0[0] - sx, p0[1] - sy, p0[2] - sz)
        val c = floatArrayOf(p1[0] - sx, p1[1] - sy, p1[2] - sz)
        val d = floatArrayOf(p1[0] + sx, p1[1] + sy, p1[2] + sz)
        gQuad(a, b, c, d, color)
    }

    private fun gCircle(
        center: FloatArray,
        u: FloatArray,
        w: FloatArray,
        radius: Float,
        halfWidth: Float,
        color: FloatArray,
        segments: Int,
        eye: FloatArray
    ) {
        var prev = ringPoint(center, u, w, radius, 0f)
        for (s in 1..segments) {
            val ang = (s.toFloat() / segments.toFloat()) * 2f * Math.PI.toFloat()
            val cur = ringPoint(center, u, w, radius, ang)
            gRibbon(prev, cur, halfWidth, color, eye)
            prev = cur
        }
    }

    private fun ringPoint(center: FloatArray, u: FloatArray, w: FloatArray, radius: Float, ang: Float): FloatArray {
        val ca = cos(ang) * radius
        val sa = sin(ang) * radius
        return floatArrayOf(
            center[0] + u[0] * ca + w[0] * sa,
            center[1] + u[1] * ca + w[1] * sa,
            center[2] + u[2] * ca + w[2] * sa
        )
    }

    private fun gCone(base: FloatArray, tip: FloatArray, dir: FloatArray, radius: Float, color: FloatArray) {
        val helper = if (abs(dir[1]) < 0.9f) floatArrayOf(0f, 1f, 0f) else floatArrayOf(1f, 0f, 0f)
        val u = normalize(cross(dir, helper))
        val w = normalize(cross(dir, u))
        val segments = 18
        val capColor = floatArrayOf(color[0] * 0.72f, color[1] * 0.72f, color[2] * 0.72f, color[3])
        var prev = ringPoint(base, u, w, radius, 0f)
        for (s in 1..segments) {
            val ang = (s.toFloat() / segments.toFloat()) * 2f * Math.PI.toFloat()
            val cur = ringPoint(base, u, w, radius, ang)
            gTri(tip, prev, cur, color)
            gTri(base, cur, prev, capColor)
            prev = cur
        }
    }

    private fun gCube(center: FloatArray, half: Float, color: FloatArray) {
        val cx = center[0]
        val cy = center[1]
        val cz = center[2]
        fun p(x: Int, y: Int, z: Int) = floatArrayOf(
            cx + x * half, cy + y * half, cz + z * half
        )
        fun shade(factor: Float): FloatArray =
            floatArrayOf(color[0] * factor, color[1] * factor, color[2] * factor, color[3])
        // +X, -X
        gQuad(p(1, -1, -1), p(1, 1, -1), p(1, 1, 1), p(1, -1, 1), shade(0.86f))
        gQuad(p(-1, -1, 1), p(-1, 1, 1), p(-1, 1, -1), p(-1, -1, -1), shade(0.70f))
        // +Y, -Y
        gQuad(p(-1, 1, -1), p(-1, 1, 1), p(1, 1, 1), p(1, 1, -1), shade(1.0f))
        gQuad(p(-1, -1, 1), p(-1, -1, -1), p(1, -1, -1), p(1, -1, 1), shade(0.62f))
        // +Z, -Z
        gQuad(p(-1, -1, 1), p(1, -1, 1), p(1, 1, 1), p(-1, 1, 1), shade(0.92f))
        gQuad(p(1, -1, -1), p(-1, -1, -1), p(-1, 1, -1), p(1, 1, -1), shade(0.76f))
    }

    private fun buildGizmo(packet: RenderPacket) {
        gizmoCount = 0
        if (packet.tool == TOOL_SELECT) return
        if (packet.pivot[3] < 0.5f) return

        val pivot = floatArrayOf(packet.pivot[0], packet.pivot[1], packet.pivot[2])
        val length = GizmoSpec.length(packet.cameraDistance)
        val halfWidth = max(0.0022f, packet.cameraDistance * 0.0023f)

        val v = packet.view
        val right = floatArrayOf(v[0], v[4], v[8])
        val up = floatArrayOf(v[1], v[5], v[9])
        val eye = eyeFromView(v)
        val highlight = packet.highlightAxis

        val axisColors = arrayOf(
            floatArrayOf(1.0f, 0.21f, 0.33f, 1f),
            floatArrayOf(0.55f, 0.84f, 0.15f, 1f),
            floatArrayOf(0.18f, 0.50f, 1.0f, 1f)
        )
        val highlightColor = floatArrayOf(1.0f, 0.93f, 0.45f, 1f)
        val centerNormal = floatArrayOf(0.90f, 0.90f, 0.90f, 0.96f)
        val axes = arrayOf(
            floatArrayOf(1f, 0f, 0f),
            floatArrayOf(0f, 1f, 0f),
            floatArrayOf(0f, 0f, 1f)
        )

        fun along(dir: FloatArray, factor: Float) = floatArrayOf(
            pivot[0] + dir[0] * length * factor,
            pivot[1] + dir[1] * length * factor,
            pivot[2] + dir[2] * length * factor
        )

        for (i in 0..2) {
            val axis = i + 1
            val color = if (highlight == axis) highlightColor else axisColors[i]
            val dir = axes[i]
            when (packet.tool) {
                TOOL_MOVE -> {
                    gRibbon(along(dir, GizmoSpec.MOVE_SHAFT_START), along(dir, GizmoSpec.MOVE_CONE_BASE), halfWidth, color, eye)
                    gCone(along(dir, GizmoSpec.MOVE_CONE_BASE), along(dir, 1.0f), dir, length * GizmoSpec.MOVE_CONE_RADIUS, color)
                }
                TOOL_ROTATE -> {
                    val helper = if (abs(dir[1]) < 0.9f) floatArrayOf(0f, 1f, 0f) else floatArrayOf(1f, 0f, 0f)
                    val u = normalize(cross(dir, helper))
                    val w = cross(dir, u)
                    gCircle(pivot, u, w, length * GizmoSpec.ROTATE_RING, halfWidth * 1.1f, color, 64, eye)
                }
                TOOL_SCALE -> {
                    gRibbon(along(dir, GizmoSpec.SCALE_SHAFT_START), along(dir, GizmoSpec.SCALE_SHAFT_END), halfWidth, color, eye)
                    gCube(along(dir, GizmoSpec.SCALE_CUBE_CENTER), length * GizmoSpec.SCALE_CUBE_HALF, color)
                }
            }
        }

        val centerColor = if (highlight == 0) highlightColor else centerNormal
        when (packet.tool) {
            TOOL_MOVE -> {
                gCircle(pivot, right, up, length * GizmoSpec.CENTER_RADIUS, halfWidth, centerColor, 32, eye)
            }
            TOOL_ROTATE -> {
                val outerColor = if (highlight == 0) highlightColor else floatArrayOf(0.92f, 0.92f, 0.92f, 0.95f)
                gCircle(pivot, right, up, length * GizmoSpec.ROTATE_OUTER, halfWidth, outerColor, 72, eye)
                gCircle(pivot, right, up, length * 0.055f, halfWidth, centerColor, 28, eye)
            }
            TOOL_SCALE -> {
                gCube(pivot, length * GizmoSpec.CENTER_HALF, centerColor)
            }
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
            -(m[0] * m[12] + m[4] * m[13] + m[8] * m[14]),
            -(m[1] * m[12] + m[5] * m[13] + m[9] * m[14]),
            -(m[2] * m[12] + m[6] * m[13] + m[10] * m[14])
        )
    }

    private fun sub3(a: FloatArray, b: FloatArray): FloatArray =
        floatArrayOf(a[0] - b[0], a[1] - b[1], a[2] - b[2])

    private fun length3(a: FloatArray): Float =
        sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2])

    private fun cross(a: FloatArray, b: FloatArray): FloatArray {
        return floatArrayOf(
            a[1] * b[2] - a[2] * b[1],
            a[2] * b[0] - a[0] * b[2],
            a[0] * b[1] - a[1] * b[0]
        )
    }

    private fun normalize(a: FloatArray): FloatArray {
        val length = length3(a)
        if (length < 1.0e-6f) return floatArrayOf(0f, 0f, 0f)
        return floatArrayOf(a[0] / length, a[1] / length, a[2] / length)
    }

    private fun floatBuffer(data: FloatArray, count: Int = data.size) =
        ByteBuffer.allocateDirect(count * 4).order(ByteOrder.nativeOrder()).asFloatBuffer().apply {
            put(data, 0, count)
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
