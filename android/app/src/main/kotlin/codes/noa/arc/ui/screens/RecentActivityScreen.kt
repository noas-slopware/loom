package codes.noa.arc.ui.screens

import androidx.compose.foundation.clickable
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
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.shape.CircleShape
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
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import codes.noa.arc.ui.Actions
import codes.noa.arc.ui.components.Artwork
import codes.noa.arc.ui.components.EmptyState
import codes.noa.arc.ui.components.Loading
import codes.noa.arc.ui.model.AlbumCard
import codes.noa.arc.ui.model.HomeSection

/**
 * Recent Activity, Home's MORE (r3_recent_page): back, the serif title and a search button that turns the title into a
 * filter field; tabs PLAYED / ADDED; one row per entry with its caption ("Album", "Added 27 days ago"), title, artist,
 * source mark and a ⋯ menu. The filter keeps rows whose title or artist contains the text, any case, and marks the match.
 */
@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun RecentActivityScreen(data: HomeSection.RecentActivity?, startTab: Int, actions: Actions) {
    var tab by rememberSaveable { mutableIntStateOf(startTab) }
    var searching by rememberSaveable { mutableStateOf(false) }
    var filter by rememberSaveable { mutableStateOf("") }
    Column(Modifier.fillMaxSize()) {
        TopAppBar(
            title = {
                if (searching) {
                    val focus = remember { FocusRequester() }
                    LaunchedEffect(Unit) { focus.requestFocus() }
                    TextField(filter, { filter = it }, Modifier.fillMaxWidth().focusRequester(focus), singleLine = true,
                        leadingIcon = { Icon(Icons.Rounded.Search, null) },
                        trailingIcon = { IconButton(onClick = { filter = ""; searching = false }) { Icon(Icons.Rounded.Close, "Clear") } },
                        shape = MaterialTheme.shapes.extraLarge,
                        colors = TextFieldDefaults.colors(focusedIndicatorColor = Color.Transparent, unfocusedIndicatorColor = Color.Transparent))
                } else Text("Recent Activity", style = MaterialTheme.typography.headlineMedium, fontFamily = FontFamily.Serif, maxLines = 1)
            },
            navigationIcon = { IconButton(onClick = actions.back) { Icon(Icons.AutoMirrored.Rounded.ArrowBack, "Back") } },
            actions = { if (!searching) IconButton(onClick = { searching = true }) { Icon(Icons.Rounded.Search, "Search") } },
            colors = TopAppBarDefaults.topAppBarColors(containerColor = MaterialTheme.colorScheme.surface),
        )
        PrimaryTabRow(selectedTabIndex = tab, containerColor = MaterialTheme.colorScheme.surface) {
            Tab(tab == 0, { tab = 0 }, text = { Text("PLAYED") })
            Tab(tab == 1, { tab = 1 }, text = { Text("ADDED") })
        }
        if (data == null) { Loading(); return@Column }
        val q = filter.trim()
        val rows = (if (tab == 0) data.playedRows else data.addedRows)
            .filter { q.isEmpty() || it.title.contains(q, ignoreCase = true) || it.subtitle.contains(q, ignoreCase = true) }
        if (rows.isEmpty()) {
            if (q.isNotEmpty()) EmptyState("No results", "Nothing here matches \"$q\".")
            else if (tab == 0) EmptyState("Nothing here yet", "Play something and it shows up here.")
            else EmptyState("Nothing here yet", "You haven't added any albums to your library")
            return@Column
        }
        LazyColumn(Modifier.fillMaxSize(), contentPadding = PaddingValues(bottom = 24.dp)) {
            items(rows, key = { it.kind + it.id }) { a -> RecentRow(a, q, actions) }
        }
    }
}

@Composable
private fun RecentRow(a: AlbumCard, q: String, actions: Actions) {
    ListItem(
        overlineContent = a.overline?.let { { Text(it, maxLines = 1) } },
        headlineContent = { Text(marked(a.title, q), maxLines = 2, overflow = TextOverflow.Ellipsis) },
        supportingContent = { Row(verticalAlignment = Alignment.CenterVertically) {
            Text(marked(a.subtitle, q), maxLines = 1, overflow = TextOverflow.Ellipsis, modifier = Modifier.weight(1f, fill = false))
            Spacer(Modifier.width(6.dp)); SourceBadge(a.source, Modifier.size(14.dp))
        } },
        leadingContent = { Artwork(a.image, Modifier.size(64.dp), if (a.kind == "artist") CircleShape else MaterialTheme.shapes.small) },
        trailingContent = { IconButton(onClick = { menu(a, actions) }) { Icon(Icons.Rounded.MoreHoriz, "More") } },
        modifier = Modifier.clickable { actions.openTile(a) },
    )
}

/** The row's ⋯: the menu of what it names. */
private fun menu(a: AlbumCard, actions: Actions) = when (a.kind) {
    "album" -> actions.albumMenuById(a.id)
    "playlist" -> actions.playlistMenu(a.id)
    "artist" -> actions.artistMenu(codes.noa.arc.ui.model.ArtistCard(a.id, a.title, a.image, a.source))
    "composition" -> actions.compositionMenu(codes.noa.arc.ui.CompositionTarget(a.id, a.title, a.artists, a.image, a.source))
    else -> actions.openTile(a)
}
