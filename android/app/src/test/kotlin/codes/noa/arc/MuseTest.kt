package codes.noa.arc

import androidx.media3.common.C
import androidx.media3.common.Format
import androidx.media3.common.MimeTypes
import androidx.media3.extractor.Extractor
import androidx.media3.extractor.PositionHolder
import androidx.media3.test.utils.FakeExtractorInput
import androidx.media3.extractor.ExtractorOutput
import androidx.media3.extractor.SeekMap
import androidx.media3.extractor.TrackOutput
import androidx.media3.common.DataReader
import androidx.media3.common.util.ParsableByteArray
import codes.noa.arc.player.dsd.DffExtractor
import codes.noa.arc.player.dsd.DsdExtractor
import codes.noa.arc.player.dsd.DsfExtractor
import codes.noa.arc.player.muse.Loudness
import codes.noa.arc.player.muse.MIME_DSD
import codes.noa.arc.muse.jni.MuseChain
import codes.noa.arc.muse.jni.MuseFmt
import codes.noa.arc.muse.jni.MuseNative
import codes.noa.arc.muse.jni.MuseParams
import codes.noa.arc.player.muse.MusePlanner
import codes.noa.arc.player.muse.OutputCaps
import codes.noa.arc.proto.CrossfeedSettings
import codes.noa.arc.proto.DspSettings
import codes.noa.arc.proto.EqBand
import codes.noa.arc.proto.HeadroomSettings
import codes.noa.arc.proto.LevelingSettings
import codes.noa.arc.proto.ParametricEqSettings
import codes.noa.arc.proto.levelingGainDb
import com.sun.jna.Library
import com.sun.jna.Native
import com.sun.jna.Pointer
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.BeforeClass
import org.junit.Test
import java.io.File
import java.nio.ByteBuffer
import java.nio.ByteOrder
import kotlin.math.PI
import kotlin.math.abs
import kotlin.math.log10
import kotlin.math.sin
import kotlin.math.sqrt

/**
 * MUSE (docs/arc-protocol.md 19) on the host build of libarcmuse: the planner, the native chain (crossfeed against the
 * system libbs2b, SRC, dither, DSD to PCM) and the DSF/DFF extractors on fixtures written from the format specs.
 */
class MuseTest {
    companion object {
        @BeforeClass @JvmStatic fun load() { MuseNative.loadFrom(System.getProperty("arc.muse.host")!!) }
        val FIX = File(System.getProperty("arc.fixtures")!!)
    }

    private fun pcm(rate: Int, enc: Int, ch: Int = 2) = Format.Builder().setSampleMimeType(MimeTypes.AUDIO_RAW).setSampleRate(rate)
        .setChannelCount(ch).setPcmEncoding(enc).build()
    private fun dac(rates: List<Int>, bits: Int) = OutputCaps(true, rates, bits, dop = { it in rates && bits >= 24 })

    /** Runs [input] (interleaved bytes) through a chain, drained; output bytes. */
    private fun run(p: MuseParams, input: ByteArray): ByteArray {
        MuseChain(p).use { c ->
            val inb = ByteBuffer.allocateDirect(input.size).order(ByteOrder.LITTLE_ENDIAN).put(input).flip() as ByteBuffer
            val out = java.io.ByteArrayOutputStream()
            val ob = ByteBuffer.allocateDirect(1 shl 16)
            fun pull() { while (c.pending() > 0) { ob.clear(); c.read(ob); ob.flip(); val t = ByteArray(ob.remaining()); ob.get(t); out.write(t) } }
            while (inb.hasRemaining()) { val lim = inb.limit(); inb.limit(minOf(lim, inb.position() + 8192 * p.inFrameBytes)); c.process(inb); inb.limit(lim); pull() }
            c.drain(); pull()
            return out.toByteArray()
        }
    }

    private fun floats(b: ByteArray): FloatArray { val bb = ByteBuffer.wrap(b).order(ByteOrder.LITTLE_ENDIAN); return FloatArray(b.size / 4) { bb.getFloat() } }
    private fun floatBytes(f: FloatArray): ByteArray { val bb = ByteBuffer.allocate(f.size * 4).order(ByteOrder.LITTLE_ENDIAN); f.forEach { bb.putFloat(it) }; return bb.array() }

    /** Frequency (zero crossings) and RMS in dBFS of channel [ch] of interleaved stereo, over the middle 80 %. */
    private fun tone(x: DoubleArray, ch: Int, rate: Int): Pair<Double, Double> {
        val n = x.size / 2; val a = n / 10; val b = n - n / 10
        var first = -1; var last = -1; var k = 0; var rms = 0.0
        for (i in a until b - 1) {
            val u = x[2 * i + ch]; val v = x[2 * (i + 1) + ch]; rms += u * u
            if (u < 0 && v >= 0) { if (first < 0) first = i; last = i; k++ }
        }
        return (k - 1).toDouble() * rate / (last - first) to 10 * log10(rms / (b - a - 1))
    }

    @Test fun pickRateMatchesTheNativeRule() {
        val lists = listOf(listOf(44100, 48000, 96000, 192000), listOf(48000), listOf(48000, 96000), listOf(44100, 88200, 176400), listOf(6000), listOf(32000, 44100))
        for (src in listOf(44100, 48000, 88200, 96000, 176400, 192000, 352800, 8000)) for (l in lists) for (mode in 0..3) {
            val k = MusePlanner.pickRate(src, l, mode, 48000)
            assertEquals("src $src rates $l mode $mode", MuseNative.nPickRate(src, l.toIntArray(), mode, 48000), k)
        }
        assertEquals(48000, MusePlanner.pickRate(44100, listOf(48000), 0, 0))
        assertEquals(88200, MusePlanner.pickRate(176400, listOf(44100, 88200, 48000, 96000), 0, 0))   // nothing above: the family's highest
        assertEquals(192000, MusePlanner.pickRate(176400, listOf(44100, 48000, 192000), 0, 0))
        assertEquals(176400, MusePlanner.pickRate(44100, listOf(44100, 48000, 88200, 96000, 176400, 192000), 2, 0))
    }

    @Test fun bypassWhenNothingNeedsChanging() {
        val d = DspSettings.DEFAULT
        assertNull(MusePlanner.plan(d, pcm(44100, C.ENCODING_PCM_16BIT), 0, OutputCaps.ANDROID, null).chain)
        assertNull(MusePlanner.plan(d, pcm(96000, C.ENCODING_PCM_24BIT), 0, dac(listOf(44100, 48000, 96000), 24), null).chain)
        // 5a: the DAC can't take it -> converted for the DAC (rate, then depth), never the phone.
        val p = MusePlanner.plan(d, pcm(44100, C.ENCODING_PCM_24BIT), 0, dac(listOf(48000, 96000), 24), null).chain!!
        assertEquals(48000, p.outRate); assertEquals(MuseFmt.S24, p.outFmt)
        val q = MusePlanner.plan(d, pcm(48000, C.ENCODING_PCM_32BIT), 0, dac(listOf(48000), 24), null).chain!!
        assertEquals(0, q.outRate); assertEquals(24, q.outBits)
        // DSD: DoP to a DAC that takes the DoP rate, DSD to PCM otherwise.
        val dsd = Format.Builder().setSampleMimeType(MIME_DSD).setSampleRate(2822400).setChannelCount(2).build()
        assertEquals(1, MusePlanner.plan(d, dsd, 0, dac(listOf(176400), 24), null).dsdDirect)
        assertEquals(2, MusePlanner.plan(d, dsd, 0, dac(listOf(176400), 24), null, "dcs").dsdDirect)
        val conv = MusePlanner.plan(d, dsd, 0, dac(listOf(48000, 96000), 24), null).chain!!
        assertEquals(MuseFmt.DSD, conv.inFmt); assertEquals(96000, conv.outRate)
    }

    @Test fun headroomAndLevelingFollowTheEngine() {
        val peq = ParametricEqSettings(true, -1.0, listOf(EqBand("peak_dip", true, 1000, 7.5, 1.0, 6)))
        assertEquals(6.5, DspSettings(peq = peq).withDefaults().headroomDb(), 1e-9)           // max(3, 7.5 - 1)
        assertEquals(3.0, DspSettings(peq = peq.copy(bands = listOf(EqBand("peak_dip", true, 1000, 1.0)))).headroomDb(), 1e-9)
        assertEquals(0.5, DspSettings(crossfeed = CrossfeedSettings(true)).headroomDb(), 1e-9)
        assertEquals(0.0, DspSettings.DEFAULT.headroomDb(), 1e-9)
        assertEquals(4.0, DspSettings(headroom = HeadroomSettings("manual", -4.0), peq = peq).headroomDb(), 1e-9)
        val lev = LevelingSettings(true, "track", -5.0, -14.0)
        assertEquals(-3.0, levelingGainDb(lev, -12.0, -1.0).first, 1e-9)    // -12 - 14 + 23
        assertEquals(1.0, levelingGainDb(lev, -6.0, -1.0).first, 1e-9)      // +3 boost limited by the -1 dB peak
        assertEquals(-5.0 to true, levelingGainDb(lev, null, null))
        val plan = MusePlanner.plan(DspSettings(leveling = lev), pcm(44100, C.ENCODING_PCM_16BIT), 0, OutputCaps.ANDROID, Loudness(-12.0, -1.0, -9.0, -0.5))
        assertEquals(-3.0, plan.chain!!.gainDb, 1e-9)
        assertTrue(plan.stages.any { it.type == "volume_leveling" && it.detail == "-3.0dB" })
    }

    interface Bs2b : Library {
        fun bs2b_open(): Pointer
        fun bs2b_set_srate(p: Pointer, r: Int)
        fun bs2b_set_level_fcut(p: Pointer, f: Int)
        fun bs2b_set_level_feed(p: Pointer, f: Int)
        fun bs2b_cross_feed_d(p: Pointer, s: DoubleArray, n: Int)
        fun bs2b_close(p: Pointer)
    }

    @Test fun crossfeedIsLibbs2b() {
        val lib = Native.load("bs2b", Bs2b::class.java)
        val n = 4096
        val x = FloatArray(2 * n) { i -> (0.3 * sin(i * 0.0137 + (i % 2) * 1.7) + 0.1 * sin(i * 0.31)).toFloat() }
        val p = MuseParams(44100, 2, MuseFmt.F32, crossfeed = true, cfFreq = 700.0, cfFeedDb = 4.5)
        val ours = floats(run(p, floatBytes(x)))
        val b = lib.bs2b_open()
        lib.bs2b_set_srate(b, 44100); lib.bs2b_set_level_fcut(b, 700); lib.bs2b_set_level_feed(b, 45)
        val d = DoubleArray(2 * n) { x[it].toDouble() }
        lib.bs2b_cross_feed_d(b, d, n)
        lib.bs2b_close(b)
        var max = 0.0
        for (i in d.indices) max = maxOf(max, abs(d[i] - ours[i]))
        assertTrue("max deviation $max", max < 1e-6)
    }

    @Test fun sampleRateConversionKeepsToneLevelAndLength() {
        val n = 88200
        val x = FloatArray(2 * n) { i -> (0.5 * sin(2 * PI * (if (i % 2 == 0) 1000.0 else 1500.0) * (i / 2) / 44100)).toFloat() }
        val out = floats(run(MuseParams(44100, 2, MuseFmt.F32, outRate = 48000), floatBytes(x)))
        assertEquals(96000.0, out.size / 2.0, 2.0)
        val y = DoubleArray(out.size) { out[it].toDouble() }
        val (f0, l0) = tone(y, 0, 48000); val (f1, l1) = tone(y, 1, 48000)
        assertEquals(1000.0, f0, 0.5); assertEquals(1500.0, f1, 0.5)
        assertEquals(-9.031, l0, 0.02); assertEquals(-9.031, l1, 0.02)
    }

    @Test fun integerOutputIsTpdfDithered() {
        val n = 48000
        val ideal = DoubleArray(2 * n) { i -> 0.5 * sin(2 * PI * 997.0 * (i / 2) / 48000 + 0.01) }
        val out = run(MuseParams(48000, 2, MuseFmt.F32, outFmt = MuseFmt.S16, outBits = 16), floatBytes(FloatArray(2 * n) { ideal[it].toFloat() }))
        val bb = ByteBuffer.wrap(out).order(ByteOrder.LITTLE_ENDIAN)
        var sum = 0.0; var sq = 0.0
        for (i in 0 until 2 * n) { val e = bb.getShort().toDouble() - ideal[i].toFloat() * 32768.0; sum += e; sq += e * e }
        val mean = sum / (2 * n); val rms = sqrt(sq / (2 * n))
        assertTrue("mean $mean", abs(mean) < 0.02)
        assertTrue("rms $rms LSB (TPDF +-1 LSB is 0.5)", rms in 0.45..0.56)
    }

    /** Collects one track's format, samples and times (plain JVM: no SparseArray). */
    private class Collect : ExtractorOutput, TrackOutput {
        var format: Format? = null; var seekMap: SeekMap? = null
        val data = java.io.ByteArrayOutputStream(); val times = ArrayList<Long>()
        override fun track(id: Int, type: Int): TrackOutput = this
        override fun endTracks() {}
        override fun seekMap(seekMap: SeekMap) { this.seekMap = seekMap }
        override fun format(format: Format) { this.format = format }
        override fun sampleData(input: DataReader, length: Int, allowEndOfInput: Boolean, sampleDataPart: Int): Int {
            val b = ByteArray(length); val n = input.read(b, 0, length); if (n > 0) data.write(b, 0, n); return n
        }
        override fun sampleData(data: ParsableByteArray, length: Int, sampleDataPart: Int) { this.data.write(data.data, data.position, length) }
        override fun sampleMetadata(timeUs: Long, flags: Int, size: Int, offset: Int, cryptoData: TrackOutput.CryptoData?) { times += timeUs }
    }

    private fun extract(e: DsdExtractor, file: String): Pair<Format, ByteArray> {
        val input = FakeExtractorInput.Builder().setData(File(FIX, file).readBytes()).build()
        val out = Collect()
        e.init(out)
        val ph = PositionHolder()
        while (e.read(input, ph) == Extractor.RESULT_CONTINUE) Unit
        assertEquals(0L, out.times.first())
        assertEquals(250_000L, out.seekMap!!.durationUs)
        return out.format!! to out.data.toByteArray()
    }

    @Test fun dsfAndDffDecodeToTheirTones() {
        for ((e, f) in listOf(DsfExtractor() to "dsd64-tones.dsf", DffExtractor() to "dsd64-tones.dff")) {
            assertTrue(f, e.sniff(FakeExtractorInput.Builder().setData(File(FIX, f).readBytes()).build()))
            val (fmt, dsd) = extract(e, f)
            assertEquals(MIME_DSD, fmt.sampleMimeType); assertEquals(2822400, fmt.sampleRate); assertEquals(2, fmt.channelCount)
            assertEquals(f, 2822400 / 4 / 8 * 2, dsd.size)   // 0.25 s, one byte per channel per 8 samples
            val pcm = floats(run(MuseParams(2822400, 2, MuseFmt.DSD, dsdCutoffHz = 30000.0, dsdGainDb = 6.0), dsd))
            val y = DoubleArray(pcm.size) { pcm[it].toDouble() }
            assertEquals(f, 0.25, y.size / 2.0 / 176400, 0.002)
            val (f0, l0) = tone(y, 0, 176400); val (f1, l1) = tone(y, 1, 176400)
            assertEquals("$f left", 1000.0, f0, 2.0); assertEquals("$f right", 1500.0, f1, 2.0)
            assertEquals("$f left level", -9.03, l0, 0.5); assertEquals("$f right level", -9.03, l1, 0.5)
        }
    }

    @Test fun theGraphDrawsWhatTheEngineRuns() {
        // The UI curve (Kotlin, ARC's iir_filter.dart way) and the engine's sections (C++) agree for every band type.
        val bands = listOf(EqBand("low_shelf", true, 120, 4.0, 0.7), EqBand("peak_dip", true, 900, -3.0, 2.0), EqBand("high_shelf", true, 7000, 2.5, 0.8),
            EqBand("band_pass", true, 2000, 0.0, 1.5), EqBand("band_stop", true, 5000, 0.0, 4.0), EqBand("low_pass", true, 15000, 0.0, 1.0, 18), EqBand("high_pass", true, 40, 0.0, 1.0, 12))
        for (b in bands) {
            val p = ParametricEqSettings(true, 0.0, listOf(b))
            val c = MuseNative.nDesign(doubleArrayOf(MusePlanner.bandType(b.type).toDouble(), 1.0, b.frequency.toDouble(), b.gainDb ?: 0.0, b.q ?: 1.0, (b.slope ?: 6).toDouble()), 44100.0)
            for (f in listOf(30.0, 100.0, 1000.0, 4000.0, 12000.0)) {
                var m = 1.0
                for (k in 0 until c.size / 5) {
                    val w = 2 * PI * f / 44100.0
                    val br = c[5 * k] + c[5 * k + 1] * kotlin.math.cos(w) + c[5 * k + 2] * kotlin.math.cos(2 * w); val bi = -(c[5 * k + 1] * sin(w) + c[5 * k + 2] * sin(2 * w))
                    val ar = 1 + c[5 * k + 3] * kotlin.math.cos(w) + c[5 * k + 4] * kotlin.math.cos(2 * w); val ai = -(c[5 * k + 3] * sin(w) + c[5 * k + 4] * sin(2 * w))
                    m *= sqrt((br * br + bi * bi) / (ar * ar + ai * ai))
                }
                assertEquals("${b.type} at $f", 20 * log10(m), codes.noa.arc.ui.screens.eqCurveDb(p, f), 1e-6)
            }
        }
    }

    @Test fun eqDesignMatchesTheCookbook() {
        // A +6 dB peak at 1 kHz is +6 dB at 1 kHz and ~0 far away; a 12 dB/oct low pass is -3 dB at its corner.
        val peak = MuseNative.nDesign(doubleArrayOf(0.0, 1.0, 1000.0, 6.0, 1.0, 6.0), 48000.0)
        assertEquals(5, peak.size)
        fun mag(c: DoubleArray, f: Double, fs: Double): Double {
            var m = 1.0
            for (k in 0 until c.size / 5) {
                val w = 2 * PI * f / fs; val b0 = c[5 * k]; val b1 = c[5 * k + 1]; val b2 = c[5 * k + 2]; val a1 = c[5 * k + 3]; val a2 = c[5 * k + 4]
                val br = b0 + b1 * kotlin.math.cos(w) + b2 * kotlin.math.cos(2 * w); val bi = -(b1 * sin(w) + b2 * sin(2 * w))
                val ar = 1 + a1 * kotlin.math.cos(w) + a2 * kotlin.math.cos(2 * w); val ai = -(a1 * sin(w) + a2 * sin(2 * w))
                m *= sqrt((br * br + bi * bi) / (ar * ar + ai * ai))
            }
            return 20 * log10(m)
        }
        assertEquals(6.0, mag(peak, 1000.0, 48000.0), 1e-6)
        assertEquals(0.0, mag(peak, 20.0, 48000.0), 0.05)
        val lp = MuseNative.nDesign(doubleArrayOf(3.0, 1.0, 2000.0, 0.0, 1.0, 12.0), 48000.0)
        assertEquals(5, lp.size)
        assertEquals(-3.01, mag(lp, 2000.0, 48000.0), 0.02)
        val lp3 = MuseNative.nDesign(doubleArrayOf(3.0, 1.0, 2000.0, 0.0, 1.0, 18.0), 48000.0)
        assertEquals(10, lp3.size)   // order 3: one biquad and one first-order section
        assertEquals(-3.01, mag(lp3, 2000.0, 48000.0), 0.02)
        assertNotNull(lp3)
    }
}
