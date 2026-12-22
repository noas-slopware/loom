package codes.noa.arc

import android.net.Uri
import androidx.media3.common.C
import androidx.media3.common.MediaItem
import androidx.media3.common.MimeTypes
import androidx.media3.common.Player
import androidx.media3.datasource.DefaultDataSource
import androidx.media3.exoplayer.analytics.AnalyticsListener
import androidx.media3.exoplayer.audio.AudioRendererEventListener
import androidx.media3.exoplayer.audio.AudioSink
import androidx.media3.exoplayer.audio.MediaCodecAudioRenderer
import androidx.media3.exoplayer.source.ProgressiveMediaSource
import androidx.media3.extractor.Extractor
import androidx.media3.extractor.flac.FlacExtractor
import androidx.media3.extractor.mkv.MatroskaExtractor
import androidx.media3.extractor.mp4.Mp4Extractor
import androidx.media3.extractor.ogg.OggExtractor
import androidx.media3.extractor.text.SubtitleParser
import androidx.media3.test.utils.FakeTrackOutput
import androidx.media3.test.utils.TestExoPlayerBuilder
import androidx.media3.test.utils.TestUtil
import androidx.media3.test.utils.robolectric.TestPlayerRunHelper
import androidx.test.core.app.ApplicationProvider
import codes.noa.arc.player.OutputCapture
import codes.noa.arc.player.PlayerHub
import codes.noa.arc.player.ResolvedMedia
import codes.noa.arc.player.SegmentDataSource
import codes.noa.arc.player.alac.AlacAudioRenderer
import codes.noa.arc.player.alac.ArcRenderersFactory
import codes.noa.arc.player.flac.FlacAudioRenderer
import codes.noa.arc.player.flac.FlacDecoder
import codes.noa.arc.player.flac.FlacNative
import codes.noa.arc.player.flac.FlacStreamInfo
import codes.noa.arc.proto.HlsPlaylist
import codes.noa.arc.proto.PlaybackInfo
import codes.noa.arc.proto.Quality
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Assume.assumeTrue
import org.junit.BeforeClass
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config
import java.io.ByteArrayOutputStream
import java.io.File
import java.nio.ByteBuffer
import java.nio.ByteOrder
import kotlin.random.Random

/**
 * FLAC through libFLAC (doc 15a). The JNI library is the same source built for this host (Gradle `buildFlacHost`).
 * Every container Media3 reads FLAC from (FLAC, Ogg, Matroska, MP4) must decode bit-identically to the reference
 * `flac -d` (to WAV, whose PCM is left-justified in its container); the test signals are made here with the system
 * `flac` (and FFmpeg for remuxing), nothing binary is committed beyond tests/arc/fixtures/sine-12s.flac. Then the app's
 * renderers: libFLAC ahead of MediaCodec, and a real ExoPlayer through ArcRenderersFactory with what reaches the
 * AudioTrack recorded (OutputCapture).
 */
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [36], application = TestApp::class)
class FlacTest {
    companion object {
        private val tmp = File(System.getProperty("arc.tmp"), "flac").apply { mkdirs() }
        private val fixture = File(System.getProperty("arc.fixtures"), "sine-12s.flac")

        @BeforeClass @JvmStatic fun load() { FlacNative.loadFrom(System.getProperty("arc.flac.host")!!) }

        private fun run(vararg cmd: String): Boolean = runCatching {
            ProcessBuilder(*cmd).redirectErrorStream(true).start().let { p -> p.inputStream.readBytes(); p.waitFor() == 0 }
        }.getOrDefault(false)

        /** Sine plus noise as integers of [bits] bits, interleaved, frames [from] until [from] + [frames]. */
        fun signal(bits: Int, rate: Int, from: Int, frames: Int, ch: Int = 2): IntArray {
            val max = (1 shl (bits - 1)) - 1
            val r = Random(bits * 7919 + from)
            return IntArray(frames * ch) { i ->
                val n = from + i / ch
                val v = 0.6 * kotlin.math.sin(2 * Math.PI * (997.0 + 101 * (i % ch)) * n / rate) + 0.2 * (r.nextDouble() * 2 - 1)
                kotlin.math.round(v * max).toInt().coerceIn(-max - 1, max)
            }
        }

        /** [samples] as a WAV (WAVE_FORMAT_EXTENSIBLE, valid bits [bits], left-justified in [cont] bytes; 8-bit unsigned). */
        fun wav(f: File, samples: IntArray, bits: Int, cont: Int, rate: Int, ch: Int = 2): File {
            val data = ByteBuffer.allocate(samples.size * cont).order(ByteOrder.LITTLE_ENDIAN)
            for (s in samples) {
                if (cont == 1) { data.put((s + 128).toByte()); continue }
                val v = s shl (cont * 8 - bits)
                for (k in 0 until cont) data.put((v ushr (8 * k)).toByte())
            }
            val fmt = ByteBuffer.allocate(40).order(ByteOrder.LITTLE_ENDIAN).putShort(0xFFFE.toShort()).putShort(ch.toShort()).putInt(rate).putInt(rate * ch * cont)
                .putShort((ch * cont).toShort()).putShort((cont * 8).toShort()).putShort(22).putShort(bits.toShort()).putInt(if (ch == 2) 3 else 4)
                .put(byteArrayOf(1, 0, 0, 0, 0, 0, 0x10, 0, 0x80.toByte(), 0, 0, 0xAA.toByte(), 0, 0x38, 0x9B.toByte(), 0x71)).array()
            val body = ByteBuffer.allocate(4 + 8 + fmt.size + 8 + data.capacity()).order(ByteOrder.LITTLE_ENDIAN)
                .put("WAVE".toByteArray()).put("fmt ".toByteArray()).putInt(fmt.size).put(fmt).put("data".toByteArray()).putInt(data.capacity()).put(data.array()).array()
            f.writeBytes(ByteBuffer.allocate(8).order(ByteOrder.LITTLE_ENDIAN).put("RIFF".toByteArray()).putInt(body.size).array() + body)
            return f
        }

        /** The reference encoder on a WAV. */
        fun flac(wav: File, out: File, vararg opts: String): File {
            assumeTrue("flac is needed", run("flac", "-s", "-f", *opts, "-o", out.path, wav.path) && out.exists())
            return out
        }

        /** The same FLAC stream remuxed by FFmpeg (no re-encoding). */
        fun remux(src: File, out: File): File {
            assumeTrue("ffmpeg is needed", run("ffmpeg", "-nostdin", "-hide_banner", "-loglevel", "error", "-y", "-i", src.path, "-map", "0:a", "-c:a", "copy", out.path) && out.exists())
            return out
        }

        /** `flac -d` to WAV: the data chunk (16-bit for 8-bit sources, as this decoder gives them: (u - 128) << 8). */
        fun reference(f: File): ByteArray {
            val out = File(tmp, f.name + ".ref.wav")
            assumeTrue("flac is needed", run("flac", "-s", "-f", "-d", "-o", out.path, f.path))
            val w = out.readBytes()
            var p = 12
            while (String(w, p, 4, Charsets.ISO_8859_1) != "data") p += 8 + ByteBuffer.wrap(w, p + 4, 4).order(ByteOrder.LITTLE_ENDIAN).int
            val len = ByteBuffer.wrap(w, p + 4, 4).order(ByteOrder.LITTLE_ENDIAN).int
            val d = w.copyOfRange(p + 8, p + 8 + len)
            val fmtBits = ByteBuffer.wrap(w, 12 + 8 + 14, 2).order(ByteOrder.LITTLE_ENDIAN).short.toInt()
            if (fmtBits != 8) return d
            return ByteArray(d.size * 2).also { o -> for (i in d.indices) { o[2 * i] = 0; o[2 * i + 1] = ((d[i].toInt() and 0xff) - 128).toByte() } }
        }
    }

    private fun extract(e: Extractor, f: File): FakeTrackOutput {
        val out = TestUtil.extractAllSamplesFromFilePath(e, f.path)
        val t = (0 until out.trackOutputs.size()).map { out.trackOutputs.valueAt(it) }.first { it.lastFormat?.sampleMimeType == MimeTypes.AUDIO_FLAC }
        return t
    }

    /** Samples [from] until [until] through the JNI decoder, one call per sample, as the renderer's decoder does. */
    private fun decode(t: FakeTrackOutput, h: Long, from: Int = 0, until: Int = t.sampleCount, sizes: MutableList<Int>? = null): ByteArray {
        val pcm = ByteArrayOutputStream()
        for (i in from until until) {
            val data = t.getSampleData(i)
            val inBuf = ByteBuffer.allocateDirect(data.size).put(data).also { it.flip() }
            val n = FlacNative.nDecode(h, inBuf, 0, data.size)
            assertTrue("sample $i decodes ($n)", n > 0)
            val o = ByteBuffer.allocateDirect(n)
            assertEquals(n, FlacNative.nTake(h, o, n))
            pcm.write(ByteArray(n).also { o.get(it) })
            sizes?.add(n)
        }
        return pcm.toByteArray()
    }

    private fun decodeAll(t: FakeTrackOutput, sizes: MutableList<Int>? = null): Pair<FlacStreamInfo, ByteArray> {
        val info = FlacStreamInfo.parse(t.lastFormat!!.initializationData.firstOrNull())
        assertNotNull("STREAMINFO from ${t.lastFormat!!.initializationData.map { it.size }}", info)
        val h = FlacNative.nInit(info!!.block); assertTrue(h != 0L)
        try { return info to decode(t, h, sizes = sizes) } finally { FlacNative.nRelease(h) }
    }

    private fun hiResOgg(): File { hiRes(); return flac(File(tmp, "s96-24.wav"), File(tmp, "s96-24.oga"), "--ogg") }

    private fun hiRes(): File = flac(wav(File(tmp, "s96-24.wav"), signal(24, 96000, 0, 96000 * 3), 24, 3, 96000), File(tmp, "s96-24.flac"))

    @Test fun streamInfoFromEveryShapeOfInitializationData() {
        val t = extract(FlacExtractor(), fixture)
        val init = t.lastFormat!!.initializationData.single()
        assertEquals("fLaC + STREAMINFO with its header", 42, init.size)
        val i = FlacStreamInfo.parse(init)!!
        assertEquals(44100, i.sampleRate); assertEquals(2, i.channels); assertEquals(16, i.bitsPerSample); assertEquals(C.ENCODING_PCM_16BIT, i.pcmEncoding)
        val body = init.copyOfRange(8, 42)
        // Matroska's CodecPrivate / MP4's dfLa: more metadata blocks after STREAMINFO.
        assertArrayEquals(body, FlacStreamInfo.parse(init + byteArrayOf(0x84.toByte(), 0, 0, 4, 1, 2, 3, 4))!!.block)
        assertArrayEquals(body, FlacStreamInfo.parse(init.copyOfRange(4, 42))!!.block)
        assertArrayEquals(body, FlacStreamInfo.parse(body)!!.block)
        assertNull(FlacStreamInfo.parse(init.copyOf(30))); assertNull(FlacStreamInfo.parse(null))
        assertNull("not STREAMINFO first", FlacStreamInfo.parse(init.copyOf().also { it[4] = 0x84.toByte() }))
    }

    @Test fun sixteenBitFixtureMatchesFlacD() {
        val (info, ours) = decodeAll(extract(FlacExtractor(), fixture))
        assertEquals(C.ENCODING_PCM_16BIT, info.pcmEncoding)
        val ref = reference(fixture)
        assertEquals(ref.size, ours.size)
        assertArrayEquals(ref, ours)
    }

    @Test fun hiResMatchesFlacDInEveryContainer() {
        val f = hiRes()
        val ref = reference(f)
        assertEquals(96000 * 3 * 2 * 3, ref.size)
        val files = listOf(
            "FLAC" to (FlacExtractor() to f),
            "Ogg FLAC" to (OggExtractor() to hiResOgg()),
            "Matroska" to (MatroskaExtractor(SubtitleParser.Factory.UNSUPPORTED) to remux(f, File(tmp, "s96-24.mka"))),
            "MP4" to (Mp4Extractor(SubtitleParser.Factory.UNSUPPORTED) to remux(f, File(tmp, "s96-24.mp4"))),
        )
        for ((name, ef) in files) {
            val (info, ours) = decodeAll(extract(ef.first, ef.second))
            assertEquals(name, 96000, info.sampleRate); assertEquals(name, 24, info.bitsPerSample); assertEquals(name, C.ENCODING_PCM_24BIT, info.pcmEncoding)
            assertEquals(name, ref.size, ours.size)
            assertArrayEquals(name, ref, ours)
        }
    }

    @Test fun oddDepthsFillTheirContainerLikeFlacD() {
        for ((bits, cont, enc) in listOf(Triple(20, 3, C.ENCODING_PCM_24BIT), Triple(12, 2, C.ENCODING_PCM_16BIT), Triple(8, 1, C.ENCODING_PCM_16BIT))) {
            val f = flac(wav(File(tmp, "s$bits.wav"), signal(bits, 48000, 0, 48000), bits, cont, 48000), File(tmp, "s$bits.flac"))
            val (info, ours) = decodeAll(extract(FlacExtractor(), f))
            assertEquals(bits, info.bitsPerSample); assertEquals(enc, info.pcmEncoding)
            assertArrayEquals("$bits-bit", reference(f), ours)
        }
    }

    @Test fun seekingFlushesAndAddsNoSilence() {
        val t = extract(FlacExtractor(), hiRes())
        val sizes = mutableListOf<Int>()
        val (info, all) = decodeAll(t, sizes)
        val h = FlacNative.nInit(info.block)
        try {
            // Play a part, seek forward (the renderer flushes the decoder), play to the end: the tail must be the reference
            // tail, with nothing padded for the frames skipped (libFLAC 1.5 pads "missing frames" without the flush).
            val head = decode(t, h, 0, 5)
            FlacNative.nFlush(h)
            val from = t.sampleCount / 2
            val tail = decode(t, h, from)
            assertArrayEquals(all.copyOfRange(0, head.size), head)
            assertArrayEquals(all.copyOfRange(sizes.take(from).sum(), all.size), tail)
            // Even without the flush every sample starts clean (the decoder flushes after each one): skipping ahead adds nothing.
            assertArrayEquals(all.copyOfRange(sizes.take(from + 3).sum(), all.size), decode(t, h, from + 3))
        } finally { FlacNative.nRelease(h) }
    }

    @Test fun corruptFramesAreSkippedNotFatal() {
        val t = extract(FlacExtractor(), fixture)
        val info = FlacStreamInfo.parse(t.lastFormat!!.initializationData.single())!!
        val h = FlacNative.nInit(info.block)
        try {
            val bad = t.getSampleData(3).copyOf().also { it[it.size / 2] = (it[it.size / 2].toInt() xor 0x5a).toByte() }
            val b = ByteBuffer.allocateDirect(bad.size).put(bad).also { it.flip() }
            assertTrue(FlacNative.nDecode(h, b, 0, bad.size) >= 0)
            // The next frame decodes as it should.
            val sizes = mutableListOf<Int>()
            val ref = decodeAll(t, sizes).second
            val one = decode(t, h, 4, 5)
            val start = sizes.take(4).sum()
            assertArrayEquals(ref.copyOfRange(start, start + one.size), one)
        } finally { FlacNative.nRelease(h) }
    }

    @Test fun flacGoesToLibflacAheadOfMediaCodec() {
        val ctx = ApplicationProvider.getApplicationContext<android.content.Context>()
        val h = android.os.Handler(android.os.Looper.getMainLooper())
        val r = ArcRenderersFactory(ctx).createRenderers(h, object : androidx.media3.exoplayer.video.VideoRendererEventListener {}, object : AudioRendererEventListener {}, { }, { })
        val audio = r.filter { it.trackType == C.TRACK_TYPE_AUDIO }
        val flacAt = audio.indexOfFirst { it is FlacAudioRenderer }
        assertTrue(audio.first() is AlacAudioRenderer)
        assertTrue("FLAC renderer at $flacAt", flacAt in 1 until audio.indexOfFirst { it is MediaCodecAudioRenderer })
        // Every container's FLAC format is claimed, and the first audio renderer that handles it is libFLAC's.
        val formats = listOf(extract(FlacExtractor(), fixture), extract(OggExtractor(), hiResOgg())).map { it.lastFormat!! }
        for (f in formats) {
            val first = audio.first { (it.capabilities.supportsFormat(f) and 0x7) == C.FORMAT_HANDLED }
            assertTrue("${f.sampleMimeType} ${f.sampleRate} -> ${first.name}", first is FlacAudioRenderer)
        }
    }

    // ---- end to end: ExoPlayer with the app's renderers, what reaches the AudioTrack recorded ----

    private class Played(val decoders: List<String>, val tracks: List<AudioSink.AudioTrackConfig>, val pcm: ByteArray)

    private fun play(source: (android.content.Context) -> androidx.media3.exoplayer.source.MediaSource): Played {
        val ctx = ApplicationProvider.getApplicationContext<android.content.Context>()
        val cap = OutputCapture.dir(ctx).apply { deleteRecursively(); mkdirs() }
        File(cap, "on").createNewFile()
        val decoders = mutableListOf<String>(); val tracks = mutableListOf<AudioSink.AudioTrackConfig>()
        val player = TestExoPlayerBuilder(ctx).setRenderersFactory(ArcRenderersFactory(ctx)).build()
        player.addAnalyticsListener(object : AnalyticsListener {
            override fun onAudioDecoderInitialized(eventTime: AnalyticsListener.EventTime, decoderName: String, initializedTimestampMs: Long, initializationDurationMs: Long) { decoders += decoderName }
            override fun onAudioTrackInitialized(eventTime: AnalyticsListener.EventTime, audioTrackConfig: AudioSink.AudioTrackConfig) { tracks += audioTrackConfig }
        })
        try {
            player.setMediaSource(source(ctx)); player.prepare(); player.play()
            TestPlayerRunHelper.run(player).untilState(Player.STATE_ENDED)
            assertNull(player.playerError)
        } finally { player.release() }
        val raws = cap.listFiles { f -> f.name.endsWith(".raw") }!!.sortedBy { it.name }
        File(cap, "on").delete()
        return Played(decoders, tracks, raws.fold(ByteArray(0)) { a, f -> a + f.readBytes() })
    }

    /**
     * [got] (what reached the AudioTrack) against [want], sample by sample. DefaultAudioSink ramps the volume up over
     * the first milliseconds after a start, so only that start may differ, and there only by a gain below 1.
     */
    private fun assertPlayedAsIs(want: DoubleArray, got: DoubleArray, rate: Int, ch: Int) {
        assertEquals(want.size, got.size)
        val lastDiff = want.indices.lastOrNull { want[it] != got[it] } ?: -1
        assertTrue("differs up to sample $lastDiff, beyond the start ramp", lastDiff < rate / 20 * ch)
        for (i in 0..lastDiff) assertTrue("ramp sample $i: ${got[i]} vs ${want[i]}", kotlin.math.abs(got[i]) <= kotlin.math.abs(want[i]) && got[i] * want[i] >= 0)
    }

    private fun s16(b: ByteArray) = ByteBuffer.wrap(b).order(ByteOrder.LITTLE_ENDIAN).asShortBuffer().let { s -> DoubleArray(s.remaining()) { s.get(it).toDouble() } }

    @Test fun aFlacFilePlaysThroughLibflacAsIntegers() {
        val p = play { ctx -> ProgressiveMediaSource.Factory(DefaultDataSource.Factory(ctx)).createMediaSource(MediaItem.fromUri(Uri.fromFile(fixture))) }
        assertEquals(listOf(FlacDecoder.NAME), p.decoders.distinct())
        // 16-bit stays 16-bit integers all the way to the AudioTrack (MediaCodec with float output would make it float).
        assertEquals(listOf(C.ENCODING_PCM_16BIT), p.tracks.map { it.encoding }.distinct())
        assertPlayedAsIs(s16(reference(fixture)), s16(p.pcm), 44100, 2)
    }

    @Test fun aHiResFlacFilePlaysThroughLibflac() {
        val f = hiRes()
        val p = play { ctx -> ProgressiveMediaSource.Factory(DefaultDataSource.Factory(ctx)).createMediaSource(MediaItem.fromUri(Uri.fromFile(f))) }
        assertEquals(listOf(FlacDecoder.NAME), p.decoders.distinct())
        // The renderer hands 24-bit integers to the sink; Android's mixer gets float from DefaultAudioSink's own conversion.
        assertEquals(listOf(C.ENCODING_PCM_FLOAT), p.tracks.map { it.encoding }.distinct())
        // Each 24-bit integer becomes exactly v / 2^23 (float holds 24 bits).
        val ref = reference(f)
        val want = DoubleArray(ref.size / 3) { i -> ((ref[3 * i].toInt() and 0xff) or ((ref[3 * i + 1].toInt() and 0xff) shl 8) or (ref[3 * i + 2].toInt() shl 16)) / 8388608.0 }
        val fb = ByteBuffer.wrap(p.pcm).order(ByteOrder.nativeOrder()).asFloatBuffer()
        assertPlayedAsIs(want, DoubleArray(fb.remaining()) { fb.get(it).toDouble() }, 96000, 2)
    }

    @Test fun oggFlacHlsSegmentsJoinWithoutAGap() {
        // The Core's cd-quality HLS: standalone Ogg FLAC segments (granules from 0 each), joined by PlayerHub into one item.
        val seg = 44100 * 2
        val pcm = signal(16, 44100, 0, seg * 3)
        val uris = (0 until 3).map { k ->
            val w = wav(File(tmp, "hls$k.wav"), pcm.copyOfRange(k * seg * 2, (k + 1) * seg * 2), 16, 2, 44100)
            Uri.fromFile(flac(w, File(tmp, "hls$k.oga"), "--ogg")).toString()
        }
        val hls = HlsPlaylist(null, 2.0, uris.map { HlsPlaylist.Segment(2.0, it) }, "")
        val r = ResolvedMedia("t", null, hls, PlaybackInfo(), Quality.Cd)
        val p = play { ctx ->
            val segs = SegmentDataSource.Factory(DefaultDataSource.Factory(ctx))
            PlayerHub.mediaSourceFor(ProgressiveMediaSource.Factory(segs), segs, MediaItem.Builder().setMediaId("t").build(), r)
        }
        assertEquals(listOf(FlacDecoder.NAME), p.decoders.distinct())
        assertEquals("one AudioTrack for the whole item", 1, p.tracks.size)
        // Every sample once, in order, across both joins (only the start ramp of DefaultAudioSink differs).
        assertPlayedAsIs(DoubleArray(pcm.size) { pcm[it].toDouble() }, s16(p.pcm), 44100, 2)
    }
}
