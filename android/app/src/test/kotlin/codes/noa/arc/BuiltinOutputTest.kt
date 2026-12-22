package codes.noa.arc

import androidx.media3.common.AudioAttributes
import androidx.media3.common.C
import androidx.media3.common.Format
import androidx.media3.common.MimeTypes
import androidx.media3.common.PlaybackParameters
import androidx.media3.common.util.Util
import androidx.media3.exoplayer.audio.AudioOutput
import androidx.media3.exoplayer.audio.AudioOutputProvider
import androidx.media3.exoplayer.audio.AudioSink
import codes.noa.arc.player.direct.BuiltinOutput
import codes.noa.arc.player.direct.BuiltinPort
import codes.noa.arc.player.direct.DirectHost
import codes.noa.arc.player.direct.DirectStream
import codes.noa.arc.player.muse.MusePlan
import codes.noa.arc.player.muse.OutputCaps
import codes.noa.arc.player.usb.ActiveDac
import codes.noa.arc.player.usb.DacAlt
import codes.noa.arc.player.usb.DacInfo
import codes.noa.arc.player.usb.DacPort
import codes.noa.arc.player.usb.MuseHost
import codes.noa.arc.player.usb.SourceDepth
import codes.noa.arc.player.usb.UsbOutput
import codes.noa.arc.player.usb.UsbRoutingAudioSink
import codes.noa.arc.player.usb.UsbStream
import codes.noa.arc.proto.DspSettings
import codes.noa.arc.proto.ParametricEqSettings
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.BeforeClass
import org.junit.Test
import java.io.ByteArrayOutputStream
import java.lang.reflect.Proxy
import java.nio.ByteBuffer
import java.nio.ByteOrder
import kotlin.random.Random

/**
 * "Bit-perfect output" on the built-in DAC: the bytes and formats that reach the AudioTrack layer are the decoder's own.
 * The fake track keeps AudioTrack's rules (partial writes, nothing after stop(), one track at a time) and throws when
 * they are broken.
 */
class BuiltinOutputTest {
    companion object {
        @BeforeClass @JvmStatic fun load() = codes.noa.arc.muse.jni.MuseNative.loadFrom(System.getProperty("arc.muse.host")!!)
    }

    private class Track(val cfg: AudioOutputProvider.OutputConfig, val chunkFrames: Int, val owner: Tracks) : AudioOutput {
        val bytes = ByteArrayOutputStream()
        val frame = Integer.bitCount(cfg.channelMask) * Util.getByteDepth(cfg.encoding)
        val written get() = bytes.size().toLong() / frame
        var played = 0L; var playing = false; var stopped = false; var released = false; var dead = false; var gain = 1f
        val listeners = mutableListOf<AudioOutput.Listener>()
        override fun play() { check(!released); playing = true }
        override fun pause() { check(!released); playing = false }
        override fun write(buffer: ByteBuffer, encodedAccessUnitCount: Int, presentationTimeUs: Long): Boolean {
            check(!released && !stopped) { "write on a finished track" }
            check(buffer.remaining() % frame == 0) { "half a frame" }
            if (dead) throw AudioOutput.WriteException(-6, true)
            val n = minOf(buffer.remaining().toLong(), maxOf(0, chunkFrames - (written - played)) * frame).toInt()
            val t = ByteArray(n); buffer.get(t); bytes.write(t)
            return !buffer.hasRemaining()
        }
        override fun flush() { error("DefaultAudioSink never flushes a track, it releases it") }
        override fun stop() { check(playing) { "stop() on a paused track drops its tail" }; stopped = true }
        override fun release() { check(!released); released = true; owner.releasing += this }
        override fun setVolume(volume: Float) { gain = volume }
        override fun isOffloadedPlayback() = false
        override fun getAudioSessionId() = 1
        override fun getSampleRate() = cfg.sampleRate
        override fun getBufferSizeInFrames() = chunkFrames.toLong()
        override fun getPositionUs() = Util.sampleCountToDurationUs(played, cfg.sampleRate)
        override fun getPlaybackParameters(): PlaybackParameters = PlaybackParameters.DEFAULT
        override fun isStalled() = false
        override fun addListener(listener: AudioOutput.Listener) { listeners += listener }
        override fun removeListener(listener: AudioOutput.Listener) { listeners -= listener }
        override fun setPlaybackParameters(playbackParams: PlaybackParameters) {}
        override fun setOffloadDelayPadding(delayInFrames: Int, paddingInFrames: Int) {}
        override fun setOffloadEndOfStream() {}
        override fun attachAuxEffect(effectId: Int) {}
        override fun setAuxEffectSendLevel(level: Float) {}
        override fun setPreferredDevice(preferredDevice: android.media.AudioDeviceInfo?) {}
        fun run() { if (playing) { if (played == 0L && written > 0) listeners.toList().forEach { it.onPositionAdvancing(0) }; played = written } }
    }

    private class Tracks(val chunkFrames: Int = 1000) : AudioOutputProvider {
        val all = mutableListOf<Track>()
        val releasing = mutableListOf<Track>()
        var refuse: (Int, Int) -> Boolean = { _, _ -> false }
        val now get() = all.last()
        override fun getFormatSupport(formatConfig: AudioOutputProvider.FormatConfig) = error("not asked: the answer isn't trusted")
        override fun getOutputConfig(c: AudioOutputProvider.FormatConfig): AudioOutputProvider.OutputConfig {
            check(c.enableHighResolutionPcmOutput)
            return AudioOutputProvider.OutputConfig.Builder().setSampleRate(c.format.sampleRate).setEncoding(c.format.pcmEncoding)
                .setChannelMask((1 shl c.format.channelCount) - 1).setBufferSize(4096).setAudioAttributes(c.audioAttributes).build()
        }
        override fun getAudioOutput(config: AudioOutputProvider.OutputConfig): AudioOutput {
            check(releasing.isEmpty() && all.none { !it.released }) { "two tracks at once: the DAC would see both rates" }
            if (refuse(config.sampleRate, config.encoding)) throw AudioOutputProvider.InitializationException()
            return Track(config, chunkFrames, this).also { all += it }
        }
        override fun addListener(listener: AudioOutputProvider.Listener) {}
        override fun removeListener(listener: AudioOutputProvider.Listener) {}
        override fun hasPendingReleases() = releasing.isNotEmpty()
        override fun release() {}
        fun settle() { releasing.clear(); all.lastOrNull()?.takeIf { !it.released }?.run() }
        fun bytes() = ByteArrayOutputStream().also { o -> all.forEach { o.write(it.bytes.toByteArray()) } }.toByteArray()
    }

    private class Direct(var on: Boolean = true) : DirectHost {
        var stream: DirectStream? = null
        var rate = 48000
        override fun allowed() = on
        override fun report(s: DirectStream?) { stream = s }
        override fun androidRate() = rate
    }

    private class Usb : UsbOutput {
        var dac: ActiveDac? = null
        override fun current() = dac?.takeIf { !it.lost && !it.closed }
        override fun reportStream(s: UsbStream?) {}
    }

    /** Takes everything at once; what it is given is kept per configuration. */
    private class UsbPort : DacPort {
        val bytes = ByteArrayOutputStream(); var n = 0L; var frame = 1; var gone = false
        override fun configure(rate: Int, channels: Int, srcBytes: Int, srcFloat: Boolean, srcBits: Int, mode: Int): String? { frame = channels * srcBytes; n = 0; return null }
        override fun active() = intArrayOf(1, 1, 24, 3, 1)
        override fun write(b: ByteBuffer): Int { val t = ByteArray(b.remaining()); b.duplicate().get(t); bytes.write(t); n += t.size / frame; return t.size }
        override fun play() {}
        override fun pause() {}
        override fun flush() { n = 0 }
        override fun endOfStream(on: Boolean) {}
        override fun played() = n
        override fun written() = n
        override fun capacity() = 1000L
        override fun lost() = gone
        override fun setVolumeLevel(level: Float) = true
        override fun inexact() = 0L
        override fun close() {}
    }

    private class Eq : MuseHost {
        var plan: MusePlan? = null
        override fun settings(out: OutputCaps) = DspSettings.DEFAULT.copy(peq = ParametricEqSettings(enabled = true))
        override fun loudness(item: androidx.media3.common.MediaItem?): codes.noa.arc.player.muse.Loudness? = null
        override fun dsdStrategy() = "dop"
        override val generation = 0L
        override fun report(plan: MusePlan?, out: OutputCaps?) { this.plan = plan }
    }

    private class Rig(sdk: Int = 34, on: Boolean = true) {
        val tracks = Tracks(); val direct = Direct(on); val usb = Usb(); val eq = Eq()
        /** What Android's ordinary path got: (format, bytes). */
        val plain = mutableListOf<Pair<Format, ByteArrayOutputStream>>()
        private val default = Proxy.newProxyInstance(AudioSink::class.java.classLoader, arrayOf(AudioSink::class.java)) { _, m, a ->
            when (m.name) {
                "handleBuffer" -> { val b = a[0] as ByteBuffer; val t = ByteArray(b.remaining()); b.get(t); plain.last().second.write(t); true }
                "configure" -> { plain += (a[0] as Format) to ByteArrayOutputStream(); null }
                "getFormatSupport" -> AudioSink.SINK_FORMAT_SUPPORTED_WITH_TRANSCODING
                "supportsFormat", "isEnded" -> true
                "hasPendingData", "getSkipSilenceEnabled" -> false
                "getCurrentPositionUs", "getAudioTrackBufferSizeUs" -> 0L
                else -> null
            }
        } as AudioSink
        val sink = UsbRoutingAudioSink(default, usb, SourceDepth(), eq, direct, BuiltinPort(tracks, direct, sdk))
        fun start(f: Format) { @Suppress("DEPRECATION") sink.configure(f, 0, null); sink.play() }
        fun feed(data: ByteArray, ptsUs: Long = 0) {
            val b = ByteBuffer.allocateDirect(data.size).order(ByteOrder.nativeOrder()).put(data); b.flip()
            var guard = 0
            while (!sink.handleBuffer(b, ptsUs, 1)) { tracks.settle(); check(++guard < 10_000) { "stuck" } }
        }
        fun end() { var guard = 0; do { sink.playToEndOfStream(); tracks.settle(); check(++guard < 10_000) { "never ends" } } while (!sink.isEnded) }
    }

    private fun pcm(rate: Int, enc: Int, ch: Int = 2, delay: Int = 0, padding: Int = 0) = Format.Builder().setSampleMimeType(MimeTypes.AUDIO_RAW)
        .setSampleRate(rate).setChannelCount(ch).setPcmEncoding(enc).setEncoderDelay(delay).setEncoderPadding(padding).build()
    /** Loud from the first sample, so a fade would show. */
    private fun noise(frames: Int, enc: Int, seed: Int = 1) = Random(seed).nextBytes(frames * 2 * Util.getByteDepth(enc))

    @Test fun everyFormatArrivesUntouchedAtItsOwnRateAndDepth() {
        for (rate in listOf(44100, 48000, 88200, 96000, 176400, 192000, 352800, 384000)) for (enc in listOf(C.ENCODING_PCM_16BIT, C.ENCODING_PCM_24BIT, C.ENCODING_PCM_32BIT)) {
            val r = Rig(); r.direct.rate = rate
            assertEquals(AudioSink.SINK_FORMAT_SUPPORTED_DIRECTLY, r.sink.getFormatSupport(pcm(rate, enc)))
            val data = noise(7777, enc)
            r.start(pcm(rate, enc)); r.feed(data); r.end()
            val t = r.tracks.all.single()
            assertEquals(rate to enc, t.cfg.sampleRate to t.cfg.encoding)
            assertEquals(C.SPATIALIZATION_BEHAVIOR_NEVER, t.cfg.audioAttributes.spatializationBehavior)
            assertEquals(1f, t.gain)
            assertArrayEquals("$rate/$enc", data, t.bytes.toByteArray())
            assertTrue(t.stopped)
            assertNull("the EQ of this output's preset must not run", r.eq.plan)
            assertTrue(r.plain.isEmpty())
            assertEquals(DirectStream(rate, Util.getByteDepth(enc) * 8, false, Util.getByteDepth(enc) * 8, rate), r.direct.stream)
            assertEquals(7777 * 1_000_000L / rate, r.sink.getCurrentPositionUs(false), 1L)
        }
    }
    private fun assertEquals(a: Long, b: Long, d: Long) = assertTrue("$a vs $b", Math.abs(a - b) <= d)

    @Test fun beforeAndroid12Float32Carries24BitsExactly() {
        val r = Rig(sdk = 29)
        val data = noise(9000, C.ENCODING_PCM_24BIT)
        r.start(pcm(96000, C.ENCODING_PCM_24BIT)); r.feed(data); r.end()
        val t = r.tracks.all.single()
        assertEquals(C.ENCODING_PCM_FLOAT, t.cfg.encoding)
        val f = ByteBuffer.wrap(t.bytes.toByteArray()).order(ByteOrder.nativeOrder()).asFloatBuffer()
        val back = ByteArray(data.size)
        for (i in 0 until f.capacity()) { val v = (f.get(i).toDouble() * 8388608).toInt(); for (k in 0..2) back[i * 3 + k] = (v shr (8 * k)).toByte() }
        assertArrayEquals(data, back)
        assertTrue(r.direct.stream!!.unchanged)
        // 32-bit integers would lose bits there: the ordinary way, and no claim.
        val r2 = Rig(sdk = 29)
        r2.start(pcm(96000, C.ENCODING_PCM_32BIT)); r2.feed(noise(100, C.ENCODING_PCM_32BIT))
        assertTrue(r2.tracks.all.isEmpty()); assertNull(r2.direct.stream); assertEquals(1, r2.plain.size)
    }

    @Test fun sameFormatIsGaplessAnotherOneReopensAfterTheTail() {
        val r = Rig()
        val a = noise(5000, C.ENCODING_PCM_16BIT, 1); val b = noise(5000, C.ENCODING_PCM_16BIT, 2); val c = noise(5000, C.ENCODING_PCM_24BIT, 3)
        r.start(pcm(44100, C.ENCODING_PCM_16BIT)); r.feed(a)
        r.start(pcm(44100, C.ENCODING_PCM_16BIT)); r.sink.handleDiscontinuity(); r.feed(b, 5000 * 1_000_000L / 44100)
        assertEquals(1, r.tracks.all.size)
        r.start(pcm(96000, C.ENCODING_PCM_24BIT)); r.feed(c); r.end()
        assertEquals(2, r.tracks.all.size)
        assertArrayEquals(a + b, r.tracks.all[0].bytes.toByteArray())
        assertEquals("the old rate plays out before the new one opens", r.tracks.all[0].written, r.tracks.all[0].played)
        assertArrayEquals(c, r.tracks.all[1].bytes.toByteArray())
    }

    @Test fun encoderDelayAndPaddingAreTrimmed() {
        val r = Rig()
        val data = noise(5000, C.ENCODING_PCM_16BIT)
        r.start(pcm(44100, C.ENCODING_PCM_16BIT, delay = 576, padding = 300)); r.feed(data)
        val next = noise(5000, C.ENCODING_PCM_16BIT, 2)
        r.start(pcm(44100, C.ENCODING_PCM_16BIT, delay = 576)); r.feed(next); r.end()
        assertEquals(1, r.tracks.all.size)
        assertArrayEquals(data.copyOfRange(576 * 4, 4700 * 4) + next.copyOfRange(576 * 4, next.size), r.tracks.bytes())
    }

    @Test fun seekStartsAFreshTrackAndPauseKeepsIt() {
        val r = Rig()
        val data = noise(3000, C.ENCODING_PCM_24BIT)
        r.start(pcm(48000, C.ENCODING_PCM_24BIT)); r.feed(data)
        r.sink.pause(); assertFalse(r.tracks.now.playing)
        r.sink.playToEndOfStream(); assertFalse("a paused track isn't stopped", r.tracks.now.stopped)
        r.sink.play(); assertTrue(r.tracks.now.playing); assertEquals(1, r.tracks.all.size)
        r.sink.flush(); assertTrue(r.tracks.now.released)
        r.feed(data, 60_000_000); r.end()
        assertEquals(2, r.tracks.all.size)
        assertArrayEquals(data, r.tracks.now.bytes.toByteArray())
        assertEquals(60_000_000L + 62_500, r.sink.getCurrentPositionUs(false), 1L)
    }

    @Test fun aDeadTrackIsReplacedAndNothingIsSentTwice() {
        val r = Rig()
        val data = noise(3000, C.ENCODING_PCM_16BIT)
        r.start(pcm(48000, C.ENCODING_PCM_16BIT)); r.feed(data)
        r.tracks.now.dead = true
        r.feed(data, 62_500); r.end()
        assertArrayEquals(data + data, r.tracks.bytes())
        assertEquals(125_000L, r.sink.getCurrentPositionUs(false), 1L)
    }

    @Test fun aRefusedFormatPlaysTheOrdinaryWayWithoutAClaimOrAnEq() {
        val r = Rig()
        r.tracks.refuse = { rate, _ -> rate > 192000 }
        val data = noise(3000, C.ENCODING_PCM_16BIT)
        r.start(pcm(384000, C.ENCODING_PCM_16BIT)); r.feed(data)
        assertTrue(r.tracks.all.isEmpty()); assertNull(r.direct.stream)
        assertTrue(r.plain.isNotEmpty())
        assertNull(r.eq.plan?.stages?.firstOrNull { it.type == "parametric_eq" })
        // The next track in a format that works goes out as it is again.
        val ok = noise(3000, C.ENCODING_PCM_24BIT)
        r.start(pcm(96000, C.ENCODING_PCM_24BIT)); r.feed(ok); r.end()
        assertArrayEquals(ok, r.tracks.bytes())
    }

    @Test fun aDepthAndroidRefusesGoesAsFloat() {
        val r = Rig()
        r.tracks.refuse = { _, enc -> enc == C.ENCODING_PCM_24BIT }
        r.start(pcm(96000, C.ENCODING_PCM_24BIT)); r.feed(noise(2000, C.ENCODING_PCM_24BIT)); r.end()
        assertEquals(C.ENCODING_PCM_FLOAT, r.tracks.all.single().cfg.encoding)
    }

    @Test fun theSwitchWorksMidTrackWithoutLosingASample() {
        val r = Rig(on = false)
        val a = noise(3000, C.ENCODING_PCM_16BIT, 1); val b = noise(3000, C.ENCODING_PCM_16BIT, 2); val c = noise(3000, C.ENCODING_PCM_16BIT, 3)
        r.start(pcm(48000, C.ENCODING_PCM_16BIT, delay = 100)); r.feed(a)
        assertTrue("the EQ runs while it is off", r.eq.plan!!.stages.any { it.type == "parametric_eq" })
        r.direct.on = true; r.feed(b, 60_416)
        assertArrayEquals("the encoder delay isn't trimmed twice", b, r.tracks.bytes())
        assertNull(r.eq.plan)
        r.direct.on = false; r.feed(c, 122_916)
        assertEquals(r.tracks.all[0].written, r.tracks.all[0].played)
        assertTrue(r.tracks.all[0].released); assertNull(r.direct.stream)
        assertTrue(r.eq.plan!!.stages.any { it.type == "parametric_eq" })
        assertEquals("float stereo, everything but the EQ's own latency", 2, r.plain.size)
    }

    @Test fun aUsbDacComesFirstAndHandsBackWhenItGoes() {
        val r = Rig()
        val port = UsbPort()
        val info = DacInfo(1, 2, 2, true, product = "DAC", alts = listOf(DacAlt(iface = 1, alt = 1, channels = 2, subslot = 3, bits = 24, pcm = true, rates = listOf(48000))))
        val a = noise(3000, C.ENCODING_PCM_16BIT, 1); val b = noise(3000, C.ENCODING_PCM_16BIT, 2)
        r.start(pcm(48000, C.ENCODING_PCM_16BIT)); r.feed(a)
        r.usb.dac = ActiveDac("usb", info, port, null, 1); r.feed(b, 62_500)
        assertTrue(r.tracks.all.single().released); assertNull(r.direct.stream)
        assertTrue(port.bytes.size() > 0)
        port.gone = true; r.feed(a, 125_000); r.end()
        assertArrayEquals(a, r.tracks.now.bytes.toByteArray())
        assertTrue("never the ordinary way in between", r.plain.isEmpty())
    }

    @Test fun onlyTheDevicesOwnOutputsCount() {
        val o = BuiltinOutput()
        o.setEnabled(true); assertTrue(o.allowed())
        for (t in listOf(2, 3, 4, 5, 6)) { o.setRoute(t); assertTrue("$t", o.allowed()) }
        for (t in listOf(7, 8, 9, 11, 22, 23, 25, 26)) { o.setRoute(t); assertFalse("$t", o.allowed()) }
        o.setRoute(2); o.setEnabled(false); assertFalse(o.allowed())
    }
}
