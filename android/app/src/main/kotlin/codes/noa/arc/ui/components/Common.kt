package codes.noa.arc.ui.components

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
import androidx.compose.foundation.lazy.LazyRow
import androidx.compose.foundation.lazy.items
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.GraphicEq
import androidx.compose.material.icons.rounded.Favorite
import androidx.compose.material.icons.rounded.MoreHoriz
import androidx.compose.material3.ExperimentalMaterial3ExpressiveApi
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.LoadingIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import codes.noa.arc.ui.model.AlbumCard
import codes.noa.arc.ui.model.ArtistCard
import codes.noa.arc.ui.model.TrackItem
import androidx.compose.ui.text.withLink

@Composable
fun SectionHeader(title: String, modifier: Modifier = Modifier, overline: String? = null, action: String? = null, onAction: () -> Unit = {}) {
    val density = androidx.compose.ui.platform.LocalDensity.current
    Row(modifier.fillMaxWidth().padding(start = GUTTER, end = 8.dp, top = 12.dp, bottom = 4.dp)) {
        // The action sits on the title's baseline (bottom-aligned, the button's 48 dp box put its label above the title).
        Column(Modifier.weight(1f).alignBy(androidx.compose.ui.layout.LastBaseline)) {
            overline?.let { Text(it, style = MaterialTheme.typography.labelMedium, color = MaterialTheme.colorScheme.primary) }
            Text(title, style = MaterialTheme.typography.titleLarge, fontWeight = FontWeight.SemiBold, maxLines = 2, overflow = TextOverflow.Ellipsis)
        }
        if (action != null) TextButton(onClick = onAction, Modifier.alignByBaseline()) { Text(action) }
        // The room a button takes, also without one: headers side by side stand on one line.
        else Spacer(Modifier.height(48.dp).alignBy { with(density) { 29.dp.roundToPx() } })
    }
}

@Composable
fun AlbumTile(a: AlbumCard, width: Dp = 152.dp, round: Boolean = false, onClick: () -> Unit) {
    Column((if (width == Dp.Unspecified) Modifier.fillMaxWidth() else Modifier.width(width)).clickable(onClick = onClick)) {
        if (round) Portrait(a.image, Modifier.fillMaxWidth(), a.title) else androidx.compose.foundation.layout.Box {
            Artwork(a.image, Modifier.fillMaxWidth(), MaterialTheme.shapes.large)
            // The source badge at the cover's bottom left (round 2 survey): library icon or the service.
            if (a.source != null) androidx.compose.material3.Surface(Modifier.align(androidx.compose.ui.Alignment.BottomStart).padding(6.dp),
                shape = MaterialTheme.shapes.extraSmall, color = MaterialTheme.colorScheme.surface.copy(alpha = 0.85f)) {
                androidx.compose.foundation.layout.Box(Modifier.padding(horizontal = 4.dp, vertical = 2.dp)) { codes.noa.arc.ui.screens.SourceBadge(a.source, Modifier.size(14.dp)) }
            }
        }
        Spacer(Modifier.height(8.dp))
        a.overline?.let { Text(it, style = MaterialTheme.typography.labelSmall, color = MaterialTheme.colorScheme.onSurfaceVariant, maxLines = 1) }
        Text(a.title, style = MaterialTheme.typography.titleSmall, maxLines = 1, overflow = TextOverflow.Ellipsis)
        Text(a.subtitle, style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant, maxLines = 1, overflow = TextOverflow.Ellipsis)
    }
}

@Composable
fun AlbumRow(albums: List<AlbumCard>, onOpen: (AlbumCard) -> Unit, tileWidth: Dp = 152.dp) {
    LazyRow(contentPadding = PaddingValues(horizontal = GUTTER), horizontalArrangement = Arrangement.spacedBy(TILE_GAP)) {
        items(albums, key = { it.kind + it.id }) { AlbumTile(it, tileWidth, round = it.kind == "artist") { onOpen(it) } }
    }
}

@Composable
fun ArtistRow(artists: List<ArtistCard>, onOpen: (ArtistCard) -> Unit) {
    LazyRow(contentPadding = PaddingValues(horizontal = 20.dp), horizontalArrangement = Arrangement.spacedBy(16.dp)) {
        items(artists, key = { it.id }) { a ->
            Column(Modifier.width(112.dp).clickable { onOpen(a) }, horizontalAlignment = Alignment.CenterHorizontally) {
                Portrait(a.image, Modifier.fillMaxWidth(), a.name)
                Spacer(Modifier.height(8.dp))
                Text(a.name, style = MaterialTheme.typography.titleSmall, maxLines = 1, overflow = TextOverflow.Ellipsis)
            }
        }
    }
}

@Composable
fun TrackRow(t: TrackItem, playing: Boolean = false, showArt: Boolean = false, leading: String? = null, onClick: () -> Unit, onMore: () -> Unit) {
    Row(Modifier.fillMaxWidth().clickable(onClick = onClick).padding(start = 20.dp, end = 4.dp, top = 8.dp, bottom = 8.dp), verticalAlignment = Alignment.CenterVertically) {
        if (showArt) { Artwork(t.image, Modifier.size(48.dp), MaterialTheme.shapes.small); Spacer(Modifier.width(14.dp)) }
        else if (leading != null) { Text(leading, Modifier.width(32.dp), style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.onSurfaceVariant) }
        Column(Modifier.weight(1f)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                if (playing) { Icon(Icons.Rounded.GraphicEq, "Playing", Modifier.size(18.dp), tint = MaterialTheme.colorScheme.primary); Spacer(Modifier.width(6.dp)) }
                Text(t.title, Modifier.weight(1f, fill = false), style = MaterialTheme.typography.titleMedium,
                    color = if (playing) MaterialTheme.colorScheme.primary else MaterialTheme.colorScheme.onSurface, maxLines = 1, overflow = TextOverflow.Ellipsis)
                if (codes.noa.arc.ui.LocalMarks.current.isFavorite("track", t.id)) {
                    Spacer(Modifier.width(6.dp)); Icon(Icons.Rounded.Favorite, "Favorite", Modifier.size(16.dp), tint = MaterialTheme.colorScheme.primary)
                }
            }
            if (t.subtitle.isNotEmpty()) Text(t.subtitle, style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant, maxLines = 1, overflow = TextOverflow.Ellipsis)
        }
        // ARC's row menu is the horizontal ⋯, as on the browser rows and the page bars.
        IconButton(onClick = onMore) { Icon(Icons.Rounded.MoreHoriz, "More") }
    }
}

@OptIn(ExperimentalMaterial3ExpressiveApi::class)
@Composable
fun Loading(modifier: Modifier = Modifier) {
    Box(modifier.fillMaxSize(), contentAlignment = Alignment.Center) { LoadingIndicator(Modifier.size(64.dp)) }
}

@Composable
fun EmptyState(title: String, body: String, modifier: Modifier = Modifier, action: (@Composable () -> Unit)? = null) {
    Column(modifier.fillMaxWidth().padding(32.dp), horizontalAlignment = Alignment.CenterHorizontally, verticalArrangement = Arrangement.spacedBy(8.dp)) {
        // Centered lines too: a body that wraps stayed left-aligned under the centered title.
        Text(title, style = MaterialTheme.typography.headlineSmall, textAlign = androidx.compose.ui.text.style.TextAlign.Center)
        Text(body, style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.onSurfaceVariant, textAlign = androidx.compose.ui.text.style.TextAlign.Center)
        action?.let { Spacer(Modifier.height(8.dp)); it() }
    }
}

fun formatDuration(sec: Double?): String {
    val s = (sec ?: 0.0).toInt(); return "%d:%02d".format(s / 60, s % 60)
}

/**
 * ARC's `longSimpleDurationDisplayString` (playlist rows and headers, "180 tracks · 12 hours"): under a minute in
 * seconds, under 100 minutes in whole minutes (rounded down), under 48 hours in hours rounded up, else days rounded up.
 */
fun longDuration(sec: Double): String {
    fun n(v: Long, one: String, many: String) = "$v " + if (v == 1L) one else many
    val s = sec.toLong()
    return when {
        s < 60 -> n(s, "second", "seconds")
        s < 6000 -> n(s / 60, "minute", "minutes")
        s < 172800 -> n(Math.ceil(sec / 3600).toLong(), "hour", "hours")
        else -> n(Math.ceil(sec / 86400).toLong(), "day", "days")
    }
}

/** "1 track", "180 tracks" (ARC's xTracks). */
fun tracksCount(n: Int) = if (n == 1) "1 track" else "$n tracks"

fun formatTotal(sec: Double): String {
    val m = (sec / 60).toInt()
    return if (m >= 60) "${m / 60} h ${m % 60} min" else "$m min"
}

/**
 * The space a screen has, for M3 adaptive layouts: compact (< 600 dp wide: the Fold8 cover screen, phones),
 * medium, expanded (>= 840 dp: the unfolded Fold8 main screen, landscape). [twoPane] = room for list-detail.
 */
data class WindowSize(val width: Dp, val height: Dp) {
    val compact get() = width < 600.dp
    val expanded get() = width >= 840.dp
    /** Wide enough for side-by-side panes (the main screen minus its navigation rail). */
    val twoPane get() = width >= 700.dp
    val landscape get() = width > height
}

@Composable
fun Adaptive(modifier: Modifier = Modifier, content: @Composable (WindowSize) -> Unit) {
    androidx.compose.foundation.layout.BoxWithConstraints(modifier.fillMaxSize()) { content(WindowSize(maxWidth, maxHeight)) }
}

/** The left and right margin of every page: headers, rows, tiles, cards and the search bar start on it. */
val GUTTER = 20.dp
/** The gap between tiles. */
val TILE_GAP = 16.dp

/** How many tiles fit side by side in a pane of [width]: two on the cover screen, then one more for every ~180 dp. */
fun tileColumns(width: Dp): Int = ((width - GUTTER * 2 + TILE_GAP) / (164.dp + TILE_GAP)).toInt().coerceAtLeast(2)

/** The width of one tile in a pane of [width], the same in grids and in sideways rows, so they line up. */
fun tileWidth(width: Dp): Dp = tileColumns(width).let { n -> (width - GUTTER * 2 - TILE_GAP * (n - 1)) / n }

/**
 * ARC's AlbumArtistNameLinks: the text stays as written ("Vera / Ruth Birch") and each artist's name in it
 * opens that artist. With no text, the names joined by ", ", each a link.
 */
@Composable
fun linkedNames(text: String, links: List<codes.noa.arc.ui.model.ArtistLink>, onArtist: (String) -> Unit): androidx.compose.ui.text.AnnotatedString {
    val style = androidx.compose.ui.text.TextLinkStyles(androidx.compose.ui.text.SpanStyle(color = MaterialTheme.colorScheme.primary),
        pressedStyle = androidx.compose.ui.text.SpanStyle(color = MaterialTheme.colorScheme.primary.copy(alpha = 0.6f)))
    val shown = text.ifEmpty { links.joinToString(", ") { it.name } }
    // Each name's first place in the text that no earlier name took.
    val spans = mutableListOf<Pair<IntRange, String>>()
    for (l in links.filter { it.name.isNotEmpty() }.sortedByDescending { it.name.length }) {
        var from = 0
        while (true) {
            val at = shown.indexOf(l.name, from)
            if (at < 0) break
            val r = at until at + l.name.length
            if (spans.none { (o, _) -> o.first <= r.last && r.first <= o.last }) { spans += r to l.id; break }
            from = at + 1
        }
    }
    spans.sortBy { it.first.first }
    return androidx.compose.ui.text.buildAnnotatedString {
        var i = 0
        for ((r, id) in spans) {
            append(shown.substring(i, r.first))
            withLink(androidx.compose.ui.text.LinkAnnotation.Clickable("artist:$id", style) { onArtist(id) }) { append(shown.substring(r.first, r.last + 1)) }
            i = r.last + 1
        }
        append(shown.substring(i))
    }
}

/** The Core's linked text ("[[94:9:130343|Vera]] / [[94:9:188964|Ruth Birch]]", `albumArtistWithLinks`): the plain text with each token a link to that artist, as ARC renders it. */
@Composable
fun linkedTokens(withLinks: String, onArtist: (String) -> Unit): androidx.compose.ui.text.AnnotatedString {
    val style = androidx.compose.ui.text.TextLinkStyles(androidx.compose.ui.text.SpanStyle(color = MaterialTheme.colorScheme.primary),
        pressedStyle = androidx.compose.ui.text.SpanStyle(color = MaterialTheme.colorScheme.primary.copy(alpha = 0.6f)))
    return androidx.compose.ui.text.buildAnnotatedString {
        var i = 0
        for (m in LINK_TOKEN.findAll(withLinks)) {
            append(withLinks.substring(i, m.range.first))
            val (id, name) = m.destructured
            withLink(androidx.compose.ui.text.LinkAnnotation.Clickable("artist:$id", style) { onArtist(id) }) { append(name) }
            i = m.range.last + 1
        }
        append(withLinks.substring(i))
    }
}
/** The plain text of a linked line: "[[id|A]] / [[id|B]]" is "A / B". */
fun plainTokens(withLinks: String): String = LINK_TOKEN.replace(withLinks) { it.groupValues[2] }
private val LINK_TOKEN = Regex("""\[\[([^|\]]+)\|([^\]]*)\]\]""")
