package me.kizuristudio.caligomodeler

import android.provider.Settings
import androidx.activity.compose.BackHandler
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.width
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
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.unit.dp

private const val SPLASH_FADE_IN_END = 0.70f
private const val SPLASH_FADE_OUT_START = 1.85f
private const val SPLASH_DURATION = 2.45f
private const val SPLASH_HOLD_FRAME = 1.60f

private val SPLASH_INK = Color(0xFF161411)

private fun smooth01(value: Float): Float {
    val t = value.coerceIn(0f, 1f)
    return t * t * (3f - 2f * t)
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
    val logoIn = if (reduceMotion) 1f else smooth01(t / SPLASH_FADE_IN_END)
    val overlayOut = if (reduceMotion) 1f else 1f - smooth01((t - SPLASH_FADE_OUT_START) / (SPLASH_DURATION - SPLASH_FADE_OUT_START))

    BoxWithConstraints(
        modifier = Modifier
            .fillMaxSize()
            .graphicsLayer { alpha = overlayOut }
            .background(SPLASH_INK)
            .pointerInput(Unit) {
                awaitPointerEventScope {
                    while (true) {
                        val event = awaitPointerEvent()
                        event.changes.forEach { it.consume() }
                    }
                }
            }
    ) {
        val logoWidth = (maxWidth * 0.44f).coerceIn(240.dp, 440.dp)
        Image(
            painter = painterResource(R.drawable.kizuri_logo_horizontal),
            contentDescription = null,
            contentScale = ContentScale.Fit,
            modifier = Modifier
                .align(Alignment.Center)
                .width(logoWidth)
                .graphicsLayer {
                    alpha = logoIn
                    val s = 0.98f + 0.02f * logoIn
                    scaleX = s
                    scaleY = s
                }
        )
    }
}
