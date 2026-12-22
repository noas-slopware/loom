package codes.noa.arc.player.usb

import kotlinx.serialization.Serializable
import kotlinx.serialization.json.Json
import java.nio.ByteBuffer

/*
 * The USB DAC driver (docs/arc-usb.md): libarcusb (app/src/main/cpp/usbdac) over libusb1.0, a userspace
 * USB Audio Class 1.0/2.0 driver that plays straight to the DAC, past Android's mixer and resampler, as
 * Roon ARC's "Enable USB Driver" does with its libusb1.0.so.
 */

/** DSD strategies ARC offers for its USB driver (settings_page.dart `_dsdPlaybackStrategyItemsAndroidUSB`). */
enum class DsdMode(val wire: Int, val key: String, val label: String) {
    Dop(1, "dop", "DSD over PCM v1.0 (DoP)"),
    Dcs(2, "dcs", "Initial dCS method");

    companion object { fun of(key: String?) = entries.firstOrNull { it.key == key } ?: Dop }
}

@Serializable
data class DacAlt(val iface: Int, val alt: Int, val channels: Int, val bits: Int, val subslot: Int, val pcm: Boolean, val raw: Boolean = false,
                  val sync: Int = 0, val rates: List<Int> = emptyList())

/** What libarcusb reads from the device (UsbDac::infoJson). */
@Serializable
data class DacInfo(
    val vid: Int, val pid: Int, val uac: Int, val highSpeed: Boolean,
    val manufacturer: String = "", val product: String = "", val serial: String = "",
    val volume: Boolean = false, val mute: Boolean = false, val volMin: Int = 0, val volMax: Int = 0, val volRes: Int = 1,
    val alts: List<DacAlt> = emptyList(),
) {
    /** ARC's labels (usbAudioOne / usbAudioTwo). */
    val versionLabel: String get() = if (uac == 2) "USB Audio 2.0" else "USB Audio 1.0"
    val name: String get() = product.ifBlank { "USB DAC %04x:%04x".format(vid, pid) }

    /** Integer PCM the DAC takes as is: same channels, the rate, a depth that holds [bits] (no truncation, ever). */
    fun supportsPcm(rate: Int, channels: Int, bits: Int): Boolean =
        alts.any { it.pcm && it.channels == channels && rate in it.rates && it.bits >= bits && it.subslot * 8 >= bits }

    /** DoP/dCS: 24-bit words at the DoP rate. */
    fun supportsDop(pcmRate: Int, channels: Int): Boolean = alts.any { it.pcm && it.channels == channels && pcmRate in it.rates && it.bits >= 24 && it.subslot >= 3 }

    val maxRate: Int get() = alts.filter { it.pcm }.flatMap { it.rates }.maxOrNull() ?: 0
    val maxBits: Int get() = alts.filter { it.pcm }.maxOfOrNull { it.bits } ?: 0

    companion object {
        private val json = Json { ignoreUnknownKeys = true }
        fun parse(s: String): DacInfo = json.decodeFromString(serializer(), s)
    }
}

object UsbDacNative {
    @Volatile private var loaded: Boolean? = null

    /** Loads libusb1.0 and libarcusb once; false when they are missing (then the USB driver is unavailable). */
    fun available(): Boolean = loaded ?: synchronized(this) {
        loaded ?: runCatching { System.loadLibrary("usb1.0"); System.loadLibrary("arcusb") }.isSuccess.also { loaded = it }
    }

    /** JVM tests load a host build of the same sources. */
    fun loadFrom(path: String) = synchronized(this) { System.load(path); loaded = true }

    /** Called on the driver's event thread when the device goes away. Must only hand off, never call back in. */
    fun interface LostListener { fun onLost() }

    @JvmStatic external fun nOpen(fd: Int): Long
    @JvmStatic external fun nLastError(): String
    @JvmStatic external fun nClose(h: Long)
    @JvmStatic external fun nSetListener(h: Long, listener: LostListener?)
    @JvmStatic external fun nInfo(h: Long): String
    @JvmStatic external fun nConfigure(h: Long, rate: Int, channels: Int, srcBytes: Int, srcFloat: Boolean, srcBits: Int, mode: Int): String?
    @JvmStatic external fun nActive(h: Long): IntArray?
    @JvmStatic external fun nWrite(h: Long, buf: ByteBuffer, offset: Int, length: Int): Int
    @JvmStatic external fun nWriteArray(h: Long, buf: ByteArray, offset: Int, length: Int): Int
    @JvmStatic external fun nPlay(h: Long)
    @JvmStatic external fun nPause(h: Long)
    @JvmStatic external fun nFlush(h: Long)
    @JvmStatic external fun nEndOfStream(h: Long, on: Boolean)
    @JvmStatic external fun nPlayed(h: Long): Long
    @JvmStatic external fun nWritten(h: Long): Long
    @JvmStatic external fun nCapacity(h: Long): Long
    @JvmStatic external fun nLost(h: Long): Boolean
    @JvmStatic external fun nSetVolumeLevel(h: Long, level: Float): Boolean
    @JvmStatic external fun nVolumeLevel(h: Long): Float
    @JvmStatic external fun nSetMute(h: Long, on: Boolean): Boolean
    @JvmStatic external fun nStats(h: Long): LongArray

    // Pure helpers (no device), for tests.
    @JvmStatic external fun nParseConfig(config: ByteArray): String
    @JvmStatic external fun nExpandRates(range: ByteArray): IntArray
    @JvmStatic external fun nPack(mode: Int, channels: Int, srcBytes: Int, srcFloat: Boolean, srcBits: Int, slot: Int, src: ByteArray): ByteArray
}
