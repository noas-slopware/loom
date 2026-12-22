package codes.noa.arc.player.muse

import android.content.Context
import android.media.AudioDeviceCallback
import android.media.AudioDeviceInfo
import android.media.AudioManager
import android.os.Build
import android.os.Handler
import android.os.Looper
import androidx.media3.common.MediaItem
import codes.noa.arc.data.ArcRepository
import codes.noa.arc.player.usb.MuseHost
import codes.noa.arc.player.usb.UsbDacState
import codes.noa.arc.proto.ArcOutputs
import codes.noa.arc.proto.DeviceSettings
import codes.noa.arc.proto.DspPreset
import codes.noa.arc.proto.DspSettings
import codes.noa.arc.proto.EqualizerPreset
import codes.noa.arc.proto.MuseJson
import codes.noa.arc.proto.MuseOutput
import codes.noa.arc.proto.MusePresets
import codes.noa.arc.proto.MuseStore
import codes.noa.arc.proto.OpraDatabase
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.launch
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withContext
import okhttp3.Request
import java.io.File

/** What the DSP tab shows. */
data class MuseUi(
    val output: MuseOutput = MuseOutput(Build.MODEL ?: "", "This phone", "internal"),
    val preset: DspPreset? = null,
    val presets: List<DspPreset> = emptyList(),
    val eqPresets: List<EqualizerPreset> = emptyList(),
    /** What runs in front of the output now (null: bit-perfect / nothing playing). */
    val active: MusePlan? = null,
    val activeOut: OutputCaps? = null,
    val device: DeviceSettings = DeviceSettings(),
)

/**
 * MUSE on the device (docs/arc-protocol.md 19): the presets per profile and output (19.4), the settings the sink plans
 * with, their cloud sync (`POST /2/arc/sync`, debounced 5 s, 19.6) and the OPRA database (19.5). Persisted to
 * `files/muse.json`. Event driven: output changes come from AudioManager's device callback and the USB driver's state.
 */
class MuseEngine(private val ctx: Context, private val repo: ArcRepository, private val scope: CoroutineScope,
                 private val dsd: () -> String, private val offline: () -> Boolean) : MuseHost {
    private val file = File(ctx.filesDir, "muse.json")
    /** Every preset change happens here (UI, output callbacks, sync replies): one thread, no races. */
    private val main = CoroutineScope(kotlinx.coroutines.SupervisorJob() + Dispatchers.Main.immediate)
    val presets = MusePresets(load())
    private val _ui = MutableStateFlow(MuseUi())
    val ui: StateFlow<MuseUi> = _ui.asStateFlow()

    @Volatile private var current: DspSettings = DspSettings.DEFAULT
    @Volatile private var gen = 0L
    override val generation: Long get() = gen

    private var androidOutput = MuseOutput(Build.MODEL ?: "", Build.MODEL ?: "", if (isTablet()) "tablet" else "internal", legacyId = "android:internal")
    private var usbOutput: MuseOutput? = null
    private val output get() = usbOutput ?: androidOutput

    private fun isTablet() = ctx.resources.configuration.smallestScreenWidthDp >= 600

    private fun load(): MuseStore = runCatching { MuseJson.decodeFromString(MuseStore.serializer(), file.readText()) }.getOrDefault(MuseStore())
    private val saveLock = Any()
    private fun save() = synchronized(saveLock) {
        val tmp = File(file.path + ".tmp")
        tmp.writeText(MuseJson.encodeToString(MuseStore.serializer(), presets.store))
        tmp.renameTo(file)
    }

    init { refresh(sync = false) }

    /** The preset of the current output becomes the settings the sink plans with. */
    private fun refresh(sync: Boolean = true) {
        val profile = repo.profile
        val out = output
        val p = presets.presetFor(profile, out)
        presets.dropUnusedVirtual(p.dspPresetId)
        val s = p.dspSettings.withDefaults()
        if (s != current) { current = s; gen++ }
        _ui.update { it.copy(output = out, preset = p, presets = presets.listed(profile), eqPresets = presets.store.eqPresets
            .filter { e -> e.profileId == null || profile == null || e.profileId == profile }, device = presets.store.devices[out.id] ?: DeviceSettings()) }
        scope.launch(Dispatchers.IO) { save() }
        if (sync) scheduleSync()
    }

    // ---- outputs ----

    /** Android Auto connected (the `androidx.car.app.connection` provider, as ARC's `AutoConnectionDetector` reads it). */
    @Volatile private var carConnected = false
    /** The Android device type media plays on, whenever it is looked up. */
    private var onRoute: (Int) -> Unit = {}

    /**
     * Follows Android's routing (device callback, no polling), the car connection, Bluetooth alias changes and the USB
     * driver. Output ids are ARC's (docs/arc-protocol.md 19.4, [codes.noa.arc.proto.ArcOutputs]), so presets made by ARC
     * on Android for an output select themselves here, and an iPhone's Bluetooth presets match by address.
     */
    fun watch(am: AudioManager?, usb: StateFlow<UsbDacState>?, onRoute: (Int) -> Unit = {}) {
        this.onRoute = onRoute
        am?.let { m ->
            fun pick() {
                androidOutput = routeOf(m)
                refresh(sync = false)
            }
            m.registerAudioDeviceCallback(object : AudioDeviceCallback() {
                override fun onAudioDevicesAdded(addedDevices: Array<out AudioDeviceInfo>?) = pick()
                override fun onAudioDevicesRemoved(removedDevices: Array<out AudioDeviceInfo>?) = pick()
            }, Handler(Looper.getMainLooper()))
            CarConnectionWatcher(ctx) { connected -> if (connected != carConnected) { carConnected = connected; pick() } }.start()
            // A renamed Bluetooth device renames the output (ARC's NAME_CHANGED / ALIAS_CHANGED receiver).
            val f = android.content.IntentFilter().apply {
                addAction(android.bluetooth.BluetoothDevice.ACTION_NAME_CHANGED); addAction(android.bluetooth.BluetoothDevice.ACTION_ALIAS_CHANGED)
            }
            androidx.core.content.ContextCompat.registerReceiver(ctx, object : android.content.BroadcastReceiver() {
                override fun onReceive(c: Context?, i: android.content.Intent?) { if (androidOutput.type == "bluetooth") pick() }
            }, f, androidx.core.content.ContextCompat.RECEIVER_NOT_EXPORTED)
            pick()
        }
        usb?.let { f -> main.launch { f.collect { st ->
            val a = st.active
            usbOutput = a?.let { ArcOutputs.usbDriver(it.vid, it.pid, it.name) }
            refresh(sync = false)
        } } }
    }

    /** Called when the Bluetooth permission was granted: the address (for iPhone presets) and alias become readable. */
    fun outputsChanged() { ctx.getSystemService(AudioManager::class.java)?.let { androidOutput = routeOf(it); refresh(sync = false) } }

    private fun routeOf(m: AudioManager): MuseOutput {
        val all = m.getDevices(AudioManager.GET_DEVICES_OUTPUTS).toList()
        // The device media plays on (ARC asks a probe AudioTrack for its routed device; this is the same route).
        val d = (if (Build.VERSION.SDK_INT >= 33) m.getAudioDevicesForAttributes(android.media.AudioAttributes.Builder()
            .setUsage(android.media.AudioAttributes.USAGE_MEDIA).build()).firstNotNullOfOrNull { info -> all.firstOrNull { it.type == info.type && it.address == info.address } }
            else null) ?: (if (carConnected) listOf(setOf(AudioDeviceInfo.TYPE_REMOTE_SUBMIX)) + PRIORITY else PRIORITY)
                .firstNotNullOfOrNull { types -> all.firstOrNull { it.type in types } }
            ?: all.firstOrNull { it.type == AudioDeviceInfo.TYPE_BUILTIN_SPEAKER }
            ?: return MuseOutput(Build.MODEL, Build.MODEL, if (isTablet()) "tablet" else "internal", legacyId = "android:internal")
        onRoute(d.type)
        val product = d.productName?.toString().orEmpty()
        val alias = if (d.type in BLUETOOTH) bluetoothAlias(d.address) else null
        return ArcOutputs.androidRoute(d.type, product, d.address, alias, carConnected, isTablet()).copy(legacyId = legacyId(d))
    }

    /** The Bluetooth device's alias (needs BLUETOOTH_CONNECT on Android 12+), as ARC's `BluetoothAliasGetter`. */
    private fun bluetoothAlias(address: String?): String? = runCatching {
        if (Build.VERSION.SDK_INT >= 31 && ctx.checkSelfPermission(android.Manifest.permission.BLUETOOTH_CONNECT) != android.content.pm.PackageManager.PERMISSION_GRANTED) return null
        val bt = ctx.getSystemService(android.bluetooth.BluetoothManager::class.java)?.adapter ?: return null
        bt.bondedDevices?.firstOrNull { it.address.equals(address, ignoreCase = true) }?.let { if (Build.VERSION.SDK_INT >= 30) it.alias else it.name }
    }.getOrNull()

    /** The id Loom gave this route before it used ARC's (moved over by [MusePresets.adoptLegacy]). */
    private fun legacyId(d: AudioDeviceInfo): String {
        val kind = when (d.type) {
            AudioDeviceInfo.TYPE_WIRED_HEADPHONES, AudioDeviceInfo.TYPE_WIRED_HEADSET, AudioDeviceInfo.TYPE_USB_HEADSET -> "headphones"
            in BLUETOOTH -> "bluetooth"
            AudioDeviceInfo.TYPE_USB_DEVICE, AudioDeviceInfo.TYPE_USB_ACCESSORY -> "genericUSB"
            AudioDeviceInfo.TYPE_HDMI, AudioDeviceInfo.TYPE_HDMI_ARC -> "hdmi"
            AudioDeviceInfo.TYPE_BUS -> "car"
            else -> return "android:internal"
        }
        val n = d.productName?.toString()?.takeIf { it.isNotBlank() && it != Build.MODEL }
            ?: when (kind) { "headphones" -> "Headphones"; "bluetooth" -> "Bluetooth"; "genericUSB" -> "USB audio"; "hdmi" -> "HDMI"; else -> "Car" }
        return "android:$kind:$n"
    }

    private companion object {
        val BLUETOOTH = setOf(AudioDeviceInfo.TYPE_BLUETOOTH_A2DP, AudioDeviceInfo.TYPE_BLUETOOTH_SCO, AudioDeviceInfo.TYPE_BLE_HEADSET,
            AudioDeviceInfo.TYPE_BLE_SPEAKER, AudioDeviceInfo.TYPE_BLE_BROADCAST)
        /** Before API 33 there is no routing query: the device Android picks for media first, in its usual order. */
        val PRIORITY = listOf(setOf(AudioDeviceInfo.TYPE_WIRED_HEADPHONES, AudioDeviceInfo.TYPE_WIRED_HEADSET,
            AudioDeviceInfo.TYPE_USB_HEADSET), BLUETOOTH, setOf(AudioDeviceInfo.TYPE_USB_DEVICE, AudioDeviceInfo.TYPE_USB_ACCESSORY),
            setOf(AudioDeviceInfo.TYPE_HDMI, AudioDeviceInfo.TYPE_HDMI_ARC))
    }

    // ---- MuseHost (called by the sink on the playback thread) ----

    override fun settings(out: OutputCaps): DspSettings = current
    override fun dsdStrategy(): String = (presets.store.devices[output.id]?.dsdStrategy ?: dsd()).let { if (it == "convert_to_pcm" && output.type == "usbDAC") "convert_to_pcm" else it }
    override fun loudness(item: MediaItem?): Loudness? {
        val e = item?.mediaMetadata?.extras ?: return null
        fun d(k: String) = if (e.containsKey(k)) e.getDouble(k) else null
        return Loudness(d("gainDb"), d("peakDb"), d("albumGainDb"), d("albumPeakDb"), e.getBoolean("albumRun", false))
    }
    override fun maxPcmRate(): Int? = presets.store.devices[output.id]?.maxPcmRate
    override fun report(plan: MusePlan?, out: OutputCaps?) { _ui.update { it.copy(active = plan, activeOut = out) } }

    // ---- editing (the DSP tab) ----

    fun edit(f: (DspSettings) -> DspSettings) {
        val p = _ui.value.preset ?: return
        presets.update(p.dspPresetId) { it.copy(dspSettings = f(it.dspSettings.withDefaults())) }
        presets.select(repo.profile, output, p.dspPresetId)
        refresh()
    }

    fun select(id: String) { presets.select(repo.profile, output, id); refresh() }
    fun create(name: String, icon: String) {
        val p = presets.create(name, icon, repo.profile, output)
        presets.select(repo.profile, output, p.dspPresetId); refresh()
    }
    fun rename(id: String, name: String, icon: String) { presets.update(id) { it.copy(name = name, icon = icon) }; refresh() }
    fun remove(id: String) { presets.remove(id); refresh() }
    fun reorder(ids: List<String>) { presets.reorder(ids); refresh() }
    fun saveEq(name: String) {
        val p = _ui.value.preset ?: return
        presets.saveEq(name, p.dspSettings.withDefaults().peq!!, repo.profile, p.dspPresetId); refresh()
    }
    fun applyEq(id: String) {
        val e = presets.eq(id) ?: return
        val p = _ui.value.preset ?: return
        presets.update(p.dspPresetId) { it.copy(equalizerPreset = id, dspSettings = it.dspSettings.withDefaults().copy(peq = e.equalizerSettings.copy(enabled = true))) }
        refresh()
    }
    fun removeEq(id: String) { presets.removeEq(id); refresh() }
    fun setDevice(d: DeviceSettings) { presets.setDevice(output.id, d); gen++; current = current; refresh(sync = false) }

    // ---- cloud sync (19.6) ----

    private var syncJob: Job? = null
    private val syncLock = Mutex()

    /** A sync 5 s after the last change (ARC's debounce); a timer that only exists while a change waits. */
    private fun scheduleSync() {
        if (presets.store.pending.isEmpty()) return
        syncJob?.cancel()
        syncJob = main.launch { delay(5000); syncNow() }
    }

    /** Sends the pending mutations and applies every change since the token (also at start and on profile change). */
    suspend fun syncNow() = syncLock.withLock {
        if (offline()) return@withLock
        val s = repo.session ?: return@withLock
        if (!s.state.signedIn) return@withLock
        // Presets change on the main thread only (the UI edits them there); the request runs on IO.
        withContext(Dispatchers.Main.immediate) {
            val (body, sent) = presets.syncRequest()
            val reply = runCatching { withContext(Dispatchers.IO) { s.arcSync(body) } }.getOrNull() ?: return@withContext
            presets.applyReply(reply, sent)
            refresh(sync = false)
        }
    }

    // ---- OPRA (19.5) ----

    private var opra: Pair<Long, OpraDatabase>? = null
    val opraBase: String get() = repo.http?.config?.bases?.opra ?: codes.noa.arc.proto.OPRA_DEFAULT_BASE

    /** `database_v1.jsonl`, kept 5 min in memory ("OPRA database loading cache hit"); needs the network. */
    suspend fun opraDatabase(): OpraDatabase {
        opra?.let { (t, db) -> if (System.currentTimeMillis() - t < 300_000) return db }
        check(!offline()) { "Go online to browse the Roon Open Headphone Database" }
        val http = requireNotNull(repo.http).public.newBuilder().callTimeout(java.time.Duration.ofSeconds(5)).build()
        val db = withContext(Dispatchers.IO) {
            http.newCall(Request.Builder().url(opraBase.trimEnd('/') + "/database_v1.jsonl").build()).execute().use { r ->
                check(r.isSuccessful) { "OPRA ${r.code}" }
                OpraDatabase.parse(r.body.string())
            }
        }
        opra = System.currentTimeMillis() to db
        return db
    }
}
