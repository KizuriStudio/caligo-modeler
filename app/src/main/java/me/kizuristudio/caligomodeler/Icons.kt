package me.kizuristudio.caligomodeler

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.layout.size
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Rect
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.StrokeJoin
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.unit.dp
import kotlin.math.cos
import kotlin.math.sin

enum class KIconKind {
    Undo, Redo, Frame, Target, Layers, Sliders, Folder, Close, Check, Plus, Minus,
    Trash, Copy, Eye, EyeOff, Chevron, Select, Move, Rotate, Scale, Marquee, Loop,
    Cube, Sphere, Cylinder, Cone, Torus, Plane, Pencil, Brush, Info, File,
    ZoomIn, ZoomOut, Perspective, Ortho, ArrowUp, ArrowDown
}

@Composable
fun KIcon(
    kind: KIconKind,
    modifier: Modifier = Modifier,
    tint: Color = Kz.Paper,
    size: Int = 18,
    stroke: Float = 1.9f
) {
    Canvas(modifier = modifier.size(size.dp)) {
        drawKIcon(kind, tint, stroke)
    }
}

private fun DrawScope.drawKIcon(kind: KIconKind, tint: Color, stroke: Float) {
    val s = size.minDimension / 24f
    val w = stroke * s
    val style = Stroke(width = w, cap = StrokeCap.Square, join = StrokeJoin.Miter)
    fun pt(x: Float, y: Float) = Offset(x * s, y * s)
    fun line(x0: Float, y0: Float, x1: Float, y1: Float) =
        drawLine(tint, pt(x0, y0), pt(x1, y1), strokeWidth = w, cap = StrokeCap.Square)
    fun poly(vararg coords: Float, close: Boolean = false) {
        val path = Path()
        path.moveTo(coords[0] * s, coords[1] * s)
        var i = 2
        while (i + 1 < coords.size) {
            path.lineTo(coords[i] * s, coords[i + 1] * s)
            i += 2
        }
        if (close) path.close()
        drawPath(path, tint, style = style)
    }
    fun circle(cx: Float, cy: Float, r: Float, filled: Boolean = false) {
        drawCircle(tint, radius = r * s, center = pt(cx, cy), style = if (filled) androidx.compose.ui.graphics.drawscope.Fill else style)
    }
    fun rect(x: Float, y: Float, rw: Float, rh: Float, filled: Boolean = false) {
        drawRect(
            tint,
            topLeft = pt(x, y),
            size = Size(rw * s, rh * s),
            style = if (filled) androidx.compose.ui.graphics.drawscope.Fill else style
        )
    }

    when (kind) {
        KIconKind.Undo -> {
            poly(8f, 6.5f, 4f, 10.5f, 8f, 14.5f)
            val p = Path()
            p.moveTo(4f * s, 10.5f * s)
            p.lineTo(14f * s, 10.5f * s)
            p.quadraticBezierTo(20f * s, 10.5f * s, 20f * s, 16.5f * s)
            drawPath(p, tint, style = style)
        }
        KIconKind.Redo -> {
            poly(16f, 6.5f, 20f, 10.5f, 16f, 14.5f)
            val p = Path()
            p.moveTo(20f * s, 10.5f * s)
            p.lineTo(10f * s, 10.5f * s)
            p.quadraticBezierTo(4f * s, 10.5f * s, 4f * s, 16.5f * s)
            drawPath(p, tint, style = style)
        }
        KIconKind.Frame -> {
            poly(4f, 9f, 4f, 4f, 9f, 4f)
            poly(15f, 4f, 20f, 4f, 20f, 9f)
            poly(20f, 15f, 20f, 20f, 15f, 20f)
            poly(9f, 20f, 4f, 20f, 4f, 15f)
        }
        KIconKind.Target -> {
            circle(12f, 12f, 6.5f)
            circle(12f, 12f, 1.6f, filled = true)
            line(12f, 2.5f, 12f, 5.5f)
            line(12f, 18.5f, 12f, 21.5f)
            line(2.5f, 12f, 5.5f, 12f)
            line(18.5f, 12f, 21.5f, 12f)
        }
        KIconKind.Layers -> {
            poly(12f, 3.5f, 21f, 8f, 12f, 12.5f, 3f, 8f, close = true)
            poly(3.5f, 12f, 12f, 16.5f, 20.5f, 12f)
            poly(3.5f, 16f, 12f, 20.5f, 20.5f, 16f)
        }
        KIconKind.Sliders -> {
            line(3.5f, 6.5f, 20.5f, 6.5f)
            line(3.5f, 12f, 20.5f, 12f)
            line(3.5f, 17.5f, 20.5f, 17.5f)
            circle(8f, 6.5f, 2.3f, filled = true)
            circle(16f, 12f, 2.3f, filled = true)
            circle(10f, 17.5f, 2.3f, filled = true)
        }
        KIconKind.Folder -> {
            val p = Path()
            p.moveTo(3f * s, 7f * s)
            p.lineTo(9f * s, 7f * s)
            p.lineTo(11f * s, 9.5f * s)
            p.lineTo(21f * s, 9.5f * s)
            p.lineTo(21f * s, 19.5f * s)
            p.lineTo(3f * s, 19.5f * s)
            p.close()
            drawPath(p, tint, style = style)
        }
        KIconKind.Close -> {
            line(6f, 6f, 18f, 18f)
            line(18f, 6f, 6f, 18f)
        }
        KIconKind.Check -> poly(5f, 12.5f, 10f, 17.5f, 19f, 7f)
        KIconKind.Plus -> {
            line(5f, 12f, 19f, 12f)
            line(12f, 5f, 12f, 19f)
        }
        KIconKind.Minus -> line(5f, 12f, 19f, 12f)
        KIconKind.Trash -> {
            line(4f, 7f, 20f, 7f)
            poly(9f, 7f, 9f, 4f, 15f, 4f, 15f, 7f)
            poly(6.5f, 7f, 7.5f, 20f, 16.5f, 20f, 17.5f, 7f)
            line(10f, 11f, 10f, 16.5f)
            line(14f, 11f, 14f, 16.5f)
        }
        KIconKind.Copy -> {
            rect(8.5f, 8.5f, 11.5f, 11.5f)
            poly(5f, 15.5f, 4f, 15.5f, 4f, 4f, 15.5f, 4f, 15.5f, 5f)
        }
        KIconKind.Eye -> {
            val p = Path()
            p.moveTo(2.5f * s, 12f * s)
            p.quadraticBezierTo(12f * s, 3f * s, 21.5f * s, 12f * s)
            p.quadraticBezierTo(12f * s, 21f * s, 2.5f * s, 12f * s)
            drawPath(p, tint, style = style)
            circle(12f, 12f, 3f)
        }
        KIconKind.EyeOff -> {
            val p = Path()
            p.moveTo(2.5f * s, 12f * s)
            p.quadraticBezierTo(12f * s, 3f * s, 21.5f * s, 12f * s)
            p.quadraticBezierTo(12f * s, 21f * s, 2.5f * s, 12f * s)
            drawPath(p, tint, style = style)
            circle(12f, 12f, 3f)
            line(4f, 4f, 20f, 20f)
        }
        KIconKind.Chevron -> poly(7f, 9.5f, 12f, 14.5f, 17f, 9.5f)
        KIconKind.ArrowUp -> poly(7f, 14.5f, 12f, 9.5f, 17f, 14.5f)
        KIconKind.ArrowDown -> poly(7f, 9.5f, 12f, 14.5f, 17f, 9.5f)
        KIconKind.Select -> {
            val p = Path()
            p.moveTo(5f * s, 3f * s)
            p.lineTo(5f * s, 19f * s)
            p.lineTo(9.5f * s, 15f * s)
            p.lineTo(12.5f * s, 21f * s)
            p.lineTo(15f * s, 19.7f * s)
            p.lineTo(12.2f * s, 13.8f * s)
            p.lineTo(18.2f * s, 13.8f * s)
            p.close()
            drawPath(p, tint, style = style)
            drawPath(p, tint)
        }
        KIconKind.Move -> {
            line(12f, 3f, 12f, 21f)
            line(3f, 12f, 21f, 12f)
            poly(9f, 6f, 12f, 3f, 15f, 6f)
            poly(9f, 18f, 12f, 21f, 15f, 18f)
            poly(6f, 9f, 3f, 12f, 6f, 15f)
            poly(18f, 9f, 21f, 12f, 18f, 15f)
        }
        KIconKind.Rotate -> {
            val cx = 12f
            val cy = 12f
            val r = 8f
            drawArc(
                color = tint,
                startAngle = 35f,
                sweepAngle = 270f,
                useCenter = false,
                topLeft = pt(cx - r, cy - r),
                size = Size(r * 2f * s, r * 2f * s),
                style = style
            )
            val endAngle = Math.toRadians(305.0)
            val ex = cx + r * cos(endAngle).toFloat()
            val ey = cy + r * sin(endAngle).toFloat()
            val dx = -sin(endAngle).toFloat()
            val dy = cos(endAngle).toFloat()
            val px = -dy
            val py = dx
            val tipX = ex + dx * 2.2f
            val tipY = ey + dy * 2.2f
            line(tipX, tipY, ex - dx * 1.4f + px * 2.4f, ey - dy * 1.4f + py * 2.4f)
            line(tipX, tipY, ex - dx * 1.4f - px * 2.4f, ey - dy * 1.4f - py * 2.4f)
        }
        KIconKind.Scale -> {
            rect(4f, 14f, 6f, 6f)
            line(10f, 14f, 19f, 5f)
            poly(13f, 5f, 19f, 5f, 19f, 11f)
        }
        KIconKind.Marquee -> {
            rect(4f, 5f, 16f, 14f)
            rect(2.6f, 3.6f, 2.8f, 2.8f, filled = true)
            rect(18.6f, 3.6f, 2.8f, 2.8f, filled = true)
            rect(2.6f, 17.6f, 2.8f, 2.8f, filled = true)
            rect(18.6f, 17.6f, 2.8f, 2.8f, filled = true)
        }
        KIconKind.Loop -> {
            rect(4f, 5f, 16f, 14f)
            line(12f, 5f, 12f, 19f)
            circle(12f, 12f, 1.6f, filled = true)
        }
        KIconKind.Cube -> {
            rect(4f, 9f, 11f, 11f)
            line(4f, 9f, 9f, 4f)
            line(15f, 9f, 20f, 4f)
            line(15f, 20f, 20f, 15f)
            poly(9f, 4f, 20f, 4f, 20f, 15f)
        }
        KIconKind.Sphere -> {
            circle(12f, 12f, 8f)
            drawOval(
                tint,
                topLeft = pt(4f, 8.5f),
                size = Size(16f * s, 7f * s),
                style = style
            )
            drawArc(
                tint,
                startAngle = 90f,
                sweepAngle = 180f,
                useCenter = false,
                topLeft = pt(8.5f, 4f),
                size = Size(7f * s, 16f * s),
                style = style
            )
        }
        KIconKind.Cylinder -> {
            drawOval(tint, topLeft = pt(7f, 4.5f), size = Size(10f * s, 5f * s), style = style)
            line(7f, 7f, 7f, 16.5f)
            line(17f, 7f, 17f, 16.5f)
            drawArc(
                tint,
                startAngle = 0f,
                sweepAngle = 180f,
                useCenter = false,
                topLeft = pt(7f, 14f),
                size = Size(10f * s, 5f * s),
                style = style
            )
        }
        KIconKind.Cone -> {
            line(12f, 4f, 5f, 16.5f)
            line(12f, 4f, 19f, 16.5f)
            drawOval(tint, topLeft = pt(5f, 14f), size = Size(14f * s, 5f * s), style = style)
        }
        KIconKind.Torus -> {
            drawOval(tint, topLeft = pt(3f, 7f), size = Size(18f * s, 10f * s), style = style)
            drawOval(tint, topLeft = pt(8f, 10f), size = Size(8f * s, 4f * s), style = style)
        }
        KIconKind.Plane -> {
            poly(4f, 16f, 10f, 8f, 20f, 8f, 14f, 16f, close = true)
            line(12f, 12f, 12f, 4f)
            poly(9.8f, 6.2f, 12f, 4f, 14.2f, 6.2f)
        }
        KIconKind.Pencil -> {
            poly(4f, 20f, 5.5f, 15f, 16f, 4.5f, 19.5f, 8f, 9f, 18.5f, close = true)
            line(13.5f, 7f, 17f, 10.5f)
        }
        KIconKind.Brush -> {
            line(20.5f, 4f, 11.5f, 13f)
            line(18.5f, 3.5f, 21f, 6f)
            poly(11.5f, 13f, 8f, 15f, 8.5f, 18f, 5.5f, 20.5f, 3.5f, 20.5f, 4f, 17.5f, 6.5f, 14.5f, 8.5f, 15.5f, close = true)
        }
        KIconKind.Info -> {
            circle(12f, 12f, 8.5f)
            line(12f, 11f, 12f, 16.5f)
            circle(12f, 7.8f, 1.2f, filled = true)
        }
        KIconKind.File -> {
            poly(6f, 3f, 14f, 3f, 19f, 8f, 19f, 21f, 6f, 21f, close = true)
            poly(14f, 3f, 14f, 8f, 19f, 8f)
        }
        KIconKind.ZoomIn -> {
            circle(10.5f, 10.5f, 5.8f)
            line(15f, 15f, 20.5f, 20.5f)
            line(8f, 10.5f, 13f, 10.5f)
            line(10.5f, 8f, 10.5f, 13f)
        }
        KIconKind.ZoomOut -> {
            circle(10.5f, 10.5f, 5.8f)
            line(15f, 15f, 20.5f, 20.5f)
            line(8f, 10.5f, 13f, 10.5f)
        }
        KIconKind.Perspective -> {
            poly(6.5f, 4.5f, 17.5f, 4.5f, 21f, 19.5f, 3f, 19.5f, close = true)
            line(5.4f, 9.5f, 18.6f, 9.5f)
            line(4.2f, 14.5f, 19.8f, 14.5f)
            line(9.4f, 4.5f, 8.1f, 19.5f)
            line(14.6f, 4.5f, 15.9f, 19.5f)
        }
        KIconKind.Ortho -> {
            rect(4.5f, 4.5f, 15f, 15f)
            line(9.5f, 4.5f, 9.5f, 19.5f)
            line(14.5f, 4.5f, 14.5f, 19.5f)
            line(4.5f, 9.5f, 19.5f, 9.5f)
            line(4.5f, 14.5f, 19.5f, 14.5f)
        }
    }
}
