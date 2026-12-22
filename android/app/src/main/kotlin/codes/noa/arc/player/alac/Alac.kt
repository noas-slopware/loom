package codes.noa.arc.player.alac

import android.content.Context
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
import androidx.media3.exoplayer.DefaultRenderersFactory
import androidx.media3.exoplayer.Renderer
import androidx.media3.exoplayer.audio.AudioRendererEventListener
import androidx.media3.exoplayer.audio.AudioSink
import androidx.media3.exoplayer.audio.DecoderAudioRenderer
import androidx.media3.exoplayer.mediacodec.MediaCodecSelector
import androidx.media3.exoplayer.mediacodec.MediaCodecAdapter
import androidx.media3.exoplayer.audio.MediaCodecAudioRenderer
import androidx.media3.exoplayer.DecoderReuseEvaluation
import androidx.media3.exoplayer.FormatHolder
import codes.noa.arc.player.usb.SourceDepth
import codes.noa.arc.player.usb.UsbOutput
import codes.noa.arc.player.usb.UsbRoutingAudioSink
import java.nio.ByteBuffer
import java.nio.ByteOrder

/*
 * ALAC through Apple's reference decoder (docs/arc-protocol.md section 15), as ARC does with its libapplealac.so:
 * "original" quality serves library files as they are (ALAC in MP4), FFmpeg's ALAC decoder fails on real files Apple's
 * decoder plays, and a phone's platform decoder is unknown. So ALAC never reaches MediaCodec or FFmpeg here: the
 * renderer below sits ahead of the MediaCodec audio renderer and claims every `audio/alac` stream.
 */

/** The ALAC magic cookie (`ALACSpecificConfig`, ALACMagicCookieDescription.txt), with or without its 'frma'/'alac' atom headers. */
data class AlacConfig(val frameLength: Int, val bitDepth: Int, val channels: Int, val sampleRate: Int, val maxFrameBytes: Int) {
    /** Apple's decoder writes 16-bit, packed 24-bit (20- and 24-bit sources) or 32-bit little-endian PCM. */
    val pcmEncoding: Int get() = when (bitDepth) { 16 -> C.ENCODING_PCM_16BIT; 20, 24 -> C.ENCODING_PCM_24BIT; 32 -> C.ENCODING_PCM_32BIT; else -> C.ENCODING_INVALID }
    val bytesPerSample: Int get() = when (bitDepth) { 16 -> 2; 32 -> 4; else -> 3 }
    /** Bytes one decoded packet can take. */
    val outputBufferSize: Int get() = frameLength * channels * bytesPerSample

    companion object {
        const val CONFIG_SIZE = 24

        fun parse(cookie: ByteArray?): AlacConfig? {
            if (cookie == null) return null
            val b = ByteBuffer.wrap(cookie).order(ByteOrder.BIG_ENDIAN)
            var p = 0
            fun tag(at: Int) = if (at + 8 <= cookie.size) String(cookie, at + 4, 4, Charsets.ISO_8859_1) else ""
            if (tag(p) == "frma") p += 12                 // 'frma' atom (size, 'frma', 'alac')
            if (tag(p) == "alac") p += 12                 // 'alac' atom header (size, 'alac', version/flags)
            if (cookie.size - p < CONFIG_SIZE) return null
            val c = AlacConfig(b.getInt(p), cookie[p + 5].toInt() and 0xff, cookie[p + 9].toInt() and 0xff, b.getInt(p + 20), b.getInt(p + 12))
            return c.takeIf { it.frameLength in 1..65536 && it.channels in 1..8 && it.bitDepth in setOf(16, 20, 24, 32) && it.sampleRate > 0 }
        }
    }
}

/** JNI of libarcalac (app/src/main/cpp). */
object AlacNative {
    @Volatile private var loaded: Boolean? = null

    /** Loads the library once; false when it is missing (then no ALAC renderer is offered). */
    fun available(): Boolean = loaded ?: synchronized(this) {
        loaded ?: runCatching { System.loadLibrary("arcalac") }.isSuccess.also { loaded = it }
    }

    /** Tests load a host build of the same sources. */
    fun loadFrom(path: String) = synchronized(this) { System.load(path); loaded = true }

    @JvmStatic external fun nInit(cookie: ByteArray): Long
    @JvmStatic external fun nConfig(handle: Long): IntArray
    @JvmStatic external fun nDecode(handle: Long, input: ByteBuffer, inputSize: Int, output: ByteBuffer, outputCapacity: Int): Int
    @JvmStatic external fun nRelease(handle: Long)
}

class AlacDecoderException(msg: String, cause: Throwable? = null) : DecoderException(msg, cause)

/** One native decoder per stream; ALAC packets are independent, so flush and seek need no native state reset. */
@OptIn(UnstableApi::class)
class AlacDecoder(cookie: ByteArray, buffers: Int = 16) :
    // Empty slots: SimpleDecoder fills them through createInputBuffer/createOutputBuffer.
    SimpleDecoder<DecoderInputBuffer, SimpleDecoderOutputBuffer, AlacDecoderException>(arrayOfNulls(buffers), arrayOfNulls(buffers)) {
    private var handle: Long = AlacNative.nInit(cookie).also { if (it == 0L) throw AlacDecoderException("not an ALAC magic cookie") }
    val config: AlacConfig = AlacNative.nConfig(handle).let { AlacConfig(it[0], it[1], it[2], it[3], it[4]) }

    init { setInitialInputBufferSize(if (config.maxFrameBytes > 0) config.maxFrameBytes else config.outputBufferSize + 64) }

    override fun getName() = "arc-alac (Apple reference decoder)"
    override fun createInputBuffer() = DecoderInputBuffer(DecoderInputBuffer.BUFFER_REPLACEMENT_MODE_DIRECT)
    override fun createOutputBuffer() = SimpleDecoderOutputBuffer { releaseOutputBuffer(it) }
    override fun createUnexpectedDecodeException(error: Throwable) = AlacDecoderException("unexpected ALAC decode error", error)

    override fun decode(inputBuffer: DecoderInputBuffer, outputBuffer: SimpleDecoderOutputBuffer, reset: Boolean): AlacDecoderException? {
        val input = inputBuffer.data ?: return AlacDecoderException("no input")
        val size = input.limit()
        val out = outputBuffer.init(inputBuffer.timeUs, config.outputBufferSize)
        val frames = AlacNative.nDecode(handle, input, size, out, out.capacity())
        if (frames < 0) return AlacDecoderException("ALAC packet did not decode ($frames)")
        out.position(0); out.limit(frames * config.channels * config.bytesPerSample)
        return null
    }

    override fun release() { super.release(); if (handle != 0L) { AlacNative.nRelease(handle); handle = 0L } }
}

/** `audio/alac` -> Apple's decoder -> PCM to the audio sink (Media3 `DecoderAudioRenderer`, gapless trimming included). */
@OptIn(UnstableApi::class)
class AlacAudioRenderer(handler: Handler?, listener: AudioRendererEventListener?, sink: AudioSink) : DecoderAudioRenderer<AlacDecoder>(handler, listener, sink) {
    override fun getName() = "AlacAudioRenderer"

    override fun supportsFormatInternal(format: Format): Int {
        if (format.sampleMimeType != MimeTypes.AUDIO_ALAC) return C.FORMAT_UNSUPPORTED_TYPE
        val c = AlacConfig.parse(format.initializationData.firstOrNull()) ?: return C.FORMAT_UNSUPPORTED_SUBTYPE
        if (!AlacNative.available()) return C.FORMAT_UNSUPPORTED_TYPE
        if (!sinkSupportsFormat(Util.getPcmFormat(c.pcmEncoding, c.channels, c.sampleRate))) return C.FORMAT_UNSUPPORTED_SUBTYPE
        if (format.cryptoType != C.CRYPTO_TYPE_NONE) return C.FORMAT_UNSUPPORTED_DRM
        return C.FORMAT_HANDLED
    }

    override fun createDecoder(format: Format, cryptoConfig: CryptoConfig?): AlacDecoder =
        AlacDecoder(format.initializationData.firstOrNull() ?: throw AlacDecoderException("ALAC without a magic cookie"))

    override fun getOutputFormat(decoder: AlacDecoder): Format = decoder.config.let { Util.getPcmFormat(it.pcmEncoding, it.channels, it.sampleRate) }
}

/**
 * Media3's renderers with the ALAC and FLAC renderers (reference decoders, integer PCM) first among the audio renderers,
 * ahead of MediaCodec (as ARC does for ALAC). No FFmpeg anywhere. The audio sink is [UsbRoutingAudioSink] over Media3's
 * default one: bit-perfect to a USB DAC when the driver is on (docs/arc-usb.md). For what still goes through MediaCodec
 * the renderer tells the sink the stream's integer depth, so float output can go back to the exact integers.
 */
@OptIn(UnstableApi::class)
class ArcRenderersFactory(ctx: Context, private val usb: UsbOutput? = null, private val muse: codes.noa.arc.player.usb.MuseHost = codes.noa.arc.player.usb.NoMuseHost,
                          private val direct: codes.noa.arc.player.direct.DirectHost? = null) : DefaultRenderersFactory(ctx) {
    private val depth = SourceDepth()

    // Hi-res PCM and MUSE's output reach Android's mixer as float, not truncated to 16-bit. ALAC and FLAC reach the sink
    // as integers (their own renderers); DefaultAudioSink turns 24/32-bit integers into float itself.
    init { setEnableAudioFloatOutput(true) }

    override fun buildAudioSink(context: Context, enableFloatOutput: Boolean, enableAudioOutputPlaybackParams: Boolean): AudioSink? {
        val base = if (codes.noa.arc.player.OutputCapture.enabled(context))
            androidx.media3.exoplayer.audio.DefaultAudioSink.Builder(context).setEnableFloatOutput(enableFloatOutput)
                .setEnableAudioOutputPlaybackParameters(enableAudioOutputPlaybackParams)
                .setAudioOutputProvider(codes.noa.arc.player.OutputCapture.provider(context)).build()
        else super.buildAudioSink(context, enableFloatOutput, enableAudioOutputPlaybackParams) ?: return null
        val builtin = direct?.let {
            val p = if (codes.noa.arc.player.OutputCapture.enabled(context)) codes.noa.arc.player.OutputCapture.provider(context)
                else androidx.media3.exoplayer.audio.AudioTrackAudioOutputProvider.Builder(context).build()
            codes.noa.arc.player.direct.BuiltinPort(p, it)
        }
        return UsbRoutingAudioSink(base, usb ?: NoUsb, depth, muse, direct, builtin)
    }

    override fun buildAudioRenderers(context: Context, extensionRendererMode: Int, mediaCodecSelector: MediaCodecSelector, enableDecoderFallback: Boolean,
                                     audioSink: AudioSink, eventHandler: Handler, eventListener: AudioRendererEventListener, out: ArrayList<Renderer>) {
        val first = out.size
        super.buildAudioRenderers(context, extensionRendererMode, mediaCodecSelector, enableDecoderFallback, audioSink, eventHandler, eventListener, out)
        val i = out.indexOfFirst { it is MediaCodecAudioRenderer }
        if (i >= 0) out[i] = DepthAwareMediaCodecAudioRenderer(context, codecAdapterFactory, mediaCodecSelector, enableDecoderFallback, eventHandler, eventListener, audioSink, depth)
        out.add(first, AlacAudioRenderer(eventHandler, eventListener, audioSink))
        out.add(first + 1, codes.noa.arc.player.flac.FlacAudioRenderer(eventHandler, eventListener, audioSink))
        out.add(first + 2, codes.noa.arc.player.dsd.DsdAudioRenderer(eventHandler, eventListener, audioSink))
    }
}

/** No USB driver: the sink plays to Android's output only (MUSE still runs in front). */
object NoUsb : UsbOutput {
    override fun current(): codes.noa.arc.player.usb.ActiveDac? = null
    override fun reportStream(s: codes.noa.arc.player.usb.UsbStream?) {}
}

/**
 * MediaCodec audio, reporting each stream's source PCM depth to the sink before the codec is set up. FLAC only comes
 * here when libarcflac is missing (then its depth is the STREAMINFO's); otherwise FlacAudioRenderer takes it.
 */
@OptIn(UnstableApi::class)
class DepthAwareMediaCodecAudioRenderer(ctx: Context, factory: MediaCodecAdapter.Factory, selector: MediaCodecSelector, fallback: Boolean, handler: Handler?,
                                        listener: AudioRendererEventListener?, sink: AudioSink, private val depth: SourceDepth) :
    MediaCodecAudioRenderer(ctx, factory, selector, fallback, handler, listener, sink) {
    override fun onInputFormatChanged(formatHolder: FormatHolder): DecoderReuseEvaluation? {
        depth.pcmEncoding = formatHolder.format?.pcmEncoding ?: Format.NO_VALUE
        return super.onInputFormatChanged(formatHolder)
    }
}
