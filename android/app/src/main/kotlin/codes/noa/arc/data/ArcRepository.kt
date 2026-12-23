package codes.noa.arc.data

import codes.noa.arc.proto.AlbumLite
import codes.noa.arc.proto.AppConstants
import codes.noa.arc.proto.ApkCancelled
import codes.noa.arc.proto.ApkConstantsSource
import codes.noa.arc.proto.ApkKeys
import codes.noa.arc.proto.ArcJson
import codes.noa.arc.proto.ArcSession
import codes.noa.arc.proto.ContinueListening
import codes.noa.arc.proto.ContinueSession
import codes.noa.arc.proto.CoreClient
import codes.noa.arc.proto.DiscoveredCore
import codes.noa.arc.proto.HttpClients
import codes.noa.arc.proto.NetConfig
import codes.noa.arc.proto.PageData
import codes.noa.arc.proto.Playlist
import codes.noa.arc.proto.Profile
import codes.noa.arc.proto.Sso
import codes.noa.arc.proto.SyncEngine
import codes.noa.arc.proto.SyncResponse
import codes.noa.arc.proto.TrackLite
import codes.noa.arc.proto.BrowseSettings
import codes.noa.arc.proto.FolderLocation
import codes.noa.arc.proto.CollectionEdits
import codes.noa.arc.proto.LibraryApi
import codes.noa.arc.proto.Lrc
import codes.noa.arc.proto.Marker
import codes.noa.arc.proto.PlaylistItem
import codes.noa.arc.proto.PlaylistItems
import codes.noa.arc.proto.Tag
import codes.noa.arc.proto.TagItem
import codes.noa.arc.ui.model.LyricsData
import codes.noa.arc.ui.model.TrackItem
import kotlinx.coroutines.async
import kotlinx.coroutines.coroutineScope
import codes.noa.arc.proto.Mutations
import codes.noa.arc.proto.RadioApi
import codes.noa.arc.proto.RadioController
import codes.noa.arc.proto.SyncState
import codes.noa.arc.proto.emptyFocusCriteria
import codes.noa.arc.ui.model.AlbumData
import codes.noa.arc.ui.model.AlbumMapper
import codes.noa.arc.ui.model.ArtistData
import codes.noa.arc.ui.model.ContinueCard
import codes.noa.arc.ui.model.AlbumCard
import codes.noa.arc.ui.model.CompositionData
import codes.noa.arc.ui.model.FolderData
import codes.noa.arc.ui.model.FolderRootData
import codes.noa.arc.ui.model.RecentSearch
import codes.noa.arc.ui.model.HomeData
import codes.noa.arc.ui.model.HomeMapper
import codes.noa.arc.ui.model.HomeSection
import codes.noa.arc.ui.model.PageMappers
import codes.noa.arc.ui.model.PlaylistData
import codes.noa.arc.ui.model.SearchData
import codes.noa.arc.ui.model.card
import codes.noa.arc.ui.model.item
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withContext
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonObjectBuilder
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonObject
import kotlinx.serialization.json.put
import kotlinx.serialization.json.putJsonArray
import java.time.OffsetDateTime
import java.util.UUID

enum class Phase { NeedsConstants, Welcome, Login, PickCore, PickProfile, Connecting, Ready }

data class ConnState(
    val phase: Phase,
    val error: String? = null,
    val busy: Boolean = false,
    val email: String? = null,
    /** The Roon account session is signed in (`AuthState.signedIn`); the email is not always known (imported sessions). */
    val signedIn: Boolean = false,
    val cores: List<DiscoveredCore> = emptyList(),
    val coreName: String? = null,
    val profiles: List<Profile> = emptyList(),
    val profileName: String? = null,
    val endpoint: String? = null,
    /** The ARC APK download for the app constants (doc 14): bytes read and total, while it runs. */
    val download: Pair<Long, Long>? = null,
    /** The download failed or was cancelled: offer Try again and, as the fallback, Choose file. */
    val downloadFailed: Boolean = false,
)

/** App-side owner of the protocol session: onboarding state, pages, sync. All network work runs on IO. */
class ArcRepository(
    private val secure: SecureStore, private val debugNet: () -> NetConfig?, private val browse: () -> BrowseSettings = { BrowseSettings() },
    private val earlyAccessApk: () -> Boolean = { false },
    /** Where queued mutations wait between runs (offline mode, doc 18.3); null = memory only. */
    private val filesDir: java.io.File? = null,
    /** Settings PROFILE "Offline mode": nothing goes to the Core or the cloud (18.1). */
    val offline: () -> Boolean = { false },
) {
    /** Called after a `/sync` reset: the Core lost this client's state (downloads resend their completions, 18.3). */
    var onSyncReset: () -> Unit = {}
    private val _conn = MutableStateFlow(ConnState(Phase.NeedsConstants))
    val conn: StateFlow<ConnState> = _conn.asStateFlow()
    private val _sync = MutableStateFlow(SyncState())
    /** Playlists, recents and Listen Later from `/sync` (doc 7.2). */
    val library: StateFlow<SyncState> = _sync.asStateFlow()

    var session: ArcSession? = null
        private set
    var http: HttpClients? = null
        private set
    /** The sync engine of the Core it was made for: mutations wait per Core and only ever go to that Core. */
    private var syncEngine: Pair<String, SyncEngine>? = null

    private fun sync(): SyncEngine? {
        val s = session ?: return null
        val coreId = s.state.coreId ?: return null
        syncEngine?.takeIf { it.first == coreId }?.let { return it.second }
        val list = kotlinx.serialization.builtins.ListSerializer(JsonObject.serializer())
        val dir = filesDir
        val pendingFile = dir?.let { java.io.File(it, "pending-mutations-" + coreId.replace(Regex("[^A-Za-z0-9._-]"), "_") + ".json") }
        fun read(f: java.io.File): List<JsonObject> = f.takeIf { it.exists() }?.let {
            runCatching { ArcJson.decodeFromString(list, it.readText()) }.getOrNull() } ?: emptyList()
        fun write(f: java.io.File, l: List<JsonObject>) {
            val tmp = java.io.File(f.path + ".tmp"); tmp.writeText(ArcJson.encodeToString(list, l)); tmp.renameTo(f)
        }
        // The queue from before it was kept per Core belongs to the first Core after the update, oldest first.
        if (dir != null && pendingFile != null) java.io.File(dir, "pending-mutations.json").takeIf { it.exists() }?.let { old ->
            write(pendingFile, read(old) + read(pendingFile)); old.delete()
        }
        val e = SyncEngine(object : codes.noa.arc.proto.SyncStore by s.syncStore {
            override fun loadPending(): List<JsonObject> = pendingFile?.let(::read) ?: emptyList()
            override fun savePending(list: List<JsonObject>) { pendingFile?.let { write(it, list) } }
        }) { browse().uiLanguage }
        syncEngine = coreId to e
        loadSyncState(s, coreId)
        return e
    }

    private fun syncStateFile(coreId: String): java.io.File? =
        filesDir?.let { java.io.File(it, "sync-" + coreId.replace(Regex("[^A-Za-z0-9._-]"), "_") + ".json") }

    /**
     * The library this Core synced last time (`sync-<coreId>.json`, as the Linux daemon keeps it). The Core answers a
     * known token with changes only, so a token without the state it was built on would leave the library empty: when
     * the file is missing, unreadable or holds another token, the token is dropped and the next sync is a full one.
     */
    private fun loadSyncState(s: ArcSession, coreId: String) {
        val f = syncStateFile(coreId)
        val (st, token) = f?.takeIf { it.exists() }?.let { file ->
            runCatching { SyncState.fromJson(ArcJson.parseToJsonElement(file.readText()) as JsonObject) }.getOrNull()
        } ?: (SyncState() to null)
        android.util.Log.i("LoomSync", "load sync state: file=${f?.exists()} fileToken=${token != null} storeToken=${s.syncStore.syncToken != null} same=${token == s.syncStore.syncToken}")
        if (token == null || token != s.syncStore.syncToken) {
            s.syncStore.syncToken = null
            _sync.value = SyncState()
        } else _sync.value = st
    }

    private fun saveSyncState(coreId: String, st: SyncState, token: String?) {
        val f = syncStateFile(coreId) ?: return
        runCatching {
            val tmp = java.io.File(f.path + ".tmp")
            tmp.writeText(ArcJson.encodeToString(JsonObject.serializer(), st.toJson(token))); tmp.renameTo(f)
        }
    }
    private val syncLock = Mutex()
    /** Roon Radio for this session. Always on the app's own `arc:` zone (RadioApi has no zone parameter). */
    var radio: RadioController? = null
        private set
    /** Continue Listening offers dismissed in this run, by (zoneId, startedAt), as ARC's local store keeps them. */
    private val dismissed = HashSet<Pair<String, String?>>()

    @Volatile private var cancelDownload = false

    init { rebuild() }

    private fun apkUrl() = (http?.config ?: NetConfig()).bases.apkUrl(earlyAccessApk())

    private fun rebuild() {
        val c = secure.constants
        val h = HttpClients(debugNet() ?: NetConfig())
        http = h
        // The public APK goes through the system-trust client, never the Core-pinned one (doc 14.3).
        val source = ApkConstantsSource(ApkKeys(h.public), secure, ::apkUrl,
            progress = { d, t -> update { it.copy(download = d to t) } }, cancelled = { cancelDownload })
        val s = ArcSession(h, c, secure, constantsSource = source, onConstants = { secure.constants = it })
        s.offline = offline
        session = s
        syncEngine = null
        radio = RadioController(RadioApi(s) { bs() })
        _sync.value = SyncState()
        sync()   // the synced library of the selected Core, from disk
        val st = s.state
        _conn.value = ConnState(
            phase = when {
                c == null && secure.candidates == null -> Phase.NeedsConstants
                !st.signedIn -> Phase.Welcome
                st.coreId == null || st.keypair == null -> Phase.PickCore
                st.profileId == null -> Phase.PickProfile
                // A picked profile opens the app at once (ARC): pages connect on first use and AppGraph connects in the
                // background; only a Core that doesn't answer brings up the lockout (Connecting with an error).
                else -> Phase.Ready
            },
            email = st.email, signedIn = st.signedIn, cores = st.cores, coreName = st.core?.name, profileName = st.profileName,
        )
    }

    /** Every change also carries the session's signed-in state, which a later grant (an imported session) can turn on. */
    private inline fun update(crossinline f: (ConnState) -> ConnState) { _conn.update { f(it).copy(signedIn = session?.state?.signedIn == true) } }
    private suspend fun <T> io(block: suspend () -> T): T = withContext(Dispatchers.IO) { block() }

    private suspend fun guarded(block: suspend () -> Unit) {
        update { it.copy(busy = true, error = null) }
        try { io(block) } catch (e: Exception) { update { it.copy(error = e.message ?: e.javaClass.simpleName) } }
        finally { update { it.copy(busy = false) } }
    }

    /** Debug builds: a Roon account session ({userId, accountToken}) from tools/arc-probe; the next cloud call re-grants. */
    fun importAuth(json: String): Result<Unit> = runCatching {
        val o = ArcJson.parseToJsonElement(json) as JsonObject
        fun str(k: String) = (o[k] as? kotlinx.serialization.json.JsonPrimitive)?.content
        val s = requireNotNull(session)
        s.importAccount(requireNotNull(str("userId")), requireNotNull(str("accountToken")), str("email"))
        rebuild()
    }

    fun importConstants(json: String): Result<Unit> = runCatching {
        secure.constants = AppConstants.parse(json); rebuild()
    }

    /**
     * The automatic first step (doc 14): read the key candidates from Roon's public ARC APK (about 31 MB, Range reads,
     * progress in [ConnState.download]). They are identified by use at login. [force] downloads even with a cache.
     */
    suspend fun fetchConstants(force: Boolean = false) {
        cancelDownload = false
        update { it.copy(busy = true, error = null, downloadFailed = false, download = 0L to 0L) }
        try {
            io { ApkConstantsSource(ApkKeys(requireNotNull(http).public), secure, ::apkUrl,
                progress = { d, t -> update { it.copy(download = d to t) } }, cancelled = { cancelDownload }).candidates(force = force) }
            update { it.copy(phase = if (it.phase == Phase.NeedsConstants) Phase.Welcome else it.phase) }
        } catch (e: ApkCancelled) {
            update { it.copy(downloadFailed = true, error = "Download cancelled") }
        } catch (e: Exception) {
            update { it.copy(downloadFailed = true, error = e.message ?: e.javaClass.simpleName) }
        } finally { update { it.copy(busy = false, download = null) } }
    }

    fun cancelConstantsDownload() { cancelDownload = true }

    /** Settings: check the APK again and, when signed in, identify the keys anew right away. */
    suspend fun refreshConstants() = guarded {
        val s = requireNotNull(session)
        cancelDownload = false
        try {
            if (s.state.accountToken != null) s.resolveConstants(refresh = true, force = true)
            else ApkConstantsSource(ApkKeys(requireNotNull(http).public), secure, ::apkUrl, { d, t -> update { it.copy(download = d to t) } }, { cancelDownload })
                .candidates(force = true)
        } finally { update { it.copy(download = null) } }
    }

    fun continueFromWelcome() = update { it.copy(phase = Phase.Login) }
    fun loginUrl(): String = requireNotNull(session).beginLogin()

    suspend fun handleCallback(url: String) = guarded {
        val code = Sso.codeFromCallback(url) ?: error("not a login callback")
        val s = requireNotNull(session)
        s.finishLogin(code)
        val cores = s.discover()
        update { it.copy(phase = Phase.PickCore, email = s.state.email, signedIn = s.state.signedIn, cores = cores) }
    }

    suspend fun refreshCores() = guarded {
        val cores = requireNotNull(session).discover(); update { it.copy(cores = cores) }
    }

    suspend fun connectCore(coreId: String) = guarded {
        val s = requireNotNull(session)
        s.selectCore(coreId); s.keypair()
        sync()   // this Core's synced library (another Core's is never shown)
        val core = s.connect()
        val profiles = core.profiles()
        update { it.copy(phase = Phase.PickProfile, profiles = profiles, coreName = s.state.core?.name, endpoint = core.endpoint) }
    }

    /**
     * Ready right away; the sync that follows is [resume]'s, which AppGraph runs at every change to Ready (a sync here
     * as well ran a second `/sync` round right behind it).
     */
    suspend fun pickProfile(p: Profile) = guarded {
        requireNotNull(session).selectProfile(p)
        update { it.copy(phase = Phase.Ready, profileName = p.name) }
    }

    /**
     * Connect to the Core in the background (after a restart, at Ready). The app stays on its pages meanwhile; a Core
     * that doesn't answer turns the phase to Connecting with the error, ARC's "Roon Server Offline" lockout.
     */
    suspend fun resume() {
        val s = session ?: return
        // Offline mode (18.1): the app opens on what is on the device; nothing is asked of the Core.
        if (offline()) { update { it.copy(phase = Phase.Ready, coreName = s.state.core?.name, error = null) }; return }
        update { it.copy(busy = true, error = null) }
        try {
            val core = io { s.ensureCore() }
            update { it.copy(phase = Phase.Ready, endpoint = core.endpoint, coreName = s.state.core?.name) }
        } catch (e: Exception) {
            update { it.copy(phase = Phase.Connecting, error = e.message ?: e.javaClass.simpleName) }
            return
        } finally { update { it.copy(busy = false) } }
        runCatching { runSync() }
    }

    fun disconnect() { session?.signOut(); rebuild() }

    /** Whether the constants are known (resolved or imported); otherwise only candidates waiting for login. */
    val hasConstants: Boolean get() = session?.constants != null

    // ---- data -------------------------------------------------------------------------------------------
    /** The user's BROWSING settings, sent with every request that takes `browseSettings`. */
    private fun bs(): JsonObject = browse().toJson()

    /** Run on the Core client: renewed before its keypair expires, and once more with a new keypair on a 500. */
    private suspend fun <T> withCore(block: suspend (CoreClient) -> T): T = io { requireNotNull(session) { "not signed in" }.withCore(block) }
    private fun profileId(): String = requireNotNull(session?.state?.profileId)

    private fun pageBody(extra: JsonObjectBuilder.() -> Unit): JsonObject = buildJsonObject {
        put("profileId", profileId()); put("browseSettings", bs()); extra()
    }

    /**
     * A Core page. Each one is kept on disk per Core (`pagecache-<coreId>/`, the last [PAGE_CACHE] pages) so offline mode
     * opens the pages it had, as ARC does (offline_home); a page never opened offline is [codes.noa.arc.proto.OfflineException].
     */
    suspend fun page(route: String, extra: JsonObjectBuilder.() -> Unit = {}): PageData = cachedCall(route, pageBody(extra)) { c, b -> c.pageData(route, b) }

    /** [route] with [body] from the Core, kept in the page cache; offline, from the cache only. */
    private suspend fun cachedCall(route: String, body: JsonObject, call: suspend (CoreClient, JsonObject) -> PageData): PageData {
        val f = pageCacheFile(route, body)
        if (offline()) return io { readCached(f) } ?: throw codes.noa.arc.proto.OfflineException()
        val p = withCore { call(it, body) }
        if (f != null) io { runCatching {
            f.parentFile?.mkdirs()
            val tmp = java.io.File(f.path + ".tmp"); tmp.writeText(ArcJson.encodeToString(kotlinx.serialization.builtins.ListSerializer(codes.noa.arc.proto.Fragment.serializer()), p.fragments))
            tmp.renameTo(f)
            f.parentFile?.listFiles { x -> x.name.endsWith(".json") }?.sortedByDescending { it.lastModified() }?.drop(PAGE_CACHE)?.forEach { it.delete() }
        } }
        return p
    }

    /** A cached page, or null (blocking: call it off the main thread). */
    private fun readCached(f: java.io.File?): PageData? = f?.takeIf { it.exists() }?.let { file -> runCatching {
        PageData(ArcJson.decodeFromString(kotlinx.serialization.builtins.ListSerializer(codes.noa.arc.proto.Fragment.serializer()), file.readText())) }.getOrNull() }

    /** The cache file of a page: its route and body without what changes on every call (`cancelKey`, `localTime`). */
    private fun pageCacheFile(route: String, body: JsonObject): java.io.File? {
        val dir = filesDir ?: return null
        val core = session?.state?.coreId ?: return null
        val key = route + "\n" + ArcJson.encodeToString(JsonObject.serializer(), JsonObject(body - setOf("cancelKey", "localTime")))
        val hash = java.security.MessageDigest.getInstance("SHA-256").digest(key.toByteArray()).joinToString("") { "%02x".format(it) }.take(32)
        return java.io.File(java.io.File(dir, "pagecache-" + core.replace(Regex("[^A-Za-z0-9._-]"), "_")), "$hash.json")
    }

    private fun homeBody() = pageBody { put("localTime", OffsetDateTime.now().withNano(0).toString()); put("whatYouveBeenListeningToPeriod", "week") }
    private fun listenLaterIds(showListenLater: Boolean) = if (!showListenLater) emptyList() else _sync.value.listenLaterPending(profile).take(RECENT_TILES)

    /** Home without Recent Activity, which comes from [recentActivity] (it follows the synced recents as they change). */
    suspend fun home(showListenLater: Boolean = true): HomeData {
        val p = page("/pages/home") { put("localTime", OffsetDateTime.now().withNano(0).toString()); put("whatYouveBeenListeningToPeriod", "week") }
        val ll = listenLaterIds(showListenLater)
        val objs = runCatching { metadata(ll.filter { it.objectType != "playlist" }.mapNotNull { it.objectId }.distinct(), cache = true) }.getOrNull()
        return homeOf(p, objs, ll, showListenLater)
    }

    private fun homeOf(p: PageData, objs: PageData?, ll: List<codes.noa.arc.proto.ListenLaterEntry>, showListenLater: Boolean): HomeData {
        val st = _sync.value
        val listenLater = if (showListenLater) HomeSection.ListenLater(ll.mapNotNull { e -> tileFor(objs, st, e.objectType ?: return@mapNotNull null, e.objectId ?: return@mapNotNull null) }) else null
        return HomeMapper.map(p, null, listenLater)
    }

    /**
     * Home as it was last read, from the page cache, with no request (blocking: called off the main thread at start).
     * The app opens on it while the fresh page loads; null when this profile's Home was never read.
     */
    fun cachedHome(showListenLater: Boolean): HomeData? = runCatching {
        if (session?.state?.profileId == null) return null
        val p = readCached(pageCacheFile("/pages/home", homeBody())) ?: return null
        val ll = listenLaterIds(showListenLater)
        homeOf(p, readCached(metadataCacheFile(ll.filter { it.objectType != "playlist" }.mapNotNull { it.objectId }.distinct())), ll, showListenLater)
    }.getOrNull()

    /**
     * Recent Activity, Home's row and its MORE page (ARC's `RecentActivityCubit`, which follows `getRecentlyPlayed` and
     * `getRecentlyAdded` as they change): Played is [SyncState.recentlyPlayed], each recent shown as what it names; a
     * play that names its track is a Track tile on Home ("Track", the album's artist line and title under it; tapping plays it)
     * and its album on the page. A recent whose object cannot be read is skipped, the next one takes its place. Added is
     * the Core's newest imported albums, captioned "Added N days ago" from the album's `importDate` ("Album" without one).
     */
    suspend fun recentActivity(): HomeSection.RecentActivity {
        val cont = runCatching { continueSession() }.getOrNull()
        return recentOf(cont, runCatching { metadata(recentIds(), cache = true) }.getOrNull())
    }

    /** Recent Activity from the cached `/metadata` reply, with no request (blocking, off the main thread at start); no Continue Listening tile. */
    fun cachedRecentActivity(): HomeSection.RecentActivity? = runCatching {
        if (session?.state?.profileId == null) return null
        val objs = readCached(metadataCacheFile(recentIds())) ?: return null
        recentOf(null, objs)
    }.getOrNull()

    private fun recentIds(): List<String> {
        val st = _sync.value; val prof = profile
        val played = st.recentlyPlayed(prof, limit = Int.MAX_VALUE).take(SyncState.RECENT_ACTIVITY + RECENT_SLACK)
        val added = st.added(prof).take(SyncState.RECENT_ACTIVITY)
        return (played.flatMap { r -> listOfNotNull(r.obj?.takeIf { it.first != "playlist" }?.second, r.track?.trackId) } + added.mapNotNull { it.album?.albumId }).distinct()
    }

    private fun recentOf(cont: ContinueCard?, objs: PageData?): HomeSection.RecentActivity {
        val st = _sync.value; val prof = profile
        val played = st.recentlyPlayed(prof, limit = Int.MAX_VALUE).take(SyncState.RECENT_ACTIVITY + RECENT_SLACK)
        val added = st.added(prof).take(SyncState.RECENT_ACTIVITY)
        val now = java.time.Instant.now()
        fun albumRow(id: String, caption: Boolean = false) = objs?.albums?.get(id)?.let { a ->
            a.card(overline = if (!caption) "Album" else a.importDate?.let { addedDaysAgo(it, now) } ?: "Album") }
        val tiles = ArrayList<Pair<AlbumCard, AlbumCard>>()
        for (r in played) {
            if (tiles.size == SyncState.RECENT_ACTIVITY) break
            val (kind, id) = r.obj ?: continue
            val t = r.track?.let { objs?.tracks?.get(it.trackId) }
            val pair = if (kind == "album" && t != null) {
                val row = albumRow(id) ?: continue
                AlbumCard(t.trackId, t.title ?: "", listOfNotNull((t.album?.albumArtist ?: row.subtitle).ifEmpty { null }, t.album?.title).joinToString(" · "),
                    t.album?.imageUri ?: row.image, "Track", kind = "track", source = row.source) to row
            } else {
                val row = (if (kind == "album") albumRow(id) else tileFor(objs, st, kind, id)) ?: continue
                (if (kind == "album") row.copy(overline = null) else row) to row
            }
            tiles += pair
        }
        val addedRows = added.mapNotNull { r -> r.album?.let { albumRow(it.albumId, caption = true) } }
        return HomeSection.RecentActivity(tiles.map { it.first }, addedRows, cont, tiles.map { it.second }, addedRows)
    }

    /**
     * What ARC sends when a play starts from an album, playlist, artist or composition (captured: `{"mutationType":
     * "recent", "type": "play", "objectType": "album", "objectId": ...}`, then a sync): the Core files it as a recent,
     * which is what Recent Activity lists. `playHistory` alone makes no recent ([core] `SyncPlayHistoryMutation`).
     */
    suspend fun recordPlay(type: String, objectType: String, objectId: String) {
        val p = profile ?: return
        enqueueMutation(buildJsonObject {
            put("mutationType", "recent"); put("timestamp", java.time.Instant.now().toString()); put("profileId", p)
            put("type", type); put("objectType", objectType); put("objectId", objectId); put("text", kotlinx.serialization.json.JsonNull)
        })
        runSync()
    }

    /** ARC's `addedDaysAgoText` (`addedXDaysAgo`, a plural): whole days since the album's import. */
    private fun addedDaysAgo(importDate: String, now: java.time.Instant): String? {
        // The Core writes an unknown date as .NET's DateTime.MinValue ("0001-01-01T00:00:00"): no date.
        if (importDate.startsWith("0001-")) return null
        val t = SyncState.timeKey(importDate).takeIf { it != java.time.Instant.EPOCH } ?: return null
        return when (val d = java.time.Duration.between(t, now).toDays().coerceAtLeast(0)) { 0L -> "Added today"; 1L -> "Added yesterday"; else -> "Added $d days ago" }
    }

    /** A Home/Listen Later tile for any synced object, from the /metadata objects (playlists come from /sync). */
    private fun tileFor(objs: PageData?, st: SyncState, kind: String, id: String): AlbumCard? = when (kind) {
        "album" -> objs?.albums?.get(id)?.card(overline = "Album")
        "track" -> objs?.tracks?.get(id)?.let { t -> AlbumCard(id, t.title ?: "", t.performers.joinToString(", "), t.album?.imageUri, "Track", kind = "track") }
        "artist" -> objs?.artists?.get(id)?.let { a -> AlbumCard(id, a.displayName, "Artist", a.photoUri ?: a.avatarUri, "Artist", kind = "artist") }
        "composition" -> objs?.compositions?.get(id)?.let { w -> AlbumCard(id, w.title ?: "", w.composers.joinToString(", ") { it.displayName }, w.imageUri, "Composition", kind = "composition") }
        "playlist" -> st.playlists[id]?.let { pl -> AlbumCard(id, pl.name ?: "", "Playlist", pl.image, "Playlist", kind = "playlist") }
        else -> null
    }

    private suspend fun continueSession(): ContinueCard? = io {
        val s = requireNotNull(session)
        val cs: ContinueSession = withCore { ContinueListening.select(it, profileId(), s.state.zoneId) } ?: return@io null
        if ((cs.zoneId to cs.startedAt) in dismissed) return@io null
        ContinueCard(cs, (cs.trackIds.size - cs.index).coerceAtLeast(0), cs.zoneName ?: "", cs.lineArtists.take(2).joinToString(", "))
    }

    /** The tile's x: `/continue_listening/dismiss` with the offered session's zoneId and startedAt (doc 7.1). */
    suspend fun dismissContinue(card: ContinueCard) {
        dismissed += card.session.zoneId to card.session.startedAt
        withCore { ContinueListening.dismiss(it, profileId(), card.session) }
    }

    /** `/metadata` for any ids: one `object.<kind>` part each. */
    suspend fun metadata(ids: List<String>, cache: Boolean = false): PageData =
        if (ids.isEmpty()) PageData(emptyList())
        else if (cache) cachedCall("/metadata", metadataBody(ids)) { c, b -> c.pageData("/metadata", b) }
        else withCore { c -> c.pageData("/metadata", metadataBody(ids)) }

    private fun metadataBody(ids: List<String>) = buildJsonObject { putJsonArray("objectIds") { ids.forEach { add(JsonPrimitive(it)) } }; put("browseSettings", bs()) }
    /** The cache file of Home's `/metadata` reads (Recent Activity, Listen Later): only those are kept, not every row a browser draws. */
    private fun metadataCacheFile(ids: List<String>) = if (ids.isEmpty()) null else pageCacheFile("/metadata", metadataBody(ids))

    suspend fun metadataAlbums(ids: List<String>): List<AlbumLite> { val p = metadata(ids); return ids.mapNotNull { p.albums[it] } }

    suspend fun tracks(ids: List<String>): List<TrackLite> = io {
        val r = withCore { c -> c.call("/tracks", buildJsonObject { putJsonArray("trackIds") { ids.forEach { add(JsonPrimitive(it)) } }; put("browseSettings", bs()) }) }
        ArcJson.decodeFromJsonElement(TracksResponse.serializer(), r).tracks
    }

    /** Continue Listening (doc 11.5): copy the offered zone's queue into this client's own session and play it there. */
    suspend fun continueQueue(card: ContinueCard): Pair<List<codes.noa.arc.ui.model.TrackItem>, Int> {
        val byId = tracks(card.session.trackIds).associateBy { it.trackId }
        val list = card.session.trackIds.mapNotNull { byId[it]?.item() }
        val idx = list.indexOfFirst { it.id == card.session.trackIds.getOrNull(card.session.index) }.coerceAtLeast(0)
        return list to idx
    }

    /** This client's own session report (doc 11.5), through [withCore] like every Core call. */
    suspend fun reportContinue(s: ContinueSession) { val p = profile ?: return; withCore { ContinueListening.report(it, p, s) } }

    suspend fun album(id: String): AlbumData? = AlbumMapper.map(page("/pages/album") { put("albumId", id) }, id)
    /** Artist (composer) page; Compositions in my library come as ids, their rows from `/metadata`. */
    suspend fun artist(id: String): ArtistData? {
        val raw = page("/pages/artist") { put("artistId", id) }
        // The page names objects it does not carry (a real Core: the 56 library albums, the groups of Member of); ARC
        // reads those with /metadata. Every id the sections refer to and the page lacks is read the same way.
        val refIds = buildList {
            raw.payload("page.artist.library_albums", codes.noa.arc.proto.LibraryAlbums.serializer())?.groups?.forEach { g -> g.items.forEach { add(it.albumId) } }
            for (t in listOf("page.artist.member_of", "page.artist.similar_artists", "page.artist.top_performers", "page.artist.top_conductors_of", "page.artist.similar_composers"))
                raw.payload(t, codes.noa.arc.proto.ArtistsPayload.serializer())?.artists?.forEach { add(it.artistId) }
        }.distinct().filter { it !in raw.albums && it !in raw.artists }
        val full = if (refIds.isEmpty()) raw else runCatching { PageData(raw.fragments + metadata(refIds).fragments) }.getOrDefault(raw)
        val page0 = PageMappers.artist(full, id) ?: return null
        // ARC shows COMPOSITIONS for any artist the Core has compositions of (Mina, not a composer page, has nine).
        val comps = runCatching { libraryApi().artistList("compositions", id).groups.sumOf { it.items.size } }.getOrDefault(0)
        val a = page0.copy(compositionCount = comps)
        val missing = a.libraryCompositionIds.filter { c -> a.libraryCompositions.none { it.id == c } }
        if (missing.isEmpty()) return a
        val rows = runCatching { browserRows("composition", missing) }.getOrDefault(emptyList()).associateBy { it.id }
        return a.copy(libraryCompositions = a.libraryCompositionIds.mapNotNull { c -> a.libraryCompositions.firstOrNull { it.id == c } ?: rows[c] })
    }
    /**
     * DISCOGRAPHY (ARC, r4_artist_DISCOGRAPHY): `/browse/artist/albums` in its groups, labelled as ARC does with the
     * group's size ("Main Albums (25)", "Singles & EPs (37)", "Appearances (20)", "Compilations (3)"). [ordering]:
     * popularity (highest first), releaseDate, originalReleaseDate or title (ascending, as ARC's "By date").
     */
    suspend fun artistDiscography(id: String, ordering: String): List<Pair<String, List<AlbumCard>>> {
        val g = libraryApi().artistList("albums", id, ordering, ascending = ordering != "popularity")
        val ids = g.groups.flatMap { gr -> gr.items.mapNotNull { it.albumId } }.distinct()
        val objs = if (ids.isEmpty()) emptyMap() else metadataAlbums(ids).associateBy { it.albumId }
        return g.groups.mapNotNull { gr ->
            val label = DISCOGRAPHY_GROUPS[gr.type] ?: return@mapNotNull null
            val l = gr.items.mapNotNull { i -> i.albumId?.let { objs[it]?.card() } }
            if (l.isEmpty()) null else "$label (${gr.items.size})" to l
        }
    }

    /** COMPOSITIONS: `/browse/artist/compositions` ("Compositions by popularity", composition date, title, catalog number). */
    suspend fun artistCompositions(id: String, ordering: String = "popularity"): List<codes.noa.arc.ui.model.BrowserRow> {
        val ids = libraryApi().artistList("compositions", id, ordering, ascending = ordering != "popularity").groups.flatMap { g -> g.items.mapNotNull { it.compositionId } }.distinct()
        return if (ids.isEmpty()) emptyList() else browserRows("composition", ids)
    }

    suspend fun playlist(id: String): PlaylistData? = PageMappers.playlist(page("/pages/playlist") { put("playlistId", id) })
    /**
     * Composition page plus its performances (`/browse/composition/recordings`, one group per performance, tracks in order)
     * and albums (`/browse/composition/albums`), doc 13.8.
     */
    suspend fun composition(id: String, opts: codes.noa.arc.ui.model.RecordingOptions = codes.noa.arc.ui.model.RecordingOptions()): CompositionData? {
        val base = PageMappers.composition(page("/pages/composition") { put("compositionId", id) }, id) ?: return null
        val lib = libraryApi()
        val recs = runCatching { lib.compositionRecordingGroups(id, opts.sort.takeIf { !opts.albums }, opts.ascending, opts.complete.takeIf { it }) }.getOrNull()
        val groupItems = recs?.groups?.filter { g -> g.items.any { it.trackId != null } }.orEmpty()
        val groups = groupItems.map { g -> g.items.mapNotNull { it.trackId } }
        val byId = if (groups.isEmpty()) emptyMap() else tracks(groups.flatten().distinct()).associateBy { it.trackId }
        val albumIds = runCatching { lib.compositionAlbums(id, opts.sort.takeIf { opts.albums }, opts.ascending) }.getOrDefault(emptyList())
        val albums = if (albumIds.isEmpty()) emptyList() else runCatching { metadataAlbums(albumIds) }.getOrDefault(emptyList()).map { it.card() }
        val composers = base.composers.map { it.id }.toSet()
        val perfs = groups.mapIndexedNotNull { gi, g ->
            val ts = g.mapNotNull { byId[it] }
            if (ts.isEmpty()) return@mapIndexedNotNull null
            val first = ts.first()
            codes.noa.arc.ui.model.Performance(ts.map { it.item(subtitleWithAlbum = true) },
                first.credits.filter { c -> c.artist?.artistId !in composers && c.type != "Composer" }.mapNotNull { it.artist?.name }.distinct().take(3).joinToString(", "),
                first.album?.title, first.album?.imageUri, title = first.title, releaseDate = codes.noa.arc.ui.model.formatRoonDate(first.album?.releaseDate ?: first.album?.originalReleaseDate),
                albumId = first.album?.albumId, composers = base.composers.joinToString(", ") { it.name },
                inLibrary = groupItems[gi].items.any { it.isInLibrary == true || "Local" in it.librarySources })
        }
        return base.copy(performances = perfs, albums = albums, options = opts)
    }

    /** The TIDAL landing page (`POST /pages/landing-page/tidal` with `localTime`, [core] TidalLandingPage): ARC's five sections. */
    suspend fun tidalLanding(): codes.noa.arc.ui.model.TidalData =
        codes.noa.arc.ui.model.TidalMapper.landing(page("/pages/landing-page/tidal") { put("localTime", OffsetDateTime.now().withNano(0).toString()) })

    /**
     * A landing section's MORE: `POST /tidal/<kind>/<category> {profileId, offset, count, browseSettings}` ([core] API_tidal_*).
     * Mixes and playlists come whole; albums and tracks as ids, drawn from `/metadata` and `/tracks`.
     */
    suspend fun tidalList(kind: String, category: String, title: String, offset: Int = 0, count: Int = 100, genrePath: String? = null): codes.noa.arc.ui.model.TidalList {
        // A genre page's MORE: `/tidal/genre/<kind>/<genre path>` (path URL-escaped, [core] Module.cs Uri.UnescapeDataString).
        val route = if (genrePath != null) "/tidal/genre/$kind/" + java.net.URLEncoder.encode(genrePath, "UTF-8").replace("+", "%20") else "/tidal/$kind/$category"
        val r = withCore { c -> c.call(route, pageBody { put("offset", offset); put("count", count) }) } as JsonObject
        fun ids(key: String, idKey: String) = (r[key] as? kotlinx.serialization.json.JsonArray).orEmpty().mapNotNull { ((it as? JsonObject)?.get(idKey) as? JsonPrimitive)?.content }
        return when (kind) {
            "mixes" -> codes.noa.arc.ui.model.TidalList(title, kind, mixes = ArcJson.decodeFromJsonElement(codes.noa.arc.proto.MixesPayload.serializer(), r).mixes
                .map(codes.noa.arc.ui.model.TidalMapper::mixCard))
            "playlists" -> codes.noa.arc.ui.model.TidalList(title, kind, playlists = ArcJson.decodeFromJsonElement(codes.noa.arc.proto.PlaylistsPayload.serializer(), r).playlists
                .map { pl -> codes.noa.arc.ui.model.PlaylistCard(pl.playlistId, pl.name ?: "", "Playlist", pl.image) })
            "albums" -> codes.noa.arc.ui.model.TidalList(title, kind, albums = ids("albums", "albumId").let { a -> if (a.isEmpty()) emptyList() else metadataAlbums(a).map { it.card() } })
            else -> codes.noa.arc.ui.model.TidalList(title, kind, tracks = trackItems(ids("tracks", "trackId")))
        }
    }

    /** A TIDAL genre or mood page (`/pages/landing-page/tidal/genre {genrePath, genreName}`, `/mood {moodPath, moodName}`). */
    suspend fun tidalSubPage(link: codes.noa.arc.ui.model.TidalLink, genre: Boolean): codes.noa.arc.ui.model.TidalSubPage {
        val p = if (genre) page("/pages/landing-page/tidal/genre") { put("genrePath", link.path); put("genreName", link.name) }
            else page("/pages/landing-page/tidal/mood") { put("moodPath", link.path); put("moodName", link.name) }
        return codes.noa.arc.ui.model.TidalMapper.subPage(p, link, genre)
    }

    /** A Daily Mix (`/pages/mix`, doc 5.6): `page.mix.info {mix}` and `page.mix.items {items:[{tracks:[{trackId}]}]}`. */
    suspend fun mix(id: String): codes.noa.arc.ui.model.MixData? {
        val p = page("/pages/mix") { put("mixId", id) }
        if (p.notFound) return null
        val m = (p.section("page.mix.info")?.value as? JsonObject)?.get("mix")?.let { runCatching { ArcJson.decodeFromJsonElement(codes.noa.arc.proto.Mix.serializer(), it) }.getOrNull() } ?: return null
        val ids = ((p.section("page.mix.items")?.value as? JsonObject)?.get("items") as? kotlinx.serialization.json.JsonArray).orEmpty()
            .flatMap { ((it as? JsonObject)?.get("tracks") as? kotlinx.serialization.json.JsonArray).orEmpty() }
            .mapNotNull { ((it as? JsonObject)?.get("trackId") as? JsonPrimitive)?.content }
        val tracks = ids.mapNotNull { p.tracks[it]?.item(subtitleWithAlbum = true) }.ifEmpty { trackItems(ids) }
        return codes.noa.arc.ui.model.MixData(id, m.title + " Mix", codes.noa.arc.ui.model.featuring(m.touchstones, 3), m.image, tracks)
    }

    /** The Daily Picks page: today's picks from `/pages/home` (`page.home.daily_picks`; the Core has no page of its own). */
    suspend fun dailyPicks(): codes.noa.arc.ui.model.DailyPicksData? {
        val h = home(false)
        val d = h.sections.filterIsInstance<codes.noa.arc.ui.model.HomeSection.DailyPicks>().firstOrNull() ?: return null
        return codes.noa.arc.ui.model.DailyPicksData(d.date, d.albums)
    }

    suspend fun instantSearch(q: String): SearchData = PageMappers.instant(page("/pages/instantsearch") { put("q", q); put("cancelKey", UUID.randomUUID().toString()) })
    suspend fun search(q: String): SearchData = PageMappers.search(page("/pages/search") { put("q", q) })
    suspend fun searchLanding(): SearchData = PageMappers.landing(page("/pages/searchlanding"))

    /** A browser's filter row: the heart (`requireFavorite`), the tag filter (`requireTagIds`), the album download filter (`requireDownloadedIds`), Focus. */
    data class BrowserFilter(val favorites: Boolean = false, val tagIds: List<String> = emptyList(), val downloadedIds: List<String>? = null,
                             val focus: JsonObject? = null)

    /** A My library browser page (`/pages/<kind>browser` v3, doc 5.6): every sorted list, Classical ids, text filter keys. Playlists come from /sync. */
    suspend fun browserPage(kind: String, f: BrowserFilter = BrowserFilter()): codes.noa.arc.ui.model.BrowserPage {
        if (kind == "playlists") return playlistPage(null)
        val crit = LinkedHashMap<String, kotlinx.serialization.json.JsonElement>(f.focus ?: emptyFocusCriteria())
        if (f.favorites) crit["requireFavorite"] = JsonPrimitive(true)
        if (f.tagIds.isNotEmpty()) crit["requireTagIds"] = kotlinx.serialization.json.JsonArray(f.tagIds.map { JsonPrimitive(it) })
        if (kind == "album" && f.downloadedIds != null) crit["requireDownloadedIds"] = kotlinx.serialization.json.JsonArray(f.downloadedIds.map { JsonPrimitive(it) })
        val p = page("/pages/${kind}browser") { put("version", 3); put("focusCriteria", JsonObject(crit)) }
        return codes.noa.arc.ui.model.BrowserPage.from(kind, p)
    }

    /** The folder the Core hangs every playlist folder from: named "root", no parent ([app] `Playlist._getRootFolderInternal`). */
    fun rootPlaylistFolder(): codes.noa.arc.proto.PlaylistFolder? = _sync.value.playlistFolders.values.firstOrNull { it.name == "root" && it.parentId == null }

    /**
     * The Playlists browser or one playlist folder ([folderId]) from /sync: the folders in it as tiles, then its
     * playlists. The Playlists page is the root folder's content (ARC's `_rootFolder`); a folder holds what its
     * `childrenIds` (or a playlist's `parentId`) name; a Core without a root folder lists every unfiled playlist.
     */
    fun playlistPage(folderId: String?): codes.noa.arc.ui.model.BrowserPage {
        val st = _sync.value; val prof = profile
        val root = rootPlaylistFolder()
        val at = folderId ?: root?.playlistFolderId
        val folders = st.playlistFolders.values.filter { it.isVisible != false }
        fun folderOf(id: String, parent: String?) = folders.firstOrNull { id in it.childrenIds }?.playlistFolderId ?: parent?.takeIf { p -> folders.any { it.playlistFolderId == p } }
        val pls = st.playlists.values.filter { (it.profileId == null || prof == null || it.profileId == prof) && (folderOf(it.playlistId, it.parentId) ?: root?.playlistFolderId) == at }
        val subFolders = folders.filter { f -> f.playlistFolderId != root?.playlistFolderId && f.playlistFolderId != at &&
            (folderOf(f.playlistFolderId, f.parentId) ?: root?.playlistFolderId) == at }
        val rows = pls.associate { pl -> val c = PageMappers.playlistCard(pl)
            pl.playlistId to codes.noa.arc.ui.model.BrowserRow(pl.playlistId, c.name, c.subtitle, pl.image, "playlist", images = pl.imageUris.take(4), source = pl.type) }
        return codes.noa.arc.ui.model.BrowserPage("playlists", codes.noa.arc.ui.model.playlistSorts(pls), rows = rows,
            folders = subFolders.sortedBy { (it.name ?: "").lowercase() }.map { f -> codes.noa.arc.ui.model.BrowserRow(f.playlistFolderId, f.name ?: "", "", null, "folder", source = f.folderType) },
            filterKeys = rows.mapValues { listOf(it.value.title) })
    }

    /** The rows for [ids] of a browser, from the objects: `/tracks` for tracks, `/metadata` for the rest (ARC draws rows from objects, not filter keys). */
    suspend fun browserRows(kind: String, ids: List<String>): List<codes.noa.arc.ui.model.BrowserRow> {
        if (ids.isEmpty()) return emptyList()
        if (kind == "track") return tracks(ids).map { t -> val i = t.item(subtitleWithAlbum = true)
            codes.noa.arc.ui.model.BrowserRow(t.trackId, i.title, i.subtitle, i.image, "track", track = i, source = t.source) }
        val p = metadata(ids)
        return ids.mapNotNull { id -> when (kind) {
            "album" -> p.albums[id]?.let { a -> val c = a.card(); codes.noa.arc.ui.model.BrowserRow(id, c.title, c.subtitle, c.image, "album", source = a.source, artists = c.artists, card = c) }
            "artist", "composer" -> p.artists[id]?.let { a -> codes.noa.arc.ui.model.BrowserRow(id, a.displayName, "", a.photoUri ?: a.avatarUri, kind, source = a.source) }
            "composition" -> p.compositions[id]?.let { w -> codes.noa.arc.ui.model.BrowserRow(id, w.title ?: "", listOfNotNull(w.year, w.composers.firstOrNull()?.displayName).joinToString(" · "),
                w.imageUri, "composition", source = w.source, artists = w.composers.filter { it.isNameOnly != true }.map { codes.noa.arc.ui.model.ArtistLink(it.artistId, it.displayName) }) }
            else -> null
        } }
    }

    /** `/focus/<kind>browser` for the Artists, Tracks, Composers and Compositions Focus sheets. */
    suspend fun focusInfo(kind: String, f: codes.noa.arc.ui.model.GenericFocus): codes.noa.arc.ui.model.FocusInfoUi = io {
        val r = withCore { c -> c.call("/focus/${kind}browser", pageBody { put("focusCriteria", f.criteria()) }) }
        codes.noa.arc.ui.model.GenericFocus.parse(kind, r as JsonObject)
    }

    /** The tracks of [trackIds] in order, `/tracks` in chunks (header Play now on Tracks, a mix, a downloaded album). */
    suspend fun trackItems(trackIds: List<String>, chunk: Int = 400): List<codes.noa.arc.ui.model.TrackItem> {
        val out = ArrayList<codes.noa.arc.ui.model.TrackItem>()
        for (part in trackIds.chunked(chunk)) { val byId = tracks(part).associateBy { it.trackId }; part.mapNotNullTo(out) { byId[it]?.item(subtitleWithAlbum = true) } }
        return out
    }

    /** Android Auto's library lists (doc 21.1): ids or chunks, sorted by the CAR LIBRARY SORT settings. */
    suspend fun carLibrary(kind: String, sort: String, offset: Int? = null, count: Int? = null): codes.noa.arc.proto.CarLibraryReply =
        withCore { codes.noa.arc.proto.CarLibrary.fetch(it, kind, sort, profileId(), bs(), offset, count) }

    /** `POST /focus/albumbrowser` (doc 5.5): the live histograms and the Apply (N) count for the sheet. */
    suspend fun focusInfo(state: codes.noa.arc.ui.model.FocusState): codes.noa.arc.ui.model.FocusInfoUi = io {
        val r = withCore { c -> c.call("/focus/albumbrowser", pageBody { put("focusCriteria", state.criteria()) }) }
        codes.noa.arc.ui.model.FocusInfoUi.parse(r as JsonObject)
    }

    /** Genre page `POST /pages/genre` (20.3) by the genre's English name. */
    suspend fun genre(name: String): codes.noa.arc.ui.model.GenreData? {
        val p = page("/pages/genre") { put("genre", name) }
        if (p.notFound) return null
        fun obj(t: String) = p.sections.firstOrNull { it.type == t }?.value as? JsonObject
        fun albumIds(t: String) = (obj(t)?.get("albums") as? kotlinx.serialization.json.JsonArray).orEmpty().mapNotNull { ((it as? JsonObject)?.get("albumId") as? JsonPrimitive)?.content }
        val info = obj("page.genre.info")
        val subs = (info?.get("subGenres") as? kotlinx.serialization.json.JsonArray).orEmpty().mapNotNull { g ->
            val o = g as? JsonObject ?: return@mapNotNull null
            val n = (o["name"] as? JsonPrimitive)?.content ?: return@mapNotNull null
            n to ((o["localizedName"] as? JsonPrimitive)?.content ?: n)
        }
        val yourArtists = (obj("page.genre.your_artists")?.get("artists") as? kotlinx.serialization.json.JsonArray).orEmpty()
            .mapNotNull { ((it as? JsonObject)?.get("artistId") as? JsonPrimitive)?.content }.mapNotNull { id -> p.artists[id]?.let { ArtistCardOf(it) } }
        val recArtists = (obj("page.genre.recommended_artists")?.get("artists") as? kotlinx.serialization.json.JsonArray).orEmpty().mapNotNull { a ->
            runCatching { ArtistCardOf(ArcJson.decodeFromJsonElement(codes.noa.arc.proto.PerformerLite.serializer(), a)) }.getOrNull() }
        return codes.noa.arc.ui.model.GenreData(name, (info?.get("localizedName") as? JsonPrimitive)?.content ?: name, (info?.get("description") as? JsonPrimitive)?.content,
            albumIds("page.genre.your_albums").mapNotNull { p.albums[it]?.card() }, yourArtists,
            albumIds("page.genre.new_releases_for_fans_of").mapNotNull { p.albums[it]?.card() }, albumIds("page.genre.recommended_albums").mapNotNull { p.albums[it]?.card() },
            recArtists, subs)
    }

    private fun ArtistCardOf(a: codes.noa.arc.proto.PerformerLite) = codes.noa.arc.ui.model.ArtistCard(a.artistId, a.displayName, a.photoUri ?: a.avatarUri, a.source)

    /** Ban this album / track / artist (`addMarker banned`, 13.5); shown at once, confirmed by sync. */
    suspend fun setBanned(objectType: String, objectId: String, on: Boolean) {
        val p = profile ?: return
        enqueueMutation(Mutations.marker(on, p, objectType, objectId, "banned"))
        withMarker(Marker(objectType, objectId, p, "banned"), on)
        runSync()
    }

    /**
     * "Permanently delete from library": the `library` marker removed from a library file, which makes the Core delete
     * it (13.5, destructive). Only after the user confirmed ARC's prompt.
     */
    suspend fun deleteFromLibrary(objectType: String, objectId: String) {
        val p = profile ?: return
        enqueueMutation(Mutations.marker(false, p, objectType, objectId, SyncState.LIBRARY))
        withMarker(Marker(objectType, objectId, null, SyncState.LIBRARY), false)
        runSync()
    }

    /** The genre browser (`page.genrebrowser.items`, doc 5.6): (name, localized name), the Core's order. */
    suspend fun genres(): List<Pair<String, String>> {
        val v = page("/pages/genrebrowser").sections.firstOrNull { it.type == "page.genrebrowser.items" }?.value as? JsonObject ?: return emptyList()
        return (v["items"] as? kotlinx.serialization.json.JsonArray).orEmpty().mapNotNull { i ->
            val g = (i as? JsonObject)?.get("genre") as? JsonObject ?: return@mapNotNull null
            val name = (g["name"] as? JsonPrimitive)?.content ?: return@mapNotNull null
            name to ((g["localizedName"] as? JsonPrimitive)?.content ?: name)
        }
    }

    suspend fun folderRoot(): FolderRootData = PageMappers.folderRoot(page("/pages/folderbrowser"))
    suspend fun folder(loc: FolderLocation): FolderData =
        PageMappers.folder(page("/pages/folderdetails") { put("contentLocation", ArcJson.encodeToJsonElement(FolderLocation.serializer(), loc)) }, loc)

    /** Play a folder: `/folder/tracks` (doc 5.5) with the Core's sort key ([FolderData.sorts] keys), or shuffled. */
    suspend fun folderTracks(loc: FolderLocation, sortBy: String = "name", shuffle: Boolean = false): List<codes.noa.arc.ui.model.TrackItem> = io {
        val r = withCore { c -> c.call("/folder/tracks", pageBody {
            put("contentLocation", ArcJson.encodeToJsonElement(FolderLocation.serializer(), loc)); put("sortBy", sortBy); put("order", "asc"); put("shuffle", shuffle)
        }) }
        ArcJson.decodeFromJsonElement(TracksResponse.serializer(), r).tracks.map { it.item(subtitleWithAlbum = true) }
    }

    // ---- Listen Later and search history (synced) -------------------------------------------------------------
    fun isListenLater(objectType: String, objectId: String) = _sync.value.isListenLater(profile, objectType, objectId)

    /** Add or remove a Listen Later item (`addListenLaterItem`/`removeListenLaterItem`), shown at once, confirmed by the next sync. */
    suspend fun setListenLater(objectType: String, objectId: String, on: Boolean) {
        val p = profile ?: return
        enqueueMutation(if (on) Mutations.addListenLater(p, objectType, objectId) else Mutations.removeListenLater(p, objectType, objectId))
        val key = SyncState.LlKey(objectType, objectId, p)
        _sync.value = _sync.value.let { st ->
            st.copy(listenLater = LinkedHashMap(st.listenLater).apply {
                if (on) put(key, codes.noa.arc.proto.ListenLaterEntry(objectType, objectId, p, java.time.Instant.now().toString(), "listenLater")) else remove(key)
            })
        }
        runSync()
    }

    /** Listen Later View all: pending items, newest first, as tiles. */
    suspend fun listenLaterItems(): List<AlbumCard> {
        val st = _sync.value
        val items = st.listenLaterPending(profile)
        val objs = metadata(items.filter { it.objectType != "playlist" }.mapNotNull { it.objectId })
        return items.mapNotNull { e -> tileFor(objs, st, e.objectType ?: return@mapNotNull null, e.objectId ?: return@mapNotNull null) }
    }

    /** The Listen Later page (history_0): pending items (tracks too), played items, the collage (profile's listenLaterImageUris [inf: the first covers]). */
    suspend fun listenLaterPage(): codes.noa.arc.ui.screens.ListenLaterData {
        val st = _sync.value
        val all = st.listenLater.values.filter { it.profileId == null || it.profileId == profile }
        val objs = metadata(all.filter { it.objectType != "playlist" }.mapNotNull { it.objectId }.distinct())
        fun tiles(status: String) = all.filter { (it.status ?: "listenLater") == status }.sortedByDescending { it.timestamp }
            .mapNotNull { e -> tileFor(objs, st, e.objectType ?: return@mapNotNull null, e.objectId ?: return@mapNotNull null) }
        val pending = tiles("listenLater"); val played = tiles("played")
        return codes.noa.arc.ui.screens.ListenLaterData(pending, played, (pending + played).mapNotNull { it.image }.distinct().take(4))
    }

    /** Bulk menu (doc 22): Mark all as unplayed = `addListenLaterItem` for each played item; Clear all = `removeListenLaterItem` for each. */
    suspend fun listenLaterBulk(clear: Boolean) {
        val p = profile ?: return
        val items = _sync.value.listenLater.values.filter { (it.profileId == null || it.profileId == p) && (clear || it.status == "played") }
        for (e in items) {
            val t = e.objectType ?: continue; val id = e.objectId ?: continue
            enqueueMutation(if (clear) Mutations.removeListenLater(p, t, id) else Mutations.addListenLater(p, t, id))
        }
        _sync.value = _sync.value.let { st -> st.copy(listenLater = LinkedHashMap(st.listenLater).apply {
            if (clear) entries.removeIf { it.value in items } else items.forEach { e -> put(SyncState.LlKey(e.objectType, e.objectId, p), e.copy(status = "listenLater")) }
        }) }
        runSync()
    }

    /**
     * RECENT: the synced search recents, each object or text once, newest first, ten at most (the Search tab shows three); a recent
     * whose object the Core no longer knows is skipped and the next one takes its place, as ARC's walk does (doc 7.2).
     */
    suspend fun recentSearches(): List<RecentSearch> {
        val list = _sync.value.recentSearches(profile, Int.MAX_VALUE)
        val objs = list.take(SyncState.RECENT_SEARCHES * 3).mapNotNull { it.obj }.takeIf { it.isNotEmpty() }?.let { o -> runCatching { metadata(o.map { it.second }) }.getOrNull() }
        return list.asSequence().mapNotNull { r ->
            val id = r.recentId ?: return@mapNotNull null
            val o = r.obj
            when {
                r.text != null -> RecentSearch(id, r.text!!)
                o != null -> tileFor(objs, _sync.value, o.first, o.second)?.let { RecentSearch(id, it.title, o.first, o.second, it.image,
                    it.subtitle.takeIf { s -> o.first == "album" && s.isNotEmpty() }) }
                else -> null
            }
        }.take(SyncState.RECENT_SEARCHES).toList()
    }

    suspend fun recordSearch(text: String) { profile?.let { enqueueMutation(Mutations.searchText(it, text)); runSync() } }
    suspend fun recordSearchResult(objectType: String, objectId: String) { profile?.let { enqueueMutation(Mutations.searchObject(it, objectType, objectId)); runSync() } }
    suspend fun deleteRecent(recentId: String) {
        val p = profile ?: return
        enqueueMutation(Mutations.deleteRecent(p, recentId))
        _sync.value = _sync.value.let { it.copy(recents = it.recents - recentId) }
        runSync()
    }

    // ---- context menus: markers, playlists, tags, lyrics, folders (doc 13.5-13.8) ------------------------------------
    private fun libraryApi() = LibraryApi(requireNotNull(session) { "not signed in" })

    private fun withMarker(m: Marker, on: Boolean) {
        _sync.update { st -> st.copy(markers = LinkedHashSet(st.markers).apply { if (on) add(m) else remove(m) }) }
    }

    /** Favorite / Remove from favorites: `addMarker`/`removeMarker` `favorite` with the profile, shown at once, confirmed by sync. */
    suspend fun setFavorite(objectType: String, objectId: String, on: Boolean) {
        val p = profile ?: return
        enqueueMutation(Mutations.marker(on, p, objectType, objectId, SyncState.FAVORITE))
        withMarker(Marker(objectType, objectId, p, SyncState.FAVORITE), on)
        runSync()
    }

    /**
     * Add to library / Remove from library: the `library` marker, albums and tracks only. Removing makes the Core delete
     * the object from the library, so it is refused for library files (`Local`); only streaming additions can go.
     */
    suspend fun setInLibrary(objectType: String, objectId: String, on: Boolean, origins: List<String?>) {
        require(objectType == "album" || objectType == "track") { "library marker is for albums and tracks" }
        require(on || codes.noa.arc.ui.Marks.isStreaming(*origins.toTypedArray())) { "a library file is never removed through the library marker" }
        val p = profile ?: return
        enqueueMutation(Mutations.marker(on, p, objectType, objectId, SyncState.LIBRARY))
        withMarker(Marker(objectType, objectId, null, SyncState.LIBRARY), on)
        runSync()
    }

    fun editablePlaylists(): List<Playlist> = _sync.value.editablePlaylists(profile)
    fun tags(): List<Tag> = _sync.value.tagsFor(profile)

    /** A playlist's items with their ids: from /sync when it sent them, else from the playlist page. */
    suspend fun playlistItems(playlistId: String): List<PlaylistItem> =
        _sync.value.playlists[playlistId]?.items ?: page("/pages/playlist") { put("playlistId", playlistId) }
            .payload("page.playlist.items", PlaylistItems.serializer())?.items ?: emptyList()

    /** Appends [trackIds] to a playlist (`editPlaylist` items old -> new), optionally without the ones already in it. */
    suspend fun addToPlaylist(playlistId: String, trackIds: List<String>, skipDuplicates: Boolean) {
        val p = profile ?: return
        val old = playlistItems(playlistId)
        val new = CollectionEdits.appendTracks(old, trackIds, skipDuplicates)
        if (new.size == old.size) return
        enqueueMutation(Mutations.editPlaylistItems(p, playlistId, old, new))
        _sync.update { st -> st.playlists[playlistId]?.let { pl -> st.copy(playlists = st.playlists + (playlistId to pl.copy(items = new, itemCount = new.size))) } ?: st }
        runSync()
    }

    suspend fun createPlaylist(name: String, trackIds: List<String>, parentId: String? = null): String {
        val p = requireNotNull(profile)
        val id = Mutations.newPlaylistId()
        enqueueMutation(if (parentId == null) Mutations.createPlaylist(p, name, trackIds, playlistId = id) else Mutations.createPlaylistIn(p, name, trackIds, parentId, playlistId = id))
        _sync.update { st -> st.copy(playlists = st.playlists + (id to Playlist(id, name, type = "roon", itemCount = trackIds.size, profileId = p, canEdit = true,
            items = trackIds.map { PlaylistItem(null, it) }, parentId = parentId, canDelete = true,
            modificationTime = JsonPrimitive(java.time.Instant.now().toString())))) }
        runSync()
        return id
    }

    /** Delete playlist (`deletePlaylist`), shown at once, confirmed by sync. */
    suspend fun deletePlaylist(playlistId: String) {
        val p = profile ?: return
        enqueueMutation(Mutations.deletePlaylist(p, playlistId))
        _sync.update { it.copy(playlists = it.playlists - playlistId) }
        runSync()
    }

    /** Rename playlist... (`editPlaylist` name {oldName, newName}). */
    suspend fun renamePlaylist(playlistId: String, name: String) {
        val p = profile ?: return
        val old = _sync.value.playlists[playlistId] ?: return
        enqueueMutation(Mutations.renamePlaylist(p, playlistId, old.name, name))
        _sync.update { st -> st.copy(playlists = st.playlists + (playlistId to old.copy(name = name))) }
        runSync()
    }

    /** Move playlist... (`editPlaylist` parentId {oldParentId, newParentId}); [folderId] null = the top level. */
    suspend fun movePlaylist(playlistId: String, folderId: String?) {
        val p = profile ?: return
        val old = _sync.value.playlists[playlistId] ?: return
        val from = _sync.value.playlistFolders.values.firstOrNull { playlistId in it.childrenIds }?.playlistFolderId ?: old.parentId
        val to = folderId ?: rootPlaylistFolder()?.playlistFolderId   // "Playlists" = the root folder
        enqueueMutation(Mutations.movePlaylist(p, playlistId, from, to))
        _sync.update { st -> st.copy(playlists = st.playlists + (playlistId to old.copy(parentId = to)),
            playlistFolders = st.playlistFolders.mapValues { (fid, f) -> f.copy(childrenIds = f.childrenIds.filter { it != playlistId } + listOfNotNull(playlistId.takeIf { fid == to })) }) }
        runSync()
    }

    /** Copy playlist: a new playlist "<name> Copy" (arc-l10n `xCopy`) with the same tracks, in the same folder. */
    suspend fun copyPlaylist(playlistId: String): String? {
        val src = _sync.value.playlists[playlistId]
        val name = (src?.name ?: playlist(playlistId)?.playlist?.name ?: return null) + " Copy"
        val folder = _sync.value.playlistFolders.values.firstOrNull { playlistId in it.childrenIds && it.canAddContent != false }?.playlistFolderId ?: src?.parentId
        return createPlaylist(name, playlistTrackIds(playlistId), folder)
    }

    /** Remove from playlist: `editPlaylist` items with the entry at [index] left out. */
    suspend fun removeFromPlaylist(playlistId: String, index: Int) {
        val p = profile ?: return
        val old = playlistItems(playlistId)
        if (index !in old.indices) return
        val new = old.filterIndexed { i, _ -> i != index }
        enqueueMutation(Mutations.editPlaylistItems(p, playlistId, old, new))
        _sync.update { st -> st.playlists[playlistId]?.let { pl -> st.copy(playlists = st.playlists + (playlistId to pl.copy(items = new, itemCount = new.size))) } ?: st }
        runSync()
    }

    /** A playlist's drag handle (pl_page): `editPlaylist` items with the entry at [from] moved to [to], ids kept. */
    suspend fun movePlaylistItem(playlistId: String, from: Int, to: Int) {
        val p = profile ?: return
        val old = playlistItems(playlistId)
        if (from !in old.indices || to !in old.indices || from == to) return
        val new = old.toMutableList().apply { add(to, removeAt(from)) }
        enqueueMutation(Mutations.editPlaylistItems(p, playlistId, old, new))
        _sync.update { st -> st.playlists[playlistId]?.let { pl -> st.copy(playlists = st.playlists + (playlistId to pl.copy(items = new))) } ?: st }
        runSync()
    }

    /** New folder... (`createPlaylistFolder`), at the top level or inside [parentId]. */
    suspend fun createPlaylistFolder(name: String, parentId: String?): String {
        val p = requireNotNull(profile)
        val id = Mutations.newPlaylistFolderId()
        val parent = parentId ?: rootPlaylistFolder()?.playlistFolderId
        enqueueMutation(Mutations.createPlaylistFolder(p, name, parent, id))
        _sync.update { st -> st.copy(playlistFolders = st.playlistFolders + (id to codes.noa.arc.proto.PlaylistFolder(id, name, "custom", null, parent, emptyList(),
            canEdit = true, canDelete = true, allowSubFolders = true, canAddContent = true, isVisible = true))) }
        runSync()
        return id
    }

    /** The user's own folders a playlist can go into (Move playlist...): Roon folders that take content. */
    fun movableFolders(): List<codes.noa.arc.proto.PlaylistFolder> = rootPlaylistFolder()?.playlistFolderId.let { root -> _sync.value.playlistFolders.values
        .filter { it.canEdit == true && it.canAddContent != false && it.isVisible != false && it.playlistFolderId != root }.sortedBy { (it.name ?: "").lowercase() } }

    suspend fun addToTag(tagId: String, item: TagItem) {
        val p = profile ?: return
        val old = _sync.value.tags[tagId]?.items ?: return
        val new = CollectionEdits.appendTagItem(old, item)
        if (new.size == old.size) return
        enqueueMutation(Mutations.editTagItems(p, tagId, old, new))
        _sync.update { st -> st.tags[tagId]?.let { t -> st.copy(tags = st.tags + (tagId to t.copy(items = new, itemCount = new.size))) } ?: st }
        runSync()
    }

    suspend fun createTag(name: String, item: TagItem) {
        val p = profile ?: return
        val id = Mutations.newTagId()
        enqueueMutation(Mutations.createTag(p, name, listOf(item), tagId = id))
        _sync.update { st -> st.copy(tags = st.tags + (id to Tag(id, p, name, items = listOf(item), itemCount = 1))) }
        runSync()
    }

    /** An album's playable tracks, for Add to playlist on an album. */
    suspend fun albumTrackIds(albumId: String): List<String> = album(albumId)?.tracks?.map { it.id } ?: emptyList()
    suspend fun playlistTrackIds(playlistId: String): List<String> = playlistItems(playlistId).map { it.trackId }

    /**
     * View lyrics: `/lyrics` and `/lrc`, whichever the track says it has; null when there are none. As ARC
     * (`_currentTrackLyricsType`), a track with neither flag is not asked about: the Core may answer that with an error.
     */
    suspend fun lyrics(t: TrackItem): LyricsData? = if (!t.hasLyrics && !t.hasLrc) null else io {
        val lib = libraryApi()
        coroutineScope {
            val text = async { if (t.hasLyrics) lib.lyrics(t.id) else null }; val lrc = async { if (t.hasLrc) lib.lrc(t.id) else null }
            val p = text.await(); val l = lrc.await()
            if (p?.text.isNullOrBlank() && l?.lrcText.isNullOrBlank()) null
            else LyricsData(p?.text, l?.lrcText?.let { Lrc.parse(it) } ?: emptyList(), p?.author ?: l?.author, p?.publisher ?: l?.publisher)
        }
    }

    /** Go to folder: the folder of a library file, or null. */
    suspend fun trackFolder(trackId: String): FolderLocation? = io { libraryApi().trackLocation(trackId) }

    // ---- sync -------------------------------------------------------------------------------------------
    /**
     * One `/sync` round, applied, saved and only then committed (its token, [SyncEngine.commit]). It runs to the end
     * even when the caller's coroutine is cancelled (a screen leaving the composition cancelled the first full sync
     * after start: the Core had answered, the data was dropped, and the token said there was nothing more to send).
     */
    suspend fun runSync() = kotlinx.coroutines.withContext(kotlinx.coroutines.NonCancellable) { syncLock.withLock {
        if (offline()) return@withLock   // queued mutations wait (persisted) and go out with the next sync online
        val e = sync() ?: return@withLock
        val res = runCatching { withCore { c -> e.sync { c.call("/sync", it) } } }
            .onFailure { android.util.Log.w("LoomSync", "sync failed", it) }.getOrNull() ?: return@withLock
        var st = _sync.value
        res.responses.forEachIndexed { i, r ->
            val sr = runCatching { ArcJson.decodeFromJsonElement(SyncResponse.serializer(), r) }
                .onFailure { android.util.Log.e("LoomSync", "sync response ${i + 1}/${res.responses.size} unreadable", it) }.getOrNull() ?: return@forEachIndexed
            android.util.Log.i("LoomSync", "sync response ${i + 1}/${res.responses.size}: reset=${sr.reset} partial=${sr.isPartial} recents+${sr.recents?.added?.size ?: 0} playlists+${sr.playlists?.added?.size ?: 0} folders+${sr.playlistFolders?.added?.size ?: 0}")
            st = st.apply(sr, reset = res.reset && i == 0)
        }
        _sync.value = st
        session?.state?.coreId?.let { core -> io { saveSyncState(core, st, res.token) } }
        e.commit(res.token)
        if (res.reset) onSyncReset()
    } }

    /** Mutations waiting for the next sync (offline mode shows how many). */
    fun pendingMutations(): Int = sync()?.pendingCount() ?: 0

    fun enqueueMutation(m: JsonObject) { sync()?.enqueue(m) }
    val zoneId: String? get() = session?.state?.zoneId
    val profile: String? get() = session?.state?.profileId
    val endpoint: String? get() = session?.core?.endpoint
    /**
     * Where covers come from: the connected endpoint, else the one that answered last time (kept in the session state),
     * so pages shown from the cache at start have their covers before the handshake is done.
     */
    val imageEndpoint: String? get() = endpoint ?: session?.state?.lastEndpoint

    @kotlinx.serialization.Serializable private data class TracksResponse(val tracks: List<TrackLite> = emptyList())

    companion object {
        /** ARC's discography group titles (messages_en: "Main Albums", "Singles & EPs", "Appearances", "Compilations"). */
        val DISCOGRAPHY_GROUPS = linkedMapOf("mainAlbums" to "Main Albums", "otherAlbums" to "Singles & EPs", "appearanceAlbums" to "Appearances", "compilations" to "Compilations")
        const val RECENT_TILES = 20
        /** Recents read past Recent Activity's 50, for the ones whose object cannot be read. */
        const val RECENT_SLACK = 10
        /** Pages kept for offline mode [impl]. */
        const val PAGE_CACHE = 300
    }
}
