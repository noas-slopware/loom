package codes.noa.arc.muse.jni

import java.nio.ByteBuffer

/** JNI of libarcmuse (app/src/main/cpp/muse, docs/arc-protocol.md 19). */
object MuseNative {
    @Volatile private var loaded: Boolean? = null

    /** Loads the library once; false when it is missing (then MUSE is off and nothing is converted). */
    fun available(): Boolean = loaded ?: synchronized(this) {
        loaded ?: runCatching { System.loadLibrary("arcmuse") }.isSuccess.also { loaded = it }
    }

    /** JVM tests load a host build of the same sources. */
    fun loadFrom(path: String) = synchronized(this) { System.load(path); loaded = true }

    @JvmStatic external fun nCreate(ints: IntArray, dbls: DoubleArray, peq: DoubleArray?, hpeq: DoubleArray?): Long
    @JvmStatic external fun nOutRate(h: Long): Int
    @JvmStatic external fun nProcess(h: Long, input: ByteBuffer, pos: Int, bytes: Int): Int
    @JvmStatic external fun nRead(h: Long, out: ByteBuffer, pos: Int, cap: Int): Int
    @JvmStatic external fun nPending(h: Long): Int
    @JvmStatic external fun nDrain(h: Long)
    @JvmStatic external fun nReset(h: Long)
    @JvmStatic external fun nClipped(h: Long): Long
    @JvmStatic external fun nRelease(h: Long)
    @JvmStatic external fun nPickRate(src: Int, rates: IntArray, mode: Int, fixed: Int): Int
    @JvmStatic external fun nDesign(band: DoubleArray, fs: Double): DoubleArray
}

/** Native sample formats (muse.h `Fmt`). */
object MuseFmt { const val S16 = 0; const val S24 = 1; const val S32 = 2; const val F32 = 3; const val DSD = 4
    fun bytes(f: Int) = when (f) { S16 -> 2; S24 -> 3; else -> 4 }
}

/** One band for the native side: [type, enabled, frequency, gain, q, slope]. */
data class NativeBand(val type: Int, val enabled: Boolean, val frequency: Double, val gainDb: Double, val q: Double, val slope: Double)

/** muse::Params, as planned by [MusePlanner]. */
data class MuseParams(
    val inRate: Int, val inChannels: Int, val inFmt: Int,
    val dsdPcmRate: Int = 176400, val dsdCutoffHz: Double = 30000.0, val dsdGainDb: Double = 6.0,
    val mono: Boolean = false, val outRate: Int = 0, val srcLinearPhase: Boolean = false, val srcSmooth: Boolean = false,
    val gainDb: Double = 0.0,
    val crossfeed: Boolean = false, val cfFreq: Double = 700.0, val cfFeedDb: Double = 6.0,
    val peq: Boolean = false, val peqBands: List<NativeBand> = emptyList(), val peqGainDb: Double = 0.0,
    val hpeq: Boolean = false, val hpeqBands: List<NativeBand> = emptyList(), val hpeqGainDb: Double = 0.0,
    val balance: Boolean = false, val balLDb: Double = 0.0, val balRDb: Double = 0.0,
    val outFmt: Int = MuseFmt.F32, val outBits: Int = 0, val outChannels: Int = 2,
) {
    val inFrameBytes: Int get() = if (inFmt == MuseFmt.DSD) inChannels else inChannels * MuseFmt.bytes(inFmt)
    val outFrameBytes: Int get() = outChannels * MuseFmt.bytes(outFmt)

    /** Same output stream (rate, format, channels): a chain with these params can replace the old one without a new output setup. */
    fun sameOutput(o: MuseParams) = outRateOrIn == o.outRateOrIn && outFmt == o.outFmt && outBits == o.outBits && outChannels == o.outChannels
    private val outRateOrIn: Int get() = if (outRate > 0) outRate else if (inFmt == MuseFmt.DSD) dsdPcmRate else inRate

    private fun bands(b: List<NativeBand>) = DoubleArray(b.size * 6).also { a ->
        b.forEachIndexed { i, x -> a[6 * i] = x.type.toDouble(); a[6 * i + 1] = if (x.enabled) 1.0 else 0.0; a[6 * i + 2] = x.frequency
            a[6 * i + 3] = x.gainDb; a[6 * i + 4] = x.q; a[6 * i + 5] = x.slope }
    }

    fun create(): Long = MuseNative.nCreate(
        intArrayOf(inRate, inChannels, inFmt, dsdPcmRate, if (mono) 1 else 0, outRate, if (srcLinearPhase) 1 else 0, if (srcSmooth) 1 else 0,
            if (crossfeed) 1 else 0, if (peq) 1 else 0, if (hpeq) 1 else 0, if (balance) 1 else 0, outFmt, outBits, outChannels),
        doubleArrayOf(dsdCutoffHz, dsdGainDb, gainDb, cfFreq, cfFeedDb, peqGainDb, hpeqGainDb, balLDb, balRDb),
        bands(peqBands), bands(hpeqBands))
}

/**
 * One native chain. Input is taken in whole frames from direct buffers; output waits inside until [read].
 * Not thread safe: the sink uses it from the playback thread only.
 */
class MuseChain(val params: MuseParams) : AutoCloseable {
    private var h: Long = params.create()
    val outRate: Int = MuseNative.nOutRate(h)
    val outFrameBytes: Int = params.outFrameBytes
    private var scratch: ByteBuffer? = null

    /** Converts the whole frames of [input] (position to limit, advanced). Returns the bytes taken. */
    fun process(input: ByteBuffer): Int {
        val n = input.remaining() - input.remaining() % params.inFrameBytes
        if (n <= 0) return 0
        val took = if (input.isDirect) MuseNative.nProcess(h, input, input.position(), n) else {
            val s = scratch?.takeIf { it.capacity() >= n } ?: ByteBuffer.allocateDirect(maxOf(n, 65536)).also { scratch = it }
            s.clear(); s.put(input.duplicate().apply { limit(position() + n) }); s.flip()
            MuseNative.nProcess(h, s, 0, n)
        }
        if (took > 0) input.position(input.position() + took)
        return took
    }

    /** Moves converted bytes into [out] (position to limit, advanced). Returns the bytes moved. */
    fun read(out: ByteBuffer): Int {
        val n = MuseNative.nRead(h, out, out.position(), out.remaining())
        if (n > 0) out.position(out.position() + n)
        return n
    }

    fun pending(): Int = MuseNative.nPending(h)
    fun drain() = MuseNative.nDrain(h)
    fun reset() = MuseNative.nReset(h)
    fun clipped(): Long = MuseNative.nClipped(h)

    override fun close() { if (h != 0L) { MuseNative.nRelease(h); h = 0L } }
}
