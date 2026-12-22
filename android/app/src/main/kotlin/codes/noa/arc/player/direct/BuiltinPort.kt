package codes.noa.arc.player.direct

import android.media.AudioDeviceInfo
import android.os.Build
import android.util.Log
import androidx.annotation.OptIn
import androidx.media3.common.AudioAttributes
import androidx.media3.common.C
import androidx.media3.common.Format
import androidx.media3.common.MimeTypes
import androidx.media3.common.util.UnstableApi
import androidx.media3.common.util.Util
import androidx.media3.exoplayer.analytics.PlayerId
import androidx.media3.exoplayer.audio.AudioOutput
import androidx.media3.exoplayer.audio.AudioOutputProvider
import codes.noa.arc.player.usb.DacPort
import java.nio.ByteBuffer
import java.nio.ByteOrder

/** What an AudioTrack on the built-in output was opened with, and what Android says about it. */
data class DirectStream(
    val rate: Int,
    /** Sample size handed to Android: 16, 24 or 32; [float]: as 32-bit float. */
    val bits: Int, val float: Boolean,
    /** Integer depth of the decoded stream (0: a lossy codec's float). */
    val sourceBits: Int,
    /** The rate Android reports for its own output, once sound comes out (null: not known yet). */
    val androidRate: Int? = null,
) {
    /** Every sample reaches Android as decoded (24-bit integers are exact in a float). */
    val unchanged: Boolean get() = sourceBits > 0 && (!float || sourceBits <= 24)
}

/** The app side of the "Bit-perfect output" switch (a fake in tests). */
interface DirectHost {
    /** The switch is on and media plays on the built-in DAC (speaker, headphone or line jack). Any thread. */
    fun allowed(): Boolean
    fun report(s: DirectStream?)
    /** The rate Android says its output runs at now. */
    fun androidRate(): Int? = null
}

/**
 * The device's own DAC as a [DacPort], so [codes.noa.arc.player.usb.UsbRoutingAudioSink] drives it like a USB one: an
 * AudioTrack at the stream's own rate and integer depth, through Media3's [AudioOutput] (which tracks the position).
 * DefaultAudioSink can't do this: it makes 16-bit or float of everything and fades the first 20 ms in.
 *
 * DAPs switch their DAC to the rate an app opens; ordinary phones mix and resample behind AudioTrack. No public Android
 * API tells the two apart for certain (AOSP sends ordinary PCM to its mixer even where it lists a direct output), so
 * nothing here claims more than what was handed over.
 *
 * AudioTrack's rules: a flush releases the track, as DefaultAudioSink does (flush is unreliable on some devices); no
 * track opens while another is being released, so two rates never overlap on the DAC; stop() plays the tail out, after
 * which a new track is needed. Everything runs on the playback thread.
 */
@OptIn(UnstableApi::class)
class BuiltinPort(private val provider: AudioOutputProvider, private val host: DirectHost, private val sdk: Int = Build.VERSION.SDK_INT) : DacPort {
    private data class Wire(val rate: Int, val channels: Int, val srcBytes: Int, val float: Boolean, val srcBits: Int) {
        val frame get() = channels * srcBytes
    }

    private var wire: Wire? = null
    private var out: AudioOutput? = null
    private var outEncoding = C.ENCODING_INVALID
    private var stopped = false
    private var playing = false
    private var failed = false
    /** Frames of this stream that went to earlier tracks (one that died or had been stopped). */
    private var base = 0L
    private var pushed = 0L
    private val refused = HashSet<Any>()
    private var scratch: ByteBuffer = ByteBuffer.allocateDirect(0)

    var attributes: AudioAttributes = AudioAttributes.DEFAULT
        set(v) { if (v != field) { field = v; reopen() } }
    var sessionId: Int = C.AUDIO_SESSION_ID_UNSET
        set(v) { if (v != field) { field = v; reopen() } }
    var preferredDevice: AudioDeviceInfo? = null
        set(v) { field = v; out?.setPreferredDevice(v) }
    var playerId: PlayerId? = null

    /** Deepest integers this Android takes: 24 and 32-bit AudioTracks came with Android 12; before, float carries 24. */
    val maxBits: Int get() = if (sdk >= 31) 32 else 24

    fun takes(rate: Int, channels: Int, encoding: Int): Boolean = (rate to encoding) !in refused && channels in 1..8 &&
        (encoding == C.ENCODING_PCM_16BIT || encoding == C.ENCODING_PCM_24BIT || encoding == C.ENCODING_PCM_FLOAT || (encoding == C.ENCODING_PCM_32BIT && sdk >= 31))

    /** The switch went on again or the route changed: what was refused is worth another try. */
    fun forgetRefusals() = refused.clear()

    override fun configure(rate: Int, channels: Int, srcBytes: Int, srcFloat: Boolean, srcBits: Int, mode: Int): String? {
        flush()
        failed = false
        wire = Wire(rate, channels, srcBytes, srcFloat, srcBits)
        return null
    }

    private fun sourceEncoding(w: Wire) = when { w.float -> C.ENCODING_PCM_FLOAT; w.srcBytes == 2 -> C.ENCODING_PCM_16BIT; w.srcBytes == 3 -> C.ENCODING_PCM_24BIT; else -> C.ENCODING_PCM_32BIT }

    /** Opens the track for the current stream. False: not yet, or refused ([lost] then says so). */
    private fun open(w: Wire): Boolean {
        if (provider.hasPendingReleases()) return false
        val src = sourceEncoding(w)
        val candidates = if (src != C.ENCODING_PCM_24BIT) listOf(src) else if (sdk >= 31) listOf(src, C.ENCODING_PCM_FLOAT) else listOf(C.ENCODING_PCM_FLOAT)
        for (enc in candidates) {
            val o = build(w, enc) ?: continue
            out = o; outEncoding = enc; stopped = false; pushed = 0
            playerId?.let { o.setPlayerId(it) }
            preferredDevice?.let { o.setPreferredDevice(it) }
            val s = DirectStream(w.rate, Util.getByteDepth(enc) * 8, enc == C.ENCODING_PCM_FLOAT, w.srcBits)
            o.addListener(object : AudioOutput.Listener {
                // A DAP switches its clock when the track starts, so Android's rate is only worth asking for now.
                override fun onPositionAdvancing(playoutStartSystemTimeMs: Long) { if (out === o) host.report(s.copy(androidRate = host.androidRate())) }
                override fun onOffloadDataRequest() {}
                override fun onOffloadPresentationEnded() {}
                override fun onUnderrun() { Log.w(TAG, "[output/builtin] underrun") }
                override fun onReleased() {}
            })
            Log.i(TAG, "[output/builtin] setup: format is ${w.rate} Hz ${s.bits} bit${if (s.float) " float" else ""} ${w.channels} ch")
            host.report(s)
            if (playing) o.play()
            return true
        }
        Log.w(TAG, "[output/builtin] Android refused ${w.rate} Hz ${w.srcBytes * 8} bit")
        refused += w.rate to src
        failed = true
        return false
    }

    private fun build(w: Wire, enc: Int): AudioOutput? = try {
        val f = Format.Builder().setSampleMimeType(MimeTypes.AUDIO_RAW).setSampleRate(w.rate).setChannelCount(w.channels).setPcmEncoding(enc).build()
        val attrs = attributes.buildUpon().setSpatializationBehavior(C.SPATIALIZATION_BEHAVIOR_NEVER).build()
        val cfg = provider.getOutputConfig(AudioOutputProvider.FormatConfig.Builder(f).setAudioAttributes(attrs).setAudioSessionId(sessionId)
            .setEnableHighResolutionPcmOutput(true).build())
        // A rate Android has no output config for must not be played at another one.
        if (cfg.sampleRate != w.rate || cfg.encoding != enc) null else try { provider.getAudioOutput(cfg) } catch (e: AudioOutputProvider.InitializationException) {
            // As DefaultAudioSink: a big buffer may be what failed.
            if (cfg.bufferSize <= RETRY_BUFFER) throw e
            val frame = w.channels * Util.getByteDepth(enc)
            provider.getAudioOutput(cfg.buildUpon().setBufferSize(RETRY_BUFFER / frame * frame).build())
        }
    } catch (e: Exception) { Log.w(TAG, "[output/builtin] ${w.rate} Hz encoding $enc: $e"); null }

    private fun release() { out?.release(); out = null }

    /** The track is no use any more but the stream goes on: the next write opens another one. */
    private fun reopen() {
        if (out == null) return
        base += pushed; pushed = 0
        release()
    }

    override fun write(b: ByteBuffer): Int {
        val w = wire ?: return 0
        if (failed) return 0
        out?.let { o ->
            if (o.isStalled) reopen()
            else if (stopped) { if (played() < written()) return 0; reopen() }
        }
        if (out == null && !open(w)) return 0
        val o = out!!
        return try {
            if (outEncoding != sourceEncoding(w)) writeAsFloat(o, w, b)
            else {
                val d = b.duplicate()
                d.limit(d.position() + b.remaining() / w.frame * w.frame)
                val from = d.position()
                if (d.hasRemaining()) o.write(d, 1, 0)
                (d.position() - from).also { pushed += it / w.frame }
            }
        } catch (e: AudioOutput.WriteException) {
            Log.w(TAG, "[output/builtin] write failed: ${e.errorCode}")
            // The audio server restarted or the route went away: another track carries on. Anything else is a refusal.
            if (e.isRecoverable) reopen() else { release(); refused += w.rate to sourceEncoding(w); failed = true }
            0
        }
    }

    /** 24-bit integers as float, exactly. What the track doesn't take now is converted again next time. */
    private fun writeAsFloat(o: AudioOutput, w: Wire, b: ByteBuffer): Int {
        val from = b.position()
        var taken = 0
        while (true) {
            val frames = minOf((b.remaining() - taken) / w.frame, CHUNK)
            if (frames == 0) return taken
            val n = frames * w.channels
            if (scratch.capacity() < n * 4) scratch = ByteBuffer.allocateDirect(CHUNK * w.channels * 4).order(ByteOrder.nativeOrder())
            scratch.clear()
            var p = from + taken
            repeat(n) {
                val v = (b.get(p).toInt() and 0xff) or ((b.get(p + 1).toInt() and 0xff) shl 8) or (b.get(p + 2).toInt() shl 16)
                scratch.putFloat(v / 8388608f); p += 3
            }
            scratch.flip()
            o.write(scratch, 1, 0)
            val done = scratch.position() / (w.channels * 4)
            pushed += done
            taken += done * w.frame
            if (done < frames) return taken
        }
    }

    override fun play() { playing = true; out?.play() }
    override fun pause() { playing = false; out?.pause() }
    override fun flush() { release(); base = 0; pushed = 0; stopped = false }

    override fun endOfStream(on: Boolean) {
        val o = out ?: return
        // A paused track would drop its tail on stop(); it is asked again while playing.
        if (on && !stopped && playing) { stopped = true; o.stop() }
    }

    // As DefaultAudioSink counts: the same rounding on both sides, or the last frame never counts as played.
    override fun played(): Long {
        val w = wire ?: return 0
        return base + (out?.let { minOf(pushed, Util.durationUsToSampleCount(it.positionUs, w.rate)) } ?: 0)
    }
    override fun written(): Long = base + pushed
    override fun capacity(): Long = out?.bufferSizeInFrames ?: ((wire?.rate ?: 0) / 4L)
    override fun lost() = failed
    override fun active(): IntArray? = null
    override fun setVolumeLevel(level: Float) = false
    override fun inexact() = 0L
    override fun close() { flush(); wire = null }
    fun releaseProvider() { close(); provider.release() }

    private companion object {
        const val TAG = "BuiltinPort"
        const val CHUNK = 4096
        const val RETRY_BUFFER = 1_000_000
    }
}
