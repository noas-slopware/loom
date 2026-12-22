package codes.noa.arc.ui.components

import androidx.compose.animation.AnimatedContent
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.scaleIn
import androidx.compose.animation.scaleOut
import androidx.compose.animation.togetherWith
import androidx.compose.foundation.clickable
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
import androidx.compose.material.icons.rounded.PlayArrow
import androidx.compose.material3.ExperimentalMaterial3ExpressiveApi
import androidx.compose.material3.FilledTonalIconButton
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButtonDefaults
import androidx.compose.material3.LinearWavyProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import codes.noa.arc.player.NowPlaying
import codes.noa.arc.ui.screens.rememberQueuePager

/**
 * Mini player above the tabs (ARC's `now_playing_bar.dart`): art, title, artists, play/pause, progress line. Its track
 * part is the same pager over the queue as Now Playing (swipe sideways to skip); a tap opens Now Playing, which grows
 * out of it (the container and the cover are shared with Now Playing).
 */
@OptIn(ExperimentalMaterial3ExpressiveApi::class)
@Composable
fun MiniPlayer(np: NowPlaying, onOpen: () -> Unit, onToggle: () -> Unit, modifier: Modifier = Modifier, onSkip: (Int) -> Unit = {}) {
    val ms = MaterialTheme.motionScheme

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
                FilledTonalIconButton(onClick = onToggle, shapes = IconButtonDefaults.shapes()) {
                    AnimatedContent(np.isPlaying, transitionSpec = {
                        (scaleIn(ms.fastSpatialSpec(), 0.6f) + fadeIn(ms.fastEffectsSpec())) togetherWith
                            (scaleOut(ms.fastSpatialSpec(), 0.6f) + fadeOut(ms.fastEffectsSpec()))
                    }, label = "miniplay") { playing -> Icon(if (playing) Icons.Rounded.Pause else Icons.Rounded.PlayArrow, if (playing) "Pause" else "Play") }
                }
            }
            val frac = if (np.durationMs > 0) np.positionMs.toFloat() / np.durationMs else 0f
            // The wave moves only while the music plays (paused, a still line: no idle animation).
            LinearWavyProgressIndicator(progress = { frac }, modifier = Modifier.fillMaxWidth().padding(horizontal = 16.dp).padding(bottom = 6.dp).height(8.dp),
                amplitude = { if (np.isPlaying) 1f else 0f })
        }
    }
}
