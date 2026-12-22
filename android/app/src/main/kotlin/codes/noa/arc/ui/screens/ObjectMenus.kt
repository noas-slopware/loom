package codes.noa.arc.ui.screens

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.rounded.Label
import androidx.compose.material.icons.automirrored.rounded.PlaylistAdd
import androidx.compose.material.icons.automirrored.rounded.QueueMusic
import androidx.compose.material.icons.rounded.Add
import androidx.compose.material.icons.rounded.Block
import androidx.compose.material.icons.rounded.Check
import androidx.compose.material.icons.rounded.Close
import androidx.compose.material.icons.rounded.Tune
import androidx.compose.material.icons.rounded.Delete
import androidx.compose.material.icons.rounded.Download
import androidx.compose.material.icons.rounded.DownloadDone
import androidx.compose.material.icons.rounded.DriveFileMove
import androidx.compose.material.icons.rounded.Edit
import androidx.compose.material.icons.rounded.Favorite
import androidx.compose.material.icons.rounded.FavoriteBorder
import androidx.compose.material.icons.rounded.Folder
import androidx.compose.material.icons.rounded.LibraryMusic
import androidx.compose.material.icons.rounded.MoreTime
import androidx.compose.material.icons.rounded.Person
import androidx.compose.material.icons.rounded.PlayArrow
import androidx.compose.material.icons.rounded.Radio
import androidx.compose.material.icons.rounded.Redo
import androidx.compose.material.icons.rounded.Shuffle
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.Checkbox
import androidx.compose.material3.FilledTonalIconButton
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.ListItem
import androidx.compose.material3.ListItemDefaults
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import codes.noa.arc.proto.RadioType
import codes.noa.arc.ui.Actions
import codes.noa.arc.ui.CompositionTarget
import codes.noa.arc.ui.LocalMarks
import codes.noa.arc.ui.TagTarget
import codes.noa.arc.ui.components.Artwork
import codes.noa.arc.ui.components.formatDuration
import codes.noa.arc.ui.model.ArtistCard
import codes.noa.arc.ui.model.FocusInfoUi
import codes.noa.arc.ui.model.GenericFocus

/** A round button of a ⋯ sheet's top row; [second] is a second line (Add to queue: the queue's total time). */
data class RoundButton(val label: String, val icon: ImageVector, val second: String? = null, val run: () -> Unit)

/** The row of round buttons on top of a ⋯ sheet (two on artists, four on tracks, albums and playlists). */
@Composable
fun RoundButtons(buttons: List<RoundButton>, onDismiss: () -> Unit) {
    Row(Modifier.fillMaxWidth().padding(horizontal = 12.dp, vertical = 12.dp), horizontalArrangement = if (buttons.size > 2) Arrangement.SpaceEvenly else Arrangement.spacedBy(16.dp)) {
        buttons.forEach { b ->
            Column(Modifier.widthIn(min = 72.dp).clickable { b.run(); onDismiss() }.padding(4.dp), horizontalAlignment = Alignment.CenterHorizontally) {
                FilledTonalIconButton(onClick = { b.run(); onDismiss() }, Modifier.size(56.dp)) { Icon(b.icon, null) }
                Text(b.label, style = MaterialTheme.typography.labelSmall, modifier = Modifier.padding(top = 6.dp))
                b.second?.let { Text(it, style = MaterialTheme.typography.labelSmall, color = MaterialTheme.colorScheme.onSurfaceVariant) }
            }
        }
    }
}

/** A ⋯ sheet: header, optional round buttons, entry groups with dividers. */
@Composable
fun MenuSheet(header: @Composable () -> Unit, round: List<RoundButton>, groups: List<List<SheetEntry>>, onDismiss: () -> Unit, keepOpen: Set<String> = emptySet()) {
    LazyColumn(Modifier.fillMaxWidth(), contentPadding = PaddingValues(bottom = 24.dp)) {
        item { header(); HorizontalDivider(); if (round.isNotEmpty()) { RoundButtons(round, onDismiss); HorizontalDivider() } }
        groups.filter { it.isNotEmpty() }.forEachIndexed { gi, g ->
            if (gi > 0) item { HorizontalDivider(Modifier.padding(vertical = 4.dp)) }
            items(g) { e -> MenuRow(e) { e.run(); if (e.label !in keepOpen) onDismiss() } }
        }
    }
}

/**
 * Artist (composer) ⋯ (composer_more): round Play now, Start radio; Favorite, Listen Later, Add to tag..., Ban this
 * artist. "Improve this image..." opens Roon's Art Director web page (go.roonlabs.com): Roon identity, left out.
 */
@Composable
fun ArtistMenuContent(a: ArtistCard, actions: Actions, onPlay: () -> Unit, onDismiss: () -> Unit = {}) {
    val marks = LocalMarks.current
    val fav = marks.isFavorite("artist", a.id)
    val later = actions.isListenLater("artist", a.id)
    val banned = marks.isBanned("artist", a.id)
    MenuSheet({ SheetHeader(a.image, a.name, "", round = true) },
        listOf(RoundButton("Play now", Icons.Rounded.PlayArrow, run = onPlay), RoundButton("Start radio", Icons.Rounded.Radio) { actions.startRadio(RadioType.Artist, a.id) }),
        listOf(listOfNotNull(
            if (marks.canFavorite("artist", a.id, a.source)) SheetEntry(if (fav) "Remove from favorites" else "Favorite", if (fav) Icons.Rounded.Favorite else Icons.Rounded.FavoriteBorder) { actions.favorite("artist", a.id, !fav) } else null,
            SheetEntry(if (later) "Remove from Listen Later" else "Listen Later", Icons.Rounded.MoreTime) { actions.listenLater("artist", a.id, !later) },
            SheetEntry("Add to tag...", Icons.AutoMirrored.Rounded.Label) { actions.addToTag(TagTarget(a.name, "artist", a.id)) },
            SheetEntry(if (banned) "Unban this artist" else "Ban this artist", Icons.Rounded.Block) { actions.ban("artist", a.id, !banned) },
        )), onDismiss)
}

/** Composition ⋯ (comp_more): header "<title> | Composed by <composer>"; Favorite, Add to tag...; Go to <composer>, Ban this composition. */
@Composable
fun CompositionMenuContent(c: CompositionTarget, actions: Actions, onDismiss: () -> Unit = {}) {
    val marks = LocalMarks.current
    val fav = marks.isFavorite("composition", c.id)
    val banned = marks.isBanned("composition", c.id)
    MenuSheet({ SheetHeader(c.image, c.title, if (c.composers.isEmpty()) "" else "Composed by " + c.composers.joinToString(", ") { it.name }) }, emptyList(),
        listOf(listOfNotNull(
            if (marks.canFavorite("composition", c.id, c.source)) SheetEntry(if (fav) "Remove from favorites" else "Favorite", if (fav) Icons.Rounded.Favorite else Icons.Rounded.FavoriteBorder) { actions.favorite("composition", c.id, !fav) } else null,
            SheetEntry("Add to tag...", Icons.AutoMirrored.Rounded.Label) { actions.addToTag(TagTarget(c.title, "composition", c.id)) },
        ), c.composers.map { a -> SheetEntry("Go to ${a.name}", Icons.Rounded.Person) { actions.openArtist(a.id) } } +
            SheetEntry(if (banned) "Unban this composition" else "Ban this composition", Icons.Rounded.Block) { actions.ban("composition", c.id, !banned) }), onDismiss)
}

/** What the playlist ⋯ acts on. */
data class PlaylistMenuTarget(val id: String, val name: String, val subtitle: String, val images: List<String>, val canEdit: Boolean, val canDelete: Boolean,
                              val local: Boolean, val parentId: String?)

/** The playlist ⋯ actions; each one is wired by the app to /sync mutations, the player or downloads. */
data class PlaylistMenuActions(
    val play: () -> Unit = {}, val shuffle: () -> Unit = {}, val addNext: () -> Unit = {}, val addToQueue: () -> Unit = {},
    val download: () -> Unit = {}, val removeDownload: () -> Unit = {}, val downloadState: String? = null,
    val addToPlaylist: () -> Unit = {}, val move: () -> Unit = {}, val copy: () -> Unit = {}, val rename: () -> Unit = {}, val delete: () -> Unit = {},
)

/**
 * Playlist ⋯ (pl_page_more = pl_row_more): header collage, "<name> | N tracks · H"; round Play now, Shuffle, Add next,
 * Add to queue (queue time); Download, Add to playlist..., Move playlist..., Copy playlist, Rename playlist..., Delete
 * playlist (after "Are you sure?"). Editing entries need a playlist the user owns (`canEdit` / `canDelete`).
 */
@Composable
fun PlaylistMenuContent(p: PlaylistMenuTarget, queueSec: Double, a: PlaylistMenuActions, onDismiss: () -> Unit = {}) {
    var confirm by remember { mutableStateOf(false) }
    MenuSheet({
        Row(Modifier.padding(horizontal = 20.dp, vertical = 12.dp), verticalAlignment = Alignment.CenterVertically) {
            if (p.images.size >= 2) Collage(p.images, Modifier.size(56.dp)) else Artwork(p.images.firstOrNull(), Modifier.size(56.dp), MaterialTheme.shapes.medium, fallback = Icons.AutoMirrored.Rounded.QueueMusic)
            Spacer(Modifier.width(14.dp))
            Column { Text(p.name, style = MaterialTheme.typography.titleMedium, maxLines = 1, overflow = TextOverflow.Ellipsis)
                Text(p.subtitle, style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant) }
        }
    }, listOf(RoundButton("Play now", Icons.Rounded.PlayArrow, run = a.play), RoundButton("Shuffle", Icons.Rounded.Shuffle, run = a.shuffle),
        RoundButton("Add next", Icons.Rounded.Redo, run = a.addNext), RoundButton("Add to queue", Icons.AutoMirrored.Rounded.PlaylistAdd, formatDuration(queueSec), a.addToQueue)),
        listOf(listOfNotNull(
            if (!p.local) null else if (a.downloadState == null) SheetEntry("Download", Icons.Rounded.Download, a.download)
                else SheetEntry(if (a.downloadState == "completed") "Remove from downloads" else "Cancel download", Icons.Rounded.DownloadDone, a.removeDownload),
            SheetEntry("Add to playlist...", Icons.AutoMirrored.Rounded.PlaylistAdd, a.addToPlaylist),
            if (p.canEdit) SheetEntry("Move playlist...", Icons.Rounded.DriveFileMove, a.move) else null,
            SheetEntry("Copy playlist", Icons.Rounded.Add, a.copy),
            if (p.canEdit) SheetEntry("Rename playlist...", Icons.Rounded.Edit, a.rename) else null,
            if (p.canDelete) SheetEntry("Delete playlist", Icons.Rounded.Delete) { confirm = true } else null,
        )), onDismiss, keepOpen = setOf("Delete playlist"))
    if (confirm) AlertDialog(onDismissRequest = { confirm = false }, title = { Text("Are you sure?") },
        text = { Text("Are you sure you want to delete ${p.name}?") },
        dismissButton = { TextButton(onClick = { confirm = false }) { Text("Cancel") } },
        confirmButton = { TextButton(onClick = { confirm = false; a.delete(); onDismiss() }) { Text("Delete") } })
}

/**
 * A browser's header ⋯ (albums_hdr, lib_Tracks_more, lib_Playlists_more, dl_more): "<KIND> | N items", round Play now
 * and Shuffle, then the list's own entries (Download N albums; New playlist..., New folder...; Remove N downloaded items).
 */
@Composable
fun BrowserHeaderMenuContent(overline: String, title: String, onPlay: (() -> Unit)?, onShuffle: (() -> Unit)?, entries: List<SheetEntry>, onDismiss: () -> Unit = {}) {
    MenuSheet({
        Row(Modifier.padding(horizontal = 20.dp, vertical = 12.dp), verticalAlignment = Alignment.CenterVertically) {
            Icon(Icons.Rounded.LibraryMusic, null, tint = MaterialTheme.colorScheme.onSurfaceVariant)
            Spacer(Modifier.width(14.dp))
            Column { if (overline.isNotEmpty()) Text(overline, style = MaterialTheme.typography.labelMedium, color = MaterialTheme.colorScheme.onSurfaceVariant)
                Text(title, style = MaterialTheme.typography.titleMedium) }
        }
    }, listOfNotNull(onPlay?.let { RoundButton("Play now", Icons.Rounded.PlayArrow, run = it) }, onShuffle?.let { RoundButton("Shuffle", Icons.Rounded.Shuffle, run = it) }),
        listOf(entries), onDismiss)
}

/** An album's download icon once it is downloaded (dl_icon): "<title> | OPUS · 6 MB · Balanced", Remove from downloads, View all downloads. */
@Composable
fun DownloadInfoContent(image: String?, title: String, line: String, onRemove: () -> Unit, onViewAll: () -> Unit, onDismiss: () -> Unit = {}) {
    MenuSheet({ SheetHeader(image, title, line) }, emptyList(), listOf(listOf(
        SheetEntry("Remove from downloads", Icons.Rounded.Delete, onRemove), SheetEntry("View all downloads", Icons.Rounded.DownloadDone, onViewAll))), onDismiss)
}

/** The tag filter of a browser: the user's tags, each a checkbox (`requireTagIds`). */
@Composable
fun TagFilterContent(tags: List<PickRow>, selected: Set<String>, onToggle: (String) -> Unit) {
    LazyColumn(Modifier.fillMaxWidth(), contentPadding = PaddingValues(bottom = 24.dp)) {
        item { Text("Tags", Modifier.padding(start = 24.dp, top = 8.dp, bottom = 8.dp), style = MaterialTheme.typography.titleLarge, fontWeight = FontWeight.SemiBold) }
        if (tags.isEmpty()) item { Text("You haven't created any tags yet", Modifier.padding(24.dp), color = MaterialTheme.colorScheme.onSurfaceVariant) }
        items(tags, key = { it.id }) { t ->
            ListItem(headlineContent = { Text(t.title) }, supportingContent = { Text(t.subtitle) }, leadingContent = { Checkbox(t.id in selected, null) },
                modifier = Modifier.clickable { onToggle(t.id) }, colors = ListItemDefaults.colors(containerColor = Color.Transparent))
        }
    }
}

/** Move playlist... / where a new folder or playlist goes: the top level ("Playlists") and the user's own folders. */
@Composable
fun FolderPickContent(title: String, folders: List<Pair<String, String>>, current: String?, onPick: (String?) -> Unit) {
    LazyColumn(Modifier.fillMaxWidth(), contentPadding = PaddingValues(bottom = 24.dp)) {
        item { Text(title, Modifier.padding(start = 24.dp, top = 8.dp, bottom = 8.dp), style = MaterialTheme.typography.titleLarge, fontWeight = FontWeight.SemiBold) }
        items(listOf<Pair<String?, String>>(null to "Playlists") + folders) { (id, name) ->
            ListItem(headlineContent = { Text(name) }, leadingContent = { Icon(if (id == null) Icons.AutoMirrored.Rounded.QueueMusic else Icons.Rounded.Folder, null) },
                trailingContent = { if (id == current) Icon(Icons.Rounded.Check, "Current") }, modifier = Modifier.clickable(enabled = id != current) { onPick(id) },
                colors = ListItemDefaults.colors(containerColor = Color.Transparent))
        }
    }
}

/**
 * Focus of the Artists, Tracks, Composers and Compositions browsers: the sections their `/focus/<x>browser` reply has,
 * checkbox rows with the Core's counts (top 3, then View more), Reset | Apply (N).
 */
@Composable
fun GenericFocusContent(state: GenericFocus, info: FocusInfoUi?, onChange: (GenericFocus) -> Unit, onApply: () -> Unit, onReset: () -> Unit, onClose: () -> Unit) {
    var more by remember { mutableStateOf(emptySet<String>()) }
    Column(Modifier.fillMaxSize()) {
        Row(Modifier.fillMaxWidth().padding(start = 20.dp, end = 8.dp, top = 8.dp), verticalAlignment = Alignment.CenterVertically) {
            Icon(Icons.Rounded.Tune, null); Spacer(Modifier.width(8.dp))
            Text("Focus", Modifier.weight(1f), style = MaterialTheme.typography.titleLarge, fontWeight = FontWeight.SemiBold)
            IconButton(onClick = onClose) { Icon(Icons.Rounded.Close, "Close") }
        }
        LazyColumn(Modifier.weight(1f)) {
            if (info == null) item { codes.noa.arc.ui.components.Loading(Modifier.fillMaxWidth().padding(32.dp)) }
            info?.sections?.forEach { sec ->
                item(key = sec.key) {
                    Text(sec.title, Modifier.padding(start = 20.dp, top = 16.dp, bottom = 4.dp), style = MaterialTheme.typography.titleMedium)
                    val picked = state.picks[sec.key].orEmpty()
                    val rows = if (sec.key in more) sec.rows else sec.rows.take(3)
                    rows.forEach { r ->
                        ListItem(headlineContent = { Text("${r.label} (${r.count})") }, leadingContent = { Checkbox(r.value in picked, null) },
                            modifier = Modifier.clickable { onChange(state.toggle(sec.key, r.value)) }, colors = ListItemDefaults.colors(containerColor = Color.Transparent))
                    }
                    if (sec.rows.size > 3 && sec.key !in more) TextButton(onClick = { more = more + sec.key }, Modifier.padding(start = 12.dp)) { Text("View more") }
                }
            }
        }
        HorizontalDivider()
        Row(Modifier.fillMaxWidth().padding(16.dp), horizontalArrangement = Arrangement.spacedBy(12.dp)) {
            TextButton(onClick = onReset, Modifier.weight(1f)) { Text("Reset") }
            Button(onClick = onApply, Modifier.weight(1f)) { Text("Apply (${info?.total ?: 0})") }
        }
    }
}
