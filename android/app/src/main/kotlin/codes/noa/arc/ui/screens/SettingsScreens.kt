package codes.noa.arc.ui.screens

import androidx.compose.foundation.clickable
import androidx.compose.foundation.selection.toggleable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.LazyRow
import androidx.compose.foundation.lazy.items
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.rounded.ArrowBack
import androidx.compose.material.icons.rounded.Add
import androidx.compose.material.icons.rounded.Download
import androidx.compose.material.icons.rounded.Settings
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.ExperimentalMaterial3ExpressiveApi
import androidx.compose.material3.FilledTonalButton
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.ListItem
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedCard
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TopAppBar
import androidx.compose.material3.TopAppBarDefaults
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import codes.noa.arc.data.ConnState
import codes.noa.arc.data.UserSettings
import codes.noa.arc.proto.BrowseSettings
import codes.noa.arc.proto.Quality
import codes.noa.arc.player.usb.DsdMode
import codes.noa.arc.player.usb.UsbDacState
import codes.noa.arc.player.usb.UsbPermission
import androidx.compose.material3.Surface
import codes.noa.arc.ui.components.Adaptive
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Checkbox
import androidx.compose.material3.RadioButton
import codes.noa.arc.ui.Actions
import codes.noa.arc.ui.components.EmptyState
import codes.noa.arc.ui.theme.ThemeMode

fun Quality.label() = arcLabel()

/** Editorial sources and their language overline ("ENGLISH | TiVo album reviews", set_editorial). */
fun editorialLanguage(id: String): String = (BrowseSettings.LANGUAGE_NAMES[id.substringAfter(':')] ?: id.substringAfter(':')).uppercase()

private sealed interface Picker {
    data class Choice(val title: String, val options: List<Pair<String, String>>, val current: String, val set: (String) -> Unit) : Picker
    data object UiLanguage : Picker
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun SettingsScreen(
    s: UserSettings, conn: ConnState, version: String, actions: Actions,
    onChange: ((UserSettings) -> UserSettings) -> Unit = {}, onImportConstants: () -> Unit = {}, onDisconnect: () -> Unit = {},
    onRefreshKeys: () -> Unit = {}, usb: UsbDacState = UsbDacState(),
    /** Volume leveling: ARC's device preference (`TransportPreferences.volumeLevelType`, default Auto); a change also goes to the MUSE preset [impl]. */
    leveling: String = s.volumeLeveling, onLeveling: (String) -> Unit = {},
    storage: codes.noa.arc.data.StorageLine = codes.noa.arc.data.StorageLine(0, 0, 0),
    onRemoveAllDownloads: () -> Unit = {}, onSmartDownloads: () -> Unit = {},
    /** Editorial sources and Language preferences for names open ARC's full pages. */
    onEditorialSources: () -> Unit = {}, onNameLanguages: () -> Unit = {}, onLicenses: () -> Unit = {},
) {
    var removeAll by remember { mutableStateOf(false) }
    var confirm by remember { mutableStateOf(false) }
    var qualityPicker by remember { mutableStateOf<Boolean?>(null) }
    var picker by remember { mutableStateOf<Picker?>(null) }
    val core = conn.coreName ?: "Roon Server"
    val yes = "true"; val no = "false"
    fun choice(title: String, options: List<Pair<String, String>>, current: String, set: (String) -> Unit) { picker = Picker.Choice(title, options, current, set) }
    val left: @Composable () -> Unit = {
        Header("ROON SERVER")
        Card(Modifier.fillMaxWidth().padding(horizontal = 16.dp), shape = MaterialTheme.shapes.extraLarge,
            colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surfaceContainerHigh)) {
            Column(Modifier.padding(20.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
                Text(core, style = MaterialTheme.typography.titleLarge, fontWeight = FontWeight.SemiBold)
                Text("Loom ARC $version", style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.onSurfaceVariant)
                conn.email?.let { Text("Signed in as $it", style = MaterialTheme.typography.bodyMedium) }
                StatusRow("Connection", if (conn.endpoint != null) "Connected" else "Not connected")
                StatusRow("Cloud", if (conn.signedIn) "Signed in" else "Signed out")
                StatusRow("Roon Server", if (conn.endpoint != null) "Online and ready" else "Offline")
            }
        }
        Header("PROFILE")
        Row1("Profile", conn.profileName ?: "None")
        Toggle("Offline mode", s.offlineMode) { v -> onChange { it.copy(offlineMode = v) } }
        Header("BROWSING")
        // set_theme: Dark, Light, Device theme.
        Row1("Theme", when (s.theme) { ThemeMode.System -> "Device theme"; ThemeMode.Light -> "Light"; ThemeMode.Dark -> "Dark" }) {
            choice("Theme", listOf("Dark" to ThemeMode.Dark.name, "Light" to ThemeMode.Light.name, "Device theme" to ThemeMode.System.name), s.theme.name) { v ->
                onChange { it.copy(theme = ThemeMode.valueOf(v)) } }
        }
        Toggle("Show hidden tracks and albums", s.showHidden) { v -> onChange { it.copy(showHidden = v) } }
        Toggle("Folder browser shows cover art", s.folderCoverArt) { v -> onChange { it.copy(folderCoverArt = v) } }
        val dates = listOf("Original release date" to BrowseSettings.ORIGINAL_RELEASE_DATE, "Release date" to BrowseSettings.RELEASE_DATE)
        Row1("Album dates for sorting", if (s.albumDates == BrowseSettings.RELEASE_DATE) "Release date" else "Original release date") {
            choice("Album dates for sorting", dates, s.albumDates) { v -> onChange { it.copy(albumDates = v) } }
        }
        val names = listOf("First name" to no, "Last name" to yes)
        Row1("Name for artist sorting", if (s.artistsByLastName) "Last name" else "First name") {
            choice("Name for artist sorting", names, s.artistsByLastName.toString()) { v -> onChange { it.copy(artistsByLastName = v == yes) } }
        }
        Row1("Name for composer sorting", if (s.composersByLastName) "Last name" else "First name") {
            choice("Name for composer sorting", names, s.composersByLastName.toString()) { v -> onChange { it.copy(composersByLastName = v == yes) } }
        }
        Row1("Name for compilation sorting", if (s.compilationsByAlbumTitle) "Use album title" else "Use \"Various artists\"") {
            choice("Name for compilation sorting", listOf("Use album title" to yes, "Use \"Various artists\"" to no), s.compilationsByAlbumTitle.toString()) { v ->
                onChange { it.copy(compilationsByAlbumTitle = v == yes) } }
        }
        // ARC's rows: the name and a trailing "Edit"; each opens its own page.
        EditRow("Editorial sources", onEditorialSources)
        EditRow("Language preferences for names", onNameLanguages)
    }
    val right: @Composable () -> Unit = {
        Header("LISTEN LATER")
        Toggle("Show Listen Later on Home", s.showListenLater) { v -> onChange { it.copy(showListenLater = v) } }
        Header("PLAYBACK")
        Toggle("Automatically pick best quality", s.autoQuality) { v -> onChange { it.copy(autoQuality = v) } }
        // Off: the WiFi and Cellular choices (set_quality_wifi), defaults Original Format / Balanced.
        if (!s.autoQuality) {
            Row1("WiFi", s.streamingQuality.label()) { qualityPicker = false }
            Row1("Cellular", s.cellularQuality.label()) { qualityPicker = true }
        }
        Row1("Volume leveling", leveling.replaceFirstChar { it.uppercase() }) {
            choice("Volume leveling", listOf("Off" to "off", "Auto" to "auto", "Track" to "track", "Album" to "album"), leveling) { v -> onLeveling(v) }
        }
        Row1("DSD Playback Strategy", DsdMode.of(s.dsdStrategy).label) {
            choice("DSD Playback Strategy", DsdMode.entries.map { it.label to it.key }, DsdMode.of(s.dsdStrategy).key) { v -> onChange { it.copy(dsdStrategy = v) } }
        }
        BitPerfectToggle(s.bitPerfect) { v -> onChange { it.copy(bitPerfect = v) } }
        UsbDriverToggle(s.usbDriver, usb) { v -> onChange { it.copy(usbDriver = v) } }
        Header("ROON RADIO")
        Toggle("Filter explicit content in Roon Radio", s.radioExplicitFilter) { v -> onChange { it.copy(radioExplicitFilter = v) } }
        Toggle("Limit Roon Radio to library", s.radioLibraryOnly) { v -> onChange { it.copy(radioLibraryOnly = v) } }
        Header("DOWNLOADS")
        Toggle("Download on Wi-Fi only", s.downloadWifiOnly) { v -> onChange { it.copy(downloadWifiOnly = v) } }
        Row1("Download quality", s.downloadQuality.label()) {
            choice("Download quality", Quality.entries.reversed().map { it.label() to it.wire }, s.downloadQuality.wire) { v -> onChange { it.copy(downloadQuality = Quality.entries.first { q -> q.wire == v }) } }
        }
        Row1("Smart Downloads", if (s.smartDownloads) "On · Configure" else "Configure", onClick = onSmartDownloads)
        Text("Internal Storage | Used · ${bytesLabel(storage.used)} | Roon · ${bytesLabel(storage.roon)} | Free · ${bytesLabel(storage.free)}",
            Modifier.padding(horizontal = 20.dp, vertical = 8.dp), style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
        Row1("Remove all downloads from device", null) { removeAll = true }
        Header("CAR LIBRARY SORT")
        val albums = listOf("A-Z by artist" to "alphabetical", "Recently added" to "recentlyAdded", "Most played" to "mostPlayed")
        Row1("Albums", albums.first { it.second == s.carAlbums }.first) { choice("Albums", albums, s.carAlbums) { v -> onChange { it.copy(carAlbums = v) } } }
        val artists = listOf("A-Z by name" to "name", "Most played" to "mostPlayed")
        Row1("Artists", artists.first { it.second == s.carArtists }.first) { choice("Artists", artists, s.carArtists) { v -> onChange { it.copy(carArtists = v) } } }
        val pls = listOf("A-Z by name" to "name", "Track count" to "trackCount", "Length" to "length", "Date modified" to "dateModified")
        Row1("Playlists", pls.first { it.second == s.carPlaylists }.first) { choice("Playlists", pls, s.carPlaylists) { v -> onChange { it.copy(carPlaylists = v) } } }
        Header("ABOUT")
        Row1("Software version", version)
        Row1("Open source licenses", null, onClick = onLicenses)
        // App constants come from Roon's public ARC download (doc 14); a refresh checks it again, a file stays the fallback.
        Row1("App keys", if (conn.download != null) "Updating..." else "Update from the ARC download", onClick = onRefreshKeys)
        Toggle("Use the early access ARC download", s.earlyAccessApk) { v -> onChange { it.copy(earlyAccessApk = v) } }
        Row1("App constants", "Import from file", onClick = onImportConstants)
        Row1("Disconnect from $core", null) { confirm = true }
    }
    Column(Modifier.fillMaxSize()) {
        TopAppBar(title = { Text("Settings") }, navigationIcon = { IconButton(onClick = actions.back) { Icon(Icons.AutoMirrored.Rounded.ArrowBack, "Back") } },
            // The app LANGUAGE at the right of the title (settings_0: "English").
            actions = { TextButton(onClick = { picker = Picker.UiLanguage }) { Text(BrowseSettings.UI_LANGUAGES.firstOrNull { it.first == s.uiLanguage }?.second ?: s.uiLanguage) } },
            colors = TopAppBarDefaults.topAppBarColors(containerColor = MaterialTheme.colorScheme.surface))
        Adaptive { w ->
            // Main screen: the settings groups in two columns instead of one very wide list.
            if (w.twoPane) Row(Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(bottom = 32.dp, start = 8.dp, end = 8.dp)) {
                Column(Modifier.weight(1f)) { left() }
                Column(Modifier.weight(1f)) { right() }
            } else LazyColumn(contentPadding = PaddingValues(bottom = 32.dp)) { item { left(); right() } }
        }
    }
    qualityPicker?.let { cell ->
        AlertDialog(onDismissRequest = { qualityPicker = null }, confirmButton = { TextButton(onClick = { qualityPicker = null }) { Text("Done") } },
            title = { Text(if (cell) "Cellular" else "WiFi") },
            text = {
                Column { listOf(Quality.Original, Quality.Cd, Quality.LossyHigh, Quality.Lossy).forEach { q ->
                    ListItem(headlineContent = { Text(q.label()) }, leadingContent = { RadioButton(selected = q == (if (cell) s.cellularQuality else s.streamingQuality), onClick = null) }, colors = InDialog, modifier = Modifier.clickable {
                        onChange { if (cell) it.copy(cellularQuality = q) else it.copy(streamingQuality = q) }; qualityPicker = null
                    })
                } }
            })
    }
    when (val p = picker) {
        is Picker.Choice -> AlertDialog(onDismissRequest = { picker = null }, confirmButton = { TextButton(onClick = { picker = null }) { Text("Done") } },
            title = { Text(p.title) },
            text = { Column { p.options.forEach { (label, v) ->
                ListItem(headlineContent = { Text(label) }, leadingContent = { RadioButton(selected = v == p.current, onClick = null) }, colors = InDialog,
                    modifier = Modifier.clickable { p.set(v); picker = null })
            } } })
        Picker.UiLanguage -> AlertDialog(onDismissRequest = { picker = null }, confirmButton = { TextButton(onClick = { picker = null }) { Text("Done") } },
            title = { Text("LANGUAGE") },
            text = { Column(Modifier.verticalScroll(rememberScrollState())) {
                Text("Roon sends genres and other texts in this language; Loom's own texts stay English.", style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant)
                BrowseSettings.UI_LANGUAGES.forEach { (id, label) ->
                    ListItem(headlineContent = { Text(label) }, leadingContent = { RadioButton(selected = id == s.uiLanguage, onClick = null) }, colors = InDialog,
                        modifier = Modifier.clickable { onChange { it.copy(uiLanguage = id) }; picker = null })
                }
            } })
        null -> {}
    }
    if (removeAll) AlertDialog(onDismissRequest = { removeAll = false }, title = { Text("Delete all downloads") },
        text = { Text("Every downloaded track will be removed from your downloads.") },
        dismissButton = { TextButton(onClick = { removeAll = false }) { Text("Cancel") } },
        confirmButton = { TextButton(onClick = { removeAll = false; onRemoveAllDownloads() }) { Text("Delete all downloads") } })
    if (confirm) AlertDialog(
        onDismissRequest = { confirm = false },
        text = { Text("This will disconnect you from $core. Continue?") },
        dismissButton = { TextButton(onClick = { confirm = false }) { Text("Cancel") } },
        confirmButton = { TextButton(onClick = { confirm = false; onDisconnect() }) { Text("Disconnect") } },
    )
}

/** ARC's "Enable USB Driver" with its BETA label; below it, what the driver is doing. */
@Composable private fun BitPerfectToggle(on: Boolean, set: (Boolean) -> Unit) = ListItem(
    headlineContent = { Text("Bit-perfect output") },
    supportingContent = { Text("For music players with a good DAC inside. The built-in output gets every file at its own rate and depth, without MUSE or volume leveling. Most phones resample it anyway.") },
    trailingContent = { Switch(checked = on, onCheckedChange = null) },
    modifier = Modifier.toggleable(value = on, role = androidx.compose.ui.semantics.Role.Switch, onValueChange = set),
)

@Composable private fun UsbDriverToggle(on: Boolean, usb: UsbDacState, set: (Boolean) -> Unit) {
    val status = if (!on) null else usbStatus(usb)
    ListItem(
        headlineContent = {
            Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                Text("Enable USB Driver")
                Surface(shape = MaterialTheme.shapes.small, color = MaterialTheme.colorScheme.secondaryContainer) {
                    Text("BETA", Modifier.padding(horizontal = 6.dp, vertical = 2.dp), style = MaterialTheme.typography.labelSmall,
                        color = MaterialTheme.colorScheme.onSecondaryContainer)
                }
            }
        },
        supportingContent = status?.let { { Text(it) } },
        trailingContent = { Switch(checked = on, onCheckedChange = null) },
        modifier = Modifier.toggleable(value = on, role = androidx.compose.ui.semantics.Role.Switch, onValueChange = set),
    )
}

/** One line on the driver's state (settings, signal path). */
fun usbStatus(usb: UsbDacState): String {
    usb.error?.let { return it }
    usb.active?.let { return "Playing to ${it.name} · ${it.versionLabel}" }
    usb.devices.firstOrNull { it.permission == UsbPermission.Requesting }?.let { return "Waiting for USB access to ${it.product ?: it.id}" }
    usb.devices.firstOrNull { it.permission == UsbPermission.Rejected }?.let { return "USB access to ${it.product ?: it.id} was denied. Reconnect it to ask again." }
    if (usb.devices.isNotEmpty()) return "Opening ${usb.devices.first().product ?: usb.devices.first().id}"
    return "No USB DAC connected"
}

// 16 dp: the list items' text starts there (20 put every section title 4 dp off the rows under it).
@Composable private fun Header(t: String) = Text(t, Modifier.padding(start = 16.dp, top = 24.dp, bottom = 8.dp), style = MaterialTheme.typography.labelLarge, color = MaterialTheme.colorScheme.primary)
@Composable private fun StatusRow(k: String, v: String) = Row { Text(k, Modifier.weight(1f), style = MaterialTheme.typography.bodyMedium); Text(v, style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.primary) }
@Composable private fun Row1(t: String, v: String?, onClick: (() -> Unit)? = null) =
    ListItem(headlineContent = { Text(t) }, supportingContent = v?.let { { Text(it) } }, modifier = if (onClick != null) Modifier.clickable(onClick = onClick) else Modifier)
@Composable private fun EditRow(t: String, onClick: () -> Unit) =
    ListItem(headlineContent = { Text(t) }, trailingContent = { Text("Edit", style = MaterialTheme.typography.labelLarge, color = MaterialTheme.colorScheme.primary) },
        modifier = Modifier.clickable(onClick = onClick))
/** The whole row switches (not only the switch's own 48 dp), as M3 list items with a switch do. */
@Composable private fun Toggle(t: String, v: Boolean, enabled: Boolean = true, on: (Boolean) -> Unit) =
    ListItem(headlineContent = { Text(t) }, trailingContent = { Switch(checked = v, onCheckedChange = null, enabled = enabled) },
        modifier = Modifier.toggleable(value = v, enabled = enabled, role = androidx.compose.ui.semantics.Role.Switch, onValueChange = on))

/** Rows on a dialog's own surface. */
private val InDialog @Composable get() = androidx.compose.material3.ListItemDefaults.colors(containerColor = androidx.compose.ui.graphics.Color.Transparent)
