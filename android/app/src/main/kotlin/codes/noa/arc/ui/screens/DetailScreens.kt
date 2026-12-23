package codes.noa.arc.ui.screens

import androidx.compose.material.icons.rounded.DragIndicator

import androidx.compose.foundation.gestures.detectDragGestures

import androidx.compose.ui.input.pointer.pointerInput

import androidx.compose.ui.layout.onSizeChanged

import androidx.compose.ui.graphics.graphicsLayer

import androidx.compose.material.icons.rounded.DownloadDone

import androidx.compose.material.icons.rounded.Download

import androidx.compose.material3.IconButton

import androidx.compose.foundation.lazy.LazyColumn

import androidx.compose.material3.HorizontalDivider

import androidx.compose.material.icons.rounded.MoreHoriz
import androidx.compose.material.icons.rounded.Public
import androidx.compose.material.icons.rounded.PhotoCamera

import androidx.compose.material.icons.rounded.LibraryMusic

import androidx.compose.material.icons.rounded.HighlightOff

import androidx.compose.ui.text.font.FontFamily

import androidx.compose.ui.graphics.RectangleShape

import androidx.compose.foundation.background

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
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.material3.Surface
import androidx.compose.ui.draw.clip
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.lazy.grid.GridCells
import androidx.compose.foundation.lazy.grid.GridItemSpan
import androidx.compose.foundation.lazy.grid.LazyVerticalGrid
import androidx.compose.foundation.lazy.grid.items
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.rounded.Sort
import androidx.compose.material.icons.rounded.ChevronRight
import androidx.compose.material.icons.rounded.Folder
import androidx.compose.material.icons.rounded.FolderSpecial
import androidx.compose.material.icons.rounded.MoreTime
import androidx.compose.material.icons.rounded.Piano
import androidx.compose.material.icons.rounded.PlayArrow
import androidx.compose.material.icons.rounded.Shuffle
import androidx.compose.material.icons.rounded.ArrowDropDown
import androidx.compose.material.icons.rounded.ArrowDropUp
import androidx.compose.material.icons.rounded.GridView
import androidx.compose.material.icons.automirrored.rounded.List
import androidx.compose.material3.Button
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.FilledTonalButton
import androidx.compose.material3.Icon
import androidx.compose.material3.ListItem
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import codes.noa.arc.proto.RadioType
import codes.noa.arc.ui.Actions
import codes.noa.arc.ui.AddTarget
import codes.noa.arc.ui.LocalMarks
import codes.noa.arc.ui.TagTarget
import codes.noa.arc.ui.components.AlbumRow
import androidx.compose.material.icons.automirrored.rounded.Label
import androidx.compose.material.icons.automirrored.rounded.PlaylistAdd
import androidx.compose.material.icons.rounded.Favorite
import androidx.compose.material.icons.rounded.FavoriteBorder
import androidx.compose.material.icons.rounded.Person
import androidx.compose.material.icons.rounded.Radio
import codes.noa.arc.ui.components.Adaptive
import codes.noa.arc.ui.components.AlbumRow
import codes.noa.arc.ui.components.AlbumTile
import codes.noa.arc.ui.components.ArtistRow
import codes.noa.arc.ui.components.Artwork
import codes.noa.arc.ui.components.EmptyState
import codes.noa.arc.ui.components.Loading
import codes.noa.arc.ui.components.Portrait
import codes.noa.arc.ui.components.SectionHeader
import codes.noa.arc.ui.components.TrackRow
import codes.noa.arc.ui.components.formatTotal
import codes.noa.arc.ui.model.AlbumCard
import codes.noa.arc.ui.model.ArtistData
import codes.noa.arc.ui.model.CompositionData
import codes.noa.arc.ui.model.FolderData
import codes.noa.arc.ui.model.FolderRootData
import codes.noa.arc.ui.model.FolderRow
import codes.noa.arc.ui.model.PageMappers
import codes.noa.arc.ui.model.PlaylistData

private val LINKS_ROVI = Regex("\\[\\[[^|\\]]*\\|([^\\]]*)\\]\\]")
private val LINKS_MD = Regex("\\[([^\\]]*)\\]\\([^)]*\\)")
/** Editorial text with its object links (`[[id|text]]`, `[text](id)`) reduced to their text. */
fun plainText(s: String) = s.replace(LINKS_ROVI, "$1").replace(LINKS_MD, "$1")

/**
 * Artist page, as ARC draws it on a real Core (r4_artist_Mina_*, r4_artist_INFO/DISCOGRAPHY/COMPOSITIONS): the artist's
 * photo as a full-width 4:3 banner with the serif name, native name, Play now and the heart over it (a composer's name on
 * two lines; without a photo, the round portrait or initials); top bar Listen Later and ⋯; tabs OVERVIEW, INFO,
 * DISCOGRAPHY and COMPOSITIONS (when the Core has any compositions of the artist).
 * OVERVIEW: Popular / My library as a two-row grid with MORE ("POPULAR TRACKS BY"), Albums in my library with ARC's sort
 * menu and Show more, Recommended albums (DISCOGRAPHY), Similar artists with "If you like ...", New releases for fans of
 * the artist with Albums / Singles and MORE. Loom extras kept: Latest, Appears on, the composer sections, the biography.
 */
@OptIn(androidx.compose.foundation.layout.ExperimentalLayoutApi::class)
@Composable
fun ArtistScreen(data: ArtistData?, playingId: String?, actions: Actions, listenLater: Boolean = false, initialTab: Int = 0,
                 loadDiscography: suspend (String) -> List<Pair<String, List<codes.noa.arc.ui.model.AlbumCard>>> = { emptyList() },
                 loadCompositions: suspend (String) -> List<codes.noa.arc.ui.model.BrowserRow> = { emptyList() }) {
    Column(Modifier.fillMaxSize()) {
        var ll by remember(data?.artist?.id, listenLater) { mutableStateOf(listenLater) }
        val marks = LocalMarks.current
        val fav = data != null && marks.isFavorite("artist", data.artist.id)
        val canFav = data != null && marks.canFavorite("artist", data.artist.id, data.artist.source)
        val list = rememberDetailList()
        DetailTopBar(actions, title = collapsedTitle(list, data?.artist?.name)) {
            if (data != null) {
                ListenLaterButton(ll) { ll = it; actions.listenLater("artist", data.artist.id, it) }
                IconButton(onClick = { actions.artistMenu(data.artist) }) { Icon(Icons.Rounded.MoreHoriz, "More") }
            }
        }
        if (data == null) { Loading(); return@Column }
        var tab by rememberSaveable(data.artist.id) { mutableStateOf(initialTab) }
        var popTab by rememberSaveable(data.artist.id) { mutableStateOf(0) }
        var libSort by rememberSaveable(data.artist.id) { mutableStateOf(0) }       // 0 popularity, 1 release date, 2 title
        var libAll by rememberSaveable(data.artist.id) { mutableStateOf(false) }
        var fansTab by rememberSaveable(data.artist.id) { mutableStateOf(0) }
        var discoSort by rememberSaveable(data.artist.id) { mutableStateOf("popularity") }
        var compSort by rememberSaveable(data.artist.id) { mutableStateOf("popularity") }
        val hasComps = data.isComposer || data.compositionCount > 0
        val tabs = listOf("OVERVIEW", "INFO", "DISCOGRAPHY") + if (hasComps) listOf("COMPOSITIONS") else emptyList()
        // ARC plays an artist as a session that stays with them (playArtist), not as the few tracks of Popular.
        val playNow = { actions.startRadio(RadioType.PlayArtist, data.artist.id) }
        val browse = codes.noa.arc.ui.LocalBrowse.current
        // DISCOGRAPHY and COMPOSITIONS load when their tab is open, again when the ordering changes.
        val groups by androidx.compose.runtime.produceState<List<Pair<String, List<codes.noa.arc.ui.model.AlbumCard>>>?>(null, data.artist.id, discoSort, tab == 2, browse) {
            value = if (tab == 2) runCatching { loadDiscography(discoSort) }.getOrDefault(emptyList()) else null }
        val compRows by androidx.compose.runtime.produceState<List<codes.noa.arc.ui.model.BrowserRow>?>(null, data.artist.id, compSort, tab == 3, browse) {
            value = if (tab == 3) runCatching { loadCompositions(compSort) }.getOrDefault(emptyList()) else null }
        DetailLayout(state = list,
            hero = { wide -> ArtistHero(data, canFav, fav, wide, playNow) { actions.favorite("artist", data.artist.id, it) } },
        ) { wide ->
            // ARC keeps the tabs under the top bar while the page scrolls.
            stickyHeader(key = "tabs") {
                androidx.compose.material3.PrimaryScrollableTabRow(selectedTabIndex = tab, containerColor = MaterialTheme.colorScheme.surface, edgePadding = 12.dp) {
                    tabs.forEachIndexed { i, t -> androidx.compose.material3.Tab(selected = tab == i, onClick = { tab = i }, text = { Text(t) }) }
                }
            }
            val tile = if (wide) 168.dp else 152.dp
            when (tab) {
                0 -> {
                    if (!data.isComposer && data.popular.isNotEmpty()) item {
                        val list = if (popTab == 0) data.popular else data.popularInLibrary
                        Row(Modifier.fillMaxWidth().padding(start = 12.dp, end = 8.dp, top = 8.dp), verticalAlignment = Alignment.CenterVertically) {
                            listOf("Popular", "My library").forEachIndexed { i, t -> TextButton(onClick = { popTab = i }) {
                                Text(t, style = MaterialTheme.typography.titleLarge, color = if (popTab == i) MaterialTheme.colorScheme.onSurface else MaterialTheme.colorScheme.onSurfaceVariant) } }
                            Spacer(Modifier.weight(1f))
                            TextButton(onClick = { actions.openTrackList("POPULAR TRACKS BY\n${data.artist.name}", list) }) { Text("MORE") }
                        }
                        // ARC: a grid two rows high that scrolls sideways.
                        // As many columns as fit, with a bit of the next one showing that there is more.
                        androidx.compose.foundation.layout.BoxWithConstraints { val col = popularColumn(maxWidth, list.size)
                        androidx.compose.foundation.lazy.grid.LazyHorizontalGrid(androidx.compose.foundation.lazy.grid.GridCells.Fixed(2),
                            Modifier.fillMaxWidth().height(152.dp)) {
                            items(list.size, key = { "p" + list[it].id }) { i -> val t = list[i]
                                Box(Modifier.width(col)) {
                                    TrackRow(t, playing = t.id == playingId, showArt = true, onClick = { actions.playFrom(list, i, "artist", data.artist.id) }, onMore = { actions.trackMenu(t) })
                                }
                            }
                        } }
                    }
                    if (data.libraryAlbumsSorted.isNotEmpty()) item {
                        fun sortedOf(l: List<codes.noa.arc.ui.model.LibAlbum>) = when (libSort) { 1 -> l.sortedBy { it.date }; 2 -> l.sortedBy { it.title.lowercase() }; else -> l }
                        // ARC: the main albums here; Show more lists them all and adds MORE FROM MY LIBRARY (Singles & EPs | Appearances).
                        val main = data.libraryAlbumsSorted.filter { it.group == "mainAlbums" }.ifEmpty { data.libraryAlbumsSorted }
                        val sorted = sortedOf(main)
                        var menu by remember { mutableStateOf(false) }
                        Row(Modifier.fillMaxWidth().padding(start = 20.dp, end = 8.dp, top = 20.dp), verticalAlignment = Alignment.CenterVertically) {
                            Text(if (data.isComposer) "From my library" else "Albums in my library", style = MaterialTheme.typography.titleLarge, fontWeight = FontWeight.SemiBold, modifier = Modifier.weight(1f))
                            Box {
                                TextButton(onClick = { menu = true }) { Text(listOf("By popularity", "By date", "By title")[libSort]) }
                                androidx.compose.material3.DropdownMenu(menu, { menu = false }) {
                                    listOf("Popularity", "Release date", "Title").forEachIndexed { i, t ->
                                        androidx.compose.material3.DropdownMenuItem(text = { Text(t) }, onClick = { libSort = i; menu = false }) }
                                }
                            }
                        }
                        val shown = if (libAll) sorted else sorted.take(6)
                        AlbumGrid(shown.map { it.card.copy(overline = it.card.date) }, wide) { actions.openAlbum(it.id) }
                        val more = listOf("otherAlbums" to "Singles & EPs", "appearanceAlbums" to "Appearances")
                            .map { (g, t) -> t to sortedOf(data.libraryAlbumsSorted.filter { it.group == g }) }.filter { it.second.isNotEmpty() }
                        if (libAll && more.isNotEmpty()) {
                            var moreTab by rememberSaveable(data.artist.id) { mutableStateOf(0) }
                            SectionHeader("MORE FROM MY LIBRARY")
                            if (more.size == 2) TwoTabs(more[0].first, more[1].first, moreTab) { moreTab = it } else Text(more[0].first, Modifier.padding(horizontal = 20.dp), style = MaterialTheme.typography.titleSmall)
                            Spacer(Modifier.height(12.dp))
                            AlbumRow(more.getOrElse(moreTab) { more[0] }.second.map { it.card.copy(subtitle = it.card.subtitle) }, { actions.openAlbum(it.id) }, tile)
                        }
                        if (sorted.size > 6 || more.isNotEmpty()) TextButton(onClick = { libAll = !libAll }, Modifier.fillMaxWidth()) { Text(if (libAll) "Show less" else "Show more") }
                    }
                    if (data.isComposer && data.libraryCompositions.isNotEmpty()) {
                        item { SectionHeader("Compositions in my library", action = "MORE") { tab = 3 } }
                        items(data.libraryCompositions.take(3), key = { "lc" + it.id }) { CompositionCard(it, actions) }
                    }
                    item {
                        data.sections.take(1).forEach { (t, a) -> SectionHeader(t, action = "DISCOGRAPHY") { tab = 2 }; AlbumRow(a, { actions.openAlbum(it.id) }, tile) }
                        if (data.isComposer) NotableBlock(data.notable, actions)
                        if (data.similarComposers.isNotEmpty()) { SectionHeader("Similar composers"); ArtistRow(data.similarComposers) { actions.openArtist(it.id) } }
                        if (data.topConductors.isNotEmpty()) PeopleSection("Top conductors of ${data.artist.name}", data.topConductors, actions)
                        if (data.topPerformers.isNotEmpty()) PeopleSection("Top performers of ${data.artist.name}", data.topPerformers, actions)
                        data.sections.drop(1).filter { !it.first.startsWith("NEW RELEASES") }.forEach { (t, a) -> SectionHeader(t); AlbumRow(a, { actions.openAlbum(it.id) }, tile) }
                        if (data.similar.isNotEmpty()) { SectionHeader("Similar artists"); SimilarArtistsGrid(data.similar, data.similarLike, wide) { actions.openArtist(it.id) } }
                        data.sections.drop(1).filter { it.first.startsWith("NEW RELEASES") }.forEach { (t, a) ->
                            val albums = a.filter { !(it.type == "Single" || it.type == "EP") }; val singles = a.filter { it.type == "Single" || it.type == "EP" }
                            SectionHeader(t, action = "MORE") { actions.openAlbumList("New releases for fans of ${data.artist.name}", albums, singles) }
                            TwoTabs("Albums", "Singles", fansTab) { fansTab = it }
                            Spacer(Modifier.height(12.dp))
                            ReleaseCardRow(if (fansTab == 0) albums else singles, wide) { actions.openAlbum(it.id) }
                        }
                    }
                }
                1 -> item {
                    Column(Modifier.padding(vertical = 8.dp)) {
                        data.bio?.let { Text(plainText(it), Modifier.padding(20.dp), style = MaterialTheme.typography.bodyLarge) }
                        if (data.webRefs.isNotEmpty()) WebRefsRow(data.webRefs)
                        if (data.memberOf.isNotEmpty()) { SectionHeader("Member of"); ArtistRow(data.memberOf) { actions.openArtist(it.id) } }
                        if (data.bio == null && data.webRefs.isEmpty() && data.memberOf.isEmpty())
                            Text("No biography", Modifier.padding(20.dp), color = MaterialTheme.colorScheme.onSurfaceVariant)
                    }
                }
                2 -> {
                    item { SortHeader("Albums by", discoSort, listOf("popularity" to "popularity", "releaseDate" to "release date",
                        "originalReleaseDate" to "original release date", "title" to "title")) { discoSort = it } }
                    val g = groups
                    if (g == null) item { Loading(Modifier.fillMaxWidth().padding(32.dp)) }
                    else g.forEach { (t, a) -> item(key = "d$t") { SectionHeader(t); AlbumGrid(a.map { it.copy(overline = it.date) }, wide) { actions.openAlbum(it.id) } } }
                }
                else -> {
                    item { SortHeader("Compositions by", compSort, listOf("popularity" to "popularity", "compositionDate" to "composition date",
                        "title" to "title", "catalogNumber" to "catalog number")) { compSort = it } }
                    val r = compRows
                    if (r == null) item { Loading(Modifier.fillMaxWidth().padding(32.dp)) }
                    else items(r, key = { "c" + it.id }) { CompositionCard(it, actions) }
                    if (data.isComposer) item { NotableBlock(data.notable, actions) }
                }
            }
        }
    }
}

/** The banner (ARC): the photo at 4:3 across the page, the name and buttons over its lower part. */
@Composable
private fun ArtistHero(data: ArtistData, canFav: Boolean, fav: Boolean, wide: Boolean, onPlay: () -> Unit, onFav: (Boolean) -> Unit) {
    val photo = data.artist.photo
    val name: @Composable (androidx.compose.ui.graphics.Color) -> Unit = { c ->
        if (data.isComposer && data.firstName != null && data.lastName != null) {
            Text(data.firstName, style = MaterialTheme.typography.displaySmall, fontFamily = FontFamily.Serif, color = c)
            Text(data.lastName, style = MaterialTheme.typography.displaySmall, fontFamily = FontFamily.Serif, color = c)
        } else Text(data.artist.name, style = MaterialTheme.typography.displayMedium, fontFamily = FontFamily.Serif, color = c, maxLines = 2, overflow = TextOverflow.Ellipsis)
    }
    val buttons: @Composable () -> Unit = {
        Row(horizontalArrangement = Arrangement.spacedBy(12.dp), verticalAlignment = Alignment.CenterVertically) {
            Button(onClick = onPlay, contentPadding = PaddingValues(horizontal = 28.dp, vertical = 14.dp)) {
                Icon(Icons.Rounded.PlayArrow, null); Spacer(Modifier.width(8.dp)); Text("Play now", style = MaterialTheme.typography.titleMedium)
            }
            if (canFav) FavoriteButton(fav, onFav)
        }
    }
    if (LocalHeroBeside.current) Row(Modifier.fillMaxWidth().padding(horizontal = codes.noa.arc.ui.components.GUTTER), horizontalArrangement = Arrangement.spacedBy(20.dp), verticalAlignment = Alignment.CenterVertically) {
        Portrait(data.artist.image ?: photo, Modifier.size(160.dp), data.artist.name)
        Column(Modifier.weight(1f)) {
            name(MaterialTheme.colorScheme.onSurface)
            data.nativeName?.let { Text(it, style = MaterialTheme.typography.titleMedium, color = MaterialTheme.colorScheme.onSurfaceVariant) }
            Spacer(Modifier.height(16.dp)); buttons()
        }
    } else if (photo != null && !wide) Box(Modifier.fillMaxWidth()) {
        Artwork(photo, Modifier.fillMaxWidth(), androidx.compose.ui.graphics.RectangleShape, size = 1080, aspect = "4by3", fallback = Icons.Rounded.Person)
        Box(Modifier.matchParentSize().background(androidx.compose.ui.graphics.Brush.verticalGradient(
            0.45f to androidx.compose.ui.graphics.Color.Transparent, 1f to androidx.compose.ui.graphics.Color.Black.copy(alpha = 0.6f))))
        Column(Modifier.align(Alignment.BottomStart).padding(20.dp)) {
            name(androidx.compose.ui.graphics.Color.White)
            data.nativeName?.let { Text(it, style = MaterialTheme.typography.titleLarge, color = androidx.compose.ui.graphics.Color.White.copy(alpha = 0.9f)) }
            Spacer(Modifier.height(12.dp)); buttons()
        }
    } else Column(Modifier.fillMaxWidth().padding(horizontal = 24.dp), horizontalAlignment = Alignment.CenterHorizontally) {
        if (wide && photo != null) Artwork(photo, Modifier.fillMaxWidth().clip(MaterialTheme.shapes.extraLarge), MaterialTheme.shapes.extraLarge, size = 1080, aspect = "4by3")
        else Portrait(data.artist.image, Modifier.widthIn(max = heroArt(220.dp)).fillMaxWidth(), data.artist.name)
        Spacer(Modifier.height(16.dp))
        Column(horizontalAlignment = Alignment.CenterHorizontally) { name(MaterialTheme.colorScheme.onSurface) }
        data.nativeName?.let { Text(it, style = MaterialTheme.typography.titleMedium, color = MaterialTheme.colorScheme.onSurfaceVariant, textAlign = TextAlign.Center) }
        Spacer(Modifier.height(16.dp)); buttons()
    }
}

/** "Albums by popularity" (ARC's DISCOGRAPHY / COMPOSITIONS header): tap for the orderings. */
@Composable
private fun SortHeader(prefix: String, current: String, options: List<Pair<String, String>>, onPick: (String) -> Unit) {
    var menu by remember { mutableStateOf(false) }
    Box(Modifier.padding(start = 8.dp, top = 12.dp)) {
        TextButton(onClick = { menu = true }) { Text("$prefix ${options.firstOrNull { it.first == current }?.second ?: current}", style = MaterialTheme.typography.titleMedium) }
        androidx.compose.material3.DropdownMenu(menu, { menu = false }) {
            options.forEach { (k, label) -> androidx.compose.material3.DropdownMenuItem(text = { Text(label.replaceFirstChar { it.uppercase() }) }, onClick = { onPick(k); menu = false }) }
        }
    }
}

/** Two album tiles a row with their date caption (ARC's library albums and discography). */
@OptIn(androidx.compose.foundation.layout.ExperimentalLayoutApi::class)
@Composable
private fun AlbumGrid(albums: List<codes.noa.arc.ui.model.AlbumCard>, wide: Boolean, onOpen: (codes.noa.arc.ui.model.AlbumCard) -> Unit) {
    val cols = if (wide) 4 else 2
    Column(Modifier.padding(horizontal = 20.dp), verticalArrangement = Arrangement.spacedBy(16.dp)) {
        albums.chunked(cols).forEach { row ->
            Row(horizontalArrangement = Arrangement.spacedBy(16.dp)) {
                row.forEach { a -> Box(Modifier.weight(1f)) { AlbumTile(a, androidx.compose.ui.unit.Dp.Unspecified) { onOpen(a) } } }
                repeat(cols - row.size) { Spacer(Modifier.weight(1f)) }
            }
        }
    }
}

/** Similar artists (ARC): two rows sideways, portrait, name and "If you like ...". */
@Composable
internal fun SimilarArtistsGrid(artists: List<codes.noa.arc.ui.model.ArtistCard>, like: Map<String, List<String>>, wide: Boolean, onOpen: (codes.noa.arc.ui.model.ArtistCard) -> Unit) {
    androidx.compose.foundation.lazy.grid.LazyHorizontalGrid(androidx.compose.foundation.lazy.grid.GridCells.Fixed(2), Modifier.fillMaxWidth().height(216.dp),
        contentPadding = PaddingValues(horizontal = 12.dp)) {
        items(artists.size, key = { artists[it].id }) { i -> val a = artists[i]
            Row(Modifier.width(if (wide) 360.dp else 300.dp).clickable { onOpen(a) }.padding(8.dp), verticalAlignment = Alignment.CenterVertically) {
                Portrait(a.image, Modifier.size(80.dp), a.name)
                Spacer(Modifier.width(12.dp))
                Column {
                    Text(a.name, style = MaterialTheme.typography.titleMedium, maxLines = 1, overflow = TextOverflow.Ellipsis)
                    like[a.id]?.takeIf { it.isNotEmpty() }?.let { Text("If you like ${codes.noa.arc.ui.model.joinNames(it)}", style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant, maxLines = 2, overflow = TextOverflow.Ellipsis) }
                }
            }
        }
    }
}

/** Wide release cards (artist, title, date, cover), as Home's New releases and the artist page's fans section. */
@Composable
fun ReleaseCardRow(list: List<codes.noa.arc.ui.model.AlbumCard>, wide: Boolean, onOpen: (codes.noa.arc.ui.model.AlbumCard) -> Unit) {
    androidx.compose.foundation.lazy.LazyRow(contentPadding = PaddingValues(horizontal = 20.dp), horizontalArrangement = Arrangement.spacedBy(14.dp)) {
        items(list.size, key = { list[it].id }) { i -> val a = list[i]
            androidx.compose.material3.Card(Modifier.width(if (wide) 340.dp else 300.dp).clickable { onOpen(a) }, shape = MaterialTheme.shapes.large,
                colors = androidx.compose.material3.CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surfaceContainerHigh)) {
                Row(Modifier.padding(12.dp), verticalAlignment = Alignment.CenterVertically) {
                    Column(Modifier.weight(1f)) {
                        Text(a.subtitle, style = MaterialTheme.typography.titleMedium, fontFamily = FontFamily.Serif, maxLines = 1, overflow = TextOverflow.Ellipsis)
                        Text(a.title, style = MaterialTheme.typography.titleSmall, maxLines = 2, overflow = TextOverflow.Ellipsis)
                        a.date?.let { Text(it, style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant) }
                        SourceBadge(a.source, Modifier.size(14.dp))
                    }
                    Spacer(Modifier.width(12.dp))
                    Artwork(a.image, Modifier.size(96.dp), MaterialTheme.shapes.medium)
                }
            }
        }
    }
}

/** Around the web (ARC's INFO): the artist's links as icons; a tap opens the page. */
@Composable
private fun WebRefsRow(refs: List<codes.noa.arc.proto.WebRef>) {
    val uri = androidx.compose.ui.platform.LocalUriHandler.current
    Row(Modifier.fillMaxWidth().padding(horizontal = 20.dp, vertical = 12.dp), verticalAlignment = Alignment.CenterVertically) {
        Text("Around the web", style = MaterialTheme.typography.titleMedium, modifier = Modifier.weight(1f))
        refs.forEach { r ->
            IconButton(onClick = { r.url?.let { runCatching { uri.openUri(it) } } }) {
                when (r.type) {
                    "Twitter" -> Text("𝕏", style = MaterialTheme.typography.titleLarge)
                    "Facebook" -> Text("f", style = MaterialTheme.typography.titleLarge, fontWeight = FontWeight.Bold)
                    "Instagram" -> Icon(Icons.Rounded.PhotoCamera, "Instagram")
                    else -> Icon(Icons.Rounded.Public, "Website")
                }
            }
        }
    }
}

/** A people section (Top performers, Top conductors of ...): a row of portraits; MORE lists them all. */
@Composable
fun PeopleSection(title: String, people: List<codes.noa.arc.ui.model.ArtistCard>, actions: Actions) {
    var all by rememberSaveable(title) { mutableStateOf(false) }
    SectionHeader(title, action = if (people.size > 3) (if (all) "LESS" else "MORE") else null) { all = !all }
    if (!all) ArtistRow(people) { actions.openArtist(it.id) }
    else people.forEach { p ->
        ListItem(headlineContent = { Text(p.name) }, leadingContent = { Portrait(p.image, Modifier.size(48.dp), p.name) },
            modifier = Modifier.clickable { actions.openArtist(p.id) })
    }
}

/** A composition card (composer_1): "<title> | Composed by <composer>" with ⋯; tap opens it. */
@Composable
internal fun CompositionCard(r: codes.noa.arc.ui.model.BrowserRow, actions: Actions) {
    androidx.compose.material3.Card(onClick = { actions.openComposition(r.id) }, modifier = Modifier.fillMaxWidth().padding(horizontal = 16.dp, vertical = 4.dp),
        colors = androidx.compose.material3.CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surfaceContainerHigh)) {
        Row(Modifier.padding(start = 16.dp, top = 10.dp, bottom = 10.dp), verticalAlignment = Alignment.CenterVertically) {
            Column(Modifier.weight(1f)) {
                Text(r.title, style = MaterialTheme.typography.titleSmall, maxLines = 1, overflow = TextOverflow.Ellipsis)
                if (r.artists.isNotEmpty()) Text("Composed by " + r.artists.joinToString(", ") { it.name }, style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
            }
            IconButton(onClick = { actions.compositionMenu(codes.noa.arc.ui.CompositionTarget(r.id, r.title, r.artists, r.image, r.source)) }) { Icon(Icons.Rounded.MoreHoriz, "More") }
        }
    }
}

/** Notable Compositions (composer_2): one group per form ("SONGS >"), cards "<title> | <year>". */
@Composable
private fun NotableBlock(forms: List<Pair<String, List<codes.noa.arc.ui.model.BrowserRow>>>, actions: Actions) {
    if (forms.isEmpty()) return
    SectionHeader("Notable Compositions")
    forms.forEach { (form, rows) ->
        Row(Modifier.padding(start = 20.dp, top = 8.dp), verticalAlignment = Alignment.CenterVertically) {
            Text(form, style = MaterialTheme.typography.labelLarge); Icon(Icons.Rounded.ChevronRight, null, Modifier.size(18.dp))
        }
        androidx.compose.foundation.lazy.LazyRow(contentPadding = PaddingValues(horizontal = 16.dp, vertical = 6.dp), horizontalArrangement = Arrangement.spacedBy(10.dp)) {
            items(rows, key = { it.id }) { r ->
                androidx.compose.material3.Card(onClick = { actions.openComposition(r.id) }, modifier = Modifier.width(260.dp),
                    colors = androidx.compose.material3.CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surfaceContainerHigh)) {
                    Column(Modifier.padding(14.dp)) {
                        Text(r.title, style = MaterialTheme.typography.titleSmall, maxLines = 1, overflow = TextOverflow.Ellipsis)
                        Text(r.subtitle, style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
                    }
                }
            }
        }
    }
}

@Composable
fun PlaylistScreen(data: PlaylistData?, playingId: String?, actions: Actions, canEdit: Boolean = false, onMove: (Int, Int) -> Unit = { _, _ -> }) {
    Column(Modifier.fillMaxSize()) {
        // pl_page: back, download (library tracks only, 16.4), ⋯ = the playlist menu (pl_page_more).
        val dl = data?.let { actions.downloadStatus("playlist", it.playlist.id) }
        val local = data?.tracks?.any { it.isLocal } == true
        val list = rememberDetailList()
        DetailTopBar(actions, title = collapsedTitle(list, data?.playlist?.name)) {
            if (data != null) {
                if (local) IconButton(onClick = { when (dl) { null -> actions.download("playlist", data.playlist.id, data.playlist.name, data.playlist.subtitle, data.playlist.image)
                    "completed" -> actions.downloadInfo("playlist", data.playlist.id, data.playlist.name); else -> actions.playlistMenu(data.playlist.id) } }) {
                    Icon(if (dl == "completed") Icons.Rounded.DownloadDone else Icons.Rounded.Download, if (dl == "completed") "Downloaded" else "Download") }
                IconButton(onClick = { actions.playlistMenu(data.playlist.id) }) { Icon(Icons.Rounded.MoreHoriz, "More") }
            }
        }
        if (data == null) { Loading(); return@Column }
        var order by remember(data) { mutableStateOf(data.tracks) }
        // Each shown row's index in the playlist's items (rows without a track object are not shown but stay in the playlist).
        var slots by remember(data) { mutableStateOf(data.itemIndexes) }
        fun itemAt(i: Int) = slots.getOrElse(i) { i }
        var dragging by remember { mutableStateOf(-1) }
        var dragOffset by remember { mutableStateOf(0f) }
        var rowPx by remember { mutableStateOf(1f) }
        DetailLayout(state = list,
            hero = { wide ->
                Hero(data.playlist.image, data.playlist.name, "${codes.noa.arc.ui.components.tracksCount(data.tracks.size)} · ${codes.noa.arc.ui.components.longDuration(data.totalSec)}", null,
                    onPlay = { actions.playFrom(data.tracks, 0, "playlist", data.playlist.id) }, maxArt = if (wide) 300.dp else 280.dp) { ShuffleButton { actions.shuffle(true); actions.playFrom(data.tracks.shuffled(), 0, "playlist", data.playlist.id) } }
                data.description?.let { Text(it, Modifier.padding(20.dp), style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.onSurfaceVariant, maxLines = 6, overflow = TextOverflow.Ellipsis) }
                if (!wide) Spacer(Modifier.height(8.dp))
            },
        ) {
            itemsIndexed(order, key = { i, t -> "$i:${t.id}" }) { i, t ->
                val row: @Composable () -> Unit = { TrackRow(t, playing = t.id == playingId, showArt = true, onClick = { actions.playFrom(order, i, "playlist", data.playlist.id) },
                    onMore = { actions.trackMenuIn(t, codes.noa.arc.ui.TrackContext.Playlist(data.playlist.id, itemAt(i), canEdit)) }) }
                // Own playlists have a drag handle per row (pl_page): drag it up or down, the order goes out as editPlaylist items.
                if (!canEdit) row() else Row(Modifier.graphicsLayer { translationY = if (dragging == i) dragOffset else 0f }.onSizeChanged { rowPx = it.height.toFloat() },
                    verticalAlignment = Alignment.CenterVertically) {
                    Icon(Icons.Rounded.DragIndicator, "Reorder", Modifier.padding(start = 8.dp).pointerInput(order) {
                        detectDragGestures(onDragStart = { dragging = i; dragOffset = 0f }, onDragCancel = { dragging = -1; dragOffset = 0f },
                            onDragEnd = {
                                val to = (i + Math.round(dragOffset / rowPx.coerceAtLeast(1f))).coerceIn(0, order.size - 1)
                                if (to != i) { val from = itemAt(i); val target = itemAt(to)
                                    // Where every item lands once the item at [from] moves to [target]; the rows follow.
                                    fun moved(x: Int) = when { x == from -> target; from < target && x in (from + 1)..target -> x - 1; from > target && x in target until from -> x + 1; else -> x }
                                    order = order.toMutableList().apply { add(to, removeAt(i)) }
                                    slots = slots.map(::moved).toMutableList().apply { add(to, removeAt(i)) }
                                    onMove(from, target) }
                                dragging = -1; dragOffset = 0f
                            }) { change, amount -> change.consume(); dragOffset += amount.y }
                    }, tint = MaterialTheme.colorScheme.onSurfaceVariant)
                    Box(Modifier.weight(1f)) { row() }
                }
            }
        }
    }
}

/**
 * Composition page (comp_page, comp_page2, comp_info): year, serif title, "Composed by <composer>", "N RECORDINGS",
 * "<period>, <minutes>", round heart; tabs OVERVIEW (Top performers, All recordings with its VIEW / SORT BY / Only complete
 * performances menu) and INFO (Parts). ⋯ = the composition menu. Loom extras kept: Play now (the first recording) and
 * Shuffle (a random one), the description and the composition facts, more works by the composer.
 */
@Composable
fun CompositionScreen(data: CompositionData?, actions: Actions, onOptions: (codes.noa.arc.ui.model.RecordingOptions) -> Unit = {}, initialTab: Int = 0) {
    Column(Modifier.fillMaxSize()) {
        val marks = LocalMarks.current
        val list = rememberDetailList()
        DetailTopBar(actions, title = collapsedTitle(list, data?.title)) {
            if (data != null) IconButton(onClick = { actions.compositionMenu(codes.noa.arc.ui.CompositionTarget(data.id, data.title,
                data.composers.map { codes.noa.arc.ui.model.ArtistLink(it.id, it.name) }, data.image, data.source)) }) { Icon(Icons.Rounded.MoreHoriz, "More") }
        }
        if (data == null) { Loading(); return@Column }
        var tab by rememberSaveable(data.id) { mutableStateOf(initialTab) }
        val fav = marks.isFavorite("composition", data.id)
        DetailLayout(state = list,
            hero = { wide ->
                Column(Modifier.fillMaxWidth().padding(horizontal = 20.dp)) {
                    data.year?.let { Text(it, style = MaterialTheme.typography.titleMedium) }
                    Text(data.title, style = MaterialTheme.typography.headlineLarge, fontFamily = FontFamily.Serif)
                    if (data.composers.isNotEmpty()) Row(verticalAlignment = Alignment.CenterVertically) {
                        Text("Composed by ", style = MaterialTheme.typography.bodyLarge, color = MaterialTheme.colorScheme.onSurfaceVariant)
                        data.composers.forEachIndexed { i, c ->
                            Text(c.name + if (i < data.composers.size - 1) ", " else "", Modifier.clickable { actions.openArtist(c.id) }, style = MaterialTheme.typography.bodyLarge)
                        }
                    }
                    Spacer(Modifier.height(10.dp))
                    if (data.recordings > 0) Text("${data.recordings} RECORDING${if (data.recordings == 1) "" else "S"}", style = MaterialTheme.typography.labelMedium)
                    data.periodLength?.let { Text(it, style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant) }
                    Spacer(Modifier.height(14.dp))
                    Row(horizontalArrangement = Arrangement.spacedBy(12.dp), verticalAlignment = Alignment.CenterVertically) {
                        if (marks.canFavorite("composition", data.id, data.source)) FavoriteButton(fav) { actions.favorite("composition", data.id, it) }
                        data.performances.firstOrNull()?.let { p -> FilledTonalButton(onClick = { actions.playFrom(p.tracks, 0, "composition", data.id) }) { Icon(Icons.Rounded.PlayArrow, null); Spacer(Modifier.width(6.dp)); Text("Play now") } }
                        if (data.performances.size > 1) ShuffleButton { actions.playFrom(data.performances.random().tracks, 0, "composition", data.id) }
                    }
                }
            },
        ) { wide ->
            // ARC keeps the tabs under the top bar while the page scrolls.
            stickyHeader(key = "tabs") {
                androidx.compose.material3.PrimaryTabRow(selectedTabIndex = tab, containerColor = MaterialTheme.colorScheme.surface) {
                    listOf("OVERVIEW", "INFO").forEachIndexed { i, t -> androidx.compose.material3.Tab(selected = tab == i, onClick = { tab = i }, text = { Text(t) }) }
                }
            }
            if (tab == 0) {
                data.performers.forEach { (t, a) -> item { PeopleSection(t, a, actions) } }
                item {
                    Text("All recordings", Modifier.fillMaxWidth().padding(top = 20.dp), style = MaterialTheme.typography.headlineSmall, fontFamily = FontFamily.Serif, textAlign = TextAlign.Center)
                    RecordingsMenu(data.options, onOptions)
                }
                if (data.options.albums) {
                    if (data.albums.isNotEmpty()) item { AlbumRow(data.albums, { actions.openAlbum(it.id) }, if (wide) 168.dp else 152.dp) }
                } else { val perfs = data.performances.filter { !data.options.libraryOnly || it.inLibrary }
                    items(perfs.size) { i -> RecordingRow(perfs[i], actions, data.id) } }
                if (data.performances.isEmpty() && !data.options.albums) item { Text(if (data.options.complete) "No complete performances" else "No recordings",
                    Modifier.padding(20.dp), color = MaterialTheme.colorScheme.onSurfaceVariant) }
                if (data.more.isNotEmpty()) {
                    item { SectionHeader(data.moreTitle ?: "More") }
                    items(data.more, key = { it.id }) { r ->
                        ListItem(headlineContent = { Text(r.title, maxLines = 2, overflow = TextOverflow.Ellipsis) }, supportingContent = { Text(r.subtitle, maxLines = 1) },
                            leadingContent = { Artwork(r.image, Modifier.size(48.dp), MaterialTheme.shapes.small, fallback = Icons.Rounded.Piano) },
                            modifier = Modifier.clickable { actions.openComposition(r.id) })
                    }
                }
            } else {
                // INFO (comp_info): Parts, sub-parts indented with a bar; then the description and the facts.
                if (data.parts.isNotEmpty()) item {
                    Text("Parts", Modifier.fillMaxWidth().padding(top = 16.dp), style = MaterialTheme.typography.titleMedium, textAlign = TextAlign.Center)
                    data.parts.forEach { p ->
                        val depth = p.takeWhile { it == ' ' }.length / 2
                        Row(Modifier.fillMaxWidth().padding(start = (20 + depth * 16).dp, end = 20.dp, top = 4.dp), verticalAlignment = Alignment.CenterVertically) {
                            if (depth > 0) Text("|  ", color = MaterialTheme.colorScheme.outline)
                            Text(p.trim(), style = MaterialTheme.typography.bodyLarge)
                        }
                    }
                }
                data.description?.let { d -> item {
                    SectionHeader("About")
                    Text(plainText(d), Modifier.padding(horizontal = 20.dp), style = MaterialTheme.typography.bodyMedium)
                } }
                if (data.meta.isNotEmpty()) item {
                    SectionHeader("Composition")
                    Column(Modifier.padding(horizontal = 20.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                        data.meta.forEach { (k, v) -> Row { Text(k, Modifier.width(120.dp), style = MaterialTheme.typography.labelLarge, color = MaterialTheme.colorScheme.onSurfaceVariant); Text(v, style = MaterialTheme.typography.bodyLarge) } }
                    }
                }
            }
        }
    }
}

/** All recordings' label ("Recordings by popularity") and its menu: VIEW, SORT BY (again flips), Only complete performances. */
@Composable
private fun RecordingsMenu(o: codes.noa.arc.ui.model.RecordingOptions, onOptions: (codes.noa.arc.ui.model.RecordingOptions) -> Unit) {
    var open by remember { mutableStateOf(false) }
    Row(Modifier.fillMaxWidth().padding(horizontal = 12.dp), verticalAlignment = Alignment.CenterVertically) {
        // The round library toggle (comp_page2): only recordings in the library.
        androidx.compose.material3.OutlinedIconToggleButton(checked = o.libraryOnly, onCheckedChange = { onOptions(o.copy(libraryOnly = it)) }) {
            Icon(Icons.Rounded.LibraryMusic, if (o.libraryOnly) "In my library only" else "All recordings") }
        Spacer(Modifier.weight(1f))
        Box {
            TextButton(onClick = { open = true }) { Text(o.label); Icon(if (o.ascending) Icons.Rounded.ArrowDropUp else Icons.Rounded.ArrowDropDown, null) }
            DropdownMenu(open, { open = false }) {
                Text("VIEW", Modifier.padding(horizontal = 16.dp, vertical = 6.dp), style = MaterialTheme.typography.labelMedium, color = MaterialTheme.colorScheme.onSurfaceVariant)
                listOf(true to "Albums", false to "Recordings").forEach { (albums, label) ->
                    DropdownMenuItem(text = { Text(label, color = if (o.albums == albums) MaterialTheme.colorScheme.primary else MaterialTheme.colorScheme.onSurface) },
                        leadingIcon = { Icon(if (albums) Icons.Rounded.GridView else Icons.AutoMirrored.Rounded.List, null) },
                        onClick = { open = false; if (o.albums != albums) onOptions(o.copy(albums = albums, sort = "popularity", ascending = false)) })
                }
                Text("SORT BY", Modifier.padding(horizontal = 16.dp, vertical = 6.dp), style = MaterialTheme.typography.labelMedium, color = MaterialTheme.colorScheme.onSurfaceVariant)
                codes.noa.arc.ui.model.RecordingOptions.sorts(o.albums).forEach { (k, label) ->
                    val sel = k == o.sort
                    DropdownMenuItem(text = { Text(label, color = if (sel) MaterialTheme.colorScheme.primary else MaterialTheme.colorScheme.onSurface) },
                        leadingIcon = { if (sel) Icon(if (o.ascending) Icons.Rounded.ArrowDropUp else Icons.Rounded.ArrowDropDown, null) else Spacer(Modifier.size(24.dp)) },
                        onClick = { open = false; onOptions(if (sel) o.copy(ascending = !o.ascending) else o.copy(sort = k, ascending = k == "title")) })
                }
                if (!o.albums) {
                    HorizontalDivider()
                    DropdownMenuItem(text = { Text("Only complete performances") }, trailingIcon = { androidx.compose.material3.Switch(o.complete, null) },
                        onClick = { open = false; onOptions(o.copy(complete = !o.complete)) })
                }
            }
        }
    }
}

/** One recording (comp_page2): title, duration, ⋯; cover; RELEASE DATE, PERFORMED BY, APPEARS ON, COMPOSED BY. A tap plays it. */
@Composable
private fun RecordingRow(p: codes.noa.arc.ui.model.Performance, actions: Actions, compositionId: String) {
    Column(Modifier.fillMaxWidth().clickable { actions.playFrom(p.tracks, 0, "composition", compositionId) }.padding(horizontal = 20.dp, vertical = 12.dp)) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Text(p.title ?: p.album ?: "", Modifier.weight(1f), style = MaterialTheme.typography.titleSmall, maxLines = 2, overflow = TextOverflow.Ellipsis)
            Text(codes.noa.arc.ui.components.formatDuration(p.totalSec), style = MaterialTheme.typography.bodySmall)
            IconButton(onClick = { p.tracks.firstOrNull()?.let(actions.trackMenu) }) { Icon(Icons.Rounded.MoreHoriz, "More") }
        }
        Row(verticalAlignment = Alignment.Top) {
            Artwork(p.image, Modifier.size(48.dp), MaterialTheme.shapes.small)
            Spacer(Modifier.width(12.dp))
            Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
                listOfNotNull("RELEASE DATE" to p.releaseDate, "PERFORMED BY" to p.performers.ifEmpty { null }, "APPEARS ON" to p.album, "COMPOSED BY" to p.composers)
                    .filter { it.second != null }.forEach { (k, v) ->
                        Column { Text(k, style = MaterialTheme.typography.labelSmall, color = MaterialTheme.colorScheme.onSurfaceVariant); Text(v!!, style = MaterialTheme.typography.bodySmall) }
                    }
            }
        }
    }
}

/** Listen Later page data: pending (tracks included) and played items, the header collage. */
data class ListenLaterData(val pending: List<AlbumCard>, val played: List<AlbumCard>, val collage: List<String?>)

/**
 * Listen Later (history_0): collage header with the big serif title; "<N> item(s)" with the bulk ⋯ (Mark all as
 * unplayed / Clear all), rows with their source icon and ⋯; then "<N> played items" with a remove (circled x) per row.
 */
@Composable
fun ListenLaterScreen(data: ListenLaterData?, actions: Actions, onMarkAllUnplayed: () -> Unit = {}, onClearAll: () -> Unit = {}) {
    Column(Modifier.fillMaxSize()) {
        DetailTopBar(actions)
        if (data == null) { Loading(); return@Column }
        Adaptive { w ->
            @Composable fun collage(size: androidx.compose.ui.unit.Dp) = Column(Modifier.size(size)) {
                val c = (data.collage + List(4) { null }).take(4)
                Row(Modifier.weight(1f)) { Artwork(c[0], Modifier.weight(1f), RectangleShape); Artwork(c[1], Modifier.weight(1f), RectangleShape) }
                Row(Modifier.weight(1f)) { Artwork(c[2], Modifier.weight(1f), RectangleShape); Artwork(c[3], Modifier.weight(1f), RectangleShape) }
            }
            val empty = data.pending.isEmpty() && data.played.isEmpty()
            val list: androidx.compose.foundation.lazy.LazyListScope.(Boolean) -> Unit = { header ->
                if (header) item {
                    Row(Modifier.fillMaxWidth().padding(horizontal = 20.dp, vertical = 8.dp).background(MaterialTheme.colorScheme.secondaryContainer, MaterialTheme.shapes.large).padding(12.dp),
                        verticalAlignment = Alignment.CenterVertically) {
                        collage(88.dp)
                        Spacer(Modifier.width(16.dp))
                        Text("Listen Later", style = MaterialTheme.typography.displaySmall, fontFamily = FontFamily.Serif, color = MaterialTheme.colorScheme.onSecondaryContainer)
                    }
                }
                if (empty) item {
                    Icon(Icons.Rounded.MoreTime, null, Modifier.padding(top = 32.dp).size(64.dp).fillMaxWidth(), tint = MaterialTheme.colorScheme.primary)
                    EmptyState("You're all caught up", "Go find more stuff to add to Listen Later.")
                }
                if (data.pending.isNotEmpty()) item {
                    var menu by remember { mutableStateOf(false) }
                    Row(Modifier.fillMaxWidth().padding(start = 20.dp, end = 8.dp, top = 8.dp), verticalAlignment = Alignment.CenterVertically) {
                        Text("${data.pending.size} item${if (data.pending.size == 1) "" else "s"}", style = MaterialTheme.typography.titleSmall, modifier = Modifier.weight(1f))
                        Box {
                            IconButton(onClick = { menu = true }) { Icon(Icons.Rounded.MoreHoriz, "More") }
                            androidx.compose.material3.DropdownMenu(menu, { menu = false }) {
                                androidx.compose.material3.DropdownMenuItem(text = { Text("Mark all as unplayed") }, onClick = { menu = false; onMarkAllUnplayed() })
                                androidx.compose.material3.DropdownMenuItem(text = { Text("Clear all") }, onClick = { menu = false; onClearAll() })
                            }
                        }
                    }
                }
                items(data.pending, key = { "p" + it.kind + it.id }) { a -> LaterRow(a, actions, played = false) }
                if (data.played.isNotEmpty()) item {
                    HorizontalDivider(Modifier.padding(top = 8.dp))
                    Text("${data.played.size} played item${if (data.played.size == 1) "" else "s"}", Modifier.padding(start = 20.dp, top = 12.dp, bottom = 4.dp),
                        style = MaterialTheme.typography.titleSmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
                }
                items(data.played, key = { "d" + it.kind + it.id }) { a -> LaterRow(a, actions, played = true) }
            }
            if (w.twoPane) Row(Modifier.fillMaxSize()) {
                // Expanded: the collage and title as the page's left pane (like an album's art), the items beside it.
                Column(Modifier.width(320.dp).padding(start = 24.dp, end = 8.dp, top = 8.dp)) {
                    Surface(shape = MaterialTheme.shapes.extraLarge, color = MaterialTheme.colorScheme.secondaryContainer, modifier = Modifier.fillMaxWidth()) {
                        Column(Modifier.padding(20.dp)) {
                            Box(Modifier.clip(MaterialTheme.shapes.large)) { collage(248.dp) }
                            Text("Listen Later", Modifier.padding(top = 16.dp), style = MaterialTheme.typography.displaySmall, fontFamily = FontFamily.Serif,
                                color = MaterialTheme.colorScheme.onSecondaryContainer)
                            Text(listOfNotNull("${data.pending.size} item${if (data.pending.size == 1) "" else "s"}",
                                data.played.size.takeIf { it > 0 }?.let { "$it played" }).joinToString(" · "),
                                style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.onSecondaryContainer)
                        }
                    }
                }
                LazyColumn(Modifier.weight(1f).fillMaxHeight(), contentPadding = PaddingValues(bottom = 24.dp)) { list(false) }
            } else LazyColumn(Modifier.fillMaxSize(), contentPadding = PaddingValues(bottom = 24.dp)) { list(true) }
        }
    }
}

@Composable
private fun LaterRow(a: AlbumCard, actions: Actions, played: Boolean) {
    ListItem(headlineContent = { Text(a.title, maxLines = 1, overflow = TextOverflow.Ellipsis) },
        supportingContent = { Row(verticalAlignment = Alignment.CenterVertically) {
            Text(a.subtitle, maxLines = 1, overflow = TextOverflow.Ellipsis, modifier = Modifier.weight(1f, fill = false))
            Spacer(Modifier.width(6.dp)); SourceBadge(a.source, Modifier.size(14.dp))
        } },
        leadingContent = { Artwork(a.image, Modifier.size(56.dp), if (a.kind == "artist") androidx.compose.foundation.shape.CircleShape else MaterialTheme.shapes.small) },
        trailingContent = { Row {
            if (played) IconButton(onClick = { actions.listenLater(a.kind, a.id, false) }) { Icon(Icons.Rounded.HighlightOff, "Remove") }
            if (a.kind == "track") IconButton(onClick = { actions.openTile(a) }) { Icon(Icons.Rounded.MoreHoriz, "More") }
        } },
        modifier = Modifier.clickable { actions.openTile(a) })
}

/** The small source mark on tiles and rows (home tiles' badge): TIDAL / Qobuz text, or the library icon. */
@Composable
fun SourceBadge(source: String?, modifier: Modifier = Modifier) {
    when (source) {
        null -> Unit
        "Local" -> Icon(Icons.Rounded.LibraryMusic, "Library", modifier, tint = MaterialTheme.colorScheme.onSurfaceVariant)
        else -> Text(source.uppercase().take(5), style = MaterialTheme.typography.labelSmall, fontWeight = FontWeight.Bold, color = MaterialTheme.colorScheme.onSurfaceVariant)
    }
}

/**
 * Genre page (genre_0, 20.3): big title with Start radio (genreRadio); Albums in my library (MORE), Artists in my
 * library (MORE), New releases for fans of <GENRE>, Recommended albums, Recommended Artists, Subgenres.
 */
@OptIn(androidx.compose.foundation.layout.ExperimentalLayoutApi::class)
@Composable
fun GenreScreen(data: codes.noa.arc.ui.model.GenreData?, actions: Actions, onMore: (String) -> Unit = {}) {
    Column(Modifier.fillMaxSize()) {
        DetailTopBar(actions)
        if (data == null) { Loading(); return@Column }
        Adaptive { w ->
            LazyColumn(Modifier.fillMaxSize(), contentPadding = PaddingValues(bottom = 24.dp)) {
                item {
                    Column(Modifier.fillMaxWidth().padding(horizontal = 20.dp, vertical = 8.dp)) {
                        Text(data.label, style = MaterialTheme.typography.displayMedium, fontFamily = FontFamily.Serif)
                        androidx.compose.material3.Button(onClick = { actions.startRadio(codes.noa.arc.proto.RadioType.Genre, data.name) }, Modifier.padding(top = 12.dp)) {
                            Icon(Icons.Rounded.Radio, null); Spacer(Modifier.width(8.dp)); Text("Start radio")
                        }
                        data.description?.takeIf { w.twoPane }?.let { Text(plainText(it), Modifier.padding(top = 12.dp), style = MaterialTheme.typography.bodyMedium, maxLines = 4) }
                    }
                }
                val tile = codes.noa.arc.ui.components.tileWidth(w.width)
                if (data.albums.isNotEmpty()) item { SectionHeader("Albums in my library", action = "MORE", onAction = { onMore("album") }); AlbumRow(data.albums, { actions.openAlbum(it.id) }, tile) }
                if (data.artists.isNotEmpty()) item { SectionHeader("Artists in my library", action = "MORE", onAction = { onMore("artist") }); ArtistRow(data.artists) { actions.openArtist(it.id) } }
                if (data.newReleases.isNotEmpty()) item { SectionHeader("New releases for fans of ${data.label.uppercase()}"); AlbumRow(data.newReleases, { actions.openAlbum(it.id) }, tile) }
                if (data.recommended.isNotEmpty()) item { SectionHeader("Recommended albums"); AlbumRow(data.recommended, { actions.openAlbum(it.id) }, tile) }
                if (data.recommendedArtists.isNotEmpty()) item { SectionHeader("Recommended Artists"); ArtistRow(data.recommendedArtists) { actions.openArtist(it.id) } }
                if (data.subGenres.isNotEmpty()) item {
                    SectionHeader("Subgenres")
                    androidx.compose.foundation.layout.FlowRow(Modifier.padding(horizontal = 20.dp), horizontalArrangement = Arrangement.spacedBy(10.dp), verticalArrangement = Arrangement.spacedBy(10.dp)) {
                        data.subGenres.forEach { (n, l) -> androidx.compose.material3.Card(onClick = { actions.openGenre(n) },
                            colors = androidx.compose.material3.CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.tertiaryContainer)) {
                            Text(l, Modifier.padding(horizontal = 18.dp, vertical = 22.dp).width(if (w.twoPane) 160.dp else 132.dp), style = MaterialTheme.typography.titleSmall)
                        } }
                    }
                }
            }
        }
    }
}

/** Folders (My library): favorite folders, then the Core's watched root folders. */
@Composable
fun FolderBrowserScreen(data: FolderRootData?, actions: Actions, showTopBar: Boolean = true) {
    Column(Modifier.fillMaxSize()) {
        if (showTopBar) DetailTopBar(actions, title = "Folders")
        if (data == null) { Loading(); return@Column }
        if (data.roots.isEmpty() && data.favorites.isEmpty()) { EmptyState("Folders", "You don't have any watched folders in your library"); return@Column }
        Adaptive { w ->
            LazyVerticalGrid(GridCells.Adaptive(if (w.twoPane) 340.dp else 600.dp), Modifier.fillMaxSize(), contentPadding = PaddingValues(bottom = 24.dp)) {
                item(span = { GridItemSpan(maxLineSpan) }) { SectionHeader("Favorites") }
                if (data.favorites.isEmpty()) item(span = { GridItemSpan(maxLineSpan) }) {
                    Text("Click the favorite button on a folder to add it to your favorites", Modifier.padding(horizontal = 20.dp, vertical = 4.dp),
                        style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.onSurfaceVariant)
                }
                items(data.favorites, key = { "f" + it.location.locationId + it.location.relativePath }) { FolderRowItem(it, Icons.Rounded.FolderSpecial) { actions.openFolder(it.location) } }
                item(span = { GridItemSpan(maxLineSpan) }) { SectionHeader("Folders") }
                items(data.roots, key = { "r" + it.location.locationId + it.location.relativePath }) { FolderRowItem(it, Icons.Rounded.Folder) { actions.openFolder(it.location) } }
            }
        }
    }
}

@Composable
private fun FolderRowItem(f: FolderRow, icon: ImageVector, onClick: () -> Unit) {
    ListItem(headlineContent = { Text(f.name, maxLines = 1, overflow = TextOverflow.Ellipsis) },
        supportingContent = { if (f.subtitle.isNotEmpty()) Text(f.subtitle, maxLines = 1, overflow = TextOverflow.Ellipsis) },
        leadingContent = { Icon(icon, null, tint = MaterialTheme.colorScheme.primary) },
        trailingContent = { Icon(Icons.Rounded.ChevronRight, null) },
        modifier = Modifier.clickable(onClick = onClick))
}

/** One folder: Play/Shuffle (`/folder/tracks`), subfolders, and its tracks in any of the Core's sort orders. */
@Composable
fun FolderScreen(data: FolderData?, playingId: String?, actions: Actions, initialSort: String = "name", coverArt: Boolean = true) {
    Column(Modifier.fillMaxSize()) {
        DetailTopBar(actions, title = data?.name ?: "")
        if (data == null) { Loading(); return@Column }
        var sort by rememberSaveable(data.location.relativePath) { mutableStateOf(initialSort) }
        var sortOpen by remember { mutableStateOf(false) }
        val tracks = data.tracks(sort)
        Adaptive { w ->
            LazyVerticalGrid(GridCells.Adaptive(if (w.twoPane) 360.dp else 600.dp), Modifier.fillMaxSize(), contentPadding = PaddingValues(bottom = 24.dp)) {
                item(span = { GridItemSpan(maxLineSpan) }) {
                    Column(Modifier.padding(horizontal = 20.dp, vertical = 8.dp)) {
                        if (data.subtitle.isNotEmpty()) Text(data.subtitle, style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.onSurfaceVariant)
                        Spacer(Modifier.height(12.dp))
                        Row(horizontalArrangement = Arrangement.spacedBy(12.dp), verticalAlignment = Alignment.CenterVertically) {
                            Button(onClick = { actions.playFolder(data.location, sort, false) }) { Icon(Icons.Rounded.PlayArrow, null); Spacer(Modifier.width(6.dp)); Text("Play now") }
                            FilledTonalButton(onClick = { actions.playFolder(data.location, sort, true) }) { Icon(Icons.Rounded.Shuffle, null); Spacer(Modifier.width(6.dp)); Text("Shuffle") }
                        }
                    }
                }
                if (data.folders.isNotEmpty()) {
                    item(span = { GridItemSpan(maxLineSpan) }) { SectionHeader("Folders (${data.folders.size})") }
                    items(data.folders, key = { "d" + it.location.relativePath }) { FolderRowItem(it, Icons.Rounded.Folder) { actions.openFolder(it.location) } }
                }
                if (tracks.isNotEmpty()) {
                    item(span = { GridItemSpan(maxLineSpan) }) {
                        Row(Modifier.fillMaxWidth().padding(start = 20.dp, end = 8.dp, top = 16.dp), verticalAlignment = Alignment.CenterVertically) {
                            Text("Tracks", Modifier.weight(1f), style = MaterialTheme.typography.titleLarge, fontWeight = FontWeight.SemiBold)
                            Box {
                                TextButton(onClick = { sortOpen = true }) {
                                    Icon(Icons.AutoMirrored.Rounded.Sort, null, Modifier.size(18.dp)); Spacer(Modifier.width(6.dp)); Text(PageMappers.sortLabel("folder", sort))
                                }
                                DropdownMenu(sortOpen, { sortOpen = false }) {
                                    data.sorts.keys.forEach { k -> DropdownMenuItem(text = { Text(PageMappers.sortLabel("folder", k)) }, onClick = { sort = k; sortOpen = false }) }
                                }
                            }
                        }
                    }
                    items(tracks.size, key = { "t" + tracks[it].id }) { i ->
                        val t = tracks[i]
                        val info = data.fileInfo[t.id]
                        // Settings BROWSING "Folder browser shows cover art".
                        TrackRow(t.copy(subtitle = listOfNotNull(t.subtitle.ifEmpty { null }, info?.ifEmpty { null }).joinToString(" · ")), playing = t.id == playingId,
                            showArt = coverArt, onClick = { actions.play(tracks, i) }, onMore = { actions.trackMenu(t) })
                    }
                }
            }
        }
    }
}

@Composable
fun ErrorBox(message: String, onRetry: () -> Unit) = CenteredBox {
    Column(horizontalAlignment = Alignment.CenterHorizontally) {
        Text(message, style = MaterialTheme.typography.bodyLarge, textAlign = TextAlign.Center, modifier = Modifier.padding(24.dp))
        TextButton(onClick = onRetry) { Text("Try again") }
    }
}

/** The width of one column of track rows that scrolls sideways in a pane of [width]: whole columns, less a peek at the next one when there is one. */
private fun popularColumn(width: androidx.compose.ui.unit.Dp, tracks: Int): androidx.compose.ui.unit.Dp {
    val n = (width / 340.dp).toInt().coerceAtLeast(1)
    return if (tracks <= n * 2) width / n else (width - 32.dp) / n
}
