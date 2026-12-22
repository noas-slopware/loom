package codes.noa.arc

import androidx.media3.common.C
import androidx.media3.common.MimeTypes
import androidx.media3.decoder.DecoderInputBuffer
import androidx.media3.exoplayer.audio.AudioRendererEventListener
import androidx.media3.exoplayer.audio.DefaultAudioSink
import androidx.media3.exoplayer.audio.MediaCodecAudioRenderer
import androidx.media3.extractor.mp4.Mp4Extractor
import androidx.media3.extractor.text.SubtitleParser
import androidx.media3.test.utils.FakeExtractorOutput
import androidx.media3.test.utils.FakeTrackOutput
import androidx.media3.test.utils.TestUtil
import androidx.test.core.app.ApplicationProvider
import codes.noa.arc.player.alac.AlacAudioRenderer
import codes.noa.arc.player.alac.AlacConfig
import codes.noa.arc.player.alac.AlacDecoder
import codes.noa.arc.player.alac.AlacNative
import codes.noa.arc.player.alac.ArcRenderersFactory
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
import java.io.File
import java.nio.ByteBuffer
import java.nio.ByteOrder

/**
 * ALAC through Apple's reference decoder (doc 15). The JNI library is the same source built for this host (Gradle
 * `buildAlacHost`). Ordinary files made by FFmpeg's encoder must decode bit-exactly like FFmpeg decodes them; her private
 * repro file (FFmpeg fails at about 2:31) must decode to the end. MP4 parsing is Media3's own Mp4Extractor, as in the app.
 */
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [36], application = TestApp::class)
class AlacTest {
    companion object {
        private val tmp = File(System.getProperty("arc.tmp"), "alac").apply { mkdirs() }
        private fun ffmpeg(vararg a: String): Boolean = runCatching {
            ProcessBuilder(listOf("ffmpeg", "-nostdin", "-hide_banner", "-loglevel", "error", "-y") + a).redirectErrorStream(true).start()
                .let { p -> p.inputStream.readBytes(); p.waitFor() == 0 }
        }.getOrDefault(false)

        @BeforeClass @JvmStatic fun load() { AlacNative.loadFrom(System.getProperty("arc.alac.host")!!) }

        /** An FFmpeg-encoded ALAC file: tones plus noise, so every predictor path gets work. */
        fun make(name: String, vararg enc: String): File {
            val f = File(tmp, name)
            if (!f.exists()) assumeTrue("ffmpeg is needed", ffmpeg("-f", "lavfi", "-i", "sine=f=440:d=6:sample_rate=44100", "-f", "lavfi", "-i", "anoisesrc=d=6:a=0.3:sample_rate=44100",
                "-filter_complex", "[0][1]amerge=inputs=2", *enc, "-c:a", "alac", f.path))
            return f
        }
        /** FFmpeg's decode, read from its stdout: nothing derived from the input (her private file included) is written anywhere. */
        fun pcm(file: File, fmt: String, vararg limit: String): ByteArray {
            val p: Process? = runCatching<Process> { ProcessBuilder(listOf("ffmpeg", "-nostdin", "-hide_banner", "-loglevel", "quiet", "-i", file.path) + limit + listOf("-f", fmt, "pipe:1"))
                .redirectError(ProcessBuilder.Redirect.to(File("/dev/null"))).start() }.getOrNull()
            assumeTrue("ffmpeg is needed", p != null)
            val b = p!!.inputStream.readBytes(); p.waitFor()
            return b
        }
    }

    private fun extract(f: File): FakeTrackOutput {
        val out: FakeExtractorOutput = TestUtil.extractAllSamplesFromFilePath(Mp4Extractor(SubtitleParser.Factory.UNSUPPORTED), f.path)
        return out.trackOutputs.valueAt(0)
    }

    /** Every sample through the JNI decoder directly; returns the PCM and the frame count of each packet. */
    private fun decodeAll(t: FakeTrackOutput, from: Int = 0, count: Int = t.sampleCount - from): Pair<ByteArray, List<Int>> {
        val cookie = t.lastFormat!!.initializationData.first()
        val h = AlacNative.nInit(cookie); assertTrue(h != 0L)
        val c = AlacConfig.parse(cookie)!!
        val outBuf = ByteBuffer.allocateDirect(c.outputBufferSize)
        val pcm = java.io.ByteArrayOutputStream(); val frames = ArrayList<Int>()
        try {
            for (i in from until from + count) {
                val data = t.getSampleData(i)
                val inBuf = ByteBuffer.allocateDirect(data.size).put(data).also { it.flip() }
                val n = AlacNative.nDecode(h, inBuf, data.size, outBuf, outBuf.capacity())
                assertTrue("packet $i decodes ($n)", n > 0)
                frames += n
                val b = ByteArray(n * c.channels * c.bytesPerSample); outBuf.position(0); outBuf.get(b); pcm.write(b)
            }
        } finally { AlacNative.nRelease(h) }
        return pcm.toByteArray() to frames
    }

    @Test fun cookieParsing() {
        val cfg = byteArrayOf(0, 0, 16, 0, 0, 16, 40, 10, 14, 2, 0, 255.toByte(), 0, 0, 0x30, 0, 0, 0x10, 0, 0, 0, 0, 0xAC.toByte(), 0x44)
        fun atom(tag: String, body: ByteArray, extra: Int = 4) = ByteBuffer.allocate(8 + extra + body.size).putInt(8 + extra + body.size).put(tag.toByteArray()).put(ByteArray(extra)).put(body).array()
        val plain = AlacConfig.parse(cfg)!!
        assertEquals(AlacConfig(4096, 16, 2, 44100, 0x3000), plain)
        assertEquals(C.ENCODING_PCM_16BIT, plain.pcmEncoding); assertEquals(4096 * 2 * 2, plain.outputBufferSize)
        assertEquals(plain, AlacConfig.parse(atom("alac", cfg)))
        assertEquals(plain, AlacConfig.parse(ByteBuffer.allocate(12).putInt(12).put("frma".toByteArray()).put("alac".toByteArray()).array() + atom("alac", cfg)))
        assertEquals(C.ENCODING_PCM_24BIT, plain.copy(bitDepth = 20).pcmEncoding)
        assertNull(AlacConfig.parse(cfg.copyOf(20))); assertNull(AlacConfig.parse(null))
    }

    @Test fun sixteenBitMatchesFfmpeg() {
        val f = make("tone16.m4a")
        val t = extract(f)
        assertEquals(MimeTypes.AUDIO_ALAC, t.lastFormat!!.sampleMimeType)
        val (ours, frames) = decodeAll(t)
        val ref = pcm(f, "s16le")
        assertEquals(ref.size, ours.size)
        assertArrayEquals(ref, ours)
        assertTrue(frames.dropLast(1).all { it == AlacConfig.parse(t.lastFormat!!.initializationData.first())!!.frameLength })
    }

    @Test fun twentyFourBitMatchesFfmpeg() {
        val f = make("tone24.m4a", "-sample_fmt", "s32p", "-bits_per_raw_sample", "24")
        val t = extract(f)
        assertEquals(24, AlacConfig.parse(t.lastFormat!!.initializationData.first())!!.bitDepth)
        val (ours, _) = decodeAll(t)
        // FFmpeg gives 24-bit ALAC as s32 with the sample in the top 24 bits; Apple's decoder packs 3 bytes.
        val ref = ByteBuffer.wrap(pcm(f, "s32le")).order(ByteOrder.LITTLE_ENDIAN)
        assertEquals(ref.remaining() / 4 * 3, ours.size)
        for (i in 0 until ref.remaining() / 4) {
            val v = ref.getInt(i * 4) shr 8
            val o = (ours[i * 3].toInt() and 0xff) or ((ours[i * 3 + 1].toInt() and 0xff) shl 8) or (ours[i * 3 + 2].toInt() shl 16)
            if (v != o) throw AssertionError("sample $i: $o != $v")
        }
    }

    @Test fun packetsAreIndependentSoSeekingWorks() {
        val t = extract(make("tone16.m4a"))
        val (all, frames) = decodeAll(t)
        val from = t.sampleCount / 2
        val (tail, _) = decodeAll(t, from)
        val offset = frames.take(from).sum() * 2 * 2
        assertArrayEquals(all.copyOfRange(offset, all.size), tail)
    }

    @Test fun mediaDecoderPathMatchesTheJniPath() {
        val t = extract(make("tone16.m4a"))
        val (ref, _) = decodeAll(t)
        val d = AlacDecoder(t.lastFormat!!.initializationData.first())
        val out = java.io.ByteArrayOutputStream()
        try {
            var next = 0
            while (out.size() < ref.size) {
                if (next < t.sampleCount) d.dequeueInputBuffer()?.let { inBuf ->
                    val data = t.getSampleData(next)
                    inBuf.ensureSpaceForWrite(data.size); inBuf.data!!.put(data); inBuf.timeUs = t.getSampleTimeUs(next); inBuf.flip(); d.queueInputBuffer(inBuf); next++
                }
                d.dequeueOutputBuffer()?.let { o -> val b = ByteArray(o.data!!.remaining()); o.data!!.get(b); out.write(b); o.release() }
            }
        } finally { d.release() }
        assertArrayEquals(ref, out.toByteArray())
    }

    @Test fun alacGoesToAppleDecoderAheadOfMediaCodecAndNeverFfmpeg() {
        val ctx = ApplicationProvider.getApplicationContext<android.content.Context>()
        val h = android.os.Handler(android.os.Looper.getMainLooper())
        val r = ArcRenderersFactory(ctx).createRenderers(h, object : androidx.media3.exoplayer.video.VideoRendererEventListener {}, object : AudioRendererEventListener {}, { }, { })
        val audio = r.filter { it.trackType == C.TRACK_TYPE_AUDIO }
        assertTrue(audio.first() is AlacAudioRenderer)
        assertTrue(audio.indexOfFirst { it is MediaCodecAudioRenderer } > 0)
        assertTrue(r.none { it.javaClass.name.contains("ffmpeg", ignoreCase = true) })
        val f = extract(make("tone16.m4a")).lastFormat!!
        assertEquals(C.FORMAT_HANDLED, audio.first().capabilities.supportsFormat(f) and 0x7)
        val sink = DefaultAudioSink.Builder(ctx).build()
        assertEquals(C.FORMAT_HANDLED, AlacAudioRenderer(null, null, sink).supportsFormat(f) and 0x7)
    }

    /** Her library track (private, never in the repo): FFmpeg stops at about 2:31, Apple's decoder must reach the end. */
    @Test fun privateReproDecodesToTheEnd() {
        val path = System.getProperty("arc.alac.private").orEmpty()
        assumeTrue("private repro file not present", path.isNotEmpty() && File(path).exists())
        val f = File(path)
        val t = extract(f)
        val c = AlacConfig.parse(t.lastFormat!!.initializationData.first())!!
        val (ours, frames) = decodeAll(t)
        assertEquals(t.sampleCount, frames.size)
        assertTrue(frames.dropLast(1).all { it == c.frameLength })
        val seconds = frames.sum().toDouble() / c.sampleRate
        assertTrue("decoded ${"%.1f".format(seconds)} s", seconds > 160)
        // FFmpeg drops the packets it cannot decode and goes on. Every packet it does decode must equal Apple's output,
        // in order; the packets it drops are the ones only Apple's decoder handles.
        assumeTrue(c.bitDepth == 16)
        val ref = pcm(f, "s16le")
        var r = 0; var dropped = 0; var at = 0
        for (n in frames) {
            val len = n * c.channels * 2
            if (r + len <= ref.size && java.util.Arrays.equals(ref, r, r + len, ours, at, at + len)) r += len else dropped++
            at += len
        }
        assertEquals("all of FFmpeg's output matched", ref.size, r)
        assertTrue("FFmpeg failed on $dropped packets here", dropped in 1..frames.size / 20)
        System.out.println("ALAC repro: ${frames.size} packets, ${"%.1f".format(seconds)} s decoded by Apple's decoder; FFmpeg dropped $dropped")
    }
}
