package codes.noa.arc.ui.screens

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
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.LazyRow
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.Delete
import androidx.compose.material.icons.automirrored.rounded.ArrowBack
import androidx.compose.material.icons.rounded.CheckCircle
import androidx.compose.material.icons.rounded.Download
import androidx.compose.material.icons.rounded.DownloadDone
import androidx.compose.material.icons.rounded.Downloading
import androidx.compose.material.icons.rounded.ErrorOutline
import androidx.compose.material.icons.rounded.MoreHoriz
import androidx.compose.material.icons.rounded.Schedule
import androidx.compose.material.icons.rounded.Sync
import androidx.compose.material.icons.rounded.WarningAmber
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.FilterChip
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.ListItem
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedCard
import androidx.compose.material3.Slider
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import codes.noa.arc.data.DownloadsUi
import codes.noa.arc.data.StorageLine
import codes.noa.arc.proto.DownloadItem
import codes.noa.arc.proto.Quality
import codes.noa.arc.proto.SmartDownloads
import codes.noa.arc.ui.components.Adaptive
import codes.noa.arc.ui.components.Artwork
import java.util.Locale

/** Downloads page and Smart Downloads setup callbacks. */
data class DownloadActions(
    val back: () -> Unit = {},
    val open: (DownloadItem) -> Unit = {},
    val remove: (DownloadItem) -> Unit = {},
    val keep: (DownloadItem) -> Unit = {},
    val retry: () -> Unit = {},
    val findMusic: () -> Unit = {},
    val openSmart: () -> Unit = {},
    val setSmart: (Boolean) -> Unit = {},
    val setBudget: (Long) -> Unit = {},
    val setQuality: (Quality) -> Unit = {},
    /** The row's ⋯: the album's (or playlist's) own menu, with Remove from downloads. */
    val menu: (DownloadItem) -> Unit = {},
    /** Page ⋯ (dl_more): Play now / Shuffle the listed downloads, Remove N downloaded items from device. */
    val play: (List<DownloadItem>, Boolean) -> Unit = { _, _ -> },
    val removeAll: (List<DownloadItem>) -> Unit = {},
)

/** The downloaded files' format, as the Downloads row writes it: "OPUS 48 kHz, 256kbps" (lossy) or "FLAC 44.1 kHz, 16bit". */
fun downloadFormat(it: DownloadItem, st: codes.noa.arc.proto.DownloadsState): String? {
    val f = it.trackIds.firstNotNullOfOrNull { t -> st.tracks[t]?.format } ?: return null
    fun n(k: String) = (f[k] as? kotlinx.serialization.json.JsonPrimitive)?.content?.toDoubleOrNull()
    val fmt = (f["format"] as? kotlinx.serialization.json.JsonPrimitive)?.content?.uppercase() ?: return null
    val rate = n("sample_rate")?.let { r -> val k = r / 1000.0; if (k == Math.floor(k)) "${k.toInt()} kHz" else String.format(Locale.ROOT, "%.1f kHz", k) }
    val br = (n("bit_rate") ?: n("bitrate"))?.takeIf { it > 0 }?.let { "${(it / 1000).toInt()}kbps" }
    val bits = n("bits_per_sample")?.takeIf { br == null }?.let { "${it.toInt()}bit" }
    return listOfNotNull(fmt + (rate?.let { " $it" } ?: ""), br ?: bits).joinToString(", ")
}

/** The Downloads row's line: "OPUS 48 kHz, 256kbps · 6 MB" (dl_page). */
fun downloadRowLine(it: DownloadItem, st: codes.noa.arc.proto.DownloadsState): String = listOfNotNull(downloadFormat(it, st), bytesLabel(it.sizeBytes)).joinToString(" · ")

/** The album download icon's sheet line: "OPUS · 6 MB · Balanced" (dl_icon). */
fun downloadLine(it: DownloadItem, st: codes.noa.arc.proto.DownloadsState): String = listOfNotNull(
    downloadFormat(it, st)?.substringBefore(' '), bytesLabel(it.sizeBytes), Quality.entries.firstOrNull { q -> q.wire == it.quality }?.arcLabel()).joinToString(" · ")

/** "12.3 GB", "450 MB", "0 B" as ARC's storage line writes sizes. */
fun bytesLabel(b: Long): String = when {
    b <= 0 -> "0 B"
    b < 1L shl 20 -> String.format(Locale.ROOT, "%.0f KB", b / 1024.0)
    b < 1L shl 30 -> String.format(Locale.ROOT, "%.0f MB", b / 1048576.0)
    else -> String.format(Locale.ROOT, "%.1f GB", b / 1073741824.0)
}

/** ARC's quality labels (Settings, set_quality): Original Format, CD Quality, Balanced, Bandwidth Optimized. */
fun Quality.arcLabel() = when (this) { Quality.Original -> "Original Format"; Quality.Cd -> "CD Quality"; Quality.LossyHigh -> "Balanced"; Quality.Lossy -> "Bandwidth Optimized" }

@Composable
private fun StatusIcon(it: DownloadItem, progress: Float?) = when {
    // waitingToConvertOrConversionEnqueued (16.6): the new quality's files are on their way, the old ones still play.
    it.converting -> if (progress != null && progress > 0f) CircularProgressIndicator(progress = { progress }, Modifier.size(22.dp), strokeWidth = 3.dp)
        else Icon(Icons.Rounded.Sync, "Waiting to convert", tint = MaterialTheme.colorScheme.onSurfaceVariant)
    else -> when (it.status) {
    "completed" -> Icon(if (it.context == "smart") Icons.Rounded.DownloadDone else Icons.Rounded.CheckCircle, "Downloaded", tint = MaterialTheme.colorScheme.primary)
    "failed" -> Icon(Icons.Rounded.ErrorOutline, "Failed", tint = MaterialTheme.colorScheme.error)
    "inProgress" -> if (progress != null) CircularProgressIndicator(progress = { progress }, Modifier.size(22.dp), strokeWidth = 3.dp) else Icon(Icons.Rounded.Downloading, "Downloading")
    else -> Icon(Icons.Rounded.Schedule, "Queued", tint = MaterialTheme.colorScheme.onSurfaceVariant)
    }
}

/**
 * Downloads (`dl_0`): Find music to download | Set up Smart Downloads, tabs Your Downloads / Smart Downloads / Queued
 * Downloads, sort "Date downloaded", rows with their status; empty "You haven't downloaded anything yet".
 */
@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun DownloadsScreen(ui: DownloadsUi = DownloadsUi(), a: DownloadActions = DownloadActions(), showBack: Boolean = true, initialTab: Int = 0) {
    var tab by remember { mutableIntStateOf(initialTab) }
    var sort by remember { mutableStateOf(codes.noa.arc.ui.model.BrowserPrefs("date_downloaded")) }
    var pageMenu by remember { mutableStateOf(false) }
    val items = ui.state.items
    val filtered = when (tab) {
        0 -> items.filter { it.status == "completed" && !it.converting && it.context == "manual" }
        1 -> items.filter { it.status == "completed" && !it.converting && it.context == "smart" }
        else -> items.filter { it.status != "completed" || it.converting }
    }
    // dl_sort: Date downloaded (newest first), File size (largest first), Download format; choosing it again flips it.
    val sorted = when (sort.sort) {
        "file_size" -> filtered.sortedByDescending { it.sizeBytes }
        "download_format" -> filtered.sortedBy { downloadFormat(it, ui.state) ?: "" }
        else -> filtered.sortedByDescending { it.completedAt ?: it.requestedAt }
    }
    val shown = if (sort.flipped) sorted.reversed() else sorted
    Column(Modifier.fillMaxSize()) {
        Row(Modifier.fillMaxWidth().padding(start = 4.dp, end = 8.dp, top = 8.dp), verticalAlignment = Alignment.CenterVertically) {
            if (showBack) IconButton(onClick = a.back) { Icon(Icons.AutoMirrored.Rounded.ArrowBack, "Back") }
            Text("Downloads", style = MaterialTheme.typography.headlineMedium, fontFamily = FontFamily.Serif, modifier = Modifier.weight(1f).padding(start = if (showBack) 0.dp else 16.dp))
            IconButton(onClick = { pageMenu = true }, enabled = shown.isNotEmpty()) { Icon(Icons.Rounded.MoreHoriz, "More") }
        }
        if (pageMenu) androidx.compose.material3.ModalBottomSheet(onDismissRequest = { pageMenu = false }) {
            val n = shown.size
            BrowserHeaderMenuContent("DOWNLOADS", "$n Item${if (n == 1) "" else "s"}", { a.play(shown, false) }, { a.play(shown, true) },
                listOf(SheetEntry("Remove $n downloaded item${if (n == 1) "" else "s"} from device", Icons.Rounded.Delete) { a.removeAll(shown) })) { pageMenu = false }
        }
        Row(Modifier.padding(horizontal = 16.dp, vertical = 8.dp), horizontalArrangement = Arrangement.spacedBy(12.dp)) {
            BigButton("Find music to download", Icons.Rounded.Download, Modifier.weight(1f), a.findMusic)
            BigButton("Set up Smart Downloads", Icons.Rounded.DownloadDone, Modifier.weight(1f), a.openSmart)
        }
        LazyRow(contentPadding = PaddingValues(horizontal = 16.dp), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            val labels = listOf("Your Downloads", "Smart Downloads", "Queued Downloads")
            items(labels.size) { i -> FilterChip(selected = tab == i, onClick = { tab = i }, label = { Text(labels[i]) }) }
        }
        Row(Modifier.fillMaxWidth().padding(horizontal = 16.dp, vertical = 4.dp), verticalAlignment = Alignment.CenterVertically) {
            Text(when (ui.manager) { "noWifiConnectivity" -> "Waiting for Wi-Fi"; "outOfStorage" -> "Downloads stopped, insufficient space"; "active" -> "Downloading"; else -> "" },
                style = MaterialTheme.typography.labelMedium, color = if (ui.manager == "outOfStorage") MaterialTheme.colorScheme.error else MaterialTheme.colorScheme.onSurfaceVariant,
                modifier = Modifier.weight(1f))
            SortMenu("downloads", sort) { sort = it }
        }
        if (shown.isEmpty()) {
            Column(Modifier.fillMaxWidth().padding(top = 64.dp), horizontalAlignment = Alignment.CenterHorizontally) {
                Icon(Icons.Rounded.Download, null, Modifier.size(40.dp), tint = MaterialTheme.colorScheme.onSurfaceVariant)
                Spacer(Modifier.height(12.dp))
                Text(when (tab) { 2 -> "Nothing is waiting to download"; 1 -> "Smart Downloads haven't downloaded anything yet"; else -> "You haven't downloaded anything yet" },
                    style = MaterialTheme.typography.bodyLarge, color = MaterialTheme.colorScheme.onSurfaceVariant)
                if (tab == 2 && items.any { it.status == "failed" }) TextButton(onClick = a.retry) { Text("Retry failed downloads") }
            }
        } else Adaptive { w ->
            LazyColumn(Modifier.fillMaxSize(), contentPadding = PaddingValues(bottom = 24.dp)) {
                items(shown, key = { it.key }) { it ->
                    // Tracks done at the item's quality, plus the running track's share of its estimated size.
                    val done = it.trackIds.count { t -> ui.state.tracks[t]?.isCurrent(it.quality) == true }
                    val running = it.trackIds.firstNotNullOfOrNull { t -> ui.progress[t]?.let { n -> ui.state.tracks[t]?.estimatedBytes?.takeIf { e -> e > 0 }?.let { e -> (n.toFloat() / e).coerceAtMost(1f) } } } ?: 0f
                    val prog = if (it.trackIds.isEmpty()) null else ((done + running) / it.trackIds.size).coerceAtMost(1f)
                    var menu by remember { mutableStateOf(false) }
                    ListItem(
                        headlineContent = { Text(it.title.ifEmpty { it.objectId }, maxLines = 1, overflow = TextOverflow.Ellipsis) },
                        supportingContent = { Column {
                            if (it.subtitle.isNotEmpty()) Text(it.subtitle, maxLines = 1, overflow = TextOverflow.Ellipsis)
                            Text(listOfNotNull(if (it.converting) "Converting to " + (Quality.entries.firstOrNull { q -> q.wire == it.quality }?.arcLabel() ?: it.quality) else null,
                                if (it.status == "completed" && !it.converting) downloadRowLine(it, ui.state) else if (it.trackIds.isNotEmpty()) "$done of ${it.trackIds.size} tracks" else null,
                                it.error).joinToString(" · "), maxLines = 2, overflow = TextOverflow.Ellipsis, style = MaterialTheme.typography.bodySmall)
                        } },
                        leadingContent = { Artwork(it.image, Modifier.size(if (w.twoPane) 64.dp else 52.dp), MaterialTheme.shapes.small) },
                        trailingContent = { Row(verticalAlignment = Alignment.CenterVertically) {
                            StatusIcon(it, prog)
                            // Done: the album's (playlist's) own ⋯ with Remove from downloads (dl_item_more). Queued or a smart
                            // download: Loom's short menu (Cancel download; Keep in downloads, a Loom extra).
                            if (it.status == "completed" && it.context != "smart") IconButton(onClick = { a.menu(it) }) { Icon(Icons.Rounded.MoreHoriz, "More") }
                            else Box {
                                IconButton(onClick = { menu = true }) { Icon(Icons.Rounded.MoreHoriz, "More") }
                                DropdownMenu(menu, { menu = false }) {
                                    if (it.status == "completed") DropdownMenuItem(text = { Text("More...") }, onClick = { menu = false; a.menu(it) })
                                    if (it.context == "smart" && it.status == "completed") DropdownMenuItem(text = { Text("Keep in downloads") }, onClick = { menu = false; a.keep(it) })
                                    DropdownMenuItem(text = { Text(if (it.status == "completed") "Remove from downloads" else "Cancel download") }, onClick = { menu = false; a.remove(it) })
                                }
                            }
                        } },
                        modifier = Modifier.clickable { a.open(it) },
                    )
                }
            }
        }
    }
}

@Composable
private fun BigButton(label: String, icon: androidx.compose.ui.graphics.vector.ImageVector, modifier: Modifier, onClick: () -> Unit) {
    Card(onClick = onClick, modifier = modifier, colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surfaceContainerHigh)) {
        Row(Modifier.padding(14.dp), verticalAlignment = Alignment.CenterVertically) {
            Icon(icon, null, tint = MaterialTheme.colorScheme.primary, modifier = Modifier.size(28.dp)); Spacer(Modifier.size(10.dp))
            Text(label, style = MaterialTheme.typography.titleSmall, maxLines = 2)
        }
    }
}

/**
 * Smart Downloads setup (`smartdl_0/1`, 17.4): header switch; STATUS card with Enable Smart Downloads and the free space
 * warning; STORAGE card with "<N> days of music", free and total, the budget slider and the fun line; QUALITY.
 */
@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun SmartDownloadsScreen(enabled: Boolean, budget: Long, quality: Quality, storage: StorageLine, smartBytes: Long, bytesPerSecond: Map<String, Double>,
                         a: DownloadActions = DownloadActions(), funPick: Int = 0) {
    var confirmOff by remember { mutableStateOf(false) }
    val canRun = SmartDownloads.canRun(storage.free)
    val max = SmartDownloads.sliderMax(storage.free, smartBytes)
    val seconds = SmartDownloads.durationSeconds(budget, bytesPerSecond[quality.wire] ?: 0.0)
    val reqGb = SmartDownloads.requiredFree() / SmartDownloads.GIB
    Column(Modifier.fillMaxSize()) {
        Row(Modifier.fillMaxWidth().padding(start = 4.dp, end = 16.dp, top = 8.dp), verticalAlignment = Alignment.CenterVertically) {
            IconButton(onClick = a.back) { Icon(Icons.AutoMirrored.Rounded.ArrowBack, "Back") }
            Icon(Icons.Rounded.DownloadDone, null); Spacer(Modifier.size(8.dp))
            Text("Smart Downloads", style = MaterialTheme.typography.headlineSmall, fontFamily = FontFamily.Serif, modifier = Modifier.weight(1f))
            Switch(checked = enabled, onCheckedChange = { if (it) a.setSmart(true) else confirmOff = true }, enabled = enabled || canRun)
        }
        Adaptive { w ->
            val status: @Composable () -> Unit = {
                Section("STATUS")
                Card(colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surfaceContainerHigh)) {
                    Column(Modifier.fillMaxWidth().padding(20.dp), horizontalAlignment = Alignment.CenterHorizontally, verticalArrangement = Arrangement.spacedBy(12.dp)) {
                        Text("Your favorite music, downloaded automatically.", style = MaterialTheme.typography.titleMedium, textAlign = TextAlign.Center)
                        if (!enabled) Button(onClick = { a.setSmart(true) }, enabled = canRun) { Text("Enable Smart Downloads") }
                        else Text("Smart Downloads uses ${bytesLabel(smartBytes)}", style = MaterialTheme.typography.bodyMedium)
                        if (!canRun) Row(verticalAlignment = Alignment.CenterVertically) {
                            Icon(Icons.Rounded.WarningAmber, null, Modifier.size(18.dp)); Spacer(Modifier.size(6.dp))
                            Text("You must have at least $reqGb GB of free space to use Smart Downloads.", style = MaterialTheme.typography.bodySmall)
                        }
                    }
                }
            }
            val storageCard: @Composable () -> Unit = {
                Section("STORAGE")
                Card(colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surfaceContainerHigh)) {
                    Column(Modifier.fillMaxWidth().padding(20.dp)) {
                        Row(verticalAlignment = Alignment.Top) {
                            Text(if (seconds > 0) SmartDownloads.durationLabel(seconds) else "Days of music", style = MaterialTheme.typography.titleMedium, modifier = Modifier.weight(1f))
                            Column(horizontalAlignment = Alignment.End) {
                                if (!canRun) Row(verticalAlignment = Alignment.CenterVertically) {
                                    Icon(Icons.Rounded.WarningAmber, null, Modifier.size(14.dp)); Text(" Not enough free space", style = MaterialTheme.typography.labelSmall)
                                }
                                Text("${bytesLabel(storage.free)} Free", style = MaterialTheme.typography.labelSmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
                            }
                        }
                        Text(bytesLabel(budget), style = MaterialTheme.typography.labelLarge, color = MaterialTheme.colorScheme.primary, modifier = Modifier.padding(top = 12.dp))
                        Slider(value = SmartDownloads.sliderPosition(budget, max).toFloat(), onValueChange = { a.setBudget(SmartDownloads.sliderValue(it.toDouble(), max)) })
                        Text("${bytesLabel(storage.total)} Total", style = MaterialTheme.typography.labelSmall, color = MaterialTheme.colorScheme.onSurfaceVariant, modifier = Modifier.align(Alignment.End))
                        if (seconds > 0) Text(SmartDownloads.funLine(seconds, funPick), style = MaterialTheme.typography.bodyMedium, textAlign = TextAlign.Center,
                            modifier = Modifier.fillMaxWidth().padding(top = 12.dp))
                    }
                }
                Section("QUALITY")
                Card(colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surfaceContainerHigh)) {
                    Column(Modifier.fillMaxWidth().padding(20.dp)) {
                        Text(quality.arcLabel(), style = MaterialTheme.typography.titleMedium)
                        val order = listOf(Quality.Lossy, Quality.LossyHigh, Quality.Cd, Quality.Original)
                        Slider(value = order.indexOf(quality).toFloat(), onValueChange = { a.setQuality(order[Math.round(it).coerceIn(0, 3)]) }, valueRange = 0f..3f, steps = 2)
                    }
                }
            }
            if (w.twoPane) Row(Modifier.fillMaxSize().padding(horizontal = 16.dp), horizontalArrangement = Arrangement.spacedBy(16.dp)) {
                Column(Modifier.weight(1f).verticalScroll(rememberScrollState())) { status() }
                Column(Modifier.weight(1f).verticalScroll(rememberScrollState())) { storageCard() }
            } else Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(horizontal = 16.dp)) { status(); storageCard() }
        }
    }
    if (confirmOff) AlertDialog(onDismissRequest = { confirmOff = false }, title = { Text("Turn off Smart Downloads") },
        text = { Text("This will remove all smart downloads. Anything you've manually downloaded or kept will be preserved. Are you sure?") },
        dismissButton = { TextButton(onClick = { confirmOff = false }) { Text("Cancel") } },
        confirmButton = { TextButton(onClick = { confirmOff = false; a.setSmart(false) }) { Text("Turn off") } })
}

@Composable private fun Section(t: String) = Text(t, Modifier.padding(top = 20.dp, bottom = 8.dp), style = MaterialTheme.typography.labelLarge, color = MaterialTheme.colorScheme.onSurfaceVariant)
