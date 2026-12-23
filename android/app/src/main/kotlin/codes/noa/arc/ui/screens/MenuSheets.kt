package codes.noa.arc.ui.screens


import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.rounded.Label
import androidx.compose.material.icons.automirrored.rounded.QueueMusic
import androidx.compose.material.icons.rounded.Add
import androidx.compose.material.icons.rounded.Lyrics
import androidx.compose.material.icons.rounded.Person
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.ListItem
import androidx.compose.material3.ListItemDefaults
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.drawWithCache
import androidx.compose.ui.graphics.BlendMode
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.CompositingStrategy
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import codes.noa.arc.proto.Lrc
import codes.noa.arc.ui.components.Artwork
import codes.noa.arc.ui.components.Loading
import codes.noa.arc.ui.model.CreditLine
import codes.noa.arc.ui.model.LyricsData
import codes.noa.arc.ui.model.TrackItem

/** A sheet's header: artwork, title and the line under it (ARC's `trackHeaderMenuItem`). */
@Composable
fun SheetHeader(image: String?, title: String, sub: String, round: Boolean = false) {
    Row(Modifier.padding(horizontal = 20.dp, vertical = 12.dp), verticalAlignment = Alignment.CenterVertically) {
        if (round && image == null) InitialsAvatar(title, Modifier.size(56.dp))
        else Artwork(image, Modifier.size(56.dp), if (round) androidx.compose.foundation.shape.CircleShape else MaterialTheme.shapes.medium)
        Spacer(Modifier.width(14.dp))
        Column {
            Text(title, style = MaterialTheme.typography.titleMedium, maxLines = 1, overflow = TextOverflow.Ellipsis)
            if (sub.isNotEmpty()) Text(sub, style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant, maxLines = 1, overflow = TextOverflow.Ellipsis)
        }
    }
}

fun TrackItem.headerLine() = listOfNotNull(artists.joinToString(", ").ifEmpty { null }, albumTitle).joinToString(" · ")

/** One row of a picker: a playlist or a tag. */
data class PickRow(val id: String, val title: String, val subtitle: String, val image: String?)

/**
 * Add to playlist / Add to tag (ARC: "Add to playlist" with "New playlist..." first, "Add to tag" with "New tag..."):
 * the user's own collections, newest change first.
 */
@Composable
fun PickerSheetContent(title: String, newLabel: String, rows: List<PickRow>, emptyText: String, icon: androidx.compose.ui.graphics.vector.ImageVector,
                       onNew: () -> Unit, onPick: (PickRow) -> Unit) {
    LazyColumn(Modifier.fillMaxWidth(), contentPadding = PaddingValues(bottom = 24.dp)) {
        item {
            Text(title, Modifier.padding(start = 24.dp, top = 8.dp, bottom = 8.dp), style = MaterialTheme.typography.titleLarge, fontWeight = FontWeight.SemiBold)
            ListItem(headlineContent = { Text(newLabel) }, leadingContent = {
                Box(Modifier.size(48.dp), contentAlignment = Alignment.Center) { Icon(Icons.Rounded.Add, null, tint = MaterialTheme.colorScheme.primary) }
            }, modifier = Modifier.clickable(onClick = onNew), colors = ListItemDefaults.colors(containerColor = androidx.compose.ui.graphics.Color.Transparent))
            HorizontalDivider()
            if (rows.isEmpty()) Text(emptyText, Modifier.padding(24.dp), style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.onSurfaceVariant)
        }
        items(rows, key = { it.id }) { r ->
            ListItem(headlineContent = { Text(r.title, maxLines = 1, overflow = TextOverflow.Ellipsis) },
                supportingContent = { if (r.subtitle.isNotEmpty()) Text(r.subtitle, maxLines = 1) },
                leadingContent = { Artwork(r.image, Modifier.size(48.dp), MaterialTheme.shapes.small, fallback = icon) },
                modifier = Modifier.clickable { onPick(r) }, colors = ListItemDefaults.colors(containerColor = androidx.compose.ui.graphics.Color.Transparent))
        }
    }
}

val PlaylistIcon = Icons.AutoMirrored.Rounded.QueueMusic
val TagIcon = Icons.AutoMirrored.Rounded.Label

/** The name prompt behind "New playlist..." and "New tag...". */
@Composable
fun NameDialog(title: String, hint: String, confirm: String, onDismiss: () -> Unit, initial: String = "", onConfirm: (String) -> Unit) {
    var name by remember { mutableStateOf(initial) }
    AlertDialog(onDismissRequest = onDismiss, title = { Text(title) },
        text = { OutlinedTextField(name, { name = it }, placeholder = { Text(hint) }, singleLine = true, modifier = Modifier.fillMaxWidth()) },
        confirmButton = { TextButton(onClick = { onConfirm(name.trim()) }, enabled = name.isNotBlank()) { Text(confirm) } },
        dismissButton = { TextButton(onClick = onDismiss) { Text("Cancel") } })
}

/**
 * ARC's duplicate prompt (arc-l10n-en.tsv "Duplicate track found" ... "Skip duplicates"): one track or all of them
 * already in the playlist: Cancel / Add anyway; some of them: Skip duplicates / Add anyway.
 */
@Composable
fun DuplicateDialog(playlist: String, total: Int, duplicates: Int, onDismiss: () -> Unit, onAdd: (skipDuplicates: Boolean) -> Unit) {
    val text = when {
        total == 1 -> "This track is already in your \"$playlist\" playlist."
        duplicates == total -> "These tracks are already in your \"$playlist\" playlist."
        else -> "Some of these tracks are already in your \"$playlist\" playlist."
    }
    val some = duplicates in 1 until total
    AlertDialog(onDismissRequest = onDismiss, title = { Text(if (duplicates == 1) "Duplicate track found" else "Duplicate tracks found") }, text = { Text(text) },
        confirmButton = { TextButton(onClick = { onAdd(false) }) { Text("Add anyway") } },
        dismissButton = { TextButton(onClick = { if (some) onAdd(true) else onDismiss() }) { Text(if (some) "Skip duplicates" else "Cancel") } })
}

/** Loading state of the lyrics sheet. */
sealed interface LyricsState {
    data object Loading : LyricsState
    data object None : LyricsState
    data object Failed : LyricsState
    data class Loaded(val data: LyricsData) : LyricsState
}

/**
 * View lyrics. With LRC lines and the track playing, the sung line follows the player's position (the existing player
 * tick; nothing polls here) and a tap on a line seeks there, as ARC's lyrics view does (`_handleLrcLineSelection`).
 * Otherwise the plain text.
 */
@Composable
fun LyricsSheetContent(t: TrackItem, state: LyricsState, positionMs: Long?, onSeek: (Long) -> Unit) {
    Column(Modifier.fillMaxWidth()) {
        SheetHeader(t.image, t.title, t.headerLine())
        HorizontalDivider()
        when (state) {
            LyricsState.Loading -> Loading(Modifier.fillMaxWidth().height(240.dp))
            LyricsState.None, LyricsState.Failed -> Column(Modifier.fillMaxWidth().padding(vertical = 48.dp), horizontalAlignment = Alignment.CenterHorizontally) {
                Icon(Icons.Rounded.Lyrics, null, Modifier.size(48.dp), tint = MaterialTheme.colorScheme.onSurfaceVariant)
                Spacer(Modifier.height(12.dp))
                Text(if (state == LyricsState.None) "No lyrics available for this track" else "There was a problem loading lyrics. Try again later",
                    style = MaterialTheme.typography.bodyLarge, color = MaterialTheme.colorScheme.onSurfaceVariant, textAlign = TextAlign.Center)
            }
            is LyricsState.Loaded -> {
                val d = state.data
                val synced = d.lines.isNotEmpty() && positionMs != null
                val list = rememberLazyListState()
                val current = if (synced) Lrc.indexAt(d.lines, positionMs!!) else -1
                if (synced) LaunchedEffect(current) { if (current >= 0) list.animateScrollToItem((current - 2).coerceAtLeast(0)) }
                LazyColumn(Modifier.fillMaxWidth().weight(1f, fill = false), state = list, contentPadding = PaddingValues(horizontal = 24.dp, vertical = 16.dp),
                    verticalArrangement = Arrangement.spacedBy(if (synced) 14.dp else 4.dp)) {
                    if (synced) itemsIndexed(d.lines) { i, line ->
                        val past = i < current
                        Text(line.text.ifEmpty { "♪" }, Modifier.fillMaxWidth().clickable { onSeek(line.ms) },
                            style = MaterialTheme.typography.headlineSmall, fontWeight = if (i == current) FontWeight.SemiBold else FontWeight.Normal,
                            color = when { i == current -> MaterialTheme.colorScheme.primary; past -> MaterialTheme.colorScheme.onSurfaceVariant.copy(alpha = 0.6f)
                                else -> MaterialTheme.colorScheme.onSurfaceVariant })
                    } else item {
                        Text(d.text ?: d.lines.joinToString("\n") { it.text }, style = MaterialTheme.typography.bodyLarge)
                    }
                    val by = listOfNotNull(d.author?.let { "Lyrics by $it" }, d.publisher).joinToString(" · ")
                    if (by.isNotEmpty()) item {
                        Text(by, Modifier.padding(top = 16.dp, bottom = 8.dp), style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
                    }
                }
            }
        }
    }
}

/**
 * Credits (np_credits): "Composers and performers", two columns per credit: the role right-aligned in UPPERCASE grey, the
 * name in the accent colour (tap: the artist), grouped by role in credit order.
 */
@Composable
fun CreditsSheetContent(t: TrackItem, onArtist: (String) -> Unit) {
    val rows = t.credits.flatMap { c -> c.roles.split(", ").filter { it.isNotBlank() }.ifEmpty { listOf("") }.map { r -> r to c } }
    val byRole = rows.groupBy({ it.first }, { it.second })
    LazyColumn(Modifier.fillMaxWidth(), contentPadding = PaddingValues(bottom = 24.dp)) {
        item { SheetHeader(t.image, t.title, t.headerLine()); HorizontalDivider()
            Text("Composers and performers", Modifier.fillMaxWidth().padding(top = 16.dp, bottom = 8.dp), style = MaterialTheme.typography.titleMedium,
                fontWeight = FontWeight.SemiBold, textAlign = TextAlign.Center) }
        byRole.forEach { (role, people) -> items(people) { c ->
            androidx.compose.foundation.layout.Row(Modifier.fillMaxWidth().padding(horizontal = 20.dp, vertical = 6.dp), verticalAlignment = Alignment.CenterVertically) {
                Text(role.uppercase(), Modifier.weight(1f).padding(end = 12.dp), style = MaterialTheme.typography.labelLarge, color = MaterialTheme.colorScheme.onSurfaceVariant,
                    textAlign = TextAlign.End, maxLines = 1)
                Text(c.name, Modifier.weight(1f).then(if (c.artistId != null) Modifier.clickable { onArtist(c.artistId) } else Modifier),
                    style = MaterialTheme.typography.bodyLarge, color = MaterialTheme.colorScheme.primary, maxLines = 1)
            }
        } }
    }
}

/** The content itself fades out at its top and bottom, so whatever is behind it (Now Playing's gradient) shows through. */
private fun Modifier.fadingEdges(edge: Dp) = graphicsLayer { compositingStrategy = CompositingStrategy.Offscreen }.drawWithCache {
    val part = (edge.toPx() / size.height).coerceIn(0f, 0.5f)
    val mask = Brush.verticalGradient(0f to Color.Transparent, part to Color.Black, 1f - part to Color.Black, 1f to Color.Transparent)
    onDrawWithContent {
        drawContent()
        drawRect(mask, blendMode = BlendMode.DstIn)
    }
}

/**
 * Lyrics inside Now Playing (np_lyrics): synced lines fill the top, the sung line bright and large, past and future
 * dimmed, top and bottom fade out, auto-scroll; a tap on a line seeks there. Plain text when there is no LRC.
 */
@Composable
fun InlineLyrics(state: LyricsState, positionMs: Long, onSeek: (Long) -> Unit, modifier: Modifier = Modifier) {
    Box(modifier) {
        when (state) {
            LyricsState.Loading -> Loading(Modifier.fillMaxSize())
            LyricsState.None, LyricsState.Failed -> Text(if (state == LyricsState.None) "No lyrics available for this track" else "There was a problem loading lyrics. Try again later",
                Modifier.align(Alignment.Center), style = MaterialTheme.typography.bodyLarge, color = MaterialTheme.colorScheme.onSurfaceVariant)
            is LyricsState.Loaded -> {
                val d = state.data
                val list = rememberLazyListState()
                val current = if (d.lines.isNotEmpty()) Lrc.indexAt(d.lines, positionMs) else -1
                if (current >= 0) LaunchedEffect(current) { list.animateScrollToItem((current - 1).coerceAtLeast(0)) }
                LazyColumn(Modifier.fillMaxSize().fadingEdges(32.dp), state = list, contentPadding = PaddingValues(vertical = 32.dp), verticalArrangement = Arrangement.spacedBy(12.dp)) {
                    if (d.lines.isNotEmpty()) itemsIndexed(d.lines) { i, line ->
                        Text(line.text.ifEmpty { "♪" }, Modifier.fillMaxWidth().clickable { onSeek(line.ms) },
                            style = if (i == current) MaterialTheme.typography.headlineMedium else MaterialTheme.typography.headlineSmall, fontWeight = FontWeight.Bold,
                            color = if (i == current) MaterialTheme.colorScheme.onSurface else MaterialTheme.colorScheme.onSurface.copy(alpha = 0.35f))
                    } else item { Text(d.text ?: "", style = MaterialTheme.typography.titleLarge) }
                }
            }
        }
    }
}
