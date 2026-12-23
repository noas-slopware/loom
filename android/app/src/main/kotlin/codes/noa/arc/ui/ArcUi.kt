package codes.noa.arc.ui

import androidx.compose.foundation.layout.Arrangement

import androidx.activity.compose.BackHandler
import androidx.compose.animation.AnimatedContent
import androidx.compose.animation.core.tween
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.togetherWith
import androidx.compose.animation.slideInHorizontally
import androidx.compose.animation.slideOutHorizontally
import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.core.CubicBezierEasing
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.displayCutout
import androidx.compose.foundation.layout.exclude
import androidx.compose.foundation.layout.ime
import androidx.compose.foundation.layout.systemBars
import androidx.compose.foundation.layout.union
import androidx.compose.foundation.layout.windowInsetsPadding
import androidx.compose.ui.layout.boundsInWindow
import androidx.compose.ui.layout.onGloballyPositioned
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.GraphicEq
import androidx.compose.material.icons.rounded.Home
import androidx.compose.material.icons.rounded.LibraryMusic
import androidx.compose.material.icons.rounded.Search
import androidx.compose.material.icons.rounded.Download
import androidx.compose.material.icons.rounded.Add
import androidx.compose.material.icons.rounded.CreateNewFolder
import androidx.compose.material.icons.automirrored.rounded.PlaylistAdd
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.ExperimentalMaterial3ExpressiveApi
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.ModalBottomSheet
import androidx.compose.material3.NavigationRail
import androidx.compose.material3.NavigationRailItem
import androidx.compose.material3.ShortNavigationBar
import androidx.compose.material3.ShortNavigationBarItem
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.produceState
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.unit.dp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import codes.noa.arc.AppGraph
import codes.noa.arc.BuildConfig
import codes.noa.arc.data.Phase
import codes.noa.arc.player.NowPlaying
import codes.noa.arc.ui.components.PlayerBar
import codes.noa.arc.ui.model.SearchData
import codes.noa.arc.ui.model.TrackItem
import codes.noa.arc.ui.screens.AlbumScreen
import codes.noa.arc.ui.screens.CompositionScreen
import codes.noa.arc.ui.screens.FolderBrowserScreen
import codes.noa.arc.ui.screens.FolderScreen
import codes.noa.arc.ui.screens.ListenLaterScreen
import codes.noa.arc.ui.model.RecentSearch
import codes.noa.arc.ui.model.item
import codes.noa.arc.ui.screens.ArtistScreen
import codes.noa.arc.ui.screens.BrowserScreen
import codes.noa.arc.ui.screens.DownloadsScreen
import codes.noa.arc.ui.screens.GenreScreen
import codes.noa.arc.ui.screens.SmartDownloadsScreen
import codes.noa.arc.ui.screens.PresetsEditScreen
import codes.noa.arc.ui.screens.MusePage
import codes.noa.arc.ui.screens.AlbumMenuContent
import codes.noa.arc.ui.screens.FocusSheetContent
import codes.noa.arc.ui.screens.ErrorBox
import codes.noa.arc.ui.screens.HomeScreen
import codes.noa.arc.ui.screens.LIBRARY_ENTRIES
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
import codes.noa.arc.ui.screens.TrackMenuContent
import codes.noa.arc.ui.screens.CreditsSheetContent
import codes.noa.arc.ui.screens.DuplicateDialog
import codes.noa.arc.ui.screens.LyricsSheetContent
import codes.noa.arc.ui.screens.LyricsState
import codes.noa.arc.ui.screens.NameDialog
import codes.noa.arc.ui.screens.PickRow
import codes.noa.arc.ui.screens.PickerSheetContent
import codes.noa.arc.ui.screens.PlaylistIcon
import codes.noa.arc.ui.screens.TagIcon
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.material3.SnackbarHost
import androidx.compose.material3.SnackbarHostState
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.ui.Alignment
import kotlinx.coroutines.delay
import kotlinx.coroutines.ensureActive
import kotlinx.coroutines.launch

enum class Tab(val label: String, val icon: ImageVector) {
    Home("Home", Icons.Rounded.Home), Search("Search", Icons.Rounded.Search), Library("My library", Icons.Rounded.LibraryMusic), Dsp("DSP", Icons.Rounded.GraphicEq)
}

sealed interface Route {
    data class Root(val tab: Tab) : Route
    data class Album(val id: String) : Route
    data class Artist(val id: String) : Route
    data class Playlist(val id: String) : Route
    data class Browser(val kind: String) : Route
    data object NowPlaying : Route
    data object Settings : Route
    data class Licenses(val file: String? = null) : Route
    /** Settings > Editorial sources and Language preferences for names: ARC's full pages. */
    data object EditorialSources : Route
    data object NameLanguages : Route
    data object Downloads : Route
    data object ListenLater : Route
    /** Recent Activity's MORE page, on the tab Home showed (0 Played, 1 Added). */
    data class RecentActivity(val tab: Int) : Route
    /** A section's whole list (docs/arc-ux.md 38). */
    data class AlbumList(val title: String, val albums: List<codes.noa.arc.ui.model.AlbumCard>, val singles: List<codes.noa.arc.ui.model.AlbumCard>?) : Route
    data class ArtistList(val title: String, val artists: List<codes.noa.arc.ui.model.ArtistCard>) : Route
    data class TrackList(val title: String, val tracks: List<codes.noa.arc.ui.model.TrackItem>) : Route
    data class Composition(val id: String) : Route
    data object Folders : Route
    data class Folder(val location: codes.noa.arc.proto.FolderLocation) : Route
    data class Genre(val name: String) : Route
    data object SmartDownloads : Route
    /** A MUSE page (eq, hpeq, crossfeed, leveling, balance, src, dsd, headroom), the presets EDIT page ("presets") or Device setup ("device"). */
    data class Muse(val page: String) : Route
    /** A playlist folder's own list (the TIDAL folder, the user's folders). */
    data class PlaylistFolder(val id: String) : Route
    data class Mix(val id: String) : Route
    data object DailyPicks : Route
    data object Tidal : Route
    data class TidalList(val kind: String, val category: String, val title: String, val genrePath: String? = null) : Route
    data class TidalSub(val link: codes.noa.arc.ui.model.TidalLink, val genre: Boolean) : Route
}

/** The album, artist, playlist or composition a page is of (marked in the list it was picked from). */
val Route.objectId: String? get() = when (this) { is Route.Album -> id; is Route.Artist -> id; is Route.Playlist -> id; is Route.Composition -> id; else -> null }

/** The last pages read, so a page shows at once when it comes back (back, predictive back) while it is read again. */
class PageCache : LinkedHashMap<Any, Any?>(16, 0.75f, true) {
    override fun removeEldestEntry(eldest: MutableMap.MutableEntry<Any, Any?>?) = size > 24
}
val LocalPageCache = androidx.compose.runtime.staticCompositionLocalOf<PageCache?> { null }
/** The browse settings the Core's answers depend on (languages, editorial sources, sort names): a page on screen loads again when they change. */
val LocalBrowse = androidx.compose.runtime.compositionLocalOf<codes.noa.arc.proto.BrowseSettings?> { null }

/** The bottom sheet on top of everything: a track menu, the pickers, lyrics, credits. */
sealed interface Sheet {
    data class Track(val t: TrackItem, val ctx: TrackContext = TrackContext.None) : Sheet
    data class AddToPlaylist(val target: AddTarget) : Sheet
    data class AddToTag(val target: TagTarget) : Sheet
    data class Lyrics(val t: TrackItem) : Sheet
    data class Credits(val t: TrackItem) : Sheet
    data class Album(val a: codes.noa.arc.ui.model.AlbumCard, val tracks: List<TrackItem>) : Sheet
    data object Focus : Sheet
    data class AlbumById(val id: String) : Sheet
    data class Artist(val a: codes.noa.arc.ui.model.ArtistCard) : Sheet
    data class Composition(val c: CompositionTarget) : Sheet
    data class Playlist(val id: String) : Sheet
    data class Header(val r: HeaderRequest) : Sheet
    data class Tags(val kind: String) : Sheet
    data class GenericFocusSheet(val kind: String) : Sheet
    data class DownloadInfo(val kind: String, val id: String, val title: String) : Sheet
    data class MovePlaylist(val id: String, val current: String?) : Sheet
    data class MixMenu(val title: String, val tracks: List<TrackItem>) : Sheet
}

/** "New playlist..." / "New tag..." name prompts and the duplicate prompt of Add to playlist. */
private sealed interface Prompt {
    data class NewPlaylist(val target: AddTarget) : Prompt
    data class NewTag(val target: TagTarget) : Prompt
    data class Duplicates(val playlistId: String, val name: String, val trackIds: List<String>, val duplicates: Int) : Prompt
    data class RenamePlaylist(val id: String, val name: String) : Prompt
    data class NewFolder(val parentId: String?) : Prompt
    /** New playlist... from the Playlists ⋯ (empty, in the folder shown) or Save as a playlist... (a mix's tracks). */
    data class NewPlaylistWith(val parentId: String?, val trackIds: List<String>) : Prompt
    data class DownloadAll(val ids: List<String>) : Prompt
}

/** Bottom navigation on phones, a rail on wide windows (unfolded foldables, tablets); mini player above the tabs. */
@OptIn(ExperimentalMaterial3ExpressiveApi::class)
@Composable
fun ArcShell(tab: Tab, onTab: (Tab) -> Unit, np: NowPlaying, actions: Actions, showChrome: Boolean = true, offline: Boolean = false,
             /** Now Playing's open/closed transition: the mini player leaves as Now Playing grows out of it (null: always shown). */
             npTransition: androidx.compose.animation.core.Transition<Boolean>? = null, onOutput: () -> Unit = {}, content: @Composable (wide: Boolean) -> Unit) {
    val mini: @Composable () -> Unit = {
        if (npTransition == null) PlayerBar(np, actions, onOutput)
        else npTransition.AnimatedVisibility(visible = { !it }, enter = androidx.compose.animation.fadeIn(MaterialTheme.motionScheme.fastEffectsSpec()),
            exit = androidx.compose.animation.fadeOut(MaterialTheme.motionScheme.fastEffectsSpec())) {
            CompositionLocalProvider(codes.noa.arc.ui.components.LocalNpVisibility provides this) { PlayerBar(np, actions, onOutput) }
        }
    }
    BoxWithConstraints(Modifier.fillMaxSize()) {
        val wide = maxWidth >= 600.dp
        Surface(Modifier.fillMaxSize(), color = MaterialTheme.colorScheme.surface) {
            // One place for the pages in both shapes: a fold only adds or removes what is around them.
            // The keyboard covers the player and the tabs and only the pages give way to it: padding everything by it left
            // the results a sliver of the cover screen, between the search bar and a player pushed up onto the keys.
            var pagesEnd by remember { mutableStateOf(0) }
            var shellEnd by remember { mutableStateOf(0) }
            val below = with(androidx.compose.ui.platform.LocalDensity.current) { (shellEnd - pagesEnd).coerceAtLeast(0).toDp() }
            Column(Modifier.fillMaxSize().onGloballyPositioned { shellEnd = it.boundsInWindow().bottom.toInt() }.windowInsetsPadding(WindowInsets.systemBars.union(WindowInsets.displayCutout))) {
                Row(Modifier.weight(1f)) {
                    if (wide && showChrome) NavigationRail(Modifier.fillMaxHeight(), containerColor = MaterialTheme.colorScheme.surfaceContainer) {
                        Tab.entries.forEach { t -> NavigationRailItem(selected = t == tab, onClick = { onTab(t) }, icon = { Icon(t.icon, null) }, label = { Text(t.label) }) }
                    }
                    Column(Modifier.weight(1f)) {
                        Box(Modifier.weight(1f).onGloballyPositioned { pagesEnd = it.boundsInWindow().bottom.toInt() }) {
                            // [below] counts from the window's edge, the system bars in it included.
                            Box(Modifier.fillMaxSize().windowInsetsPadding(WindowInsets.ime.exclude(WindowInsets(bottom = below)))) { content(wide) }
                        }
                        if (showChrome) mini()
                    }
                }
                if (!wide && showChrome) ShortNavigationBar(containerColor = MaterialTheme.colorScheme.surfaceContainer) {
                    Tab.entries.forEach { t -> ShortNavigationBarItem(selected = t == tab, onClick = { onTab(t) }, icon = { Icon(t.icon, null) }, label = { Text(t.label) }) }
                }
                if (offline) OfflineBar()
            }
        }
    }
}

/** ARC's bar at the very bottom while offline mode is on (offline_*): "Offline mode enabled". */
@Composable
fun OfflineBar() {
    Surface(Modifier.fillMaxWidth(), color = MaterialTheme.colorScheme.inverseSurface) {
        Text("Offline mode enabled", Modifier.padding(vertical = 8.dp), style = MaterialTheme.typography.labelLarge, color = MaterialTheme.colorScheme.inverseOnSurface,
            textAlign = androidx.compose.ui.text.style.TextAlign.Center)
    }
}

/** The live app: onboarding until a profile is picked, then the tabbed shell with a simple back stack. */
@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun ArcApp(graph: AppGraph, onboarding: OnboardingActions) {
    val conn by graph.repo.conn.collectAsStateWithLifecycle()
    if (conn.phase != Phase.Ready) {
        val st by graph.settings.flow.collectAsStateWithLifecycle(initialValue = graph.currentSettingsValue())
        val scope0 = rememberCoroutineScope()
        // The lockout's "Use Loom ARC offline" opens the app on the downloads.
        LaunchedEffect(conn.phase, st.offlineMode) { if (conn.phase == Phase.Connecting && st.offlineMode) graph.repo.resume() }
        // The Core didn't answer (18.1 lockout "Roon Server Offline"): "Use Loom ARC offline" opens the downloads.
        if (conn.phase == Phase.Connecting && conn.error != null && !conn.busy) Column(Modifier.fillMaxSize().statusBarsPadding().padding(32.dp),
            verticalArrangement = Arrangement.Center, horizontalAlignment = Alignment.CenterHorizontally) {
            Text("Roon Server Offline", style = MaterialTheme.typography.headlineMedium)
            Text(conn.error ?: "", Modifier.padding(vertical = 12.dp), style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.onSurfaceVariant)
            androidx.compose.material3.Button(onClick = { scope0.launch { graph.repo.resume() } }) { Text("Try again") }
            androidx.compose.material3.TextButton(onClick = { scope0.launch { graph.settings.update({ it.copy(offlineMode = true) }, st) } }) { Text("Use Loom ARC offline") }
        } else Box(Modifier.statusBarsPadding()) { OnboardingScreen(conn, onboarding) }
        return
    }
    // The position ticks twice a second and only the seek bars and the lyrics follow it ([LocalPosition]); the pages see
    // the player without it, or every tick would build all of them again.
    val live = graph.player.state.collectAsStateWithLifecycle()
    val np by remember { androidx.compose.runtime.derivedStateOf { live.value.copy(positionMs = 0) } }
    val position = remember { { live.value.positionMs } }
    val usbState by graph.usb.state.collectAsStateWithLifecycle()
    val directState by graph.direct.state.collectAsStateWithLifecycle()
    val settings by graph.settingsNow.collectAsStateWithLifecycle()
    val lib by graph.repo.library.collectAsStateWithLifecycle()
    // Recent Activity follows the synced recents (ARC's RecentActivityCubit listens to them): a play shows up on Home as
    // soon as /sync brings it, without reloading the page. The last one stays up while the next is read.
    // Home and Recent Activity as last read (the page cache), so Home has its content on the first frame.
    val seed = remember { graph.takeHomeSeed() }
    var recent by remember { mutableStateOf(seed.second) }
    // After the first frame: the media session is bound for the restored queue, and the start is reported as drawn.
    val activity = androidx.compose.ui.platform.LocalContext.current as? android.app.Activity
    LaunchedEffect(Unit) { androidx.compose.runtime.withFrameNanos { }; graph.player.attachSession(); activity?.reportFullyDrawn() }
    LaunchedEffect(lib.recents, graph.repo.profile, settings.offlineMode, settings.browse()) { runCatching { graph.repo.recentActivity() }.getOrNull()?.let { recent = it } }
    val museUi by graph.muse.ui.collectAsStateWithLifecycle()
    val dlUi by graph.downloads.ui.collectAsStateWithLifecycle()
    val smartUi by graph.downloads.smart.collectAsStateWithLifecycle()
    var lyricsOn by remember { mutableStateOf(false) }
    val filters = remember { LibraryFilters() }
    var focusDraft by remember { mutableStateOf(codes.noa.arc.ui.model.FocusState()) }
    var genericDraft by remember { mutableStateOf(codes.noa.arc.ui.model.GenericFocus("artist")) }
    var focusInfo by remember { mutableStateOf<codes.noa.arc.ui.model.FocusInfoUi?>(null) }
    var notWifi by remember { mutableStateOf<Triple<String, String, Triple<String, String, String?>>?>(null) }
    var notWifiSize by remember { mutableStateOf<String?>(null) }
    val scope = rememberCoroutineScope()
    val stack = remember { mutableStateListOf<Route>(Route.Root(Tab.Home)) }
    var shownScene by remember { mutableStateOf(sceneOf(stack, 0.dp)) }
    /** Now Playing is a layer over the pages (ARC's modal Now Playing): open or closed, never a page in the stack. */
    var npOpen by remember { mutableStateOf(false) }
    /** A page on top of the stack. From Now Playing, Now Playing closes first (ARC: a tap on the cover closes it and opens the album). */
    fun push(r: Route) {
        npOpen = false
        // Beside My library its albums are there already (sceneOf): what was picked from them opens over that browser.
        if (shownScene.panes.firstOrNull()?.route == Route.Root(Tab.Library) && stack.last() == Route.Root(Tab.Library) && shownScene.paired && r !is Route.Browser &&
            r != Route.Folders && r != Route.Downloads) stack += Route.Browser("album")
        stack += r
    }
    var sheet by remember { mutableStateOf<Sheet?>(null) }
    var prompt by remember { mutableStateOf<Prompt?>(null) }
    val snack = remember { SnackbarHostState() }
    val marks = remember(lib, graph.repo.profile) { Marks.of(lib, graph.repo.profile) }
    fun say(text: String) { scope.launch { snack.showSnackbar(text) } }
    /** Runs a menu action; failures surface as a snackbar instead of vanishing. */
    fun act(block: suspend () -> Unit) { scope.launch { runCatching { block() }.onFailure { say(it.message ?: "Something went wrong") } } }
    /** Fetches that end in playback (an album, a mix, a folder): shown while they last. */
    var fetching by remember { mutableStateOf(0) }
    suspend fun <T> fetch(block: suspend () -> T): T { fetching++; try { return block() } finally { fetching-- } }
    var queueOpen by remember { mutableStateOf(false) }
    val search = remember { SearchState(scope, graph.repo::instantSearch, graph.repo::search, graph.repo::searchLanding) }
    // Results on screen follow the languages too.
    var searchedWith by remember { mutableStateOf(settings.browse()) }
    LaunchedEffect(settings.browse()) { if (searchedWith != settings.browse()) { searchedWith = settings.browse(); if (search.query.isNotBlank()) search.retry() } }
    var outputOpen by remember { mutableStateOf(false) }
    var recentSearches by remember { mutableStateOf<List<RecentSearch>>(emptyList()) }
    var dismissed by remember { mutableStateOf<Set<Pair<String, String?>>>(emptySet()) }
    /** Bumped by playlist edits from a menu: the open playlist page loads again. */
    var playlistVersion by remember { mutableStateOf(0) }
    /** The composition page's All recordings view and sort (ARC remembers them: `CompositionRecordingsBrowserPreferences`). */
    var compOpts by remember { mutableStateOf(codes.noa.arc.ui.model.RecordingOptions()) }

    LaunchedEffect(np.isPlaying) { while (np.isPlaying) { graph.player.tick(); delay(500) } }
    // RECENT follows the synced search recents (doc 7.2).
    LaunchedEffect(lib.recents) { recentSearches = runCatching { graph.repo.recentSearches() }.getOrDefault(recentSearches) }

    fun open(kind: String, id: String) {
        when (kind) {
            "album" -> push(Route.Album(id)); "artist" -> push(Route.Artist(id)); "playlist" -> push(Route.Playlist(id))
            "composition" -> push(Route.Composition(id))
            "track" -> scope.launch { runCatching { fetch { graph.repo.tracks(listOf(id)) } }.getOrNull()?.map { it.item(subtitleWithAlbum = true) }?.let { graph.player.play(it, 0) } }
        }
    }
    fun runSearch(q: String) { scope.launch { graph.repo.recordSearch(q) }; search.submit(q) }

    val actions = Actions(
        openAlbum = { push(Route.Album(it)); sheet = null }, openArtist = { push(Route.Artist(it)) }, openPlaylist = { push(Route.Playlist(it)) },
        openBrowser = { k -> if (stack.last() is Route.Browser || stack.last() is Route.Folders || stack.last() == Route.Downloads) { stack[stack.lastIndex] = Route.Browser(k) } else push(Route.Browser(k)) },
        openNowPlaying = { npOpen = true }, closeNowPlaying = { npOpen = false }, openSettings = { push(Route.Settings) },
        openDownloads = { if (stack.last() is Route.Browser || stack.last() is Route.Folders) { stack[stack.lastIndex] = Route.Downloads } else push(Route.Downloads) },
        back = { if (npOpen) npOpen = false else if (stack.size > 1) { stack.removeAt(stack.lastIndex) } },
        play = { l, i -> graph.player.play(l, i) }, playFrom = { l, i, t, id -> graph.player.play(l, i, from = t to id) }, trackMenu = { sheet = Sheet.Track(it) }, toggle = graph.player::toggle, next = graph.player::next,
        previous = graph.player::previous, skipTo = graph.player::skipTo, seek = graph.player::seekTo, shuffle = graph.player::setShuffle, repeat = graph.player::cycleRepeat,
        openQueue = { queueOpen = true }, clearUpcoming = graph.player::clearUpcoming, clearAll = graph.player::clearAll, addNext = graph.player::addNext, addToQueue = graph.player::addToQueue,
        continueListening = { c -> scope.launch {
            runCatching { fetch { graph.repo.continueQueue(c) } }.onSuccess { (l, i) -> graph.player.play(l, i, (c.session.seekSeconds * 1000).toLong()) }
        } },
        dismissContinue = { c -> dismissed = dismissed + (c.session.zoneId to c.session.startedAt); scope.launch { runCatching { graph.repo.dismissContinue(c) } } },
        search = { q -> if (q.isNotBlank()) runSearch(q) },
        startRadio = { type, id -> graph.player.startRadio(type, id); sheet = null },
        setAutoRadio = { on -> scope.launch { graph.settings.update({ it.copy(autoRadio = on) }, settings) }; graph.player.setAutoRadio(on) },
        listenLater = { type, id, on -> scope.launch { runCatching { graph.repo.setListenLater(type, id, on) } } },
        isListenLater = { type, id -> graph.repo.isListenLater(type, id) },
        openListenLater = { push(Route.ListenLater) },
        openRecentActivity = { tab -> push(Route.RecentActivity(tab)) },
        openAlbumList = { t, a, s -> push(Route.AlbumList(t, a, s)) },
        openArtistList = { t, a -> push(Route.ArtistList(t, a)) },
        openTrackList = { t, l -> push(Route.TrackList(t, l)) },
        openComposition = { push(Route.Composition(it)) },
        openFolders = { if (stack.last() is Route.Browser || stack.last() == Route.Downloads) { stack[stack.lastIndex] = Route.Folders } else push(Route.Folders) },
        openFolder = { push(Route.Folder(it)) },
        playFolder = { loc, sort, shuffle -> scope.launch { runCatching { fetch { graph.repo.folderTracks(loc, sort, shuffle) } }.getOrNull()?.let { graph.player.play(it, 0) } } },
        openTile = { open(it.kind, it.id) },
        removeRecentSearch = { r -> recentSearches = recentSearches - r; scope.launch { runCatching { graph.repo.deleteRecent(r.recentId) } } },
        openRecentSearch = { r -> if (r.kind == null) runSearch(r.label) else r.objectId?.let { open(r.kind, it) } },
        openInstant = { row ->
            val t = row.objectType; val id = row.objectId
            if (t != null && id != null) { scope.launch { graph.repo.recordSearchResult(t, id) }; open(t, id) } else runSearch(search.query)
        },
        favorite = { type, id, on -> act { graph.repo.setFavorite(type, id, on); say(if (on) "Added to favorites" else "Removed from favorites") } },
        library = { type, id, source, on -> act { graph.repo.setInLibrary(type, id, on, source); say(if (on) "Added to library" else "Removed from library") } },
        addToPlaylist = { sheet = Sheet.AddToPlaylist(it) },
        addToTag = { sheet = Sheet.AddToTag(it) },
        // View lyrics on the playing track: lyrics mode inside Now Playing (np_lyrics); another track: the lyrics sheet.
        viewLyrics = { t -> if (np.current?.id == t.id) { lyricsOn = true; sheet = null; npOpen = true } else sheet = Sheet.Lyrics(t) },
        viewCredits = { sheet = Sheet.Credits(it) },
        trackFolder = { t -> graph.repo.trackFolder(t.id) },
        download = { kind, id, title, sub, image ->
            // "You're not on WiFi" first when Wi-Fi only is on and the phone is on mobile data (16.6).
            if (settings.downloadWifiOnly && !graph.downloads.onWifi()) {
                notWifi = Triple(kind, id, Triple(title, sub, image)); notWifiSize = null
                // The size comes from the info route (16.1) for "Downloading this album will use <size> of mobile data".
                scope.launch { notWifiSize = runCatching { graph.repo.session?.let { codes.noa.arc.proto.DownloadApi(it).info(kind, id, settings.downloadQuality) }
                    ?.tracks?.sumOf { it.estimatedSizeBytes.toLong().coerceAtLeast(0) } }.getOrNull()?.let { codes.noa.arc.ui.screens.bytesLabel(it) } }
            }
            else { graph.downloads.download(kind, id, title, sub, image); say("Downloading $title") }
        },
        removeDownload = { kind, id -> graph.downloads.remove(kind, id) },
        downloadStatus = { kind, id -> dlUi.state.items.firstOrNull { it.objectType == kind && it.objectId == id }?.status },
        ban = { type, id, on -> act { graph.repo.setBanned(type, id, on) } },
        deleteFromLibrary = { type, id -> act { graph.repo.deleteFromLibrary(type, id); say("Deleted from library") } },
        openGenre = { push(Route.Genre(it)); sheet = null },
        albumMenu = { a, t -> sheet = Sheet.Album(a, t) },
        queueSeconds = { np.queue.drop(np.index.coerceAtLeast(0)).sumOf { it.lengthSec ?: 0.0 } },
        openSmartDownloads = { push(Route.SmartDownloads) },
        trackMenuIn = { t, ctx -> sheet = Sheet.Track(t, ctx) },
        artistMenu = { sheet = Sheet.Artist(it) },
        compositionMenu = { sheet = Sheet.Composition(it) },
        playlistMenu = { sheet = Sheet.Playlist(it) },
        albumMenuById = { sheet = Sheet.AlbumById(it) },
        openMix = { push(Route.Mix(it)) },
        openDailyPicks = { push(Route.DailyPicks) },
        openPlaylistFolder = { push(Route.PlaylistFolder(it)) },
        downloadInfo = { kind, id, title -> sheet = Sheet.DownloadInfo(kind, id, title) },
        openTidal = { push(Route.Tidal) },
        openTidalList = { kind, category, title -> push(Route.TidalList(kind, category, title)) },
        openTidalGenreList = { kind, path, title -> push(Route.TidalList(kind, "genre", title, path)) },
        openTidalSub = { link, genre -> push(Route.TidalSub(link, genre)) },
        playMix = { id -> scope.launch { runCatching { fetch { graph.repo.mix(id) } }.getOrNull()?.tracks?.takeIf { it.isNotEmpty() }?.let { graph.player.play(it, 0) } ?: say("This mix can't be played") } },
    )
    val museActions = codes.noa.arc.ui.screens.MuseActions(
        edit = { f -> graph.muse.edit(f) }, select = graph.muse::select, create = graph.muse::create, rename = graph.muse::rename, remove = graph.muse::remove,
        reorder = graph.muse::reorder, saveEq = { n -> graph.muse.saveEq(n); say("Saved to EQ presets!") }, applyEq = graph.muse::applyEq, removeEq = graph.muse::removeEq,
        open = { k -> push(Route.Muse(k)) }, openPresets = { push(Route.Muse("presets")) }, close = actions.back, setDevice = graph.muse::setDevice,
        loadOpra = { graph.muse.opraDatabase() }, opraBase = graph.muse.opraBase,
    )
    val dlActions = codes.noa.arc.ui.screens.DownloadActions(
        back = actions.back, open = { d -> if (d.objectType == "album") actions.openAlbum(d.objectId) else actions.openPlaylist(d.objectId) },
        remove = { d -> graph.downloads.remove(d.objectType, d.objectId) }, keep = { d -> graph.downloads.keep(d.objectType, d.objectId) },
        retry = { graph.downloads.retryFailed() }, findMusic = { actions.openBrowser("album") }, openSmart = { push(Route.SmartDownloads) },
        setSmart = { on -> scope.launch { graph.settings.update({ it.copy(smartDownloads = on) }, settings) }
            if (on) scope.launch { runCatching { graph.downloads.smartUpdate(background = false) } } else graph.downloads.turnOffSmart() },
        setBudget = { b -> scope.launch { graph.settings.update({ it.copy(smartBudget = b) }, settings) } },
        setQuality = { q -> scope.launch { graph.settings.update({ it.copy(downloadQuality = q) }, settings) } },
        menu = { d -> if (d.objectType == "album") sheet = Sheet.AlbumById(d.objectId) else sheet = Sheet.Playlist(d.objectId) },
        play = { list, shuffle -> act {
            // The downloads' tracks from their stored pages (they play offline too), item after item.
            val tracks = list.flatMap { d -> graph.downloads.store.loadPage(d.objectType, d.objectId)?.let { p ->
                if (d.objectType == "album") codes.noa.arc.ui.model.AlbumMapper.map(p, d.objectId)?.tracks else codes.noa.arc.ui.model.PageMappers.playlist(p)?.tracks }.orEmpty() }
            if (tracks.isNotEmpty()) { graph.player.setShuffle(shuffle); graph.player.play(if (shuffle) tracks.shuffled() else tracks, 0) }
        } },
        removeAll = { list -> list.forEach { graph.downloads.remove(it.objectType, it.objectId) }; say("Removed from downloads") },
    )
    // Pages: one seekable transition (PaneHost), driven by the stack and, during a predictive back gesture, by the finger.
    var backProgress by remember { mutableStateOf<Float?>(null) }
    var pageSettle by remember { mutableStateOf(0) }
    val pageCache = remember { PageCache() }
    // Now Playing: the same for opening and closing it, a drag down and predictive back.
    val npSeek = remember { androidx.compose.animation.core.SeekableTransitionState(false) }
    var npProgress by remember { mutableStateOf<Float?>(null) }
    var npSettle by remember { mutableStateOf(0) }
    LaunchedEffect(npOpen, npSettle) { npSeek.animateTo(npOpen) }
    LaunchedEffect(Unit) { androidx.compose.runtime.snapshotFlow { npProgress }.collect { p -> if (p != null && npSeek.currentState) npSeek.seekTo(p.coerceIn(0f, 1f), targetState = false) } }
    androidx.activity.compose.PredictiveBackHandler(enabled = !npOpen && stack.size > 1) { progress ->
        try { progress.collect { backProgress = it.progress }; backProgress = null; stack.removeAt(stack.lastIndex) }
        catch (e: kotlin.coroutines.cancellation.CancellationException) { backProgress = null; pageSettle++; throw e }
    }
    androidx.activity.compose.PredictiveBackHandler(enabled = npOpen) { progress ->
        try { progress.collect { npProgress = it.progress }; npProgress = null; npOpen = false }
        catch (e: kotlin.coroutines.cancellation.CancellationException) { npProgress = null; npSettle++; throw e }
    }

    /** A library browser (or a playlist folder's list) with its sheets: Focus, tags, header ⋯. */
    @Composable fun browser(kind: String, showBack: Boolean, folderId: String?, picked: Route?) {
        val folder = folderId?.let { lib.playlistFolders[it] }
        BrowserPane(kind, graph, actions, showBack, settings, filters, onSettings = { f -> scope.launch { graph.settings.update(f, settings) } },
            onFocus = { if (kind == "album") { focusDraft = filters.albumFocus; sheet = Sheet.Focus }
                else { genericDraft = filters.focus[kind] ?: codes.noa.arc.ui.model.GenericFocus(kind); sheet = Sheet.GenericFocusSheet(kind) } },
            onTags = { sheet = Sheet.Tags(kind) }, onHeader = { sheet = Sheet.Header(it) }, folderId = folderId,
            title = folder?.let { if (it.folderType == "tidal") "TIDAL playlists" else it.name }, pickedId = picked?.objectId)
    }

    /** Header ⋯ Play now / Shuffle of the album browser: album after album (the first plays at once, the next ones follow; 50 at most). */
    fun playAlbums(ids: List<String>, shuffle: Boolean) = act {
        val order = if (shuffle) ids.shuffled() else ids
        graph.player.setShuffle(shuffle)
        var started = false
        for (id in order.take(ALBUMS_PER_PLAY)) {
            val tracks = runCatching { if (started) graph.repo.album(id) else fetch { graph.repo.album(id) } }.getOrNull()?.tracks.orEmpty()
            if (tracks.isEmpty()) continue
            if (!started) { graph.player.play(tracks, 0); started = true } else tracks.forEach { graph.player.addToQueue(it) }
        }
    }

    /** The playlist ⋯ for a page or a row: its tracks are fetched when an entry needs them. */
    @Composable fun PlaylistSheet(id: String, onDismiss: () -> Unit) {
        val pl = lib.playlists[id]
        val page by produceState<codes.noa.arc.ui.model.PlaylistData?>(null, id) { value = runCatching { graph.repo.playlist(id) }.getOrNull() }
        val card = page?.playlist ?: pl?.let { codes.noa.arc.ui.model.PageMappers.playlistCard(it) }
        if (card == null) { codes.noa.arc.ui.components.Loading(Modifier.fillMaxWidth().padding(48.dp)); return }
        suspend fun tracks() = page?.tracks ?: graph.repo.playlist(id)?.tracks.orEmpty()
        val local = page?.tracks?.any { it.isLocal } ?: (pl?.isDownloadSupported == true)
        // The folder it is in; the root folder is "Playlists" (null) in the Move playlist picker.
        val folder = (lib.playlistFolders.values.firstOrNull { id in it.childrenIds }?.playlistFolderId ?: pl?.parentId)
            ?.takeIf { it != graph.repo.rootPlaylistFolder()?.playlistFolderId }
        codes.noa.arc.ui.screens.PlaylistMenuContent(
            codes.noa.arc.ui.screens.PlaylistMenuTarget(id, card.name, card.subtitle, pl?.imageUris?.take(4) ?: listOfNotNull(card.image), pl?.canEdit == true,
                pl?.canDelete ?: (pl?.canEdit == true), local, folder),
            actions.queueSeconds(), codes.noa.arc.ui.screens.PlaylistMenuActions(
                play = { act { fetch { tracks() }.takeIf { it.isNotEmpty() }?.let { graph.player.play(it, 0, from = "playlist" to id) } } },
                shuffle = { act { fetch { tracks() }.takeIf { it.isNotEmpty() }?.let { graph.player.setShuffle(true); graph.player.play(it.shuffled(), 0, from = "playlist" to id) } } },
                addNext = { act { tracks().reversed().forEach { graph.player.addNext(it) } } },
                addToQueue = { act { tracks().forEach { graph.player.addToQueue(it) } } },
                downloadState = dlUi.state.items.firstOrNull { it.objectType == "playlist" && it.objectId == id }?.status,
                download = { actions.download("playlist", id, card.name, card.subtitle, card.image) },
                removeDownload = { actions.removeDownload("playlist", id) },
                addToPlaylist = { actions.addToPlaylist(AddTarget(card.name) { graph.repo.playlistTrackIds(id) }) },
                move = { sheet = Sheet.MovePlaylist(id, folder) },
                copy = { act { graph.repo.copyPlaylist(id)?.let { say("${card.name} Copy") } } },
                rename = { prompt = Prompt.RenamePlaylist(id, card.name) },
                delete = { act { graph.repo.deletePlaylist(id); say("${card.name} was deleted"); if (stack.last() == Route.Playlist(id)) actions.back() } },
            ), onDismiss)
    }

    /** A browser's header ⋯ (albums_hdr, lib_Tracks_more, lib_Playlists_more). */
    @Composable fun HeaderSheet(r: HeaderRequest, onDismiss: () -> Unit) {
        when (r.kind) {
            "album" -> codes.noa.arc.ui.screens.BrowserHeaderMenuContent("ALBUMS", "${r.ids.size} albums", { playAlbums(r.ids, false) }, { playAlbums(r.ids, true) },
                if (r.downloadable.isEmpty()) emptyList() else listOf(codes.noa.arc.ui.screens.SheetEntry("Download ${r.downloadable.size} albums", androidx.compose.material.icons.Icons.Rounded.Download) {
                    prompt = Prompt.DownloadAll(r.downloadable) }), onDismiss)
            "track" -> codes.noa.arc.ui.screens.BrowserHeaderMenuContent("TRACKS", "${r.ids.size} Items",
                { act { graph.player.setShuffle(false); fetch { graph.repo.trackItems(r.ids) }.takeIf { it.isNotEmpty() }?.let { graph.player.play(it, 0) } } },
                { act { fetch { graph.repo.trackItems(r.ids) }.takeIf { it.isNotEmpty() }?.let { graph.player.setShuffle(true); graph.player.play(it.shuffled(), 0) } } }, emptyList(), onDismiss)
            else -> codes.noa.arc.ui.screens.BrowserHeaderMenuContent("", "Playlists", null, null, listOf(
                codes.noa.arc.ui.screens.SheetEntry("New playlist...", androidx.compose.material.icons.Icons.Rounded.Add) { prompt = Prompt.NewPlaylistWith(r.folderId, emptyList()) },
                codes.noa.arc.ui.screens.SheetEntry("New folder...", androidx.compose.material.icons.Icons.Rounded.CreateNewFolder) { prompt = Prompt.NewFolder(r.folderId) }), onDismiss)
        }
    }


    val tab = stack.filterIsInstance<Route.Root>().lastOrNull()?.tab ?: Tab.Home
    val npTransition = androidx.compose.animation.core.rememberTransition(npSeek, label = "nowplaying")
    androidx.compose.animation.SharedTransitionLayout {
    CompositionLocalProvider(LocalMarks provides marks, codes.noa.arc.ui.components.LocalPosition provides position, codes.noa.arc.ui.components.LocalSharedScope provides this, LocalPageCache provides pageCache, LocalBrowse provides settings.browse()) {
    Box(Modifier.fillMaxSize()) {
    ArcShell(tab, { t -> npOpen = false; stack.clear(); stack += Route.Root(t) }, np, actions, offline = settings.offlineMode, npTransition = npTransition,
        onOutput = { outputOpen = true }) { wide ->
        PaneHost(stack.toList(), backProgress = { backProgress }, settle = pageSettle, onScene = { shownScene = it }) { r, slot, scene ->
            // Beside its list a browser needs no way back to it; a list that covers another one does.
            val showBack = slot != Slot.Detail
            val picked = scene.panes.last().route.takeIf { slot == Slot.List }
            when {
                r is Route.Root -> when (r.tab) {
                    // Offline (18.2): Home is the offline notice and the downloads; Daily Picks and Core sections are hidden.
                    // Offline (18.2): Home as it was last seen (the cached page, offline_home); never seen: the offline notice and the downloads.
                    Tab.Home -> if (settings.offlineMode) {
                        val cached by produceState<Pair<Boolean, codes.noa.arc.ui.model.HomeData?>>(false to null) { value = true to runCatching { graph.repo.home(settings.showListenLater) }.getOrNull() }
                        when { !cached.first -> HomeScreen(null, actions, wide); cached.second != null -> HomeScreen(cached.second!!.withRecent(recent).withoutDismissed(dismissed), actions, wide)
                            else -> OfflineHome(dlUi, dlActions) { scope.launch { graph.settings.update({ it.copy(offlineMode = false) }, settings) } } }
                    } else Loaded(r to settings.showListenLater, { graph.repo.home(settings.showListenLater) }, seed = seed.first) { HomeScreen(it?.withRecent(recent)?.withoutDismissed(dismissed), actions, wide) }
                    Tab.Search -> {
                        LaunchedEffect(Unit) { search.open() }
                        // Offline (offline_radio): a search answers from the cached pages; tracks that are not downloaded say "Unavailable".
                        val sd = search.data.let { d -> if (!settings.offlineMode) d else { val have = dlUi.state.tracks.filterValues { it.status == "completed" }.keys
                            d.copy(tracks = d.tracks.map { t -> if (t.id in have) t else t.copy(subtitle = "Unavailable · " + t.subtitle) }) } }
                        SearchScreen(search.query, search.mode, sd.copy(recent = recentSearches, services = search.services), actions, onQuery = search::type,
                            loading = search.loading, error = search.error, onRetry = search::retry, picked = picked)
                    }
                    Tab.Library -> LibraryScreen(actions, when (val d = scene.panes.last().route) { is Route.Browser -> d.kind; is Route.PlaylistFolder -> "playlists"; Route.Folders -> "folders"; Route.Downloads -> "downloads"; else -> null })
                    Tab.Dsp -> MuseScreen(museUi, museActions, directState.active && usbState.active == null)
                }
                r is Route.Album -> Loaded(r to settings.offlineMode, { if (settings.offlineMode) graph.downloads.store.loadPage("album", r.id)?.let { codes.noa.arc.ui.model.AlbumMapper.map(it, r.id) } else graph.repo.album(r.id) }) { AlbumScreen(it, np.current?.id, actions, listenLater = graph.repo.isListenLater("album", r.id)) }
                r is Route.Artist -> Loaded(r, { graph.repo.artist(r.id) }) { ArtistScreen(it, np.current?.id, actions, listenLater = graph.repo.isListenLater("artist", r.id),
                    loadDiscography = { o -> graph.repo.artistDiscography(r.id, o) }, loadCompositions = { o -> graph.repo.artistCompositions(r.id, o) }) }
                r is Route.Playlist -> Loaded(Triple(r, settings.offlineMode, playlistVersion), { if (settings.offlineMode) graph.downloads.store.loadPage("playlist", r.id)?.let { codes.noa.arc.ui.model.PageMappers.playlist(it) } else graph.repo.playlist(r.id) }) { PlaylistScreen(it, np.current?.id, actions, canEdit = lib.playlists[r.id]?.canEdit == true,
                    onMove = { from, to -> act { graph.repo.movePlaylistItem(r.id, from, to) } }) }
                // A new All recordings view or sort loads the page again; the page shown so far stays until it arrives.
                r is Route.Composition -> {
                    var comp by remember(r.id) { mutableStateOf<codes.noa.arc.ui.model.CompositionData?>(null) }
                    var failed by remember(r.id) { mutableStateOf<String?>(null) }
                    var attempt by remember(r.id) { mutableStateOf(0) }
                    LaunchedEffect(r.id, compOpts, attempt, settings.browse()) { runCatching { graph.repo.composition(r.id, compOpts) }
                        .onSuccess { comp = it; failed = if (it == null) "Not found" else null }.onFailure { failed = it.message ?: "Something went wrong" } }
                    val f = failed
                    if (comp == null && f != null) ErrorBox(f) { attempt++ } else CompositionScreen(comp, actions, onOptions = { compOpts = it })
                }
                r is Route.Browser -> browser(r.kind, showBack, null, picked)
                r is Route.PlaylistFolder -> browser("playlists", true, r.id, picked)
                r is Route.Mix -> Loaded(r, { graph.repo.mix(r.id) }) { codes.noa.arc.ui.screens.MixScreen(it, np.current?.id, actions) { t, l -> sheet = Sheet.MixMenu(t, l) } }
                r == Route.DailyPicks -> Loaded(r, { graph.repo.dailyPicks() }) { codes.noa.arc.ui.screens.DailyPicksScreen(it, actions) }
                r == Route.Tidal -> Loaded(r, { graph.repo.tidalLanding() }) { codes.noa.arc.ui.screens.TidalScreen(it, actions) }
                r is Route.TidalList -> Loaded(r, { graph.repo.tidalList(r.kind, r.category, r.title, genrePath = r.genrePath) }) { codes.noa.arc.ui.screens.TidalListScreen(it, r.title, actions) }
                r is Route.TidalSub -> Loaded(r, { graph.repo.tidalSubPage(r.link, r.genre) }) { codes.noa.arc.ui.screens.TidalSubScreen(it, actions) }
                r == Route.Folders -> Loaded(r, { graph.repo.folderRoot() }) { FolderBrowserScreen(it, actions, showTopBar = showBack) }
                r is Route.Folder -> Loaded(r, { graph.repo.folder(r.location) }) { FolderScreen(it, np.current?.id, actions, coverArt = settings.folderCoverArt) }
                r is Route.AlbumList -> codes.noa.arc.ui.screens.AlbumListScreen(r.title, r.albums, r.singles, actions)
                r is Route.ArtistList -> codes.noa.arc.ui.screens.ArtistListScreen(r.title, r.artists, actions)
                r is Route.TrackList -> codes.noa.arc.ui.screens.TrackListScreen(r.title, r.tracks, np.current?.id, actions)
                r is Route.RecentActivity -> codes.noa.arc.ui.screens.RecentActivityScreen(recent?.let { it.copy(cont = null) }, r.tab, actions)
                r == Route.ListenLater -> Loaded(r to lib.listenLater.hashCode(), { graph.repo.listenLaterPage() }) {
                    ListenLaterScreen(it, actions, onMarkAllUnplayed = { act { graph.repo.listenLaterBulk(clear = false) } }, onClearAll = { act { graph.repo.listenLaterBulk(clear = true) } }) }
                r is Route.Genre -> Loaded(r, { graph.repo.genre(r.name) }) { GenreScreen(it, actions, onMore = { k ->
                    filters.albumFocus = codes.noa.arc.ui.model.FocusState(genres = setOf(r.name)); actions.openBrowser(k) }) }
                r == Route.SmartDownloads -> {
                    LaunchedEffect(Unit) { graph.downloads.refreshSmartInfo() }
                    SmartDownloadsScreen(settings.smartDownloads, settings.smartBudget, settings.downloadQuality, graph.downloads.storage(), smartUi.smartBytes, smartUi.bytesPerSecond, dlActions,
                        funPick = remember { java.security.SecureRandom().nextInt(2) })
                }
                r is Route.Muse -> if (r.page == "presets") PresetsEditScreen(museUi, museActions) else if (r.page == "device") codes.noa.arc.ui.screens.DeviceSetupScreen(museUi, museActions) else {
                    MusePage(r.page, museUi, museActions)
                }
                r == Route.Settings -> SettingsScreen(settings, conn, BuildConfig.VERSION_NAME, actions,
                    onChange = { f -> scope.launch { graph.settings.update(f, settings) } }, onImportConstants = onboarding.importConstants,
                    onDisconnect = { graph.repo.disconnect() },
                    onRefreshKeys = { scope.launch { graph.repo.refreshConstants(); graph.repo.conn.value.error?.let { say(it) } ?: say("App keys are up to date") } },
                    usb = usbState,
                    leveling = settings.volumeLeveling,
                    onLeveling = { v -> scope.launch { graph.settings.update({ it.copy(volumeLeveling = v) }, settings) }
                        graph.muse.edit { s -> val l = s.leveling!!; s.copy(leveling = l.copy(enabled = v != "off", mode = if (v == "off") l.mode else v)) } },
                    storage = graph.downloads.storage(), onRemoveAllDownloads = { graph.downloads.removeAll() }, onSmartDownloads = { push(Route.SmartDownloads) },
                    onEditorialSources = { push(Route.EditorialSources) }, onNameLanguages = { push(Route.NameLanguages) }, onLicenses = { push(Route.Licenses()) })
                r is Route.Licenses -> codes.noa.arc.ui.screens.LicensesScreen(r.file, actions.back) { push(Route.Licenses(it)) }
                r == Route.Downloads -> DownloadsScreen(dlUi, dlActions, showBack = showBack)
                r == Route.EditorialSources -> codes.noa.arc.ui.screens.EditorialSourcesScreen(settings, actions.back) { f -> scope.launch { graph.settings.update(f, settings) } }
                r == Route.NameLanguages -> codes.noa.arc.ui.screens.NameLanguagesScreen(settings, actions.back) { f -> scope.launch { graph.settings.update(f, settings) } }
            }
        }
    }
    // Now Playing grows out of the mini player and shrinks back into it (shared container and cover); a drag down or
    // predictive back drives the same transition with the finger.
    npTransition.AnimatedVisibility(visible = { it }, enter = fadeIn(MaterialTheme.motionScheme.defaultEffectsSpec()), exit = fadeOut(MaterialTheme.motionScheme.defaultEffectsSpec())) {
        CompositionLocalProvider(codes.noa.arc.ui.components.LocalNpVisibility provides this) {
            val cur = np.current
            val lyr by produceState<LyricsState?>(null, cur?.id, lyricsOn) {
                value = if (!lyricsOn || cur == null) null else { value = LyricsState.Loading
                    runCatching { graph.repo.lyrics(cur) }.fold({ it?.let { d -> LyricsState.Loaded(d) } ?: LyricsState.None }, { LyricsState.Failed }) }
            }
            Box(Modifier.fillMaxSize()) {
                NowPlayingScreen(np.copy(qualityLabel = pathLabel(np, museUi.active)), actions, usbState, graph.usb::setVolume, museUi.active, lyr,
                    onLyrics = { lyricsOn = it }, onMuse = { push(Route.Root(Tab.Dsp)) },
                    dismiss = codes.noa.arc.ui.screens.NpDismiss(onDrag = { npProgress = it }, onEnd = { close -> npProgress = null; if (close) npOpen = false else npSettle++ }), direct = directState,
                    radio = settings.autoRadio || np.radioActive)
            }
        }
    }
    // What was tapped is still being fetched; from there on the play button shows it.
    if (codes.noa.arc.ui.components.rememberLoading(fetching > 0 || (np.buffering && np.current == null)))
        androidx.compose.material3.LinearWavyProgressIndicator(Modifier.fillMaxWidth().align(Alignment.TopCenter).statusBarsPadding())
    // The APK download of a key refresh (doc 14) runs in the background; show it while it lasts.
    conn.download?.let { (d, t) -> androidx.compose.material3.LinearProgressIndicator(progress = { if (t > 0) d.toFloat() / t else 0f },
        Modifier.fillMaxWidth().align(Alignment.TopCenter).statusBarsPadding()) }
    SnackbarHost(snack, Modifier.align(Alignment.BottomCenter).navigationBarsPadding().padding(bottom = 140.dp))
    }
    sheet?.let { sh ->
        val close = { sheet = null }
        // Focus is a full-height sheet (focus_0): never half expanded, so Reset / Apply stay on screen.
        ModalBottomSheet(onDismissRequest = close, sheetState = androidx.compose.material3.rememberModalBottomSheetState(skipPartiallyExpanded = sh is Sheet.Focus)) {
            when (sh) {
                is Sheet.Track -> TrackMenuContent(sh.t, actions.queueSeconds(), actions, { if (sheet === sh) sheet = null }, sh.ctx,
                    onRemoveFromPlaylist = { (sh.ctx as? TrackContext.Playlist)?.let { c -> act { graph.repo.removeFromPlaylist(c.playlistId, c.index); playlistVersion++; say("Removed from playlist") } } })
                is Sheet.AlbumById -> {
                    // Offline the album comes from its stored download page, as Route.Album does.
                    val album by produceState<codes.noa.arc.ui.model.AlbumData?>(null, sh.id) { value = runCatching { graph.repo.album(sh.id) }.getOrNull()
                        ?: graph.downloads.store.loadPage("album", sh.id)?.let { codes.noa.arc.ui.model.AlbumMapper.map(it, sh.id) } }
                    album?.let { AlbumMenuContent(it.album, it.tracks, actions.queueSeconds(), actions) { if (sheet === sh) sheet = null } } ?: codes.noa.arc.ui.components.Loading(Modifier.fillMaxWidth().padding(48.dp))
                }
                is Sheet.Artist -> codes.noa.arc.ui.screens.ArtistMenuContent(sh.a, actions, onPlay = { actions.startRadio(codes.noa.arc.proto.RadioType.PlayArtist, sh.a.id) }) { if (sheet === sh) sheet = null }
                is Sheet.Composition -> codes.noa.arc.ui.screens.CompositionMenuContent(sh.c, actions) { if (sheet === sh) sheet = null }
                is Sheet.Playlist -> PlaylistSheet(sh.id) { if (sheet === sh) sheet = null }
                is Sheet.Header -> HeaderSheet(sh.r) { if (sheet === sh) sheet = null }
                is Sheet.Tags -> codes.noa.arc.ui.screens.TagFilterContent(graph.repo.tags().map { t -> PickRow(t.tagId, t.name ?: "", "${t.itemCount ?: t.items.size} items", null) },
                    filters.tags[sh.kind].orEmpty()) { id -> val cur = filters.tags[sh.kind].orEmpty(); filters.tags = filters.tags + (sh.kind to (if (id in cur) cur - id else cur + id)) }
                is Sheet.GenericFocusSheet -> {
                    var info by remember { mutableStateOf<codes.noa.arc.ui.model.FocusInfoUi?>(null) }
                    LaunchedEffect(genericDraft) { info = null; info = runCatching { graph.repo.focusInfo(sh.kind, genericDraft) }.getOrNull() }
                    codes.noa.arc.ui.screens.GenericFocusContent(genericDraft, info, onChange = { genericDraft = it },
                        onApply = { filters.focus = filters.focus + (sh.kind to genericDraft); sheet = null },
                        onReset = { genericDraft = codes.noa.arc.ui.model.GenericFocus(sh.kind) }, onClose = { sheet = null })
                }
                is Sheet.DownloadInfo -> {
                    val item = dlUi.state.items.firstOrNull { it.objectType == sh.kind && it.objectId == sh.id }
                    codes.noa.arc.ui.screens.DownloadInfoContent(item?.image, sh.title, item?.let { codes.noa.arc.ui.screens.downloadLine(it, dlUi.state) } ?: "",
                        onRemove = { graph.downloads.remove(sh.kind, sh.id); say("Removed from downloads") }, onViewAll = { actions.openDownloads() }) { if (sheet === sh) sheet = null }
                }
                is Sheet.MovePlaylist -> codes.noa.arc.ui.screens.FolderPickContent("Move playlist", graph.repo.movableFolders().map { it.playlistFolderId to (it.name ?: "") }, sh.current) { to ->
                    sheet = null; act { graph.repo.movePlaylist(sh.id, to); say("Moved to ${to?.let { lib.playlistFolders[it]?.name } ?: "Playlists"}") } }
                is Sheet.MixMenu -> codes.noa.arc.ui.screens.MenuSheet({ codes.noa.arc.ui.screens.SheetHeader(sh.tracks.firstOrNull()?.image, sh.title, "") }, emptyList(), listOf(listOf(
                    codes.noa.arc.ui.screens.SheetEntry("Add to playlist...", androidx.compose.material.icons.Icons.AutoMirrored.Rounded.PlaylistAdd) { actions.addToPlaylist(AddTarget(sh.title) { sh.tracks.map { it.id } }) },
                    codes.noa.arc.ui.screens.SheetEntry("Save as a playlist...", androidx.compose.material.icons.Icons.Rounded.Add) { prompt = Prompt.NewPlaylistWith(null, sh.tracks.map { it.id }) },
                )), { if (sheet === sh) sheet = null })
                is Sheet.Album -> AlbumMenuContent(sh.a, sh.tracks, actions.queueSeconds(), actions) { if (sheet === sh) sheet = null }
                Sheet.Focus -> {
                    LaunchedEffect(focusDraft) { focusInfo = null; focusInfo = runCatching { graph.repo.focusInfo(focusDraft) }.getOrNull() }
                    FocusSheetContent(focusDraft, focusInfo, onChange = { focusDraft = it }, onApply = { filters.albumFocus = focusDraft; sheet = null },
                        onReset = { focusDraft = codes.noa.arc.ui.model.FocusState() }, onClose = { sheet = null })
                }
                is Sheet.AddToPlaylist -> PickerSheetContent("Add to playlist", "New playlist...",
                    graph.repo.editablePlaylists().map { p -> PickRow(p.playlistId, p.name ?: "", "${p.itemCount ?: p.items?.size ?: 0} tracks", p.image) },
                    "You haven't created any playlists yet", PlaylistIcon, onNew = { sheet = null; prompt = Prompt.NewPlaylist(sh.target) }) { row ->
                    sheet = null
                    act {
                        val ids = sh.target.trackIds()
                        val dups = codes.noa.arc.proto.CollectionEdits.duplicateTracks(graph.repo.playlistItems(row.id), ids)
                        if (dups.isEmpty()) { graph.repo.addToPlaylist(row.id, ids, false); say("Added to ${row.title}") }
                        else prompt = Prompt.Duplicates(row.id, row.title, ids, dups.size)
                    }
                }
                is Sheet.AddToTag -> PickerSheetContent("Add to tag", "New tag...",
                    graph.repo.tags().map { t -> PickRow(t.tagId, t.name ?: "", "${t.itemCount ?: t.items.size} items", t.imageUris.firstOrNull() ?: t.items.firstOrNull()?.imageUri) },
                    "You haven't created any tags yet", TagIcon, onNew = { sheet = null; prompt = Prompt.NewTag(sh.target) }) { row ->
                    sheet = null
                    act { graph.repo.addToTag(row.id, codes.noa.arc.proto.TagItem(sh.target.objectType, sh.target.objectId)); say("Added to ${row.title}") }
                }
                is Sheet.Lyrics -> {
                    val state by produceState<LyricsState>(LyricsState.Loading, sh.t.id) {
                        value = runCatching { graph.repo.lyrics(sh.t) }.fold({ it?.let { d -> LyricsState.Loaded(d) } ?: LyricsState.None }, { LyricsState.Failed })
                    }
                    LyricsSheetContent(sh.t, state, position().takeIf { np.current?.id == sh.t.id }, actions.seek)
                }
                is Sheet.Credits -> CreditsSheetContent(sh.t) { id -> sheet = null; actions.openArtist(id) }
            }
        }
    }
    when (val p = prompt) {
        is Prompt.NewPlaylist -> NameDialog("New playlist", "Playlist name", "Create playlist", onDismiss = { prompt = null }) { name ->
            prompt = null; act { graph.repo.createPlaylist(name, p.target.trackIds()); say("Added to $name") }
        }
        is Prompt.NewTag -> NameDialog("Create new tag", "My new tag", "Create tag", onDismiss = { prompt = null }) { name ->
            prompt = null; act { graph.repo.createTag(name, codes.noa.arc.proto.TagItem(p.target.objectType, p.target.objectId)); say("Added to $name") }
        }
        is Prompt.Duplicates -> DuplicateDialog(p.name, p.trackIds.size, p.duplicates, onDismiss = { prompt = null }) { skip ->
            prompt = null; act { graph.repo.addToPlaylist(p.playlistId, p.trackIds, skip); say("Added to ${p.name}") }
        }
        is Prompt.RenamePlaylist -> NameDialog("Rename playlist", "Playlist name", "Rename", onDismiss = { prompt = null }, initial = p.name) { name ->
            prompt = null; act { graph.repo.renamePlaylist(p.id, name); playlistVersion++ }
        }
        is Prompt.NewFolder -> NameDialog("New folder", "Folder name", "Create folder", onDismiss = { prompt = null }) { name ->
            prompt = null; act { graph.repo.createPlaylistFolder(name, p.parentId) }
        }
        is Prompt.NewPlaylistWith -> NameDialog("New playlist", "Playlist name", "Create playlist", onDismiss = { prompt = null }) { name ->
            prompt = null; act { graph.repo.createPlaylist(name, p.trackIds, p.parentId); if (p.trackIds.isNotEmpty()) say("Added to $name") }
        }
        is Prompt.DownloadAll -> androidx.compose.material3.AlertDialog(onDismissRequest = { prompt = null }, title = { Text("Download ${p.ids.size} albums") },
            text = { Text("Every one of these albums will be downloaded to this device.") },
            dismissButton = { androidx.compose.material3.TextButton(onClick = { prompt = null }) { Text("Cancel") } },
            confirmButton = { androidx.compose.material3.TextButton(onClick = { prompt = null; act {
                for (part in p.ids.chunked(100)) graph.repo.metadataAlbums(part).forEach { a -> graph.downloads.download("album", a.albumId, a.title ?: "", a.albumArtist ?: "", a.imageUri) }
                say("Downloading ${p.ids.size} albums")
            } }) { Text("Download") } })
        null -> {}
    }
    notWifi?.let { (kind, id, meta) ->
        androidx.compose.material3.AlertDialog(onDismissRequest = { notWifi = null }, title = { Text("You're not on WiFi") },
            text = { Text("Downloading this ${if (kind == "album") "album" else "playlist"} will use ${notWifiSize ?: "some"} of mobile data") },
            dismissButton = { androidx.compose.material3.TextButton(onClick = { notWifi = null; graph.downloads.download(kind, id, meta.first, meta.second, meta.third) }) { Text("Download on Wi-Fi") } },
            confirmButton = { androidx.compose.material3.TextButton(onClick = { notWifi = null; graph.downloads.download(kind, id, meta.first, meta.second, meta.third, anyNetwork = true) }) { Text("Download anyway") } })
    }
    if (outputOpen) ModalBottomSheet(onDismissRequest = { outputOpen = false }) { codes.noa.arc.ui.screens.SignalPathContent(np.copy(qualityLabel = pathLabel(np, museUi.active)), usbState, graph.usb::setVolume, museUi.active, directState) }
    if (queueOpen) ModalBottomSheet(onDismissRequest = { queueOpen = false }) { QueueSheetContent(np, actions, radio = settings.autoRadio || np.radioActive) }
    }
    }
}

/** The quality pill names the worst tier on the path (section 22): what the Core sent, and MUSE's stages when they run. */
private fun pathLabel(np: codes.noa.arc.player.NowPlaying, muse: codes.noa.arc.player.muse.MusePlan?): String? =
    codes.noa.arc.proto.Tier.worst(np.sourcePath.map { it.quality } + muse?.stages?.map { it.quality }.orEmpty())?.label

/** Offline Home: ARC's notice with "Disable offline mode to reconnect", then the downloads. */
@Composable
fun OfflineHome(ui: codes.noa.arc.data.DownloadsUi, a: codes.noa.arc.ui.screens.DownloadActions, goOnline: () -> Unit) {
    val notice: @Composable (Modifier) -> Unit = { m ->
        androidx.compose.material3.Card(m, colors = androidx.compose.material3.CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.secondaryContainer)) {
            Column(Modifier.padding(16.dp)) {
                Text("Offline mode enabled", style = MaterialTheme.typography.titleMedium)
                Text("Loom ARC is offline. Go online or listen to your Downloads.", style = MaterialTheme.typography.bodyMedium)
                androidx.compose.material3.TextButton(onClick = goOnline) { Text("Disable offline mode to reconnect") }
            }
        }
    }
    codes.noa.arc.ui.components.Adaptive { w ->
        // Expanded: the notice as a side pane, the downloads beside it (no card stretched across the whole screen).
        if (w.twoPane) Row(Modifier.fillMaxSize()) {
            notice(Modifier.width(320.dp).padding(16.dp))
            Box(Modifier.weight(1f)) { DownloadsScreen(ui, a, showBack = false) }
        } else Column(Modifier.fillMaxSize()) {
            notice(Modifier.fillMaxWidth().padding(16.dp))
            Box(Modifier.weight(1f)) { DownloadsScreen(ui, a, showBack = false) }
        }
    }
}

/** Albums the header Play now / Shuffle queue at most [impl]: ARC queues album after album; Loom stops at 50. */
private const val ALBUMS_PER_PLAY = 50

/** Home without the Continue Listening offers the user dismissed (the tile goes away at once). */
/** Home with Recent Activity first (it is read apart from the page, see `recent`). */
private fun codes.noa.arc.ui.model.HomeData.withRecent(r: codes.noa.arc.ui.model.HomeSection.RecentActivity?) =
    copy(sections = listOfNotNull(r) + sections.filter { it !is codes.noa.arc.ui.model.HomeSection.RecentActivity })

private fun codes.noa.arc.ui.model.HomeData.withoutDismissed(d: Set<Pair<String, String?>>) = copy(sections = sections.map { s ->
    if (s is codes.noa.arc.ui.model.HomeSection.RecentActivity && s.cont != null && (s.cont.session.zoneId to s.cont.session.startedAt) in d) s.copy(cont = null) else s
})

/**
 * Loads [page]'s data, shows the loading state meanwhile and a retry box on failure. A page read before shows at once
 * from the page cache while it is read again (back, predictive back); new content fades in instead of popping.
 */
@Composable
private fun <T> Loaded(page: Any, load: suspend () -> T?, seed: T? = null, content: @Composable (T?) -> Unit) {
    val key = page to LocalBrowse.current
    val cache = LocalPageCache.current
    var attempt by remember(key) { mutableStateOf(0) }
    // [seed]: the page as last read from disk (Home at start), shown until the fresh one arrives.
    @Suppress("UNCHECKED_CAST")
    val cached: Result<T?>? = remember(key) { (cache?.get(key) as T? ?: seed)?.let { Result.success<T?>(it) } }
    val result by produceState(cached, key, attempt) {
        val r = runCatching { load() }
        coroutineContext.ensureActive()   // replaced by a newer load: not a failure to show
        // A failed refresh keeps the cached page on screen.
        if (r.isSuccess || value == null) value = r
        r.getOrNull()?.let { cache?.put(key, it) }
    }
    val r = result
    val phase = when { r == null -> 0; r.isFailure || r.getOrNull() == null -> 1; else -> 2 }
    androidx.compose.animation.Crossfade(phase, animationSpec = MaterialTheme.motionScheme.defaultEffectsSpec(), label = "loaded") { ph ->
        when (ph) {
            0 -> content(null)
            1 -> if (r?.isFailure == true) ErrorBox(r.exceptionOrNull()?.message ?: "Something went wrong") { attempt++ } else ErrorBox("Not found") { attempt++ }
            else -> content(result?.getOrNull())
        }
    }
}
