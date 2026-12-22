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
import codes.noa.arc.ui.objectId
import codes.noa.arc.ui.components.AlbumRow
import codes.noa.arc.ui.components.ArtistRow
import codes.noa.arc.ui.components.Artwork
import codes.noa.arc.ui.components.GUTTER
import androidx.compose.animation.togetherWith
import codes.noa.arc.ui.components.EmptyState
import codes.noa.arc.ui.components.Loading
import codes.noa.arc.ui.components.SectionHeader
import codes.noa.arc.ui.components.TrackRow
import codes.noa.arc.ui.model.SearchData

enum class SearchMode { Empty, Instant, Full }

/**
 * Search. What is on screen follows [mode] and [data] (SearchState): they change once an answer is there, meanwhile
 * [loading] turns the magnifier into a spinner, and [error] shows over the last results with a way to try again.
 * [picked] is the page open beside the results, marked among them.
 */
@OptIn(ExperimentalMaterial3Api::class, androidx.compose.material3.ExperimentalMaterial3ExpressiveApi::class)
@Composable
fun SearchScreen(query: String, mode: SearchMode, data: SearchData, actions: Actions, onQuery: (String) -> Unit, loading: Boolean = false, error: String? = null,
                 onRetry: () -> Unit = {}, picked: codes.noa.arc.ui.Route? = null) {
    // ARC: with the field focused and empty, RECENT lists all ten and Services hides; otherwise the first three and Services.
    var focused by androidx.compose.runtime.remember { androidx.compose.runtime.mutableStateOf(false) }
    val focus = androidx.compose.ui.platform.LocalFocusManager.current
    val ms = MaterialTheme.motionScheme
    val pickedId = picked?.objectId
    Adaptive { w ->
    Column(Modifier.fillMaxSize()) {
        androidx.compose.material3.Surface(Modifier.padding(horizontal = GUTTER, vertical = 12.dp).widthIn(max = 840.dp).fillMaxWidth(), shape = CircleShape,
            color = MaterialTheme.colorScheme.surfaceContainerHigh) {
            SearchBarDefaults.InputField(
                query = query, onQueryChange = onQuery, onSearch = { focus.clearFocus(); actions.search(it) }, expanded = false, onExpandedChange = {},
                placeholder = { Text("Search for artists, tracks, albums, etc.", maxLines = 1, overflow = TextOverflow.Ellipsis, style = MaterialTheme.typography.bodyLarge) },
                leadingIcon = { androidx.compose.animation.Crossfade(loading, animationSpec = ms.fastEffectsSpec(), label = "busy") { busy ->
                    if (busy) androidx.compose.material3.LoadingIndicator(Modifier.size(24.dp)) else Icon(Icons.Rounded.Search, null) } },
                trailingIcon = { if (query.isNotEmpty()) IconButton(onClick = { onQuery("") }) { Icon(Icons.Rounded.Close, "Clear") } },
                modifier = Modifier.fillMaxWidth().onFocusChanged { focused = it.isFocused },
            )
        }
        androidx.compose.animation.AnimatedVisibility(error != null) {
            val last = androidx.compose.runtime.remember { arrayOf("") }
            if (error != null) last[0] = error
            androidx.compose.material3.Surface(Modifier.padding(horizontal = GUTTER).padding(bottom = 8.dp).fillMaxWidth(), shape = MaterialTheme.shapes.large, color = MaterialTheme.colorScheme.errorContainer) {
                Row(Modifier.padding(start = 16.dp, end = 4.dp), verticalAlignment = Alignment.CenterVertically) {
                    Text("Search failed: ${last[0]}", Modifier.weight(1f).padding(vertical = 12.dp), style = MaterialTheme.typography.bodyMedium, maxLines = 3, overflow = TextOverflow.Ellipsis)
                    androidx.compose.material3.TextButton(onClick = onRetry) { Text("Try again") }
                }
            }
        }
        // Another kind of results fades through; results of the same kind stay and their rows move.
        androidx.compose.animation.AnimatedContent(mode to data, contentKey = { it.first }, label = "results", transitionSpec = {
            androidx.compose.animation.fadeIn(ms.defaultEffectsSpec()) togetherWith androidx.compose.animation.fadeOut(ms.fastEffectsSpec()) }) { (m, d) ->
            when (m) {
                SearchMode.Empty -> LazyVerticalGrid(GridCells.Fixed(if (w.twoPane) 2 else 1), Modifier.fillMaxSize(), contentPadding = PaddingValues(bottom = 24.dp)) {
                    val whole: androidx.compose.foundation.lazy.grid.LazyGridItemSpanScope.() -> androidx.compose.foundation.lazy.grid.GridItemSpan = { androidx.compose.foundation.lazy.grid.GridItemSpan(maxLineSpan) }
                    // With room to spare Services stand above the recents and all of them show.
                    if (w.twoPane && d.services.isNotEmpty()) item(span = whole, key = "services") { Services(d.services, actions) }
                    item(span = whole, key = "recent") { SectionHeader("RECENT") }
                    if (d.recent.isEmpty()) item(span = whole, key = "none") {
                        Text("Your searches show up here.", Modifier.padding(horizontal = GUTTER), style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.onSurfaceVariant)
                    }
                    val shown = if (focused || w.twoPane) d.recent else d.recent.take(codes.noa.arc.proto.SyncState.RECENT_SEARCHES_TAB)
                    items(shown.size, key = { shown[it].recentId }) { i -> val r = shown[i]
                        ResultRow(r.label, r.subtitle, r.kind, r.image, false, Modifier.animateItem(), onClick = { focus.clearFocus(); actions.openRecentSearch(r) }) {
                            IconButton(onClick = { actions.removeRecentSearch(r) }) { Icon(Icons.Rounded.Close, "Remove") } }
                    }
                    if (!w.twoPane && !focused && d.services.isNotEmpty()) item(span = whole, key = "services") { Box(Modifier.animateItem()) { Services(d.services, actions) } }
                }
                SearchMode.Instant -> if (d.instant.isEmpty()) { if (!loading) NothingFound() } else {
                    // One row per object: keys must differ, and the same thing twice helps nobody.
                    val rows = androidx.compose.runtime.remember(d) { d.instant.distinctBy { it.key } }
                    LazyVerticalGrid(GridCells.Fixed(if (w.twoPane) 2 else 1), Modifier.fillMaxSize(), contentPadding = PaddingValues(bottom = 24.dp)) {
                        items(rows.size, key = { rows[it].key }) { i -> val r = rows[i]
                            ResultRow(r.text, listOf(r.kind, r.subtitle).filter { it.isNotEmpty() }.joinToString(" · "), r.objectType ?: r.kind, r.image,
                                r.objectId != null && r.objectId == pickedId, Modifier.animateItem(), onClick = { focus.clearFocus(); actions.openInstant(r) })
                        }
                    }
                }
                SearchMode.Full -> if (d.nothing) NothingFound() else FullResults(d, actions, w)
            }
        }
    }
    }
}

@Composable
private fun NothingFound() = EmptyState("No results", "Nothing in your library or your services matches this search.")

private val codes.noa.arc.ui.model.InstantRow.key get() = "$kind:${objectId ?: text}"
private val SearchData.nothing get() = top == null && artists.isEmpty() && albums.isEmpty() && tracks.isEmpty() && composers.isEmpty() && compositions.isEmpty() && genres.isEmpty()

/** A recent search or an instant result: the picture (round for people, an icon where there is none), name, what it is. */
@Composable
private fun ResultRow(title: String, subtitle: String?, kind: String?, image: String?, picked: Boolean, modifier: Modifier, onClick: () -> Unit, trailing: @Composable () -> Unit = {}) {
    Row(modifier.fillMaxWidth().padding(horizontal = GUTTER - 12.dp).clip(MaterialTheme.shapes.large)
        .background(if (picked) MaterialTheme.colorScheme.secondaryContainer else androidx.compose.ui.graphics.Color.Transparent)
        .clickable(onClick = onClick).padding(horizontal = 12.dp, vertical = 8.dp), verticalAlignment = Alignment.CenterVertically) {
        when {
            kind == "artist" -> codes.noa.arc.ui.components.Portrait(image, Modifier.size(48.dp), title)
            image != null || kind == "album" || kind == "track" || kind == "playlist" -> Artwork(image, Modifier.size(48.dp), MaterialTheme.shapes.small)
            else -> Box(Modifier.size(48.dp).background(MaterialTheme.colorScheme.surfaceContainerHighest, CircleShape), contentAlignment = Alignment.Center) {
                Icon(if (kind == null) Icons.Rounded.Search else kindIcon(kind), null, tint = MaterialTheme.colorScheme.onSurfaceVariant) }
        }
        Column(Modifier.weight(1f).padding(start = 14.dp)) {
            Text(title, style = MaterialTheme.typography.titleMedium, maxLines = 1, overflow = TextOverflow.Ellipsis)
            if (!subtitle.isNullOrEmpty()) Text(subtitle, style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant, maxLines = 1, overflow = TextOverflow.Ellipsis)
        }
        trailing()
    }
}

@Composable
private fun Services(services: List<String>, actions: Actions) = Column {
    SectionHeader("Services")
    Row(Modifier.padding(horizontal = GUTTER), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
        // A service opens its landing page (ARC: Services > TIDAL).
        services.forEach { s -> AssistChip(onClick = { if (s == "tidal") actions.openTidal() }, label = { Text(s.uppercase()) }) }
    }
}

/** Full results. On the main screen the top result and the tracks sit side by side, then the rows run full width. */
@Composable
private fun FullResults(data: SearchData, actions: Actions, w: codes.noa.arc.ui.components.WindowSize) {
    val wide = w.twoPane
    val top: @Composable (Modifier) -> Unit = { m ->
        data.top?.let { top ->
            Column(m) {
                SectionHeader("Top result")
                Card(Modifier.fillMaxWidth().padding(horizontal = GUTTER).clip(MaterialTheme.shapes.extraLarge).clickable { actions.openTile(top) },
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
    val tile = codes.noa.arc.ui.components.tileWidth(w.width)
    LazyColumn(Modifier.fillMaxSize(), contentPadding = PaddingValues(bottom = 24.dp)) {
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
    "Composition", "composition" -> Icons.Rounded.Piano; "Playlist" -> Icons.AutoMirrored.Rounded.QueueMusic; else -> Icons.Rounded.LibraryMusic
}

/** My library: the list from arc-ux.md, in ARC's order. */
val LIBRARY_ENTRIES = listOf(
    Triple("Albums", "album", Icons.Rounded.Album), Triple("Artists", "artist", Icons.Rounded.Person),
    Triple("Tracks", "track", Icons.Rounded.MusicNote), Triple("Composers", "composer", Icons.Rounded.TheaterComedy),
    Triple("Compositions", "composition", Icons.Rounded.Piano), Triple("Playlists", "playlists", Icons.AutoMirrored.Rounded.QueueMusic),
    Triple("Folders", "folders", Icons.Rounded.Folder), Triple("Downloads", "downloads", Icons.Rounded.Download),
)

/** My library's list. With room its pick shows beside it (PaneHost), marked here as [selected]. */
@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun LibraryScreen(actions: Actions, selected: String? = null) {
    Column(Modifier.fillMaxSize()) {
        TopAppBar(title = { Text("My library", Modifier.padding(start = 4.dp), style = MaterialTheme.typography.headlineMedium, fontWeight = FontWeight.SemiBold) },
            colors = TopAppBarDefaults.topAppBarColors(containerColor = MaterialTheme.colorScheme.surface))
        LazyColumn(Modifier.fillMaxSize()) {
            items(LIBRARY_ENTRIES) { (label, kind, icon) ->
                ListItem(headlineContent = { Text(label, style = MaterialTheme.typography.titleLarge) },
                    leadingContent = { Icon(icon, null, tint = MaterialTheme.colorScheme.primary) },
                    colors = if (kind == selected) androidx.compose.material3.ListItemDefaults.colors(containerColor = MaterialTheme.colorScheme.secondaryContainer) else androidx.compose.material3.ListItemDefaults.colors(),
                    modifier = Modifier.padding(horizontal = 8.dp).clip(MaterialTheme.shapes.extraLarge)
                        .clickable { when (kind) { "downloads" -> actions.openDownloads(); "folders" -> actions.openFolders(); else -> actions.openBrowser(kind) } })
            }
        }
    }
}
