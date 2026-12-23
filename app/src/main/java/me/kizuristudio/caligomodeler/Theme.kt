package me.kizuristudio.caligomodeler

import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Typography
import androidx.compose.material3.darkColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.Font
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.sp

object Kz {
    val Ink = Color(0xFF1D1D1D)
    val InkLift = Color(0xFF242424)
    val Panel = Color(0xFF2C2C2C)
    val PanelHigh = Color(0xFF383838)
    val PanelHigher = Color(0xFF454545)
    val Input = Color(0xFF545454)
    val Border = Color(0xFF181818)
    val BorderSoft = Color(0xFF3F3F3F)
    val BorderStrong = Color(0xFF5A5A5A)
    val Paper = Color(0xFFE6E6E6)
    val PaperDim = Color(0xFFC2C2C2)
    val Muted = Color(0xFF9B9B9B)
    val MutedDark = Color(0xFF6F6F6F)
    val Ember = Color(0xFFFF8C1A)
    val EmberDeep = Color(0xFFC96A10)
    val Blue = Color(0xFF4772B3)
    val BlueHigh = Color(0xFF5B87CC)
    val Moss = Color(0xFF8CD627)
    val Gold = Color(0xFFE9C46A)
    val AxisX = Color(0xFFFF3653)
    val AxisY = Color(0xFF8CD627)
    val AxisZ = Color(0xFF2D7FFF)
    val Danger = Color(0xFFE05252)
    val Viewport = Color(0xFF2B2B2B)
}

val Bricolage = FontFamily(Font(R.font.bricolage_grotesque, FontWeight.Normal))
val PlexMono = FontFamily(
    Font(R.font.plex_mono_regular, FontWeight.Normal),
    Font(R.font.plex_mono_medium, FontWeight.Medium),
    Font(R.font.plex_mono_semibold, FontWeight.SemiBold),
    Font(R.font.plex_mono_bold, FontWeight.Bold)
)

private val CaligoColorScheme = darkColorScheme(
    primary = Kz.Blue,
    onPrimary = Kz.Paper,
    primaryContainer = Kz.Blue,
    onPrimaryContainer = Kz.Paper,
    secondary = Kz.Ember,
    onSecondary = Kz.Ink,
    secondaryContainer = Kz.PanelHigh,
    onSecondaryContainer = Kz.Paper,
    tertiary = Kz.Moss,
    onTertiary = Kz.Ink,
    background = Kz.Ink,
    onBackground = Kz.Paper,
    surface = Kz.Panel,
    onSurface = Kz.Paper,
    surfaceVariant = Kz.PanelHigh,
    onSurfaceVariant = Kz.PaperDim,
    outline = Kz.BorderSoft,
    outlineVariant = Kz.Border,
    error = Kz.Danger,
    onError = Kz.Paper,
    scrim = Color(0xB3000000),
    inverseSurface = Kz.Paper,
    inverseOnSurface = Kz.Ink,
    inversePrimary = Kz.BlueHigh,
    surfaceDim = Kz.Ink,
    surfaceBright = Kz.PanelHigher,
    surfaceContainerLowest = Kz.Ink,
    surfaceContainerLow = Kz.Panel,
    surfaceContainer = Kz.Panel,
    surfaceContainerHigh = Kz.PanelHigh,
    surfaceContainerHighest = Kz.PanelHigher
)

private val CaligoTypography = Typography(
    displayLarge = TextStyle(
        fontFamily = Bricolage,
        fontWeight = FontWeight.Bold,
        fontSize = 22.sp,
        lineHeight = 26.sp
    ),
    displayMedium = TextStyle(
        fontFamily = Bricolage,
        fontWeight = FontWeight.Bold,
        fontSize = 18.sp,
        lineHeight = 22.sp
    ),
    headlineSmall = TextStyle(
        fontFamily = Bricolage,
        fontWeight = FontWeight.Bold,
        fontSize = 16.sp,
        lineHeight = 20.sp
    ),
    titleLarge = TextStyle(
        fontFamily = Bricolage,
        fontWeight = FontWeight.Bold,
        fontSize = 15.sp,
        lineHeight = 19.sp
    ),
    titleMedium = TextStyle(
        fontFamily = Bricolage,
        fontWeight = FontWeight.Bold,
        fontSize = 13.sp,
        lineHeight = 17.sp
    ),
    titleSmall = TextStyle(
        fontFamily = Bricolage,
        fontWeight = FontWeight.SemiBold,
        fontSize = 12.sp,
        lineHeight = 16.sp
    ),
    bodyLarge = TextStyle(
        fontFamily = Bricolage,
        fontWeight = FontWeight.Normal,
        fontSize = 13.sp,
        lineHeight = 18.sp
    ),
    bodyMedium = TextStyle(
        fontFamily = Bricolage,
        fontWeight = FontWeight.Normal,
        fontSize = 12.sp,
        lineHeight = 16.sp
    ),
    bodySmall = TextStyle(
        fontFamily = Bricolage,
        fontWeight = FontWeight.Normal,
        fontSize = 11.sp,
        lineHeight = 15.sp
    ),
    labelLarge = TextStyle(
        fontFamily = Bricolage,
        fontWeight = FontWeight.SemiBold,
        fontSize = 12.sp,
        lineHeight = 16.sp
    ),
    labelMedium = TextStyle(
        fontFamily = Bricolage,
        fontWeight = FontWeight.Medium,
        fontSize = 11.sp,
        lineHeight = 14.sp
    ),
    labelSmall = TextStyle(
        fontFamily = Bricolage,
        fontWeight = FontWeight.Medium,
        fontSize = 10.sp,
        lineHeight = 13.sp
    )
)

@Composable
fun CaligoTheme(content: @Composable () -> Unit) {
    MaterialTheme(
        colorScheme = CaligoColorScheme,
        typography = CaligoTypography,
        content = content
    )
}
