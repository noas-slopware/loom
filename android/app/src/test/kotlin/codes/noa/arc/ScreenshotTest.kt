package codes.noa.arc

import androidx.activity.ComponentActivity
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.ui.unit.dp
import androidx.compose.material.icons.rounded.Download
import androidx.compose.material.icons.rounded.Add
import androidx.compose.material.icons.rounded.CreateNewFolder
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.test.junit4.createAndroidComposeRule
import androidx.compose.ui.test.onNodeWithTag
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.testTag
import androidx.compose.foundation.layout.requiredSize
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.test.core.app.ApplicationProvider
import codes.noa.arc.data.Phase
import codes.noa.arc.data.UserSettings
import codes.noa.arc.player.NowPlaying
import codes.noa.arc.ui.Actions
import codes.noa.arc.ui.ArcShell
import codes.noa.arc.ui.Tab
import codes.noa.arc.ui.components.LocalImageResolver
import codes.noa.arc.ui.screens.AlbumScreen
import codes.noa.arc.ui.screens.CompositionScreen
import codes.noa.arc.ui.screens.FolderBrowserScreen
import codes.noa.arc.ui.screens.FolderScreen
import codes.noa.arc.ui.screens.ListenLaterScreen
import androidx.compose.foundation.layout.widthIn
import codes.noa.arc.ui.screens.ArtistScreen
import codes.noa.arc.ui.screens.BrowserScreen
import codes.noa.arc.ui.screens.DownloadsScreen
import codes.noa.arc.ui.screens.HomeScreen
import codes.noa.arc.ui.screens.LibraryScreen
import codes.noa.arc.ui.screens.MuseScreen
import codes.noa.arc.ui.screens.NowPlayingScreen
import codes.noa.arc.ui.screens.OnboardingActions
import codes.noa.arc.ui.screens.OnboardingScreen
import codes.noa.arc.ui.screens.PlaylistScreen
import codes.noa.arc.ui.screens.QueueSheetContent
import codes.noa.arc.ui.screens.SearchMode
import codes.noa.arc.ui.screens.SearchScreen
import codes.noa.arc.ui.screens.SettingsScreen
import codes.noa.arc.ui.screens.SignalPathContent
import codes.noa.arc.player.usb.DacAlt
import codes.noa.arc.player.usb.DacInfo
import codes.noa.arc.player.usb.UsbDacState
import codes.noa.arc.player.usb.UsbStream
import codes.noa.arc.ui.screens.TrackMenuContent
import codes.noa.arc.ui.screens.CreditsSheetContent
import codes.noa.arc.ui.screens.LyricsSheetContent
import codes.noa.arc.ui.screens.LyricsState
import codes.noa.arc.ui.screens.PickerSheetContent
import codes.noa.arc.ui.screens.PlaylistIcon
import codes.noa.arc.ui.screens.TagIcon
import codes.noa.arc.ui.theme.ArcTheme
import codes.noa.arc.ui.theme.ThemeMode
import coil3.ColorImage
import coil3.ImageLoader
import coil3.SingletonImageLoader
import coil3.annotation.DelicateCoilApi
import coil3.decode.DataSource
import coil3.intercept.Interceptor
import coil3.request.ImageResult
import coil3.request.SuccessResult
import com.github.takahirom.roborazzi.captureRoboImage
import kotlinx.coroutines.Dispatchers
import org.junit.Before
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config
import org.robolectric.annotation.GraphicsMode
import java.io.File

/**
 * Every screen with fixture data, light and dark, on the Galaxy Z Fold8 (SM-F971N): the cover screen (5.5", 1248x1972 px)
 * at the default and at a larger screen zoom, and the unfolded main screen (7.6", 1848x2448 px) in landscape.
 * PNGs go to android/screenshots/<set>-<theme>/<screen>.png.
 * Images are never fetched: a test image loader paints each artwork in a color derived from its key.
 */
// Windows a little larger than the target, so the exact-pixel screen box always fits (2.625 px/dp rounds).
const val FOLD8_COVER = "w475dp-h751dp-420dpi"
const val FOLD8_COVER_ZOOM = "w416dp-h657dp-480dpi"
const val FOLD8_MAIN = "w933dp-h704dp-420dpi"
/** An 11" tablet lying down (2560x1600 at 320 dpi). */
const val TABLET = "w1281dp-h801dp-320dpi"

@Config(sdk = [36], application = TestApp::class, qualifiers = FOLD8_COVER) class Fold8CoverLightScreenshots : ScreenshotTest("fold8-cover", false)
@Config(sdk = [36], application = TestApp::class, qualifiers = FOLD8_COVER) class Fold8CoverDarkScreenshots : ScreenshotTest("fold8-cover", true)
@Config(sdk = [36], application = TestApp::class, qualifiers = FOLD8_COVER_ZOOM) class Fold8CoverZoomLightScreenshots : ScreenshotTest("fold8-cover-zoom", false)
@Config(sdk = [36], application = TestApp::class, qualifiers = FOLD8_COVER_ZOOM) class Fold8CoverZoomDarkScreenshots : ScreenshotTest("fold8-cover-zoom", true)
@Config(sdk = [36], application = TestApp::class, qualifiers = FOLD8_MAIN) class Fold8MainLightScreenshots : ScreenshotTest("fold8-main", false)
@Config(sdk = [36], application = TestApp::class, qualifiers = FOLD8_MAIN) class Fold8MainDarkScreenshots : ScreenshotTest("fold8-main", true)

@Config(sdk = [36], application = TestApp::class, qualifiers = TABLET) class TabletLightScreenshots : ScreenshotTest("tablet", false)
@Config(sdk = [36], application = TestApp::class, qualifiers = TABLET) class TabletDarkScreenshots : ScreenshotTest("tablet", true)

@RunWith(RobolectricTestRunner::class)
@GraphicsMode(GraphicsMode.Mode.NATIVE)
abstract class ScreenshotTest(private val device: String, private val dark: Boolean) {
    companion object {
        val SIZES = mapOf("fold8-cover" to (1246 to 1970), "fold8-cover-zoom" to (1248 to 1970), "fold8-main" to (2448 to 1848), "tablet" to (2560 to 1600))
        val OUT = File(System.getProperty("arc.screenshots") ?: "screenshots")
    }

    @get:Rule val compose = createAndroidComposeRule<ComponentActivity>()
    private var current by mutableStateOf<Pair<String, @Composable () -> Unit>>("" to {})

    @OptIn(DelicateCoilApi::class)
    @Before fun setUp() {
        SingletonImageLoader.setUnsafe(
            ImageLoader.Builder(ApplicationProvider.getApplicationContext())
                .components { add(ColorInterceptor) }
                .coroutineContext(Dispatchers.Unconfined)
                .build()
        )
        val (w, h) = SIZES.getValue(device)
        compose.setContent {
            val d = LocalDensity.current
            ArcTheme(if (dark) ThemeMode.Dark else ThemeMode.Light) {
                CompositionLocalProvider(LocalImageResolver provides { u, _, _ -> u }, codes.noa.arc.ui.LocalMarks provides Fixtures.marks) {
                    Box(Modifier.requiredSize(with(d) { w.toDp() }, with(d) { h.toDp() }).testTag("screen")) {
                        Surface(Modifier.fillMaxSize(), color = MaterialTheme.colorScheme.surface) { key(current.first) { current.second() } }
                    }
                }
            }
        }
    }

    private object ColorInterceptor : Interceptor {
        private val palette = intArrayOf(0xFFB39DDB.toInt(), 0xFF80CBC4.toInt(), 0xFFFFAB91.toInt(), 0xFF90CAF9.toInt(), 0xFFF48FB1.toInt(),
            0xFFA5D6A7.toInt(), 0xFFFFE082.toInt(), 0xFF9FA8DA.toInt(), 0xFFCE93D8.toInt(), 0xFFBCAAA4.toInt())
        override suspend fun intercept(chain: Interceptor.Chain): ImageResult {
            val key = chain.request.data.toString()
            // From the memory cache, as a cover seen before would be: Coil draws it at once (no cross-fade caught mid-way in a shot).
            return SuccessResult(ColorImage(palette[Math.floorMod(key.hashCode(), palette.size)]), chain.request, DataSource.MEMORY_CACHE)
        }
    }

    private val a = Actions(trackFolder = { codes.noa.arc.proto.FolderLocation("mock-location", "Milo Alder/Mock Album") })
    val written = ArrayList<File>()

    private fun shot(name: String, content: @Composable () -> Unit) {
        current = name to content
        compose.waitForIdle()
        val f = File(OUT, "$device-${if (dark) "dark" else "light"}/$name.png")
        compose.onNodeWithTag("screen").captureRoboImage(f.path)
        written += f
    }

    private val np get() = Fixtures.nowPlaying
    /** The USB DAC driver playing a 96/24 FLAC bit-perfect to a UAC2 DAC with a volume control (docs/arc-usb.md). */
    private val usbNp get() = np.copy(isPlaying = true, qualityLabel = "High Quality", sourceFormat = "FLAC 96 kHz 24bit 2ch")
    private val usbPlaying = UsbDacState(enabled = true,
        active = DacInfo(0x262a, 0x9302, 2, true, "Topping", "Topping D10s", volume = true, volMin = -25600, volMax = 0, volRes = 256,
            alts = listOf(DacAlt(1, 1, 2, 24, 4, true, sync = 1, rates = listOf(44100, 48000, 88200, 96000, 176400, 192000)))),
        stream = UsbStream(96000, 24, 4, 24, true, null), volume = 0.6f)
    /** My library entry [kind]: alone on the cover screen, list-detail on the main screen (as ArcApp shows it). */
    @Composable private fun lib(kind: String, detail: @Composable () -> Unit) {
        val route = when (kind) { "folders" -> codes.noa.arc.ui.Route.Folders; "downloads" -> codes.noa.arc.ui.Route.Downloads; else -> codes.noa.arc.ui.Route.Browser(kind) }
        codes.noa.arc.ui.PaneHost(listOf(codes.noa.arc.ui.Route.Root(Tab.Library), route)) { r, _, _ -> if (r == route) detail() else LibraryScreen(a, kind) } }

    @Composable private fun search(mode: SearchMode, data: codes.noa.arc.ui.model.SearchData) = shell(Tab.Search) {
        val album = codes.noa.arc.ui.Route.Album(Fixtures.album.album.id)
        codes.noa.arc.ui.PaneHost(listOf(codes.noa.arc.ui.Route.Root(Tab.Search), album)) { r, _, _ ->
            if (r == album) AlbumScreen(Fixtures.album, null, a) else SearchScreen("yui", mode, data, a, {}, picked = album) } }
    @Composable private fun shell(tab: Tab, np: NowPlaying = this.np, content: @Composable (Boolean) -> Unit) { ArcShell(tab, {}, np, a, content = content) }

    /** A browser's controls as ArcApp wires them: Focus, the heart and tag toggles, the download toggle and header ⋯ where ARC has them. */
    private fun cb(album: Boolean = false, download: Boolean = album, header: Boolean = album) = codes.noa.arc.ui.screens.BrowserCallbacks(
        onFavorites = {}, onTags = {}, onFocus = {}, onDownloaded = if (download) { _ -> } else null, onHeaderMenu = if (header) { {} } else null)

    private val main get() = device == "fold8-main" || device == "tablet"

    @Test fun screens() {
        val ob = OnboardingActions()
        shot("01-onboarding-constants") { OnboardingScreen(Fixtures.conn(Phase.NeedsConstants, download = 13_400_000L to 32_600_000L), ob) }
        shot("02-onboarding-welcome") { OnboardingScreen(Fixtures.conn(Phase.Welcome), ob) }
        shot("03-onboarding-login") { OnboardingScreen(Fixtures.conn(Phase.Login), ob) }
        shot("04-onboarding-core") { OnboardingScreen(Fixtures.conn(Phase.PickCore), ob) }
        shot("05-onboarding-profile") { OnboardingScreen(Fixtures.conn(Phase.PickProfile), ob) }
        shot("06-onboarding-constants-failed") { OnboardingScreen(Fixtures.conn(Phase.NeedsConstants, failed = true, error = "APK download: HTTP 503"), ob) }
        shot("10-home") { shell(Tab.Home) { HomeScreen(Fixtures.home, a, it) } }
        shot("11-home-loading") { shell(Tab.Home, NowPlaying()) { HomeScreen(null, a, it) } }
        shot("12-home-added") { shell(Tab.Home) { HomeScreen(Fixtures.homeNothingLater, a, it, recentTab = 1) } }
        shot("13-listen-later") { shell(Tab.Home) { ListenLaterScreen(Fixtures2.listenLater, a) } }
        shot("13b-recent-activity") { shell(Tab.Home) { codes.noa.arc.ui.screens.RecentActivityScreen(Fixtures.recentActivity, 0, a) } }
        shot("13c-recent-activity-added") { shell(Tab.Home) { codes.noa.arc.ui.screens.RecentActivityScreen(Fixtures.recentActivity, 1, a) } }
        shot("14-listen-later-empty") { shell(Tab.Home) { ListenLaterScreen(codes.noa.arc.ui.screens.ListenLaterData(emptyList(), emptyList(), emptyList()), a) } }
        shot("15-offline-home") { shell(Tab.Home) { codes.noa.arc.ui.OfflineHome(Fixtures2.downloads, codes.noa.arc.ui.screens.DownloadActions()) {} } }
        shot("15b-offline-cached-home") { ArcShell(Tab.Home, {}, np, a, offline = true) { HomeScreen(Fixtures.home, a, it) } }
        shot("15c-offline-albums") { ArcShell(Tab.Library, {}, np, a, offline = true) { lib("album") { BrowserScreen(Fixtures.albumBrowser.copy(page = codes.noa.arc.ui.model.BrowserPage("album", emptyMap()),
            offline = true, downloaded = true, focusCount = 0), a, !main, cb(album = true)) } } }
        shot("20-search-empty") { shell(Tab.Search) { SearchScreen("", SearchMode.Empty, Fixtures.searchEmpty, a, {}) } }
        shot("21-search-instant") { shell(Tab.Search) { SearchScreen("yui", SearchMode.Instant, Fixtures.searchInstant, a, {}) } }
        shot("23-tidal") { shell(Tab.Search) { codes.noa.arc.ui.screens.TidalScreen(Fixtures2.tidal, a) } }
        shot("23c-tidal-explore") { shell(Tab.Search) { codes.noa.arc.ui.screens.TidalScreen(Fixtures2.tidal, a, initialTab = 1) } }
        shot("23d-tidal-collection") { shell(Tab.Search) { codes.noa.arc.ui.screens.TidalScreen(Fixtures2.tidal, a, initialTab = 3) } }
        shot("23e-tidal-genre") { shell(Tab.Search) { codes.noa.arc.ui.screens.TidalSubScreen(Fixtures2.tidalBlues, a) } }
        shot("23b-tidal-more") { shell(Tab.Search) { codes.noa.arc.ui.screens.TidalListScreen(Fixtures2.tidalPopular, "Popular playlists on TIDAL", a) } }
        shot("22-search-full") { shell(Tab.Search) { SearchScreen("yui", SearchMode.Full, Fixtures.searchFull, a, {}) } }
        // What a pick from the results opens: beside them with room, over them on the cover screen.
        shot("22b-search-instant-album") { search(SearchMode.Instant, Fixtures.searchInstant) }
        shot("22c-search-full-album") { search(SearchMode.Full, Fixtures.searchFull) }
        shot("22d-search-failed") { shell(Tab.Search) { SearchScreen("yui", SearchMode.Instant, Fixtures.searchInstant, a, {}, error = "The Core did not answer") } }
        shot("22e-search-none") { shell(Tab.Search) { SearchScreen("zzz", SearchMode.Instant, codes.noa.arc.ui.model.SearchData(), a, {}) } }
        shot("32b-albums-album") { shell(Tab.Library) { val b = codes.noa.arc.ui.Route.Browser("album"); codes.noa.arc.ui.PaneHost(listOf(codes.noa.arc.ui.Route.Root(Tab.Library), b, codes.noa.arc.ui.Route.Album("x"))) { r, _, _ ->
            if (r == b) BrowserScreen(Fixtures.albumBrowser, a, true, cb(album = true)) else AlbumScreen(Fixtures.album, null, a) } } }
        shot("30-library") { if (main) shell(Tab.Library) { lib("album") { BrowserScreen(Fixtures.albumBrowser, a, false, cb(album = true)) } } else shell(Tab.Library) { LibraryScreen(a) } }
        shot("31-library-albums") { shell(Tab.Library) { lib("album") { BrowserScreen(Fixtures.albumBrowser, a, !main, cb(album = true)) } } }
        shot("31c-albums-random") { shell(Tab.Library) { lib("album") { BrowserScreen(Fixtures.albumBrowser.copy(prefs = codes.noa.arc.ui.model.BrowserPrefs("random"), seed = 7, randomTip = true, focusCount = 0), a, !main, cb(album = true)) } } }
        shot("31d-albums-header-menu") { Sheet { codes.noa.arc.ui.screens.BrowserHeaderMenuContent("ALBUMS", "776 albums", {}, {},
            listOf(codes.noa.arc.ui.screens.SheetEntry("Download 774 albums", androidx.compose.material.icons.Icons.Rounded.Download) {})) } }
        shot("31b-focus") { shell(Tab.Library) { Box(Modifier.fillMaxSize()) {
            Box(Modifier.fillMaxSize().background(MaterialTheme.colorScheme.scrim.copy(alpha = 0.32f)))
            Surface(Modifier.align(Alignment.BottomCenter).widthIn(max = 640.dp).fillMaxWidth().fillMaxHeight(0.94f), shape = RoundedCornerShape(topStart = 28.dp, topEnd = 28.dp),
                color = MaterialTheme.colorScheme.surfaceContainerLow) { codes.noa.arc.ui.screens.FocusSheetContent(Fixtures2.focusState, Fixtures2.focusInfo, {}, {}, {}, {}) }
        } } }
        shot("32-library-playlists") { shell(Tab.Library) { lib("playlists") { BrowserScreen(Fixtures.playlistBrowser, a, !main, codes.noa.arc.ui.screens.BrowserCallbacks(onHeaderMenu = {}, onDownloaded = {})) } } }
        shot("32b-playlist-menu") { Sheet { codes.noa.arc.ui.screens.PlaylistMenuContent(codes.noa.arc.ui.screens.PlaylistMenuTarget("130:0:p1", "Songs for walking", "180 tracks · 12 h 4 min",
            Fixtures.albumBrowser.rows.values.mapNotNull { it.image }.take(4), canEdit = true, canDelete = true, local = true, parentId = null), 2215.0, codes.noa.arc.ui.screens.PlaylistMenuActions()) } }
        shot("32c-playlists-header-menu") { Sheet { codes.noa.arc.ui.screens.BrowserHeaderMenuContent("", "Playlists", null, null, listOf(
            codes.noa.arc.ui.screens.SheetEntry("New playlist...", androidx.compose.material.icons.Icons.Rounded.Add) {},
            codes.noa.arc.ui.screens.SheetEntry("New folder...", androidx.compose.material.icons.Icons.Rounded.CreateNewFolder) {})) } }
        shot("33-library-artists") { shell(Tab.Library) { lib("artist") { BrowserScreen(Fixtures.artistBrowser, a, !main, cb()) } } }
        shot("34-library-tracks") { shell(Tab.Library) { lib("track") { BrowserScreen(Fixtures.trackBrowser, a, !main, cb(download = true, header = true)) } } }
        shot("34b-tracks-focus") { shell(Tab.Library) { Box(Modifier.fillMaxSize()) {
            Box(Modifier.fillMaxSize().background(MaterialTheme.colorScheme.scrim.copy(alpha = 0.32f)))
            Surface(Modifier.align(Alignment.BottomCenter).widthIn(max = 640.dp).fillMaxWidth().fillMaxHeight(0.94f), shape = RoundedCornerShape(topStart = 28.dp, topEnd = 28.dp),
                color = MaterialTheme.colorScheme.surfaceContainerLow) { codes.noa.arc.ui.screens.GenericFocusContent(Fixtures2.trackFocus, Fixtures2.trackFocusInfo, {}, {}, {}, {}) }
        } } }
        shot("35-library-composers") { shell(Tab.Library) { lib("composer") { BrowserScreen(Fixtures.composerBrowser, a, !main, cb()) } } }
        shot("36-library-compositions") { shell(Tab.Library) { lib("composition") { BrowserScreen(Fixtures.compositionBrowser, a, !main, cb()) } } }
        shot("37-library-folders") { shell(Tab.Library) { lib("folders") { FolderBrowserScreen(Fixtures.folderRoot, a, showTopBar = !main) } } }
        shot("38-folder") { shell(Tab.Library) { FolderScreen(Fixtures.folderTop, null, a) } }
        shot("39-folder-tracks") { shell(Tab.Library) { FolderScreen(Fixtures.folderLeaf, null, a) } }
        shot("40-album-tracks") { shell(Tab.Library) { AlbumScreen(Fixtures.album, np.current?.id, a, 0) } }
        shot("40b-album-discs") { shell(Tab.Library) { AlbumScreen(Fixtures2.albumDiscs, np.current?.id, a, 0, startAtTabs = true) } }
        shot("41-album-info") { shell(Tab.Library) { AlbumScreen(Fixtures.album, np.current?.id, a, 1) } }
        shot("42-album-credits") { shell(Tab.Library) { AlbumScreen(Fixtures.album, np.current?.id, a, 2, listenLater = true) } }
        shot("41b-album-info-stats") { shell(Tab.Library) { AlbumScreen(Fixtures2.albumWithVersions, np.current?.id, a, 1, startAtTabs = true) } }
        shot("44-album-versions") { shell(Tab.Library) { AlbumScreen(Fixtures2.albumWithVersions, np.current?.id, a.copy(downloadStatus = { _, id -> if (id == Fixtures.album.album.id) "completed" else null }), 3, startAtTabs = true) } }
        shot("45-album-menu") { Sheet { codes.noa.arc.ui.screens.AlbumMenuContent(Fixtures.album.album.copy(source = "Local"), Fixtures.album.tracks, 2510.0, a) } }
        shot("46-genre") { shell(Tab.Library) { codes.noa.arc.ui.screens.GenreScreen(Fixtures2.genre, a) } }
        shot("43-composition") { shell(Tab.Library) { CompositionScreen(Fixtures.composition, a) } }
        shot("43b-composition-info") { shell(Tab.Library) { CompositionScreen(Fixtures.composition, a, initialTab = 1) } }
        shot("43c-composition-menu") { Sheet { codes.noa.arc.ui.screens.CompositionMenuContent(codes.noa.arc.ui.CompositionTarget(Fixtures.composition.id, Fixtures.composition.title,
            Fixtures.composition.composers.map { codes.noa.arc.ui.model.ArtistLink(it.id, it.name) }, null, "Local"), a) } }
        shot("50-artist") { shell(Tab.Home) { ArtistScreen(Fixtures.artist, null, a) } }
        shot("51-composer") { shell(Tab.Library) { ArtistScreen(Fixtures2.composer, null, a) } }
        shot("51b-composer-compositions") { shell(Tab.Library) { ArtistScreen(Fixtures2.composer, null, a, initialTab = 3) } }
        shot("52-artist-menu") { Sheet { codes.noa.arc.ui.screens.ArtistMenuContent(Fixtures2.composer.artist, a, {}) } }
        shot("60-playlist") { shell(Tab.Home) { PlaylistScreen(Fixtures.playlist, null, a, canEdit = true) } }
        shot("61-daily-mix") { shell(Tab.Home) { codes.noa.arc.ui.screens.MixScreen(Fixtures2.mix, null, a) } }
        shot("62-daily-picks") { shell(Tab.Home) { codes.noa.arc.ui.screens.DailyPicksScreen(Fixtures2.dailyPicks, a) } }
        shot("70-now-playing") { NowPlayingScreen(np, a) }
        // With covers: the backdrop takes the cover's colour (ARC's palette container).
        shot("70c-now-playing-cover") { NowPlayingScreen(np.copy(queue = np.queue.mapIndexed { i, t -> t.copy(image = "cover-$i") }), a) }
        shot("71-now-playing-empty") { NowPlayingScreen(NowPlaying(), a) }
        shot("72-queue-sheet") { Sheet { QueueSheetContent(np, a) } }
        shot("73-track-menu") { Sheet { TrackMenuContent(np.queue[1], 2993.0, a) } }
        shot("73b-track-menu-playlist") { Sheet { TrackMenuContent(np.queue[1], 2993.0, a, ctx = codes.noa.arc.ui.TrackContext.Playlist("130:0:p1", 1, true)) } }
        shot("70b-now-playing-lyrics") { NowPlayingScreen(np, a, lyrics = LyricsState.Loaded(Fixtures.lyrics), onLyrics = {}) }
        shot("74-queue-sheet-radio") { Sheet(Fixtures.nowPlayingRadio) { QueueSheetContent(Fixtures.nowPlayingRadio, a) } }
        shot("75-lyrics") { Sheet { LyricsSheetContent(np.current!!, LyricsState.Loaded(Fixtures.lyrics), np.positionMs) {} } }
        shot("76-credits") { Sheet { CreditsSheetContent(np.current!!) {} } }
        shot("77-add-to-playlist") { Sheet { PickerSheetContent("Add to playlist", "New playlist...", Fixtures.playlistRows, "", PlaylistIcon, {}) {} } }
        shot("78-tag-picker") { Sheet { PickerSheetContent("Add to tag", "New tag...", Fixtures.tagRows, "", TagIcon, {}) {} } }
        shot("79-signal-path-usb") { Sheet { SignalPathContent(usbNp, usbPlaying, {}) } }
        shot("79b-signal-path-muse") { Sheet { SignalPathContent(usbNp, codes.noa.arc.player.usb.UsbDacState(), {}, Fixtures2.plan) } }
        val direct = codes.noa.arc.player.direct.DirectState(true, true, codes.noa.arc.player.direct.DirectStream(96000, 24, false, 24, 48000))
        shot("79c-signal-path-builtin") { Sheet { SignalPathContent(usbNp, codes.noa.arc.player.usb.UsbDacState(), {}, direct = direct) } }
        shot("80-settings") { SettingsScreen(UserSettings(), Fixtures.conn(Phase.Ready), "0.1.0", a) }
        shot("80c-licenses") { codes.noa.arc.ui.screens.LicensesScreen(null, {}, {}) }
        shot("80d-license-flac") { codes.noa.arc.ui.screens.LicensesScreen("flac", {}, {}) }
        for (l in codes.noa.arc.ui.screens.LICENSES) androidx.test.core.app.ApplicationProvider.getApplicationContext<android.content.Context>().assets.open("licenses/${l.file}.txt").close()
        shot("80-settings-usb") { SettingsScreen(UserSettings(usbDriver = true), Fixtures.conn(Phase.Ready), "0.1.0", a, usb = usbPlaying) }
        shot("80b-settings-manual-quality") { SettingsScreen(UserSettings(autoQuality = false, smartDownloads = true), Fixtures.conn(Phase.Ready), "0.1.0", a,
            leveling = "auto", storage = Fixtures2.storage) }
        shot("80c-editorial-sources") { codes.noa.arc.ui.screens.EditorialSourcesScreen(UserSettings(editorialSources = listOf("wikipedia:en", "rovi-albums:en", "wikipedia:ja")), {}) {} }
        shot("80d-name-languages") { codes.noa.arc.ui.screens.NameLanguagesScreen(UserSettings(languages = listOf("en", "ja", "ko")), {}) {} }
        shot("81-muse") { shell(Tab.Dsp) { MuseScreen(Fixtures2.muse) } }
        shot("81a-muse-bit-perfect") { shell(Tab.Dsp) { MuseScreen(Fixtures2.muse, bitPerfect = true) } }
        shot("81b-muse-default") { shell(Tab.Dsp) { MuseScreen() } }
        for (k in listOf("eq", "crossfeed", "leveling", "balance", "src", "dsd", "headroom")) shot("83-muse-$k") { shell(Tab.Dsp) { codes.noa.arc.ui.screens.MusePage(k, Fixtures2.muse, codes.noa.arc.ui.screens.MuseActions()) } }
        shot("84-muse-hpeq") { shell(Tab.Dsp) { codes.noa.arc.ui.screens.MusePage("hpeq", Fixtures2.museHp, codes.noa.arc.ui.screens.MuseActions()) } }
        shot("84b-muse-hpeq-empty") { shell(Tab.Dsp) { codes.noa.arc.ui.screens.MusePage("hpeq", Fixtures2.muse, codes.noa.arc.ui.screens.MuseActions()) } }
        shot("85-muse-hpeq-picker") { codes.noa.arc.ui.screens.HeadphonePicker(Fixtures2.opra, codes.noa.arc.ui.screens.MuseActions()) { _, _, _ -> } }
        shot("86-muse-presets-edit") { shell(Tab.Dsp) { codes.noa.arc.ui.screens.PresetsEditScreen(Fixtures2.muse, codes.noa.arc.ui.screens.MuseActions()) } }
        shot("86b-muse-device-setup") { shell(Tab.Dsp) { codes.noa.arc.ui.screens.DeviceSetupScreen(Fixtures2.muse, codes.noa.arc.ui.screens.MuseActions()) } }
        shot("82-downloads") { shell(Tab.Library) { lib("downloads") { DownloadsScreen(Fixtures2.downloads, showBack = !main) } } }
        shot("82b-downloads-queued") { shell(Tab.Library) { lib("downloads") { DownloadsScreen(Fixtures2.downloads, showBack = !main, initialTab = 2) } } }
        shot("82c-downloads-empty") { shell(Tab.Library) { lib("downloads") { DownloadsScreen(showBack = !main) } } }
        shot("82d-download-info") { Sheet { codes.noa.arc.ui.screens.DownloadInfoContent(Fixtures.album.album.image, "Quiet Window", "OPUS · 6 MB · Balanced", {}, {}) } }
        shot("87-smart-downloads") { shell(Tab.Library) { codes.noa.arc.ui.screens.SmartDownloadsScreen(false, 5L shl 30, codes.noa.arc.proto.Quality.LossyHigh,
            codes.noa.arc.data.StorageLine(10_400_000_000, 3_000_000_000, 0), 0, Fixtures2.bytesPerSecond) } }
        shot("88-smart-downloads-on") { shell(Tab.Library) { codes.noa.arc.ui.screens.SmartDownloadsScreen(true, 20L shl 30, codes.noa.arc.proto.Quality.LossyHigh,
            Fixtures2.storage, 3_200_000_000, Fixtures2.bytesPerSecond) } }
        val (w, h) = SIZES.getValue(device)
        for (f in written) {
            val img = javax.imageio.ImageIO.read(f)
            org.junit.Assert.assertEquals("${f.name} size", w to h, img.width to img.height)
        }
        org.junit.Assert.assertEquals(106, written.size)
    }

    /** A bottom sheet as it sits over Now Playing: scrim, then the sheet surface. */
    @Composable private fun Sheet(under: NowPlaying = np, content: @Composable () -> Unit) {
        Box(Modifier.fillMaxSize()) {
            NowPlayingScreen(under, a)
            Box(Modifier.fillMaxSize().background(MaterialTheme.colorScheme.scrim.copy(alpha = 0.32f)))
            // M3 bottom sheets stop at 640 dp wide.
            Surface(Modifier.align(Alignment.BottomCenter).widthIn(max = 640.dp).fillMaxWidth().fillMaxHeight(0.82f),
                shape = RoundedCornerShape(topStart = 28.dp, topEnd = 28.dp), color = MaterialTheme.colorScheme.surfaceContainerLow) { content() }
        }
    }

}
