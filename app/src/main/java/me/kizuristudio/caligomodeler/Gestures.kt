package me.kizuristudio.caligomodeler

import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.input.pointer.PointerEventType
import androidx.compose.ui.input.pointer.PointerInputScope
import androidx.compose.ui.input.pointer.isSecondaryPressed
import androidx.compose.ui.input.pointer.isTertiaryPressed
import kotlin.math.abs
import kotlin.math.hypot

data class MarqueeRect(val x0: Float, val y0: Float, val x1: Float, val y1: Float) {
    val left: Float get() = minOf(x0, x1)
    val top: Float get() = minOf(y0, y1)
    val right: Float get() = maxOf(x0, x1)
    val bottom: Float get() = maxOf(y0, y1)
}

/**
 * Scroll wheel zoom, independent from the drag gesture so a mouse wheel works while hovering.
 */
suspend fun PointerInputScope.editorScrollZoom(vm: EditorViewModel) {
    awaitPointerEventScope {
        while (true) {
            val event = awaitPointerEvent()
            if (event.type == PointerEventType.Scroll) {
                val change = event.changes.firstOrNull() ?: continue
                val dy = change.scrollDelta.y
                if (dy != 0f) {
                    vm.zoom(if (dy < 0f) 1.15f else 1f / 1.15f)
                    change.consume()
                }
            }
        }
    }
}

/**
 * Viewport input, desktop style:
 * - Dragging on a gizmo handle transforms along that handle. Dragging anywhere else orbits.
 * - Two fingers pan and pinch zoom, in every tool.
 * - Mouse or stylus: secondary button drags orbit, middle button drags pan.
 * - Select tool: tap picks. Marquee armed: drag selects a box. Loop cut armed: tap on an edge.
 * - Knife armed: taps add cut points and two fingers still pan and zoom.
 * - Cursor pick armed: tap snaps the 3D cursor to the nearest magnetic target.
 */
suspend fun PointerInputScope.editorGestures(
    vm: EditorViewModel,
    onMarquee: (MarqueeRect?) -> Unit
) {
    awaitEachGesture {
        val first = awaitFirstDown(requireUnconsumed = false)
        val downButtons = currentEvent.buttons
        val rightDrag = downButtons.isSecondaryPressed && !downButtons.isTertiaryPressed
        val middleDrag = downButtons.isTertiaryPressed
        val slop = viewConfiguration.touchSlop
        val downX = first.position.x
        val downY = first.position.y
        var lastX = downX
        var lastY = downY
        var moved = false
        var twoFinger = false
        var transforming = false
        var orbiting = false
        var panning = false
        var marquee = false
        var cutting = false
        val bisectDrag = !vm.sculptMode && !vm.paintMode && vm.bisectArmed && !rightDrag && !middleDrag
        val knifeMode = !vm.sculptMode && !vm.paintMode && vm.knifeArmed && !rightDrag && !middleDrag
        val cursorMode = !vm.sculptMode && !vm.paintMode && vm.cursorPickArmed && !rightDrag && !middleDrag
        var lastCentroid: Offset? = null
        var lastSpan = 0f

        var pendingKind = -1
        var pendingAxis = 0
        if (!vm.sculptMode && !vm.paintMode && vm.tool != TOOL_SELECT && !rightDrag && !middleDrag && !bisectDrag &&
            !knifeMode && !cursorMode) {
            val hit = vm.hitGizmo(downX, downY)
            if (hit >= 0) {
                pendingKind = vm.tool - 1
                pendingAxis = hit
            }
        }
        var sculptPending = vm.sculptMode && !rightDrag && !middleDrag
        var sculpting = false
        var paintPending = vm.paintMode && !rightDrag && !middleDrag
        var paintTouching = false
        var painting = false

        while (true) {
            val event = awaitPointerEvent()
            if (event.type == PointerEventType.Scroll) continue
            val pressed = event.changes.filter { it.pressed }
            if (pressed.isEmpty()) break
            if (pressed.size >= 2) {
                sculptPending = false
                if (sculpting) {
                    vm.endSculpt(true)
                    sculpting = false
                }
                paintPending = false
                if (painting) {
                    vm.endPaint(true)
                    painting = false
                }
                paintTouching = false
                if (transforming) {
                    vm.endTransform(true)
                    transforming = false
                    pendingKind = -1
                }
                if (marquee) {
                    marquee = false
                    onMarquee(null)
                }
                if (cutting) {
                    cutting = false
                    onMarquee(null)
                }
                moved = true
                twoFinger = true
                orbiting = false
                panning = false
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
                    if (dx != 0f || dy != 0f) vm.pan(dx, dy)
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
                        if (pendingKind >= 0 && !rightDrag && !middleDrag) {
                            if (vm.beginTransform(pendingKind, pendingAxis)) transforming = true
                        }
                        pendingKind = -1
                        if (sculptPending) {
                            sculptPending = false
                            sculpting = vm.beginSculpt(downX, downY)
                        }
                        if (paintPending) {
                            paintPending = false
                            paintTouching = true
                            painting = vm.beginPaint(downX, downY)
                        }
                        if (!transforming && !sculpting && !paintTouching) {
                            if (bisectDrag) {
                                cutting = true
                                onMarquee(MarqueeRect(downX, downY, x, y))
                            } else if (middleDrag) {
                                panning = true
                            } else if (rightDrag) {
                                orbiting = true
                            } else if (vm.tool == TOOL_SELECT && vm.marqueeArmed && !knifeMode && !cursorMode) {
                                marquee = true
                                onMarquee(MarqueeRect(downX, downY, x, y))
                            } else if (!knifeMode && !cursorMode) {
                                orbiting = true
                            }
                        }
                    }
                    if (painting) {
                        vm.paintDrag(x, y)
                    } else if (sculpting) {
                        vm.sculptDrag(x, y)
                    } else if (transforming) {
                        vm.dragTransform(dx, dy)
                    } else if (cutting) {
                        onMarquee(MarqueeRect(downX, downY, x, y))
                    } else if (marquee) {
                        onMarquee(MarqueeRect(downX, downY, x, y))
                    } else if (orbiting) {
                        vm.orbit(dx, dy)
                    } else if (panning) {
                        vm.pan(dx, dy)
                    }
                    lastX = x
                    lastY = y
                }
                change.consume()
            }
        }

        if (sculptPending && !moved && !twoFinger) {
            sculptPending = false
            if (vm.beginSculpt(downX, downY)) {
                vm.endSculpt(true)
            }
        }
        if (paintPending && !moved && !twoFinger) {
            paintPending = false
            if (vm.beginPaint(downX, downY)) {
                vm.endPaint(true)
            }
        }
        if (painting) {
            vm.endPaint(true)
        }
        if (sculpting) {
            vm.endSculpt(true)
        }
        if (transforming) {
            vm.endTransform(true)
        }
        if (cutting) {
            onMarquee(null)
            vm.bisect(downX, downY, lastX, lastY)
        } else if (marquee) {
            onMarquee(null)
            vm.boxSelect(downX, downY, lastX, lastY)
        } else if (!moved && !twoFinger && !vm.sculptMode && !vm.paintMode && !rightDrag && !middleDrag) {
            if (vm.knifeArmed) {
                vm.knifeTap(downX, downY)
            } else if (vm.cursorPickArmed) {
                vm.placeCursorAt(downX, downY)
            } else if (vm.tool == TOOL_SELECT && !vm.bisectArmed) {
                vm.tap(downX, downY)
            }
        }
    }
}
