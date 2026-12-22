package codes.noa.arc.ui.screens

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.background
import androidx.compose.runtime.getValue
import androidx.compose.runtime.setValue
import androidx.compose.ui.focus.onFocusChanged
import androidx.compose.foundation.layout.Column
import androidx.compose.ui.draw.clip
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
import androidx.compose.foundation.lazy.grid.GridCells
import androidx.compose.foundation.lazy.grid.LazyVerticalGrid
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.widthIn
import androidx.compose.material.icons.rounded.History
import androidx.compose.material3.VerticalDivider
import androidx.compose.foundation.shape.CircleShape
import codes.noa.arc.ui.components.Adaptive
import codes.noa.arc.ui.components.AlbumTile
import codes.noa.arc.ui.components.tileMin
import codes.noa.arc.ui.model.AlbumCard
import codes.noa.arc.ui.model.RecentSearch
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.rounded.ArrowBack
import androidx.compose.material.icons.automirrored.rounded.QueueMusic
import androidx.compose.material.icons.automirrored.rounded.Sort
import androidx.compose.material.icons.rounded.Album
import androidx.compose.material.icons.rounded.Close
import androidx.compose.material.icons.rounded.Download
import androidx.compose.material.icons.rounded.FilterList
import androidx.compose.material.icons.rounded.Folder
import androidx.compose.material.icons.rounded.LibraryMusic
import androidx.compose.material.icons.rounded.MusicNote
import androidx.compose.material.icons.rounded.Person
import androidx.compose.material.icons.rounded.Piano
import androidx.compose.material.icons.rounded.Search
import androidx.compose.material.icons.rounded.TheaterComedy
import androidx.compose.material3.AssistChip
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.ListItem
import androidx.compose.material3.FilterChip
import androidx.compose.material.icons.rounded.Favorite
import androidx.compose.material.icons.rounded.FavoriteBorder
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.SearchBarDefaults
import androidx.compose.material3.Text
import androidx.compose.material3.TopAppBar
import androidx.compose.material3.TopAppBarDefaults
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import codes.noa.arc.ui.Actions
import codes.noa.arc.ui.components.AlbumRow
import codes.noa.arc.ui.components.ArtistRow
import codes.noa.arc.ui.components.Artwork
import codes.noa.arc.ui.components.EmptyState
import codes.noa.arc.ui.components.Loading
import codes.noa.arc.ui.components.SectionHeader
import codes.noa.arc.ui.components.TrackRow
import codes.noa.arc.ui.model.SearchData

enum class SearchMode { Empty, Instant, Full }

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun SearchScreen(query: String, mode: SearchMode, data: SearchData?, actions: Actions, onQuery: (String) -> Unit) {
    Adaptive { w ->
    // ARC: with the field focused and empty, RECENT lists all ten and Services hides; otherwise the first three and Services.
    var focused by androidx.compose.runtime.saveable.rememberSaveable { androidx.compose.runtime.mutableStateOf(false) }
    Column(Modifier.fillMaxSize()) {
        SearchBarDefaults.InputField(
            query = query, onQueryChange = onQuery, onSearch = { actions.search(it) }, expanded = false, onExpandedChange = {},
            placeholder = { Text("Search for artists, tracks, albums, etc.", maxLines = 1, overflow = TextOverflow.Ellipsis, style = MaterialTheme.typography.bodyMedium) },
            leadingIcon = { Icon(Icons.Rounded.Search, null) },
            trailingIcon = { if (query.isNotEmpty()) IconButton(onClick = { onQuery("") }) { Icon(Icons.Rounded.Close, "Clear") } },
            modifier = Modifier.padding(16.dp).onFocusChanged { focused = it.isFocused }.then(if (w.twoPane) Modifier.widthIn(max = 720.dp).align(Alignment.CenterHorizontally).fillMaxWidth() else Modifier.fillMaxWidth()),
        )
        when {
            mode == SearchMode.Empty -> {
                val recent: @Composable (Modifier) -> Unit = { m ->
                    LazyColumn(m) {
                        item { SectionHeader("RECENT") }
                        if (data?.recent.isNullOrEmpty()) item {
                            Text("Your searches show up here.", Modifier.padding(horizontal = 20.dp), style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.onSurfaceVariant)
                        }
                        val all = data?.recent ?: emptyList()
                        val shown = if (focused || w.twoPane) all else all.take(codes.noa.arc.proto.SyncState.RECENT_SEARCHES_TAB)
                        items(shown, key = { it.recentId }) { r ->
                            ListItem(headlineContent = { Text(r.label, maxLines = 1, overflow = TextOverflow.Ellipsis) },
                                supportingContent = r.subtitle?.let { s -> { Text(s, maxLines = 1, overflow = TextOverflow.Ellipsis) } },
                                leadingContent = {
                                    when {
                                        r.kind == null -> Box(Modifier.size(48.dp).background(MaterialTheme.colorScheme.surfaceContainerHighest, androidx.compose.foundation.shape.CircleShape), contentAlignment = Alignment.Center) {
                                            Icon(Icons.Rounded.Search, null, tint = MaterialTheme.colorScheme.onSurfaceVariant) }
                                        r.kind == "artist" -> codes.noa.arc.ui.components.Portrait(r.image, Modifier.size(48.dp), r.label)
                                        else -> codes.noa.arc.ui.components.Artwork(r.image, Modifier.size(48.dp), MaterialTheme.shapes.small)
                                    }
                                },
                                modifier = Modifier.clickable { actions.openRecentSearch(r) },
                                trailingContent = { IconButton(onClick = { actions.removeRecentSearch(r) }) { Icon(Icons.Rounded.Close, "Remove") } })
                        }
                        if (!w.twoPane && !focused) services(data, actions)
                    }
                }
                if (w.twoPane) Row(Modifier.fillMaxSize()) {
                    recent(Modifier.weight(1f).fillMaxHeight())
                    VerticalDivider(color = MaterialTheme.colorScheme.outlineVariant.copy(alpha = 0.5f))
                    LazyColumn(Modifier.weight(1f).fillMaxHeight()) { services(data, actions) }
                } else recent(Modifier.fillMaxSize())
            }
            data == null -> Loading()
            mode == SearchMode.Instant -> LazyVerticalGrid(GridCells.Adaptive(if (w.twoPane) 380.dp else 600.dp), Modifier.fillMaxSize()) {
                items(data.instant.size) { i ->
                    val r = data.instant[i]
                    ListItem(overlineContent = { Text(r.kind) }, headlineContent = { Text(r.text, maxLines = 1, overflow = TextOverflow.Ellipsis) },
                        leadingContent = { Icon(kindIcon(r.kind), null) }, modifier = Modifier.clickable { actions.openInstant(r) })
                }
            }
            else -> FullResults(data, actions, w.twoPane)
        }
    }
    }
}

private fun androidx.compose.foundation.lazy.LazyListScope.services(data: SearchData?, actions: Actions) {
    if (!data?.services.isNullOrEmpty()) item {
        SectionHeader("Services")
        Row(Modifier.padding(horizontal = 20.dp), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            // A service opens its landing page (ARC: Services > TIDAL).
            data!!.services.forEach { s -> AssistChip(onClick = { if (s == "tidal") actions.openTidal() }, label = { Text(s.uppercase()) }) }
        }
    }
}

/** Full results. On the main screen the top result and the tracks sit side by side, then the rows run full width. */
@Composable
private fun FullResults(data: SearchData, actions: Actions, wide: Boolean) {
    val top: @Composable (Modifier) -> Unit = { m ->
        data.top?.let { top ->
            Column(m) {
                SectionHeader("Top result")
                Card(Modifier.fillMaxWidth().padding(horizontal = 16.dp).clickable { actions.openTile(top) },
                    shape = MaterialTheme.shapes.extraLarge, colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surfaceContainerHigh)) {
                    Row(Modifier.padding(16.dp), verticalAlignment = Alignment.CenterVertically) {
                        Artwork(top.image, Modifier.size(96.dp), if (top.kind == "artist") CircleShape else MaterialTheme.shapes.large)
                        Spacer(Modifier.width(16.dp))
                        Column {
                            top.overline?.let { Text(it, style = MaterialTheme.typography.labelMedium, color = MaterialTheme.colorScheme.primary) }
                            Text(top.title, style = MaterialTheme.typography.titleLarge, maxLines = 2, overflow = TextOverflow.Ellipsis)
                            Text(top.subtitle, style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.onSurfaceVariant, maxLines = 1)
                        }
                    }
                }
            }
        }
    }
    val tracks: @Composable (Modifier) -> Unit = { m ->
        if (data.tracks.isNotEmpty()) Column(m) {
            SectionHeader("Tracks", action = "MORE") { actions.openTrackList("All tracks", data.tracks) }
            data.tracks.take(if (wide) 4 else 5).forEachIndexed { i, t -> TrackRow(t, showArt = true, onClick = { actions.play(data.tracks, i) }, onMore = { actions.trackMenu(t) }) }
        }
    }
    val tile = if (wide) 168.dp else 152.dp
    LazyColumn(contentPadding = PaddingValues(bottom = 24.dp)) {
        if (wide) item { Row(verticalAlignment = Alignment.Top) { top(Modifier.weight(1f)); tracks(Modifier.weight(1.2f)) } }
        else item { top(Modifier) }
        if (data.artists.isNotEmpty()) item { SectionHeader("Artists"); ArtistRow(data.artists) { actions.openArtist(it.id) } }
        if (data.albums.isNotEmpty()) item { SectionHeader("Albums"); AlbumRow(data.albums, { actions.openAlbum(it.id) }, tile) }
        if (!wide) item { tracks(Modifier) }
        if (data.composers.isNotEmpty()) item { SectionHeader("Composers"); ArtistRow(data.composers) { actions.openArtist(it.id) } }
        // ARC (r4 search "Mina"): Compositions ("<title> | Composed by <composer>") and Genres after Composers.
        if (data.compositions.isNotEmpty()) {
            item { SectionHeader("Compositions") }
            items(data.compositions.take(5), key = { "sc" + it.id }) { CompositionCard(it.copy(subtitle = "Composed by ${it.subtitle}"), actions) }
        }
        if (data.genres.isNotEmpty()) item {
            SectionHeader("Genres")
            androidx.compose.foundation.layout.FlowRow(Modifier.padding(horizontal = 20.dp), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                data.genres.forEach { g -> androidx.compose.material3.AssistChip(onClick = { actions.openGenre(g) }, label = { Text(g) }) }
            }
        }
    }
}

private fun kindIcon(kind: String): ImageVector = when (kind) {
    "Artist" -> Icons.Rounded.Person; "Album" -> Icons.Rounded.Album; "Track" -> Icons.Rounded.MusicNote
    "Composition" -> Icons.Rounded.Piano; "Playlist" -> Icons.AutoMirrored.Rounded.QueueMusic; else -> Icons.Rounded.LibraryMusic
}

/** My library: the list from arc-ux.md, in ARC's order. */
val LIBRARY_ENTRIES = listOf(
    Triple("Albums", "album", Icons.Rounded.Album), Triple("Artists", "artist", Icons.Rounded.Person),
    Triple("Tracks", "track", Icons.Rounded.MusicNote), Triple("Composers", "composer", Icons.Rounded.TheaterComedy),
    Triple("Compositions", "composition", Icons.Rounded.Piano), Triple("Playlists", "playlists", Icons.AutoMirrored.Rounded.QueueMusic),
    Triple("Folders", "folders", Icons.Rounded.Folder), Triple("Downloads", "downloads", Icons.Rounded.Download),
)

/**
 * My library. Compact: the list alone; picking an entry opens it. Two-pane (the main screen): list-detail, the list
 * stays on the left with the picked entry ([selected]) highlighted and [detail] on the right.
 */
@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun LibraryScreen(actions: Actions, selected: String? = null, detail: (@Composable () -> Unit)? = null) {
    Adaptive { w ->
        val list: @Composable (Modifier) -> Unit = { m ->
            Column(m) {
                TopAppBar(title = { Text("My library", style = MaterialTheme.typography.headlineMedium, fontWeight = FontWeight.SemiBold) },
                    colors = TopAppBarDefaults.topAppBarColors(containerColor = MaterialTheme.colorScheme.surface))
                LazyColumn {
                    items(LIBRARY_ENTRIES) { (label, kind, icon) ->
                        val sel = kind == selected
                        ListItem(headlineContent = { Text(label, style = MaterialTheme.typography.titleLarge) },
                            leadingContent = { Icon(icon, null, tint = MaterialTheme.colorScheme.primary) },
                            colors = if (sel) androidx.compose.material3.ListItemDefaults.colors(containerColor = MaterialTheme.colorScheme.secondaryContainer) else androidx.compose.material3.ListItemDefaults.colors(),
                            modifier = Modifier.padding(horizontal = if (w.twoPane) 8.dp else 0.dp).clip(MaterialTheme.shapes.extraLarge)
                                .clickable { when (kind) { "downloads" -> actions.openDownloads(); "folders" -> actions.openFolders(); else -> actions.openBrowser(kind) } })
                    }
                }
            }
        }
        when {
            detail == null && w.twoPane -> Row(Modifier.fillMaxSize()) {
                list(Modifier.width(280.dp).fillMaxHeight())
                VerticalDivider(color = MaterialTheme.colorScheme.outlineVariant.copy(alpha = 0.5f))
                Box(Modifier.weight(1f).fillMaxHeight(), contentAlignment = Alignment.Center) {
                    EmptyState("My library", "Pick albums, artists, tracks, folders and more from the list.")
                }
            }
            detail == null -> list(Modifier.fillMaxSize())
            w.twoPane -> Row(Modifier.fillMaxSize()) {
                list(Modifier.width(280.dp).fillMaxHeight())
                VerticalDivider(color = MaterialTheme.colorScheme.outlineVariant.copy(alpha = 0.5f))
                Box(Modifier.weight(1f).fillMaxHeight()) { detail() }
            }
            else -> detail()
        }
    }
}
