package codes.noa.arc.data

import android.content.Context
import android.net.ConnectivityManager
import android.net.NetworkCapabilities
import android.os.BatteryManager
import android.os.StatFs
import androidx.work.Constraints
import androidx.work.CoroutineWorker
import androidx.work.ExistingPeriodicWorkPolicy
import androidx.work.ExistingWorkPolicy
import androidx.work.NetworkType
import androidx.work.OneTimeWorkRequestBuilder
import androidx.work.PeriodicWorkRequestBuilder
import androidx.work.WorkManager
import androidx.work.WorkerParameters
import codes.noa.arc.ArcApp
import codes.noa.arc.proto.DownloadApi
import codes.noa.arc.proto.Downloads
import codes.noa.arc.proto.DownloadsState
import codes.noa.arc.proto.Quality
import codes.noa.arc.proto.SmartDownloads
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.launch
import kotlinx.serialization.json.put
import java.io.File
import java.util.concurrent.TimeUnit

/** Storage line of Settings > DOWNLOADS (16.6): "Internal Storage | Used · x | Roon · y | Free · z". */
data class StorageLine(val total: Long, val free: Long, val roon: Long) { val used: Long get() = (total - free - roon).coerceAtLeast(0) }

/** What the Downloads page and the menus show. */
data class DownloadsUi(
    val state: DownloadsState = DownloadsState(),
    /** `noWifiConnectivity`, `outOfStorage`, `active`, `operational` (16.6 manager states). */
    val manager: String = "operational",
    val progress: Map<String, Long> = emptyMap(),
)

/**
 * Downloads on the device (docs/arc-protocol.md 16, 17): the store and queue ([Downloads], `files/downloads`), run in the
 * background by WorkManager (Wi-Fi only when set, the network constraint waits instead of the app polling), the
 * `downloadCompleted`/`downloadRemoved` mutations into the sync queue, and Smart Downloads as a periodic job (ARC's
 * 15 min interval, WorkManager's minimum) with the storage and battery rules.
 */
class DownloadCenter(private val ctx: Context, private val repo: ArcRepository, private val settings: () -> UserSettings, private val scope: CoroutineScope,
                     /** The signed-in Core and Roon user (`AuthState.coreId`, `userId`); null when signed out. */
                     private val account: () -> Pair<String, String>? = { repo.session?.state?.let { s -> s.coreId?.let { c -> s.userId?.let { u -> c to u } } } }) {
    /** `files/downloads`: one folder per Core and user below it (doc 23), as arcd keeps `downloads/<coreId>-<userId>`. */
    val root = File(ctx.filesDir, "downloads")
    private var current: Pair<String?, Downloads>? = null
    private val _ui = MutableStateFlow(DownloadsUi())
    val ui: StateFlow<DownloadsUi> = _ui.asStateFlow()

    init { instance = this }

    /**
     * The downloads of the signed-in Core and user. Downloads are tied to one Core and one Roon user (16.4): signing in
     * to another one shows that one's downloads (none at first) and leaves these on disk; signing in here again brings
     * them back. Offline, only the current one's are listed and played. Signed out: an empty store.
     */
    val store: Downloads get() = synchronized(this) {
        val key = account()?.let { (c, u) -> folderName(c, u) }
        current?.takeIf { it.first == key }?.second ?: open(key).also { current = key to it }
    }

    /** Follows a sign-in, sign-out or Core switch: the page and offline lists show the now current store. */
    fun accountChanged() { store }

    /** The store's own folder (covers, pages and media of this Core and user). */
    val dir: File get() = store.dir

    private fun open(key: String?): Downloads {
        val d = File(root, key ?: SIGNED_OUT)
        if (key != null) adoptFlatLayout(d)
        lateinit var st: Downloads
        st = Downloads(d, { repo.session?.takeIf { !settings().offlineMode && account()?.let { (c, u) -> folderName(c, u) } == key }?.let { DownloadApi(it) } },
            { m ->
                // Only into this Core's sync queue: a store whose Core/user is no longer signed in keeps its completions for later.
                if (key == null || account()?.let { (c, u) -> folderName(c, u) } != key) false
                else { repo.enqueueMutation(m); scope.launch { repo.runSync() }; true }
            }, { repo.profile })
        // A quality change made while another Core/user was signed in applies here too (no kick: the Ready run starts it).
        st.changeQuality(settings().downloadQuality)
        st.listener = { s -> if (current?.second === st) _ui.update { it.copy(state = s) } }
        _ui.update { DownloadsUi(st.state) }
        return st
    }

    /**
     * Downloads from before the per-Core folders (`files/downloads/downloads.json` and its files) belong to the first
     * Core and user signed in after the update: they move into its folder, nothing is deleted.
     */
    private fun adoptFlatLayout(into: File) {
        if (!File(root, "downloads.json").exists()) return
        into.mkdirs()
        root.listFiles().orEmpty().filter { it.isFile || it.name == "pages" || it.name == "covers" }.forEach { f ->
            val t = File(into, f.name)
            if (!t.exists()) f.renameTo(t)
        }
    }

    fun storage(): StorageLine { val st0 = store; return runCatching { val st = StatFs(st0.dir.path); StorageLine(st.totalBytes, st.availableBytes, st0.bytes()) }.getOrDefault(StorageLine(0, 0, st0.bytes())) }

    fun onWifi(): Boolean {
        val cm = ctx.getSystemService(ConnectivityManager::class.java) ?: return false
        val caps = cm.getNetworkCapabilities(cm.activeNetwork) ?: return false
        return caps.hasCapability(NetworkCapabilities.NET_CAPABILITY_NOT_METERED) || caps.hasTransport(NetworkCapabilities.TRANSPORT_WIFI) ||
            caps.hasTransport(NetworkCapabilities.TRANSPORT_ETHERNET)
    }

    /**
     * Download an album or playlist (16.4): the item is queued, its page cached for offline use, and the worker runs.
     * [anyNetwork]: "Download anyway" after the "You're not on WiFi" prompt [impl: that run may use mobile data].
     */
    fun download(kind: String, id: String, title: String, subtitle: String, image: String?, anyNetwork: Boolean = false, context: String = "manual") {
        val st = store
        st.enqueue(kind, id, settings().downloadQuality, context, title, subtitle, image)
        image?.let { saveCover(st.dir, it) }
        scope.launch { runCatching { repo.page(if (kind == "album") "/pages/album" else "/pages/playlist") {
            if (kind == "album") put("albumId", id) else put("playlistId", id) }.let { st.savePage(kind, id, it.fragments) } } }
        kick(anyNetwork)
    }

    /** The cover kept with a download (16.4 step 2), so pages and rows show it offline. */
    fun coverFile(uri: String?): File? = uri?.let { File(dir, "covers/" + java.security.MessageDigest.getInstance("SHA-1").digest(it.toByteArray()).joinToString("") { b -> "%02x".format(b) } + ".jpg") }
        ?.takeIf { it.exists() }

    private fun saveCover(dir: File, uri: String) {
        val f = File(dir, "covers/" + java.security.MessageDigest.getInstance("SHA-1").digest(uri.toByteArray()).joinToString("") { b -> "%02x".format(b) } + ".jpg")
        if (f.exists()) return
        scope.launch(kotlinx.coroutines.Dispatchers.IO) {
            runCatching {
                val url = repo.imageEndpoint?.let { codes.noa.arc.proto.CoreClient.expandImage(it, uri, 600) } ?: return@runCatching
                f.parentFile?.mkdirs()
                val client = repo.http?.core ?: return@runCatching
                client.newCall(okhttp3.Request.Builder().url(url).build()).execute().use { r -> if (r.isSuccessful) f.outputStream().use { o -> r.body.byteStream().copyTo(o) } }
            }
        }
    }

    fun remove(kind: String, id: String, reason: String = "manual") { store.remove(kind, id, reason) }
    fun removeAll() { WorkManager.getInstance(ctx).cancelUniqueWork(WORK); store.removeAll("manual") }
    fun keep(kind: String, id: String) { store.enqueue(kind, id, settings().downloadQuality, "manual") }
    fun retryFailed() { store.retryFailed(); kick() }

    /**
     * The Download quality changed (16.6 `change_quality`): every download is fetched again at [q] (shown as converting,
     * the old files play until replaced), then the run starts or goes on.
     */
    fun changeQuality(q: Quality) { if (store.changeQuality(q)) kick() }

    /** Starts (or keeps) the background run; the network constraint follows "Download on Wi-Fi only". */
    fun kick(anyNetwork: Boolean = false, replace: Boolean = anyNetwork) {
        store.resendUnsent()
        if (!store.hasWork() || settings().offlineMode) return
        val wifiOnly = settings().downloadWifiOnly && !anyNetwork
        _ui.update { it.copy(manager = if (wifiOnly && !onWifi()) "noWifiConnectivity" else "active") }
        val req = OneTimeWorkRequestBuilder<DownloadWorker>()
            .setConstraints(Constraints.Builder().setRequiredNetworkType(if (wifiOnly) NetworkType.UNMETERED else NetworkType.CONNECTED)
                .setRequiresStorageNotLow(true).build())
            .build()
        // A waiting run is replaced when the network rule changed ("Download anyway", the Wi-Fi switch); a running one is kept.
        WorkManager.getInstance(ctx).enqueueUniqueWork(WORK, if (replace) ExistingWorkPolicy.REPLACE else ExistingWorkPolicy.KEEP, req)
    }

    /** Runs the queue (from the worker). Out of storage below the buffer stops it ("Downloads stopped, insufficient space"). */
    suspend fun run(stopped: () -> Boolean): Boolean {
        val wifiOnly = settings().downloadWifiOnly
        // The run keeps the store it started with: after a switch to another Core/user it stops instead of writing there.
        val mine = store
        val ok = mine.runQueue(proceed = {
            val st = storage()
            when {
                stopped() || settings().offlineMode || store !== mine -> false
                st.free in 1 until SmartDownloads.buffer() -> { _ui.update { it.copy(manager = "outOfStorage") }; false }
                else -> true
            }
        }, progress = { t, n -> _ui.update { it.copy(progress = it.progress + (t to n)) } })
        _ui.update { it.copy(manager = if (ok) "operational" else if (wifiOnly && !onWifi()) "noWifiConnectivity" else it.manager, progress = emptyMap()) }
        // Switched away mid-run: this run is done; the new Core's queue gets its own run.
        if (store !== mine) { kick(); return true }
        return ok
    }

    // ---- Smart Downloads (17) ----

    data class SmartUi(val free: Long = 0, val smartBytes: Long = 0, val bytesPerSecond: Map<String, Double> = emptyMap(), val lastResult: String? = null)
    private val _smart = MutableStateFlow(SmartUi())
    val smart: StateFlow<SmartUi> = _smart.asStateFlow()

    fun refreshSmartInfo() {
        val st = storage()
        _smart.value = _smart.value.copy(free = st.free, smartBytes = store.bytes("smart"))
        if (settings().offlineMode) return
        scope.launch { runCatching { repo.session?.let { DownloadApi(it).bytesPerSecond() } }.getOrNull()?.let { _smart.value = _smart.value.copy(bytesPerSecond = it) } }
    }

    /** Periodic Smart Downloads requests while enabled (WorkManager, Wi-Fi and battery-not-low constraints). */
    fun scheduleSmart() {
        val wm = WorkManager.getInstance(ctx)
        if (!settings().smartDownloads) { wm.cancelUniqueWork(SMART_WORK); return }
        val req = PeriodicWorkRequestBuilder<SmartDownloadWorker>(15, TimeUnit.MINUTES)
            .setConstraints(Constraints.Builder().setRequiredNetworkType(NetworkType.UNMETERED).setRequiresBatteryNotLow(true).build()).build()
        wm.enqueueUniquePeriodicWork(SMART_WORK, ExistingPeriodicWorkPolicy.UPDATE, req)
    }

    /** One Smart Downloads update (17.4): budget and storage rules, `POST /download/smart`, then download / remove. */
    suspend fun smartUpdate(background: Boolean): String {
        val s = settings()
        if (!s.smartDownloads) return "notEnabled"
        if (s.offlineMode) return "prohibitedByEnvironmentRules"
        val profile = repo.profile ?: return "profileNotSelected"
        val session = repo.session ?: return "notInitialized"
        val st = storage()
        val store = this.store
        val bm = ctx.getSystemService(BatteryManager::class.java)
        val battery = (bm?.getIntProperty(BatteryManager.BATTERY_PROPERTY_CAPACITY) ?: 100) / 100.0
        if (!SmartDownloads.allowed(onWifi(), false, store.hasManualWork(), background, bm?.isCharging == true, battery)) return "prohibitedByEnvironmentRules"
        if (!SmartDownloads.canRun(st.free)) return "prohibitedByEnvironmentRules"
        val api = DownloadApi(session)
        val avail = SmartDownloads.available(s.smartBudget, st.free, store.bytes("smart"))
        var r = api.smart(profile, session.syncStore.syncToken, s.downloadQuality, avail)
        if (r.status == "unknownToken") { repo.runSync(); r = api.smart(profile, session.syncStore.syncToken, s.downloadQuality, avail) }
        if (r.status != null) return "generalFailure"
        val down = r.download.orEmpty(); val rem = r.remove.orEmpty()
        // Over budget (negative available): the Core's removals are a budget reduction, else content rotation (doc 22).
        rem.forEach { store.remove(it.objectType, it.objectId, if (avail < 0) "storage_budget_reduction" else "content_rotation") }
        down.forEach { d ->
            if (store.item(d.objectType, d.objectId) != null) return@forEach
            val a = runCatching { if (d.objectType == "album") repo.metadataAlbums(listOf(d.objectId)).firstOrNull() else null }.getOrNull()
            val pl = if (d.objectType == "playlist") repo.library.value.playlists[d.objectId] else null
            store.enqueue(d.objectType, d.objectId, s.downloadQuality, "smart", a?.title ?: pl?.name ?: "", a?.albumArtist ?: "", a?.imageUri ?: pl?.image)
        }
        kick()
        val res = if (down.isEmpty() && rem.isEmpty()) "noUpdatesExist" else "updatesReceived"
        _smart.value = _smart.value.copy(lastResult = res)
        return res
    }

    /** "Turn off Smart Downloads": every smart download goes (manual and kept ones stay, 17.4). */
    fun turnOffSmart() {
        store.state.items.filter { it.context == "smart" }.forEach { store.remove(it.objectType, it.objectId, "storage_budget_reduction") }
    }

    companion object {
        const val WORK = "arc-downloads"; const val SMART_WORK = "arc-smart-downloads"
        private const val SIGNED_OUT = "signed-out"
        /** `<coreId>-<userId>`, file-name safe. */
        fun folderName(coreId: String, userId: String) = (coreId + "-" + userId).replace(Regex("[^A-Za-z0-9._-]"), "_")
        /** The app's one center, for the workers (WorkManager builds them by class name). */
        @Volatile var instance: DownloadCenter? = null
    }
}

private const val CHANNEL = "downloads"

/** The notification a long download run shows (a foreground worker keeps going past WorkManager's 10 min limit). */
private fun foregroundInfo(ctx: Context, text: String): androidx.work.ForegroundInfo {
    val nm = ctx.getSystemService(android.app.NotificationManager::class.java)
    nm?.createNotificationChannel(android.app.NotificationChannel(CHANNEL, "Downloads", android.app.NotificationManager.IMPORTANCE_LOW))
    val n = androidx.core.app.NotificationCompat.Builder(ctx, CHANNEL).setSmallIcon(android.R.drawable.stat_sys_download)
        .setContentTitle("Downloading").setContentText(text).setOngoing(true).setSilent(true).build()
    return if (android.os.Build.VERSION.SDK_INT >= 29) androidx.work.ForegroundInfo(7301, n, android.content.pm.ServiceInfo.FOREGROUND_SERVICE_TYPE_DATA_SYNC)
        else androidx.work.ForegroundInfo(7301, n)
}

/** The background download run (WorkManager): retried with backoff while tracks fail retriably. */
class DownloadWorker(ctx: Context, params: WorkerParameters) : CoroutineWorker(ctx, params) {
    private fun center(): DownloadCenter? = DownloadCenter.instance ?: (applicationContext as? ArcApp)?.graph?.downloads

    override suspend fun getForegroundInfo() = foregroundInfo(applicationContext, center()?.store?.state?.items?.firstOrNull { it.status != "completed" }?.title ?: "Downloads")

    override suspend fun doWork(): Result {
        val c = center() ?: return Result.failure()
        runCatching { setForeground(getForegroundInfo()) }
        val done = c.run(stopped = { isStopped })
        return if (done || isStopped) Result.success() else Result.retry()
    }
}

/** Periodic Smart Downloads request (17.4). */
class SmartDownloadWorker(ctx: Context, params: WorkerParameters) : CoroutineWorker(ctx, params) {
    override suspend fun doWork(): Result {
        val c = DownloadCenter.instance ?: (applicationContext as? ArcApp)?.graph?.downloads ?: return Result.failure()
        runCatching { c.smartUpdate(background = true) }
        return Result.success()
    }
}
