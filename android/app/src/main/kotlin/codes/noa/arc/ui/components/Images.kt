package codes.noa.arc.ui.components

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.aspectRatio
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.Album
import androidx.compose.material.icons.rounded.Person
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.staticCompositionLocalOf
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Shape
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.unit.dp
import coil3.request.crossfade
import androidx.compose.runtime.getValue
import androidx.compose.runtime.setValue

/** Turns `api:image/...` keys into Core URLs (endpoint + scale). Identity in screenshots. */
val LocalImageResolver = staticCompositionLocalOf<(String?, Int, String) -> String?> { { u, _, _ -> u } }

@Composable
fun Artwork(
    uri: String?,
    modifier: Modifier = Modifier,
    shape: Shape = MaterialTheme.shapes.medium,
    size: Int = 300,
    fallback: ImageVector = Icons.Rounded.Album,
    /** The aspect an `_ASPECT_` image is asked in ("1by1", "4by3"); the box takes the same shape. */
    aspect: String = "1by1",
    /** Drawn instead of the [fallback] icon when there is no picture or it does not load (ARC's initials). */
    placeholderText: String? = null,
) {
    val url = LocalImageResolver.current(uri, size, aspect)
    val ratio = aspect.split("by").let { p -> (p.getOrNull(0)?.toFloatOrNull() ?: 1f) / (p.getOrNull(1)?.toFloatOrNull() ?: 1f) }
    Box(modifier.aspectRatio(ratio).clip(shape).background(MaterialTheme.colorScheme.surfaceContainerHighest)) {
        val placeholder: @Composable () -> Unit = {
            Box(Modifier.fillMaxSize(), contentAlignment = Alignment.Center) {
                if (placeholderText != null) androidx.compose.material3.Text(placeholderText, style = MaterialTheme.typography.titleLarge,
                    fontFamily = androidx.compose.ui.text.font.FontFamily.Serif, color = MaterialTheme.colorScheme.onSurfaceVariant, maxLines = 1)
                else Icon(fallback, null, Modifier.size(40.dp), tint = MaterialTheme.colorScheme.onSurfaceVariant.copy(alpha = 0.5f))
            }
        }
        if (url == null) placeholder() else {
            // The picture fades in over the placeholder (M3: content fades in instead of popping).
            val ctx = androidx.compose.ui.platform.LocalContext.current
            val request = androidx.compose.runtime.remember(url) { coil3.request.ImageRequest.Builder(ctx).data(url).crossfade(true).build() }
            var loaded by androidx.compose.runtime.remember(url) { androidx.compose.runtime.mutableStateOf(false) }
            if (!loaded) placeholder()
            coil3.compose.AsyncImage(model = request, contentDescription = null, contentScale = ContentScale.Crop, modifier = Modifier.fillMaxSize(),
                onState = { loaded = it is coil3.compose.AsyncImagePainter.State.Success })
        }
    }
}

@Composable
/** An artist's round picture; with a [name], its initials when there is no picture or it fails to load (ARC: "Mo"). */
fun Portrait(uri: String?, modifier: Modifier = Modifier, name: String? = null) =
    Artwork(uri, modifier, CircleShape, fallback = Icons.Rounded.Person, placeholderText = name?.let { codes.noa.arc.ui.model.initials(it) })
