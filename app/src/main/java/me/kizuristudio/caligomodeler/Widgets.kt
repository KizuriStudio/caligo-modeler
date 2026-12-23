package me.kizuristudio.caligomodeler

import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Slider
import androidx.compose.material3.SliderDefaults
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlin.math.roundToInt

@Composable
fun SectionLabel(text: String, modifier: Modifier = Modifier) {
    Text(
        text = text.uppercase(),
        style = MaterialTheme.typography.labelSmall,
        color = Kz.Muted,
        modifier = modifier
    )
}

@Composable
fun KzDivider(modifier: Modifier = Modifier) {
    Box(
        modifier = modifier
            .fillMaxWidth()
            .height(1.dp)
            .background(Kz.Border)
    )
}

@Composable
fun IconTap(
    kind: KIconKind,
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
    enabled: Boolean = true,
    tint: Color = Kz.Paper,
    background: Color = Kz.PanelHigh,
    borderColor: Color = Kz.Border,
    iconSize: Int = 18,
    boxSize: Int = 38
) {
    val shape = RoundedCornerShape(10.dp)
    Box(
        modifier = modifier
            .size(boxSize.dp)
            .clip(shape)
            .background(if (enabled) background else Kz.Panel)
            .border(1.dp, if (enabled) borderColor else Kz.Border.copy(alpha = 0.5f), shape)
            .clickable(enabled = enabled, onClick = onClick),
        contentAlignment = Alignment.Center
    ) {
        KIcon(
            kind = kind,
            tint = if (enabled) tint else Kz.MutedDark,
            size = iconSize
        )
    }
}

@Composable
fun KzToggle(
    checked: Boolean,
    onCheckedChange: (Boolean) -> Unit,
    modifier: Modifier = Modifier
) {
    val shape = RoundedCornerShape(50)
    Box(
        modifier = modifier
            .size(width = 40.dp, height = 22.dp)
            .clip(shape)
            .background(if (checked) Kz.Ember else Kz.PanelHigher)
            .border(1.dp, if (checked) Kz.Ember else Kz.BorderStrong, shape)
            .clickable { onCheckedChange(!checked) },
        contentAlignment = if (checked) Alignment.CenterEnd else Alignment.CenterStart
    ) {
        Box(
            modifier = Modifier
                .padding(horizontal = 3.dp)
                .size(16.dp)
                .clip(CircleShape)
                .background(if (checked) Kz.Ink else Kz.Muted)
        )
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
    Slider(
        value = value.coerceIn(valueRange.start, valueRange.endInclusive),
        onValueChange = onValueChange,
        onValueChangeFinished = onValueChangeFinished,
        valueRange = valueRange,
        modifier = modifier,
        colors = SliderDefaults.colors(
            thumbColor = Kz.Ember,
            activeTrackColor = Kz.Ember,
            inactiveTrackColor = Kz.PanelHigher,
            activeTickColor = Color.Transparent,
            inactiveTickColor = Color.Transparent
        )
    )
}

@Composable
fun Stepper(
    valueText: String,
    onMinus: () -> Unit,
    onPlus: () -> Unit,
    modifier: Modifier = Modifier,
    canMinus: Boolean = true,
    canPlus: Boolean = true,
    widthValue: Int = 44
) {
    Row(
        modifier = modifier,
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(6.dp)
    ) {
        IconTap(
            kind = KIconKind.Minus,
            onClick = onMinus,
            enabled = canMinus,
            boxSize = 32,
            iconSize = 14,
            background = Kz.PanelHigh
        )
        Text(
            text = valueText,
            style = MaterialTheme.typography.labelLarge,
            color = Kz.Paper,
            textAlign = androidx.compose.ui.text.style.TextAlign.Center,
            maxLines = 1,
            modifier = Modifier.width(widthValue.dp)
        )
        IconTap(
            kind = KIconKind.Plus,
            onClick = onPlus,
            enabled = canPlus,
            boxSize = 32,
            iconSize = 14,
            background = Kz.PanelHigh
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
    modifier: Modifier = Modifier
) {
    Column(modifier = modifier.fillMaxWidth()) {
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.SpaceBetween,
            verticalAlignment = Alignment.CenterVertically
        ) {
            Text(
                text = label,
                style = MaterialTheme.typography.labelMedium,
                color = Kz.PaperDim
            )
            Text(
                text = display(value),
                style = MaterialTheme.typography.labelMedium.copy(fontWeight = FontWeight.SemiBold),
                color = Kz.Ember
            )
        }
        KzSlider(
            value = value,
            valueRange = valueRange,
            onValueChange = onValueChange,
            onValueChangeFinished = onCommit,
            modifier = Modifier.fillMaxWidth()
        )
    }
}

@Composable
fun KzButton(
    text: String,
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
    primary: Boolean = false,
    enabled: Boolean = true,
    icon: KIconKind? = null,
    danger: Boolean = false
) {
    val shape = RoundedCornerShape(10.dp)
    val background = when {
        !enabled -> Kz.Panel
        primary -> Kz.Ember
        else -> Kz.PanelHigh
    }
    val content = when {
        !enabled -> Kz.MutedDark
        primary -> Kz.Ink
        danger -> Kz.Danger
        else -> Kz.Paper
    }
    val border = when {
        primary && enabled -> Kz.Ember
        else -> Kz.Border
    }
    Row(
        modifier = modifier
            .clip(shape)
            .background(background)
            .border(1.dp, border, shape)
            .clickable(enabled = enabled, onClick = onClick)
            .padding(horizontal = 14.dp, vertical = 11.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.Center
    ) {
        if (icon != null) {
            KIcon(kind = icon, tint = content, size = 16)
            Spacer(Modifier.width(8.dp))
        }
        Text(
            text = text,
            style = MaterialTheme.typography.labelLarge,
            color = content,
            maxLines = 1,
            overflow = TextOverflow.Ellipsis
        )
    }
}

@Composable
fun ChipButton(
    text: String,
    selected: Boolean,
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
    enabled: Boolean = true,
    leading: (@Composable () -> Unit)? = null
) {
    val shape = RoundedCornerShape(50)
    val border = when {
        selected -> Kz.Ember
        else -> Kz.Border
    }
    val background = when {
        selected -> Kz.Ember.copy(alpha = 0.16f)
        !enabled -> Kz.Panel
        else -> Kz.PanelHigh
    }
    val contentColor = when {
        selected -> Kz.Ember
        enabled -> Kz.PaperDim
        else -> Kz.MutedDark
    }
    Row(
        modifier = modifier
            .clip(shape)
            .background(background)
            .border(1.dp, border, shape)
            .clickable(enabled = enabled, onClick = onClick)
            .padding(horizontal = 13.dp, vertical = 8.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.Center
    ) {
        if (leading != null) {
            leading()
            Spacer(Modifier.width(6.dp))
        }
        Text(
            text = text,
            style = MaterialTheme.typography.labelMedium.copy(fontWeight = FontWeight.SemiBold),
            color = contentColor,
            maxLines = 1
        )
    }
}

@Composable
fun SheetHeader(title: String, subtitle: String?, onClose: () -> Unit) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .padding(top = 4.dp, bottom = 12.dp),
        verticalAlignment = Alignment.CenterVertically
    ) {
        Column(modifier = Modifier.weight(1f)) {
            Text(
                text = title,
                style = MaterialTheme.typography.titleLarge,
                color = Kz.Paper
            )
            if (subtitle != null) {
                Text(
                    text = subtitle,
                    style = MaterialTheme.typography.bodySmall,
                    color = Kz.Muted
                )
            }
        }
        IconTap(kind = KIconKind.Close, onClick = onClose, boxSize = 34, iconSize = 16)
    }
}

@Composable
fun ColorSwatch(hex: String, selected: Boolean, onClick: () -> Unit) {
    val color = Color(android.graphics.Color.parseColor(hex))
    val shape = RoundedCornerShape(9.dp)
    Box(
        modifier = Modifier
            .size(34.dp)
            .clip(shape)
            .background(color)
            .border(
                width = if (selected) 2.5.dp else 1.dp,
                color = if (selected) Kz.Ember else Kz.BorderStrong,
                shape = shape
            )
            .clickable(onClick = onClick)
    )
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

val KzPanelBorder = BorderStroke(1.dp, Kz.Border)
