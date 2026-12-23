package codes.noa.arc

import androidx.media3.extractor.Extractor
import androidx.media3.extractor.PositionHolder
import androidx.media3.test.utils.FakeExtractorInput
import androidx.media3.test.utils.FakeExtractorOutput
import codes.noa.arc.player.dsd.DffExtractor
import codes.noa.arc.player.dsd.DsfExtractor
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config
import java.io.ByteArrayOutputStream

/** Builds small DSD files for tests: one-bit data as a byte pattern, DSD64. */
object DsdFiles {
    const val RATE = 2822400
    fun pattern(i: Int, ch: Int) = ((i * 37 + ch * 101 + 11) and 0xff).toByte()

    /** DSDIFF with [perChannel] bytes per channel, byte-interleaved; [oddTail] adds one stray byte, making the chunk size odd (IFF pad follows). */
    fun dff(perChannel: Int, channels: Int, oddTail: Boolean = false): ByteArray {
        val o = ByteArrayOutputStream()
        fun be(v: Long, n: Int) { for (k in n - 1 downTo 0) o.write(((v ushr (8 * k)) and 0xff).toInt()) }
        val dataSize = perChannel.toLong() * channels + (if (oddTail) 1 else 0)
        val chnl = 2 + 4 * channels
        val prop = 4 + (12 + 4) + (12 + chnl)
        val total = 4 + (12 + prop) + (12 + dataSize + (dataSize and 1))
        o.write("FRM8".toByteArray()); be(total, 8); o.write("DSD ".toByteArray())
        o.write("PROP".toByteArray()); be(prop.toLong(), 8); o.write("SND ".toByteArray())
        o.write("FS  ".toByteArray()); be(4, 8); be(RATE.toLong(), 4)
        o.write("CHNL".toByteArray()); be(chnl.toLong(), 8); be(channels.toLong(), 2)
        repeat(channels) { c -> o.write((if (c == 0) "SLFT" else if (c == 1) "SRGT" else "C%03d".format(c)).toByteArray()) }
        o.write("DSD ".toByteArray()); be(dataSize, 8)
        for (i in 0 until perChannel) for (c in 0 until channels) o.write(pattern(i, c).toInt())
        if (oddTail) o.write(0x55)
        if (dataSize and 1 == 1L) o.write(0)
        return o.toByteArray()
    }

    /** DSF with [perChannel] valid bytes per channel (sample count = 8 x that), 4096-byte blocks, bits LSB first. */
    fun dsf(perChannel: Int, channels: Int): ByteArray {
        val o = ByteArrayOutputStream()
        fun le(v: Long, n: Int) { for (k in 0 until n) o.write(((v ushr (8 * k)) and 0xff).toInt()) }
        val blocks = (perChannel + 4095) / 4096
        val dataBytes = blocks.toLong() * 4096 * channels
        o.write("DSD ".toByteArray()); le(28, 8); le(28 + 52 + 12 + dataBytes, 8); le(0, 8)
        o.write("fmt ".toByteArray()); le(52, 8); le(1, 4); le(0, 4); le(2, 4); le(channels.toLong(), 4); le(RATE.toLong(), 4); le(1, 4)
        le(perChannel.toLong() * 8, 8); le(4096, 4); le(0, 4)
        o.write("data".toByteArray()); le(12 + dataBytes, 8)
        for (b in 0 until blocks) for (c in 0 until channels) for (i in 0 until 4096) {
            val k = b * 4096 + i
            o.write(if (k < perChannel) reverse(pattern(k, c)).toInt() else 0)
        }
        return o.toByteArray()
    }

    fun reverse(b: Byte): Byte { var x = b.toInt() and 0xff; var r = 0; repeat(8) { r = (r shl 1) or (x and 1); x = x shr 1 }; return r.toByte() }
}

/** DSD files whose sound data has an odd byte count per channel (docs/arc-protocol.md 23, DSD): the extractors pad to whole DoP frames. */
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [28, 36], application = TestApp::class)
class DsdOddTest {
    private fun extract(ex: Extractor, bytes: ByteArray): Pair<ByteArray, Long> {
        val input = FakeExtractorInput.Builder().setData(bytes).build()
        val out = FakeExtractorOutput()
        ex.init(out)
        val pos = PositionHolder()
        while (ex.read(input, pos) == Extractor.RESULT_CONTINUE) Unit
        val t = out.trackOutputs.get(0)
        val all = ByteArrayOutputStream()
        for (i in 0 until t.sampleCount) all.write(t.getSampleData(i))
        return all.toByteArray() to out.seekMap!!.durationUs
    }

    /** What the player must get: every valid byte, channels interleaved MSB first, the odd tail padded with 0x69 per channel. */
    private fun expected(perChannel: Int, channels: Int): ByteArray {
        val padded = perChannel + (perChannel and 1)
        return ByteArray(padded * channels) { k -> val i = k / channels; val c = k % channels; if (i < perChannel) DsdFiles.pattern(i, c) else 0x69 }
    }

    @Test fun dffOddPerChannel() {
        for (per in listOf(1, 4097, 4096 * 3 + 1)) {
            val (data, us) = extract(DffExtractor(), DsdFiles.dff(per, 2))
            assertArrayEquals("$per bytes per channel", expected(per, 2), data)
            assertEquals(per.toLong() * 8 * 1_000_000 / DsdFiles.RATE, us)
        }
    }

    @Test fun dffOddChunkSize() {
        // One stray byte (not a whole frame) and the IFF pad byte after it: ignored, never read as audio.
        val (data, _) = extract(DffExtractor(), DsdFiles.dff(4097, 2, oddTail = true))
        assertArrayEquals(expected(4097, 2), data)
    }

    @Test fun dsfOddPerChannel() {
        for (per in listOf(4097, 4095)) {
            val (data, us) = extract(DsfExtractor(), DsdFiles.dsf(per, 2))
            assertArrayEquals("$per bytes per channel", expected(per, 2), data)
            assertEquals(per.toLong() * 8 * 1_000_000 / DsdFiles.RATE, us)
            assertTrue(data.size % 4 == 0)   // whole DoP frames: 2 bytes per channel
        }
    }
}
