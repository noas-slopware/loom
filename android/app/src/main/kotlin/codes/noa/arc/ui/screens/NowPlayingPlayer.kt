package codes.noa.arc.ui.screens

import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.material3.Surface
import androidx.compose.animation.AnimatedContent
import androidx.compose.animation.Crossfade
import androidx.compose.animation.core.Animatable
import androidx.compose.animation.core.LinearEasing
import androidx.compose.animation.core.tween
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.scaleIn
import androidx.compose.animation.scaleOut
import androidx.compose.animation.slideInHorizontally
import androidx.compose.animation.slideOutHorizontally
import androidx.compose.animation.togetherWith
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.Orientation
import androidx.compose.foundation.gestures.draggable
import androidx.compose.foundation.gestures.rememberDraggableState
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.safeDrawingPadding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.pager.HorizontalPager
import androidx.compose.foundation.pager.PagerState
import androidx.compose.foundation.pager.rememberPagerState
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.rounded.QueueMusic
import androidx.compose.material.icons.rounded.Favorite
import androidx.compose.material.icons.rounded.FavoriteBorder
import androidx.compose.material.icons.rounded.GraphicEq
import androidx.compose.material.icons.rounded.KeyboardArrowDown
import androidx.compose.material.icons.rounded.Mic
import androidx.compose.material.icons.rounded.MoreHoriz
import androidx.compose.material.icons.rounded.Pause
import androidx.compose.material.icons.rounded.PlayArrow
import androidx.compose.material.icons.rounded.Repeat
import androidx.compose.material.icons.rounded.RepeatOne
import androidx.compose.material.icons.rounded.Shuffle
import androidx.compose.material.icons.rounded.SkipNext
import androidx.compose.material.icons.rounded.SkipPrevious
import androidx.compose.material.icons.rounded.Tune
import androidx.compose.material3.AssistChip
import androidx.compose.material3.AssistChipDefaults
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.ExperimentalMaterial3ExpressiveApi
import androidx.compose.material3.FilledIconToggleButton
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.IconButtonDefaults
import androidx.compose.material3.IconToggleButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.ModalBottomSheet
import androidx.compose.material3.Slider
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.runtime.snapshotFlow
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.layout.onSizeChanged
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.text.LinkAnnotation
import androidx.compose.ui.text.SpanStyle
import androidx.compose.ui.text.TextLinkStyles
import androidx.compose.ui.text.buildAnnotatedString
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.text.withLink
import androidx.compose.ui.unit.dp
import codes.noa.arc.player.NowPlaying
import codes.noa.arc.player.RepeatMode
import codes.noa.arc.player.usb.UsbDacState
import codes.noa.arc.ui.Actions
import codes.noa.arc.ui.LocalMarks
import codes.noa.arc.ui.components.Artwork
import codes.noa.arc.ui.components.EmptyState
import codes.noa.arc.ui.components.NpShared
import codes.noa.arc.ui.components.coverBackdrop
import codes.noa.arc.ui.components.formatDuration
import codes.noa.arc.ui.components.npSharedBounds
import codes.noa.arc.ui.components.npSharedElement
import codes.noa.arc.ui.components.rememberCoverColor
import codes.noa.arc.ui.model.TrackItem
import kotlinx.coroutines.flow.drop
import kotlin.math.abs

/** Drag-down to close: [onDrag] gets how far down the finger is (0..1 of the height), [onEnd] whether to close. */
class NpDismiss(val onDrag: (Float) -> Unit, val onEnd: (Boolean) -> Unit)

/**
 * Now Playing (ARC's `now_playing_playback_pane.dart`): collapse, quality pill, MUSE; the cover with the track details as
 * a pager over the queue (swipe to skip); tap the cover for the album, an artist name for that artist; seek bar;
 * repeat / previous / play / next / shuffle; queue, heart, lyrics, ⋯. The backdrop takes its colour from the cover, the
 * lyrics replace the cover with a cross-fade, and a drag down closes it ([dismiss]).
 */
@OptIn(ExperimentalMaterial3ExpressiveApi::class, ExperimentalMaterial3Api::class)
@Composable
fun NowPlayingScreen(np: NowPlaying, actions: Actions, usb: UsbDacState = UsbDacState(), onUsbVolume: (Float) -> Unit = {},
                     muse: codes.noa.arc.player.muse.MusePlan? = null, lyrics: LyricsState? = null, onLyrics: ((Boolean) -> Unit)? = null, onMuse: () -> Unit = {},
                     dismiss: NpDismiss? = null, direct: codes.noa.arc.player.direct.DirectState = codes.noa.arc.player.direct.DirectState(), radio: Boolean = true) {
    val ms = MaterialTheme.motionScheme

    var path by remember { mutableStateOf(false) }
    if (path) ModalBottomSheet(onDismissRequest = { path = false }) { SignalPathContent(np, usb, onUsbVolume, muse, direct) }
    val t = np.current
    val backdrop = coverBackdrop(rememberCoverColor(t?.image))
    val surface = MaterialTheme.colorScheme.surface
    var heightPx by remember { mutableIntStateOf(1) }
    var dragPx by remember { mutableFloatStateOf(0f) }
    val drag = if (dismiss == null) Modifier else Modifier.draggable(rememberDraggableState { d ->
        dragPx = (dragPx + d).coerceAtLeast(0f); dismiss.onDrag(dragPx / heightPx)
    }, Orientation.Vertical, onDragStarted = { dragPx = 0f }, onDragStopped = { v ->
        dismiss.onEnd(dragPx / heightPx > 0.2f || v > 1800f); dragPx = 0f
    })
    Box(Modifier.fillMaxSize().npSharedBounds(NpShared.CONTAINER).onSizeChanged { heightPx = it.height.coerceAtLeast(1) }
        .background(Brush.verticalGradient(0f to backdrop, 0.75f to surface)).then(drag)) {
        Column(Modifier.fillMaxSize().safeDrawingPadding().padding(horizontal = 24.dp)) {
            Row(Modifier.fillMaxWidth().padding(top = 8.dp), verticalAlignment = Alignment.CenterVertically) {
                IconButton(onClick = actions.closeNowPlaying) { Icon(Icons.Rounded.KeyboardArrowDown, "Collapse") }
                Spacer(Modifier.weight(1f))
                // ARC: the quality pill opens the signal path while playing; paused, it does nothing.
                AssistChip(onClick = { if (np.isPlaying) path = true }, label = { Text(np.qualityLabel ?: "High Quality") },
                    leadingIcon = { Icon(Icons.Rounded.GraphicEq, null, Modifier.size(AssistChipDefaults.IconSize), tint = MaterialTheme.colorScheme.primary) })
                Spacer(Modifier.weight(1f))
                IconButton(onClick = onMuse) { Icon(Icons.Rounded.Tune, "MUSE") }
            }
            if (t == null) {
                Box(Modifier.fillMaxSize(), contentAlignment = Alignment.Center) { EmptyState("Nothing playing", "Go find something to play!") }
                return@Column
            }
            // The lyrics last shown, so the cross-fade back to the cover still has them to fade out.
            var lastLyrics by remember { mutableStateOf<LyricsState?>(null) }
            if (lyrics != null) lastLyrics = lyrics
            val lyricsOn = lyrics != null
            val pager = rememberQueuePager(np, actions.skipTo)
            val queue = rememberLazyListState()
            // Room for two (the unfolded main screen, tablets): the player, and the queue or the lyrics beside it. Low and
            // wide (a phone on its side): cover and controls side by side. Cover screen: a column whose cover gives way
            // first, so the controls always fit (the zoomed cover screen is only ~650 dp tall).
            BoxWithConstraints(Modifier.fillMaxSize()) {
                val beside = maxWidth >= 700.dp && maxHeight >= 480.dp
                if (beside) Row(Modifier.fillMaxSize().padding(bottom = 16.dp), horizontalArrangement = Arrangement.spacedBy(32.dp)) {
                    Column(Modifier.weight(1f).widthIn(max = 560.dp).fillMaxHeight()) {
                        QueuePager(np, pager, actions, Modifier.weight(1f).fillMaxWidth(), details = true)
                        NowPlayingControls(np, t, actions, lyricsOn, onLyrics, queueBeside = true)
                    }
                    Surface(Modifier.weight(1f).fillMaxHeight(), shape = MaterialTheme.shapes.extraLarge, color = MaterialTheme.colorScheme.surfaceContainerLow) {
                        Crossfade(lyricsOn, animationSpec = ms.defaultEffectsSpec(), label = "lyrics") { on ->
                            if (on) LiveLyrics(lastLyrics ?: LyricsState.Loading, np, actions.seek, Modifier.fillMaxSize().padding(horizontal = 24.dp), MaterialTheme.colorScheme.surfaceContainerLow)
                            else QueueSheetContent(np, actions, radio, state = queue)
                        }
                    }
                } else if (maxWidth >= 600.dp) Row(Modifier.fillMaxSize().padding(bottom = 16.dp), verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(40.dp)) {
                    Crossfade(lyricsOn, Modifier.weight(1f).fillMaxHeight(), animationSpec = ms.defaultEffectsSpec(), label = "lyrics") { on ->
                        if (on) LiveLyrics(lastLyrics ?: LyricsState.Loading, np, actions.seek, Modifier.fillMaxSize())
                        else QueuePager(np, pager, actions, Modifier.fillMaxSize(), details = false)
                    }
                    Column(Modifier.weight(1f)) {
                        if (lyricsOn) SmallCoverRow(t) else SwappingDetails(t) { TrackDetails(it, actions, large = true) }
                        NowPlayingControls(np, t, actions, lyricsOn, onLyrics)
                    }
                } else Column(Modifier.fillMaxSize().padding(bottom = 12.dp), horizontalAlignment = Alignment.CenterHorizontally) {
                    Crossfade(lyricsOn, Modifier.weight(1f).fillMaxWidth(), animationSpec = ms.defaultEffectsSpec(), label = "lyrics") { on ->
                        if (on) Column { LiveLyrics(lastLyrics ?: LyricsState.Loading, np, actions.seek, Modifier.weight(1f).fillMaxWidth()); SmallCoverRow(t) }
                        else QueuePager(np, pager, actions, Modifier.fillMaxSize(), details = true)
                    }
                    Column { NowPlayingControls(np, t, actions, lyricsOn, onLyrics) }
                }
            }
        }
    }
}

/** [InlineLyrics] that follows the music: only this is built again as the position moves. */
@Composable
private fun LiveLyrics(state: LyricsState, np: NowPlaying, onSeek: (Long) -> Unit, modifier: Modifier, background: androidx.compose.ui.graphics.Color = MaterialTheme.colorScheme.surface) =
    InlineLyrics(state, codes.noa.arc.ui.components.positionOf(np), onSeek, modifier, background)

/**
 * The pager over the queue that follows the queue's current index and skips when the user settles on another page
 * (ARC's `ActiveTrackPagedBuilder`): the next page is next(), any other page plays from that index. Programmatic
 * scrolls (the index moving on its own) never skip. Shared by Now Playing and the mini player.
 */
@Composable
fun rememberQueuePager(np: NowPlaying, onSkip: (Int) -> Unit): PagerState {
    val pager = rememberPagerState(initialPage = np.index.coerceAtLeast(0)) { np.queue.size }
    val index by rememberUpdatedState(np.index)
    val skip by rememberUpdatedState(onSkip)
    LaunchedEffect(np.index, np.queue.size) {
        val target = np.index
        if (target < 0 || target >= pager.pageCount || pager.currentPage == target || pager.isScrollInProgress) return@LaunchedEffect
        if (abs(pager.currentPage - target) == 1) pager.animateScrollToPage(target) else pager.scrollToPage(target)
    }
    LaunchedEffect(pager) {
        snapshotFlow { pager.settledPage }.drop(1).collect { p ->
            if (p != index) skip(p)
        }
    }
    return pager
}

@Composable
private fun QueuePager(np: NowPlaying, pager: PagerState, actions: Actions, modifier: Modifier, details: Boolean) {
    HorizontalPager(pager, modifier, beyondViewportPageCount = 1, pageSpacing = 24.dp, key = { i -> "$i:${np.queue.getOrNull(i)?.id}" }) { i ->
        val t = np.queue.getOrNull(i) ?: return@HorizontalPager
        val current = i == np.index
        Column(Modifier.fillMaxSize(), verticalArrangement = Arrangement.Center) {
            // ARC's `_albumImageTapHandler`: Now Playing closes and the playing track's album opens.
            Artwork(t.image, Modifier.weight(1f, fill = false).padding(vertical = 8.dp).align(Alignment.CenterHorizontally)
                .then(if (current) Modifier.npSharedElement(NpShared.COVER) else Modifier)
                .clickable(enabled = t.albumId != null, onClickLabel = "Go to album", role = Role.Button) { t.albumId?.let(actions.openAlbum) },
                MaterialTheme.shapes.extraLarge, size = 1000)
            if (details) { Spacer(Modifier.height(16.dp)); TrackDetails(t, actions, large = true) }
        }
    }
}

/** Title (not tappable, as in ARC), then the artist line: every artist its own link to that artist's page. */
@Composable
private fun TrackDetails(t: TrackItem, actions: Actions, large: Boolean) {
    Text(t.title, Modifier.fillMaxWidth(), style = if (large) MaterialTheme.typography.headlineSmall else MaterialTheme.typography.titleMedium,
        fontWeight = FontWeight.SemiBold, maxLines = 2, overflow = TextOverflow.Ellipsis)
    ArtistLine(t, actions, if (large) MaterialTheme.typography.titleMedium else MaterialTheme.typography.bodySmall)
}

/** "A, B": each name with an id opens its artist (ARC's artist line), names without one are plain text. */
@Composable
fun ArtistLine(t: TrackItem, actions: Actions, style: androidx.compose.ui.text.TextStyle, modifier: Modifier = Modifier) {
    val link = TextLinkStyles(SpanStyle(color = MaterialTheme.colorScheme.primary), pressedStyle = SpanStyle(color = MaterialTheme.colorScheme.primary.copy(alpha = 0.6f)))
    val text = buildAnnotatedString {
        t.artistLine.forEachIndexed { i, (name, id) ->
            if (i > 0) append(", ")
            if (id == null) append(name) else withLink(LinkAnnotation.Clickable("artist:$id", link) { actions.openArtist(id) }) { append(name) }
        }
    }
    Text(text, modifier.fillMaxWidth(), style = style, color = MaterialTheme.colorScheme.primary, maxLines = 1, overflow = TextOverflow.Ellipsis)
}

@Composable
private fun SmallCoverRow(t: TrackItem) {
    Row(Modifier.fillMaxWidth().padding(vertical = 8.dp), verticalAlignment = Alignment.CenterVertically) {
        Artwork(t.image, Modifier.size(56.dp), MaterialTheme.shapes.small)
        Column(Modifier.padding(start = 12.dp)) {
            Text(t.title, style = MaterialTheme.typography.titleMedium, maxLines = 1, overflow = TextOverflow.Ellipsis)
            Text(t.artists.joinToString(", "), style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant, maxLines = 1)
        }
    }
}

/** Seek bar: the thumb glides between the player's half-second ticks, follows the finger while dragged and seeks once on release. */
@Composable
fun SeekBar(np: NowPlaying, durMs: Long, onSeek: (Long) -> Unit, inline: Boolean = false) {
    val positionMs = codes.noa.arc.ui.components.positionOf(np)
    val frac = if (durMs > 0) (positionMs.toFloat() / durMs).coerceIn(0f, 1f) else 0f
    val shown = remember { Animatable(frac) }
    // Ticks arrive only while playing; a jump (seek, new track) snaps instead of sweeping across the bar.
    LaunchedEffect(frac) { if (abs(frac - shown.value) > 0.02f || !np.isPlaying) shown.snapTo(frac) else shown.animateTo(frac, tween(500, easing = LinearEasing)) }
    var dragging by remember { mutableStateOf<Float?>(null) }
    val value = dragging ?: shown.value
    val at = formatDuration(if (dragging != null) value * durMs / 1000.0 else positionMs / 1000.0)
    // In the player bar the rest of the line needs a colour of its own: the default one is the bar's.
    val colors = if (inline) androidx.compose.material3.SliderDefaults.colors(inactiveTrackColor = MaterialTheme.colorScheme.onSecondaryContainer.copy(alpha = 0.18f))
        else androidx.compose.material3.SliderDefaults.colors()
    val slider: @Composable (Modifier) -> Unit = { m -> Slider(value = value, onValueChange = { dragging = it }, modifier = m, colors = colors,
        onValueChangeFinished = { dragging?.let { onSeek((it * durMs).toLong()) }; dragging = null }) }
    if (inline) Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
        Text(at, style = MaterialTheme.typography.labelMedium); slider(Modifier.weight(1f)); Text(formatDuration(durMs / 1000.0), style = MaterialTheme.typography.labelMedium)
    } else {
        slider(Modifier)
        Row(Modifier.fillMaxWidth()) {
            Text(at, style = MaterialTheme.typography.labelMedium)
            Spacer(Modifier.weight(1f))
            Text(formatDuration(durMs / 1000.0), style = MaterialTheme.typography.labelMedium)
        }
    }
}

@OptIn(ExperimentalMaterial3ExpressiveApi::class)
@Composable
private fun NowPlayingControls(np: NowPlaying, t: TrackItem, actions: Actions, lyricsOn: Boolean = false, onLyrics: ((Boolean) -> Unit)? = null, queueBeside: Boolean = false) {
    val ms = MaterialTheme.motionScheme

    Spacer(Modifier.height(12.dp))
    val dur = if (np.durationMs > 0) np.durationMs else ((t.lengthSec ?: 0.0) * 1000).toLong()
    SeekBar(np, dur, actions.seek)
    Spacer(Modifier.height(8.dp))
    Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween, verticalAlignment = Alignment.CenterVertically) {
        IconToggleButton(checked = np.repeat != RepeatMode.Off, onCheckedChange = { actions.repeat() }, shapes = IconButtonDefaults.toggleableShapes(), colors = modeToggleColors()) {
            Crossfade(np.repeat == RepeatMode.One, animationSpec = ms.fastEffectsSpec(), label = "repeat") { one ->
                Icon(if (one) Icons.Rounded.RepeatOne else Icons.Rounded.Repeat, "Repeat")
            }
        }
        IconButton(onClick = actions.previous, shapes = IconButtonDefaults.shapes(), modifier = Modifier.size(56.dp)) { Icon(Icons.Rounded.SkipPrevious, "Previous", Modifier.size(36.dp)) }
        // Play / pause: the button morphs from round (paused) to a rounded square (playing), the icon swaps with a scale.
        FilledIconToggleButton(checked = np.isPlaying, onCheckedChange = { actions.toggle() }, shapes = IconButtonDefaults.toggleableShapes(),
            modifier = Modifier.size(IconButtonDefaults.largeContainerSize(IconButtonDefaults.IconButtonWidthOption.Wide)),
            colors = IconButtonDefaults.filledIconToggleButtonColors(containerColor = MaterialTheme.colorScheme.primary, contentColor = MaterialTheme.colorScheme.onPrimary,
                checkedContainerColor = MaterialTheme.colorScheme.primary, checkedContentColor = MaterialTheme.colorScheme.onPrimary)) {
            AnimatedContent(np.isPlaying, transitionSpec = {
                (scaleIn(ms.fastSpatialSpec(), 0.6f) + fadeIn(ms.fastEffectsSpec())) togetherWith
                    (scaleOut(ms.fastSpatialSpec(), 0.6f) + fadeOut(ms.fastEffectsSpec()))
            }, label = "playpause") { playing ->
                Icon(if (playing) Icons.Rounded.Pause else Icons.Rounded.PlayArrow, if (playing) "Pause" else "Play", Modifier.size(40.dp))
            }
        }
        IconButton(onClick = actions.next, shapes = IconButtonDefaults.shapes(), modifier = Modifier.size(56.dp)) { Icon(Icons.Rounded.SkipNext, "Next", Modifier.size(36.dp)) }
        IconToggleButton(checked = np.shuffle, onCheckedChange = { actions.shuffle(it) }, shapes = IconButtonDefaults.toggleableShapes(), colors = modeToggleColors()) { Icon(Icons.Rounded.Shuffle, "Shuffle") }
    }
    Spacer(Modifier.height(16.dp))
    Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceAround, verticalAlignment = Alignment.CenterVertically) {
        // With the queue beside the player, this button and the mic choose what is shown there.
        if (queueBeside) IconToggleButton(checked = !lyricsOn, onCheckedChange = { onLyrics?.invoke(false) }, shapes = IconButtonDefaults.toggleableShapes(), colors = modeToggleColors()) {
            Icon(Icons.AutoMirrored.Rounded.QueueMusic, "Queue") }
        else IconButton(onClick = actions.openQueue, shapes = IconButtonDefaults.shapes()) { Icon(Icons.AutoMirrored.Rounded.QueueMusic, "Queue") }
        val marks = LocalMarks.current
        val fav = marks.isFavorite("track", t.id)
        if (marks.canFavorite("track", t.id, t.source)) IconToggleButton(checked = fav, onCheckedChange = { actions.favorite("track", t.id, it) }, shapes = IconButtonDefaults.toggleableShapes()) {
            // The heart cross-fades between its states with a little pop (ARC cross-fades it).
            AnimatedContent(fav, transitionSpec = {
                (scaleIn(ms.fastSpatialSpec(), 0.5f) + fadeIn(ms.fastEffectsSpec())) togetherWith fadeOut(ms.fastEffectsSpec())
            }, label = "heart") { on ->
                Icon(if (on) Icons.Rounded.Favorite else Icons.Rounded.FavoriteBorder, if (on) "Remove from favorites" else "Favorite")
            }
        }
        // The mic toggles lyrics mode in place (a filled accent circle while on).
        if (onLyrics != null) FilledIconToggleButton(checked = lyricsOn, onCheckedChange = onLyrics, shapes = IconButtonDefaults.toggleableShapes()) { Icon(Icons.Rounded.Mic, "Lyrics") }
        else IconButton(onClick = { actions.viewLyrics(t) }, shapes = IconButtonDefaults.shapes()) { Icon(Icons.Rounded.Mic, "Lyrics") }
        IconButton(onClick = { actions.trackMenu(t) }, shapes = IconButtonDefaults.shapes()) { Icon(Icons.Rounded.MoreHoriz, "More") }
    }
    np.error?.let { Text(it, style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.error, textAlign = TextAlign.Center, modifier = Modifier.fillMaxWidth()) }
}

/** The track details in the wide layout slide with the track change (ARC's `AnimatedContentSwapper`). */
@Composable
private fun SwappingDetails(t: TrackItem, content: @Composable (TrackItem) -> Unit) {
    val ms = MaterialTheme.motionScheme

    AnimatedContent(t, transitionSpec = {
        (slideInHorizontally(ms.defaultSpatialSpec()) { it / 6 } + fadeIn(ms.defaultEffectsSpec())) togetherWith
            (slideOutHorizontally(ms.defaultSpatialSpec()) { -it / 6 } + fadeOut(ms.fastEffectsSpec()))
    }, contentKey = { it.id }, label = "details") { Column { content(it) } }
}

/** Repeat and shuffle: off is a dimmed icon, on sits in a tonal container, so the mode reads at a glance (ARC dims the off ones). */
@Composable
private fun modeToggleColors() = IconButtonDefaults.iconToggleButtonColors(
    contentColor = MaterialTheme.colorScheme.onSurfaceVariant,
    checkedContainerColor = MaterialTheme.colorScheme.secondaryContainer,
    checkedContentColor = MaterialTheme.colorScheme.onSecondaryContainer,
)
