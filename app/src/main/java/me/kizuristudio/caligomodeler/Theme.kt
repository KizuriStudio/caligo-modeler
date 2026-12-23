package me.kizuristudio.caligomodeler

import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Typography
import androidx.compose.material3.darkColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.Font
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.sp

object Kz {
    val Ink = Color(0xFF161411)
    val InkLift = Color(0xFF1C1915)
    val Panel = Color(0xFF1E1B17)
    val PanelHigh = Color(0xFF26221D)
    val PanelHigher = Color(0xFF2E2923)
    val Border = Color(0xFF352F28)
    val BorderStrong = Color(0xFF4C4338)
    val Paper = Color(0xFFF2EBDD)
    val PaperDim = Color(0xFFD6CCBA)
    val Muted = Color(0xFFA69C8B)
    val MutedDark = Color(0xFF756C5F)
    val Ember = Color(0xFFFF6B3D)
    val EmberDeep = Color(0xFFC2340C)
    val Moss = Color(0xFF45B08C)
    val Gold = Color(0xFFE9C46A)
    val AxisX = Color(0xFFFF5C30)
    val AxisY = Color(0xFF4AB592)
    val AxisZ = Color(0xFF6694F5)
    val Danger = Color(0xFFE5533D)
}

val Bricolage = FontFamily(Font(R.font.bricolage_grotesque, FontWeight.Normal))
val InstrumentSerif = FontFamily(
    Font(R.font.instrument_serif, FontWeight.Normal, FontStyle.Normal),
    Font(R.font.instrument_serif_italic, FontWeight.Normal, FontStyle.Italic)
)
val PlexMono = FontFamily(
    Font(R.font.plex_mono_regular, FontWeight.Normal),
    Font(R.font.plex_mono_medium, FontWeight.Medium),
    Font(R.font.plex_mono_semibold, FontWeight.SemiBold),
    Font(R.font.plex_mono_bold, FontWeight.Bold)
)

private val CaligoColorScheme = darkColorScheme(
    primary = Kz.Ember,
    onPrimary = Kz.Ink,
    primaryContainer = Kz.EmberDeep,
    onPrimaryContainer = Kz.Paper,
    secondary = Kz.Gold,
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
    outline = Kz.Border,
    outlineVariant = Kz.Border,
    error = Kz.Danger,
    onError = Kz.Paper,
    scrim = Color(0xCC000000),
    inverseSurface = Kz.Paper,
    inverseOnSurface = Kz.Ink,
    inversePrimary = Kz.EmberDeep,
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
        fontFamily = InstrumentSerif,
        fontWeight = FontWeight.Normal,
        fontSize = 40.sp,
        lineHeight = 44.sp,
        letterSpacing = (-0.4).sp
    ),
    displayMedium = TextStyle(
        fontFamily = InstrumentSerif,
        fontWeight = FontWeight.Normal,
        fontSize = 32.sp,
        lineHeight = 36.sp,
        letterSpacing = (-0.3).sp
    ),
    headlineSmall = TextStyle(
        fontFamily = InstrumentSerif,
        fontWeight = FontWeight.Normal,
        fontSize = 26.sp,
        lineHeight = 30.sp
    ),
    titleLarge = TextStyle(
        fontFamily = Bricolage,
        fontWeight = FontWeight.Bold,
        fontSize = 20.sp,
        lineHeight = 24.sp,
        letterSpacing = (-0.2).sp
    ),
    titleMedium = TextStyle(
        fontFamily = Bricolage,
        fontWeight = FontWeight.Bold,
        fontSize = 16.sp,
        lineHeight = 20.sp,
        letterSpacing = 0.sp
    ),
    titleSmall = TextStyle(
        fontFamily = Bricolage,
        fontWeight = FontWeight.Bold,
        fontSize = 14.sp,
        lineHeight = 18.sp,
        letterSpacing = 0.1.sp
    ),
    bodyLarge = TextStyle(
        fontFamily = PlexMono,
        fontWeight = FontWeight.Normal,
        fontSize = 14.sp,
        lineHeight = 21.sp
    ),
    bodyMedium = TextStyle(
        fontFamily = PlexMono,
        fontWeight = FontWeight.Normal,
        fontSize = 12.sp,
        lineHeight = 18.sp
    ),
    bodySmall = TextStyle(
        fontFamily = PlexMono,
        fontWeight = FontWeight.Normal,
        fontSize = 11.sp,
        lineHeight = 16.sp
    ),
    labelLarge = TextStyle(
        fontFamily = PlexMono,
        fontWeight = FontWeight.SemiBold,
        fontSize = 12.sp,
        lineHeight = 16.sp,
        letterSpacing = 0.3.sp
    ),
    labelMedium = TextStyle(
        fontFamily = PlexMono,
        fontWeight = FontWeight.Medium,
        fontSize = 11.sp,
        lineHeight = 14.sp,
        letterSpacing = 0.4.sp
    ),
    labelSmall = TextStyle(
        fontFamily = PlexMono,
        fontWeight = FontWeight.Medium,
        fontSize = 9.5.sp,
        lineHeight = 12.sp,
        letterSpacing = 0.7.sp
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
