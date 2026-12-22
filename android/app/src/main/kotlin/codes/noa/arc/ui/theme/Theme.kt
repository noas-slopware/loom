package codes.noa.arc.ui.theme

import android.os.Build
import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.material3.ColorScheme
import androidx.compose.material3.ExperimentalMaterial3ExpressiveApi
import androidx.compose.material3.MaterialExpressiveTheme
import androidx.compose.material3.MotionScheme
import androidx.compose.material3.darkColorScheme
import androidx.compose.material3.dynamicDarkColorScheme
import androidx.compose.material3.dynamicLightColorScheme
import androidx.compose.material3.lightColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext

enum class ThemeMode { System, Light, Dark }

// Fallback scheme (pre-Android 12 or dynamic color off): a soft lavender seed.
private val Light = lightColorScheme(
    primary = Color(0xFF6B4F94), onPrimary = Color.White, primaryContainer = Color(0xFFEBDCFF), onPrimaryContainer = Color(0xFF26094C),
    secondary = Color(0xFF645A70), secondaryContainer = Color(0xFFEBDDF7), onSecondaryContainer = Color(0xFF1F182A),
    tertiary = Color(0xFF7F525C), tertiaryContainer = Color(0xFFFFD9E0), onTertiaryContainer = Color(0xFF32111A),
    background = Color(0xFFFEF7FF), surface = Color(0xFFFEF7FF), surfaceContainerLowest = Color.White,
    surfaceContainerLow = Color(0xFFF8F1FA), surfaceContainer = Color(0xFFF2EBF4), surfaceContainerHigh = Color(0xFFECE5EF),
    surfaceContainerHighest = Color(0xFFE7E0E9), onSurface = Color(0xFF1D1A20), onSurfaceVariant = Color(0xFF4A4550),
    outline = Color(0xFF7B7581), outlineVariant = Color(0xFFCCC4D0),
)
private val Dark = darkColorScheme(
    primary = Color(0xFFD5BBFF), onPrimary = Color(0xFF3B1E63), primaryContainer = Color(0xFF52377A), onPrimaryContainer = Color(0xFFEBDCFF),
    secondary = Color(0xFFCFC1DA), secondaryContainer = Color(0xFF4C4357), onSecondaryContainer = Color(0xFFEBDDF7),
    tertiary = Color(0xFFF1B7C4), tertiaryContainer = Color(0xFF653B45), onTertiaryContainer = Color(0xFFFFD9E0),
    background = Color(0xFF151218), surface = Color(0xFF151218), surfaceContainerLowest = Color(0xFF100D13),
    surfaceContainerLow = Color(0xFF1D1A20), surfaceContainer = Color(0xFF221E25), surfaceContainerHigh = Color(0xFF2C292F),
    surfaceContainerHighest = Color(0xFF37333A), onSurface = Color(0xFFE7E0E9), onSurfaceVariant = Color(0xFFCCC4D0),
    outline = Color(0xFF958E9A), outlineVariant = Color(0xFF4A4550),
)

@OptIn(ExperimentalMaterial3ExpressiveApi::class)
@Composable
fun ArcTheme(mode: ThemeMode = ThemeMode.System, dynamic: Boolean = true, content: @Composable () -> Unit) {
    val dark = when (mode) { ThemeMode.System -> isSystemInDarkTheme(); ThemeMode.Light -> false; ThemeMode.Dark -> true }
    val ctx = LocalContext.current
    val scheme: ColorScheme = when {
        dynamic && Build.VERSION.SDK_INT >= 31 -> if (dark) dynamicDarkColorScheme(ctx) else dynamicLightColorScheme(ctx)
        dark -> Dark
        else -> Light
    }
    MaterialExpressiveTheme(colorScheme = scheme, motionScheme = MotionScheme.expressive(), content = content)
}
