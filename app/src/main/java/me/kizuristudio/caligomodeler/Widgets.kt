package me.kizuristudio.caligomodeler

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.layout.onSizeChanged
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlin.math.roundToInt

val FlatShape = RoundedCornerShape(2.dp)

@Composable
fun PanelHeader(
    title: String,
    modifier: Modifier = Modifier,
    trailing: (@Composable () -> Unit)? = null
) {
    Row(
        modifier = modifier
            .fillMaxWidth()
            .height(24.dp)
            .background(Kz.InkLift)
            .padding(start = 8.dp, end = 4.dp),
        verticalAlignment = Alignment.CenterVertically
    ) {
        Text(
            text = title,
            style = MaterialTheme.typography.labelMedium.copy(fontWeight = FontWeight.SemiBold),
            color = Kz.PaperDim,
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
            modifier = Modifier.weight(1f)
        )
        if (trailing != null) trailing()
    }
}

@Composable
fun FieldLabel(text: String, modifier: Modifier = Modifier) {
    Text(
        text = text,
        style = MaterialTheme.typography.labelSmall,
        color = Kz.Muted,
        maxLines = 1,
        modifier = modifier
    )
}

@Composable
fun VDivider(modifier: Modifier = Modifier, color: Color = Kz.Border) {
    Box(
        modifier = modifier
            .fillMaxHeight()
            .width(1.dp)
            .background(color)
    )
}

@Composable
fun HDivider(modifier: Modifier = Modifier, color: Color = Kz.Border) {
    Box(
        modifier = modifier
            .fillMaxWidth()
            .height(1.dp)
            .background(color)
    )
}

@Composable
fun IconButton(
    kind: KIconKind,
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
    enabled: Boolean = true,
    tint: Color = Kz.PaperDim,
    active: Boolean = false,
    boxSize: Int = 28,
    iconSize: Int = 16,
    background: Color = Color.Transparent,
    label: String? = null
) {
    val bg = when {
        !enabled -> Color.Transparent
        active -> Kz.Blue
        else -> background
    }
    Box(
        modifier = modifier
            .size(boxSize.dp)
            .clip(FlatShape)
            .background(bg)
            .then(
                if (label != null) {
                    Modifier.semantics { contentDescription = label }
                } else {
                    Modifier
                }
            )
            .clickable(enabled = enabled, onClick = onClick),
        contentAlignment = Alignment.Center
    ) {
        KIcon(
            kind = kind,
            tint = when {
                !enabled -> Kz.MutedDark
                active -> Kz.Paper
                else -> tint
            },
            size = iconSize
        )
    }
}

@Composable
fun ToolButton(
    kind: KIconKind,
    label: String,
    active: Boolean,
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
    enabled: Boolean = true,
    size: Int = 34
) {
    Box(
        modifier = modifier
            .size(size.dp)
            .clip(FlatShape)
            .background(
                when {
                    !enabled -> Kz.Panel
                    active -> Kz.Blue
                    else -> Kz.PanelHigh
                }
            )
            .semantics { contentDescription = label }
            .clickable(enabled = enabled, onClick = onClick),
        contentAlignment = Alignment.Center
    ) {
        KIcon(
            kind = kind,
            tint = when {
                !enabled -> Kz.MutedDark
                active -> Kz.Paper
                else -> Kz.PaperDim
            },
            size = 18
        )
    }
}

@Composable
fun FlatButton(
    text: String,
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
    enabled: Boolean = true,
    primary: Boolean = false,
    active: Boolean = false,
    danger: Boolean = false,
    height: Int = 26,
    icon: KIconKind? = null
) {
    val bg = when {
        !enabled -> Kz.Panel
        primary -> Kz.Blue
        active -> Kz.Blue
        else -> Kz.PanelHigh
    }
    val fg = when {
        !enabled -> Kz.MutedDark
        danger -> Kz.Danger
        primary || active -> Kz.Paper
        else -> Kz.PaperDim
    }
    Row(
        modifier = modifier
            .height(height.dp)
            .clip(FlatShape)
            .background(bg)
            .clickable(enabled = enabled, onClick = onClick)
            .padding(horizontal = 9.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.Center
    ) {
        if (icon != null) {
            KIcon(kind = icon, tint = fg, size = 13)
            Spacer(Modifier.width(5.dp))
        }
        Text(
            text = text,
            style = MaterialTheme.typography.labelMedium.copy(fontWeight = FontWeight.SemiBold),
            color = fg,
            maxLines = 1,
            overflow = TextOverflow.Ellipsis
        )
    }
}

@Composable
fun MenuTextButton(
    text: String,
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
    active: Boolean = false
) {
    Box(
        modifier = modifier
            .height(24.dp)
            .clip(FlatShape)
            .background(if (active) Kz.Blue else Color.Transparent)
            .clickable(onClick = onClick)
            .padding(horizontal = 7.dp),
        contentAlignment = Alignment.Center
    ) {
        Text(
            text = text,
            style = MaterialTheme.typography.labelMedium,
            color = if (active) Kz.Paper else Kz.PaperDim,
            maxLines = 1
        )
    }
}

@Composable
fun KzTextField(
    value: String,
    onValueChange: (String) -> Unit,
    modifier: Modifier = Modifier,
    placeholder: String = "",
    mono: Boolean = false
) {
    BasicTextField(
        value = value,
        onValueChange = onValueChange,
        modifier = modifier,
        singleLine = true,
        textStyle = TextStyle(
            fontFamily = if (mono) PlexMono else Bricolage,
            fontWeight = FontWeight.Normal,
            fontSize = if (mono) 11.sp else 12.sp,
            color = Kz.Paper
        ),
        cursorBrush = SolidColor(Kz.Ember),
        decorationBox = { inner ->
            Box(
                modifier = Modifier
                    .fillMaxWidth()
                    .background(Kz.Input, FlatShape)
                    .padding(horizontal = 6.dp, vertical = 4.dp),
                contentAlignment = Alignment.CenterStart
            ) {
                if (value.isEmpty() && placeholder.isNotEmpty()) {
                    Text(
                        text = placeholder,
                        style = MaterialTheme.typography.bodySmall,
                        color = Kz.Muted
                    )
                }
                inner()
            }
        }
    )
}

@Composable
fun ValueField(text: String, modifier: Modifier = Modifier) {
    Box(
        modifier = modifier
            .background(Kz.Input, FlatShape)
            .padding(horizontal = 6.dp, vertical = 4.dp)
    ) {
        Text(
            text = text,
            style = TextStyle(
                fontFamily = PlexMono,
                fontWeight = FontWeight.Normal,
                fontSize = 10.5.sp,
                color = Kz.PaperDim
            ),
            maxLines = 1,
            overflow = TextOverflow.Ellipsis
        )
    }
}

@Composable
fun KzCheckbox(
    checked: Boolean,
    onCheckedChange: (Boolean) -> Unit,
    modifier: Modifier = Modifier,
    label: String? = null
) {
    Row(
        modifier = modifier
            .clip(FlatShape)
            .clickable { onCheckedChange(!checked) }
            .padding(vertical = 2.dp),
        verticalAlignment = Alignment.CenterVertically
    ) {
        Box(
            modifier = Modifier
                .size(14.dp)
                .clip(FlatShape)
                .background(if (checked) Kz.Blue else Kz.PanelHigh)
                .border(1.dp, if (checked) Kz.BlueHigh else Kz.BorderStrong, FlatShape),
            contentAlignment = Alignment.Center
        ) {
            if (checked) {
                KIcon(kind = KIconKind.Check, tint = Kz.Paper, size = 10, stroke = 2.6f)
            }
        }
        if (label != null) {
            Spacer(Modifier.width(6.dp))
            Text(
                text = label,
                style = MaterialTheme.typography.labelMedium,
                color = Kz.PaperDim,
                maxLines = 1
            )
        }
    }
}

@Composable
fun KzSlider(
    value: Float,
    valueRange: ClosedFloatingPointRange<Float>,
    onValueChange: (Float) -> Unit,
    onValueChangeFinished: () -> Unit,
    modifier: Modifier = Modifier
) {
    var widthPx by remember { mutableIntStateOf(1) }
    fun update(x: Float) {
        val t = (x / widthPx.toFloat().coerceAtLeast(1f)).coerceIn(0f, 1f)
        onValueChange(valueRange.start + (valueRange.endInclusive - valueRange.start) * t)
    }
    Canvas(
        modifier = modifier
            .fillMaxWidth()
            .height(22.dp)
            .onSizeChanged { widthPx = it.width.coerceAtLeast(1) }
            .pointerInput(valueRange) {
                awaitEachGesture {
                    val down = awaitFirstDown()
                    update(down.position.x)
                    down.consume()
                    while (true) {
                        val event = awaitPointerEvent()
                        val change = event.changes.firstOrNull() ?: break
                        if (!change.pressed) break
                        update(change.position.x)
                        change.consume()
                    }
                    onValueChangeFinished()
                }
            }
    ) {
        val t = ((value - valueRange.start) / (valueRange.endInclusive - valueRange.start)).coerceIn(0f, 1f)
        val cy = size.height * 0.5f
        val trackH = 4.dp.toPx()
        val trackLeft = 4.dp.toPx()
        val trackRight = size.width - 4.dp.toPx()
        val trackW = (trackRight - trackLeft).coerceAtLeast(1f)
        drawRect(
            color = Kz.Input,
            topLeft = Offset(trackLeft, cy - trackH * 0.5f),
            size = Size(trackW, trackH)
        )
        val fillW = trackW * t
        drawRect(
            color = Kz.Blue,
            topLeft = Offset(trackLeft, cy - trackH * 0.5f),
            size = Size(fillW, trackH)
        )
        val thumbX = trackLeft + fillW
        val thumbHalf = 5.dp.toPx()
        drawRect(
            color = Kz.Paper,
            topLeft = Offset(thumbX - thumbHalf, cy - thumbHalf),
            size = Size(thumbHalf * 2f, thumbHalf * 2f)
        )
    }
}

@Composable
fun LabeledSlider(
    label: String,
    value: Float,
    valueRange: ClosedFloatingPointRange<Float>,
    display: (Float) -> String,
    onValueChange: (Float) -> Unit,
    onCommit: () -> Unit,
    onLiveChange: ((Float) -> Unit)? = null,
    modifier: Modifier = Modifier
) {
    Row(
        modifier = modifier.fillMaxWidth(),
        verticalAlignment = Alignment.CenterVertically
    ) {
        Text(
            text = label,
            style = MaterialTheme.typography.labelSmall,
            color = Kz.Muted,
            maxLines = 1,
            modifier = Modifier.width(72.dp)
        )
        KzSlider(
            value = value,
            valueRange = valueRange,
            onValueChange = {
                onValueChange(it)
                onLiveChange?.invoke(it)
            },
            onValueChangeFinished = onCommit,
            modifier = Modifier.weight(1f)
        )
        Spacer(Modifier.width(6.dp))
        Text(
            text = display(value),
            style = TextStyle(
                fontFamily = PlexMono,
                fontWeight = FontWeight.Medium,
                fontSize = 10.5.sp,
                color = Kz.PaperDim
            ),
            maxLines = 1,
            modifier = Modifier.width(34.dp)
        )
    }
}

@Composable
fun Stepper(
    valueText: String,
    onMinus: () -> Unit,
    onPlus: () -> Unit,
    modifier: Modifier = Modifier,
    canMinus: Boolean = true,
    canPlus: Boolean = true
) {
    Row(
        modifier = modifier,
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(3.dp)
    ) {
        IconButton(
            kind = KIconKind.Minus,
            onClick = onMinus,
            enabled = canMinus,
            boxSize = 24,
            iconSize = 11,
            background = Kz.PanelHigh,
            label = "Diminuir"
        )
        Text(
            text = valueText,
            style = TextStyle(
                fontFamily = PlexMono,
                fontWeight = FontWeight.Medium,
                fontSize = 11.sp,
                color = Kz.Paper
            ),
            modifier = Modifier.width(24.dp),
            textAlign = androidx.compose.ui.text.style.TextAlign.Center
        )
        IconButton(
            kind = KIconKind.Plus,
            onClick = onPlus,
            enabled = canPlus,
            boxSize = 24,
            iconSize = 11,
            background = Kz.PanelHigh,
            label = "Aumentar"
        )
    }
}

@Composable
fun ColorSwatch(hex: String, selected: Boolean, onClick: () -> Unit, size: Int = 22) {
    val color = Color(android.graphics.Color.parseColor(hex))
    Box(
        modifier = Modifier
            .size(size.dp)
            .clip(FlatShape)
            .background(color)
            .border(if (selected) 2.dp else 1.dp, if (selected) Kz.Ember else Kz.Border, FlatShape)
            .clickable(onClick = onClick)
    )
}

@Composable
fun MenuRow(
    text: String,
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
    enabled: Boolean = true,
    hint: String? = null,
    danger: Boolean = false
) {
    Row(
        modifier = modifier
            .fillMaxWidth()
            .height(30.dp)
            .clickable(enabled = enabled, onClick = onClick)
            .padding(horizontal = 10.dp),
        verticalAlignment = Alignment.CenterVertically
    ) {
        Text(
            text = text,
            style = MaterialTheme.typography.bodySmall,
            color = when {
                !enabled -> Kz.MutedDark
                danger -> Kz.Danger
                else -> Kz.Paper
            },
            maxLines = 1,
            modifier = Modifier.weight(1f)
        )
        if (hint != null) {
            Spacer(Modifier.width(16.dp))
            Text(
                text = hint,
                style = TextStyle(
                    fontFamily = PlexMono,
                    fontSize = 9.5.sp,
                    color = Kz.MutedDark
                ),
                maxLines = 1
            )
        }
    }
}

fun formatDecimal(value: Float, decimals: Int = 2): String {
    val power = when (decimals) { 1 -> 10f; 2 -> 100f; 3 -> 1000f; else -> 1f }
    val rounded = (value * power).roundToInt() / power
    return String.format(java.util.Locale.US, "%.${decimals}f", rounded)
}

fun formatSigned(value: Float, decimals: Int = 2): String {
    val text = formatDecimal(kotlin.math.abs(value), decimals)
    return if (value < -0.0005f) "-$text" else text
}

@Suppress("unused")
@Composable
fun SpacerWidth(width: Dp) = Spacer(Modifier.width(width))
