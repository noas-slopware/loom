package codes.noa.arc.ui.components

import androidx.compose.animation.AnimatedVisibilityScope
import androidx.compose.animation.ExperimentalSharedTransitionApi
import androidx.compose.animation.SharedTransitionScope
import androidx.compose.animation.animateColorAsState
import androidx.compose.material3.MaterialTheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.compositionLocalOf
import androidx.compose.runtime.getValue
import androidx.compose.runtime.produceState
import androidx.compose.runtime.staticCompositionLocalOf
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.luminance
import androidx.compose.ui.platform.LocalContext
import coil3.SingletonImageLoader
import coil3.request.ImageRequest
import coil3.request.SuccessResult
import coil3.request.allowHardware
import coil3.toBitmap
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext

/**
 * The shared-transition scope around the shell and the Now Playing layer (mini player <-> Now Playing container
 * transform). Null where there is none (screenshots, previews): the shared modifiers then do nothing.
 */
@OptIn(ExperimentalSharedTransitionApi::class)
val LocalSharedScope = staticCompositionLocalOf<SharedTransitionScope?> { null }

/** The visibility scope of whichever side of the Now Playing transition this content is on (mini player or Now Playing). */
val LocalNpVisibility = compositionLocalOf<AnimatedVisibilityScope?> { null }

/** Shared keys of the mini player <-> Now Playing transform. */
object NpShared { const val CONTAINER = "np-container"; const val COVER = "np-cover" }

/** [Modifier.sharedBounds] for the Now Playing transform when both scopes are there, else nothing. */
@OptIn(ExperimentalSharedTransitionApi::class)
@Composable
fun Modifier.npSharedBounds(key: String): Modifier {
    val shared = LocalSharedScope.current ?: return this
    val vis = LocalNpVisibility.current ?: return this
    return with(shared) { this@npSharedBounds.sharedBounds(rememberSharedContentState(key), vis, resizeMode = SharedTransitionScope.ResizeMode.RemeasureToBounds) }
}

/** [Modifier.sharedElement] for the Now Playing transform (the cover), else nothing. */
@OptIn(ExperimentalSharedTransitionApi::class)
@Composable
fun Modifier.npSharedElement(key: String): Modifier {
    val shared = LocalSharedScope.current ?: return this
    val vis = LocalNpVisibility.current ?: return this
    return with(shared) { this@npSharedElement.sharedElement(rememberSharedContentState(key), vis) }
}

/**
 * One colour picked from the cover at [uri] (ARC's `NowPlayingImagePaletteContainer` takes the palette from the image):
 * the most vivid frequent hue of a 24x24 copy. Null until the cover is read, when it cannot be, or for a grey cover.
 */
@Composable
fun rememberCoverColor(uri: String?): Color? {
    val ctx = LocalContext.current
    val url = LocalImageResolver.current(uri, 100, "1by1")
    val picked by produceState<Color?>(null, url) {
        if (url == null) { value = null; return@produceState }
        value = runCatching {
            val r = SingletonImageLoader.get(ctx).execute(ImageRequest.Builder(ctx).data(url).size(24).allowHardware(false).build())
            val bmp = (r as? SuccessResult)?.image?.toBitmap(24, 24) ?: return@runCatching null
            withContext(Dispatchers.Default) {
                val px = IntArray(bmp.width * bmp.height).also { bmp.getPixels(it, 0, bmp.width, 0, 0, bmp.width, bmp.height) }
                dominantVivid(px)?.let { Color(it) }
            }
        }.getOrNull()
    }
    return picked
}

/**
 * The colour of [argb] pixels with the best mix of frequency and saturation: hues in 24 buckets, each pixel weighted by
 * saturation x brightness (greys left out); the winning bucket's weighted mean. Null when everything is grey.
 */
fun dominantVivid(argb: IntArray): Int? {
    val weight = DoubleArray(24); val r = DoubleArray(24); val g = DoubleArray(24); val b = DoubleArray(24)
    val hsv = FloatArray(3)
    for (p in argb) {
        if ((p ushr 24) < 128) continue
        android.graphics.Color.colorToHSV(p, hsv)
        if (hsv[1] < 0.1f || hsv[2] < 0.08f) continue   // greys and near-black have no hue to give
        val w = (hsv[1] * hsv[2]).toDouble().let { it * it } + 0.002
        val k = ((hsv[0] / 15f).toInt()).coerceIn(0, 23)
        weight[k] += w; r[k] += w * ((p shr 16) and 0xFF); g[k] += w * ((p shr 8) and 0xFF); b[k] += w * (p and 0xFF)
    }
    val best = weight.indices.maxByOrNull { weight[it] } ?: return null
    val w = weight[best]; if (w <= 0.0) return null
    val c = android.graphics.Color.rgb(Math.round(r[best] / w).toInt(), Math.round(g[best] / w).toInt(), Math.round(b[best] / w).toInt())
    android.graphics.Color.colorToHSV(c, hsv)
    return if (hsv[1] < 0.12f) null else c
}

/**
 * Now Playing's backdrop from the cover colour: a soft tint of its hue at a fixed tone (light: pale, dark: deep), so
 * text keeps its contrast whatever the cover is. Animates between covers; the plain surface without a colour.
 */
@Composable
fun coverBackdrop(seed: Color?): Color {
    val surface = MaterialTheme.colorScheme.surface
    val dark = surface.luminance() < 0.5f
    val target = seed?.let { c ->
        val hsl = FloatArray(3)
        androidx.core.graphics.ColorUtils.colorToHSL(android.graphics.Color.rgb((c.red * 255).toInt(), (c.green * 255).toInt(), (c.blue * 255).toInt()), hsl)
        val tone = if (dark) floatArrayOf(hsl[0], hsl[1].coerceAtMost(0.45f), 0.16f) else floatArrayOf(hsl[0], hsl[1].coerceAtMost(0.55f), 0.90f)
        Color(androidx.core.graphics.ColorUtils.HSLToColor(tone))
    } ?: surface
    val c by animateColorAsState(target, MaterialTheme.motionScheme.slowEffectsSpec(), label = "backdrop")
    return c
}

/**
 * A list whose content is replaced in place (the cached Home by the fresh one, a Continue Listening tile arriving in
 * front): when it sat at its very start, it stays there and the new first item shows. A lazy list otherwise keeps its
 * old first item in view, which pushes what was added in front out of sight.
 */
@Composable
fun KeepAtStart(state: androidx.compose.foundation.lazy.LazyListState, firstKey: Any?) {
    val atStart by androidx.compose.runtime.remember(state) {
        androidx.compose.runtime.derivedStateOf { state.firstVisibleItemIndex == 0 && state.firstVisibleItemScrollOffset == 0 }
    }
    // Read before the new items are measured, at the change only; the requested position applies to that measure.
    androidx.compose.runtime.remember(firstKey) { if (atStart) state.requestScrollToItem(0); Unit }
}

/**
 * A grid whose items are put in a new order (Randomize again): it keeps its scroll position by index instead of
 * following its old first item to the new place, so the reorder animates in view.
 */
@Composable
fun KeepIndexOnReorder(state: androidx.compose.foundation.lazy.grid.LazyGridState, orderKey: Any?) {
    androidx.compose.runtime.remember(orderKey) {
        androidx.compose.runtime.snapshots.Snapshot.withoutReadObservation {
            state.requestScrollToItem(state.firstVisibleItemIndex, state.firstVisibleItemScrollOffset)
        }
        Unit
    }
}
