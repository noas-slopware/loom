package codes.noa.arc.data

import android.content.Context
import androidx.datastore.preferences.core.booleanPreferencesKey
import androidx.datastore.preferences.core.edit
import androidx.datastore.preferences.core.stringPreferencesKey
import androidx.datastore.preferences.preferencesDataStore
import codes.noa.arc.proto.BrowseSettings
import codes.noa.arc.proto.Quality
import codes.noa.arc.ui.theme.ThemeMode
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.flow.map

private val Context.dataStore by preferencesDataStore("settings")

data class UserSettings(
    val autoQuality: Boolean = true,
    val streamingQuality: Quality = Quality.Original,
    val cellularQuality: Quality = Quality.LossyHigh,
    /** Download quality (16.6), default Balanced. */
    val downloadQuality: Quality = Quality.LossyHigh,
    val downloadWifiOnly: Boolean = true,
    /** Smart Downloads (17.4): on/off and the budget (`maxTotalContentSize`, default 5 GiB). */
    val smartDownloads: Boolean = false,
    val smartBudget: Long = 5L shl 30,
    /** PROFILE "Offline mode" (`ConnectionPreferences_forceOfflineMode`, 18.1). */
    val offlineMode: Boolean = false,
    /** CAR LIBRARY SORT (21.2): albums alphabetical|recentlyAdded|mostPlayed, artists name|mostPlayed, playlists name|trackCount|length|dateModified. */
    val carAlbums: String = "alphabetical",
    val carArtists: String = "name",
    val carPlaylists: String = "name",
    val theme: ThemeMode = ThemeMode.System,
    val showListenLater: Boolean = true,
    val showHidden: Boolean = false,
    val radioExplicitFilter: Boolean = false,
    val radioLibraryOnly: Boolean = false,
    /** Queue sheet "Roon Radio" switch: start radio when the queue runs out. */
    val autoRadio: Boolean = true,
    // BROWSING (arc-ux.md settings; defaults from ARC's BrowseSettings)
    val albumDates: String = BrowseSettings.ORIGINAL_RELEASE_DATE,
    val artistsByLastName: Boolean = false,
    val composersByLastName: Boolean = true,
    val compilationsByAlbumTitle: Boolean = true,
    val folderCoverArt: Boolean = true,
    val languages: List<String> = listOf("en"),
    val editorialSources: List<String> = BrowseSettings.EDITORIAL_SOURCES,
    /** App constants from the early access ARC download instead of the production one (doc 14.1). */
    val earlyAccessApk: Boolean = false,
    // PLAYBACK, USB DAC (docs/arc-usb.md): ARC's enableUSBDriver_Android, dsdPlaybackStrategy, usbDeviceVolumeLevelTable_Android.
    val usbDriver: Boolean = false,
    /** "Bit-perfect output": the built-in DAC gets every file at its own rate and depth, without MUSE. */
    val bitPerfect: Boolean = false,
    val dsdStrategy: String = "dop",
    /** DAC volume per device ("vvvv:pppp" -> 0..1). */
    val usbVolumes: Map<String, Float> = emptyMap(),
    /** The app LANGUAGE (Settings header): sent as `uiLanguage` (browse settings, /sync); Loom's own texts stay English. */
    val uiLanguage: String = "en",
    /**
     * Settings PLAYBACK "Volume leveling": an app preference on the device, not the MUSE preset ([app]
     * `TransportPreferences.volumeLevelType`, default index 3 = `VolumeLeveling.auto`): off | auto | track | album.
     */
    val volumeLeveling: String = "auto",
    /** Each library browser's sort, direction and Classical only (`<kind>.sort`, `<kind>.flipped`, `<kind>.classical`), and one-time tips (`tip.random`). */
    val browserPrefs: Map<String, String> = emptyMap(),
) {
    /** What every Core request sends as `browseSettings`. */
    fun browse() = BrowseSettings(
        orderAlbumsByDate = albumDates, orderArtistsByLastFirstName = artistsByLastName, orderComposersByLastFirstName = composersByLastName,
        orderVariousArtistsAlbumsByAlbumTitle = compilationsByAlbumTitle, includeHiddenItems = showHidden,
        languages = languages, contentSources = editorialSources, uiLanguage = uiLanguage,
    )
}

/** Non-secret preferences (DataStore). */
class SettingsStore(private val ctx: Context) {
    private object K {
        val auto = booleanPreferencesKey("auto_quality"); val q = stringPreferencesKey("quality"); val cq = stringPreferencesKey("cell_quality")
        val dq = stringPreferencesKey("download_quality2"); val wifi = booleanPreferencesKey("download_wifi_only")
        val smart = booleanPreferencesKey("smart_downloads"); val smartBudget = stringPreferencesKey("smart_budget"); val offline = booleanPreferencesKey("offline_mode")
        val carAlbums = stringPreferencesKey("car_albums"); val carArtists = stringPreferencesKey("car_artists"); val carPlaylists = stringPreferencesKey("car_playlists")
        val theme = stringPreferencesKey("theme"); val ll = booleanPreferencesKey("listen_later_home")
        val hidden = booleanPreferencesKey("show_hidden"); val rex = booleanPreferencesKey("radio_explicit"); val rlib = booleanPreferencesKey("radio_library")
        val auto_radio = booleanPreferencesKey("auto_radio"); val dates = stringPreferencesKey("album_dates")
        val artLast = booleanPreferencesKey("artists_last_name"); val compLast = booleanPreferencesKey("composers_last_name")
        val vaTitle = booleanPreferencesKey("compilations_by_title"); val folderArt = booleanPreferencesKey("folder_cover_art")
        val langs = stringPreferencesKey("languages"); val sources = stringPreferencesKey("editorial_sources")
        val early = booleanPreferencesKey("early_access_apk")
        val usb = booleanPreferencesKey("usb_driver"); val bitPerfect = booleanPreferencesKey("bit_perfect"); val dsd = stringPreferencesKey("dsd_strategy"); val usbVol = stringPreferencesKey("usb_volumes")
        val uiLang = stringPreferencesKey("ui_language"); val vl = stringPreferencesKey("volume_level_type"); val browsers = stringPreferencesKey("browser_prefs")
    }

    val flow: Flow<UserSettings> = ctx.dataStore.data.map { p -> read(p) }

    private fun read(p: androidx.datastore.preferences.core.Preferences): UserSettings =
        UserSettings(
            autoQuality = p[K.auto] ?: true,
            streamingQuality = p[K.q]?.let { v -> Quality.entries.firstOrNull { it.wire == v } } ?: Quality.Original,
            cellularQuality = p[K.cq]?.let { v -> Quality.entries.firstOrNull { it.wire == v } } ?: Quality.LossyHigh,
            downloadQuality = p[K.dq]?.let { v -> Quality.entries.firstOrNull { it.wire == v } } ?: Quality.LossyHigh, downloadWifiOnly = p[K.wifi] ?: true,
            smartDownloads = p[K.smart] ?: false, smartBudget = p[K.smartBudget]?.toLongOrNull() ?: (5L shl 30), offlineMode = p[K.offline] ?: false,
            carAlbums = p[K.carAlbums] ?: "alphabetical", carArtists = p[K.carArtists] ?: "name", carPlaylists = p[K.carPlaylists] ?: "name",
            theme = p[K.theme]?.let { v -> ThemeMode.entries.firstOrNull { it.name == v } } ?: ThemeMode.System,
            showListenLater = p[K.ll] ?: true, showHidden = p[K.hidden] ?: false,
            radioExplicitFilter = p[K.rex] ?: false, radioLibraryOnly = p[K.rlib] ?: false,
            autoRadio = p[K.auto_radio] ?: true, albumDates = p[K.dates] ?: BrowseSettings.ORIGINAL_RELEASE_DATE,
            artistsByLastName = p[K.artLast] ?: false, composersByLastName = p[K.compLast] ?: true,
            compilationsByAlbumTitle = p[K.vaTitle] ?: true, folderCoverArt = p[K.folderArt] ?: true,
            languages = p[K.langs]?.split(',')?.filter { it.isNotBlank() }?.ifEmpty { null } ?: listOf("en"),
            // An empty string means "all sources off", which is a valid choice. Entries are `<source>:<language>`; ones
            // kept before the language was part of them were English.
            editorialSources = p[K.sources]?.split(',')?.filter { it.isNotBlank() }?.map { if (':' in it) it else "$it:en" } ?: BrowseSettings.EDITORIAL_SOURCES,
            earlyAccessApk = p[K.early] ?: false,
            usbDriver = p[K.usb] ?: false, bitPerfect = p[K.bitPerfect] ?: false, dsdStrategy = p[K.dsd] ?: "dop",
            usbVolumes = p[K.usbVol]?.split(';')?.mapNotNull { e -> e.split('=').takeIf { it.size == 2 }?.let { (k, v) -> v.toFloatOrNull()?.let { k to it } } }?.toMap() ?: emptyMap(),
            uiLanguage = p[K.uiLang] ?: "en", volumeLeveling = p[K.vl] ?: "auto",
            browserPrefs = p[K.browsers]?.split(';')?.mapNotNull { e -> e.split('=', limit = 2).takeIf { it.size == 2 }?.let { (k, v) -> k to v } }?.toMap() ?: emptyMap(),
        )

    /**
     * Applies [f] to the stored settings inside one DataStore transaction. [current] (what the screen last showed) is not
     * used: quick changes in a row (switches, a reorder right after a toggle) each build on the previous one instead of
     * on a snapshot that may be one change behind.
     */
    @Suppress("UNUSED_PARAMETER")
    suspend fun update(f: (UserSettings) -> UserSettings, current: UserSettings) {
        ctx.dataStore.edit { p ->
            val n = f(read(p))
            p[K.auto] = n.autoQuality; p[K.q] = n.streamingQuality.wire; p[K.cq] = n.cellularQuality.wire
            p[K.dq] = n.downloadQuality.wire; p[K.wifi] = n.downloadWifiOnly
            p[K.smart] = n.smartDownloads; p[K.smartBudget] = n.smartBudget.toString(); p[K.offline] = n.offlineMode
            p[K.carAlbums] = n.carAlbums; p[K.carArtists] = n.carArtists; p[K.carPlaylists] = n.carPlaylists
            p[K.theme] = n.theme.name; p[K.ll] = n.showListenLater; p[K.hidden] = n.showHidden
            p[K.rex] = n.radioExplicitFilter; p[K.rlib] = n.radioLibraryOnly
            p[K.auto_radio] = n.autoRadio; p[K.dates] = n.albumDates; p[K.artLast] = n.artistsByLastName
            p[K.compLast] = n.composersByLastName; p[K.vaTitle] = n.compilationsByAlbumTitle; p[K.folderArt] = n.folderCoverArt
            p[K.langs] = n.languages.joinToString(","); p[K.sources] = n.editorialSources.joinToString(",")
            p[K.early] = n.earlyAccessApk
            p[K.usb] = n.usbDriver; p[K.bitPerfect] = n.bitPerfect; p[K.dsd] = n.dsdStrategy
            p[K.usbVol] = n.usbVolumes.entries.joinToString(";") { "${it.key}=${it.value}" }
            p[K.uiLang] = n.uiLanguage; p[K.vl] = n.volumeLeveling; p[K.browsers] = n.browserPrefs.entries.joinToString(";") { "${it.key}=${it.value}" }
        }
    }
}

/** ARC's "Automatically pick best quality": Original Format on Wi-Fi and Balanced on mobile data. Off, the choice made for each. */
fun UserSettings.streamQuality(cellular: Boolean): Quality = when {
    autoQuality -> if (cellular) Quality.LossyHigh else Quality.Original
    cellular -> cellularQuality
    else -> streamingQuality
}
