package codes.noa.arc

import android.content.Context
import android.net.Uri
import androidx.media3.common.MediaItem
import androidx.media3.common.Player
import androidx.media3.datasource.DefaultDataSource
import androidx.media3.exoplayer.source.ProgressiveMediaSource
import androidx.media3.test.utils.robolectric.ShadowMediaCodecConfig
import androidx.media3.test.utils.robolectric.TestPlayerRunHelper
import androidx.test.core.app.ApplicationProvider
import codes.noa.arc.data.ArcRepository
import codes.noa.arc.data.Phase
import codes.noa.arc.data.SecureStore
import codes.noa.arc.data.UserSettings
import codes.noa.arc.muse.jni.MuseNative
import codes.noa.arc.player.AutoLibrary
import codes.noa.arc.player.alac.ArcRenderersFactory
import codes.noa.arc.player.dsd.ArcExtractors
import codes.noa.arc.player.muse.MusePlan
import codes.noa.arc.player.muse.OutputCaps
import codes.noa.arc.player.usb.MuseHost
import codes.noa.arc.proto.ArcJson
import codes.noa.arc.proto.CloudBases
import codes.noa.arc.proto.DownloadApi
import codes.noa.arc.proto.Downloads
import codes.noa.arc.proto.DspSettings
import codes.noa.arc.proto.NetConfig
import codes.noa.arc.proto.Quality
import codes.noa.arc.proto.SmartDownloads
import kotlinx.coroutines.runBlocking
import kotlinx.serialization.json.jsonObject
import kotlinx.serialization.json.jsonPrimitive
import org.junit.AfterClass
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.FixMethodOrder
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.junit.runners.MethodSorters
import org.junit.runners.model.FrameworkMethod
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config
import org.robolectric.internal.bytecode.InstrumentationConfiguration
import java.io.File
import java.nio.file.Files
import java.util.concurrent.TimeUnit

/** Robolectric leaving libarcmuse's JNI package to the system class loader (each test class also runs in its own JVM: forkEvery = 1). */
class MuseRobolectricRunner(k: Class<*>) : RobolectricTestRunner(k) {
    override fun createClassLoaderConfig(method: FrameworkMethod): InstrumentationConfiguration =
        InstrumentationConfiguration.Builder(super.createClassLoaderConfig(method)).doNotAcquirePackage("codes.noa.arc.muse.jni.").build()
}

/**
 * The app's own pieces against the mock in UI mode: the repository logged in like onboarding does, Android Auto's
 * browse tree (21.3), downloads played offline from their files (16.6, 18.2), and DSD files through Media3 with the
 * app's extractors, renderer, sink and MUSE's DSD to PCM (19.3.8).
 */
@RunWith(MuseRobolectricRunner::class)
@Config(sdk = [28, 36], application = TestApp::class)
@FixMethodOrder(MethodSorters.NAME_ASCENDING)
class AppMockTest {
    companion object {
        private lateinit var proc: Process
        private lateinit var dir: File
        lateinit var repo: ArcRepository
        var settings = UserSettings()

        private var started = false
        lateinit var net: NetConfig
        lateinit var secure: SecureStore
        /** Once, inside the Robolectric environment (the application context exists only there). */
        fun start() {
            if (started) return
            started = true
            MuseNative.loadFrom(System.getProperty("arc.muse.host")!!)
            dir = Files.createTempDirectory(File(System.getProperty("arc.tmp")!!).apply { mkdirs() }.toPath(), "mock-app2-").toFile()
            proc = ProcessBuilder("python3", "-I", System.getProperty("arc.mock"), "--port", "0", "--state", dir.absolutePath, "--ui")
                .redirectError(File(dir, "stderr.log")).start()
            val info = ArcJson.parseToJsonElement(proc.inputStream.bufferedReader().readLine()).jsonObject
            fun s(k: String) = info[k]!!.jsonPrimitive.content
            val b = info["bases"]!!.jsonObject.mapValues { it.value.jsonPrimitive.content }
            net = NetConfig(CloudBases(b["account"]!!, b["accounts"]!!, b["auth"]!!, b["roonservice"]!!, b["download"]!!, b["opra"]!!), s("coreCertSha256"), s("coreCertSha256"), setOf("127.0.0.1"))
            val ctx = ApplicationProvider.getApplicationContext<Context>()
            secure = SecureStore(ctx.getSharedPreferences("mock-secure", 0))
            repo = ArcRepository(secure, { net }, { settings.browse() }, { false }, File(dir, "files").apply { mkdirs() }, { settings.offlineMode })
            assertTrue(repo.importConstants(File(s("constants")).readText()).isSuccess)
            runBlocking {
                repo.loginUrl()
                repo.handleCallback("roonarc://login?code=mock")
                check(repo.conn.value.error == null) { "login: ${repo.conn.value.error}" }
                repo.connectCore(s("coreId"))
                check(repo.conn.value.error == null) { "core: ${repo.conn.value.error}" }
                repo.pickProfile(repo.conn.value.profiles.first { it.profileId == s("profileId") })
                // What AppGraph runs at every change to Ready (the first sync comes from it, not from pickProfile).
                repo.resume()
            }
            assertEquals(Phase.Ready, repo.conn.value.phase)
        }

        fun dirPath(): File = dir
        @AfterClass @JvmStatic fun stop() { if (!started) return; proc.destroy(); if (!proc.waitFor(3, TimeUnit.SECONDS)) proc.destroyForcibly(); dir.deleteRecursively() }
        val fixtures = File(System.getProperty("arc.fixtures")!!)
    }

    @get:Rule val codecs: ShadowMediaCodecConfig = ShadowMediaCodecConfig.withAllDefaultSupportedCodecs()

    @org.junit.Before fun setUp() = start()

    private class Host(val s: DspSettings = DspSettings.DEFAULT) : MuseHost {
        val plans = ArrayList<MusePlan>()
        override fun settings(out: OutputCaps) = s
        override fun loudness(item: MediaItem?) = null
        override fun dsdStrategy() = "dop"
        override val generation = 0L
        override fun report(plan: MusePlan?, out: OutputCaps?) { plan?.let { plans += it } }
    }

    /**
     * A player on Media3's auto-advancing FakeClock, like TestExoPlayerBuilder's. Its stuck-buffering detector is off:
     * the fake clock races ahead (10 ms per idle playback loop) while the Loader thread sniffs and reads the file in real
     * time, so a slow real-time load (a busy JVM) reached the detector's 10 fake minutes and failed the test with the
     * loader still reading (thread dump: ExoPlayer:Loader in FileDataSource.read). Time judgements need real time.
     */
    private fun testPlayer(ctx: Context, host: Host) = androidx.media3.exoplayer.ExoPlayer.Builder(ctx, ArcRenderersFactory(ctx, null, host))
        .setClock(androidx.media3.test.utils.FakeClock(true)).setStuckBufferingDetectionTimeoutMs(Int.MAX_VALUE).build()

    private fun playFile(f: File, host: Host = Host()): Long {
        val ctx = ApplicationProvider.getApplicationContext<Context>()
        val player = testPlayer(ctx, host)
        try {
            player.setMediaSource(ProgressiveMediaSource.Factory(DefaultDataSource.Factory(ctx), ArcExtractors).createMediaSource(MediaItem.fromUri(Uri.fromFile(f))))
            player.prepare(); player.play()
            TestPlayerRunHelper.run(player).untilState(Player.STATE_ENDED)
            return player.duration
        } finally { player.release() }
    }

    @Test fun a_dsdFilesPlayThroughDsdToPcm() {
        for (name in listOf("dsd64-tones.dsf", "dsd64-tones.dff")) {
            val host = Host()
            val d = playFile(File(fixtures, name), host)
            assertEquals(name, 250L, d)
            val plan = host.plans.first()
            assertTrue(name, plan.stages.any { it.type == "dsd_to_pcm" })
            assertEquals(MuseFmtCheck.F32, plan.chain!!.outFmt)
        }
    }

    @Test fun b_androidAutoTree() = runBlocking {
        val lib = AutoLibrary(repo, { null }, { settings })
        assertEquals(listOf("roon://home", "roon://library", "roon://browse", "roon://downloads"), lib.children(AutoLibrary.ROOT).map { it.mediaId })
        val chunks = lib.children("roon://library/albums")
        assertTrue(chunks.size > 1 && chunks.first().mediaMetadata.title!!.contains('–'))
        val albums = lib.children(chunks[1].mediaId)
        assertTrue(albums.isNotEmpty() && albums.all { it.mediaId.startsWith("roon://album/") })
        val tracks = lib.children(albums.first().mediaId)
        assertTrue(tracks.first().mediaMetadata.isPlayable == true)
        assertNotNull(AutoLibrary.trackOf(tracks.first()))
        val (list, idx) = lib.resolvePlay(tracks.last().mediaId)
        assertEquals(tracks.size, list.size); assertEquals(tracks.size - 1, idx)
        assertTrue(lib.children("roon://library/artists").isNotEmpty())
        assertTrue(lib.children("roon://browse/genres").isNotEmpty())
        val g = lib.children("roon://browse/genres").first()
        assertTrue(lib.children(g.mediaId).all { it.mediaId.startsWith("roon://album/") })
        assertTrue(lib.search("a").isNotEmpty())
        settings = settings.copy(carAlbums = "mostPlayed")
        assertTrue(lib.children("roon://library/albums").all { it.mediaId.startsWith("roon://album/") })
        settings = UserSettings()
    }

    @Test fun c_downloadsPlayOfflineFromTheirFiles() = runBlocking {
        val store = Downloads(File(ApplicationProvider.getApplicationContext<Context>().filesDir, "dl-test"), { DownloadApi(repo.session!!) }, { repo.enqueueMutation(it); true }, { repo.profile })
        val api = DownloadApi(repo.session!!)
        val id = api.smart(repo.profile!!, repo.session!!.syncStore.syncToken, Quality.Lossy, 50L * SmartDownloads.GIB).download!!.first { it.objectType == "album" }.objectId
        store.enqueue("album", id, Quality.LossyHigh, title = "x")
        assertTrue(store.runQueue())
        val t = store.item("album", id)!!.trackIds.first()
        val f = store.fileFor(t)!!
        assertTrue(playFile(f) in 29_000..31_000)   // the Ogg Opus download of the 3-segment fixture
        // Offline: Android Auto's tree is only Downloads, which still lists the album.
        settings = settings.copy(offlineMode = true)
        val lib = AutoLibrary(repo, { store }, { settings })
        assertTrue(runCatching { lib.children("roon://library") }.exceptionOrNull() is AutoLibrary.Notice)
        assertEquals("roon://album/$id", lib.children("roon://downloads").single().mediaId)
        settings = UserSettings()
    }

    /** Offline mode (18): nothing leaves the device, the mutation waits on disk and goes out with its own time once online. */
    @Test fun d_offlineQueuesThenFlushesWithTheOriginalTimestamp() = runBlocking {
        val log = File(dirPath(), "requests.log")
        val repo = repo
        val album = repo.browserPage("album").sorts.values.first().first()
        repo.runSync()   // what earlier tests queued goes out first
        assertEquals(0, repo.pendingMutations())
        settings = settings.copy(offlineMode = true)
        val before = log.readText().length
        repo.setFavorite("album", album, true)
        assertTrue(runCatching { repo.album(album) }.exceptionOrNull() is codes.noa.arc.proto.OfflineException)
        assertTrue(runCatching { repo.session!!.arcSync(kotlinx.serialization.json.JsonObject(emptyMap())) }.exceptionOrNull() is codes.noa.arc.proto.OfflineException)
        assertEquals("nothing reached the mock while offline", before, log.readText().length)
        // A new start (the engine rebuilt from disk) still has it.
        val ctx = ApplicationProvider.getApplicationContext<Context>()
        val again = ArcRepository(secure, { net }, { settings.browse() }, { false }, File(dir, "files"), { settings.offlineMode })
        assertEquals(1, again.pendingMutations())
        val core = again.session!!.state.coreId!!
        val mine = File(File(dir, "files"), "pending-mutations-$core.json")
        val stamp = mine.readText().let { Regex("\"timestamp\":\"([^\"]+)\"").find(it)!!.groupValues[1] }
        // Mutations wait per Core: another Core's queue is neither sent here nor touched.
        val other = File(File(dir, "files"), "pending-mutations-other-core.json")
        val otherText = mine.readText().replace(album, "47:9:other-core-only")
        other.writeText(otherText)
        assertTrue(again.session!!.syncStore.syncToken != null)
        settings = settings.copy(offlineMode = false)
        again.resume()
        again.runSync()
        assertEquals(0, again.pendingMutations())
        val line = log.readLines().last { it.startsWith("SYNC ") && album in it }
        assertTrue(line, stamp in line)
        assertTrue("another Core's mutation went to this one", log.readLines().none { it.startsWith("SYNC ") && "47:9:other-core-only" in it })
        assertEquals(otherText, other.readText())
        assertTrue(again.session!!.state.syncTokens.containsKey(core))
        other.delete()
        settings = UserSettings()
    }

    // ---- downloads in the app: the worker, the job kick, per Core and user, quality change (16, 22, 23) ----

    private val ctx get() = ApplicationProvider.getApplicationContext<Context>()
    private var account: Pair<String, String>? = null
    private fun center(): codes.noa.arc.data.DownloadCenter {
        androidx.work.testing.WorkManagerTestInitHelper.initializeTestWorkManager(ctx)
        return codes.noa.arc.data.DownloadCenter(ctx, repo, { settings }, kotlinx.coroutines.CoroutineScope(kotlinx.coroutines.Dispatchers.IO), { account })
    }
    private fun smartAlbum(): String = runBlocking { DownloadApi(repo.session!!).smart(repo.profile!!, repo.session!!.syncStore.syncToken, Quality.Lossy, 50L * SmartDownloads.GIB) }
        .download!!.filter { it.objectType == "album" }.map { it.objectId }.last()
    private fun runWorker(): androidx.work.ListenableWorker.Result =
        runBlocking { androidx.work.testing.TestListenableWorkerBuilder<codes.noa.arc.data.DownloadWorker>(ctx).build().doWork() }

    /** Core A / user 1 with one album downloaded by the worker (each test has a fresh files dir). */
    private fun downloaded(): Pair<codes.noa.arc.data.DownloadCenter, String> {
        account = "core-a" to "user-1"
        val c = center()
        val id = smartAlbum()
        c.store.enqueue("album", id, Quality.LossyHigh, title = "x")
        assertEquals(androidx.work.ListenableWorker.Result.success(), runWorker())
        return c to id
    }

    /** The WorkManager worker runs the queue to the end; flat downloads from before the per-Core folders move into the first Core's. */
    @Test fun e_downloadWorkerRunsTheQueue() {
        val id = smartAlbum()
        val root = File(ctx.filesDir, "downloads")
        // The old layout: files/downloads/downloads.json with a queued album.
        Downloads(root, { null }, { true }, { null }).enqueue("album", id, Quality.LossyHigh, title = "Flat")
        account = "core-a" to "user-1"
        val c = center()
        assertEquals(File(root, "core-a-user-1"), c.store.dir)
        assertTrue("moved, not lost", c.store.item("album", id) != null && !File(root, "downloads.json").exists())
        assertEquals(androidx.work.ListenableWorker.Result.success(), runWorker())
        val item = c.store.item("album", id)!!
        assertEquals("completed", item.status)
        assertTrue(item.trackIds.isNotEmpty() && item.trackIds.all { c.store.fileFor(it)?.name?.endsWith(".opus") == true })
        assertEquals(c.store.state, c.ui.value.state)
    }

    /** Download quality changed: every track is fetched again, the old files play until replaced, then go (16.6, doc 22). */
    @Test fun f_qualityChangeFetchesDownloadsAgain() {
        val (c, id) = downloaded()
        val tracks = c.store.item("album", id)!!.trackIds
        val old = tracks.associateWith { c.store.fileFor(it)!! }
        c.changeQuality(Quality.Original)
        val waiting = c.store.item("album", id)!!
        assertTrue(waiting.converting && waiting.status == "completed" && waiting.quality == "original")
        assertTrue("still playable while converting", tracks.all { c.store.fileFor(it) == old[it] })
        assertTrue(c.store.hasWork())
        assertEquals(androidx.work.ListenableWorker.Result.success(), runWorker())
        val done = c.store.item("album", id)!!
        assertFalse(done.converting)
        for (t in tracks) {
            assertTrue(c.store.fileFor(t)!!.name.endsWith(".flac"))
            assertFalse("old file gone", old[t]!!.exists())
            assertEquals("original", c.store.track(t)!!.requestedQuality)
        }
        runBlocking { repo.runSync() }
        val log = File(dirPath(), "requests.log").readText()
        assertTrue(log.lines().any { it.startsWith("ETDP") && " original " in it })
        assertTrue("a new downloadCompleted at the new quality", log.lines().any { l ->
            l.startsWith("SYNC ") && "downloadCompleted" in l && id in l && Regex("\"downloadQuality\": ?\"original\"").containsMatchIn(l) })
    }

    /** Another Core or user: its own folder; the first one's downloads stay on disk and come back; offline lists only the current one's. */
    @Test fun g_downloadsArePerCoreAndUser() = runBlocking {
        val (c, id) = downloaded()
        val a = c.store
        val files = a.item("album", id)!!.trackIds.map { a.fileFor(it)!! }
        account = "core-b" to "user-1"
        assertTrue(c.store !== a && c.store.state.items.isEmpty())
        assertTrue(c.ui.value.state.items.isEmpty())
        assertTrue(files.all { it.exists() })
        settings = settings.copy(offlineMode = true)
        val lib = AutoLibrary(repo, { c.store }, { settings })
        assertTrue(runCatching { lib.children("roon://downloads") }.getOrDefault(emptyList()).isEmpty())
        account = "core-a" to "user-2"
        assertTrue(c.store.state.items.isEmpty())
        account = "core-a" to "user-1"
        assertEquals("roon://album/$id", lib.children("roon://downloads").single().mediaId)
        assertEquals(id, c.ui.value.state.items.single().objectId)
        // Signed out: nothing listed, nothing deleted.
        account = null
        assertTrue(c.store.state.items.isEmpty() && files.all { it.exists() })
        settings = UserSettings()
    }

    /** The job kick: one unique job, Wi-Fi only = unmetered, "Download anyway" replaces it with any network; no work, no job. */
    @Test fun h_downloadJobKick() {
        account = "core-c" to "user-1"
        val c = center()
        val wm = androidx.work.WorkManager.getInstance(ctx)
        fun jobs() = wm.getWorkInfosForUniqueWork(codes.noa.arc.data.DownloadCenter.WORK).get().filter { !it.state.isFinished }
        c.kick()
        assertTrue("nothing queued, nothing scheduled", jobs().isEmpty())
        c.store.enqueue("album", smartAlbum(), Quality.LossyHigh, title = "x")
        settings = settings.copy(downloadWifiOnly = true)
        c.kick()
        val first = jobs().single()
        assertEquals(androidx.work.NetworkType.UNMETERED, first.constraints.requiredNetworkType)
        assertTrue(first.constraints.requiresStorageNotLow())
        c.kick()   // a waiting job is kept
        assertEquals(first.id, jobs().single().id)
        c.kick(anyNetwork = true)
        val anyNet = jobs().single()
        assertTrue(anyNet.id != first.id)
        assertEquals(androidx.work.NetworkType.CONNECTED, anyNet.constraints.requiredNetworkType)
        settings = settings.copy(offlineMode = true)
        wm.cancelUniqueWork(codes.noa.arc.data.DownloadCenter.WORK).result.get()
        c.kick()
        assertTrue("offline: no job", jobs().isEmpty())
        settings = UserSettings()
    }

    /** The output watcher (MuseEngine.watch): AudioManager's routes become ARC's ids, and an iPhone's Bluetooth preset selects itself. */
    @Test fun i_outputWatcherUsesArcIds() {
        // The numeric types ArcOutputs (and docs/arc-protocol.md 19.4) use: Android Auto's route, the car bus.
        assertEquals(25, android.media.AudioDeviceInfo.TYPE_REMOTE_SUBMIX)
        assertEquals(21, android.media.AudioDeviceInfo.TYPE_BUS)
        assertEquals(8, android.media.AudioDeviceInfo.TYPE_BLUETOOTH_A2DP)
        val profile = repo.profile!!
        val ios = codes.noa.arc.proto.DspPreset("ios-airpods", "AirPods (iPhone)", "earbuds", null, 1, profile, codes.noa.arc.proto.DspSettings.DEFAULT, null, 0, false,
            "AA:BB:CC:DD:EE:FF-tacl")
        File(ctx.filesDir, "muse.json").writeText(codes.noa.arc.proto.MuseJson.encodeToString(codes.noa.arc.proto.MuseStore.serializer(),
            codes.noa.arc.proto.MuseStore(presets = listOf(ios))))
        val am = ctx.getSystemService(android.media.AudioManager::class.java)
        val sh = org.robolectric.Shadows.shadowOf(am)
        // Android grants the app its own signature permission at install, Robolectric doesn't (androidx uses it below API 33).
        org.robolectric.Shadows.shadowOf(ctx.applicationContext as android.app.Application).grantPermissions(ctx.packageName + ".DYNAMIC_RECEIVER_NOT_EXPORTED_PERMISSION")
        fun device(type: Int, name: String, address: String?) = org.robolectric.shadows.AudioDeviceInfoBuilder.newBuilder().setType(type).build().also { d ->
            val port = org.robolectric.util.ReflectionHelpers.getField<Any>(d, "mPort")
            org.robolectric.util.ReflectionHelpers.setField(port, "mName", name)
            address?.let { org.robolectric.util.ReflectionHelpers.setField(port, "mAddress", it) }
        }
        val speaker = device(android.media.AudioDeviceInfo.TYPE_BUILTIN_SPEAKER, "", "")
        sh.setOutputDevices(listOf(speaker))
        val engine = codes.noa.arc.player.muse.MuseEngine(ctx, repo, kotlinx.coroutines.CoroutineScope(kotlinx.coroutines.Dispatchers.IO), { "dop" }, { true })
        engine.watch(am, null)
        org.robolectric.Shadows.shadowOf(android.os.Looper.getMainLooper()).idle()
        assertEquals(android.os.Build.MODEL to "internal", engine.ui.value.output.id to engine.ui.value.output.type)
        // Headphones come in (the device callback, no polling): ARC's id is the product name.
        val bt = device(android.media.AudioDeviceInfo.TYPE_BLUETOOTH_A2DP, "AirPods Pro", "aa:bb:cc:dd:ee:ff")
        sh.addOutputDevice(bt, true)
        org.robolectric.Shadows.shadowOf(android.os.Looper.getMainLooper()).idle()
        val out = engine.ui.value.output
        assertEquals("AirPods Pro" to "bluetooth", out.id to out.type)
        assertEquals(listOf("AA:BB:CC:DD:EE:FF-tacl"), out.aliases)
        assertEquals("ios-airpods", engine.ui.value.preset!!.dspPresetId)
        sh.removeOutputDevice(bt, true)
        org.robolectric.Shadows.shadowOf(android.os.Looper.getMainLooper()).idle()
        assertEquals("internal", engine.ui.value.output.type)
        assertTrue(engine.ui.value.preset!!.dspPresetId != "ios-airpods")
    }

    /** A DFF whose sound data has an odd byte count per channel plays to its end, the odd byte padded with DSD silence (19.3.8). */
    @Test fun j_dsdWithAnOddByteCountPlays() {
        val f = File(dirPath(), "odd.dff").apply { writeBytes(DsdFiles.dff(perChannel = 4097 * 20 + 1, channels = 2, oddTail = true)) }
        val host = Host()
        val d = playFile(f, host)
        assertEquals((4097L * 20 + 1) * 8 * 1000 / 2822400, d)
        assertTrue(host.plans.first().stages.any { it.type == "dsd_to_pcm" })
    }

    /**
     * The synced library is kept with its token per Core (sync-<coreId>.json): a new start sends the old token, the
     * Core answers only what changed, and the playlists are still there without a reset. A token without its state
     * (no file) is dropped, so that start makes a full sync instead of showing an empty library.
     */
    @Test fun k_syncedLibraryOutlivesARestart() = runBlocking {
        repo.runSync()
        val names = repo.library.value.playlists.values.mapNotNull { it.name }
        assertTrue(names.toString(), "Songs for walking" in names)
        assertTrue(repo.conn.value.signedIn)
        fun restart() = ArcRepository(secure, { net }, { settings.browse() }, { false }, File(dir, "files"), { settings.offlineMode })
        val again = restart()
        // The Cloud row follows the session's signed-in state, not whether an email is known.
        assertTrue(again.conn.value.signedIn)
        assertTrue("playlists from disk before any sync", again.library.value.playlists.values.any { it.name == "Songs for walking" })
        // Playlist folders (the TIDAL folder, a folder of the user's own with a playlist in it) and profile settings too.
        val lib0 = again.library.value
        assertEquals(setOf("root", "TIDAL", "Road trips"), lib0.playlistFolders.values.mapNotNull { it.name }.toSet())
        val road = lib0.playlistFolders.values.first { it.name == "Road trips" }
        assertEquals(listOf("Late night"), lib0.playlists.values.filter { it.parentId == road.playlistFolderId }.mapNotNull { it.name })
        assertTrue(lib0.settingsFor(again.profile)?.hasUsedListenLater == true)
        var resets = 0
        again.onSyncReset = { resets++ }
        again.resume(); again.runSync()
        assertEquals("the old token was answered with changes only", 0, resets)
        // The Playlists page is the "root" folder's content: its playlists and folders ("Late night" is in "Road trips").
        val top = again.playlistPage(null)
        assertTrue(top.rows.values.map { it.title }.containsAll(listOf("Songs for walking", "夜の作業用")))
        assertTrue("Late night" !in top.rows.values.map { it.title })
        assertEquals(listOf("Road trips", "TIDAL"), top.folders.map { it.title })
        // A state file from an older build (no schema number: say, before folders were kept) is dropped with its token.
        val core = again.session!!.state.coreId!!
        val file = File(File(dir, "files"), "sync-$core.json")
        val old = ArcJson.parseToJsonElement(file.readText()).jsonObject
        file.writeText(ArcJson.encodeToString(kotlinx.serialization.json.JsonObject.serializer(), kotlinx.serialization.json.JsonObject(old - "schema" - "sections")))
        val older = restart()
        assertEquals(null, older.session!!.syncStore.syncToken)
        assertTrue(older.library.value.playlists.isEmpty())
        var olderResets = 0
        older.onSyncReset = { olderResets++ }
        older.resume(); older.runSync()
        assertEquals(1, olderResets)
        assertEquals(setOf("root", "TIDAL", "Road trips"), older.library.value.playlistFolders.values.mapNotNull { it.name }.toSet())
        // The state file gone: its token is not sent again; a full sync (reset) brings the library back.
        assertTrue(File(File(dir, "files"), "sync-$core.json").delete())
        val third = restart()
        assertEquals(null, third.session!!.syncStore.syncToken)
        var thirdResets = 0
        third.onSyncReset = { thirdResets++ }
        third.resume(); third.runSync()
        assertEquals(1, thirdResets)
        assertTrue(third.library.value.playlists.values.any { it.name == "Songs for walking" })
    }

    /**
     * Browser rows are drawn from the objects, not the filter keys (the Core's track keys are [album title, album
     * artist, track title]: Loom once showed the album title on every track row). Tags, downloads and Classical only filter.
     */
    @Test fun l_browserRowsComeFromTheObjects() = runBlocking {
        val tracks = repo.browserPage("track")
        val ids = tracks.ids(codes.noa.arc.ui.model.BrowserPrefs.of("track", emptyMap())).take(30)
        val rows = repo.browserRows("track", ids).associateBy { it.id }
        val real = repo.tracks(ids).associateBy { it.trackId }
        assertEquals(ids.toSet(), rows.keys)
        assertTrue(ids.all { rows[it]!!.title == real[it]!!.title })
        assertTrue("filter keys start with the album title", ids.any { tracks.filterKeys[it]!!.first() != rows[it]!!.title })
        assertTrue(rows.values.all { it.track != null && it.subtitle.isNotEmpty() })
        // Albums: download-supported ids; rows carry the album card for the ⋯ sheet.
        val albums = repo.browserPage("album")
        assertTrue(albums.downloadable.isNotEmpty())
        val a = albums.ids(codes.noa.arc.ui.model.BrowserPrefs.of("album", emptyMap())).take(5)
        assertTrue(repo.browserRows("album", a).all { it.card != null })
        // The tag filter (requireTagIds) and the download filter (requireDownloadedIds).
        repo.createTag("Round 3 tag", codes.noa.arc.proto.TagItem("album", a[1]))
        val tag = repo.tags().first { it.name == "Round 3 tag" }.tagId
        assertEquals(listOf(a[1]), repo.browserPage("album", ArcRepository.BrowserFilter(tagIds = listOf(tag))).sorts.getValue("album_title"))
        assertEquals(listOf(a[2]), repo.browserPage("album", ArcRepository.BrowserFilter(downloadedIds = listOf(a[2]))).sorts.getValue("album_title"))
        // Composers: Classical only keeps the Core's is_classical ids; their rows come from /metadata.
        val composers = repo.browserPage("composer")
        val classical = composers.ids(codes.noa.arc.ui.model.BrowserPrefs.of("composer", emptyMap()))
        assertTrue(classical.isNotEmpty() && classical.toSet() == composers.classical)
        assertTrue(repo.browserRows("composer", classical).all { it.title.isNotEmpty() && '|' !in it.title })
    }

    /** Playlists ⋯ and Playlists header ⋯ through /sync: New folder..., New playlist..., Move, Rename, Copy, Remove from playlist, Delete. */
    @Test fun m_playlistFoldersAndMenus() = runBlocking {
        val log = File(dirPath(), "requests.log")
        val folder = repo.createPlaylistFolder("Mock folder", null)
        repo.runSync()
        assertEquals("Mock folder", repo.library.value.playlistFolders[folder]?.name)
        assertTrue(repo.playlistPage(null).folders.any { it.id == folder })
        val tracks = repo.browserPage("track").sorts.values.first().take(3)
        val pl = repo.createPlaylist("Folder list", tracks)
        repo.movePlaylist(pl, folder)
        assertTrue(repo.playlistPage(folder).rows.containsKey(pl))
        assertTrue(repo.playlistPage(null).rows.containsKey(pl).not())
        repo.renamePlaylist(pl, "Renamed list")
        assertEquals("Renamed list", repo.library.value.playlists[pl]?.name)
        val copy = repo.copyPlaylist(pl)!!
        repo.runSync()
        assertEquals("Renamed list Copy", repo.library.value.playlists[copy]?.name)
        assertEquals(3, repo.playlistTrackIds(copy).size)
        repo.removeFromPlaylist(pl, 0)
        assertEquals(tracks.drop(1), repo.playlistTrackIds(pl))
        repo.movePlaylistItem(pl, 0, 1)   // the drag handle
        assertEquals(tracks.drop(1).reversed(), repo.playlistTrackIds(pl))
        repo.deletePlaylist(copy)
        repo.runSync()
        assertTrue(copy !in repo.library.value.playlists)
        val sent = log.readLines().filter { it.startsWith("SYNC ") }.joinToString("\n")
        for (t in listOf("createPlaylistFolder", "\"oldParentId\"", "\"newName\": \"Renamed list\"", "deletePlaylist")) assertTrue(t, t in sent || t.replace(": ", ":") in sent)
    }

    /** Offline mode opens the pages it had (ARC keeps them); nothing reaches the mock, and a page never opened is offline. */
    @Test fun n_offlinePagesComeFromTheCache() = runBlocking {
        val log = File(dirPath(), "requests.log")
        val ids = repo.browserPage("album").sorts.getValue("album_title")
        val seen = ids[3]; val never = ids.last()
        assertNotNull(repo.album(seen))
        settings = settings.copy(offlineMode = true)
        try {
            val before = log.readText().length
            assertEquals(seen, repo.album(seen)?.album?.id)
            assertTrue(runCatching { repo.album(never) }.exceptionOrNull() is codes.noa.arc.proto.OfflineException)
            assertEquals("nothing reached the mock while offline", before, log.readText().length)
        } finally { settings = UserSettings() }
    }

    /** The composition page's All recordings menu goes to the Core as ARC sends it (ordering, ascending, requireIsComplete). */
    @Test fun o_compositionRecordingOptions() = runBlocking {
        val log = File(dirPath(), "requests.log")
        // The header as ARC shows it on a real Core (comp_page): the object's performanceCount, not the list's 154; 9:40 is 9 minutes.
        val gym = repo.composition("174:9:3217933")!!
        assertEquals(2, gym.recordings)
        assertEquals("Modern, 9 minutes", gym.periodLength)
        assertEquals("1888", gym.year)
        val cid = "174:9:236496"
        val c = repo.composition(cid, codes.noa.arc.ui.model.RecordingOptions(sort = "date", ascending = true, complete = true))!!
        assertTrue(c.performances.isNotEmpty())
        val line = log.readLines().last { it.startsWith("BROWSE /browse/composition/recordings") }
        assertTrue(line, "\"ordering\": \"date\"" in line && "\"ascending\": true" in line && "\"requireIsComplete\": true" in line)
        repo.composition(cid, codes.noa.arc.ui.model.RecordingOptions(albums = true, sort = "title"))
        assertTrue(log.readLines().last { it.startsWith("BROWSE /browse/composition/albums") }.contains("\"ordering\": \"title\""))
        // A Daily Mix page and today's Daily Picks.
        val mixId = repo.home().sections.filterIsInstance<codes.noa.arc.ui.model.HomeSection.DailyMixes>().first().mixes.first().id
        val mix = repo.mix(mixId)!!
        assertTrue(mix.title.endsWith(" Mix") && mix.tracks.isNotEmpty() && mix.featuring.startsWith("Featuring "))
        assertTrue(repo.dailyPicks()?.albums?.isNotEmpty() == true)
    }

    /** The album sheet: one value of each list keeps as many albums as its count says (the mock drops what the Core would). */
    @Test fun p_albumFocus() = runBlocking {
        val all = repo.focusInfo(codes.noa.arc.ui.model.FocusState())
        fun first(k: String) = all.sections.first { it.key == k }.rows.first()
        val base = codes.noa.arc.ui.model.FocusState()
        for ((row, state) in listOf(first("genres").let { it to base.copy(genres = setOf(it.value)) }, first("performers").let { it to base.copy(performers = setOf(it.value)) },
            first("albumType").let { it to base.copy(types = setOf(it.value)) }, first("storageLocations").let { it to base.copy(locations = setOf(it.value)) })) {
            assertTrue(row.label, row.count < all.total)
            assertEquals(row.label, row.count, repo.focusInfo(state).total)
        }
        assertTrue(repo.focusInfo(base.copy(fromYear = 2020, toYear = 2021)).total < all.total)
        assertTrue(repo.focusInfo(base.copy(mostPlayed = 100)).total < all.total)
    }

    /** Focus of the Tracks browser (`/focus/trackbrowser`): histograms, and sample rates go out as integers. */
    @Test fun p_tracksFocus() = runBlocking {
        val all = repo.focusInfo("track", codes.noa.arc.ui.model.GenericFocus("track"))
        assertTrue(all.total > 0)
        assertTrue(all.sections.map { it.key }.containsAll(listOf("allGenres", "performers", "sampleRate")))
        val rate = all.sections.first { it.key == "sampleRate" }.rows.first()
        val f = codes.noa.arc.ui.model.GenericFocus("track").toggle("sampleRate", rate.value)
        assertEquals(rate.count, repo.focusInfo("track", f).total)
        assertEquals(rate.count, repo.browserPage("track", ArcRepository.BrowserFilter(focus = f.criteria())).sorts.values.first().size)
    }

    /** TIDAL (Search > Services > TIDAL): the landing page and each section's MORE (`POST /tidal/<kind>/<category>`). */
    @Test fun q_tidalLandingAndMore() = runBlocking {
        val t = repo.tidalLanding()
        assertEquals(5, t.sections.size)
        for (s in t.sections) {
            val l = repo.tidalList(s.kind, s.category!!, s.title, 0, 50)
            assertTrue(s.title, l.mixes.size + l.tracks.size + l.albums.size + l.playlists.size > 0)
        }
        assertEquals(t.sections.first { it.kind == "tracks" }.tracks.map { it.id }, repo.tidalList("tracks", "recommendedNewTracks", "").tracks.map { it.id }.take(5))
        assertTrue("an unknown category is a 404", runCatching { repo.tidalList("albums", "planets", "") }.isFailure)
        // Every tab's MORE answers; a genre tile opens its page, whose MORE goes to /tidal/genre/<kind>/<path>; a mood tile its page.
        for (s in t.tabs.flatMap { it.sections }.filter { it.category != null }) {
            val l = repo.tidalList(s.kind, s.category!!, s.title)
            assertTrue(s.title, l.mixes.size + l.tracks.size + l.albums.size + l.playlists.size > 0)
        }
        val blues = t.tabs[1].sections.first { it.kind == "genres" }.links.first()
        val g = repo.tidalSubPage(blues, true)
        assertEquals(listOf("New playlists", "New albums", "New tracks"), g.sections.map { it.title })
        assertTrue(repo.tidalList("albums", "genre", "New albums", genrePath = blues.path).albums.isNotEmpty())
        assertTrue(File(dirPath(), "requests.log").readLines().any { it.startsWith("TIDALGENRE /tidal/genre/albums/Blues") })
        assertTrue(repo.tidalSubPage(t.tabs[1].sections.first { it.kind == "moods" }.links.first(), false).sections.single().playlists.isNotEmpty())
    }

    /** The Search tab's RECENT against a /sync with duplicate searches: newest first, each text once, ten kept, three on the tab. */
    @Test fun r_recentSearchesDedupe() = runBlocking {
        for (q in listOf("Harbor FM", "Glass Parade", "Harbor FM", "zzzqqxx", "zzzqqxx", "GO GO ENGINE", "Marlow", "Marlow", "Marlow")) repo.recordSearch(q)
        val all = repo.recentSearches().map { it.label }
        // Ten at most (the focused field lists them all); the Search tab shows the first three.
        assertTrue(all.size <= codes.noa.arc.proto.SyncState.RECENT_SEARCHES && all.size == all.distinct().size)
        val shown = all.take(codes.noa.arc.proto.SyncState.RECENT_SEARCHES_TAB)
        assertEquals(listOf("Marlow", "GO GO ENGINE", "zzzqqxx"), shown)
        // Removing one shows the next older search in its place.
        val first = repo.recentSearches().first()
        repo.deleteRecent(first.recentId)
        val after = repo.recentSearches().map { it.label }
        assertEquals(3, after.take(codes.noa.arc.proto.SyncState.RECENT_SEARCHES_TAB).size)
        assertTrue(repo.library.value.searches(repo.profile).size > 3)
    }

    /** Home at start: the last Home and Recent Activity come back from the page cache, the same as read, with no request. */
    @Test fun s_cachedHomeAtStart() = runBlocking {
        val log = File(dirPath(), "requests.log")
        val fresh = repo.home(true)
        val recent = repo.recentActivity()
        val before = log.readText().length
        assertEquals(fresh, repo.cachedHome(true))
        val cached = repo.cachedRecentActivity()
        assertEquals(recent.played, cached?.played)
        assertEquals(recent.added, cached?.added)
        assertEquals("nothing reached the mock for the cached Home", before, log.readText().length)
    }

    /**
     * A restored queue (relaunch) waits for play: shuffle, repeat, adding and seeking change it and its stored copy,
     * and nothing goes to the Core (no /playback/info, no next-track resolve) until play.
     */
    @Test fun t_restoredQueueWaitsForPlay() = runBlocking {
        val ctx = ApplicationProvider.getApplicationContext<Context>()
        val log = File(dirPath(), "requests.log")
        val ids = repo.browserPage("track").sorts.values.first().take(6)
        val tracks = repo.trackItems(ids)
        assertTrue(tracks.size == 6)
        val st = repo.session!!.state
        val shuffled = listOf(tracks[0], tracks[1], tracks[4], tracks[2], tracks[5], tracks[3])
        val q = codes.noa.arc.player.QueueSnapshot.of(shuffled, 1, tracks, shuffle = true, coreId = st.coreId, profileId = st.profileId)
        val hub = codes.noa.arc.player.PlayerHub(ctx, repo, codes.noa.arc.player.RoutingCallFactory({ repo.http }, { listOfNotNull(repo.endpoint) })) { settings }
        // Another profile's queue is not restored.
        val other = codes.noa.arc.player.PlayerHub(ctx, repo, codes.noa.arc.player.RoutingCallFactory({ repo.http }, { listOfNotNull(repo.endpoint) })) { settings }
        other.restore(q.copy(profileId = "someone-else") to codes.noa.arc.player.StoredPosition())
        assertTrue(other.state.value.queue.isEmpty())
        val before = log.readText().length
        hub.restore(q to codes.noa.arc.player.StoredPosition(61_000, 200_000, 2))
        assertTrue(hub.dormant)
        var s = hub.state.value
        assertEquals(shuffled.map { it.id }, s.queue.map { it.id })
        assertEquals(1, s.index); assertTrue(s.shuffle); assertEquals(codes.noa.arc.player.RepeatMode.One, s.repeat)
        assertEquals(61_000L, s.positionMs); assertFalse(s.isPlaying)
        hub.setShuffle(false)
        assertEquals(tracks.map { it.id }, hub.state.value.queue.map { it.id })   // the original order is back
        hub.cycleRepeat()
        hub.addToQueue(tracks[2])
        hub.seekTo(5_000)
        hub.tick()
        s = hub.state.value
        assertEquals(5_000L, s.positionMs)
        assertEquals(codes.noa.arc.player.RepeatMode.Off, s.repeat)
        assertTrue(hub.dormant)
        org.robolectric.Shadows.shadowOf(android.os.Looper.getMainLooper()).idle()
        assertEquals("nothing reached the mock before play", before, log.readText().length)
        hub.clearAll()
        assertFalse(hub.dormant)
    }

    /**
     * No network when play is pressed, then a server that doesn't give the stream: the queue and the place stay, and each
     * play tries again from there.
     */
    /** As ARC, the track's flags say whether to ask: one without lyrics has none, without a question the Core may answer with an error. */
    @Test fun u_lyricsOnlyWhereTheTrackHasThem() = runBlocking {
        val tracks = Fixtures.album.tracks
        val with = tracks.first { it.hasLyrics && it.hasLrc }; val without = tracks.first { !it.hasLyrics && !it.hasLrc }
        val l = repo.lyrics(with)!!
        assertTrue(l.text!!.contains("first line") && l.lines.isNotEmpty())
        assertNull(repo.lyrics(without))
        val log = File(dirPath(), "requests.log").readText()
        assertTrue("/tracks/${with.id}/lyrics" in log)
        assertFalse("/tracks/${without.id}/l" in log)
    }

    @Test fun u_playGoesOnAfterAnError() {
        val ctx = ApplicationProvider.getApplicationContext<Context>()
        // No media session here: Robolectric has no service to bind the hub's controller to.
        org.robolectric.Shadows.shadowOf(ctx as android.app.Application).declareComponentUnbindable(android.content.ComponentName(ctx, codes.noa.arc.player.PlaybackService::class.java))
        val track = runBlocking { repo.trackItems(repo.browserPage("track").sorts.values.first().take(2)) }
            .mapIndexed { i, t -> t.copy(id = if (i == 0) "50:9:1" else t.id, playbackTrackId = null, lengthSec = 12.0) }
        val st = repo.session!!.state
        val hub = codes.noa.arc.player.PlayerHub(ctx, repo, codes.noa.arc.player.RoutingCallFactory({ repo.http }, { listOfNotNull(repo.endpoint) }), streamRetries = 0) { settings }
        fun until(what: String, ok: () -> Boolean) {
            val end = System.nanoTime() + 20_000_000_000
            while (!ok()) {
                check(System.nanoTime() < end) { "$what: ${hub.state.value}" }
                org.robolectric.Shadows.shadowOf(android.os.Looper.getMainLooper()).idleFor(java.time.Duration.ofMillis(10)); Thread.sleep(5)
            }
        }
        val base = java.net.URL(repo.endpoint!!).let { "https://${it.host}:${it.port}" }
        fun hook(name: String) = PlaybackSmokeTest.hook(base, name)
        hub.restore(codes.noa.arc.player.QueueSnapshot.of(track, 0, track, shuffle = false, coreId = st.coreId, profileId = st.profileId)
            to codes.noa.arc.player.StoredPosition(8_000, 12_000, 0))
        try {
            for (failure in listOf("offline", "media-offline")) {
                hook(failure)
                // It wakes up and goes dormant again. An error that is there at once ends the second part before toggle() returns.
                val seen = mutableListOf<Boolean>()
                hub.onDormantChanged = { seen += hub.dormant }
                hub.toggle()
                until(failure) { seen.size >= 2 }
                hub.onDormantChanged = {}
                assertEquals(failure, listOf(false, true), seen)
                val s = hub.state.value
                assertEquals(failure, 8_000L, s.positionMs); assertEquals(0, s.index); assertEquals(2, s.queue.size)
                assertTrue("$failure: ${s.error}", !s.error.isNullOrEmpty()); assertFalse(s.buffering)
            }
            hook("online")
            hub.toggle()
            until("plays") { hub.state.value.isPlaying }
            assertEquals(null, hub.state.value.error)
            assertTrue("goes on where it was: ${hub.player.currentPosition}", hub.player.currentPosition >= 8_000)
        } finally { hook("online"); hub.clearAll(); hub.player.release() }
    }
}

/** MuseFmt through the shared package (the test sees the same class the sink uses). */
object MuseFmtCheck { val F32 = codes.noa.arc.muse.jni.MuseFmt.F32 }
