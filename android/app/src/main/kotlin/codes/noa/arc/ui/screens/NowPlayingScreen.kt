package codes.noa.arc.ui.screens

import androidx.compose.foundation.selection.toggleable
import androidx.compose.material.icons.rounded.Favorite
import androidx.compose.material.icons.rounded.LibraryAdd
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import codes.noa.arc.ui.AddTarget
import codes.noa.arc.ui.LocalMarks
import codes.noa.arc.ui.TagTarget
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.rounded.PlaylistAdd
import androidx.compose.material.icons.automirrored.rounded.QueueMusic
import androidx.compose.material.icons.rounded.Album
import androidx.compose.material.icons.rounded.FavoriteBorder
import androidx.compose.material.icons.rounded.Folder
import androidx.compose.material.icons.rounded.GraphicEq
import androidx.compose.material.icons.rounded.KeyboardArrowDown
import androidx.compose.material.icons.automirrored.rounded.Label
import androidx.compose.material.icons.rounded.Lyrics
import androidx.compose.material.icons.rounded.MoreHoriz
import androidx.compose.material.icons.rounded.MoreTime
import androidx.compose.material.icons.rounded.Pause
import androidx.compose.material.icons.rounded.Person
import androidx.compose.material.icons.rounded.Piano
import androidx.compose.material.icons.rounded.PlayArrow
import androidx.compose.material.icons.automirrored.rounded.PlaylistPlay
import androidx.compose.material.icons.rounded.Radio
import androidx.compose.material.icons.rounded.Repeat
import androidx.compose.material.icons.rounded.RepeatOne
import androidx.compose.material.icons.rounded.Shuffle
import androidx.compose.material.icons.rounded.SkipNext
import androidx.compose.material.icons.rounded.SkipPrevious
import androidx.compose.material.icons.automirrored.rounded.Subject
import androidx.compose.material3.AssistChip
import androidx.compose.material3.AssistChipDefaults
import androidx.compose.material3.ExperimentalMaterial3ExpressiveApi
import androidx.compose.material3.FilledIconButton
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material.icons.rounded.Block
import androidx.compose.material.icons.rounded.RemoveCircleOutline
import androidx.compose.material.icons.rounded.Mic
import androidx.compose.material.icons.rounded.Tune
import androidx.compose.material.icons.rounded.LibraryAddCheck
import androidx.compose.material.icons.rounded.DeleteForever
import androidx.compose.material.icons.rounded.Download
import androidx.compose.material.icons.rounded.DownloadDone
import androidx.compose.material.icons.rounded.Redo
import androidx.compose.foundation.layout.widthIn
import androidx.compose.material3.IconButton
import androidx.compose.material3.IconButtonDefaults
import androidx.compose.material3.IconToggleButton
import androidx.compose.material3.ListItem
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Slider
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import codes.noa.arc.player.NowPlaying
import codes.noa.arc.player.usb.UsbDacState
import androidx.compose.material3.ModalBottomSheet
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import codes.noa.arc.player.RepeatMode
import codes.noa.arc.ui.Actions
import codes.noa.arc.ui.components.Artwork
import codes.noa.arc.ui.components.EmptyState
import codes.noa.arc.ui.components.TrackRow
import codes.noa.arc.ui.components.formatDuration
import codes.noa.arc.ui.model.TrackItem


/** Queue sheet: Roon Radio toggle, Queue, Clear upcoming / Clear all, Upcoming rows (arc-ux.md, Now Playing). */
@Composable
fun QueueSheetContent(np: NowPlaying, actions: Actions, radio: Boolean = true, onRadio: (Boolean) -> Unit = actions.setAutoRadio,
                      state: androidx.compose.foundation.lazy.LazyListState = androidx.compose.foundation.lazy.rememberLazyListState()) {
    LazyColumn(Modifier.fillMaxWidth(), state, contentPadding = PaddingValues(bottom = 24.dp)) {
        item {
            ListItem(headlineContent = { Text("Roon Radio") }, supportingContent = { Text("Starts after the music ends") },
                leadingContent = { Icon(Icons.Rounded.Radio, null) }, trailingContent = { Switch(checked = radio, onCheckedChange = null) },
                // The whole row switches Roon Radio, not only the switch.
                modifier = Modifier.toggleable(value = radio, role = androidx.compose.ui.semantics.Role.Switch, onValueChange = onRadio))
            HorizontalDivider()
            Row(Modifier.fillMaxWidth().padding(start = 20.dp, end = 8.dp, top = 12.dp), verticalAlignment = Alignment.CenterVertically) {
                Text("Queue", style = MaterialTheme.typography.titleLarge, modifier = Modifier.weight(1f))
                // ARC's ClearButton: "Clear upcoming" while tracks follow the current one, else "Clear all" (the whole queue).
                if (np.upcoming.isNotEmpty() && np.index >= 0) TextButton(onClick = actions.clearUpcoming) { Text("Clear upcoming") }
                else if (np.queue.isNotEmpty()) TextButton(onClick = actions.clearAll) { Text("Clear all") }
            }
            np.current?.let { TrackRow(it, playing = true, showArt = true, onClick = {}, onMore = { actions.trackMenu(it) }) }
            Text("Upcoming", Modifier.padding(start = 20.dp, top = 12.dp, bottom = 4.dp), style = MaterialTheme.typography.labelLarge, color = MaterialTheme.colorScheme.primary)
        }
        itemsIndexed(np.upcoming, key = { i, t -> "${np.index + 1 + i}:${t.id}" }) { i, t -> Box(Modifier.animateItem()) {
            TrackRow(if (t.playedHow == "radio") t.copy(subtitle = listOf("Roon Radio", t.subtitle).filter { it.isNotEmpty() }.joinToString(" · ")) else t,
                showArt = true, onClick = { actions.skipTo(np.index + 1 + i) }, onMore = { actions.trackMenu(t) }) }
        }
    }
}

/** One entry of a ⋯ menu sheet. */
data class SheetEntry(val label: String, val icon: ImageVector, val run: () -> Unit)

/**
 * Track ⋯ menu with ARC's entries in ARC's order (`TrackMenu.show`): play actions; library, favorite, Listen Later,
 * Add to playlist, Add to tag; lyrics, credits, Go to album / composition / folder / each artist. Every entry has a
 * backend; entries that do not apply to this track are left out, as ARC does.
 */
/** The four round buttons on top of a ⋯ sheet (np_more): Play now, Add next, Add to queue with the queue's total duration, Start radio. */
@Composable
fun RoundActions(queueSec: Double, onPlay: () -> Unit, onNext: () -> Unit, onQueue: () -> Unit, onRadio: () -> Unit) {
    Row(Modifier.fillMaxWidth().padding(horizontal = 12.dp, vertical = 12.dp), horizontalArrangement = Arrangement.SpaceEvenly) {
        listOf(Triple("Play now", Icons.Rounded.PlayArrow, onPlay), Triple("Add next", Icons.Rounded.Redo, onNext),
            Triple("Add to queue", Icons.AutoMirrored.Rounded.PlaylistAdd, onQueue), Triple("Start radio", Icons.Rounded.Radio, onRadio)).forEach { (label, icon, run) ->
            Column(Modifier.widthIn(min = 72.dp).clickable(onClick = run).padding(4.dp), horizontalAlignment = Alignment.CenterHorizontally) {
                androidx.compose.material3.FilledTonalIconButton(onClick = run, Modifier.size(56.dp)) { Icon(icon, null) }
                Text(label, style = MaterialTheme.typography.labelSmall, modifier = Modifier.padding(top = 6.dp))
                if (label == "Add to queue") Text(formatDuration(queueSec), style = MaterialTheme.typography.labelSmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
            }
        }
    }
}

/**
 * Track ⋯ sheet (np_more): header; the four round buttons; Favorite, Listen Later, Add to playlist..., Add to tag... (and
 * Add to library for streaming tracks); then View lyrics, View credits, Go to album / composition / folder / each artist.
 */
@Composable
fun TrackMenuContent(t: TrackItem, queueSec: Double, actions: Actions, onDismiss: () -> Unit = {}, ctx: codes.noa.arc.ui.TrackContext = codes.noa.arc.ui.TrackContext.None,
                     onRemoveFromPlaylist: () -> Unit = {}) {
    val marks = LocalMarks.current
    var folder by remember(t.id) { mutableStateOf<codes.noa.arc.proto.FolderLocation?>(null) }
    // Go to folder appears once the Core names the file's folder (`folderForTrackItem`: library tracks only).
    if (t.isLocal) LaunchedEffect(t.id) { folder = runCatching { actions.trackFolder(t) }.getOrNull() }
    val inLater = actions.isListenLater("track", t.id)
    val fav = marks.isFavorite("track", t.id)
    val groups = listOf(
        listOfNotNull(
            if (marks.canFavorite("track", t.id, t.source)) SheetEntry(if (fav) "Remove from favorites" else "Favorite", if (fav) Icons.Rounded.Favorite else Icons.Rounded.FavoriteBorder) {
                actions.favorite("track", t.id, !fav) } else null,
            SheetEntry(if (inLater) "Remove from Listen Later" else "Listen Later", Icons.Rounded.MoreTime) { actions.listenLater("track", t.id, !inLater) },
            if (marks.canAddToLibrary("track", t.id, t.source)) SheetEntry("Add to library", Icons.Rounded.LibraryAdd) { actions.library("track", t.id, listOf(t.source), true) } else null,
            SheetEntry("Add to playlist...", Icons.AutoMirrored.Rounded.PlaylistAdd) { actions.addToPlaylist(AddTarget(t.title) { listOf(t.id) }) },
            // In a playlist the user may edit, ARC adds Remove from playlist right after Add to playlist... (pl_track_more).
            if (ctx is codes.noa.arc.ui.TrackContext.Playlist && ctx.canEdit) SheetEntry("Remove from playlist", Icons.Rounded.RemoveCircleOutline) { onRemoveFromPlaylist() } else null,
            SheetEntry("Add to tag...", Icons.AutoMirrored.Rounded.Label) { actions.addToTag(TagTarget(t.title, "track", t.id)) },
        ),
        listOfNotNull(
            if (t.hasLyrics || t.hasLrc) SheetEntry("View lyrics", Icons.Rounded.Lyrics) { actions.viewLyrics(t) } else null,
            if (t.credits.isNotEmpty()) SheetEntry("View credits", Icons.AutoMirrored.Rounded.Subject) { actions.viewCredits(t) } else null,
            // On its own album page there is no Go to album (album_track_more).
            t.albumId?.takeIf { ctx != codes.noa.arc.ui.TrackContext.Album }?.let { id -> SheetEntry("Go to album", Icons.Rounded.Album) { actions.openAlbum(id) } },
            t.compositionId?.let { id -> SheetEntry("Go to composition", Icons.Rounded.Piano) { actions.openComposition(id) } },
            folder?.let { loc -> SheetEntry("Go to folder", Icons.Rounded.Folder) { actions.openFolder(loc) } },
        ) + t.artistLinks.map { a -> SheetEntry("Go to ${a.name}", Icons.Rounded.Person) { actions.openArtist(a.id) } } +
            SheetEntry(if (marks.isBanned("track", t.id)) "Unban this track" else "Ban this track", Icons.Rounded.Block) { actions.ban("track", t.id, !marks.isBanned("track", t.id)) },
    ).filter { it.isNotEmpty() }
    LazyColumn(Modifier.fillMaxWidth(), contentPadding = PaddingValues(bottom = 24.dp)) {
        item {
            SheetHeader(t.image, t.title, t.headerLine())
            RoundActions(queueSec, { actions.play(listOf(t), 0); onDismiss() }, { actions.addNext(t); onDismiss() }, { actions.addToQueue(t); onDismiss() },
                { actions.startRadio(codes.noa.arc.proto.RadioType.Track, t.id); onDismiss() })
            HorizontalDivider()
        }
        groups.forEachIndexed { gi, g ->
            if (gi > 0) item { HorizontalDivider(Modifier.padding(vertical = 4.dp)) }
            items(g) { e -> MenuRow(e) { e.run(); onDismiss() } }
        }
    }
}

/**
 * Album ⋯ sheet (album_more, album_more2): header; the four round buttons; Favorite, Listen Later, Download, Add to
 * playlist..., Add to tag...; then Go to folder, Go to <artist>, Ban this album, Permanently delete from library.
 */
@Composable
fun AlbumMenuContent(a: codes.noa.arc.ui.model.AlbumCard, tracks: List<TrackItem>, queueSec: Double, actions: Actions, onDismiss: () -> Unit = {}) {
    val marks = LocalMarks.current
    val fav = marks.isFavorite("album", a.id)
    val inLater = actions.isListenLater("album", a.id)
    val dl = actions.downloadStatus("album", a.id)
    val banned = marks.isBanned("album", a.id)
    var confirmDelete by remember { mutableStateOf(false) }
    var folder by remember(a.id) { mutableStateOf<codes.noa.arc.proto.FolderLocation?>(null) }
    if (a.source == "Local" && tracks.isNotEmpty()) LaunchedEffect(a.id) { folder = runCatching { actions.trackFolder(tracks.first()) }.getOrNull() }
    val groups = listOf(
        listOfNotNull(
            if (marks.canFavorite("album", a.id, a.source)) SheetEntry(if (fav) "Remove from favorites" else "Favorite", if (fav) Icons.Rounded.Favorite else Icons.Rounded.FavoriteBorder) {
                actions.favorite("album", a.id, !fav) } else null,
            SheetEntry(if (inLater) "Remove from Listen Later" else "Listen Later", Icons.Rounded.MoreTime) { actions.listenLater("album", a.id, !inLater) },
            if (marks.canAddToLibrary("album", a.id, a.source)) SheetEntry("Add to library", Icons.Rounded.LibraryAdd) { actions.library("album", a.id, listOf(a.source, a.contentSource), true) }
            else if (marks.canRemoveFromLibrary("album", a.id, a.source, a.contentSource)) SheetEntry("Remove from library", Icons.Rounded.LibraryAddCheck) { actions.library("album", a.id, listOf(a.source, a.contentSource), false) } else null,
            if (a.source == "Local") (if (dl == null) SheetEntry("Download", Icons.Rounded.Download) { actions.download("album", a.id, a.title, a.subtitle, a.image) }
                else SheetEntry(if (dl == "completed") "Remove from downloads" else "Cancel download", Icons.Rounded.DownloadDone) { actions.removeDownload("album", a.id) }) else null,
            SheetEntry("Add to playlist...", Icons.AutoMirrored.Rounded.PlaylistAdd) { actions.addToPlaylist(AddTarget(a.title) { tracks.map { it.id } }) },
            SheetEntry("Add to tag...", Icons.AutoMirrored.Rounded.Label) { actions.addToTag(TagTarget(a.title, "album", a.id)) },
        ),
        listOfNotNull(folder?.let { loc -> SheetEntry("Go to folder", Icons.Rounded.Folder) { actions.openFolder(loc) } }) +
            a.artists.map { r -> SheetEntry("Go to ${r.name}", Icons.Rounded.Person) { actions.openArtist(r.id) } } +
            listOfNotNull(SheetEntry(if (banned) "Unban this album" else "Ban this album", Icons.Rounded.Block) { actions.ban("album", a.id, !banned) },
                if (a.source == "Local") SheetEntry("Permanently delete from library", Icons.Rounded.DeleteForever) { confirmDelete = true } else null),
    )
    LazyColumn(Modifier.fillMaxWidth(), contentPadding = PaddingValues(bottom = 24.dp)) {
        item {
            SheetHeader(a.image, a.title, a.subtitle)
            RoundActions(queueSec, { actions.playFrom(tracks, 0, "album", a.id); onDismiss() }, { tracks.reversed().forEach { actions.addNext(it) }; onDismiss() },
                { tracks.forEach { actions.addToQueue(it) }; onDismiss() }, { actions.startRadio(codes.noa.arc.proto.RadioType.Album, a.id); onDismiss() })
            HorizontalDivider()
        }
        groups.forEachIndexed { gi, g ->
            if (gi > 0) item { HorizontalDivider(Modifier.padding(vertical = 4.dp)) }
            items(g) { e -> MenuRow(e) { e.run(); if (e.label != "Permanently delete from library") onDismiss() } }
        }
    }
    if (confirmDelete) androidx.compose.material3.AlertDialog(onDismissRequest = { confirmDelete = false }, title = { Text("Permanently delete from library") },
        text = { Text("This will delete \"${a.title}\" from your library. Continue?") },
        dismissButton = { TextButton(onClick = { confirmDelete = false }) { Text("Cancel") } },
        confirmButton = { TextButton(onClick = { confirmDelete = false; actions.deleteFromLibrary("album", a.id); onDismiss() }) { Text("Delete") } })
}

@Composable
fun MenuRow(e: SheetEntry, onClick: () -> Unit) =
    ListItem(headlineContent = { Text(e.label) }, leadingContent = { Icon(e.icon, null) }, modifier = Modifier.clickable(onClick = onClick),
        colors = androidx.compose.material3.ListItemDefaults.colors(containerColor = androidx.compose.ui.graphics.Color.Transparent))

/** An object's ⋯ menu as a sheet (album, artist, playlist, composition): header, then the entries. */
@Composable
fun ObjectMenuContent(image: String?, title: String, sub: String, entries: List<SheetEntry>, onDismiss: () -> Unit) {
    LazyColumn(Modifier.fillMaxWidth(), contentPadding = PaddingValues(bottom = 24.dp)) {
        item { SheetHeader(image, title, sub); HorizontalDivider() }
        items(entries) { e -> MenuRow(e) { e.run(); onDismiss() } }
    }
}
