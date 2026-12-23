package codes.noa.arc

import android.app.Application
import android.content.Context
import codes.noa.arc.data.ArcRepository
import codes.noa.arc.data.SecureStore
import codes.noa.arc.data.SettingsStore
import codes.noa.arc.data.UserSettings
import codes.noa.arc.player.PlayerHub
import codes.noa.arc.player.RoutingCallFactory
import codes.noa.arc.player.usb.UsbDacManager
import codes.noa.arc.player.usb.VolumeTable
import coil3.ImageLoader
import coil3.PlatformContext
import coil3.SingletonImageLoader
import coil3.network.okhttp.OkHttpNetworkFetcherFactory
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.flow.SharingStarted
import kotlinx.coroutines.flow.distinctUntilChanged
import kotlinx.coroutines.flow.map
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.flow.drop
import kotlinx.coroutines.launch
import kotlinx.coroutines.flow.stateIn

/** Hand-wired object graph: one of each, created on first use. */
class AppGraph(ctx: Context) {
    private val app = ctx.applicationContext
    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.Default)
    val secure: SecureStore by lazy { SecureStore.open(app) }
    val settings = SettingsStore(app)
    // Seeded with the stored settings before anything reads them, so offline mode holds from the first call (18.1).
    private val currentSettings by lazy { settings.flow.stateIn(scope, SharingStarted.Eagerly, kotlinx.coroutines.runBlocking { settings.flow.first() }) }
    fun currentSettingsValue(): UserSettings = currentSettings.value
    /** What the repository sends, too: a screen that reloads for a new setting asks the Core with that setting. */
    val settingsNow: kotlinx.coroutines.flow.StateFlow<UserSettings> get() = currentSettings
    val repo: ArcRepository by lazy {
        ArcRepository(secure, { if (BuildConfig.DEBUG) secure.netOverride else null }, { currentSettings.value.browse() }, { currentSettings.value.earlyAccessApk },
            app.filesDir, { currentSettings.value.offlineMode }).also { r -> r.onSyncReset = { downloads.store.resendCompletions() } }
    }
    val routing by lazy {
        RoutingCallFactory({ repo.http }, {
            val s = repo.session?.state
            listOfNotNull(repo.endpoint) + (s?.core?.candidateEndpoints() ?: emptyList())
        })
    }
    /** "Bit-perfect output" on the built-in DAC (docs/arc-bitperfect.md). */
    val direct: codes.noa.arc.player.direct.BuiltinOutput by lazy {
        codes.noa.arc.player.direct.BuiltinOutput().also { d -> d.setEnabled(currentSettings.value.bitPerfect); scope.launch { currentSettings.map { it.bitPerfect }.distinctUntilChanged().collect { d.setEnabled(it) } } }
    }

    /** The USB DAC driver (docs/arc-usb.md), on while "Enable USB Driver" is. */
    val usb: UsbDacManager by lazy {
        UsbDacManager(app, object : VolumeTable {
            override fun get(device: String) = currentSettings.value.usbVolumes[device] ?: VolumeTable.DEFAULT_LEVEL
            override fun put(device: String, level: Float) {
                scope.launch { settings.update({ it.copy(usbVolumes = it.usbVolumes + (device to level)) }, currentSettings.value) }
            }
        }).also { m -> scope.launch(Dispatchers.Main) { currentSettings.map { it.usbDriver }.distinctUntilChanged().collect { m.setEnabled(it) } } }
    }
    /** MUSE: presets per output, the settings the sink plans with, cloud sync, OPRA (docs/arc-protocol.md 19). */
    val muse: codes.noa.arc.player.muse.MuseEngine by lazy {
        codes.noa.arc.player.muse.MuseEngine(app, repo, scope, { currentSettings.value.dsdStrategy }, { currentSettings.value.offlineMode }).also { m ->
            scope.launch(Dispatchers.Main) { m.watch(app.getSystemService(android.media.AudioManager::class.java), usb.state, direct::setRoute) }
        }
    }
    /** Downloads, Smart Downloads, WorkManager (docs/arc-protocol.md 16, 17). */
    val downloads: codes.noa.arc.data.DownloadCenter by lazy { codes.noa.arc.data.DownloadCenter(app, repo, { currentSettings.value }, scope) }
    /**
     * What follows the connection and settings: at Ready (and when offline mode ends) the queued mutations and MUSE preset
     * changes go out, the cloud presets come in, downloads restart and Smart Downloads is scheduled (18.3). Event driven.
     */
    fun start() {
        scope.launch {
            kotlinx.coroutines.flow.combine(repo.conn.map { it.phase == codes.noa.arc.data.Phase.Ready }.distinctUntilChanged(),
                currentSettings.map { it.offlineMode }.distinctUntilChanged()) { ready, off -> ready && !off }.distinctUntilChanged().collect { up ->
                if (!up) return@collect
                repo.resume()   // connects (or brings up the lockout) and syncs
                runCatching { muse.syncNow() }
                downloads.kick(); downloads.scheduleSmart()
            }
        }
        // A change of the switch only: the start's schedule is the Ready run's above (both ran at every start).
        scope.launch { currentSettings.map { it.smartDownloads }.distinctUntilChanged().drop(1).collect { downloads.scheduleSmart() } }
        // Only a change of the switch replaces a waiting job (the first value is the start, which must not restart a running one).
        scope.launch { currentSettings.map { it.downloadWifiOnly }.distinctUntilChanged().drop(1).collect { downloads.kick(replace = true) } }
        // Downloads belong to one Core and user: the store (and the Downloads page) follow every sign-in, sign-out and switch.
        scope.launch { repo.conn.map { it.phase to it.coreName }.distinctUntilChanged().collect { downloads.accountChanged() } }
        // Download quality: existing downloads are fetched again at the new one (16.6 change_quality, doc 22/23).
        scope.launch { currentSettings.map { it.downloadQuality }.distinctUntilChanged().collect { downloads.changeQuality(it) } }
        // Another profile picked while signed in: its presets. The first profile of a run (start, sign-in) is the Ready
        // run's above, which syncs MUSE already (both ran at every start).
        scope.launch {
            var last: String? = null
            repo.conn.map { it.profileName }.distinctUntilChanged().collect { p -> val prev = last; last = p; if (prev != null && p != null) runCatching { muse.syncNow() } }
        }
    }

    /** The queue stored last run (read once, off the main thread by [warm]). */
    private val savedQueue by lazy { codes.noa.arc.player.QueueStore.read(app.filesDir) }
    val player: PlayerHub by lazy { PlayerHub(app, repo, routing, usb, muse, { downloads.store }, direct) { currentSettings.value }.also { it.restore(savedQueue) } }

    /** Home and Recent Activity as last read (page cache), shown at once at start while they load again. Taken once. */
    private val homeSeed by lazy { repo.cachedHome(currentSettings.value.showListenLater) }
    private val recentSeed by lazy { repo.cachedRecentActivity() }
    @Volatile private var seedsTaken = false
    fun takeHomeSeed(): Pair<codes.noa.arc.ui.model.HomeData?, codes.noa.arc.ui.model.HomeSection.RecentActivity?> =
        if (seedsTaken) null to null else { seedsTaken = true; homeSeed to recentSeed }

    /**
     * Builds what the first frame needs off the main thread, started from [ArcApp.onCreate] so it runs while the
     * activity and Compose start: the settings (DataStore) and the stored queue on one thread; the Keystore-backed
     * secure store, the repository (with the synced library from disk), the player with its restored queue and the
     * cached Home on another. The main thread then finds them built, or waits only for the rest of one.
     */
    fun warm() {
        Thread({ android.os.Trace.beginSection("arc.warm.settings"); currentSettingsValue(); savedQueue; android.os.Trace.endSection() }, "arc-warm-settings").start()
        Thread({
            android.os.Trace.beginSection("arc.warm.repo"); repo; android.os.Trace.endSection()
            android.os.Trace.beginSection("arc.warm.player"); player; android.os.Trace.endSection()
            android.os.Trace.beginSection("arc.warm.home"); homeSeed; recentSeed; android.os.Trace.endSection()
            android.os.Trace.beginSection("arc.warm.rest"); muse; downloads; usb; android.os.Trace.endSection()
        }, "arc-warm").start()
    }
}

class ArcApp : Application(), SingletonImageLoader.Factory {
    val graph by lazy { AppGraph(this).also { it.start() } }

    override fun onCreate() {
        super.onCreate()
        graph.warm()
    }

    /** Images: Core hosts go through the pinned client, everything else through the public one. */
    override fun newImageLoader(context: PlatformContext): ImageLoader =
        ImageLoader.Builder(context).components { add(OkHttpNetworkFetcherFactory(callFactory = { graph.routing })) }.build()
}
