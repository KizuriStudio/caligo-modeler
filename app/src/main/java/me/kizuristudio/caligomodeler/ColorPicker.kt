package me.kizuristudio.caligomodeler

import android.graphics.Color as AndroidColor
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.window.Dialog
import java.util.Locale
import kotlin.math.atan2
import kotlin.math.cos
import kotlin.math.hypot
import kotlin.math.min
import kotlin.math.roundToInt
import kotlin.math.sin

fun hsvToArgb(h: Float, s: Float, v: Float): Int {
    val hh = ((h % 360f) + 360f) % 360f
    return AndroidColor.HSVToColor(
        floatArrayOf(hh, s.coerceIn(0f, 1f), v.coerceIn(0f, 1f))
    )
}

fun argbToHex(argb: Int): String =
    String.format(Locale.US, "#%06X", argb and 0xFFFFFF)

private fun hexToHsv(hex: String): FloatArray {
    return try {
        val clean = if (hex.startsWith("#")) hex else "#$hex"
        val argb = AndroidColor.parseColor(clean)
        val hsv = FloatArray(3)
        AndroidColor.colorToHSV(argb, hsv)
        hsv
    } catch (e: Exception) {
        floatArrayOf(0f, 0f, 0.8f)
    }
}

@Composable
fun ColorPickerDialog(
    initialHex: String,
    recent: List<String>,
    onPreview: (String) -> Unit,
    onConfirm: (String) -> Unit,
    onDismiss: () -> Unit
) {
    val start = remember { hexToHsv(initialHex) }
    var hue by remember { mutableFloatStateOf(start[0]) }
    var sat by remember { mutableFloatStateOf(start[1]) }
    var value by remember { mutableFloatStateOf(start[2]) }

    val startArgb = remember { hsvToArgb(start[0], start[1], start[2]) }
    var hexText by remember {
        mutableStateOf(String.format(Locale.US, "%06X", startArgb and 0xFFFFFF))
    }
    var rText by remember { mutableStateOf(((startArgb shr 16) and 0xFF).toString()) }
    var gText by remember { mutableStateOf(((startArgb shr 8) and 0xFF).toString()) }
    var bText by remember { mutableStateOf((startArgb and 0xFF).toString()) }
    var hText by remember { mutableStateOf(hue.roundToInt().toString()) }
    var sText by remember { mutableStateOf((sat * 100f).roundToInt().toString()) }
    var vText by remember { mutableStateOf((value * 100f).roundToInt().toString()) }

    val originalColor = Color(hsvToArgb(start[0], start[1], start[2]))
    val currentArgb = hsvToArgb(hue, sat, value)
    val currentColor = Color(currentArgb)

    fun syncFields() {
        val argb = hsvToArgb(hue, sat, value)
        hexText = String.format(Locale.US, "%06X", argb and 0xFFFFFF)
        rText = ((argb shr 16) and 0xFF).toString()
        gText = ((argb shr 8) and 0xFF).toString()
        bText = (argb and 0xFF).toString()
        val hr = hue.roundToInt()
        hText = (if (hr >= 360) 0 else hr.coerceAtLeast(0)).toString()
        sText = (sat * 100f).roundToInt().coerceIn(0, 100).toString()
        vText = (value * 100f).roundToInt().coerceIn(0, 100).toString()
    }

    fun preview() {
        onPreview(argbToHex(hsvToArgb(hue, sat, value)))
    }

    fun pickWheel(h: Float, s: Float) {
        hue = ((h % 360f) + 360f) % 360f
        sat = s.coerceIn(0f, 1f)
        syncFields()
        preview()
    }

    fun editHex(raw: String) {
        val filtered = raw.uppercase().filter { it in "0123456789ABCDEF" }.take(6)
        hexText = filtered
        if (filtered.length == 6) {
            val hsv = hexToHsv("#$filtered")
            hue = hsv[0]
            sat = hsv[1]
            value = hsv[2]
            syncFields()
            preview()
        }
    }

    fun editRgb(channel: Int, raw: String) {
        val digits = raw.filter { it.isDigit() }.take(3)
        when (channel) {
            0 -> rText = digits
            1 -> gText = digits
            else -> bText = digits
        }
        if (digits.isEmpty()) return
        val n = digits.toIntOrNull() ?: return
        if (n > 255) return
        val r = if (channel == 0) n else rText.toIntOrNull() ?: return
        val g = if (channel == 1) n else gText.toIntOrNull() ?: return
        val b = if (channel == 2) n else bText.toIntOrNull() ?: return
        val argb = AndroidColor.rgb(r.coerceIn(0, 255), g.coerceIn(0, 255), b.coerceIn(0, 255))
        val hsv = FloatArray(3)
        AndroidColor.colorToHSV(argb, hsv)
        hue = hsv[0]
        sat = hsv[1]
        value = hsv[2]
        syncFields()
        when (channel) {
            0 -> rText = digits
            1 -> gText = digits
            else -> bText = digits
        }
        preview()
    }

    fun editHsv(channel: Int, raw: String) {
        val digits = raw.filter { it.isDigit() }.take(3)
        when (channel) {
            0 -> hText = digits
            1 -> sText = digits
            else -> vText = digits
        }
        if (digits.isEmpty()) return
        val n = digits.toIntOrNull() ?: return
        when (channel) {
            0 -> {
                if (n > 360) return
                hue = (n % 360).toFloat()
            }
            1 -> {
                if (n > 100) return
                sat = n / 100f
            }
            else -> {
                if (n > 100) return
                value = n / 100f
            }
        }
        syncFields()
        when (channel) {
            0 -> hText = digits
            1 -> sText = digits
            else -> vText = digits
        }
        preview()
    }

    Dialog(onDismissRequest = onDismiss) {
        Surface(
            shape = FlatShape,
            color = Kz.Panel,
            border = androidx.compose.foundation.BorderStroke(1.dp, Kz.BorderSoft),
            modifier = Modifier.width(360.dp)
        ) {
            Column {
                Box(
                    modifier = Modifier
                        .fillMaxWidth()
                        .background(Kz.InkLift)
                        .padding(horizontal = 12.dp, vertical = 8.dp)
                ) {
                    Text(
                        text = "Cor do objeto",
                        style = MaterialTheme.typography.titleSmall,
                        color = Kz.Paper
                    )
                }
                HDivider()
                Row(
                    modifier = Modifier
                        .fillMaxWidth()
                        .padding(10.dp),
                    horizontalArrangement = Arrangement.spacedBy(10.dp)
                ) {
                    ColorWheel(
                        hue = hue,
                        sat = sat,
                        value = value,
                        onPick = { h, s -> pickWheel(h, s) },
                        modifier = Modifier.size(164.dp)
                    )
                    Column(modifier = Modifier.weight(1f)) {
                        Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                            Column(modifier = Modifier.weight(1f)) {
                                FieldLabel("Antes")
                                Spacer(Modifier.height(2.dp))
                                Box(
                                    modifier = Modifier
                                        .fillMaxWidth()
                                        .height(20.dp)
                                        .background(originalColor, FlatShape)
                                        .border(1.dp, Kz.Border, FlatShape)
                                )
                            }
                            Column(modifier = Modifier.weight(1f)) {
                                FieldLabel("Novo")
                                Spacer(Modifier.height(2.dp))
                                Box(
                                    modifier = Modifier
                                        .fillMaxWidth()
                                        .height(20.dp)
                                        .background(currentColor, FlatShape)
                                        .border(1.dp, Kz.Border, FlatShape)
                                )
                            }
                        }

                        Spacer(Modifier.height(4.dp))
                        Row(verticalAlignment = Alignment.CenterVertically) {
                            Text(
                                text = "#",
                                style = TextStyle(
                                    fontFamily = PlexMono,
                                    fontWeight = FontWeight.SemiBold,
                                    fontSize = 12.sp,
                                    color = Kz.Muted
                                ),
                                modifier = Modifier.width(12.dp)
                            )
                            BasicTextField(
                                value = hexText,
                                onValueChange = { editHex(it) },
                                modifier = Modifier.weight(1f),
                                singleLine = true,
                                textStyle = TextStyle(
                                    fontFamily = PlexMono,
                                    fontWeight = FontWeight.Medium,
                                    fontSize = 12.sp,
                                    color = Kz.Paper
                                ),
                                cursorBrush = SolidColor(Kz.Ember),
                                decorationBox = { inner ->
                                    Box(
                                        modifier = Modifier
                                            .fillMaxWidth()
                                            .background(Kz.Input, FlatShape)
                                            .padding(horizontal = 6.dp, vertical = 3.dp),
                                        contentAlignment = Alignment.CenterStart
                                    ) { inner() }
                                }
                            )
                        }

                        Spacer(Modifier.height(4.dp))
                        Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                            ChannelField("R", rText, { editRgb(0, it) }, Modifier.weight(1f))
                            ChannelField("G", gText, { editRgb(1, it) }, Modifier.weight(1f))
                            ChannelField("B", bText, { editRgb(2, it) }, Modifier.weight(1f))
                        }
                        Spacer(Modifier.height(3.dp))
                        Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                            ChannelField("H", hText, { editHsv(0, it) }, Modifier.weight(1f))
                            ChannelField("S", sText, { editHsv(1, it) }, Modifier.weight(1f))
                            ChannelField("V", vText, { editHsv(2, it) }, Modifier.weight(1f))
                        }

                        Spacer(Modifier.height(4.dp))
                        FieldLabel("Valor")
                        Spacer(Modifier.height(1.dp))
                        ValueBar(
                            hue = hue,
                            sat = sat,
                            value = value,
                            onChange = { v ->
                                value = v
                                syncFields()
                                preview()
                            },
                            modifier = Modifier
                                .fillMaxWidth()
                                .height(20.dp)
                        )

                        Spacer(Modifier.height(4.dp))
                        Row(
                            modifier = Modifier
                                .fillMaxWidth(),
                            horizontalArrangement = Arrangement.spacedBy(4.dp),
                            verticalAlignment = Alignment.CenterVertically
                        ) {
                            Text(
                                text = "Recentes",
                                style = MaterialTheme.typography.labelSmall,
                                color = Kz.Muted,
                                maxLines = 1
                            )
                            Row(
                                modifier = Modifier
                                    .weight(1f)
                                    .horizontalScroll(rememberScrollState()),
                                horizontalArrangement = Arrangement.spacedBy(4.dp),
                                verticalAlignment = Alignment.CenterVertically
                            ) {
                            recent.take(8).forEach { hex ->
                                val argb = try {
                                    AndroidColor.parseColor(hex)
                                } catch (e: Exception) {
                                    0xFFCCCCCC.toInt()
                                }
                                Box(
                                    modifier = Modifier
                                        .size(17.dp)
                                        .clip(CircleShape)
                                        .background(Color(argb))
                                        .border(1.dp, Kz.BorderStrong, CircleShape)
                                        .clickable {
                                            val hsv = hexToHsv(hex)
                                            hue = hsv[0]
                                            sat = hsv[1]
                                            value = hsv[2]
                                            syncFields()
                                            preview()
                                        }
                                )
                            }
                            }
                        }
                    }
                }
                HDivider()
                Row(
                    modifier = Modifier
                        .fillMaxWidth()
                        .padding(start = 10.dp, end = 10.dp, top = 6.dp, bottom = 8.dp),
                    horizontalArrangement = Arrangement.End,
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    Spacer(Modifier.weight(1f))
                    FlatButton(text = "Cancelar", onClick = onDismiss)
                    Spacer(Modifier.width(6.dp))
                    FlatButton(
                        text = "Aplicar",
                        onClick = { onConfirm(argbToHex(hsvToArgb(hue, sat, value))) },
                        primary = true
                    )
                }
            }
        }
    }
}

@Composable
private fun ChannelField(
    label: String,
    text: String,
    onChange: (String) -> Unit,
    modifier: Modifier = Modifier
) {
    Column(modifier = modifier) {
        Text(
            text = label,
            style = MaterialTheme.typography.labelSmall,
            color = Kz.Muted,
            textAlign = TextAlign.Center,
            modifier = Modifier.fillMaxWidth()
        )
        Spacer(Modifier.height(2.dp))
        BasicTextField(
            value = text,
            onValueChange = onChange,
            modifier = Modifier.fillMaxWidth(),
            singleLine = true,
            textStyle = TextStyle(
                fontFamily = PlexMono,
                fontWeight = FontWeight.Medium,
                fontSize = 11.sp,
                color = Kz.Paper,
                textAlign = TextAlign.Center
            ),
            cursorBrush = SolidColor(Kz.Ember),
            decorationBox = { inner ->
                Box(
                    modifier = Modifier
                        .fillMaxWidth()
                        .background(Kz.Input, FlatShape)
                        .padding(horizontal = 2.dp, vertical = 3.dp),
                    contentAlignment = Alignment.Center
                ) { inner() }
            }
        )
    }
}

@Composable
private fun ColorWheel(
    hue: Float,
    sat: Float,
    value: Float,
    onPick: (Float, Float) -> Unit,
    modifier: Modifier = Modifier
) {
    val satState = rememberUpdatedState(sat)
    val onPickState = rememberUpdatedState(onPick)
    Canvas(
        modifier = modifier.pointerInput(Unit) {
            val w = size.width.toFloat().coerceAtLeast(1f)
            val h = size.height.toFloat().coerceAtLeast(1f)
            awaitEachGesture {
                val down = awaitFirstDown(requireUnconsumed = false)
                val cx = w * 0.5f
                val cy = h * 0.5f
                val outerR = min(w, h) * 0.5f - 1.dp.toPx()
                val ringW = 15.dp.toPx()
                val innerR = (outerR - ringW - 2.dp.toPx()).coerceAtLeast(1f)
                var ringMode = false
                var active = false
                fun update(x: Float, y: Float) {
                    val dx = x - cx
                    val dy = y - cy
                    val d = hypot(dx, dy)
                    if (d > outerR + 10.dp.toPx()) return
                    val ang = Math.toDegrees(atan2(dy.toDouble(), dx.toDouble())).toFloat()
                    val hNorm = ((ang % 360f) + 360f) % 360f
                    if (ringMode) {
                        onPickState.value.invoke(hNorm, satState.value)
                    } else {
                        val s = (d / innerR).coerceIn(0f, 1f)
                        onPickState.value.invoke(hNorm, s)
                    }
                }
                val ddx = down.position.x - cx
                val ddy = down.position.y - cy
                val dd = hypot(ddx, ddy)
                if (dd <= outerR + 10.dp.toPx()) {
                    active = true
                    ringMode = dd >= innerR
                    update(down.position.x, down.position.y)
                }
                down.consume()
                while (active) {
                    val event = awaitPointerEvent()
                    val change = event.changes.firstOrNull() ?: break
                    if (!change.pressed) break
                    update(change.position.x, change.position.y)
                    change.consume()
                }
            }
        }
    ) {
        val cx = size.width * 0.5f
        val cy = size.height * 0.5f
        val outerR = min(size.width, size.height) * 0.5f - 1.dp.toPx()
        val ringW = 15.dp.toPx()
        val innerR = (outerR - ringW - 2.dp.toPx()).coerceAtLeast(1f)
        val center = Offset(cx, cy)

        val ringColors = listOf(
            Color.Red,
            Color.Yellow,
            Color.Green,
            Color.Cyan,
            Color.Blue,
            Color.Magenta,
            Color.Red
        )
        drawCircle(
            brush = Brush.sweepGradient(ringColors, center),
            radius = outerR - ringW * 0.5f,
            center = center,
            style = Stroke(ringW)
        )

        val innerBrush = Brush.radialGradient(
            colors = listOf(
                Color(hsvToArgb(0f, 0f, value)),
                Color(hsvToArgb(hue, 1f, value))
            ),
            center = center,
            radius = innerR
        )
        drawCircle(brush = innerBrush, radius = innerR, center = center)
        drawCircle(
            color = Color(0xFF181818),
            radius = innerR,
            center = center,
            style = Stroke(1.dp.toPx())
        )

        val rad = Math.toRadians(hue.toDouble())
        val cosH = cos(rad).toFloat()
        val sinH = sin(rad).toFloat()

        val ringR = outerR - ringW * 0.5f
        val hx = cx + cosH * ringR
        val hy = cy + sinH * ringR
        drawCircle(
            color = Color.Black.copy(alpha = 0.7f),
            radius = 5.5.dp.toPx(),
            center = Offset(hx, hy),
            style = Stroke(2.4.dp.toPx())
        )
        drawCircle(
            color = Color.White,
            radius = 5.5.dp.toPx(),
            center = Offset(hx, hy),
            style = Stroke(1.2.dp.toPx())
        )

        val sx = cx + cosH * sat * innerR
        val sy = cy + sinH * sat * innerR
        drawCircle(
            color = Color.Black.copy(alpha = 0.65f),
            radius = 5.5.dp.toPx(),
            center = Offset(sx, sy),
            style = Stroke(2.6.dp.toPx())
        )
        drawCircle(
            color = Color.White,
            radius = 5.5.dp.toPx(),
            center = Offset(sx, sy),
            style = Stroke(1.2.dp.toPx())
        )
    }
}

@Composable
private fun ValueBar(
    hue: Float,
    sat: Float,
    value: Float,
    onChange: (Float) -> Unit,
    modifier: Modifier = Modifier
) {
    val onChangeState = rememberUpdatedState(onChange)
    Canvas(
        modifier = modifier.pointerInput(Unit) {
            val w = size.width.toFloat().coerceAtLeast(1f)
            awaitEachGesture {
                val down = awaitFirstDown(requireUnconsumed = false)
                fun update(x: Float) {
                    onChangeState.value.invoke((x / w).coerceIn(0f, 1f))
                }
                update(down.position.x)
                down.consume()
                while (true) {
                    val event = awaitPointerEvent()
                    val change = event.changes.firstOrNull() ?: break
                    if (!change.pressed) break
                    update(change.position.x)
                    change.consume()
                }
            }
        }
    ) {
        val trackH = 10.dp.toPx()
        val cy = size.height * 0.5f
        val top = cy - trackH * 0.5f
        val topColor = Color(hsvToArgb(hue, sat, 1f))
        drawRect(
            brush = Brush.horizontalGradient(
                colors = listOf(Color.Black, topColor),
                startX = 0f,
                endX = size.width
            ),
            topLeft = Offset(0f, top),
            size = Size(size.width, trackH)
        )
        drawRect(
            color = Kz.Border,
            topLeft = Offset(0f, top),
            size = Size(size.width, trackH),
            style = Stroke(1.dp.toPx())
        )
        val thumbX = value.coerceIn(0f, 1f) * (size.width - 3.dp.toPx())
        drawRect(
            color = Kz.Paper,
            topLeft = Offset(thumbX, top - 3.dp.toPx()),
            size = Size(3.dp.toPx(), trackH + 6.dp.toPx())
        )
    }
}
