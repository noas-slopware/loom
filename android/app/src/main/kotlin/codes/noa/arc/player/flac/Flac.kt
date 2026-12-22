package codes.noa.arc.player.flac

import android.os.Handler
import androidx.annotation.OptIn
import androidx.media3.common.C
import androidx.media3.common.Format
import androidx.media3.common.MimeTypes
import androidx.media3.common.util.UnstableApi
import androidx.media3.common.util.Util
import androidx.media3.decoder.CryptoConfig
import androidx.media3.decoder.DecoderException
import androidx.media3.decoder.DecoderInputBuffer
import androidx.media3.decoder.SimpleDecoder
import androidx.media3.decoder.SimpleDecoderOutputBuffer
import androidx.media3.exoplayer.audio.AudioRendererEventListener
import androidx.media3.exoplayer.audio.AudioSink
import androidx.media3.exoplayer.audio.DecoderAudioRenderer

/*
 * FLAC through Xiph's reference decoder (libFLAC, docs/arc-protocol.md section 15a), never the platform's MediaCodec
 * decoder: with the app's float output on, MediaCodec asks the FLAC decoder for float PCM, and Samsung's decoder gives
 * corrupted, jittery audio in float mode. This renderer sits ahead of the MediaCodec audio renderer (as the ALAC one
 * does) and claims every `audio/flac` stream Media3's extractors produce: native FLAC files (Original quality,
 * downloads, offline files), Ogg FLAC (the Core's cd-quality HLS segments, Ogg FLAC downloads), FLAC in Matroska
 * and in MP4. Its output is integer PCM at the stream's depth, so the USB DAC gets the exact integers and Android's
 * output gets float only where DefaultAudioSink turns high-res integers into float itself.
 */

/** A FLAC STREAMINFO block (RFC 9639 8.2), from a Media3 format's initialization data. */
class FlacStreamInfo private constructor(
    val minBlockSize: Int, val maxBlockSize: Int, val maxFrameSize: Int, val sampleRate: Int, val channels: Int, val bitsPerSample: Int,
    val totalSamples: Long,
    /** The 34-byte block body, for the native decoder. */
    val block: ByteArray,
) {
    /** Bytes per sample of the output container: 16, packed 24 or 32 bit. */
    val containerBytes: Int get() = when { bitsPerSample <= 16 -> 2; bitsPerSample <= 24 -> 3; else -> 4 }
    /** 4 to 16-bit sources as 16-bit PCM, 17 to 24 as packed 24-bit, 25 to 32 as 32-bit (left-justified, full scale kept). */
    val pcmEncoding: Int get() = when (containerBytes) { 2 -> C.ENCODING_PCM_16BIT; 3 -> C.ENCODING_PCM_24BIT; else -> C.ENCODING_PCM_32BIT }
    /** Bytes one frame can decode to. */
    val maxOutputBytes: Int get() = maxBlockSize * channels * containerBytes

    override fun toString() = "FlacStreamInfo($sampleRate Hz, $bitsPerSample bit, $channels ch, blocks $minBlockSize..$maxBlockSize)"

    companion object {
        const val SIZE = 34

        /**
         * The STREAMINFO in what Media3's extractors put in [Format.initializationData]: "fLaC" followed by metadata
         * blocks, STREAMINFO first (FlacExtractor and OggExtractor give exactly that block, MatroskaExtractor's
         * CodecPrivate and Mp4Extractor's `dfLa` may carry more), a bare block with its header, or the bare 34 bytes.
         */
        fun parse(init: ByteArray?): FlacStreamInfo? {
            if (init == null) return null
            val at = when {
                init.size >= 8 + SIZE && init[0] == 'f'.code.toByte() && init[1] == 'L'.code.toByte() && init[2] == 'a'.code.toByte() && init[3] == 'C'.code.toByte() -> 4
                init.size == SIZE -> -1
                else -> 0
            }
            val body = if (at < 0) 0 else {
                // A metadata block header: last-block flag + type (0 = STREAMINFO), 24-bit length (34).
                if (init.size < at + 4 + SIZE || (init[at].toInt() and 0x7f) != 0) return null
                val len = ((init[at + 1].toInt() and 0xff) shl 16) or ((init[at + 2].toInt() and 0xff) shl 8) or (init[at + 3].toInt() and 0xff)
                if (len != SIZE) return null
                at + 4
            }
            val b = init.copyOfRange(body, body + SIZE)
            fun u(i: Int) = b[i].toInt() and 0xff
            val minBlock = (u(0) shl 8) or u(1)
            val maxBlock = (u(2) shl 8) or u(3)
            val maxFrame = (u(7) shl 16) or (u(8) shl 8) or u(9)
            val rate = (u(10) shl 12) or (u(11) shl 4) or (u(12) ushr 4)
            val channels = ((u(12) ushr 1) and 0x07) + 1
            val bits = (((u(12) and 0x01) shl 4) or (u(13) ushr 4)) + 1
            val total = ((u(13) and 0x0f).toLong() shl 32) or ((u(14).toLong() shl 24) or (u(15).toLong() shl 16) or (u(16).toLong() shl 8) or u(17).toLong())
            if (maxBlock < 16 || minBlock > maxBlock || rate <= 0 || bits < 4) return null
            return FlacStreamInfo(minBlock, maxBlock, maxFrame, rate, channels, bits, total, b)
        }
    }
}

/** JNI of libarcflac (app/src/main/cpp/flac_jni.cpp). */
object FlacNative {
    @Volatile private var loaded: Boolean? = null

    /** Loads the library once; false when it is missing (then the platform decoder plays FLAC, as before). */
    fun available(): Boolean = loaded ?: synchronized(this) {
        loaded ?: runCatching { System.loadLibrary("arcflac") }.isSuccess.also { loaded = it }
    }

    /** Tests load a host build of the same sources. */
    fun loadFrom(path: String) = synchronized(this) { System.load(path); loaded = true }

    @JvmStatic external fun nInit(streamInfo: ByteArray): Long
    @JvmStatic external fun nDecode(handle: Long, input: java.nio.ByteBuffer, offset: Int, size: Int): Int
    @JvmStatic external fun nTake(handle: Long, output: java.nio.ByteBuffer, capacity: Int): Int
    @JvmStatic external fun nFlush(handle: Long)
    @JvmStatic external fun nRelease(handle: Long)
}

class FlacDecoderException(msg: String, cause: Throwable? = null) : DecoderException(msg, cause)

/** One libFLAC stream decoder per stream; a sample is a FLAC frame (several are decoded through). */
@OptIn(UnstableApi::class)
class FlacDecoder(val info: FlacStreamInfo, buffers: Int = 16) :
    // Empty slots: SimpleDecoder fills them through createInputBuffer/createOutputBuffer.
    SimpleDecoder<DecoderInputBuffer, SimpleDecoderOutputBuffer, FlacDecoderException>(arrayOfNulls(buffers), arrayOfNulls(buffers)) {
    private var handle: Long = FlacNative.nInit(info.block).also { if (it == 0L) throw FlacDecoderException("libFLAC refused the STREAMINFO ($info)") }

    // A frame is at most a little over its PCM size (verbatim subframes plus headers); the input buffer grows if needed.
    init { setInitialInputBufferSize(if (info.maxFrameSize > 0) info.maxFrameSize else info.maxOutputBytes + 1024) }

    override fun getName() = NAME
    override fun createInputBuffer() = DecoderInputBuffer(DecoderInputBuffer.BUFFER_REPLACEMENT_MODE_DIRECT)
    override fun createOutputBuffer() = SimpleDecoderOutputBuffer { releaseOutputBuffer(it) }
    override fun createUnexpectedDecodeException(error: Throwable) = FlacDecoderException("unexpected FLAC decode error", error)

    override fun decode(inputBuffer: DecoderInputBuffer, outputBuffer: SimpleDecoderOutputBuffer, reset: Boolean): FlacDecoderException? {
        if (reset) FlacNative.nFlush(handle)
        val input = inputBuffer.data ?: return FlacDecoderException("no input")
        val bytes = FlacNative.nDecode(handle, input, input.position(), input.remaining())
        if (bytes < 0) return FlacDecoderException("FLAC frame did not decode ($bytes, $info)")
        val out = outputBuffer.init(inputBuffer.timeUs, bytes)
        if (FlacNative.nTake(handle, out, out.capacity()) != bytes) return FlacDecoderException("FLAC output lost")
        out.position(0); out.limit(bytes)
        return null
    }

    override fun release() { super.release(); if (handle != 0L) { FlacNative.nRelease(handle); handle = 0L } }

    companion object { const val NAME = "arc-flac (libFLAC 1.5.0)" }
}

/** `audio/flac` -> libFLAC -> integer PCM to the audio sink (Media3 `DecoderAudioRenderer`, gapless trimming included). */
@OptIn(UnstableApi::class)
class FlacAudioRenderer(handler: Handler?, listener: AudioRendererEventListener?, sink: AudioSink) : DecoderAudioRenderer<FlacDecoder>(handler, listener, sink) {
    override fun getName() = "FlacAudioRenderer"

    override fun supportsFormatInternal(format: Format): Int {
        if (format.sampleMimeType != MimeTypes.AUDIO_FLAC) return C.FORMAT_UNSUPPORTED_TYPE
        if (!FlacNative.available()) return C.FORMAT_UNSUPPORTED_TYPE
        val i = FlacStreamInfo.parse(format.initializationData.firstOrNull()) ?: return C.FORMAT_UNSUPPORTED_SUBTYPE
        if (!sinkSupportsFormat(Util.getPcmFormat(i.pcmEncoding, i.channels, i.sampleRate))) return C.FORMAT_UNSUPPORTED_SUBTYPE
        if (format.cryptoType != C.CRYPTO_TYPE_NONE) return C.FORMAT_UNSUPPORTED_DRM
        return C.FORMAT_HANDLED
    }

    override fun createDecoder(format: Format, cryptoConfig: CryptoConfig?): FlacDecoder =
        FlacDecoder(FlacStreamInfo.parse(format.initializationData.firstOrNull()) ?: throw FlacDecoderException("FLAC without a STREAMINFO"))

    override fun getOutputFormat(decoder: FlacDecoder): Format = decoder.info.let { Util.getPcmFormat(it.pcmEncoding, it.channels, it.sampleRate) }
}
