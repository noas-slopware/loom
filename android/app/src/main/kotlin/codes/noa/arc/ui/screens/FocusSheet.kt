package codes.noa.arc.ui.screens

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.LazyRow
import androidx.compose.foundation.lazy.items
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.Close
import androidx.compose.material.icons.rounded.ExpandLess
import androidx.compose.material.icons.rounded.ExpandMore
import androidx.compose.material.icons.rounded.JoinFull
import androidx.compose.material.icons.rounded.Tune
import androidx.compose.material3.Button
import androidx.compose.material3.Checkbox
import androidx.compose.material3.FilledTonalButton
import androidx.compose.material3.FilterChip
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.IconToggleButton
import androidx.compose.material3.InputChip
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import codes.noa.arc.ui.model.FocusInfoUi
import codes.noa.arc.ui.model.FocusState

/**
 * Focus (focus_0, focus_mid, focus_1, focus_sel): full-height sheet, title with the sliders icon and X; chips for what is
 * selected; collapsible sections in ARC's order with the Core's live counts (top 3, then View more); footer Reset |
 * Apply (N), N from `/focus/albumbrowser` for the current selection. [onChange] re-queries; [info] null while it runs.
 */
@OptIn(ExperimentalLayoutApi::class)
@Composable
fun FocusSheetContent(state: FocusState, info: FocusInfoUi?, onChange: (FocusState) -> Unit, onApply: () -> Unit, onReset: () -> Unit, onClose: () -> Unit) {
    val open = remember { mutableStateOf(setOf("genres", "date", "performers", "mostPlayed", "played", "added")) }
    val more = remember { mutableStateOf(emptySet<String>()) }
    fun toggle(k: String) { open.value = if (k in open.value) open.value - k else open.value + k }
    Column(Modifier.fillMaxSize()) {
        Row(Modifier.fillMaxWidth().padding(start = 20.dp, end = 8.dp, top = 8.dp), verticalAlignment = Alignment.CenterVertically) {
            Icon(Icons.Rounded.Tune, null); Spacer(Modifier.width(10.dp))
            Text("Focus", style = MaterialTheme.typography.headlineSmall, modifier = Modifier.weight(1f))
            IconButton(onClick = onClose) { Icon(Icons.Rounded.Close, "Close") }
        }
        val chips = state.genres.map { "+ $it" to { onChange(state.copy(genres = state.genres - it)) } } +
            state.performers.map { p -> "+ ${info?.sections?.firstOrNull { it.key == "performers" }?.rows?.firstOrNull { it.value == p }?.label ?: p}" to { onChange(state.copy(performers = state.performers - p)) } } +
            state.types.map { "+ $it" to { onChange(state.copy(types = state.types - it)) } } +
            listOfNotNull(if (state.fromYear != null || state.toYear != null) "${state.fromYear ?: ""}-${state.toYear ?: ""}" to { onChange(state.copy(fromYear = null, toYear = null)) } else null)
        if (chips.isNotEmpty()) LazyRow(contentPadding = PaddingValues(horizontal = 16.dp), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            items(chips) { (l, rm) -> InputChip(selected = true, onClick = rm, label = { Text(l) }, trailingIcon = { Icon(Icons.Rounded.Close, null) }) }
        }
        LazyColumn(Modifier.weight(1f), contentPadding = PaddingValues(bottom = 16.dp)) {
            @Composable fun header(k: String, title: String, anyMode: Boolean? = null, onMode: (() -> Unit)? = null) =
                Row(Modifier.fillMaxWidth().clickable { toggle(k) }.padding(start = 20.dp, end = 12.dp, top = 12.dp, bottom = 4.dp), verticalAlignment = Alignment.CenterVertically) {
                    Text(title, style = MaterialTheme.typography.titleMedium, fontWeight = FontWeight.SemiBold)
                    if (anyMode != null && onMode != null) IconToggleButton(checked = anyMode, onCheckedChange = { onMode() }) { Icon(Icons.Rounded.JoinFull, if (anyMode) "Match any" else "Match all") }
                    Spacer(Modifier.weight(1f)); Icon(if (k in open.value) Icons.Rounded.ExpandLess else Icons.Rounded.ExpandMore, null)
                }
            fun checks(k: String, title: String, sel: Set<String>, set: (Set<String>) -> FocusState, any: Boolean? = null, mode: (() -> FocusState)? = null) {
                val rows = info?.sections?.firstOrNull { it.key == k }?.rows.orEmpty()
                if (rows.isEmpty() && sel.isEmpty()) return
                item { header(k, title, any, mode?.let { m -> { onChange(m()) } }) }
                if (k !in open.value) return
                val shown = if (k in more.value) rows else rows.take(3)
                items(shown, key = { "$k:${it.value}" }) { r ->
                    Row(Modifier.fillMaxWidth().clickable { onChange(set(if (r.value in sel) sel - r.value else sel + r.value)) }.padding(horizontal = 8.dp), verticalAlignment = Alignment.CenterVertically) {
                        Checkbox(checked = r.value in sel, onCheckedChange = null, modifier = Modifier.padding(12.dp)); Text("${r.label} (${r.count})")
                    }
                }
                if (rows.size > 3 && k !in more.value) item { TextButton(onClick = { more.value = more.value + k }, Modifier.padding(start = 12.dp)) { Text("View more") } }
            }
            fun periodChips(k: String, title: String, cur: Int?, set: (Int?) -> FocusState) {
                item { header(k, title) }
                if (k in open.value) item {
                    FlowRow(Modifier.padding(horizontal = 20.dp), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        FocusState.PERIODS.forEach { (l, d) -> FilterChip(selected = cur == d && (d != null || cur == null), onClick = { onChange(set(d)) }, label = { Text(l) }) }
                    }
                }
            }
            checks("genres", "Genres", state.genres, { state.copy(genres = it) }, state.genresAny) { state.copy(genresAny = !state.genresAny) }
            item { header("date", "Release date") }
            if ("date" in open.value) item {
                var from by remember(state.fromYear) { mutableStateOf(state.fromYear?.toString() ?: "") }
                var to by remember(state.toYear) { mutableStateOf(state.toYear?.toString() ?: "") }
                Row(Modifier.padding(horizontal = 20.dp), verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    OutlinedTextField(from, { from = it.filter(Char::isDigit).take(4) }, Modifier.weight(1f), label = { Text("From") }, singleLine = true)
                    OutlinedTextField(to, { to = it.filter(Char::isDigit).take(4) }, Modifier.weight(1f), label = { Text("To") }, singleLine = true)
                    FilledTonalButton(onClick = { onChange(state.copy(fromYear = from.toIntOrNull(), toYear = to.toIntOrNull())) }) { Text("Set") }
                }
            }
            checks("performers", "Performers", state.performers, { state.copy(performers = it) }, state.performersAny) { state.copy(performersAny = !state.performersAny) }
            checks("composers", "Composers", state.composers, { state.copy(composers = it) })
            checks("production", "Production", state.production, { state.copy(production = it) })
            item { header("mostPlayed", "Most played") }
            if ("mostPlayed" in open.value) item {
                FlowRow(Modifier.padding(horizontal = 20.dp), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    FocusState.MOST_PLAYED.forEach { n -> FilterChip(selected = state.mostPlayed == n, onClick = { onChange(state.copy(mostPlayed = if (state.mostPlayed == n) null else n)) }, label = { Text("Top $n played") }) }
                }
            }
            periodChips("played", "Played in the last", state.playedDays) { state.copy(playedDays = it) }
            periodChips("added", "Added in the last", state.addedDays) { state.copy(addedDays = it) }
            checks("albumType", "Album Type", state.types, { state.copy(types = it) })
            item { header("other", "Other") }
            if ("other" in open.value) item {
                Column(Modifier.padding(horizontal = 8.dp)) {
                    listOf(Triple("MQA", state.mqa, info?.mqaCount), Triple("Live", state.live, info?.liveCount), Triple("Compilation", state.compilation, info?.compilationCount),
                        Triple("Pick", state.pick, info?.pickCount), Triple("Bootleg", state.bootleg, info?.bootlegCount)).forEach { (l, on, n) ->
                        Row(Modifier.fillMaxWidth().clickable { onChange(when (l) { "MQA" -> state.copy(mqa = !on); "Live" -> state.copy(live = !on); "Compilation" -> state.copy(compilation = !on)
                            "Pick" -> state.copy(pick = !on); else -> state.copy(bootleg = !on) }) }, verticalAlignment = Alignment.CenterVertically) {
                            Checkbox(checked = on, onCheckedChange = null, modifier = Modifier.padding(12.dp)); Text("$l (${n ?: 0})")
                        }
                    }
                }
            }
            checks("labels", "Labels", state.labels, { state.copy(labels = it) })
            checks("storageLocations", "Storage Locations", state.locations, { state.copy(locations = it) })
        }
        Row(Modifier.fillMaxWidth().padding(16.dp), horizontalArrangement = Arrangement.spacedBy(12.dp)) {
            FilledTonalButton(onClick = onReset, Modifier.weight(1f)) { Text("Reset") }
            Button(onClick = onApply, Modifier.weight(1f), enabled = info != null) { Text("Apply (${info?.total ?: "…"})") }
        }
    }
}
