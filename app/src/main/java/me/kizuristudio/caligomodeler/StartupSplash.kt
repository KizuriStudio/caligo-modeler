package me.kizuristudio.caligomodeler

import android.provider.Settings
import androidx.activity.compose.BackHandler
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.runtime.withFrameNanos
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.drawscope.scale
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlin.math.cos
import kotlin.math.max
import kotlin.math.sin

private const val SPLASH_HOLD_FRAME = 1.62f
private const val SPLASH_SLIDE_START = 1.78f
private const val SPLASH_DURATION = 2.26f

// Corners of a unit cube, bit 0 = x, bit 1 = y, bit 2 = z.
private val CUBE_CORNERS = arrayOf(
    floatArrayOf(-1f, -1f, -1f),
    floatArrayOf(1f, -1f, -1f),
    floatArrayOf(-1f, 1f, -1f),
    floatArrayOf(1f, 1f, -1f),
    floatArrayOf(-1f, -1f, 1f),
    floatArrayOf(1f, -1f, 1f),
    floatArrayOf(-1f, 1f, 1f),
    floatArrayOf(1f, 1f, 1f)
)

// Bottom loop, top loop, then the four vertical edges.
private val CUBE_EDGES = arrayOf(
    intArrayOf(0, 1), intArrayOf(1, 5), intArrayOf(5, 4), intArrayOf(4, 0),
    intArrayOf(2, 3), intArrayOf(3, 7), intArrayOf(7, 6), intArrayOf(6, 2),
    intArrayOf(0, 2), intArrayOf(1, 3), intArrayOf(4, 6), intArrayOf(5, 7)
)

private val CUBE_FACES = arrayOf(
    intArrayOf(0, 1, 5, 4), intArrayOf(2, 6, 7, 3),
    intArrayOf(0, 2, 3, 1), intArrayOf(4, 5, 7, 6),
    intArrayOf(0, 4, 6, 2), intArrayOf(1, 3, 7, 5)
)

private fun clamp01(value: Float): Float = value.coerceIn(0f, 1f)

private fun smoothStep(edge0: Float, edge1: Float, x: Float): Float {
    val t = clamp01((x - edge0) / (edge1 - edge0))
    return t * t * (3f - 2f * t)
}

private fun easeOutCubic(edge0: Float, edge1: Float, x: Float): Float {
    val t = clamp01((x - edge0) / (edge1 - edge0))
    val inv = 1f - t
    return 1f - inv * inv * inv
}

private fun easeInCubic(edge0: Float, edge1: Float, x: Float): Float {
    val t = clamp01((x - edge0) / (edge1 - edge0))
    return t * t * t
}

private fun easeOutBack(edge0: Float, edge1: Float, x: Float): Float {
    val t = clamp01((x - edge0) / (edge1 - edge0))
    val c1 = 1.70158f
    val c3 = c1 + 1f
    val inv = t - 1f
    return 1f + c3 * inv * inv * inv + c1 * inv * inv
}

private class SplashCamera(val yaw: Float, val pitch: Float, val cx: Float, val cy: Float, val focal: Float) {
    fun project(x: Float, y: Float, z: Float): FloatArray {
        val cyaw = cos(yaw)
        val syaw = sin(yaw)
        val x1 = x * cyaw + z * syaw
        val z1 = -x * syaw + z * cyaw
        val cp = cos(pitch)
        val sp = sin(pitch)
        val y2 = y * cp - z1 * sp
        val z2 = y * sp + z1 * cp
        val s = focal / (6.4f - z2)
        return floatArrayOf(cx + x1 * s, cy - y2 * s, z2)
    }
}

@Composable
fun StartupSplash(onFinished: () -> Unit) {
    val context = LocalContext.current
    val reduceMotion = remember {
        try {
            Settings.Global.getFloat(context.contentResolver, Settings.Global.ANIMATOR_DURATION_SCALE, 1f) == 0f
        } catch (e: Exception) {
            false
        }
    }
    val finish by rememberUpdatedState(onFinished)
    BackHandler(enabled = true) { }
    var time by remember { mutableFloatStateOf(if (reduceMotion) SPLASH_HOLD_FRAME else 0f) }

    LaunchedEffect(Unit) {
        val start = withFrameNanos { it }
        val duration = if (reduceMotion) 1.25f else SPLASH_DURATION
        while (true) {
            val now = withFrameNanos { it }
            val elapsed = (now - start) / 1_000_000_000f
            if (!reduceMotion) time = elapsed.coerceAtMost(SPLASH_DURATION)
            if (elapsed >= duration) break
        }
        finish()
    }

    val t = time
    val slide = if (reduceMotion) 0f else easeInCubic(SPLASH_SLIDE_START, SPLASH_DURATION, t)
    val titleReveal = easeOutBack(0.28f, 0.70f, t)
    val titleAlpha = clamp01((t - 0.28f) / 0.16f)
    val subtitleReveal = easeOutCubic(0.50f, 0.82f, t)

    Box(
        modifier = Modifier
            .fillMaxSize()
            .graphicsLayer {
                translationY = -slide * size.height
                scaleX = 1f + 0.04f * slide
                scaleY = 1f + 0.04f * slide
                alpha = 1f
            }
            .pointerInput(Unit) {
                awaitPointerEventScope {
                    while (true) {
                        val event = awaitPointerEvent()
                        event.changes.forEach { it.consume() }
                    }
                }
            }
    ) {
        Canvas(modifier = Modifier.fillMaxSize()) {
            drawSplashScene(t)
        }
        Column(
            horizontalAlignment = Alignment.CenterHorizontally,
            modifier = Modifier
                .align(Alignment.BottomCenter)
                .padding(bottom = 34.dp)
        ) {
            Text(
                text = "Kizuri Studio",
                fontFamily = Bricolage,
                fontWeight = FontWeight.Bold,
                fontSize = 36.sp,
                letterSpacing = 0.2.sp,
                color = Kz.Paper,
                modifier = Modifier.graphicsLayer {
                    alpha = titleAlpha
                    translationY = (1f - titleReveal) * 26.dp.toPx()
                    val s = 0.86f + 0.14f * titleReveal
                    scaleX = s
                    scaleY = s
                }
            )
            Spacer(modifier = Modifier.height(10.dp))
            Row(
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.Center,
                modifier = Modifier.graphicsLayer {
                    alpha = clamp01((t - 0.50f) / 0.14f)
                    translationY = (1f - subtitleReveal) * 10.dp.toPx()
                }
            ) {
                Box(
                    modifier = Modifier
                        .size(6.dp)
                        .background(Kz.Ember)
                )
                Spacer(modifier = Modifier.width(9.dp))
                Text(
                    text = "CALIGO MODELER",
                    fontFamily = PlexMono,
                    fontWeight = FontWeight.SemiBold,
                    fontSize = 11.sp,
                    letterSpacing = 3.sp,
                    color = Kz.PaperDim
                )
                Spacer(modifier = Modifier.width(12.dp))
                Box(
                    modifier = Modifier
                        .width(18.dp)
                        .height(1.dp)
                        .background(Kz.BorderStrong)
                )
                Spacer(modifier = Modifier.width(12.dp))
                Text(
                    text = "ESTÚDIO 3D",
                    fontFamily = PlexMono,
                    fontWeight = FontWeight.Medium,
                    fontSize = 11.sp,
                    letterSpacing = 3.sp,
                    color = Kz.Muted
                )
            }
        }
    }
}

private fun DrawScope.drawSplashScene(t: Float) {
    val w = size.width
    val h = size.height
    val unit = max(w, h)

    // Deep neutral backdrop with a soft lift around the mark.
    drawRect(
        brush = Brush.radialGradient(
            colors = listOf(Color(0xFF262626), Color(0xFF1A1A1A), Color(0xFF111111)),
            center = Offset(w * 0.5f, h * 0.40f),
            radius = unit * 0.78f
        )
    )

    val cx = w * 0.5f
    val cy = h * 0.375f
    val focal = minOf(w, h) * 1.12f
    val yaw = -0.98f + 0.72f * easeOutCubic(0.0f, 1.25f, t) + 0.16f * t
    val pitch = 0.40f + 0.035f * sin(t * 1.1f)
    val camera = SplashCamera(yaw, pitch, cx, cy, focal)

    val emblemScale = easeOutBack(0.0f, 0.50f, t)
    if (emblemScale <= 0.01f) return
    val intro = easeOutCubic(0.0f, 0.35f, t)
    scale(emblemScale, emblemScale, Offset(cx, cy)) {
        drawSplashGrid(camera, intro)
        drawSplashRings(camera, t)
        drawSplashCube(camera, t)
    }
}

private fun DrawScope.drawSplashGrid(camera: SplashCamera, intro: Float) {
    val extent = 3.4f
    val step = 0.4f
    val lines = (extent / step).toInt()
    val baseAlpha = intro * 0.12f
    for (i in -lines..lines) {
        val p = i * step
        val alongX0 = camera.project(-extent, -1.02f, p)
        val alongX1 = camera.project(extent, -1.02f, p)
        val across = 1f - (kotlin.math.abs(p) / extent) * 0.55f
        drawLine(
            color = Kz.Paper.copy(alpha = baseAlpha * 0.72f * across),
            start = Offset(alongX0[0], alongX0[1]),
            end = Offset(alongX1[0], alongX1[1]),
            strokeWidth = 1.dp.toPx()
        )
        val alongZ0 = camera.project(p, -1.02f, -extent)
        val alongZ1 = camera.project(p, -1.02f, extent)
        drawLine(
            color = Kz.Paper.copy(alpha = baseAlpha * across),
            start = Offset(alongZ0[0], alongZ0[1]),
            end = Offset(alongZ1[0], alongZ1[1]),
            strokeWidth = 1.dp.toPx()
        )
    }
    // Axis stubs on the ground plane, in the viewport axis colors.
    if (intro > 0.01f) {
        val ox = camera.project(0f, -1.02f, 0f)
        val ex = camera.project(1.5f, -1.02f, 0f)
        val ez = camera.project(0f, -1.02f, 1.5f)
        drawLine(
            color = Kz.AxisX.copy(alpha = 0.55f * intro),
            start = Offset(ox[0], ox[1]),
            end = Offset(ex[0], ex[1]),
            strokeWidth = 1.4.dp.toPx(),
            cap = StrokeCap.Round
        )
        drawLine(
            color = Kz.AxisZ.copy(alpha = 0.55f * intro),
            start = Offset(ox[0], ox[1]),
            end = Offset(ez[0], ez[1]),
            strokeWidth = 1.4.dp.toPx(),
            cap = StrokeCap.Round
        )
    }
}

private fun DrawScope.drawSplashRings(camera: SplashCamera, t: Float) {
    val ringAppear = smoothStep(0.16f, 0.48f, t)
    if (ringAppear <= 0.001f) return
    val arcAppear = smoothStep(0.24f, 0.62f, t)

    // Horizontal rotation ring in the XZ plane.
    val radiusA = 2.10f
    val segments = 72
    val pathA = Path()
    for (i in 0..segments) {
        val angle = (i.toFloat() / segments) * 6.2831853f
        val p = camera.project(cos(angle) * radiusA, 0f, sin(angle) * radiusA)
        if (i == 0) pathA.moveTo(p[0], p[1]) else pathA.lineTo(p[0], p[1])
    }
    drawPath(
        path = pathA,
        color = Kz.Paper.copy(alpha = 0.13f * ringAppear),
        style = Stroke(width = 1.dp.toPx())
    )
    if (arcAppear > 0.001f) {
        val startAngle = t * 2.1f
        val sweep = 1.15f
        val arcPath = Path()
        val steps = 18
        for (i in 0..steps) {
            val angle = startAngle + sweep * i.toFloat() / steps.toFloat()
            val p = camera.project(cos(angle) * radiusA, 0f, sin(angle) * radiusA)
            if (i == 0) arcPath.moveTo(p[0], p[1]) else arcPath.lineTo(p[0], p[1])
        }
        drawPath(
            path = arcPath,
            color = Kz.Ember.copy(alpha = 0.92f * arcAppear),
            style = Stroke(width = 2.dp.toPx(), cap = StrokeCap.Round)
        )
        val head = camera.project(
            cos(startAngle + sweep) * radiusA, 0f, sin(startAngle + sweep) * radiusA
        )
        drawCircle(
            color = Kz.Ember.copy(alpha = arcAppear),
            radius = 2.6.dp.toPx(),
            center = Offset(head[0], head[1])
        )
    }

    // Vertical ring in the XY plane, quieter and counter rotating.
    val radiusB = 2.32f
    val pathB = Path()
    for (i in 0..segments) {
        val angle = (i.toFloat() / segments) * 6.2831853f
        val p = camera.project(cos(angle) * radiusB, sin(angle) * radiusB, 0f)
        if (i == 0) pathB.moveTo(p[0], p[1]) else pathB.lineTo(p[0], p[1])
    }
    drawPath(
        path = pathB,
        color = Kz.Paper.copy(alpha = 0.07f * ringAppear),
        style = Stroke(width = 1.dp.toPx())
    )
    if (arcAppear > 0.001f) {
        val startAngle = 2.2f - t * 1.55f
        val sweep = -0.7f
        val arcPath = Path()
        val steps = 14
        for (i in 0..steps) {
            val angle = startAngle + sweep * i.toFloat() / steps.toFloat()
            val p = camera.project(cos(angle) * radiusB, sin(angle) * radiusB, 0f)
            if (i == 0) arcPath.moveTo(p[0], p[1]) else arcPath.lineTo(p[0], p[1])
        }
        drawPath(
            path = arcPath,
            color = Kz.Ember.copy(alpha = 0.55f * arcAppear),
            style = Stroke(width = 1.5.dp.toPx(), cap = StrokeCap.Round)
        )
    }
}

private fun DrawScope.drawSplashCube(camera: SplashCamera, t: Float) {
    val projected = Array(8) { i ->
        camera.project(CUBE_CORNERS[i][0], CUBE_CORNERS[i][1], CUBE_CORNERS[i][2])
    }

    // Subtle tinted faces on the side turned to the camera.
    val faceReveal = smoothStep(0.26f, 0.55f, t)
    if (faceReveal > 0.001f) {
        for (face in CUBE_FACES) {
            var cx3 = 0f
            var cy3 = 0f
            var cz3 = 0f
            for (idx in face) {
                cx3 += CUBE_CORNERS[idx][0]
                cy3 += CUBE_CORNERS[idx][1]
                cz3 += CUBE_CORNERS[idx][2]
            }
            val center = camera.project(cx3 / 4f, cy3 / 4f, cz3 / 4f)
            if (center[2] <= 0.15f) continue
            val path = Path()
            path.moveTo(projected[face[0]][0], projected[face[0]][1])
            for (k in 1 until face.size) {
                path.lineTo(projected[face[k]][0], projected[face[k]][1])
            }
            path.close()
            drawPath(path = path, color = Color(0xFFFF8C1A).copy(alpha = 0.055f * faceReveal))
            drawPath(path = path, color = Kz.Paper.copy(alpha = 0.022f * faceReveal))
        }
    }

    // Inner cube appears after the outer frame is complete, like a loop cut pass.
    val innerReveal = smoothStep(0.42f, 0.68f, t)
    if (innerReveal > 0.001f) {
        for ((edgeIndex, edge) in CUBE_EDGES.withIndex()) {
            val a = scalePoint(CUBE_CORNERS[edge[0]], 0.52f)
            val b = scalePoint(CUBE_CORNERS[edge[1]], 0.52f)
            val pa = camera.project(a[0], a[1], a[2])
            val pb = camera.project(b[0], b[1], b[2])
            val front = (pa[2] + pb[2]) * 0.5f > 0f
            val reveal = easeOutCubic(0.42f + edgeIndex * 0.008f, 0.58f + edgeIndex * 0.008f, t)
            if (reveal <= 0.001f) continue
            val end = Offset(pa[0] + (pb[0] - pa[0]) * reveal, pa[1] + (pb[1] - pa[1]) * reveal)
            drawLine(
                color = Kz.Ember.copy(alpha = (if (front) 0.30f else 0.10f) * innerReveal),
                start = Offset(pa[0], pa[1]),
                end = end,
                strokeWidth = 0.9.dp.toPx(),
                cap = StrokeCap.Round
            )
        }
    }

    // Outer wireframe draws edge by edge.
    for ((edgeIndex, edge) in CUBE_EDGES.withIndex()) {
        val pa = projected[edge[0]]
        val pb = projected[edge[1]]
        val start = 0.04f + edgeIndex * 0.023f
        val reveal = easeOutCubic(start, start + 0.20f, t)
        if (reveal <= 0.001f) continue
        val front = (pa[2] + pb[2]) * 0.5f > 0f
        val end = Offset(pa[0] + (pb[0] - pa[0]) * reveal, pa[1] + (pb[1] - pa[1]) * reveal)
        if (front) {
            drawLine(
                color = Kz.Ember.copy(alpha = 0.22f),
                start = Offset(pa[0], pa[1]),
                end = end,
                strokeWidth = 4.dp.toPx(),
                cap = StrokeCap.Round
            )
        }
        drawLine(
            color = Kz.Ember.copy(alpha = if (front) 0.96f else 0.36f),
            start = Offset(pa[0], pa[1]),
            end = end,
            strokeWidth = if (front) 1.7.dp.toPx() else 1.2.dp.toPx(),
            cap = StrokeCap.Round
        )
    }

    // Vertex points pop once the wire reaches them.
    for (i in projected.indices) {
        val vertexReveal = smoothStep(0.18f + i * 0.02f, 0.32f + i * 0.02f, t)
        if (vertexReveal <= 0.001f) continue
        val p = projected[i]
        val front = p[2] > 0f
        val radius = (if (front) 2.4f else 1.7f).dp.toPx() * (0.5f + 0.5f * vertexReveal)
        drawCircle(
            color = Kz.Ember.copy(alpha = (if (front) 1f else 0.45f) * vertexReveal),
            radius = radius,
            center = Offset(p[0], p[1])
        )
    }
}

private fun scalePoint(point: FloatArray, factor: Float): FloatArray =
    floatArrayOf(point[0] * factor, point[1] * factor, point[2] * factor)

