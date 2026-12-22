package codes.noa.arc.ui.screens

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.LazyListScope
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.rounded.ArrowBack
import androidx.compose.material.icons.rounded.Download
import androidx.compose.material.icons.rounded.ArrowDropDown
import androidx.compose.material.icons.rounded.PlayCircle
import androidx.compose.material.icons.rounded.FavoriteBorder
import androidx.compose.material.icons.rounded.MoreHoriz
import androidx.compose.material.icons.rounded.MoreTime
import androidx.compose.material.icons.rounded.PlayArrow
import androidx.compose.material.icons.rounded.Shuffle
import androidx.compose.material.icons.rounded.Update
import androidx.compose.material3.Button
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.IconToggleButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedIconButton
import androidx.compose.material3.OutlinedIconToggleButton
import androidx.compose.material3.PrimaryTabRow
import androidx.compose.material3.Tab
import androidx.compose.material3.Text
import androidx.compose.material3.TopAppBar
import androidx.compose.material3.TopAppBarDefaults
import androidx.compose.material3.VerticalDivider
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.material.icons.rounded.DownloadDone
import androidx.compose.material.icons.rounded.Downloading
import androidx.compose.material.icons.rounded.LibraryMusic
import androidx.compose.material3.LocalContentColor
import androidx.compose.foundation.clickable
import androidx.compose.foundation.lazy.items
import codes.noa.arc.ui.components.Artwork
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.min
import codes.noa.arc.proto.RadioType
import codes.noa.arc.ui.Actions
import codes.noa.arc.ui.AddTarget
import codes.noa.arc.ui.LocalMarks
import codes.noa.arc.ui.Marks
import codes.noa.arc.ui.TagTarget
import androidx.compose.material.icons.automirrored.rounded.Label
import androidx.compose.material.icons.automirrored.rounded.PlaylistAdd
import androidx.compose.material.icons.rounded.Favorite
import androidx.compose.material.icons.rounded.LibraryAdd
import androidx.compose.material.icons.rounded.LibraryAddCheck
import androidx.compose.material.icons.rounded.Person
import androidx.compose.material.icons.rounded.Radio
import codes.noa.arc.ui.components.Adaptive
import codes.noa.arc.ui.components.AlbumRow
import codes.noa.arc.ui.components.Artwork
import codes.noa.arc.ui.components.Loading
import codes.noa.arc.ui.components.SectionHeader
import codes.noa.arc.ui.components.TrackRow
import codes.noa.arc.ui.components.formatTotal
import codes.noa.arc.ui.model.AlbumData

/** One entry of a top bar's ⋯ menu. */
data class MenuEntry(val label: String, val icon: ImageVector? = null, val run: () -> Unit)

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun DetailTopBar(actions: Actions, title: String = "", menu: List<MenuEntry> = emptyList(), extra: @Composable () -> Unit = {}) {
    var open by remember { mutableStateOf(false) }
    TopAppBar(
        // "OVERLINE\nTitle": ARC's collapsed album bar ("TIN ENGINE | Quiet Window").
        title = {
            val lines = title.split('\n', limit = 2)
            if (lines.size == 2) Column {
                Text(lines[0], maxLines = 1, overflow = TextOverflow.Ellipsis, style = MaterialTheme.typography.labelMedium, color = MaterialTheme.colorScheme.onSurfaceVariant)
                Text(lines[1], maxLines = 1, overflow = TextOverflow.Ellipsis, style = MaterialTheme.typography.titleMedium)
            } else Text(title, maxLines = 1, overflow = TextOverflow.Ellipsis)
        },
        navigationIcon = { IconButton(onClick = actions.back) { Icon(Icons.AutoMirrored.Rounded.ArrowBack, "Back") } },
        actions = {
            extra()
            if (menu.isNotEmpty()) Box {
                IconButton(onClick = { open = true }) { Icon(Icons.Rounded.MoreHoriz, "More") }
                DropdownMenu(open, { open = false }) { menu.forEach { e ->
                    DropdownMenuItem(text = { Text(e.label) }, leadingIcon = e.icon?.let { i -> { Icon(i, null) } }, onClick = { open = false; e.run() })
                } }
            }
        },
        colors = TopAppBarDefaults.topAppBarColors(containerColor = MaterialTheme.colorScheme.surface),
    )
}

/**
 * ARC's collapsed top bar: once the hero has scrolled away (single column; two panes keep the hero in view), the bar
 * shows the page's title, an album's with its artist above ("TIN ENGINE\nQuiet Window").
 */
fun collapsedTitle(state: DetailList, title: String?): String =
    if (title != null && !state.side && state.list.firstVisibleItemIndex > 0) title else ""

/** A detail page's list, and whether its hero is in the [side] pane (the title is on screen then, the bar needs none). */
class DetailList(val list: androidx.compose.foundation.lazy.LazyListState) { var side by mutableStateOf(false) }

@Composable
fun rememberDetailList(startAt: Int = 0): DetailList { val l = androidx.compose.foundation.lazy.rememberLazyListState(startAt); return remember(l) { DetailList(l) } }

/** Listen Later toggle for a top bar (clock with plus; a filled clock once the item is on the list). */
@Composable
fun ListenLaterButton(on: Boolean, onChange: (Boolean) -> Unit) {
    IconToggleButton(checked = on, onCheckedChange = onChange) {
        Icon(if (on) Icons.Rounded.Update else Icons.Rounded.MoreTime, if (on) "Remove from Listen Later" else "Listen Later")
    }
}

/** Hero block shared by album, playlist and composition: cover, title, subtitle, date, Play now pill plus a second action. */
@Composable
private fun HeroText(title: String, subtitle: String, meta: String?, subtitleWithLinks: String?, onArtist: (String) -> Unit, align: TextAlign) {
    Text(title, style = MaterialTheme.typography.headlineMedium, fontWeight = FontWeight.SemiBold, textAlign = align, maxLines = if (align == TextAlign.Start) 3 else Int.MAX_VALUE, overflow = TextOverflow.Ellipsis)
    Spacer(Modifier.height(4.dp))
    // The album's artists: each name opens its artist (ARC's AlbumArtistNameLinks).
    if (subtitleWithLinks != null) Text(codes.noa.arc.ui.components.linkedTokens(subtitleWithLinks, onArtist), style = MaterialTheme.typography.titleMedium,
        color = MaterialTheme.colorScheme.onSurfaceVariant, textAlign = align)
    else if (subtitle.isNotEmpty()) Text(subtitle, style = MaterialTheme.typography.titleMedium, color = MaterialTheme.colorScheme.onSurfaceVariant, textAlign = align)
    meta?.let { Text(it, style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.onSurfaceVariant, textAlign = align) }
}

/** A pane wide and low (beside a list on the main screen): the cover stands beside its title, so the tracks are in view. */
val LocalHeroBeside = androidx.compose.runtime.compositionLocalOf { false }

@Composable
fun Hero(image: String?, title: String, subtitle: String, meta: String?, onPlay: (() -> Unit)?, maxArt: Dp = 280.dp, icon: ImageVector? = null,
         subtitleWithLinks: String? = null, onArtist: (String) -> Unit = {}, secondary: @Composable () -> Unit) {
    val maxArt = heroArt(maxArt)
    val buttons: @Composable () -> Unit = {
        Row(horizontalArrangement = Arrangement.spacedBy(12.dp), verticalAlignment = Alignment.CenterVertically) {
            if (onPlay != null) Button(onClick = onPlay, contentPadding = PaddingValues(horizontal = 28.dp, vertical = 14.dp)) {
                Icon(Icons.Rounded.PlayArrow, null); Spacer(Modifier.width(8.dp)); Text("Play now", style = MaterialTheme.typography.titleMedium)
            }
            secondary()
        }
    }
    if (LocalHeroBeside.current) {
        Row(Modifier.fillMaxWidth().padding(horizontal = codes.noa.arc.ui.components.GUTTER), horizontalArrangement = Arrangement.spacedBy(20.dp), verticalAlignment = Alignment.CenterVertically) {
            if (icon == null) Artwork(image, Modifier.size(176.dp), MaterialTheme.shapes.extraLarge, size = 600) else Artwork(image, Modifier.size(176.dp), MaterialTheme.shapes.extraLarge, size = 600, fallback = icon)
            Column(Modifier.weight(1f)) { HeroText(title, subtitle, meta, subtitleWithLinks, onArtist, TextAlign.Start); Spacer(Modifier.height(16.dp)); buttons() }
        }
        return
    }
    Column(Modifier.fillMaxWidth().padding(horizontal = 24.dp), horizontalAlignment = Alignment.CenterHorizontally) {
        if (icon == null) Artwork(image, Modifier.widthIn(max = maxArt).fillMaxWidth(), MaterialTheme.shapes.extraLarge, size = 600)
        else Artwork(image, Modifier.widthIn(max = maxArt).fillMaxWidth(), MaterialTheme.shapes.extraLarge, size = 600, fallback = icon)
        Spacer(Modifier.height(20.dp))
        HeroText(title, subtitle, meta, subtitleWithLinks, onArtist, TextAlign.Center)
        Spacer(Modifier.height(16.dp))
        buttons()
    }
}

/** Cover art size for a hero: at most [max], and at most about a third of the window height, so on the short cover
 * screen (657 dp at a larger zoom) the title and Play now stay in view under the cover. */
@Composable
fun heroArt(max: Dp): Dp = min(max, (androidx.compose.ui.platform.LocalConfiguration.current.screenHeightDp * 0.36f).dp)

/**
 * Detail page layout. Compact (the cover screen): one scrolling column, hero then content. Two-pane (the unfolded main
 * screen): the hero stays in a side pane and the content scrolls next to it, so nothing is a stretched phone column.
 */
@Composable
fun DetailLayout(hero: @Composable (wide: Boolean) -> Unit, startAt: Int = 0, state: DetailList? = null,
                 content: LazyListScope.(wide: Boolean) -> Unit) {
    val detail = state ?: rememberDetailList(startAt)
    Adaptive { w ->
        androidx.compose.runtime.SideEffect { detail.side = w.twoPane }
        val beside = !w.twoPane && w.width >= 500.dp && w.height < w.width * 1.4f
        // The content is the same list in both shapes and counts the same items (the hero, or nothing in its place), so an
        // unfold keeps the scroll position.
        Row(Modifier.fillMaxSize()) {
            if (w.twoPane) {
                LazyColumn(Modifier.width(min(380.dp, w.width * 0.4f)).fillMaxHeight(), contentPadding = PaddingValues(top = 8.dp, bottom = 24.dp)) {
                    item { hero(true) }
                }
                VerticalDivider(color = MaterialTheme.colorScheme.outlineVariant.copy(alpha = 0.5f))
            }
            LazyColumn(Modifier.weight(1f).fillMaxHeight(), state = detail.list, contentPadding = PaddingValues(bottom = 24.dp)) {
                item(key = "hero", contentType = w.twoPane) { if (w.twoPane) Spacer(Modifier.fillMaxWidth().height(1.dp)) else androidx.compose.runtime.CompositionLocalProvider(LocalHeroBeside provides beside) { Column { hero(false) } } }
                content(w.twoPane)
            }
        }
    }
}

@OptIn(androidx.compose.foundation.layout.ExperimentalLayoutApi::class)
@Composable
fun AlbumScreen(data: AlbumData?, playingId: String?, actions: Actions, initialTab: Int = 0, listenLater: Boolean = false, startAtTabs: Boolean = false) {
    Column(Modifier.fillMaxSize()) {
        var ll by remember(data?.album?.id, listenLater) { mutableStateOf(listenLater) }
        val marks = LocalMarks.current
        val list = rememberDetailList(if (startAtTabs) 1 else 0)
        DetailTopBar(actions, title = collapsedTitle(list, data?.let { it.album.subtitle.uppercase() + "\n" + it.album.title })) {
            if (data != null) {
                // Download (16.4): the icon shows the state; library albums only (streaming albums are never download-supported).
                val dl = actions.downloadStatus("album", data.album.id)
                // A tap downloads; once queued or done, the ⋯ sheet removes it (no one-tap delete).
                // Downloaded: the icon's own sheet (dl_icon: "<title> | OPUS · 6 MB · Balanced", Remove from downloads, View all downloads).
                if (data.album.source == "Local") IconButton(onClick = {
                    when (dl) { null -> actions.download("album", data.album.id, data.album.title, data.album.subtitle, data.album.image)
                        "completed" -> actions.downloadInfo("album", data.album.id, data.album.title); else -> actions.albumMenu(data.album, data.tracks) }
                }) { Icon(when (dl) { null -> Icons.Rounded.Download; "completed" -> Icons.Rounded.DownloadDone; else -> Icons.Rounded.Downloading },
                    when (dl) { null -> "Download"; "completed" -> "Remove from downloads"; else -> "Downloading" }, tint = if (dl == "completed") MaterialTheme.colorScheme.primary else LocalContentColor.current) }
                ListenLaterButton(ll) { ll = it; actions.listenLater("album", data.album.id, it) }
                IconButton(onClick = { actions.albumMenu(data.album, data.tracks) }) { Icon(Icons.Rounded.MoreHoriz, "More") }
            }
        }
        if (data == null) { Loading(); return@Column }
        var tab by rememberSaveable { mutableIntStateOf(initialTab) }
        // VERSIONS only when there is another version (album_0: TRACKS / INFO / CREDITS).
        val tabs = listOf("TRACKS", "INFO", "CREDITS") + if (data.versions.any { it.albumId != data.album.id }) listOf("VERSIONS") else emptyList()
        if (tab >= tabs.size) tab = 0
        var disc by rememberSaveable(data.album.id) { mutableStateOf<Int?>(null) }
        var discoTab by rememberSaveable(data.album.id) { mutableIntStateOf(0) }
        DetailLayout(startAt = if (startAtTabs) 1 else 0, state = list,
            hero = { wide ->
                Hero(data.album.image, data.album.title, data.album.subtitle, data.releaseDate, onPlay = { actions.playFrom(data.tracks, 0, "album", data.album.id) }, maxArt = if (wide) 300.dp else 280.dp,
                    subtitleWithLinks = data.artistWithLinks, onArtist = actions.openArtist) {
                    val a = data.album
                    if (marks.canFavorite("album", a.id, a.source)) FavoriteButton(marks.isFavorite("album", a.id)) { actions.favorite("album", a.id, it) }
                }
                if (!wide) Spacer(Modifier.height(16.dp))
            },
        ) { wide ->
            // ARC keeps the tabs under the top bar while the page scrolls.
            stickyHeader(key = "tabs") {
                PrimaryTabRow(selectedTabIndex = tab, containerColor = MaterialTheme.colorScheme.surface) {
                    tabs.forEachIndexed { i, t -> Tab(selected = tab == i, onClick = { tab = i }, text = { Text(t) }) }
                }
            }
            when (tab) {
                0 -> {
                    val discs = data.tracks.mapNotNull { it.mediaNumber }.distinct()
                    val multiDisc = discs.size > 1
                    val shown = if (disc == null) data.tracks else data.tracks.filter { it.mediaNumber == disc }
                    // "All discs" (album_0): a disc filter on multi-disc albums.
                    if (multiDisc) item {
                        var open by remember { mutableStateOf(false) }
                        Box(Modifier.padding(start = 8.dp, top = 4.dp)) {
                            androidx.compose.material3.TextButton(onClick = { open = true }) {
                                Text(disc?.let { data.discTitles[it] ?: "Disc $it" } ?: "All discs"); Icon(Icons.Rounded.ArrowDropDown, null) }
                            DropdownMenu(open, { open = false }) {
                                DropdownMenuItem(text = { Text("All discs") }, onClick = { disc = null; open = false })
                                discs.forEach { d -> DropdownMenuItem(text = { Text(data.discTitles[d] ?: "Disc $d") }, onClick = { disc = d; open = false }) }
                            }
                        }
                    }
                    data.alsoPerformedBy?.let { who -> item {
                        // ARC's ArtistsCollaborationLinks: each name opens its artist.
                        val names = codes.noa.arc.ui.components.linkedNames(who, data.alsoLinks, actions.openArtist)
                        Text(androidx.compose.ui.text.buildAnnotatedString { append("All tracks also performed by "); append(names) },
                            Modifier.padding(horizontal = 20.dp, vertical = 8.dp), style = MaterialTheme.typography.bodySmall,
                            color = MaterialTheme.colorScheme.onSurfaceVariant)
                    } }
                    itemsIndexed(shown, key = { _, t -> t.id }) { i, t -> Column(Modifier.animateItem()) {
                        if (multiDisc && (i == 0 || shown[i - 1].mediaNumber != t.mediaNumber)) {
                            // "Disc 2 | 14 tracks, 55 min" with a play button for the disc.
                            val of = data.tracks.filter { it.mediaNumber == t.mediaNumber }
                            Row(Modifier.fillMaxWidth().padding(start = 8.dp, end = 20.dp, top = 12.dp), verticalAlignment = Alignment.CenterVertically) {
                                IconButton(onClick = { actions.playFrom(of, 0, "album", data.album.id) }) { Icon(Icons.Rounded.PlayCircle, "Play disc", tint = MaterialTheme.colorScheme.primary) }
                                Text(data.discTitles[t.mediaNumber] ?: "Disc ${t.mediaNumber}", Modifier.weight(1f), style = MaterialTheme.typography.titleMedium)
                                Text("${of.size} tracks, ${Math.round(of.sumOf { it.lengthSec ?: 0.0 } / 60)} min", style = MaterialTheme.typography.titleSmall)
                            }
                        }
                        TrackRow(t, playing = t.id == playingId, onClick = { actions.playFrom(shown, i, "album", data.album.id) }, onMore = { actions.trackMenuIn(t, codes.noa.arc.ui.TrackContext.Album) })
                    } }
                    item {
                        Text("${codes.noa.arc.ui.components.tracksCount(data.tracks.size)} · ${formatTotal(data.totalSec)}", Modifier.padding(20.dp),
                            style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
                        // The artist's block (dl_album): NAME, Selected discography / My library.
                        if (data.discography.isNotEmpty() || data.discographyInLibrary.isNotEmpty()) {
                            Text(data.album.subtitle.uppercase(), Modifier.padding(start = 20.dp, top = 8.dp), style = MaterialTheme.typography.labelLarge,
                                color = MaterialTheme.colorScheme.onSurfaceVariant)
                            PrimaryTabRow(selectedTabIndex = discoTab, containerColor = MaterialTheme.colorScheme.surface) {
                                listOf("Selected discography", "My library").forEachIndexed { i, t -> Tab(selected = discoTab == i, onClick = { discoTab = i }, text = { Text(t) }) }
                            }
                            val list = if (discoTab == 0) data.discography else data.discographyInLibrary
                            if (list.isEmpty()) Text("Nothing here", Modifier.padding(20.dp), color = MaterialTheme.colorScheme.onSurfaceVariant)
                            else AlbumRow(list, { actions.openAlbum(it.id) }, if (wide) 168.dp else 152.dp)
                        }
                        // ARC (r4_album_*): Similar artists with "If you like ...", then Credited on "<title>".
                        if (data.similar.isNotEmpty()) { SectionHeader("Similar artists"); SimilarArtistsGrid(data.similar, data.similarLike, wide) { actions.openArtist(it.id) } }
                        if (data.creditedOn.isNotEmpty()) {
                            SectionHeader("Credited on \"${data.album.title}\"")
                            androidx.compose.foundation.lazy.LazyRow(contentPadding = PaddingValues(horizontal = 20.dp), horizontalArrangement = Arrangement.spacedBy(16.dp)) {
                                items(data.creditedOn.size) { i -> val (a, role) = data.creditedOn[i]
                                    Column(Modifier.width(140.dp).clickable { actions.openArtist(a.id) }, horizontalAlignment = Alignment.CenterHorizontally) {
                                        codes.noa.arc.ui.components.Portrait(a.image, Modifier.fillMaxWidth(), a.name)
                                        Spacer(Modifier.height(8.dp))
                                        Text(a.name, style = MaterialTheme.typography.titleSmall, maxLines = 1, overflow = TextOverflow.Ellipsis)
                                        if (role.isNotEmpty()) Text(role, style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
                                    }
                                }
                            }
                        }
                        data.more.forEach { (title, albums) -> SectionHeader(title); AlbumRow(albums, { actions.openAlbum(it.id) }, if (wide) 168.dp else 152.dp) }
                    }
                }
                1 -> item {
                    Column(Modifier.padding(20.dp), verticalArrangement = Arrangement.spacedBy(12.dp)) {
                        // Genre chips (tap: the genre page) and the stats line (20.2).
                        if (data.genres.isNotEmpty()) androidx.compose.foundation.layout.FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                            data.genres.forEach { (name, label) -> androidx.compose.material3.SuggestionChip(onClick = { actions.openGenre(name) }, label = { Text(label.uppercase()) }) }
                        }
                        if (data.stats.isNotEmpty() || data.dynamicRange != null) Text((data.stats.take(3) + listOfNotNull(data.dynamicRange?.let { "DR $it" }) + data.stats.drop(3)).joinToString("  |  "),
                            style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.onSurfaceVariant)
                        data.review?.let { Text(it.replace(Regex("\\[[^\\]]*\\]"), ""), style = MaterialTheme.typography.bodyLarge) }
                        data.info.forEach { (k, v) ->
                            Column { Text(k, style = MaterialTheme.typography.labelMedium, color = MaterialTheme.colorScheme.onSurfaceVariant); Text(v, style = MaterialTheme.typography.bodyLarge) }
                        }
                    }
                }
                3 -> {
                    val groups = data.versions.groupBy { it.group }
                    val lib = groups["library"].orEmpty()
                    item {
                        Row(Modifier.padding(start = 20.dp, top = 16.dp, bottom = 4.dp), verticalAlignment = Alignment.CenterVertically) {
                            Icon(Icons.Rounded.LibraryMusic, null, Modifier.size(20.dp)); Spacer(Modifier.width(8.dp))
                            Text("${lib.size} library version${if (lib.size == 1) "" else "s"}", style = MaterialTheme.typography.titleMedium)
                        }
                        if (data.versions.isEmpty()) Text("No other versions", Modifier.padding(20.dp), color = MaterialTheme.colorScheme.onSurfaceVariant)
                    }
                    listOf("library" to null, "other" to "Other versions", "streaming" to "Streaming").forEach { (g, title) ->
                        val rows = groups[g].orEmpty()
                        if (rows.isNotEmpty() && title != null) item { Text(title, Modifier.padding(start = 20.dp, top = 16.dp), style = MaterialTheme.typography.titleSmall) }
                        items(rows, key = { "$g:${it.albumId}" }) { v ->
                            if (v.albumId == data.album.id) Text("Currently viewing", Modifier.padding(start = 20.dp, top = 8.dp), style = MaterialTheme.typography.labelMedium, color = MaterialTheme.colorScheme.primary)
                            val dl = actions.downloadStatus("album", v.albumId)
                            androidx.compose.material3.ListItem(headlineContent = { Text(listOfNotNull(v.title, v.version).joinToString(" · "), maxLines = 1) },
                                supportingContent = { Text(listOf(v.artist, v.formats, v.source).filter { it.isNotEmpty() }.joinToString(" · "), maxLines = 1) },
                                leadingContent = { Artwork(v.image, Modifier.size(52.dp), MaterialTheme.shapes.small) },
                                trailingContent = { if (v.source == "Local") IconButton(onClick = { if (dl == null) actions.download("album", v.albumId, v.title, v.artist, v.image) else actions.removeDownload("album", v.albumId) }) {
                                    Icon(if (dl == "completed") Icons.Rounded.DownloadDone else Icons.Rounded.Download, "Download") } },
                                modifier = Modifier.clickable { if (v.albumId != data.album.id) actions.openAlbum(v.albumId) })
                        }
                    }
                }
                else -> itemsIndexed(data.credits) { _, c ->
                    // ARC's ArtistCreditTile: a credited artist opens its page.
                    Column(Modifier.fillMaxWidth().then(c.artistId?.let { id -> Modifier.clickable { actions.openArtist(id) } } ?: Modifier)
                        .padding(horizontal = 20.dp, vertical = 10.dp)) {
                        Text(c.name, style = MaterialTheme.typography.titleMedium)
                        Text(c.roles, style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
                    }
                }
            }
        }
    }
}

/** The hero heart: outlined, filled once the object is a favorite. */
@Composable
fun FavoriteButton(on: Boolean, onChange: (Boolean) -> Unit) {
    OutlinedIconToggleButton(checked = on, onCheckedChange = onChange, modifier = Modifier.size(52.dp),
        colors = androidx.compose.material3.IconButtonDefaults.outlinedIconToggleButtonColors(
            checkedContainerColor = MaterialTheme.colorScheme.secondaryContainer, checkedContentColor = MaterialTheme.colorScheme.primary),
        border = androidx.compose.foundation.BorderStroke(1.dp, MaterialTheme.colorScheme.outline)) {
        Icon(if (on) Icons.Rounded.Favorite else Icons.Rounded.FavoriteBorder, if (on) "Remove from favorites" else "Favorite")
    }
}

/** ARC's album menu (`AlbumMenu.show`) minus play actions and downloads: radio, library, favorite, playlist, tag, artists. */
fun albumMenu(a: codes.noa.arc.ui.model.AlbumCard, trackIds: List<String>, marks: Marks, actions: Actions): List<MenuEntry> {
    val fav = marks.isFavorite("album", a.id)
    return listOfNotNull(
        MenuEntry("Start radio", Icons.Rounded.Radio) { actions.startRadio(RadioType.Album, a.id) },
        if (marks.canAddToLibrary("album", a.id, a.source)) MenuEntry("Add to library", Icons.Rounded.LibraryAdd) { actions.library("album", a.id, listOf(a.source, a.contentSource), true) }
        else if (marks.canRemoveFromLibrary("album", a.id, a.source, a.contentSource)) MenuEntry("Remove from library", Icons.Rounded.LibraryAddCheck) { actions.library("album", a.id, listOf(a.source, a.contentSource), false) } else null,
        if (marks.canFavorite("album", a.id, a.source)) MenuEntry(if (fav) "Remove from favorites" else "Favorite", if (fav) Icons.Rounded.Favorite else Icons.Rounded.FavoriteBorder) {
            actions.favorite("album", a.id, !fav) } else null,
        MenuEntry("Add to playlist...", Icons.AutoMirrored.Rounded.PlaylistAdd) { actions.addToPlaylist(AddTarget(a.title) { trackIds }) },
        MenuEntry("Add to tag...", Icons.AutoMirrored.Rounded.Label) { actions.addToTag(TagTarget(a.title, "album", a.id)) },
    ) + a.artists.map { r -> MenuEntry("Go to ${r.name}", Icons.Rounded.Person) { actions.openArtist(r.id) } }
}

@Composable
fun ShuffleButton(onClick: () -> Unit) {
    OutlinedIconButton(onClick = onClick, Modifier.size(52.dp)) { Icon(Icons.Rounded.Shuffle, "Shuffle") }
}

@Composable
fun CenteredBox(content: @Composable () -> Unit) = Box(Modifier.fillMaxSize(), contentAlignment = Alignment.Center) { content() }
