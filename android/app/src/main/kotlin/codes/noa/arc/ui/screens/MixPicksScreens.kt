package codes.noa.arc.ui.screens

import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.MoreHoriz
import androidx.compose.material.icons.rounded.PlayArrow
import androidx.compose.foundation.clickable
import androidx.compose.material3.IconButton
import androidx.compose.material3.Icon
import androidx.compose.material3.ListItem
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import codes.noa.arc.ui.Actions
import codes.noa.arc.ui.components.Artwork
import codes.noa.arc.ui.components.Loading
import codes.noa.arc.ui.components.TrackRow
import codes.noa.arc.ui.model.DailyPicksData
import codes.noa.arc.ui.model.MixData

/** "1hr 26min" as the Daily Mix page writes its length. */
fun mixLength(sec: Double): String { val m = (sec / 60).toInt(); return if (m >= 60) "${m / 60}hr ${m % 60}min" else "${m}min" }

/**
 * Daily Mix page (dailymix): big image, serif "<name> Mix", "Featuring ... and more", "23 tracks | 1hr 26min", Play now
 * and shuffle, the tracks with ⋯. Its ⋯ (dailymix_more): Add to playlist..., Save as a playlist...
 */
@Composable
fun MixScreen(data: MixData?, playingId: String?, actions: Actions, onMenu: (String, List<codes.noa.arc.ui.model.TrackItem>) -> Unit = { _, _ -> }) {
    Column(Modifier.fillMaxSize()) {
        DetailTopBar(actions, extra = { if (data != null) IconButton(onClick = { onMenu(data.title, data.tracks) }) { Icon(Icons.Rounded.MoreHoriz, "More") } })
        if (data == null) { Loading(); return@Column }
        DetailLayout(hero = { wide ->
            Column(Modifier.fillMaxWidth().padding(horizontal = 24.dp), horizontalAlignment = Alignment.CenterHorizontally) {
                Artwork(data.image, Modifier.size(heroArt(if (wide) 300.dp else 280.dp)), MaterialTheme.shapes.extraLarge, size = 600)
                Spacer(Modifier.height(16.dp))
                Text(data.title, style = MaterialTheme.typography.headlineLarge, fontFamily = FontFamily.Serif, textAlign = TextAlign.Center)
                Text(data.featuring, style = MaterialTheme.typography.bodyMedium, textAlign = TextAlign.Center, maxLines = 2, overflow = TextOverflow.Ellipsis)
                Text("${data.tracks.size} tracks | ${mixLength(data.totalSec)}", style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
                Spacer(Modifier.height(16.dp))
                Row(verticalAlignment = Alignment.CenterVertically) {
                    androidx.compose.material3.Button(onClick = { actions.play(data.tracks, 0) }, enabled = data.tracks.isNotEmpty()) {
                        Icon(Icons.Rounded.PlayArrow, null); Spacer(Modifier.width(8.dp)); Text("Play now") }
                    Spacer(Modifier.width(12.dp))
                    ShuffleButton { actions.shuffle(true); actions.play(data.tracks.shuffled(), 0) }
                }
            }
        }) {
            itemsIndexed(data.tracks, key = { i, t -> "$i:${t.id}" }) { i, t ->
                TrackRow(t, playing = t.id == playingId, showArt = true, onClick = { actions.play(data.tracks, i) }, onMore = { actions.trackMenu(t) })
            }
        }
    }
}

/** Daily Picks page (dailypicks): "DECEMBER 12TH / Daily Picks", a collage banner, "Your Daily Picks (N)", album rows with ⋯. */
@Composable
fun DailyPicksScreen(data: DailyPicksData?, actions: Actions) {
    Column(Modifier.fillMaxSize()) {
        DetailTopBar(actions, title = "Daily Picks")
        if (data == null) { Loading(); return@Column }
        DetailLayout(hero = { _ ->
            Column(Modifier.fillMaxWidth().padding(horizontal = 24.dp), horizontalAlignment = Alignment.CenterHorizontally) {
                Text(data.date, style = MaterialTheme.typography.labelLarge, color = MaterialTheme.colorScheme.primary)
                Text("Daily Picks", style = MaterialTheme.typography.headlineLarge, fontFamily = FontFamily.Serif)
                Spacer(Modifier.height(12.dp))
                Collage(data.albums.mapNotNull { it.image }.take(4), Modifier.size(heroArt(240.dp)))
            }
        }) {
            item { Text("Your Daily Picks (${data.albums.size})", Modifier.padding(start = 20.dp, top = 16.dp, bottom = 4.dp), style = MaterialTheme.typography.titleMedium) }
            itemsIndexed(data.albums, key = { _, a -> a.id }) { _, a ->
                ListItem(headlineContent = { Text(a.title, maxLines = 1, overflow = TextOverflow.Ellipsis) },
                    supportingContent = { Row(verticalAlignment = Alignment.CenterVertically) { Text(a.subtitle, maxLines = 1, modifier = Modifier.weight(1f, fill = false)); Spacer(Modifier.width(6.dp)); SourceBadge(a.source, Modifier.size(14.dp)) } },
                    leadingContent = { Artwork(a.image, Modifier.size(56.dp), MaterialTheme.shapes.small) },
                    trailingContent = { IconButton(onClick = { actions.albumMenuById(a.id) }) { Icon(Icons.Rounded.MoreHoriz, "More") } },
                    modifier = Modifier.clickable { actions.openAlbum(a.id) })
            }
        }
    }
}
