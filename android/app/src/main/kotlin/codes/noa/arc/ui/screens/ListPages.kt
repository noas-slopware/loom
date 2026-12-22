package codes.noa.arc.ui.screens

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.rounded.ArrowBack
import androidx.compose.material.icons.rounded.Close
import androidx.compose.material.icons.rounded.MoreHoriz
import androidx.compose.material.icons.rounded.Search
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.ListItem
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.PrimaryTabRow
import androidx.compose.material3.Tab
import androidx.compose.material3.Text
import androidx.compose.material3.TextField
import androidx.compose.material3.TextFieldDefaults
import androidx.compose.material3.TopAppBar
import androidx.compose.material3.TopAppBarDefaults
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.AnnotatedString
import androidx.compose.ui.text.SpanStyle
import androidx.compose.ui.text.buildAnnotatedString
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import codes.noa.arc.ui.Actions
import codes.noa.arc.ui.components.Artwork
import codes.noa.arc.ui.components.EmptyState
import codes.noa.arc.ui.components.Portrait
import codes.noa.arc.ui.components.TrackRow
import codes.noa.arc.ui.model.AlbumCard
import codes.noa.arc.ui.model.ArtistCard
import codes.noa.arc.ui.model.TrackItem

/*
 * ARC's "view all" pages behind a section's MORE (docs/arc-ux.md 38): back, the serif title, a search button that
 * turns the title into a filter field (title or artist contains the text, any case; the hit is marked), optional
 * tabs, then one row per entry with its ⋯.
 */

/** The top bar every list page shares; [filter] is the text typed into its search field. */
@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun FilterTitleBar(title: String, filter: String, onFilter: (String) -> Unit, actions: Actions) {
    var searching by rememberSaveable { mutableStateOf(false) }
    TopAppBar(
        title = {
            if (searching) {
                val focus = remember { FocusRequester() }
                LaunchedEffect(Unit) { focus.requestFocus() }
                TextField(filter, onFilter, Modifier.fillMaxWidth().focusRequester(focus), singleLine = true,
                    leadingIcon = { Icon(Icons.Rounded.Search, null) },
                    trailingIcon = { IconButton(onClick = { onFilter(""); searching = false }) { Icon(Icons.Rounded.Close, "Clear") } },
                    shape = MaterialTheme.shapes.extraLarge,
                    colors = TextFieldDefaults.colors(focusedIndicatorColor = Color.Transparent, unfocusedIndicatorColor = Color.Transparent))
            } else if ('\n' in title) Column {   // "POPULAR TRACKS BY\nchoko": ARC's small overline over the serif title
                Text(title.substringBefore('\n'), style = MaterialTheme.typography.labelMedium, color = MaterialTheme.colorScheme.onSurfaceVariant)
                Text(title.substringAfter('\n'), style = MaterialTheme.typography.headlineMedium, fontFamily = FontFamily.Serif, maxLines = 1, overflow = TextOverflow.Ellipsis)
            } else Text(title, style = MaterialTheme.typography.headlineMedium, fontFamily = FontFamily.Serif, maxLines = 1, overflow = TextOverflow.Ellipsis)
        },
        navigationIcon = { IconButton(onClick = actions.back) { Icon(Icons.AutoMirrored.Rounded.ArrowBack, "Back") } },
        actions = { if (!searching) IconButton(onClick = { searching = true }) { Icon(Icons.Rounded.Search, "Search") } },
        colors = TopAppBarDefaults.topAppBarColors(containerColor = MaterialTheme.colorScheme.surface),
    )
}

/** [text] with every match of [q] (any case) in the primary color, as ARC marks a filter's hits. */
@Composable
fun marked(text: String, q: String): AnnotatedString {
    if (q.isEmpty()) return AnnotatedString(text)
    val hit = SpanStyle(color = MaterialTheme.colorScheme.primary)
    return buildAnnotatedString {
        var i = 0
        while (true) {
            val j = text.indexOf(q, i, ignoreCase = true)
            if (j < 0) { append(text.substring(i)); break }
            append(text.substring(i, j)); pushStyle(hit); append(text.substring(j, j + q.length)); pop(); i = j + q.length
        }
    }
}

private fun matches(q: String, vararg s: String) = q.isEmpty() || s.any { it.contains(q, ignoreCase = true) }

@Composable
private fun NoMatches(q: String) = EmptyState("No results", "Nothing here matches \"$q\".")

/**
 * New Releases For You, New releases for fans of <artist> (r4_new_releases, r4_fans_more): tabs ALBUMS / SINGLES when
 * [singles] is given; rows with the release date as caption, the "E" mark on the cover, the source mark and ⋯.
 */
@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun AlbumListScreen(title: String, albums: List<AlbumCard>, singles: List<AlbumCard>?, actions: Actions) {
    var tab by rememberSaveable { mutableIntStateOf(0) }
    var filter by rememberSaveable { mutableStateOf("") }
    Column(Modifier.fillMaxSize()) {
        FilterTitleBar(title, filter, { filter = it }, actions)
        if (singles != null) PrimaryTabRow(selectedTabIndex = tab, containerColor = MaterialTheme.colorScheme.surface) {
            Tab(tab == 0, { tab = 0 }, text = { Text("ALBUMS") })
            Tab(tab == 1, { tab = 1 }, text = { Text("SINGLES") })
        }
        val q = filter.trim()
        val rows = (if (singles != null && tab == 1) singles else albums).filter { matches(q, it.title, it.subtitle) }
        if (rows.isEmpty()) { if (q.isNotEmpty()) NoMatches(q); return@Column }
        LazyColumn(Modifier.fillMaxSize(), contentPadding = PaddingValues(bottom = 24.dp)) {
            itemsIndexed(rows, key = { i, a -> "$i:${a.id}" }) { _, a -> AlbumListRow(a, q, actions) }
        }
    }
}

@Composable
fun AlbumListRow(a: AlbumCard, q: String, actions: Actions, caption: String? = a.date) {
    ListItem(
        overlineContent = caption?.let { { Text(it, maxLines = 1) } },
        headlineContent = { Text(marked(a.title, q), maxLines = 2, overflow = TextOverflow.Ellipsis) },
        supportingContent = { Row(verticalAlignment = Alignment.CenterVertically) {
            Text(marked(a.subtitle, q), maxLines = 1, overflow = TextOverflow.Ellipsis, modifier = Modifier.weight(1f, fill = false))
            Spacer(Modifier.width(6.dp)); SourceBadge(a.source, Modifier.size(14.dp))
        } },
        leadingContent = { Box {
            Artwork(a.image, Modifier.size(64.dp), MaterialTheme.shapes.small)
            if (a.explicit) ExplicitMark(Modifier.align(Alignment.TopStart).padding(4.dp))
        } },
        trailingContent = { IconButton(onClick = { actions.albumMenuById(a.id) }) { Icon(Icons.Rounded.MoreHoriz, "More") } },
        modifier = Modifier.clickable { actions.openAlbum(a.id) },
    )
}

/** ARC's "E" on an explicit album's cover. */
@Composable
fun ExplicitMark(modifier: Modifier = Modifier) {
    Box(modifier.background(MaterialTheme.colorScheme.inverseSurface.copy(alpha = 0.8f), MaterialTheme.shapes.extraSmall).padding(horizontal = 4.dp, vertical = 1.dp)) {
        Text("E", style = MaterialTheme.typography.labelSmall, fontWeight = FontWeight.Bold, color = MaterialTheme.colorScheme.inverseOnSurface)
    }
}

/** Your recent artists (r4_recent_artists): round portrait, initials when there is no picture, name, ⋯. */
@Composable
fun ArtistListScreen(title: String, artists: List<ArtistCard>, actions: Actions) {
    var filter by rememberSaveable { mutableStateOf("") }
    Column(Modifier.fillMaxSize()) {
        FilterTitleBar(title, filter, { filter = it }, actions)
        val q = filter.trim()
        val rows = artists.filter { matches(q, it.name) }
        if (rows.isEmpty()) { if (q.isNotEmpty()) NoMatches(q); return@Column }
        LazyColumn(Modifier.fillMaxSize(), contentPadding = PaddingValues(bottom = 24.dp)) {
            itemsIndexed(rows, key = { i, a -> "$i:${a.id}" }) { _, a ->
                ListItem(
                    headlineContent = { Text(marked(a.name, q), maxLines = 1, overflow = TextOverflow.Ellipsis, fontWeight = FontWeight.SemiBold) },
                    leadingContent = { Portrait(a.image, Modifier.size(64.dp), a.name) },
                    trailingContent = { IconButton(onClick = { actions.artistMenu(a) }) { Icon(Icons.Rounded.MoreHoriz, "More") } },
                    modifier = Modifier.clickable { actions.openArtist(a.id) },
                )
            }
        }
    }
}

/** All tracks (search's Tracks MORE, r4_search_tracks): track rows; a tap plays the list from that row. */
@Composable
fun TrackListScreen(title: String, tracks: List<TrackItem>, playingId: String?, actions: Actions) {
    var filter by rememberSaveable { mutableStateOf("") }
    Column(Modifier.fillMaxSize()) {
        FilterTitleBar(title, filter, { filter = it }, actions)
        val q = filter.trim()
        val rows = tracks.filter { matches(q, it.title, it.subtitle) }
        if (rows.isEmpty()) { if (q.isNotEmpty()) NoMatches(q); return@Column }
        LazyColumn(Modifier.fillMaxSize(), contentPadding = PaddingValues(bottom = 24.dp)) {
            itemsIndexed(rows, key = { i, t -> "$i:${t.id}" }) { i, t ->
                TrackRow(t, playing = t.id == playingId, showArt = true, onClick = { actions.play(rows, i) }, onMore = { actions.trackMenu(t) })
            }
        }
    }
}
