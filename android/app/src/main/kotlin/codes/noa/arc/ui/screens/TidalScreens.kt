package codes.noa.arc.ui.screens

import codes.noa.arc.ui.model.TidalLink

import codes.noa.arc.ui.model.TidalSubPage

import codes.noa.arc.ui.model.TidalSection

import codes.noa.arc.ui.components.ArtistRow

import androidx.compose.material3.Tab

import androidx.compose.material3.PrimaryScrollableTabRow

import androidx.compose.runtime.saveable.rememberSaveable

import androidx.compose.runtime.mutableIntStateOf

import androidx.compose.runtime.setValue

import androidx.compose.runtime.getValue

import androidx.compose.foundation.layout.aspectRatio

import androidx.compose.foundation.background

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.LazyRow
import androidx.compose.foundation.lazy.grid.GridCells
import androidx.compose.foundation.lazy.grid.GridItemSpan
import androidx.compose.foundation.lazy.grid.LazyVerticalGrid
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.PlayArrow
import androidx.compose.material3.FilledIconButton
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import codes.noa.arc.ui.Actions
import codes.noa.arc.ui.components.Adaptive
import codes.noa.arc.ui.components.AlbumRow
import codes.noa.arc.ui.components.AlbumTile
import codes.noa.arc.ui.components.Artwork
import codes.noa.arc.ui.components.Loading
import codes.noa.arc.ui.components.SectionHeader
import codes.noa.arc.ui.components.TrackRow
import codes.noa.arc.ui.components.tileMin
import codes.noa.arc.ui.model.MixCard
import codes.noa.arc.ui.model.PlaylistCard
import codes.noa.arc.ui.model.TidalData
import codes.noa.arc.ui.model.TidalList

/**
 * TIDAL (r3_tidal_0, from Search > Services > TIDAL): the serif title, the tabs WHAT'S NEW / EXPLORE / PLAYLISTS /
 * MY TIDAL COLLECTION, then the tab's sections, each list with MORE. Empty sections are hidden.
 */
@Composable
fun TidalScreen(data: TidalData?, actions: Actions, initialTab: Int = 0) {
    Column(Modifier.fillMaxSize()) {
        DetailTopBar(actions, title = "")
        Text("TIDAL", Modifier.padding(horizontal = 20.dp), style = MaterialTheme.typography.displaySmall, fontFamily = FontFamily.Serif)
        if (data == null) { Loading(); return@Column }
        var tab by rememberSaveable { mutableIntStateOf(initialTab.coerceIn(0, (data.tabs.size - 1).coerceAtLeast(0))) }
        PrimaryScrollableTabRow(selectedTabIndex = tab, containerColor = MaterialTheme.colorScheme.surface, edgePadding = 12.dp) {
            data.tabs.forEachIndexed { i, t -> Tab(selected = tab == i, onClick = { tab = i }, text = { Text(t.title) }) }
        }
        TidalSections(data.tabs.getOrNull(tab)?.sections.orEmpty(), actions, genrePath = null)
    }
}

/** A genre page ("TIDAL | Blues": New playlists, New albums, New tracks, MORE each) or a mood page (its playlists). */
@Composable
fun TidalSubScreen(data: TidalSubPage?, actions: Actions) {
    Column(Modifier.fillMaxSize()) {
        DetailTopBar(actions, title = "")
        if (data == null) { Loading(); return@Column }
        Text("TIDAL", Modifier.padding(horizontal = 20.dp), style = MaterialTheme.typography.labelLarge, color = MaterialTheme.colorScheme.onSurfaceVariant)
        Text(data.title, Modifier.padding(horizontal = 20.dp), style = MaterialTheme.typography.displaySmall, fontFamily = FontFamily.Serif)
        if (data.sections.isEmpty()) Text("Nothing here", Modifier.padding(20.dp), color = MaterialTheme.colorScheme.onSurfaceVariant)
        TidalSections(data.sections, actions, genrePath = data.path.takeIf { data.genre })
    }
}

@Composable
private fun TidalSections(sections: List<TidalSection>, actions: Actions, genrePath: String?) {
    Adaptive { w ->
        val tile = if (w.twoPane) 176.dp else 150.dp
        LazyColumn(Modifier.fillMaxSize(), contentPadding = PaddingValues(bottom = 24.dp)) {
            sections.forEach { s ->
                item(key = s.key) {
                    val more: (() -> Unit)? = when {
                        genrePath != null && s.category == "genre" -> { { actions.openTidalGenreList(s.kind, genrePath, s.title) } }
                        s.category != null -> { { actions.openTidalList(s.kind, s.category, s.title) } }
                        else -> null
                    }
                    SectionHeader(s.title, action = if (more != null) "MORE" else null) { more?.invoke() }
                    when {
                        s.links.isNotEmpty() -> LazyRow(contentPadding = PaddingValues(horizontal = 20.dp), horizontalArrangement = Arrangement.spacedBy(12.dp)) {
                            items(s.links, key = { it.path }) { l -> LinkTile(l, if (s.kind == "genres") 1.5f else 1f) { actions.openTidalSub(l, s.kind == "genres") } }
                        }
                        s.mixes.isNotEmpty() -> MixRow(s.mixes, tile, actions)
                        s.albums.isNotEmpty() -> AlbumRow(s.albums, { actions.openAlbum(it.id) }, tile)
                        s.playlists.isNotEmpty() -> PlaylistTiles(s.playlists, tile, actions)
                        s.artists.isNotEmpty() -> ArtistRow(s.artists) { actions.openArtist(it.id) }
                        else -> Column { s.tracks.take(5).forEachIndexed { i, t ->
                            TrackRow(t, showArt = true, onClick = { actions.play(s.tracks, i) }, onMore = { actions.trackMenu(t) }) } }
                    }
                }
            }
        }
    }
}

/** A genre (wide) or mood (square) tile: the picture with its name over it. */
@Composable
private fun LinkTile(l: TidalLink, ratio: Float, onClick: () -> Unit) {
    Box(Modifier.width(if (ratio > 1f) 150.dp else 120.dp).aspectRatio(ratio).clip(MaterialTheme.shapes.large).clickable(onClick = onClick)) {
        Artwork(l.image, Modifier.fillMaxSize(), MaterialTheme.shapes.large)
        Box(Modifier.fillMaxSize().background(androidx.compose.ui.graphics.Color.Black.copy(alpha = 0.35f)))
        Text(l.name, Modifier.align(Alignment.BottomStart).padding(10.dp), style = MaterialTheme.typography.titleSmall, color = androidx.compose.ui.graphics.Color.White,
            maxLines = 2, overflow = TextOverflow.Ellipsis)
    }
}

/** Mix tiles: cover with a round Play now, the mix name, "A, B, C and more". */
@Composable
private fun MixRow(mixes: List<MixCard>, tile: Dp, actions: Actions) {
    LazyRow(contentPadding = PaddingValues(horizontal = 20.dp), horizontalArrangement = Arrangement.spacedBy(14.dp)) {
        items(mixes, key = { it.id }) { m -> MixTile(m, tile, actions) }
    }
}

@Composable
private fun MixTile(m: MixCard, width: Dp, actions: Actions) {
    Column(Modifier.width(width).clip(MaterialTheme.shapes.large).clickable { actions.openMix(m.id) }) {
        Box {
            Artwork(m.image, Modifier.fillMaxWidth(), MaterialTheme.shapes.large)
            FilledIconButton(onClick = { actions.playMix(m.id) }, Modifier.align(Alignment.Center).size(48.dp)) { Icon(Icons.Rounded.PlayArrow, "Play now") }
        }
        Spacer(Modifier.height(8.dp))
        Text(m.title, style = MaterialTheme.typography.titleSmall, maxLines = 1, overflow = TextOverflow.Ellipsis)
        Text(m.featuring, style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant, maxLines = 2, overflow = TextOverflow.Ellipsis)
    }
}

/** Playlist tiles "Playlist | <name> | TIDAL". */
@Composable
private fun PlaylistTiles(pls: List<PlaylistCard>, tile: Dp, actions: Actions) {
    LazyRow(contentPadding = PaddingValues(horizontal = 20.dp), horizontalArrangement = Arrangement.spacedBy(14.dp)) {
        items(pls, key = { it.id }) { p -> PlaylistTile(p, Modifier.width(tile), actions) }
    }
}

@Composable
private fun PlaylistTile(p: PlaylistCard, modifier: Modifier, actions: Actions) {
    Column(modifier.clip(MaterialTheme.shapes.large).clickable { actions.openPlaylist(p.id) }) {
        Artwork(p.image, Modifier.fillMaxWidth(), MaterialTheme.shapes.large)
        Spacer(Modifier.height(8.dp))
        Text("Playlist", style = MaterialTheme.typography.labelSmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
        Text(p.name, style = MaterialTheme.typography.titleSmall, maxLines = 2, overflow = TextOverflow.Ellipsis)
        Text("TIDAL", style = MaterialTheme.typography.labelSmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
    }
}

/** A section's MORE: every item of its view-all list, as tiles (mixes, albums, playlists) or track rows. */
@Composable
fun TidalListScreen(data: TidalList?, title: String, actions: Actions) {
    Column(Modifier.fillMaxSize()) {
        DetailTopBar(actions, title = title)
        if (data == null) { Loading(); return@Column }
        Adaptive { w ->
            if (data.tracks.isNotEmpty()) LazyColumn(Modifier.fillMaxSize(), contentPadding = PaddingValues(bottom = 24.dp)) {
                itemsIndexed(data.tracks, key = { i, t -> "$i:${t.id}" }) { i, t -> TrackRow(t, showArt = true, onClick = { actions.play(data.tracks, i) }, onMore = { actions.trackMenu(t) }) }
            } else LazyVerticalGrid(GridCells.Adaptive(tileMin(w.width)), Modifier.fillMaxSize(), contentPadding = PaddingValues(20.dp),
                horizontalArrangement = Arrangement.spacedBy(16.dp), verticalArrangement = Arrangement.spacedBy(20.dp)) {
                if (data.mixes.isEmpty() && data.albums.isEmpty() && data.playlists.isEmpty())
                    item(span = { GridItemSpan(maxLineSpan) }) { Text("Nothing here", color = MaterialTheme.colorScheme.onSurfaceVariant) }
                items(data.mixes.size, key = { "m" + data.mixes[it].id }) { MixTile(data.mixes[it], Dp.Unspecified, actions) }
                items(data.albums.size, key = { "a" + data.albums[it].id }) { AlbumTile(data.albums[it], Dp.Unspecified) { actions.openAlbum(data.albums[it].id) } }
                items(data.playlists.size, key = { "p" + data.playlists[it].id }) { PlaylistTile(data.playlists[it], Modifier, actions) }
            }
        }
    }
}
