package com.example.offvoice.ui.theme

import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.darkColorScheme
import androidx.compose.material3.lightColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.staticCompositionLocalOf
import androidx.compose.ui.graphics.Color
import com.example.offvoice.data.model.CrtTheme

data class CrtColors(
    val bg: Color,
    val surface: Color,
    val surface2: Color,
    val console: Color,
    val accent: Color,
    val text: Color,
    val textSoft: Color,
    val muted: Color,
    val warning: Color = Color(0xFFF5B942),
    val danger: Color = Color(0xFFFF5F6D),
    val border: Color = accent.copy(alpha = 0.14f)
)

val GreenCrt = CrtColors(
    bg = Color(0xFF050806),
    surface = Color(0xFF0B120E),
    surface2 = Color(0xFF0F1813),
    console = Color(0xFF040705),
    accent = Color(0xFF34F586),
    text = Color(0xFFEBFFF3),
    textSoft = Color(0xFFA8CCB7),
    muted = Color(0xFF5F826E)
)

val AmberCrt = CrtColors(
    bg = Color(0xFF090603),
    surface = Color(0xFF120D08),
    surface2 = Color(0xFF18110B),
    console = Color(0xFF060402),
    accent = Color(0xFFFFAE24),
    text = Color(0xFFFFF5E3),
    textSoft = Color(0xFFD4B98D),
    muted = Color(0xFF8A704A)
)

val IceCrt = CrtColors(
    bg = Color(0xFF04070B),
    surface = Color(0xFF0A1017),
    surface2 = Color(0xFF0E1721),
    console = Color(0xFF03060A),
    accent = Color(0xFF38E0FF),
    text = Color(0xFFEAFAFF),
    textSoft = Color(0xFFA6CBD9),
    muted = Color(0xFF5C7E8F)
)

val LightCrt = CrtColors(
    bg = Color(0xFFEEF2F6),
    surface = Color(0xFFFFFFFF),
    surface2 = Color(0xFFF4F6FA),
    console = Color(0xFFE9EDF3),
    accent = Color(0xFF0F172A),
    text = Color(0xFF0B0F19),
    textSoft = Color(0xFF2B3547),
    muted = Color(0xFF526075),
    warning = Color(0xFF9A5A00),
    danger = Color(0xFFBD1E2E),
    border = Color(0x330F172A)
)

val LocalCrtColors = staticCompositionLocalOf { GreenCrt }

@Composable
fun OffvoiceCrtTheme(
    theme: CrtTheme = CrtTheme.GREEN,
    content: @Composable () -> Unit
) {
    val crtColors = when (theme) {
        CrtTheme.GREEN -> GreenCrt
        CrtTheme.AMBER -> AmberCrt
        CrtTheme.ICE -> IceCrt
        CrtTheme.LIGHT -> LightCrt
    }

    val colorScheme = if (theme == CrtTheme.LIGHT) {
        lightColorScheme(
            background = crtColors.bg,
            surface = crtColors.surface,
            surfaceVariant = crtColors.surface2,
            primary = crtColors.accent,
            onPrimary = Color.White,
            onBackground = crtColors.text,
            onSurface = crtColors.text,
            onSurfaceVariant = crtColors.textSoft,
            outline = crtColors.border
        )
    } else {
        darkColorScheme(
            background = crtColors.bg,
            surface = crtColors.surface,
            surfaceVariant = crtColors.surface2,
            primary = crtColors.accent,
            onBackground = crtColors.text,
            onSurface = crtColors.text,
            onSurfaceVariant = crtColors.textSoft,
            outline = crtColors.border
        )
    }

    CompositionLocalProvider(LocalCrtColors provides crtColors) {
        MaterialTheme(
            colorScheme = colorScheme,
            content = content
        )
    }
}
