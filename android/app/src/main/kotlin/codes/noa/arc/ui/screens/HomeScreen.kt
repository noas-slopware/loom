package codes.noa.arc.ui.screens

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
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
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.LazyRow
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.Close
import androidx.compose.material.icons.rounded.Download
import androidx.compose.material.icons.rounded.MoreTime
import androidx.compose.material.icons.rounded.PlayArrow
import androidx.compose.material.icons.rounded.Radio
import androidx.compose.material.icons.rounded.Settings
import androidx.compose.material3.ButtonGroupDefaults
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.ExperimentalMaterial3ExpressiveApi
import androidx.compose.material3.FilledTonalButton
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.ToggleButton
import androidx.compose.material3.TopAppBar
import androidx.compose.material3.TopAppBarDefaults
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import codes.noa.arc.ui.Actions
import codes.noa.arc.ui.components.AlbumRow
import codes.noa.arc.ui.components.AlbumTile
import codes.noa.arc.ui.components.ArtistRow
import codes.noa.arc.ui.components.Artwork
import codes.noa.arc.ui.components.Loading
import codes.noa.arc.ui.components.Portrait
import codes.noa.arc.ui.components.SectionHeader
import codes.noa.arc.ui.model.HomeData
import codes.noa.arc.ui.model.HomeSection

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun HomeScreen(data: HomeData?, actions: Actions, wide: Boolean = false, recentTab: Int = 0) {
    Column(Modifier.fillMaxSize()) {
        TopAppBar(
            title = { Text("ARC", Modifier.padding(start = 4.dp), style = MaterialTheme.typography.headlineMedium, fontWeight = FontWeight.Black) },
            actions = {
                // The clock is Listen Later, not a history page (docs/arc-ux.md).
                IconButton(onClick = actions.openListenLater) { Icon(Icons.Rounded.MoreTime, "Listen Later") }
                IconButton(onClick = actions.openDownloads) { Icon(Icons.Rounded.Download, "Downloads") }
                IconButton(onClick = actions.openSettings) { Icon(Icons.Rounded.Settings, "Settings") }
            },
            colors = TopAppBarDefaults.topAppBarColors(containerColor = MaterialTheme.colorScheme.surface),
        )
        if (data == null) { Loading(); return@Column }
        // Two feature banners in a row on the wide main screen, instead of two stretched cards.
        val rows: List<List<HomeSection>> = buildList {
            for (s in data.sections) {
                val last = lastOrNull()
                if (wide && s is HomeSection.Feature && last != null && last.size == 1 && last[0] is HomeSection.Feature) set(size - 1, last + s) else add(listOf(s))
            }
        }
        val listState = androidx.compose.foundation.lazy.rememberLazyListState()
        val rowKey = { r: List<HomeSection> -> r.joinToString("+") { it.key } }
        // The cached Home is replaced by the fresh one, Recent Activity may arrive after the page: the top stays in view.
        codes.noa.arc.ui.components.KeepAtStart(listState, rows.firstOrNull()?.let(rowKey))
        LazyColumn(Modifier.fillMaxSize(), listState, contentPadding = PaddingValues(bottom = 24.dp)) {
            items(rows, key = rowKey) { r ->
                if (r.size == 1) HomeSectionView(r[0], actions, wide, recentTab)
                else Row(Modifier.padding(horizontal = 4.dp)) { r.forEach { Box(Modifier.weight(1f)) { HomeSectionView(it, actions, wide) } } }
            }
        }
    }
}

/** ARC's text tabs ("Played / Added", "Albums / Singles") as connected M3 Expressive toggle buttons. */
@OptIn(ExperimentalMaterial3ExpressiveApi::class)
@Composable
fun TwoTabs(a: String, b: String, selected: Int, onSelect: (Int) -> Unit) {
    Row(Modifier.padding(horizontal = 20.dp), horizontalArrangement = Arrangement.spacedBy(ButtonGroupDefaults.ConnectedSpaceBetween)) {
        ToggleButton(checked = selected == 0, onCheckedChange = { onSelect(0) }, shapes = ButtonGroupDefaults.connectedLeadingButtonShapes()) { Text(a) }
        ToggleButton(checked = selected == 1, onCheckedChange = { onSelect(1) }, shapes = ButtonGroupDefaults.connectedTrailingButtonShapes()) { Text(b) }
    }
}

@Composable
private fun HomeSectionView(s: HomeSection, actions: Actions, wide: Boolean, recentTab: Int = 0) {
    val tile = if (wide) 176.dp else 152.dp
    when (s) {
        is HomeSection.RecentActivity -> {
            var tab by rememberSaveable { mutableIntStateOf(recentTab) }
            SectionHeader("RECENT ACTIVITY")
            // MORE on the Played / Added row, at its end (ARC's Recent Activity header).
            Row(Modifier.fillMaxWidth().padding(end = 8.dp), verticalAlignment = Alignment.CenterVertically) {
                Box(Modifier.weight(1f)) { TwoTabs("Played", "Added", tab) { tab = it } }
                androidx.compose.material3.TextButton(onClick = { actions.openRecentActivity(tab) }) { Text("MORE") }
            }
            Spacer(Modifier.height(12.dp))
            val list = if (tab == 0) s.played else s.added
            val cont = s.cont.takeIf { tab == 0 }
            val rowState = androidx.compose.foundation.lazy.rememberLazyListState()
            // The Continue Listening tile arrives with the fresh read, in front of the cached tiles.
            codes.noa.arc.ui.components.KeepAtStart(rowState, if (cont != null) "cont" else list.firstOrNull()?.let { it.kind + it.id })
            LazyRow(state = rowState, contentPadding = PaddingValues(horizontal = 20.dp), horizontalArrangement = Arrangement.spacedBy(14.dp)) {
                if (cont != null) item(key = "cont") { ContinueTile(cont.tracksLeft, cont.from, cont.with, tile, { actions.dismissContinue(cont) }) { actions.continueListening(cont) } }
                items(list, key = { it.kind + it.id }) { AlbumTile(it, tile, round = it.kind == "artist") { actions.openTile(it) } }
            }
            if (list.isEmpty() && cont == null) Text(if (tab == 0) "Nothing here yet. Play something and it shows up here." else "You haven't added any albums to your library",
                Modifier.padding(horizontal = 20.dp, vertical = 8.dp), style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.onSurfaceVariant)
        }
        is HomeSection.ListenLater -> Banner(
            title = "Listen Later", action = "MORE", onAction = actions.openListenLater,
            body = if (s.items.isEmpty()) "You're all caught up" else null,
            sub = if (s.items.isEmpty()) "Go find more stuff to add to Listen Later." else null,
        ) {
            if (s.items.isNotEmpty()) LazyRow(horizontalArrangement = Arrangement.spacedBy(14.dp)) {
                items(s.items, key = { it.kind + it.id }) { AlbumTile(it, tile - 16.dp, round = it.kind == "artist") { actions.openTile(it) } }
            }
        }
        is HomeSection.BecauseYouPlayed -> {
            Row(Modifier.fillMaxWidth().padding(horizontal = 20.dp, vertical = 12.dp), verticalAlignment = Alignment.CenterVertically) {
                Artwork(s.seedImage, Modifier.size(48.dp), MaterialTheme.shapes.small)
                Spacer(Modifier.width(12.dp))
                Column {
                    Text("Because you played", style = MaterialTheme.typography.labelMedium, color = MaterialTheme.colorScheme.onSurfaceVariant)
                    Text("${s.seedTitle} by ${s.seedArtist}", style = MaterialTheme.typography.titleMedium, maxLines = 2, overflow = TextOverflow.Ellipsis)
                }
            }
            AlbumRow(s.albums, { actions.openAlbum(it.id) }, tile)
        }
        is HomeSection.DailyPicks -> {
            Card(onClick = actions.openDailyPicks, modifier = Modifier.fillMaxWidth().padding(horizontal = codes.noa.arc.ui.components.GUTTER, vertical = 12.dp), shape = MaterialTheme.shapes.extraLarge,
                colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.tertiaryContainer)) {
                Column(Modifier.padding(vertical = 16.dp)) {
                    Text("Daily Picks", Modifier.padding(horizontal = 20.dp), style = MaterialTheme.typography.headlineSmall, fontWeight = FontWeight.SemiBold)
                    Text(s.date, Modifier.padding(horizontal = 20.dp), style = MaterialTheme.typography.labelLarge, color = MaterialTheme.colorScheme.onTertiaryContainer)
                    Text("Recommendations from ${s.fromArtists}", Modifier.padding(horizontal = 20.dp, vertical = 4.dp), style = MaterialTheme.typography.bodyMedium, maxLines = 2, overflow = TextOverflow.Ellipsis)
                    Spacer(Modifier.height(12.dp))
                    AlbumRow(s.albums, { actions.openAlbum(it.id) }, tile)
                }
            }
        }
        is HomeSection.NewReleases -> {
            var tab by rememberSaveable { mutableIntStateOf(0) }
            SectionHeader("NEW RELEASES FOR YOU", action = "MORE") { actions.openAlbumList("New Releases For You", s.albums, s.singles) }
            TwoTabs("Albums", "Singles", tab) { tab = it }
            Spacer(Modifier.height(12.dp))
            val list = if (tab == 0) s.albums else s.singles
            LazyRow(contentPadding = PaddingValues(horizontal = 20.dp), horizontalArrangement = Arrangement.spacedBy(14.dp)) {
                items(list, key = { it.id }) { a ->
                    Card(Modifier.width(if (wide) 340.dp else 300.dp).clickable { actions.openAlbum(a.id) }, shape = MaterialTheme.shapes.large,
                        colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surfaceContainerHigh)) {
                        Row(Modifier.padding(12.dp), verticalAlignment = Alignment.CenterVertically) {
                            Column(Modifier.weight(1f)) {
                                Text(a.subtitle, style = MaterialTheme.typography.labelMedium, color = MaterialTheme.colorScheme.primary, maxLines = 1, overflow = TextOverflow.Ellipsis)
                                Text(a.title, style = MaterialTheme.typography.titleMedium, maxLines = 2, overflow = TextOverflow.Ellipsis)
                                a.date?.let { Text(it, style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant) }
                            }
                            Spacer(Modifier.width(12.dp))
                            Artwork(a.image, Modifier.size(96.dp), MaterialTheme.shapes.medium)
                        }
                    }
                }
            }
        }
        is HomeSection.DailyMixes -> {
            SectionHeader("Your Daily Mixes")
            LazyRow(contentPadding = PaddingValues(horizontal = 20.dp), horizontalArrangement = Arrangement.spacedBy(14.dp)) {
                items(s.mixes, key = { it.id }) { m ->
                    Column(Modifier.width(if (wide) 240.dp else 220.dp).clip(MaterialTheme.shapes.extraLarge).clickable { actions.openMix(m.id) }) {
                        Box {
                            Artwork(m.image, Modifier.fillMaxWidth(), MaterialTheme.shapes.extraLarge, size = 600)
                            Text("DAILY MIX", Modifier.align(Alignment.BottomStart).padding(12.dp)
                                .background(MaterialTheme.colorScheme.primary, RoundedCornerShape(50)).padding(horizontal = 10.dp, vertical = 4.dp),
                                style = MaterialTheme.typography.labelMedium, color = MaterialTheme.colorScheme.onPrimary)
                        }
                        Spacer(Modifier.height(8.dp))
                        Text(m.title, style = MaterialTheme.typography.titleMedium, maxLines = 1, overflow = TextOverflow.Ellipsis)
                        Text(m.featuring, style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant, maxLines = 2, overflow = TextOverflow.Ellipsis)
                    }
                }
            }
        }
        is HomeSection.Playlists -> {
            SectionHeader(s.title, action = s.action, onAction = { if (s.action == "BROWSE TIDAL") actions.openTidal() })
            LazyRow(contentPadding = PaddingValues(horizontal = 20.dp), horizontalArrangement = Arrangement.spacedBy(14.dp)) {
                items(s.playlists, key = { it.id }) { p ->
                    Column(Modifier.width(tile).clickable { actions.openPlaylist(p.id) }) {
                        Artwork(p.image, Modifier.fillMaxWidth(), MaterialTheme.shapes.large)
                        Spacer(Modifier.height(8.dp))
                        Text(p.subtitle, style = MaterialTheme.typography.labelSmall, color = MaterialTheme.colorScheme.onSurfaceVariant, maxLines = 1)
                        Text(p.name, style = MaterialTheme.typography.titleSmall, maxLines = 2, overflow = TextOverflow.Ellipsis)
                    }
                }
            }
        }
        is HomeSection.Artists -> { SectionHeader(s.title, action = "MORE") { actions.openArtistList(s.title, s.artists) }; ArtistRow(s.artists) { actions.openArtist(it.id) } }
        is HomeSection.Feature -> {
            Card(Modifier.fillMaxWidth().padding(horizontal = codes.noa.arc.ui.components.GUTTER, vertical = 12.dp), shape = MaterialTheme.shapes.extraLarge,
                colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.primaryContainer)) {
                Row(Modifier.padding(16.dp), verticalAlignment = Alignment.CenterVertically) {
                    Portrait(s.image, Modifier.size(88.dp))
                    Spacer(Modifier.width(16.dp))
                    Column(Modifier.weight(1f)) {
                        Text(s.overline, style = MaterialTheme.typography.labelMedium, color = MaterialTheme.colorScheme.onPrimaryContainer)
                        Text(s.title, style = MaterialTheme.typography.titleLarge, fontWeight = FontWeight.SemiBold, maxLines = 2, overflow = TextOverflow.Ellipsis)
                        Spacer(Modifier.height(8.dp))
                        FilledTonalButton(onClick = { actions.play(s.tracks, 0) }) { Icon(Icons.Rounded.PlayArrow, null); Spacer(Modifier.width(6.dp)); Text("PLAY TRACKS") }
                    }
                }
            }
        }
        is HomeSection.Stations -> {
            SectionHeader(s.title)
            LazyRow(contentPadding = PaddingValues(horizontal = 20.dp), horizontalArrangement = Arrangement.spacedBy(14.dp)) {
                items(s.stations, key = { it.id }) { st ->
                    Column(Modifier.width(120.dp)) {
                        Artwork(st.image, Modifier.fillMaxWidth(), MaterialTheme.shapes.large, fallback = Icons.Rounded.Radio)
                        Spacer(Modifier.height(6.dp))
                        Text(st.name, style = MaterialTheme.typography.titleSmall, maxLines = 1, overflow = TextOverflow.Ellipsis)
                        Text(st.subtitle, style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant, maxLines = 1, overflow = TextOverflow.Ellipsis)
                    }
                }
            }
        }
        is HomeSection.Listening -> {
            SectionHeader("What you've been listening to", overline = "THIS WEEK")
            ListeningChart(s.minutes)
            if (s.artists.isNotEmpty()) ArtistRow(s.artists) { actions.openArtist(it.id) }
        }
    }
}

@Composable
private fun ListeningChart(minutes: List<Int>) {
    if (minutes.isEmpty()) return
    val max = (minutes.maxOrNull() ?: 1).coerceAtLeast(1)
    Row(Modifier.fillMaxWidth().height(72.dp).padding(horizontal = 20.dp, vertical = 8.dp), horizontalArrangement = Arrangement.spacedBy(3.dp), verticalAlignment = Alignment.Bottom) {
        minutes.forEach { m ->
            Box(Modifier.weight(1f).fillMaxHeight((m.toFloat() / max).coerceAtLeast(0.04f))
                .background(MaterialTheme.colorScheme.primary.copy(alpha = if (m == 0) 0.2f else 0.85f), RoundedCornerShape(4.dp)))
        }
    }
}

@Composable
private fun ContinueTile(left: Int, from: String, with: String, width: Dp, onDismiss: () -> Unit, onClick: () -> Unit) {
    Column(Modifier.width(width).clickable(onClick = onClick)) {
        Box(Modifier.fillMaxWidth().height(width).background(MaterialTheme.colorScheme.secondaryContainer, MaterialTheme.shapes.large)) {
            Text("CONTINUE", Modifier.align(Alignment.TopCenter).padding(top = 12.dp), style = MaterialTheme.typography.labelMedium)
            IconButton(onClick = onDismiss, Modifier.align(Alignment.TopEnd).size(40.dp)) { Icon(Icons.Rounded.Close, "Dismiss", Modifier.size(18.dp)) }
            Column(Modifier.align(Alignment.Center), horizontalAlignment = Alignment.CenterHorizontally) {
                Text("$left track${if (left == 1) "" else "s"} left", style = MaterialTheme.typography.titleSmall)
                Text("from", style = MaterialTheme.typography.bodySmall)
                Text(from, style = MaterialTheme.typography.bodyMedium, maxLines = 1, overflow = TextOverflow.Ellipsis)
            }
        }
        Spacer(Modifier.height(8.dp))
        Text("Continue Listening", style = MaterialTheme.typography.titleSmall)
        if (with.isNotEmpty()) Text("With $with", style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant, maxLines = 1)
    }
}

@Composable
private fun Banner(title: String, action: String?, body: String?, sub: String?, onAction: () -> Unit = {}, content: @Composable () -> Unit = {}) {
    val c = MaterialTheme.colorScheme
    Box(Modifier.fillMaxWidth().padding(horizontal = codes.noa.arc.ui.components.GUTTER, vertical = 12.dp)
        .background(Brush.linearGradient(listOf(c.primaryContainer, c.tertiaryContainer)), MaterialTheme.shapes.extraLarge).padding(20.dp)) {
        Column(Modifier.fillMaxWidth()) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text(title, Modifier.weight(1f), style = MaterialTheme.typography.headlineMedium, color = c.onPrimaryContainer)
                if (action != null) FilledTonalButton(onClick = onAction) { Text(action) }
            }
            Spacer(Modifier.height(12.dp))
            body?.let { Text(it, Modifier.align(Alignment.CenterHorizontally), style = MaterialTheme.typography.titleLarge, color = c.onPrimaryContainer) }
            sub?.let { Text(it, Modifier.align(Alignment.CenterHorizontally), style = MaterialTheme.typography.bodyMedium, color = c.onPrimaryContainer) }
            content()
        }
    }
}
