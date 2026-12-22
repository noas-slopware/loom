package codes.noa.arc.ui.screens

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.aspectRatio
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.grid.GridCells
import androidx.compose.foundation.lazy.grid.GridItemSpan
import androidx.compose.foundation.lazy.grid.LazyVerticalGrid
import androidx.compose.foundation.lazy.grid.rememberLazyGridState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.rounded.ArrowBack
import androidx.compose.material.icons.automirrored.rounded.Label
import androidx.compose.material.icons.automirrored.rounded.QueueMusic
import androidx.compose.material.icons.rounded.Album
import androidx.compose.material.icons.rounded.ArrowDownward
import androidx.compose.material.icons.rounded.ArrowUpward
import androidx.compose.material.icons.rounded.Close
import androidx.compose.material.icons.rounded.Casino
import androidx.compose.material3.PlainTooltip
import androidx.compose.material.icons.rounded.Download
import androidx.compose.material.icons.rounded.DownloadDone
import androidx.compose.material.icons.rounded.Favorite
import androidx.compose.material.icons.rounded.FavoriteBorder
import androidx.compose.material.icons.rounded.FilterList
import androidx.compose.material.icons.rounded.Folder
import androidx.compose.material.icons.rounded.MoreHoriz
import androidx.compose.material.icons.rounded.Piano
import androidx.compose.material.icons.rounded.Search
import androidx.compose.material.icons.rounded.SearchOff
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.FilledTonalButton
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.IconToggleButton
import androidx.compose.material3.ListItem
import androidx.compose.material3.ListItemDefaults
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Surface
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TopAppBar
import androidx.compose.material3.TopAppBarDefaults
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.runtime.snapshotFlow
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.RectangleShape
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import codes.noa.arc.ui.Actions
import codes.noa.arc.ui.components.Adaptive
import codes.noa.arc.ui.components.Artwork
import codes.noa.arc.ui.components.EmptyState
import codes.noa.arc.ui.components.Loading
import codes.noa.arc.ui.model.BrowserPage
import codes.noa.arc.ui.model.BrowserPrefs
import codes.noa.arc.ui.model.BrowserRow
import codes.noa.arc.ui.model.BrowserSorts
import codes.noa.arc.ui.model.initials
import kotlinx.coroutines.flow.distinctUntilChanged

/** What a library browser shows: the page, the chosen sort and filters, the rows drawn so far. */
data class BrowserUi(
    val title: String, val kind: String, val page: BrowserPage?, val prefs: BrowserPrefs,
    val rows: Map<String, BrowserRow> = emptyMap(),
    val favorites: Boolean = false, val tags: Int = 0, val downloaded: Boolean = false, val focusCount: Int = 0,
    val text: String = "", val seed: Long = 0,
    /** ARC's one-time "New random sort" tip (shown once, then never again). */
    val randomTip: Boolean = false,
    /** Offline (18.2): Focus is disabled and the download filter is on. */
    val offline: Boolean = false,
    /** The ids in order when the caller has them already (remembered across row loads); else computed here. */
    val shownIds: List<String>? = null,
) {
    val ids: List<String> by lazy { shownIds ?: page?.ids(prefs, seed, text) ?: emptyList() }
    val filtering get() = favorites || tags > 0 || downloaded || focusCount > 0 || text.isNotBlank() || offline
}

/** The browser's callbacks; a null one hides its control (ARC has no ⋯ on Artists, Composers and Compositions). */
data class BrowserCallbacks(
    val onPrefs: (BrowserPrefs) -> Unit = {},
    val onFavorites: ((Boolean) -> Unit)? = null,
    val onTags: (() -> Unit)? = null,
    val onDownloaded: ((Boolean) -> Unit)? = null,
    val onFocus: (() -> Unit)? = null,
    val onText: (String) -> Unit = {},
    /** Ids on screen and just past it: their rows are drawn from the objects. */
    val onVisible: (List<String>) -> Unit = {},
    val onRowMenu: (BrowserRow) -> Unit = {},
    val onHeaderMenu: (() -> Unit)? = null,
    val onFolder: (BrowserRow) -> Unit = {},
    val onDismissTip: () -> Unit = {},
    val onReset: () -> Unit = {},
)

/** Browser rows open their object: albums, artists and composers (artist pages), compositions, playlists; tracks play. */
private fun openRow(ui: BrowserUi, r: BrowserRow, actions: Actions) = when (ui.kind) {
    "album" -> actions.openAlbum(r.id); "artist", "composer" -> actions.openArtist(r.id); "playlists" -> actions.openPlaylist(r.id)
    "composition" -> actions.openComposition(r.id)
    "track" -> r.track?.let { actions.play(listOf(it), 0) } ?: Unit
    else -> {}
}

/**
 * A My library browser (arc-ux.md round 3): title bar with search (text filter) and ⋯ (Albums, Tracks, Playlists);
 * Focus, the heart, tag and download toggles; the sort label with its direction and the SORT BY menu (Classical only
 * on Composers and Compositions); rows with ⋯. Rows not drawn yet show a placeholder until their objects arrive.
 */
@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun BrowserScreen(ui: BrowserUi, actions: Actions, showBack: Boolean = true, cb: BrowserCallbacks = BrowserCallbacks(), pickedId: String? = null) {
    var searching by remember(ui.kind) { mutableStateOf(ui.text.isNotEmpty()) }
    // Opened by its button the filter takes the keyboard at once; coming back to a filtered list doesn't.
    var typeNow by remember(ui.kind) { mutableStateOf(false) }
    val filterField = remember { androidx.compose.ui.focus.FocusRequester() }
    androidx.compose.runtime.LaunchedEffect(typeNow) { if (typeNow) { filterField.requestFocus(); typeNow = false } }
    Column(Modifier.fillMaxSize()) {
        TopAppBar(
            title = { Text(ui.title, style = MaterialTheme.typography.headlineSmall) },
            navigationIcon = { if (showBack) IconButton(onClick = actions.back) { Icon(Icons.AutoMirrored.Rounded.ArrowBack, "Back") } },
            actions = {
                IconButton(onClick = { searching = !searching; typeNow = searching; if (!searching) cb.onText("") }) { Icon(if (searching) Icons.Rounded.SearchOff else Icons.Rounded.Search, "Search") }
                cb.onHeaderMenu?.let { m -> IconButton(onClick = m) { Icon(Icons.Rounded.MoreHoriz, "More") } }
            },
            colors = TopAppBarDefaults.topAppBarColors(containerColor = MaterialTheme.colorScheme.surface),
        )
        if (searching) OutlinedTextField(ui.text, cb.onText, Modifier.focusRequester(filterField).fillMaxWidth().padding(horizontal = 16.dp, vertical = 4.dp), singleLine = true,
            placeholder = { Text("Filter ${ui.title.lowercase()}") }, leadingIcon = { Icon(Icons.Rounded.Search, null) },
            trailingIcon = { if (ui.text.isNotEmpty()) IconButton(onClick = { cb.onText("") }) { Icon(Icons.Rounded.Close, "Clear") } }, shape = MaterialTheme.shapes.extraLarge)
        FilterBar(ui, cb)
        val page = ui.page
        if (page == null) { Loading(); return@Column }
        val ids = ui.ids
        if (ui.prefs.sort == BrowserSorts.RANDOM && ui.randomTip) RandomTip(cb.onDismissTip)
        if (ids.isEmpty() && page.folders.isEmpty()) {
            when {
                ui.filtering -> EmptyState("No matches", when (ui.kind) { "album" -> "No albums match the selected filters"; "track" -> "No tracks match the selected filters"
                    "artist" -> "No artists match the selected filters"; "composer" -> "No composers match the selected filters"; "composition" -> "No compositions match the selected filters"
                    else -> "Nothing matches the selected filters" }) { FilledTonalButton(onClick = cb.onReset) { Text("Reset") } }
                ui.kind == "playlists" -> EmptyState("Playlists", "You haven't created any playlists yet")
                else -> EmptyState("Nothing here", when (ui.kind) {
                    "album" -> "You haven't added any albums to your library"; "artist" -> "You haven't added any artists to your library"
                    "composer" -> "You haven't added any composers to your library"; "composition" -> "You haven't added any compositions to your library"
                    "track" -> "You haven't added any tracks to your library"; else -> "This part of your library is empty."
                })
            }
            return@Column
        }
        val round = ui.kind == "artist" || ui.kind == "composer"
        Adaptive { w ->
            val grid = w.width >= 500.dp && ui.kind in setOf("album", "artist", "composer")
            val state = rememberLazyGridState()
            // Randomize again: the grid stays where it is and the tiles move to their new places in view.
            codes.noa.arc.ui.components.KeepIndexOnReorder(state, ui.seed)
            // Draw rows from the objects for what is on screen (and a window past it), as ARC does.
            LaunchedEffect(ids, state) {
                snapshotFlow { state.layoutInfo.visibleItemsInfo.mapNotNull { it.key as? String } }.distinctUntilChanged().collect { vis ->
                    val first = vis.firstOrNull()?.let { ids.indexOf(it) }?.takeIf { it >= 0 } ?: 0
                    cb.onVisible(ids.subList(first, (first + vis.size + 40).coerceAtMost(ids.size)))
                }
            }
            LazyVerticalGrid(if (grid) GridCells.Fixed(codes.noa.arc.ui.components.tileColumns(w.width)) else GridCells.Adaptive(if (w.twoPane) 340.dp else 600.dp), Modifier.fillMaxSize(), state,
                contentPadding = if (grid) PaddingValues(20.dp) else PaddingValues(bottom = 24.dp),
                horizontalArrangement = if (grid) Arrangement.spacedBy(16.dp) else Arrangement.Start,
                verticalArrangement = if (grid) Arrangement.spacedBy(20.dp) else Arrangement.Top) {
                if (page.folders.isNotEmpty()) item(span = { GridItemSpan(maxLineSpan) }, key = "folders") {
                    Row(Modifier.fillMaxWidth().padding(horizontal = 12.dp, vertical = 8.dp), horizontalArrangement = Arrangement.spacedBy(12.dp)) {
                        page.folders.forEach { f -> FolderTile(f) { cb.onFolder(f) } }
                    }
                }
                items(ids.size, key = { ids[it] }) { i ->
                    val id = ids[i]
                    val r = ui.rows[id] ?: page.rows[id]
                    // Items move to their new places when the order changes (a new random order, another sort).
                    Box(Modifier.animateItem()) {
                        if (grid) GridTile(r, round, ui.kind, { r?.let { openRow(ui, it, actions) } }) { r?.let(cb.onRowMenu) }
                        else BrowserListRow(r, round, ui.kind, id == pickedId, { r?.let { openRow(ui, it, actions) } }) { r?.let(cb.onRowMenu) }
                    }
                }
            }
        }
    }
}

@Composable
private fun FilterBar(ui: BrowserUi, cb: BrowserCallbacks) {
    val filters: @Composable androidx.compose.foundation.layout.RowScope.() -> Unit = {
        cb.onFocus?.let { f ->
            if (ui.focusCount > 0) FilledTonalButton(onClick = f, enabled = !ui.offline) { Icon(Icons.Rounded.FilterList, null); Spacer(Modifier.width(6.dp)); Text("Focus (${ui.focusCount})") }
            else OutlinedButton(onClick = f, enabled = !ui.offline) { Icon(Icons.Rounded.FilterList, null); Spacer(Modifier.width(6.dp)); Text("Focus") }
        }
        cb.onFavorites?.let { set -> IconToggleButton(ui.favorites, set, enabled = !ui.offline) {
            Icon(if (ui.favorites) Icons.Rounded.Favorite else Icons.Rounded.FavoriteBorder, if (ui.favorites) "Favorites only" else "Favorites", tint = if (ui.favorites) MaterialTheme.colorScheme.primary else MaterialTheme.colorScheme.onSurfaceVariant) } }
        cb.onTags?.let { open -> IconButton(onClick = open, enabled = !ui.offline) {
            Icon(Icons.AutoMirrored.Rounded.Label, if (ui.tags > 0) "Tags (${ui.tags})" else "Tags", tint = if (ui.tags > 0) MaterialTheme.colorScheme.primary else MaterialTheme.colorScheme.onSurfaceVariant) } }
        cb.onDownloaded?.let { set -> IconToggleButton(ui.downloaded, set, enabled = !ui.offline) {
            Icon(if (ui.downloaded) Icons.Rounded.DownloadDone else Icons.Rounded.Download, if (ui.downloaded) "Downloaded only" else "Downloaded", tint = if (ui.downloaded) MaterialTheme.colorScheme.primary else MaterialTheme.colorScheme.onSurfaceVariant) } }
    }
    val sort: @Composable androidx.compose.foundation.layout.RowScope.() -> Unit = {
        // Loom extra: the count next to the sort.
        // Weighted, so it is measured after the buttons and gives way on a narrow screen (the dice never gets squeezed).
        ui.page?.let { Text("${ui.ids.size} · ", Modifier.weight(1f, fill = false), style = MaterialTheme.typography.bodyMedium,
            color = MaterialTheme.colorScheme.onSurfaceVariant, maxLines = 1, softWrap = false, overflow = androidx.compose.ui.text.style.TextOverflow.Ellipsis) }
        SortMenu(ui.kind, ui.prefs, cb.onPrefs)
        // Random has no direction: Loom (Roon's update_random_seed) puts "Randomize again" next to it, a new order each tap.
        if (ui.prefs.sort == BrowserSorts.RANDOM) RandomizeAgain { cb.onPrefs(ui.prefs) }
    }
    // Where both don't fit (the list half beside a page, a large font) the count and sort go under the filters.
    @OptIn(androidx.compose.foundation.layout.ExperimentalLayoutApi::class)
    androidx.compose.foundation.layout.FlowRow(Modifier.fillMaxWidth().padding(horizontal = 12.dp), horizontalArrangement = Arrangement.SpaceBetween, itemVerticalAlignment = Alignment.CenterVertically) {
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(2.dp), content = filters)
        Row(Modifier.padding(start = 8.dp), verticalAlignment = Alignment.CenterVertically, content = sort)
    }
}

/** The dice next to the Random sort: a new random order (the same sort chosen again reseeds it). */
@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun RandomizeAgain(onClick: () -> Unit) {
    androidx.compose.material3.TooltipBox(androidx.compose.material3.TooltipDefaults.rememberTooltipPositionProvider(androidx.compose.material3.TooltipAnchorPosition.Above),
        tooltip = { PlainTooltip { Text("Randomize again") } }, state = androidx.compose.material3.rememberTooltipState()) {
        IconButton(onClick = onClick) { Icon(Icons.Rounded.Casino, "Randomize again") }
    }
}

/** The sort label with its arrow and ARC's SORT BY menu; choosing the current sort again flips it; Classical only below. */
@Composable
fun SortMenu(kind: String, prefs: BrowserPrefs, onPrefs: (BrowserPrefs) -> Unit) {
    var open by remember { mutableStateOf(false) }
    val opts = BrowserSorts.options(kind)
    val cur = opts.firstOrNull { it.key == prefs.sort } ?: opts.firstOrNull() ?: return
    Box {
        TextButton(onClick = { open = true }) {
            Text(cur.label, maxLines = 1, overflow = TextOverflow.Ellipsis, style = MaterialTheme.typography.labelLarge)
            if (cur.key != BrowserSorts.RANDOM) Icon(if (prefs.isAscending(kind)) Icons.Rounded.ArrowUpward else Icons.Rounded.ArrowDownward, null, Modifier.size(16.dp))
        }
        DropdownMenu(open, { open = false }) {
            Text("SORT BY", Modifier.padding(horizontal = 16.dp, vertical = 8.dp), style = MaterialTheme.typography.labelMedium, color = MaterialTheme.colorScheme.onSurfaceVariant)
            opts.forEach { o ->
                val sel = o.key == prefs.sort
                DropdownMenuItem(text = { Text(o.label, color = if (sel) MaterialTheme.colorScheme.primary else MaterialTheme.colorScheme.onSurface) },
                    leadingIcon = { if (sel && o.key != BrowserSorts.RANDOM) Icon(if (prefs.isAscending(kind)) Icons.Rounded.ArrowUpward else Icons.Rounded.ArrowDownward, null, tint = MaterialTheme.colorScheme.primary)
                        else Spacer(Modifier.size(24.dp)) },
                    onClick = { open = false; onPrefs(if (sel && o.key != BrowserSorts.RANDOM) prefs.copy(flipped = !prefs.flipped) else prefs.copy(sort = o.key, flipped = false)) })
            }
            if (BrowserSorts.hasClassicalOnly(kind)) {
                HorizontalDivider()
                DropdownMenuItem(text = { Text("Classical only") }, leadingIcon = { Icon(Icons.Rounded.Piano, null) },
                    trailingIcon = { Switch(prefs.classicalOnly, null) }, onClick = { onPrefs(prefs.copy(classicalOnly = !prefs.classicalOnly)) })
            }
        }
    }
}

@Composable
private fun RandomTip(onDismiss: () -> Unit) {
    Card(Modifier.fillMaxWidth().padding(horizontal = 16.dp, vertical = 4.dp), colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.primaryContainer)) {
        Row(Modifier.padding(start = 16.dp, top = 8.dp, bottom = 8.dp), verticalAlignment = Alignment.CenterVertically) {
            Column(Modifier.weight(1f)) {
                Text("New random sort", style = MaterialTheme.typography.titleSmall, color = MaterialTheme.colorScheme.onPrimaryContainer)
                Text("Your collection, reshuffled every time!", style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onPrimaryContainer)
            }
            IconButton(onClick = onDismiss) { Icon(Icons.Rounded.Close, "Dismiss") }
        }
    }
}

/** A portrait without a photo: the name's initials in a round tile ("AT", "2年", "32"), as ARC draws them. */
@Composable
fun InitialsAvatar(name: String, modifier: Modifier) {
    Box(modifier.aspectRatio(1f).clip(CircleShape).background(MaterialTheme.colorScheme.surfaceContainerHighest), contentAlignment = Alignment.Center) {
        Text(initials(name), style = MaterialTheme.typography.titleLarge, color = MaterialTheme.colorScheme.onSurfaceVariant, maxLines = 1)
    }
}

/** A row's picture: cover, a 2x2 collage (playlists), a portrait or its initials. */
@Composable
fun RowArt(r: BrowserRow?, round: Boolean, kind: String, modifier: Modifier) {
    when {
        r == null -> Box(modifier.aspectRatio(1f).clip(if (round) CircleShape else MaterialTheme.shapes.small).background(MaterialTheme.colorScheme.surfaceContainerHighest))
        round && r.image == null -> InitialsAvatar(r.title, modifier)
        r.images.size >= 2 -> Collage(r.images, modifier)
        else -> Artwork(r.image, modifier, if (round) CircleShape else MaterialTheme.shapes.small,
            fallback = when (kind) { "composition" -> Icons.Rounded.Piano; "playlists", "playlist" -> Icons.AutoMirrored.Rounded.QueueMusic; else -> Icons.Rounded.Album })
    }
}

/** A playlist's 2x2 cover collage. */
@Composable
fun Collage(images: List<String?>, modifier: Modifier) {
    val c = (images + List(4) { null }).take(4)
    Column(modifier.aspectRatio(1f).clip(MaterialTheme.shapes.small)) {
        Row(Modifier.weight(1f)) { Artwork(c[0], Modifier.weight(1f), RectangleShape); Artwork(c[1], Modifier.weight(1f), RectangleShape) }
        Row(Modifier.weight(1f)) { Artwork(c[2], Modifier.weight(1f), RectangleShape); Artwork(c[3], Modifier.weight(1f), RectangleShape) }
    }
}

@Composable
private fun BrowserListRow(r: BrowserRow?, round: Boolean, kind: String, picked: Boolean, onClick: () -> Unit, onMore: () -> Unit) {
    Column {
        ListItem(
            headlineContent = { Text(r?.title ?: " ", maxLines = 2, overflow = TextOverflow.Ellipsis) },
            supportingContent = { if (!r?.subtitle.isNullOrEmpty()) Text(r!!.subtitle, maxLines = 1, overflow = TextOverflow.Ellipsis) },
            leadingContent = { RowArt(r, round, kind, Modifier.size(56.dp)) },
            trailingContent = { if (r != null && r.kind != "folder") IconButton(onClick = onMore) { Icon(Icons.Rounded.MoreHoriz, "More") } },
            modifier = Modifier.clickable(enabled = r != null, onClick = onClick),
            colors = ListItemDefaults.colors(containerColor = if (picked) MaterialTheme.colorScheme.secondaryContainer else androidx.compose.ui.graphics.Color.Transparent),
        )
        HorizontalDivider(Modifier.padding(start = 88.dp), color = MaterialTheme.colorScheme.outlineVariant.copy(alpha = 0.4f))
    }
}

@Composable
private fun GridTile(r: BrowserRow?, round: Boolean, kind: String, onClick: () -> Unit, onMore: () -> Unit) {
    Column(Modifier.clickable(enabled = r != null, onClick = onClick)) {
        RowArt(r, round, kind, Modifier.fillMaxWidth())
        Row(verticalAlignment = Alignment.Top) {
            Column(Modifier.weight(1f).padding(top = 8.dp)) {
                Text(r?.title ?: " ", style = MaterialTheme.typography.titleSmall, maxLines = 2, overflow = TextOverflow.Ellipsis,
                    textAlign = if (round) TextAlign.Center else TextAlign.Start, modifier = Modifier.fillMaxWidth())
                if (!r?.subtitle.isNullOrEmpty()) Text(r!!.subtitle, style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant, maxLines = 1, overflow = TextOverflow.Ellipsis)
            }
            if (r != null && !round) IconButton(onClick = onMore, Modifier.size(36.dp)) { Icon(Icons.Rounded.MoreHoriz, "More") }
        }
    }
}

/** A playlist folder tile (the TIDAL folder, the user's own folders). */
@Composable
private fun FolderTile(f: BrowserRow, onClick: () -> Unit) {
    Surface(onClick = onClick, shape = MaterialTheme.shapes.large, color = MaterialTheme.colorScheme.surfaceContainerHigh, modifier = Modifier.width(120.dp)) {
        Column(Modifier.padding(12.dp), horizontalAlignment = Alignment.CenterHorizontally) {
            if (f.source == "tidal") Text("TIDAL", Modifier.padding(vertical = 14.dp), style = MaterialTheme.typography.titleLarge, fontWeight = FontWeight.Black)
            else Icon(Icons.Rounded.Folder, null, Modifier.size(52.dp), tint = MaterialTheme.colorScheme.primary)
            Spacer(Modifier.height(6.dp))
            Text(f.title, style = MaterialTheme.typography.titleSmall, maxLines = 1, overflow = TextOverflow.Ellipsis)
        }
    }
}
