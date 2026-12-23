package codes.noa.arc.ui.components

import androidx.compose.animation.AnimatedContent
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.scaleIn
import androidx.compose.animation.scaleOut
import androidx.compose.animation.togetherWith
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.pager.HorizontalPager
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.Pause
import androidx.compose.material.icons.automirrored.rounded.QueueMusic
import androidx.compose.material.icons.rounded.PlayArrow
import androidx.compose.material.icons.rounded.SkipNext
import androidx.compose.material.icons.rounded.SkipPrevious
import androidx.compose.material.icons.rounded.Speaker
import androidx.compose.material3.FilledIconButton
import androidx.compose.material3.IconButton
import androidx.compose.ui.draw.clip
import codes.noa.arc.ui.Actions
import codes.noa.arc.ui.screens.SeekBar
import androidx.compose.material3.ExperimentalMaterial3ExpressiveApi
import androidx.compose.material3.FilledTonalIconButton
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButtonDefaults
import androidx.compose.material3.LinearWavyProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.LoadingIndicator
import androidx.compose.material3.LocalContentColor
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.unit.Dp
import kotlinx.coroutines.delay
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import codes.noa.arc.player.NowPlaying
import codes.noa.arc.ui.screens.rememberQueuePager

/** Where the playing track is, read only by what draws it (ArcApp); null: the state's own position (screenshots). */
val LocalPosition = androidx.compose.runtime.staticCompositionLocalOf<(() -> Long)?> { null }

@Composable
fun positionOf(np: NowPlaying): Long = LocalPosition.current?.invoke() ?: np.positionMs

@OptIn(ExperimentalMaterial3ExpressiveApi::class)
@Composable
private fun ProgressWave(np: NowPlaying) {
    val frac = if (np.durationMs > 0) positionOf(np).toFloat() / np.durationMs else 0f
    // The wave moves only while the music plays (paused, a still line: no idle animation).
    LinearWavyProgressIndicator(progress = { frac }, modifier = Modifier.fillMaxWidth().padding(horizontal = 16.dp).padding(bottom = 6.dp).height(8.dp),
        trackColor = MaterialTheme.colorScheme.onSecondaryContainer.copy(alpha = 0.18f), amplitude = { if (np.isPlaying) 1f else 0f })
}

/** The playing track under the pages: [MiniPlayer] on a phone, [WideBar] with all the controls where there is room. */
@Composable
fun PlayerBar(np: NowPlaying, actions: Actions, onOutput: () -> Unit) {
    if (np.current == null) return
    BoxWithConstraints { if (maxWidth >= 700.dp) WideBar(np, actions, onOutput) else MiniPlayer(np, actions.openNowPlaying, actions.toggle, onSkip = actions.skipTo) }
}

/** Track, previous / play / next, seek, then output (the signal path, with a USB DAC's volume) and queue. A tap on the track opens Now Playing. */
@OptIn(ExperimentalMaterial3ExpressiveApi::class)
@Composable
private fun WideBar(np: NowPlaying, actions: Actions, onOutput: () -> Unit) {
    val t = np.current ?: return
    Surface(Modifier.fillMaxWidth().padding(horizontal = 16.dp, vertical = 8.dp).npSharedBounds(NpShared.CONTAINER), shape = MaterialTheme.shapes.extraLarge,
        color = MaterialTheme.colorScheme.secondaryContainer, tonalElevation = 2.dp) {
        Row(Modifier.padding(horizontal = 12.dp, vertical = 8.dp), verticalAlignment = Alignment.CenterVertically) {
            Row(Modifier.weight(1f).clip(MaterialTheme.shapes.medium).clickable(onClickLabel = "Now Playing", onClick = actions.openNowPlaying), verticalAlignment = Alignment.CenterVertically) {
                Artwork(t.image, Modifier.size(56.dp).npSharedElement(NpShared.COVER), MaterialTheme.shapes.medium)
                Column(Modifier.padding(horizontal = 12.dp)) {
                    Text(t.title, style = MaterialTheme.typography.titleSmall, maxLines = 1, overflow = TextOverflow.Ellipsis)
                    Text(t.artists.joinToString(", "), style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSecondaryContainer.copy(alpha = 0.75f), maxLines = 1, overflow = TextOverflow.Ellipsis)
                }
            }
            IconButton(onClick = actions.previous, shapes = IconButtonDefaults.shapes()) { Icon(Icons.Rounded.SkipPrevious, "Previous") }
            FilledIconButton(onClick = actions.toggle, shapes = IconButtonDefaults.shapes(), modifier = Modifier.size(52.dp)) { PlayPauseIcon(np) }
            IconButton(onClick = actions.next, shapes = IconButtonDefaults.shapes()) { Icon(Icons.Rounded.SkipNext, "Next") }
            Box(Modifier.weight(1.1f).padding(horizontal = 8.dp)) { SeekBar(np, if (np.durationMs > 0) np.durationMs else ((t.lengthSec ?: 0.0) * 1000).toLong(), actions.seek, inline = true) }
            IconButton(onClick = onOutput, shapes = IconButtonDefaults.shapes()) { Icon(Icons.Rounded.Speaker, "Output") }
            IconButton(onClick = actions.openQueue, shapes = IconButtonDefaults.shapes()) { Icon(Icons.AutoMirrored.Rounded.QueueMusic, "Queue") }
        }
    }
}

@OptIn(ExperimentalMaterial3ExpressiveApi::class)
@Composable
fun PlayPauseIcon(np: NowPlaying, size: Dp = 24.dp) {
    val ms = MaterialTheme.motionScheme
    AnimatedContent(if (rememberLoading(np.buffering)) null else np.isPlaying, transitionSpec = {
        (scaleIn(ms.fastSpatialSpec(), 0.6f) + fadeIn(ms.fastEffectsSpec())) togetherWith (scaleOut(ms.fastSpatialSpec(), 0.6f) + fadeOut(ms.fastEffectsSpec()))
    }, label = "playpause") { on ->
        if (on == null) LoadingIndicator(Modifier.size(size + 8.dp).semantics { contentDescription = "Loading" }, color = LocalContentColor.current)
        else Icon(if (on) Icons.Rounded.Pause else Icons.Rounded.PlayArrow, if (on) "Pause" else "Play", Modifier.size(size))
    }
}

/** [loading], once it has lasted a moment: a track that starts at once shows no flash of an indicator. */
@Composable
fun rememberLoading(loading: Boolean): Boolean {
    var shown by remember { mutableStateOf(false) }
    LaunchedEffect(loading) { if (loading) delay(LOADING_SHOWS_AFTER_MS); shown = loading }
    return shown && loading
}
private const val LOADING_SHOWS_AFTER_MS = 250L

/**
 * Mini player above the tabs (ARC's `now_playing_bar.dart`): art, title, artists, play/pause, progress line. Its track
 * part is the same pager over the queue as Now Playing (swipe sideways to skip); a tap opens Now Playing, which grows
 * out of it (the container and the cover are shared with Now Playing).
 */
@OptIn(ExperimentalMaterial3ExpressiveApi::class)
@Composable
fun MiniPlayer(np: NowPlaying, onOpen: () -> Unit, onToggle: () -> Unit, modifier: Modifier = Modifier, onSkip: (Int) -> Unit = {}) {
    if (np.current == null) return
    val pager = rememberQueuePager(np, onSkip)
    Surface(onClick = onOpen, modifier = modifier.fillMaxWidth().padding(horizontal = 12.dp, vertical = 6.dp).npSharedBounds(NpShared.CONTAINER),
        shape = MaterialTheme.shapes.extraLarge, color = MaterialTheme.colorScheme.secondaryContainer, tonalElevation = 2.dp) {
        Column {
            Row(Modifier.padding(8.dp), verticalAlignment = Alignment.CenterVertically) {
                HorizontalPager(pager, Modifier.weight(1f), key = { i -> "$i:${np.queue.getOrNull(i)?.id}" }) { i ->
                    val t = np.queue.getOrNull(i) ?: return@HorizontalPager
                    Row(Modifier.fillMaxWidth().clickable(onClick = onOpen), verticalAlignment = Alignment.CenterVertically) {
                        Artwork(t.image, Modifier.size(48.dp).then(if (i == np.index) Modifier.npSharedElement(NpShared.COVER) else Modifier), MaterialTheme.shapes.medium)
                        Spacer(Modifier.width(12.dp))
                        Column(Modifier.weight(1f)) {
                            Text(t.title, style = MaterialTheme.typography.titleSmall, maxLines = 1, overflow = TextOverflow.Ellipsis)
                            Text(t.artists.joinToString(", "), style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSecondaryContainer.copy(alpha = 0.75f), maxLines = 1, overflow = TextOverflow.Ellipsis)
                        }
                    }
                }
                FilledTonalIconButton(onClick = onToggle, shapes = IconButtonDefaults.shapes()) { PlayPauseIcon(np) }
            }
            ProgressWave(np)
        }
    }
}
