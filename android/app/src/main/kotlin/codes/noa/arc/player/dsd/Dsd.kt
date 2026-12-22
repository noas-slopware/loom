package codes.noa.arc.player.dsd

import android.os.Handler
import androidx.annotation.OptIn
import androidx.media3.common.C
import androidx.media3.common.Format
import androidx.media3.common.util.ParsableByteArray
import androidx.media3.common.util.UnstableApi
import androidx.media3.decoder.CryptoConfig
import androidx.media3.decoder.DecoderException
import androidx.media3.decoder.DecoderInputBuffer
import androidx.media3.decoder.SimpleDecoder
import androidx.media3.decoder.SimpleDecoderOutputBuffer
import androidx.media3.exoplayer.audio.AudioRendererEventListener
import androidx.media3.exoplayer.audio.AudioSink
import androidx.media3.exoplayer.audio.DecoderAudioRenderer
import androidx.media3.extractor.DefaultExtractorsFactory
import androidx.media3.extractor.Extractor
import androidx.media3.extractor.ExtractorInput
import androidx.media3.extractor.ExtractorOutput
import androidx.media3.extractor.ExtractorsFactory
import androidx.media3.extractor.PositionHolder
import androidx.media3.extractor.SeekMap
import androidx.media3.extractor.SeekPoint
import androidx.media3.extractor.TrackOutput
import codes.noa.arc.player.muse.MIME_DSD
import java.io.EOFException

/*
 * DSD sources (docs/arc-usb.md "DSD"): Media3 has no DSF or DFF extractor, so Loom ARC has its own. Both hand the player
 * one layout, MIME_DSD: bytes of 8 one-bit samples with the oldest sample in the MSB, channels interleaved byte by byte
 * ([L0 R0 L1 R1 ...]), the format's sample rate being the one-bit rate (2822400 for DSD64). The sink then sends it to a
 * USB DAC as DoP/dCS (the DSD Playback Strategy) or through MUSE's DSD to PCM (19.3.8).
 */

/** Byte with its bit order reversed (DSF stores the oldest sample in the LSB). */
private val REVERSED = ByteArray(256) { b -> var x = b; var r = 0; repeat(8) { r = (r shl 1) or (x and 1); x = x shr 1 }; r.toByte() }

@OptIn(UnstableApi::class)
abstract class DsdExtractor : Extractor {
    protected class Layout(val rate: Int, val channels: Int, val dataStart: Long, val dataBytes: Long, val samplesPerChannel: Long,
                           /** DSF: bytes per channel per block (channels block-interleaved); 0 = byte-interleaved (DFF). */
                           val block: Int, val lsbFirst: Boolean)

    private lateinit var output: ExtractorOutput
    private var track: TrackOutput? = null
    private var layout: Layout? = null
    private var buf = ByteArray(0)
    private val out = ParsableByteArray()

    /** Parses the header up to the start of the audio data, which [input] must be positioned at afterwards. */
    protected abstract fun parseHeader(input: ExtractorInput): Layout?

    override fun init(output: ExtractorOutput) { this.output = output }

    /** Bytes per channel in one read unit (DSF: one block, DFF: 4096). */
    private val Layout.unitPerChannel: Int get() = if (block > 0) block else 4096
    private val Layout.validPerChannel: Long get() = (samplesPerChannel + 7) / 8

    override fun read(input: ExtractorInput, seekPosition: PositionHolder): Int {
        val l = layout ?: run {
            val parsed = parseHeader(input) ?: throw androidx.media3.common.ParserException.createForMalformedContainer("not a DSD file", null)
            layout = parsed
            val t = output.track(0, C.TRACK_TYPE_AUDIO)
            t.format(Format.Builder().setSampleMimeType(MIME_DSD).setSampleRate(parsed.rate).setChannelCount(parsed.channels)
                .setAverageBitrate(parsed.rate * parsed.channels).build())
            track = t
            output.seekMap(DsdSeekMap(parsed))
            output.endTracks()
            parsed
        }
        val pos = input.position
        val unitBytes = l.unitPerChannel * l.channels
        val rel = pos - l.dataStart
        val perChannelDone = rel / l.channels
        if (rel >= l.dataBytes || perChannelDone >= l.validPerChannel) return Extractor.RESULT_END_OF_INPUT
        val want = minOf(unitBytes.toLong(), l.dataBytes - rel).toInt()
        if (buf.size < unitBytes) buf = ByteArray(unitBytes)
        val got = readUpTo(input, buf, want)
        if (got <= 0) return Extractor.RESULT_END_OF_INPUT
        // Valid bytes per channel in this unit (DSF pads the last block; DFF's last frames may be odd).
        val perCh = if (l.block > 0) l.block else got / l.channels
        val valid = minOf(perCh.toLong(), l.validPerChannel - perChannelDone).toInt().coerceAtLeast(0)
        // An even count per channel: DoP carries two bytes per channel per frame, so an odd tail would never be taken.
        // The pad is DSD silence (0x69).
        val padded = valid + (valid and 1)
        val n = padded * l.channels
        out.reset(n)
        val d = out.data
        if (padded > valid) for (c in 0 until l.channels) d[valid * l.channels + c] = 0x69
        if (l.block > 0) {
            for (c in 0 until l.channels) {
                val base = c * l.block
                for (i in 0 until valid) { val b = buf[base + i].toInt() and 0xff; d[i * l.channels + c] = if (l.lsbFirst) REVERSED[b] else b.toByte() }
            }
        } else {
            val m = valid * l.channels
            if (l.lsbFirst) for (i in 0 until m) d[i] = REVERSED[buf[i].toInt() and 0xff] else System.arraycopy(buf, 0, d, 0, m)
        }
        val timeUs = perChannelDone * 8L * 1_000_000L / l.rate
        track!!.sampleData(out, n)
        track!!.sampleMetadata(timeUs, C.BUFFER_FLAG_KEY_FRAME, n, 0, null)
        return Extractor.RESULT_CONTINUE
    }

    private fun readUpTo(input: ExtractorInput, b: ByteArray, len: Int): Int {
        var off = 0
        while (off < len) {
            val r = input.read(b, off, len - off)
            if (r == C.RESULT_END_OF_INPUT) break
            off += r
        }
        return off
    }

    override fun seek(position: Long, timeUs: Long) {}
    override fun release() {}

    private class DsdSeekMap(val l: Layout) : SeekMap {
        override fun isSeekable() = true
        override fun getDurationUs(): Long = l.samplesPerChannel * 1_000_000L / l.rate
        override fun getSeekPoints(timeUs: Long): SeekMap.SeekPoints {
            val unit = (if (l.block > 0) l.block else 4096).toLong()
            val perChannel = (timeUs.coerceAtLeast(0) * l.rate / 8 / 1_000_000L).coerceIn(0, maxOf(0, (l.samplesPerChannel + 7) / 8 - 1))
            val u = perChannel / unit
            val t = u * unit * 8 * 1_000_000L / l.rate
            return SeekMap.SeekPoints(SeekPoint(t, l.dataStart + u * unit * l.channels))
        }
    }

    companion object {
        fun le32(b: ByteArray, o: Int) = (b[o].toLong() and 0xff) or ((b[o + 1].toLong() and 0xff) shl 8) or ((b[o + 2].toLong() and 0xff) shl 16) or ((b[o + 3].toLong() and 0xff) shl 24)
        fun le64(b: ByteArray, o: Int) = le32(b, o) or (le32(b, o + 4) shl 32)
        fun be32(b: ByteArray, o: Int) = ((b[o].toLong() and 0xff) shl 24) or ((b[o + 1].toLong() and 0xff) shl 16) or ((b[o + 2].toLong() and 0xff) shl 8) or (b[o + 3].toLong() and 0xff)
        fun be64(b: ByteArray, o: Int) = (be32(b, o) shl 32) or be32(b, o + 4)
        fun tag(b: ByteArray, o: Int) = String(b, o, 4, Charsets.ISO_8859_1)
    }
}

/** Sony DSF: little-endian chunks "DSD ", "fmt ", "data"; channels in blocks of 4096 bytes; bits LSB first (bits per sample 1). */
@OptIn(UnstableApi::class)
class DsfExtractor : DsdExtractor() {
    override fun sniff(input: ExtractorInput): Boolean {
        val h = ByteArray(32)
        input.peekFully(h, 0, 32)
        return tag(h, 0) == "DSD " && le64(h, 4) == 28L && tag(h, 28) == "fmt "
    }

    override fun parseHeader(input: ExtractorInput): Layout? {
        val h = ByteArray(28); input.readFully(h, 0, 28)
        if (tag(h, 0) != "DSD ") return null
        val f = ByteArray(52); input.readFully(f, 0, 52)
        if (tag(f, 0) != "fmt ") return null
        val fmtSize = le64(f, 4)
        if (le32(f, 16) != 0L) return null   // format id 0 = DSD raw
        val channels = le32(f, 24).toInt()
        val rate = le32(f, 28).toInt()
        val bps = le32(f, 32).toInt()
        val samples = le64(f, 36)
        val block = le32(f, 44).toInt()
        if (fmtSize > 52) input.skipFully((fmtSize - 52).toInt())
        val d = ByteArray(12); input.readFully(d, 0, 12)
        if (tag(d, 0) != "data") return null
        val dataBytes = le64(d, 4) - 12
        if (channels !in 1..6 || rate <= 0 || block <= 0) return null
        return Layout(rate, channels, input.position, dataBytes, samples, block, lsbFirst = bps == 1)
    }
}

/** Philips DSDIFF (DFF): big-endian "FRM8"/"DSD " form, PROP/SND with FS and CHNL, then the "DSD " chunk, bytes interleaved, MSB first. */
@OptIn(UnstableApi::class)
class DffExtractor : DsdExtractor() {
    override fun sniff(input: ExtractorInput): Boolean {
        val h = ByteArray(16)
        input.peekFully(h, 0, 16)
        return tag(h, 0) == "FRM8" && tag(h, 12) == "DSD "
    }

    override fun parseHeader(input: ExtractorInput): Layout? {
        val h = ByteArray(16); input.readFully(h, 0, 16)
        if (tag(h, 0) != "FRM8" || tag(h, 12) != "DSD ") return null
        var rate = 0; var channels = 0
        val ck = ByteArray(12)
        while (true) {
            try { input.readFully(ck, 0, 12) } catch (_: EOFException) { return null }
            val id = tag(ck, 0); val size = be64(ck, 4)
            when (id) {
                "PROP" -> {
                    val t = ByteArray(4); input.readFully(t, 0, 4)
                    var left = size - 4
                    while (left >= 12) {
                        input.readFully(ck, 0, 12); left -= 12
                        val sid = tag(ck, 0); val ssz = be64(ck, 4)
                        val body = ByteArray(ssz.toInt()); input.readFully(body, 0, body.size); left -= ssz
                        if (ssz % 2 == 1L) { input.skipFully(1); left -= 1 }
                        when (sid) {
                            "FS  " -> rate = be32(body, 0).toInt()
                            "CHNL" -> channels = ((body[0].toInt() and 0xff) shl 8) or (body[1].toInt() and 0xff)
                            "CMPR" -> if (tag(body, 0) != "DSD ") return null   // DST compressed: not supported
                        }
                    }
                    if (left > 0) input.skipFully(left.toInt())
                }
                "DSD " -> {
                    if (rate <= 0 || channels <= 0) return null
                    return Layout(rate, channels, input.position, size, size / channels * 8, 0, lsbFirst = false)
                }
                else -> input.skipFully((size + (size and 1)).toInt())
            }
        }
    }
}

/** Media3's extractors plus the DSD ones (DSF, DFF). */
@OptIn(UnstableApi::class)
object ArcExtractors : ExtractorsFactory {
    private val base = DefaultExtractorsFactory()
    override fun createExtractors(): Array<Extractor> = base.createExtractors() + arrayOf(DsfExtractor(), DffExtractor())
    override fun createExtractors(uri: android.net.Uri, responseHeaders: Map<String, List<String>>): Array<Extractor> =
        base.createExtractors(uri, responseHeaders) + arrayOf(DsfExtractor(), DffExtractor())
}

class DsdDecoderException(msg: String) : DecoderException(msg)

/** DSD needs no decoding: the bytes go to the sink as they are (DoP/dCS or MUSE's DSD to PCM happen there). */
@OptIn(UnstableApi::class)
class DsdPassDecoder(val format: Format) : SimpleDecoder<DecoderInputBuffer, SimpleDecoderOutputBuffer, DsdDecoderException>(arrayOfNulls(16), arrayOfNulls(16)) {
    init { setInitialInputBufferSize(65536) }
    override fun getName() = "arc-dsd"
    override fun createInputBuffer() = DecoderInputBuffer(DecoderInputBuffer.BUFFER_REPLACEMENT_MODE_DIRECT)
    override fun createOutputBuffer() = SimpleDecoderOutputBuffer { releaseOutputBuffer(it) }
    override fun createUnexpectedDecodeException(error: Throwable) = DsdDecoderException("unexpected DSD error: ${error.message}")
    override fun decode(inputBuffer: DecoderInputBuffer, outputBuffer: SimpleDecoderOutputBuffer, reset: Boolean): DsdDecoderException? {
        val input = inputBuffer.data ?: return DsdDecoderException("no input")
        val n = input.limit()
        val out = outputBuffer.init(inputBuffer.timeUs, n)
        input.position(0)
        out.put(input); out.flip()
        return null
    }
}

/** MIME_DSD to the sink (ahead of MediaCodec, which has no DSD decoder). */
@OptIn(UnstableApi::class)
class DsdAudioRenderer(handler: Handler?, listener: AudioRendererEventListener?, sink: AudioSink) : DecoderAudioRenderer<DsdPassDecoder>(handler, listener, sink) {
    override fun getName() = "DsdAudioRenderer"
    override fun supportsFormatInternal(format: Format): Int {
        if (format.sampleMimeType != MIME_DSD) return C.FORMAT_UNSUPPORTED_TYPE
        if (!sinkSupportsFormat(format)) return C.FORMAT_UNSUPPORTED_SUBTYPE
        return C.FORMAT_HANDLED
    }
    override fun createDecoder(format: Format, cryptoConfig: CryptoConfig?) = DsdPassDecoder(format)
    override fun getOutputFormat(decoder: DsdPassDecoder): Format =
        Format.Builder().setSampleMimeType(MIME_DSD).setSampleRate(decoder.format.sampleRate).setChannelCount(decoder.format.channelCount).build()
}
