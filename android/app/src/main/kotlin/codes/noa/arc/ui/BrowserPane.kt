package codes.noa.arc.ui

import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateMapOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import codes.noa.arc.AppGraph
import codes.noa.arc.data.ArcRepository
import codes.noa.arc.data.DownloadsUi
import codes.noa.arc.data.UserSettings
import codes.noa.arc.ui.model.BrowserPage
import codes.noa.arc.ui.model.BrowserPrefs
import codes.noa.arc.ui.model.BrowserRow
import codes.noa.arc.ui.model.BrowserSorts
import codes.noa.arc.ui.model.FocusState
import codes.noa.arc.ui.model.GenericFocus
import codes.noa.arc.ui.model.playlistSorts
import codes.noa.arc.ui.screens.BrowserCallbacks
import codes.noa.arc.ui.screens.BrowserScreen
import codes.noa.arc.ui.screens.BrowserUi
import codes.noa.arc.ui.screens.ErrorBox
import kotlinx.coroutines.ensureActive
import kotlinx.coroutines.launch

/** The filters each library browser keeps while the app runs: heart, tags, download, Focus, text. */
class LibraryFilters {
    var favorites by mutableStateOf(mapOf<String, Boolean>())
    var tags by mutableStateOf(mapOf<String, Set<String>>())
    var downloaded by mutableStateOf(mapOf<String, Boolean>())
    var albumFocus by mutableStateOf(FocusState())
    var focus by mutableStateOf(mapOf<String, GenericFocus>())
    var text by mutableStateOf(mapOf<String, String>())

    fun reset(kind: String) {
        favorites = favorites - kind; tags = tags - kind; downloaded = downloaded - kind; text = text - kind
        if (kind == "album") albumFocus = FocusState() else focus = focus - kind
    }
    fun focusCount(kind: String) = if (kind == "album") albumFocus.count else focus[kind]?.count ?: 0
}

/** What the browser's header ⋯ acts on: the kind, the ids in their order, how many of them can be downloaded, the folder. */
data class HeaderRequest(val kind: String, val ids: List<String>, val downloadable: List<String>, val folderId: String?)

/** Downloaded albums / playlists (completed) and their tracks, for the download filters and offline. */
fun downloadedIds(ui: DownloadsUi, type: String): List<String> = ui.state.items.filter { it.objectType == type && it.status == "completed" }.map { it.objectId }

/**
 * One library browser wired to the Core: loads the page for the current filters, draws rows from the objects as they
 * scroll into view, keeps the sort per browser in the settings, and hands the ⋯ menus to the app.
 */
@Composable
fun BrowserPane(kind: String, graph: AppGraph, actions: Actions, showBack: Boolean, settings: UserSettings, filters: LibraryFilters,
                onSettings: ((UserSettings) -> UserSettings) -> Unit, onFocus: () -> Unit, onTags: () -> Unit, onHeader: (HeaderRequest) -> Unit,
                folderId: String? = null, title: String? = null, pickedId: String? = null) {
    val scope = rememberCoroutineScope()
    val dl by graph.downloads.ui.collectAsStateWithLifecycle()
    val lib by graph.repo.library.collectAsStateWithLifecycle()
    val offline = settings.offlineMode
    val prefs = BrowserPrefs.of(kind, settings.browserPrefs)
    val fav = filters.favorites[kind] == true
    val tags = filters.tags[kind].orEmpty()
    val downloaded = filters.downloaded[kind] == true || (offline && kind in setOf("album", "playlists"))
    val focus = if (kind == "album") filters.albumFocus.takeIf { it.active }?.criteria() else filters.focus[kind]?.takeIf { it.active }?.criteria()
    val dlAlbums = downloadedIds(dl, "album")
    val playlistsKey = if (kind == "playlists") lib.playlists.hashCode() * 31 + lib.playlistFolders.hashCode() else 0
    // The browse settings (names and dates for sorting, hidden items, languages) change the Core's lists: load again.
    val key = listOf(kind, folderId, fav, tags, downloaded, focus, offline, playlistsKey, if (downloaded) dlAlbums else null, settings.browse())
    // As last read, at once: without its rows the list had nothing to scroll back to when the page came back.
    val cache = LocalPageCache.current
    @Suppress("UNCHECKED_CAST")
    var page by remember(key) { mutableStateOf(cache?.get(key) as BrowserPage?) }
    var error by remember(key) { mutableStateOf<String?>(null) }
    var attempt by remember(key) { mutableStateOf(0) }
    LaunchedEffect(key, attempt) {
        error = null
        runCatching {
            when {
                offline -> offlinePage(kind, dl)
                kind == "playlists" -> graph.repo.playlistPage(folderId).let { p ->
                    if (!downloaded) p else { val keep = downloadedIds(dl, "playlist").toSet(); p.copy(sorts = p.sorts.mapValues { (_, ids) -> ids.filter { it in keep } }) } }
                // The download filter keeps what is on the device, here: ARC filters the browsers locally (doc 18.2), the Core
                // never hears of it (an empty `requireDownloadedIds` would mean no filter there).
                else -> graph.repo.browserPage(kind, ArcRepository.BrowserFilter(fav, tags.toList(), null, focus)).let { p ->
                    if (!downloaded) p else {
                        val keep = if (kind == "track") dl.state.tracks.filterValues { it.status == "completed" }.keys else dlAlbums.toSet()
                        p.copy(sorts = p.sorts.mapValues { (_, ids) -> ids.filter { it in keep } }) } }
            }
        }.onSuccess { page = it; cache?.put(key, it) }.onFailure { ensureActive(); error = it.message ?: "Something went wrong" }
    }
    @Suppress("UNCHECKED_CAST")
    val rows = remember(kind, settings.browse()) { val k = listOf("rows", kind, settings.browse())
        cache?.get(k) as androidx.compose.runtime.snapshots.SnapshotStateMap<String, BrowserRow>? ?: mutableStateMapOf<String, BrowserRow>().also { cache?.put(k, it) } }
    val pending = remember(kind, settings.browse()) { HashSet<String>() }
    val tipShown = settings.browserPrefs["tip.random"] == "shown"
    var tipVisible by remember { mutableStateOf(false) }
    LaunchedEffect(prefs.sort) { if (prefs.sort == BrowserSorts.RANDOM && !tipShown) { tipVisible = true; onSettings { it.copy(browserPrefs = it.browserPrefs + ("tip.random" to "shown")) } } }
    fun setPrefs(p: BrowserPrefs) = onSettings { s ->
        // Choosing Random (again) makes a new order; it stays until Random is chosen again (`randomSortSeed`).
        val seed = if (p.sort == BrowserSorts.RANDOM && (prefs.sort != BrowserSorts.RANDOM || p == prefs)) mapOf("$kind.seed" to System.nanoTime().toString()) else emptyMap()
        s.copy(browserPrefs = s.browserPrefs + BrowserPrefs.save(kind, p) + seed)
    }
    val err = error
    if (err != null && page == null) { ErrorBox(err) { attempt++ }; return }
    val seed = settings.browserPrefs["$kind.seed"]?.toLongOrNull() ?: 0L
    val text = filters.text[kind] ?: ""
    // The order is worked out once per page, sort and filter text, not again on every row that arrives.
    val shown = remember(page, prefs, seed, text) { page?.ids(prefs, seed, text) }
    val ui = BrowserUi(title ?: (codes.noa.arc.ui.screens.LIBRARY_ENTRIES.firstOrNull { it.second == kind }?.first ?: kind), kind, page, prefs, rows,
        favorites = fav, tags = tags.size, downloaded = downloaded, focusCount = filters.focusCount(kind), text = text,
        seed = seed, randomTip = tipVisible, offline = offline, shownIds = shown)
    val p = page
    BrowserScreen(ui, actions, showBack, BrowserCallbacks(
        onPrefs = ::setPrefs,
        onFavorites = if (kind != "playlists") { on -> filters.favorites = filters.favorites + (kind to on) } else null,
        onTags = if (kind != "playlists") onTags else null,
        onDownloaded = if (kind in setOf("album", "track", "playlists")) { on -> filters.downloaded = filters.downloaded + (kind to on) } else null,
        onFocus = if (kind != "playlists") onFocus else null,
        onText = { t -> filters.text = filters.text + (kind to t) },
        onVisible = { ids ->
            val need = ids.filter { it !in rows && it !in pending && p?.rows?.containsKey(it) != true }
            if (need.isNotEmpty() && !offline) { pending += need
                scope.launch { runCatching { graph.repo.browserRows(kind, need) }.onSuccess { it.forEach { r -> rows[r.id] = r } }; pending -= need.toSet() } }
        },
        onRowMenu = { r -> when (r.kind) {
            "album" -> actions.albumMenuById(r.id); "track" -> r.track?.let(actions.trackMenu)
            "artist", "composer" -> actions.artistMenu(codes.noa.arc.ui.model.ArtistCard(r.id, r.title, r.image, r.source))
            "composition" -> actions.compositionMenu(CompositionTarget(r.id, r.title, r.artists, r.image, r.source))
            "playlist" -> actions.playlistMenu(r.id)
        } },
        // ARC has a header ⋯ on Albums, Tracks and Playlists only (and Downloads).
        onHeaderMenu = if (kind in setOf("album", "track", "playlists") && p != null) { { onHeader(HeaderRequest(kind, ui.ids, ui.ids.filter { it in p.downloadable }, folderId)) } } else null,
        onFolder = { f -> actions.openPlaylistFolder(f.id) },
        onDismissTip = { tipVisible = false },
        onReset = { filters.reset(kind) },
    ), pickedId)
}

/** Offline (18.2): the album and playlist browsers list what is downloaded, rows from the download store; the rest are empty. */
private fun offlinePage(kind: String, dl: DownloadsUi): BrowserPage {
    val type = when (kind) { "playlists" -> "playlist"; "album" -> "album"; else -> return BrowserPage(kind, emptyMap()) }
    val items = dl.state.items.filter { it.objectType == type && it.status == "completed" }
    val rows = items.associate { it.objectId to BrowserRow(it.objectId, it.title, it.subtitle, it.image, if (type == "playlist") "playlist" else "album", source = "Local") }
    val byTitle = items.sortedBy { it.title.lowercase() }.map { it.objectId }
    val sorts = if (kind == "playlists") playlistSorts(emptyList()).mapValues { byTitle } else BrowserSorts.options(kind).associate { it.key to byTitle }
    return BrowserPage(kind, sorts, rows = rows, filterKeys = rows.mapValues { listOf(it.value.title, it.value.subtitle) })
}
