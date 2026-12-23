package me.kizuristudio.caligomodeler

import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.input.pointer.PointerInputScope
import androidx.compose.ui.input.pointer.awaitPointerEvent
import kotlin.math.abs
import kotlin.math.hypot

data class MarqueeRect(val x0: Float, val y0: Float, val x1: Float, val y1: Float) {
    val left: Float get() = minOf(x0, x1)
    val top: Float get() = minOf(y0, y1)
    val right: Float get() = maxOf(x0, x1)
    val bottom: Float get() = maxOf(y0, y1)
}

/**
 * Touch grammar of the viewport:
 * - Select tool: tap picks, drag orbits, two fingers pan and pinch zoom.
 * - Marquee armed: drag draws a selection box instead of orbiting.
 * - Loop cut armed: tap on an edge inserts a loop.
 * - Transform tools: drag on the gizmo axis locks that axis, elsewhere uses the selected axis chip.
 * - Transform tools: two fingers orbit and pinch zoom.
 */
suspend fun PointerInputScope.editorGestures(
    vm: EditorViewModel,
    onMarquee: (MarqueeRect?) -> Unit
) {
    awaitEachGesture {
        val first = awaitFirstDown(requireUnconsumed = false)
        val slop = viewConfiguration.touchSlop
        val downX = first.position.x
        val downY = first.position.y
        var lastX = downX
        var lastY = downY
        var moved = false
        var twoFinger = false
        var transforming = false
        var orbiting = false
        var marquee = false
        var lastCentroid: Offset? = null
        var lastSpan = 0f

        var pendingKind = -1
        var pendingAxis = 0
        if (vm.tool != TOOL_SELECT && vm.canTransform()) {
            val hit = vm.hitGizmo(downX, downY)
            pendingKind = vm.tool - 1
            pendingAxis = if (hit >= 0) hit else vm.axis
        }

        while (true) {
            val event = awaitPointerEvent()
            val pressed = event.changes.filter { it.pressed }
            if (pressed.isEmpty()) break
            if (pressed.size >= 2) {
                if (transforming) {
                    vm.endTransform(true)
                    transforming = false
                    pendingKind = -1
                }
                if (marquee) {
                    marquee = false
                    onMarquee(null)
                }
                moved = true
                twoFinger = true
                orbiting = false
                var sumX = 0f
                var sumY = 0f
                for (change in pressed) {
                    sumX += change.position.x
                    sumY += change.position.y
                }
                val centroid = Offset(sumX / pressed.size, sumY / pressed.size)
                var spanSum = 0f
                for (change in pressed) {
                    spanSum += hypot(change.position.x - centroid.x, change.position.y - centroid.y)
                }
                val span = spanSum / pressed.size
                val prevCentroid = lastCentroid
                val prevSpan = lastSpan
                lastCentroid = centroid
                lastSpan = span
                if (prevCentroid != null && prevSpan > 1f) {
                    val dx = centroid.x - prevCentroid.x
                    val dy = centroid.y - prevCentroid.y
                    if (dx != 0f || dy != 0f) {
                        if (vm.tool == TOOL_SELECT) vm.pan(dx, dy) else vm.orbit(dx, dy)
                    }
                    if (span > 1f) {
                        val factor = span / prevSpan
                        if (abs(factor - 1f) > 0.0005f) vm.zoom(factor)
                    }
                }
                for (change in pressed) change.consume()
            } else {
                val change = pressed[0]
                val x = change.position.x
                val y = change.position.y
                if (!twoFinger) {
                    val dx = x - lastX
                    val dy = y - lastY
                    if (!moved && hypot(x - downX, y - downY) > slop) {
                        moved = true
                        if (pendingKind >= 0) {
                            if (vm.beginTransform(pendingKind, pendingAxis)) transforming = true
                            pendingKind = -1
                        }
                        if (!transforming) {
                            if (vm.tool == TOOL_SELECT && vm.marqueeArmed) {
                                marquee = true
                                onMarquee(MarqueeRect(downX, downY, x, y))
                            } else {
                                orbiting = true
                            }
                        }
                    }
                    if (transforming) {
                        vm.dragTransform(dx, dy)
                    } else if (marquee) {
                        onMarquee(MarqueeRect(downX, downY, x, y))
                    } else if (orbiting) {
                        vm.orbit(dx, dy)
                    }
                    lastX = x
                    lastY = y
                }
                change.consume()
            }
        }

        if (transforming) {
            vm.endTransform(true)
        }
        if (marquee) {
            onMarquee(null)
            vm.boxSelect(downX, downY, lastX, lastY)
        } else if (!moved && !twoFinger && vm.tool == TOOL_SELECT) {
            vm.tap(downX, downY)
        }
    }
}
