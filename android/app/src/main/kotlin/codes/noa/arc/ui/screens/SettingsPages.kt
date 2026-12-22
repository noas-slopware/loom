package codes.noa.arc.ui.screens

import androidx.compose.animation.animateColorAsState
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.rounded.ArrowBack
import androidx.compose.material.icons.rounded.DragHandle
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.ListItem
import androidx.compose.material3.ListItemDefaults
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TopAppBar
import androidx.compose.material3.TopAppBarDefaults
import androidx.compose.material3.rememberTopAppBarState
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.nestedscroll.nestedScroll
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.unit.dp
import codes.noa.arc.data.UserSettings
import codes.noa.arc.proto.BrowseSettings
import codes.noa.arc.ui.components.reorderHandle
import codes.noa.arc.ui.components.reorderable
import codes.noa.arc.ui.components.rememberReorderState

/** Editorial sources in ARC's page order: the enabled ones in priority order, then the others in ARC's order. */
fun editorialOrder(enabled: List<String>): List<String> {
    val all = BrowseSettings.ALL_EDITORIAL_SOURCES.map { it.first }
    val on = enabled.filter { it in all }
    return on + all.filter { it !in on }
}

/** A source switched on joins the end of the priority list; switched off, it leaves it. */
fun toggleSource(enabled: List<String>, id: String): List<String> = if (id in enabled) enabled - id else enabled + id

/** The languages ARC lists for names (no Simple English, Brazilian Portuguese or Egyptian Arabic there). */
val NAME_LANGUAGES: Map<String, String> = BrowseSettings.LANGUAGE_NAMES.filterKeys { it !in setOf("en-simple", "pt-br", "ar-eg") }

/** Languages in ARC's page order: the ones read first by priority, then the others by their own name. */
fun languageOrder(read: List<String>): List<String> = read + NAME_LANGUAGES.keys.filter { it !in read }.sortedBy { NAME_LANGUAGES[it] }

/** A language switched on joins the end of the priority list; the last one read cannot be switched off. */
fun toggleLanguage(read: List<String>, id: String): List<String> = when {
    id !in read -> read + id
    read.size <= 1 -> read
    else -> read - id
}

/**
 * Settings > BROWSING > Editorial sources (set_editorial): serif title, ARC's intro, one row per source with a drag
 * handle, the caps language overline, the source name and a switch. Enabled sources first in priority order (drag the
 * handle to reorder them); disabled ones after, their handles dimmed.
 */
@Composable
fun EditorialSourcesScreen(s: UserSettings, onBack: () -> Unit, onChange: ((UserSettings) -> UserSettings) -> Unit) {
    val names = BrowseSettings.ALL_EDITORIAL_SOURCES.toMap()
    PriorityPage("Editorial sources", "Roon can display long form text like album descriptions and artist biographies from multiple sources.",
        onBack, order = editorialOrder(s.editorialSources), enabled = s.editorialSources.toSet(), lockedLast = false,
        overline = { editorialLanguage(it) }, label = { names[it] ?: it },
        onToggle = { id -> onChange { st -> st.copy(editorialSources = toggleSource(st.editorialSources, id)) } },
        onReorder = { ids -> onChange { st -> st.copy(editorialSources = ids) } })
}

/**
 * Settings > BROWSING > Language preferences for names (set_namelang): title, ARC's intro, one row per language in its
 * own name with a drag handle and a switch. The languages read first by priority (drag to reorder); the last one read
 * is dimmed and cannot be turned off.
 */
@Composable
fun NameLanguagesScreen(s: UserSettings, onBack: () -> Unit, onChange: ((UserSettings) -> UserSettings) -> Unit) {
    PriorityPage("Language preferences for names",
        "Roon will try to display album and artist names in the languages you can read. Tell us which languages you can read and prioritize the languages you’re most comfortable with.",
        onBack, order = languageOrder(s.languages), enabled = s.languages.toSet(), lockedLast = true,
        overline = null, label = { NAME_LANGUAGES[it] ?: BrowseSettings.LANGUAGE_NAMES[it] ?: it },
        onToggle = { id -> onChange { st -> st.copy(languages = toggleLanguage(st.languages, id)) } },
        onReorder = { ids -> onChange { st -> st.copy(languages = ids) } })
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
private fun PriorityPage(title: String, intro: String, onBack: () -> Unit, order: List<String>, enabled: Set<String>, lockedLast: Boolean,
                         overline: ((String) -> String)?, label: (String) -> String, onToggle: (String) -> Unit, onReorder: (List<String>) -> Unit) {
    val list = rememberLazyListState()
    val on = order.filter { it in enabled }
    // Only the enabled rows move, and only among themselves; the order goes out once, on drop.
    val reorder = rememberReorderState(list, on, movable = { it in enabled }) { keys -> onReorder(keys.map { it as String }) }
    val rows = reorder.keys.map { it as String } + order.filter { it !in enabled }
    val scroll = TopAppBarDefaults.pinnedScrollBehavior(rememberTopAppBarState())
    Column(Modifier.fillMaxSize().nestedScroll(scroll.nestedScrollConnection)) {
        TopAppBar(title = { if (list.firstVisibleItemIndex > 0) Text(title) },
            navigationIcon = { IconButton(onClick = onBack) { Icon(Icons.AutoMirrored.Rounded.ArrowBack, "Back") } },
            scrollBehavior = scroll, colors = TopAppBarDefaults.topAppBarColors(containerColor = MaterialTheme.colorScheme.surface))
        run {
            LazyColumn(Modifier.fillMaxSize(), state = list, contentPadding = PaddingValues(bottom = 32.dp), horizontalAlignment = Alignment.CenterHorizontally) {
                item(key = "head") {
                    Column(Modifier.widthIn(max = 720.dp).fillMaxWidth().padding(horizontal = 24.dp).padding(bottom = 12.dp)) {
                        Text(title, style = MaterialTheme.typography.headlineMedium, fontFamily = FontFamily.Serif)
                        Text(intro, Modifier.padding(top = 12.dp), style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.onSurfaceVariant)
                    }
                }
                items(rows, key = { it }) { id ->
                    val isOn = id in enabled
                    val locked = lockedLast && isOn && enabled.size == 1
                    val held = reorder.dragging == id
                    val bg by animateColorAsState(if (held) MaterialTheme.colorScheme.surfaceContainerHighest else Color.Transparent,
                        MaterialTheme.motionScheme.fastEffectsSpec(), label = "held")
                    Surface(reorderable(reorder, id).widthIn(max = 720.dp).fillMaxWidth().padding(horizontal = 8.dp),
                        shape = MaterialTheme.shapes.large, color = bg) {
                        ListItem(
                            overlineContent = overline?.let { o -> { Text(o(id)) } },
                            headlineContent = { Text(label(id), color = if (locked) MaterialTheme.colorScheme.onSurfaceVariant else MaterialTheme.colorScheme.onSurface) },
                            leadingContent = {
                                Icon(Icons.Rounded.DragHandle, if (isOn) "Reorder" else null,
                                    Modifier.reorderHandle(reorder, id, enabled = isOn && on.size > 1).padding(8.dp),
                                    tint = if (isOn && !locked) MaterialTheme.colorScheme.onSurfaceVariant else MaterialTheme.colorScheme.outlineVariant)
                            },
                            trailingContent = { Switch(checked = isOn, onCheckedChange = { onToggle(id) }, enabled = !locked) },
                            colors = ListItemDefaults.colors(containerColor = Color.Transparent),
                            modifier = Modifier.clickable(enabled = !locked) { onToggle(id) },
                        )
                    }
                }
            }
        }
    }
}
