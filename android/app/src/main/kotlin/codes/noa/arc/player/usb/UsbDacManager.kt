package codes.noa.arc.player.usb

import android.app.PendingIntent
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.hardware.usb.UsbDevice
import android.hardware.usb.UsbDeviceConnection
import android.hardware.usb.UsbManager
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.util.Log
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import java.util.concurrent.Executors
import java.util.concurrent.atomic.AtomicLong

/** ARC's UsbPermissionManager.Permission. */
enum class UsbPermission { No, Requesting, Granted, Rejected }

data class UsbAudioDevice(val name: String, val vendorId: Int, val productId: Int, val product: String?, val permission: UsbPermission) {
    val id: String get() = "%04x:%04x".format(vendorId, productId)
}

/** What plays to the DAC right now, for the signal path. */
data class UsbStream(val rate: Int, val bits: Int, val subslot: Int, val sourceBits: Int, val sourceFloat: Boolean, val dsd: DsdMode?,
                     /** Every float sample so far was an exact integer of [sourceBits] (the driver counts the ones that weren't). */
                     val exact: Boolean = true) {
    /** Integer samples reach the DAC unchanged (float from MediaCodec counts when its integer depth is known and exact). */
    val bitPerfect: Boolean get() = exact && sourceBits in 1..bits
}

data class UsbDacState(
    val enabled: Boolean = false,
    val devices: List<UsbAudioDevice> = emptyList(),
    val active: DacInfo? = null,
    val error: String? = null,
    val stream: UsbStream? = null,
    val volume: Float? = null,
)

/** The driver calls the sink makes (libarcusb through JNI; a fake in tests). */
interface DacPort {
    fun configure(rate: Int, channels: Int, srcBytes: Int, srcFloat: Boolean, srcBits: Int, mode: Int): String?
    /** Active alt setting: [iface, alt, bits, subslot, sync]. */
    fun active(): IntArray?
    /** Takes whole frames from [b] (from its position), returns the bytes taken. */
    fun write(b: java.nio.ByteBuffer): Int
    fun play()
    fun pause()
    fun flush()
    fun endOfStream(on: Boolean)
    fun played(): Long
    fun written(): Long
    fun capacity(): Long
    fun lost(): Boolean
    fun setVolumeLevel(level: Float): Boolean
    /** Float samples that were not exact integers of the source depth. */
    fun inexact(): Long
    fun close()
}

/** libarcusb, one handle. */
class NativeDacPort(private val h: Long) : DacPort {
    override fun configure(rate: Int, channels: Int, srcBytes: Int, srcFloat: Boolean, srcBits: Int, mode: Int) = UsbDacNative.nConfigure(h, rate, channels, srcBytes, srcFloat, srcBits, mode)
    override fun active() = UsbDacNative.nActive(h)
    override fun write(b: java.nio.ByteBuffer): Int =
        if (b.isDirect) UsbDacNative.nWrite(h, b, b.position(), b.remaining()) else UsbDacNative.nWriteArray(h, b.array(), b.arrayOffset() + b.position(), b.remaining())
    override fun play() = UsbDacNative.nPlay(h)
    override fun pause() = UsbDacNative.nPause(h)
    override fun flush() = UsbDacNative.nFlush(h)
    override fun endOfStream(on: Boolean) = UsbDacNative.nEndOfStream(h, on)
    override fun played() = UsbDacNative.nPlayed(h)
    override fun written() = UsbDacNative.nWritten(h)
    override fun capacity() = UsbDacNative.nCapacity(h)
    override fun lost() = UsbDacNative.nLost(h)
    override fun setVolumeLevel(level: Float) = UsbDacNative.nSetVolumeLevel(h, level)
    override fun inexact() = UsbDacNative.nStats(h)[10]
    override fun close() = UsbDacNative.nClose(h)   // reaps every transfer and gives the interfaces back to the kernel driver
}

/**
 * One opened DAC. Every driver call goes through here, so closing (detach, unplug, setting off) can happen on
 * any thread while the playback thread writes: after [close] the calls do nothing and report "lost".
 */
class ActiveDac(val name: String, val info: DacInfo, private val port: DacPort, private val conn: UsbDeviceConnection?, val generation: Long) {
    private val lock = Any()
    @Volatile var closed = false
        private set

    private inline fun <T> g(fallback: T, f: DacPort.() -> T): T = synchronized(lock) { if (closed) fallback else port.f() }

    fun configure(rate: Int, channels: Int, srcBytes: Int, srcFloat: Boolean, srcBits: Int, mode: Int): String? =
        g("closed") { configure(rate, channels, srcBytes, srcFloat, srcBits, mode) }
    fun active(): IntArray? = g(null) { active() }
    fun write(b: java.nio.ByteBuffer): Int = g(0) { write(b) }
    fun play() = g(Unit) { play() }
    fun pause() = g(Unit) { pause() }
    fun flush() = g(Unit) { flush() }
    fun endOfStream(on: Boolean) = g(Unit) { endOfStream(on) }
    fun played(): Long = g(0L) { played() }
    fun written(): Long = g(0L) { written() }
    fun capacity(): Long = g(0L) { capacity() }
    val lost: Boolean get() = g(true) { lost() }
    fun setVolumeLevel(level: Float): Boolean = g(false) { setVolumeLevel(level) }
    fun inexact(): Long = g(0L) { inexact() }

    fun close() {
        synchronized(lock) {
            if (closed) return
            closed = true
            port.close()
        }
        conn?.close()
    }
}

/**
 * Finds USB audio devices, asks for permission, opens the DAC for the driver and closes it when it goes
 * away. Follows ARC's UsbPermissionManager (docs/arc-usb.md "Permission flow"): a device is a USB audio
 * device when one of its interfaces is Audio/Streaming with protocol 0x00 (UAC1) or 0x20 (UAC2); the
 * permission states are NO / REQUESTING / GRANTED / REJECTED; the fd goes to native code; an attachment
 * has a generation, so a late "lost" from an old one is ignored.
 */
class UsbDacManager(private val ctx: Context, private val volumes: VolumeTable) : UsbOutput {
    private val usb = ctx.getSystemService(UsbManager::class.java)
    private val main = Handler(Looper.getMainLooper())
    // Opening and closing join native threads: never on the main thread (ARC: "pbe-usb-engine").
    private val engine = Executors.newSingleThreadExecutor { r -> Thread(r, "usb-dac-engine").apply { isDaemon = true } }
    private val generations = AtomicLong()
    private val permissions = HashMap<String, UsbPermission>()
    private var enabled = false
    private var registered = false

    private val _state = MutableStateFlow(UsbDacState())
    val state: StateFlow<UsbDacState> = _state.asStateFlow()

    @Volatile var active: ActiveDac? = null
        private set

    /** The playing DAC was unplugged or lost (main thread). The hub pauses, as Android does when headphones go. */
    var onUnplugged: () -> Unit = {}

    /** The DAC the sink may use: enabled, open and not lost. */
    override fun current(): ActiveDac? = active?.takeIf { enabled && !it.closed && !it.lost }
    override fun reportError(msg: String) { _state.update { it.copy(error = "Error communicating with USB DAC: $msg") } }

    private val receiver = object : BroadcastReceiver() {
        override fun onReceive(c: Context, intent: Intent) {
            val dev = intent.device()
            when (intent.action) {
                UsbManager.ACTION_USB_DEVICE_ATTACHED -> refresh()
                UsbManager.ACTION_USB_DEVICE_DETACHED -> dev?.let { onDetached(it) }
                ACTION_PERMISSION -> dev?.let { onPermission(it) }
            }
        }
    }

    /** The "Enable USB Driver" setting. Off closes the DAC and hands it back to Android. */
    fun setEnabled(on: Boolean) {
        if (on == enabled) return
        enabled = on
        _state.update { it.copy(enabled = on, error = null) }
        if (on) {
            if (!registered) {
                val f = IntentFilter().apply {
                    addAction(UsbManager.ACTION_USB_DEVICE_ATTACHED); addAction(UsbManager.ACTION_USB_DEVICE_DETACHED); addAction(ACTION_PERMISSION)
                }
                if (Build.VERSION.SDK_INT >= 33) ctx.registerReceiver(receiver, f, Context.RECEIVER_NOT_EXPORTED) else ctx.registerReceiver(receiver, f)
                registered = true
            }
            synchronized(permissions) { permissions.replaceAll { _, p -> if (p == UsbPermission.Rejected) UsbPermission.No else p } }
            refresh()
        } else {
            closeActive()
        }
    }

    /** Re-reads the attached devices and opens the first USB audio device that is allowed. */
    fun refresh() {
        val list = usb?.deviceList?.values.orEmpty().filter { isUsbAudioDevice(it) }
        val devs = synchronized(permissions) {
            val names = list.map { it.deviceName }.toSet()
            permissions.keys.retainAll(names)
            list.map { d ->
                val p = reconciled(d, permissions[d.deviceName])
                permissions[d.deviceName] = p
                UsbAudioDevice(d.deviceName, d.vendorId, d.productId, d.productName, p)
            }
        }
        _state.update { it.copy(devices = devs) }
        if (!enabled || active != null) return
        val d = list.firstOrNull() ?: return
        when (synchronized(permissions) { permissions[d.deviceName] }) {
            UsbPermission.Granted -> open(d)
            UsbPermission.No -> requestPermission(d)
            else -> Unit
        }
    }

    private fun reconciled(d: UsbDevice, p: UsbPermission?): UsbPermission = when {
        usb?.hasPermission(d) == true -> UsbPermission.Granted
        p == UsbPermission.Rejected -> UsbPermission.Rejected
        p == UsbPermission.Requesting -> UsbPermission.Requesting
        else -> UsbPermission.No
    }

    private fun requestPermission(d: UsbDevice) {
        synchronized(permissions) { permissions[d.deviceName] = UsbPermission.Requesting }
        val i = Intent(ACTION_PERMISSION).setPackage(ctx.packageName)
        // Mutable: the system adds the device and the grant to the intent (ARC: FLAG_MUTABLE too).
        val pi = PendingIntent.getBroadcast(ctx, 0, i, PendingIntent.FLAG_MUTABLE or PendingIntent.FLAG_UPDATE_CURRENT)
        usb?.requestPermission(d, pi)
        refreshState()
    }

    private fun onPermission(d: UsbDevice) {
        val granted = usb?.hasPermission(d) == true
        synchronized(permissions) { permissions[d.deviceName] = if (granted) UsbPermission.Granted else UsbPermission.Rejected }
        refresh()
    }

    private fun onDetached(d: UsbDevice) {
        synchronized(permissions) { permissions.remove(d.deviceName) }
        if (active?.name == d.deviceName) { closeActive(); onUnplugged() }
        refresh()
    }

    private fun refreshState() {
        val devs = synchronized(permissions) { _state.value.devices.map { it.copy(permission = permissions[it.name] ?: it.permission) } }
        _state.update { it.copy(devices = devs) }
    }

    private fun open(d: UsbDevice) {
        val gen = generations.incrementAndGet()
        engine.execute {
            if (!enabled || active != null) return@execute
            val err = "Error communicating with USB DAC"   // ARC errorOpeningUSBDAC
            if (!UsbDacNative.available()) { _state.update { it.copy(error = "$err: the driver library is missing") }; return@execute }
            val conn = runCatching { usb?.openDevice(d) }.getOrNull()
            val fd = conn?.fileDescriptor ?: -1
            if (conn == null || fd < 0) {
                conn?.close()
                Log.w(TAG, "permission granted for ${d.deviceName}, but error opening")
                _state.update { it.copy(error = err) }
                return@execute
            }
            val h = UsbDacNative.nOpen(fd)
            if (h == 0L) {
                val why = UsbDacNative.nLastError()
                Log.w(TAG, "failed to open ${d.deviceName}: $why")
                conn.close()
                _state.update { it.copy(error = "$err: $why") }
                return@execute
            }
            val info = runCatching { DacInfo.parse(UsbDacNative.nInfo(h)) }.getOrElse { DacInfo(d.vendorId, d.productId, 0, false, product = d.productName ?: "") }
            val dac = ActiveDac(d.deviceName, info, NativeDacPort(h), conn, gen)
            UsbDacNative.nSetListener(h) { main.post { onLost(gen) } }
            // ARC: initial_volume_level from the per-device table, 0.6 when nothing is stored.
            var vol: Float? = null
            if (info.volume) {
                val level = volumes.get(info.key())
                dac.setVolumeLevel(level)
                vol = level
            }
            Log.i(TAG, "device ${d.deviceName} opened: ${info.name}, ${info.versionLabel}, max ${info.maxRate} Hz ${info.maxBits} bit")
            active = dac
            _state.update { it.copy(active = info, error = null, volume = vol) }
        }
    }

    private fun onLost(gen: Long) {
        val a = active ?: return
        if (a.generation != gen) return   // a stale attachment
        Log.w(TAG, "output lost: ${a.name} generation $gen")
        closeActive()
        onUnplugged()
    }

    private fun closeActive() {
        val a = active ?: return
        active = null
        _state.update { it.copy(active = null, stream = null, volume = null) }
        engine.execute { a.close() }
    }

    /** The sink reports what it streams (signal path). */
    override fun reportStream(s: UsbStream?) = _state.update { it.copy(stream = s) }

    /** DAC volume, 0..1 (feature unit, linear in dB between its min and max). Remembered per device. */
    fun setVolume(level: Float) {
        val a = active ?: return
        val l = level.coerceIn(0f, 1f)
        engine.execute {
            if (a.setVolumeLevel(l)) {
                volumes.put(a.info.key(), l)
                _state.update { it.copy(volume = l) }
            }
        }
    }

    companion object {
        private const val TAG = "UsbDacManager"
        const val ACTION_PERMISSION = "codes.noa.arc.USB_PERMISSION"

        /** ARC's UsbPermissionManager.isUsbAudioDevice: an Audio/Streaming interface, UAC1 or UAC2. */
        fun isUsbAudioDevice(d: UsbDevice): Boolean = (0 until d.interfaceCount).map { d.getInterface(it) }.any {
            it.interfaceClass == 1 && it.interfaceSubclass == 2 && it.interfaceProtocol in setOf(0x00, 0x20)
        }

        fun DacInfo.key() = "%04x:%04x".format(vid, pid)

        @Suppress("DEPRECATION")
        private fun Intent.device(): UsbDevice? =
            if (Build.VERSION.SDK_INT >= 33) getParcelableExtra(UsbManager.EXTRA_DEVICE, UsbDevice::class.java) else getParcelableExtra(UsbManager.EXTRA_DEVICE)
    }
}

/** ARC's usbDeviceVolumeLevelTable_Android: the DAC volume per device, 0.6 by default. */
interface VolumeTable {
    fun get(device: String): Float
    fun put(device: String, level: Float)

    companion object { const val DEFAULT_LEVEL = 0.6f }
}
