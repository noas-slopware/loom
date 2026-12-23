package codes.noa.arc.player.usb

import android.util.Log
import androidx.annotation.OptIn
import androidx.media3.common.AudioAttributes
import androidx.media3.common.AuxEffectInfo
import androidx.media3.common.C
import androidx.media3.common.Format
import androidx.media3.common.MediaItem
import androidx.media3.common.MimeTypes
import androidx.media3.common.PlaybackParameters
import androidx.media3.common.Timeline
import androidx.media3.common.audio.AudioProcessingPipeline
import androidx.media3.common.audio.AudioProcessor
import androidx.media3.common.util.Clock
import androidx.media3.common.util.UnstableApi
import androidx.media3.common.util.Util
import androidx.media3.exoplayer.analytics.PlayerId
import androidx.media3.exoplayer.audio.AudioSink
import androidx.media3.exoplayer.audio.ChannelMappingAudioProcessor
import androidx.media3.exoplayer.audio.TrimmingAudioProcessor
import codes.noa.arc.player.direct.BuiltinPort
import codes.noa.arc.player.direct.DirectHost
import codes.noa.arc.player.muse.Loudness
import codes.noa.arc.player.muse.MIME_DSD
import codes.noa.arc.muse.jni.MuseChain
import codes.noa.arc.muse.jni.MuseFmt
import codes.noa.arc.muse.jni.MuseNative
import codes.noa.arc.player.muse.MusePlan
import codes.noa.arc.player.muse.MusePlanner
import codes.noa.arc.player.muse.OutputCaps
import codes.noa.arc.proto.DspSettings
import com.google.common.collect.ImmutableList
import java.nio.ByteBuffer

/** Integer depth of the stream the MediaCodec renderer decodes, for its float output (see [UsbRoutingAudioSink]). */
class SourceDepth {
    @Volatile var pcmEncoding: Int = Format.NO_VALUE

    /** Integer depth the decoder's float stands for: 16 or 24 (exact in float); 0 = unknown (lossy, 32-bit). */
    val floatBits: Int get() = when (pcmEncoding) { C.ENCODING_PCM_16BIT -> 16; C.ENCODING_PCM_24BIT, C.ENCODING_PCM_24BIT_BIG_ENDIAN -> 24; else -> 0 }
}

/** The DAC side of the sink: what it needs from [UsbDacManager] (a fake in tests). */
interface UsbOutput {
    /** The DAC to play to: driver on, device open, not lost. */
    fun current(): ActiveDac?
    fun reportStream(s: UsbStream?)
    /** ARC's "Error communicating with USB DAC" (the DAC refused a stream it listed). */
    fun reportError(msg: String) {}
}

/** What the sink asks the app about MUSE (docs/arc-protocol.md 19): the preset of an output, loudness, the DSD strategy. */
interface MuseHost {
    /** The settings for this output (its preset; ARC's `getPresetFor`). */
    fun settings(out: OutputCaps): DspSettings
    /** Loudness of the item the stream belongs to (stored playback info, 19.3.5). */
    fun loudness(item: MediaItem?): Loudness?
    /** Settings Playback "DSD Playback Strategy" for USB ("dop", "dcs"). */
    fun dsdStrategy(): String
    /** Bumped whenever the settings change: the sink plans again at its next buffer. */
    val generation: Long
    /** What runs now, for the signal path sheet (null: bypass or nothing playing). */
    fun report(plan: MusePlan?, out: OutputCaps?)
    /** Device settings "Max PCM sample rate" of the current output (null: what it reports). */
    fun maxPcmRate(): Int? = null
}

/** Without a host (tests): MUSE settings at their defaults, so only what the output needs (rate, depth, DSD) is converted. */
object NoMuseHost : MuseHost {
    override fun settings(out: OutputCaps) = DspSettings.DEFAULT
    override fun loudness(item: MediaItem?): Loudness? = null
    override fun dsdStrategy() = "dop"
    override val generation = 0L
    override fun report(plan: MusePlan?, out: OutputCaps?) {}
}

/**
 * The app's AudioSink: MUSE (19) in front of both outputs, bit-perfect to the USB DAC when the driver is on and nothing
 * needs changing, Media3's DefaultAudioSink (Android's mixer) otherwise (docs/arc-usb.md "Media3").
 *
 * DefaultAudioSink can't be the USB path: it always turns PCM into 16-bit or float before its output. So the USB
 * route is this sink's own: integer PCM goes to libarcusb untouched; float (what MediaCodec gives when this sink
 * says it takes float, which it does while a DAC is on) goes back to the source's integers, exact for 16/24-bit;
 * encoder delay and padding are trimmed as DefaultAudioSink does (TrimmingAudioProcessor); mono is doubled for a
 * stereo-only DAC (ChannelMappingAudioProcessor).
 *
 * MUSE: each stream is planned ([MusePlanner]) for the output it goes to. With every block off and a format the output
 * takes, nothing is inserted (bit-perfect, the path above). Otherwise the native chain (libarcmuse) runs after the
 * trimming: the DAC then gets integers at its depth (TPDF dither), Android float. A stream the DAC can't take as is
 * (a rate it doesn't list, deeper than it, more than 2 channels, DSD without DoP) is converted for the DAC
 * ("Sample rate conversion: For Compatibility Only"); while a DAC is attached and on, nothing goes to the phone.
 * DSD the DAC takes as DoP/dCS goes straight to the driver.
 *
 * Track changes: same format keeps writing (gapless; only the trimming restarts, as in DefaultAudioSink, and a chain
 * with the same settings keeps running). Another format plays everything queued out first, then sets the output up
 * again. Unplug or the setting turned off mid-stream: the next buffer goes to the default sink, set up with the same
 * format (what sat in the DAC's queue is gone with the DAC). A DAC that appears mid-stream takes over the same way.
 * "Bit-perfect output" (docs/arc-bitperfect.md) makes the device's own DAC a route of the same kind ([BuiltinPort]): the
 * stream as it is, no MUSE, no fade. A USB DAC on the driver comes before it.
 * DefaultAudioSink may take part of a buffer and then wants that same buffer back ([defHeld]): while it holds one,
 * every switch (DAC, MUSE on or off, new MUSE settings, the next item) waits until it took all of it.
 */
@OptIn(UnstableApi::class)
class UsbRoutingAudioSink(private val default: AudioSink, private val usb: UsbOutput, private val depth: SourceDepth,
                          private val muse: MuseHost = NoMuseHost, private val directHost: DirectHost? = null,
                          private val builtin: BuiltinPort? = null) : AudioSink {

    /** The device's own DAC, driven like a USB one while "Bit-perfect output" is on. A connected USB DAC comes first. */
    private val builtinDac = builtin?.let { ActiveDac("builtin", DacInfo(0, 0, 0, false, product = "Built-in output"), it, null, BUILTIN_GENERATION) }
    private var directOn = false

    private fun current(): ActiveDac? {
        val on = builtinDac != null && directHost?.allowed() == true
        if (on && !directOn) builtin!!.forgetRefusals()
        directOn = on
        return usb.current() ?: builtinDac.takeIf { on }
    }
    private val ActiveDac.isBuiltin get() = this === builtinDac

    /** With "Bit-perfect output" on no effect runs, not even for what still needs converting (DSD, a refused format). */
    private fun settingsFor(out: OutputCaps): DspSettings = muse.settings(out).let { if (directOn && !out.usb) DspSettings.DEFAULT.copy(dsd = it.dsd) else it }

    private data class Config(val format: Format, val specifiedBufferSize: Int, val outputChannels: IntArray?, val item: MediaItem?)

    /** Trimming/mapping, then optionally the MUSE chain, then a buffer handed to the output. */
    private class Stage(val pipeline: AudioProcessingPipeline, var chain: MuseChain?) {
        var pendingOutput: ByteBuffer? = null
        var endOfStream = false
        var chainDrained = false
        private var out: ByteBuffer? = null
        /** A direct buffer for chain output (reused once the output took it all). */
        fun outBuffer(min: Int): ByteBuffer = out?.takeIf { it.capacity() >= min } ?: ByteBuffer.allocateDirect(maxOf(min, 1 shl 16)).order(java.nio.ByteOrder.nativeOrder()).also { out = it }
        fun close() { chain?.close(); chain = null }
    }

    /** One stream format on the DAC. */
    private class Route(val dac: ActiveDac, val format: Format, val plan: MusePlan, val rate: Int, val channels: Int, val srcBytes: Int,
                        val srcFloat: Boolean, val srcBits: Int, val mode: Int, val stage: Stage) {
        var startMediaTimeUs = 0L
        var needsStart = true
        var reanchor = false
        var inexactReported = false
        /** Another route the DAC can switch to without stopping (same wire format). */
        fun sameWire(o: Route) = o.dac === dac && o.rate == rate && o.channels == channels && o.srcBytes == srcBytes && o.srcFloat == srcFloat &&
            o.srcBits == srcBits && o.mode == mode
    }

    /** The default sink side when MUSE runs in front of it. */
    private class DefRoute(val plan: MusePlan, val outFormat: Format, var stage: Stage) {
        var startPtsUs = -1L
        var framesOut = 0L
        var reanchor = false
    }

    private sealed interface Pending {
        /** Next format on the DAC; [reuse]: same wire format, only the processing restarts (gapless). */
        data class ToUsb(val route: Route, val reuse: Boolean) : Pending
        /** Everything played out, then the default output set up again. */
        data object ToDefault : Pending
        /** Default side, same chain: only the trimming restarts (gapless). */
        data class DefReuse(val stage: Stage, val plan: MusePlan) : Pending
    }

    private var config: Config? = null
    /** A buffer of [config]'s stream was taken in: its encoder delay is trimmed. */
    private var fed = false
    private var route: Route? = null          // null: the default sink plays
    private var def: DefRoute? = null         // MUSE in front of the default sink (null: passthrough)
    private var pending: Pending? = null
    private var playing = false
    private var lastPositionUs = AudioSink.CURRENT_POSITION_NOT_SET
    private var generationSeen = -1L
    private var museGeneration = -1L
    private var stream: UsbStream? = null
    /**
     * The buffer DefaultAudioSink last returned false on (null: none) and the time it was first handed with. Media3's
     * DefaultAudioSink keeps a buffer it took part of and requires that same buffer again until it took all of it
     * (`checkArgument(inputBuffer == null || buffer == inputBuffer)`), so no other buffer and no new configuration may
     * reach it meanwhile: output switches wait for this buffer boundary.
     */
    private var defHeld: ByteBuffer? = null
    private var defHeldPts = 0L

    private val onUsb get() = route != null
    private val museOn get() = MuseNative.available()

    // ---- planning ----

    private fun caps(dac: ActiveDac, channels: Int = 2): OutputCaps {
        val i = dac.info
        val alts = i.alts.filter { it.pcm && it.channels == channels }
        return OutputCaps(true, alts.flatMap { it.rates }.distinct().sorted(), alts.maxOfOrNull { it.bits } ?: 0,
            dop = { r -> i.supportsDop(r, channels) }, name = i.name, bitsAt = { r -> alts.filter { r in it.rates }.maxOfOrNull { it.bits } ?: 0 })
    }

    private fun bitsOf(f: Format): Int = when (f.pcmEncoding) {
        C.ENCODING_PCM_16BIT -> 16; C.ENCODING_PCM_24BIT -> 24; C.ENCODING_PCM_32BIT -> 32; C.ENCODING_PCM_FLOAT -> depth.floatBits; else -> -1
    }

    private fun planFor(c: Config, out0: OutputCaps, force: Boolean = false): MusePlan = MusePlanner.plan(settingsFor(out0), c.format, depth.floatBits,
        muse.maxPcmRate()?.let { m -> out0.copy(rates = out0.rates.filter { it <= m }.ifEmpty { out0.rates }) } ?: out0,
        muse.loudness(c.item), muse.dsdStrategy(), museOn, force)

    /** The DAC takes this stream as it is (bit-perfect): rate listed, depth that holds it, stereo or doubled mono. */
    private fun dacTakesAsIs(dac: ActiveDac, f: Format): Boolean {
        if (f.sampleMimeType != MimeTypes.AUDIO_RAW) return false
        if (dac.isBuiltin) return builtin!!.takes(f.sampleRate, f.channelCount, f.pcmEncoding)
        val bits = bitsOf(f).takeIf { it >= 0 } ?: return false
        val i = dac.info
        val ch = if (f.channelCount == 1 && i.alts.none { it.pcm && it.channels == 1 }) 2 else f.channelCount
        return if (bits == 0) i.alts.any { it.pcm && it.channels == ch && f.sampleRate in it.rates } else i.supportsPcm(f.sampleRate, ch, bits)
    }

    private fun readable(f: Format) = f.sampleMimeType == MIME_DSD || (f.sampleMimeType == MimeTypes.AUDIO_RAW && bitsOf(f) >= 0)

    private fun newPipeline(f: Format, outputChannels: IntArray?, doubleMono: Boolean): AudioProcessingPipeline? {
        if (f.sampleMimeType == MIME_DSD) return AudioProcessingPipeline(ImmutableList.of())
        val trimming = TrimmingAudioProcessor().apply { setTrimFrameCount(f.encoderDelay, f.encoderPadding) }
        val mapping = ChannelMappingAudioProcessor()
        if (doubleMono) mapping.setChannelMap(intArrayOf(0, 0)) else outputChannels?.let { mapping.setChannelMap(it) }
        val pipeline = AudioProcessingPipeline(ImmutableList.of(trimming, mapping))
        val out = try { pipeline.configure(AudioProcessor.AudioFormat(f)) } catch (_: AudioProcessor.UnhandledAudioFormatException) { return null }
        pipeline.flush(AudioProcessor.StreamMetadata.DEFAULT)
        pipelineOut[pipeline] = out
        trimmers[pipeline] = trimming to AudioProcessor.AudioFormat(f)
        return pipeline
    }
    private val pipelineOut = java.util.WeakHashMap<AudioProcessingPipeline, AudioProcessor.AudioFormat>()

    private val trimmers = java.util.WeakHashMap<AudioProcessingPipeline, Pair<TrimmingAudioProcessor, AudioProcessor.AudioFormat>>()

    /**
     * Another stream follows this one, so its encoder padding goes. The trimmer only drops it when it was configured
     * again before the end; without that it takes the end for a pause in the same stream and plays the padding.
     */
    private fun streamEnds(s: Stage) { trimmers[s.pipeline]?.let { (t, f) -> t.configure(f) } }
    private fun streamEnds() { route?.let { streamEnds(it.stage) }; def?.let { streamEnds(it.stage) } }

    /** The trimmed (and channel-mapped) format the chain sees. */
    private fun afterPipeline(f: Format, p: AudioProcessingPipeline): Format {
        val a = pipelineOut[p] ?: return f
        if (f.sampleMimeType == MIME_DSD) return f
        return f.buildUpon().setChannelCount(a.channelCount).setSampleRate(a.sampleRate).setPcmEncoding(a.encoding).build()
    }

    private fun newChain(p: MuseChain?, plan: MusePlan): MuseChain? {
        val want = plan.chain ?: return null
        if (p != null && p.params == want) return p
        return runCatching { MuseChain(want) }.onFailure { Log.w(TAG, "[muse] chain refused: ${it.message}") }.getOrNull()
    }

    /** The route [c] takes on [dac]; [keep] a running chain to keep when the plan is the same (gapless). */
    private fun buildRoute(dac: ActiveDac, c: Config, keep: MuseChain? = null, force: Boolean = false): Route? {
        val f = c.format
        if (!readable(f)) return null
        val asIs = dacTakesAsIs(dac, f)
        if (dac.isBuiltin) {
            // As it is or not at all: what Android refuses, and DSD, takes the ordinary way.
            if (!asIs) return null
            val p = newPipeline(f, c.outputChannels, false) ?: return null
            val float = f.pcmEncoding == C.ENCODING_PCM_FLOAT
            return Route(dac, f, MusePlan(null), f.sampleRate, afterPipeline(f, p).channelCount, Util.getByteDepth(f.pcmEncoding), float, bitsOf(f), 0, Stage(p, null))
        }
        val doubleMono = f.sampleMimeType == MimeTypes.AUDIO_RAW && f.channelCount == 1 && dac.info.alts.none { it.pcm && it.channels == 1 }
        val pipeline = newPipeline(f, c.outputChannels, doubleMono) ?: return null
        val after = afterPipeline(f, pipeline)
        val plan = planFor(c.copy(format = after), caps(dac), force)
        if (plan.dsdDirect != 0) return Route(dac, f, plan, f.sampleRate / 16, f.channelCount, 2, false, 0, plan.dsdDirect, Stage(pipeline, null))
        val p = plan.chain
        if (p == null) {
            if (!asIs) { Log.w(TAG, "[output/usb] the DAC can't take ${f.sampleRate} Hz ${bitsOf(f)} bit and MUSE is unavailable"); return null }
            val float = f.pcmEncoding == C.ENCODING_PCM_FLOAT
            val bytes = if (float) 4 else Util.getByteDepth(f.pcmEncoding)
            return Route(dac, f, plan, f.sampleRate, after.channelCount, bytes, float, if (float) depth.floatBits else bytes * 8, 0, Stage(pipeline, null))
        }
        val chain = newChain(keep, plan) ?: return null
        return Route(dac, f, plan, chain.outRate, 2, MuseFmt.bytes(p.outFmt), false, p.outBits, 0, Stage(pipeline, chain))
    }

    /** The default side for [c]: null when MUSE has nothing to do (the stream goes to the default sink as it is). */
    private fun buildDef(c: Config, keep: MuseChain? = null): DefRoute? {
        val f = c.format
        if (!readable(f)) return null
        val pipeline = newPipeline(f, c.outputChannels, false) ?: return null
        val plan = planFor(c.copy(format = afterPipeline(f, pipeline)), OutputCaps.ANDROID)
        if (plan.chain == null) return null
        val chain = newChain(keep, plan) ?: return null
        val out = Format.Builder().setSampleMimeType(MimeTypes.AUDIO_RAW).setPcmEncoding(C.ENCODING_PCM_FLOAT).setChannelCount(2).setSampleRate(chain.outRate).build()
        return DefRoute(plan, out, Stage(pipeline, chain))
    }

    private fun closeUnless(s: Stage?, keep: MuseChain?) { if (s != null && s.chain !== keep) s.close() }

    // ---- switching outputs ----

    /** Sets the DAC up for [r] (alt setting, clock, transfers). False: it refused. */
    private fun startDac(r: Route): Boolean {
        val err = r.dac.configure(r.rate, r.channels, r.srcBytes, r.srcFloat, r.srcBits, r.mode)
        if (err != null) { Log.w(TAG, "[output/usb] setup refused: $err"); return false }
        if (!r.dac.isBuiltin) Log.i(TAG, "[output/usb] setup: format is ${r.rate} Hz ${r.srcBits} bit ${r.channels} ch${if (r.srcFloat) " (from float)" else ""}${if (r.stage.chain != null) " (MUSE)" else ""}")
        reportUsb(r)
        if (playing) r.dac.play()
        return true
    }

    private fun reportUsb(r: Route) {
        if (r.dac.isBuiltin) { muse.report(null, null); return }   // the port reports its track itself
        directHost?.report(null)
        val dsd = when (r.mode) { 1 -> DsdMode.Dop; 2 -> DsdMode.Dcs; else -> null }
        r.dac.active()?.let { a ->
            val src = if (r.stage.chain != null) bitsOf(r.format).takeIf { it > 0 } ?: r.srcBits else r.srcBits
            UsbStream(r.rate, a[2], a[3], src, r.srcFloat, dsd, exact = r.stage.chain == null).also { stream = it; usb.reportStream(it) }
        }
        muse.report(r.plan.takeIf { !it.bypass }, caps(r.dac))
    }

    private fun toUsb(r: Route): Boolean {
        route = r
        pending = null
        if (startDac(r)) return true
        r.stage.close()
        // The DAC refused a format it lists: once more with the stream converted by MUSE to what it lists (never the
        // phone while a DAC is on). Only when that fails too, the error shows and the default output plays.
        val c = config
        if (c != null && r.plan.bypass) {
            val forced = buildRoute(r.dac, c, force = true)
            if (forced != null) {
                route = forced
                if (startDac(forced)) return true
                forced.stage.close()
            }
        }
        usb.reportError("the DAC refused ${r.rate} Hz ${r.srcBits} bit")
        c?.let { toDefault(it) }
        return false
    }

    private fun toDefault(c: Config) {
        route?.let { it.dac.flush(); it.stage.close() }
        route = null
        pending = null
        stream = null
        usb.reportStream(null)
        directHost?.report(null)
        val old = def
        def = buildDef(c)
        old?.stage?.close()
        val d = def
        muse.report(d?.plan, OutputCaps.ANDROID)
        // A new configuration would apply to the rest of a held buffer too: switches wait for the boundary (handleBuffer).
        check(defHeld == null) { "DefaultAudioSink reconfigured while it holds a buffer" }
        @Suppress("DEPRECATION")
        if (d != null) default.configure(d.outFormat, 0, null) else default.configure(c.format, c.specifiedBufferSize, c.outputChannels)
        if (playing) default.play()
    }

    // ---- AudioSink ----

    override fun setListener(listener: AudioSink.Listener) = default.setListener(listener)
    override fun setPlayerId(playerId: PlayerId?) { default.setPlayerId(playerId); builtin?.playerId = playerId }
    override fun setClock(clock: Clock) = default.setClock(clock)

    override fun supportsFormat(format: Format): Boolean = getFormatSupport(format) != AudioSink.SINK_FORMAT_UNSUPPORTED

    override fun getFormatSupport(format: Format): Int {
        if (format.sampleMimeType == MIME_DSD) return if (museOn || usb.current() != null) AudioSink.SINK_FORMAT_SUPPORTED_DIRECTLY else AudioSink.SINK_FORMAT_UNSUPPORTED
        val dac = current()
        if (dac != null && (dacTakesAsIs(dac, format) || (!dac.isBuiltin && museOn && readable(format)))) return AudioSink.SINK_FORMAT_SUPPORTED_DIRECTLY
        return default.getFormatSupport(format)
    }

    override fun getCurrentPositionUs(sourceEnded: Boolean): Long {
        val r = route ?: return default.getCurrentPositionUs(sourceEnded)
        if (r.needsStart) return lastPositionUs
        lastPositionUs = r.startMediaTimeUs + r.dac.played() * 1_000_000L / r.rate
        return lastPositionUs
    }

    override fun configure(audioSinkConfig: AudioSink.AudioSinkConfig) {
        val item = runCatching {
            val id = audioSinkConfig.mediaPeriodId ?: return@runCatching null
            val tl = audioSinkConfig.timeline
            if (tl.isEmpty) return@runCatching null
            val period = tl.getPeriodByUid(id.periodUid, Timeline.Period())
            tl.getWindow(period.windowIndex, Timeline.Window()).mediaItem
        }.getOrNull()
        fed = false
        streamEnds()
        configureWith(Config(audioSinkConfig.format, audioSinkConfig.preferredBufferSizeOverride, audioSinkConfig.outputChannelMapping?.toArray(), item))
    }

    @Suppress("OVERRIDE_DEPRECATION")
    override fun configure(inputFormat: Format, specifiedBufferSize: Int, outputChannels: IntArray?) {
        fed = false
        streamEnds()
        configureWith(Config(inputFormat, specifiedBufferSize, outputChannels, null))
    }

    private fun configureWith(c: Config) {
        config = c
        museGeneration = muse.generation
        val dac = current()
        generationSeen = dac?.generation ?: -1L
        val cur = route
        val d = def
        (pending as? Pending.ToUsb)?.route?.stage?.let { closeUnless(it, cur?.stage?.chain) }
        (pending as? Pending.DefReuse)?.let { /* its chain is the running one */ }
        val next = dac?.let { buildRoute(it, c, cur?.stage?.chain) }
        pending = when {
            // Nothing queued on the default side (first stream, after a flush): straight to the DAC.
            cur == null && next != null && d == null && !default.hasPendingData() -> { toUsb(next); null }
            cur == null && next == null && d == null -> { toDefault(c); null }
            cur == null && next == null -> {
                // MUSE in front of the default sink: the same plan keeps its chain (gapless), another one is set up again.
                val nd = buildDef(c, d!!.stage.chain)
                if (nd != null && nd.stage.chain === d.stage.chain) Pending.DefReuse(nd.stage, nd.plan) else { nd?.stage?.close(); Pending.ToDefault }
            }
            next == null -> Pending.ToDefault
            cur == null -> Pending.ToUsb(next, reuse = false)
            else -> Pending.ToUsb(next, reuse = cur.sameWire(next))
        }
    }

    override fun play() {
        playing = true
        route?.dac?.play() ?: default.play()
    }

    // Item transitions: the next buffer's timestamp re-anchors the position, as DefaultAudioSink does.
    override fun handleDiscontinuity() {
        val r = route
        if (r != null) { r.reanchor = true; return }
        def?.reanchor = true
        default.handleDiscontinuity()
    }

    override fun handleBuffer(buffer: ByteBuffer, presentationTimeUs: Long, encodedAccessUnitCount: Int): Boolean {
        val c = config ?: return false
        // DefaultAudioSink holds part of a buffer: it gets the rest of that one first, and only then can an output
        // switch, a MUSE change or a new configuration happen (at this buffer boundary).
        defHeld?.let { h ->
            val d = def
            when {
                // The renderer's own buffer, passed straight through: done once DefaultAudioSink took all of it.
                h === buffer && route == null && d == null -> return toDefaultSink(buffer, presentationTimeUs, encodedAccessUnitCount)
                // MUSE's output in front of it: written out before anything else.
                d != null && d.stage.pendingOutput === h -> if (!writeOut(d.stage, ::writeDefault)) return false
                else -> error("DefaultAudioSink holds a buffer this sink no longer has")
            }
        }
        followDac(c)
        followMuse(c)
        // A pending change: the current output plays out what it has, then the next one takes over.
        when (val p = pending) {
            null -> Unit
            Pending.ToDefault -> {
                val r = route
                val d = def
                if (r != null) {
                    if (!drain(r, untilPlayed = true)) return false
                } else if (d != null && !drainStage(d.stage, ::writeDefault, chainToo = true)) return false
                toDefault(config!!)   // followDac may have changed it
            }
            is Pending.DefReuse -> {
                val d = def!!
                if (!drainStage(d.stage, ::writeDefault, chainToo = false)) return false
                d.stage = p.stage
                pending = null
            }
            is Pending.ToUsb -> {
                val r = route
                if (r == null) {
                    val d = def
                    if (d != null && !drainStage(d.stage, ::writeDefault, chainToo = true)) return false
                    if (default.hasPendingData()) { default.playToEndOfStream(); return false }
                    flushDefault()
                    d?.stage?.close(); def = null
                    if (!toUsb(p.route)) return handleDefault(buffer, presentationTimeUs, encodedAccessUnitCount)
                } else if (p.reuse) {
                    // Gapless: end the old processing (trims its padding; another chain plays its tail first), keep the DAC running.
                    val keepChain = p.route.stage.chain != null && p.route.stage.chain === r.stage.chain
                    if (!drain(r, untilPlayed = false, chainToo = !keepChain)) return false
                    p.route.startMediaTimeUs = r.startMediaTimeUs
                    p.route.needsStart = r.needsStart
                    if (!keepChain) r.stage.close()
                    route = p.route
                    pending = null
                    if (p.route.plan != r.plan) reportUsb(p.route)
                } else {
                    if (!drain(r, untilPlayed = true)) return false
                    closeUnless(r.stage, p.route.stage.chain)
                    if (p.route.dac !== r.dac) r.dac.flush()
                    if (!toUsb(p.route)) return handleDefault(buffer, presentationTimeUs, encodedAccessUnitCount)
                }
            }
        }
        fed = true
        val r = route ?: return handleDefault(buffer, presentationTimeUs, encodedAccessUnitCount)
        if (r.needsStart) {
            r.startMediaTimeUs = maxOf(0L, presentationTimeUs)
            r.needsStart = false
            r.reanchor = false
        } else if (r.reanchor) {
            // Where this buffer should start by the frames written so far, against where it says it starts.
            val expected = r.startMediaTimeUs + r.dac.written() * 1_000_000L / r.rate
            r.startMediaTimeUs += presentationTimeUs - expected
            r.reanchor = false
        }
        val consumed = feed(r.stage, buffer) { b -> writeDac(r, b) }
        if (r.srcFloat && !r.inexactReported && r.dac.inexact() > 0) {
            // The decoder's float was not the source's integers after all: say so in the signal path.
            r.inexactReported = true
            stream?.let { s -> stream = s.copy(exact = false); usb.reportStream(stream) }
        }
        return consumed
    }

    /** The default output: through MUSE when it runs in front, else straight. */
    private fun handleDefault(buffer: ByteBuffer, presentationTimeUs: Long, encodedAccessUnitCount: Int): Boolean {
        val d = def ?: return toDefaultSink(buffer, presentationTimeUs, encodedAccessUnitCount)
        if (d.startPtsUs < 0) { d.startPtsUs = maxOf(0L, presentationTimeUs); d.framesOut = 0 }
        else if (d.reanchor) {
            // An item transition: the next output says the time this buffer says, so DefaultAudioSink re-syncs as it would.
            d.startPtsUs = presentationTimeUs - d.framesOut * 1_000_000L / d.outFormat.sampleRate
            d.reanchor = false
        }
        return feed(d.stage, buffer) { b -> writeDefault(b) }
    }

    private fun writeDac(r: Route, b: ByteBuffer): Boolean {
        val n = r.dac.write(b)
        if (n > 0) b.position(b.position() + n)
        return !b.hasRemaining()
    }

    private fun writeDefault(b: ByteBuffer): Boolean {
        val d = def ?: return true
        val before = b.remaining()
        // The time of the buffer's first frame; a buffer handed again keeps the time it was first handed with.
        val pts = d.startPtsUs + d.framesOut * 1_000_000L / d.outFormat.sampleRate
        val done = toDefaultSink(b, pts, 1)
        val took = before - b.remaining()
        d.framesOut += took / (4 * d.outFormat.channelCount)
        return done && !b.hasRemaining()
    }

    /** Every buffer reaches DefaultAudioSink here, so the same-buffer rule ([defHeld]) holds. */
    private fun toDefaultSink(b: ByteBuffer, presentationTimeUs: Long, encodedAccessUnitCount: Int): Boolean {
        val held = defHeld
        check(held == null || held === b) { "DefaultAudioSink still holds another buffer" }
        val pts = if (held != null) defHeldPts else presentationTimeUs
        // A write error can come after DefaultAudioSink took the buffer: it then holds it as after a false.
        val done = try { default.handleBuffer(b, pts, encodedAccessUnitCount) } catch (e: Throwable) { defHeld = b; defHeldPts = pts; throw e }
        if (done) defHeld = null else { defHeld = b; defHeldPts = pts }
        return done
    }

    /** DefaultAudioSink drops what it holds, the held buffer included. */
    private fun flushDefault() {
        default.flush()
        defHeld = null
    }

    /** A DAC came or went (plug, unplug, setting): switch outputs now, from this buffer on. */
    private fun followDac(c: Config) {
        val dac = current()
        val gen = dac?.generation ?: -1L
        val r = route
        if (r != null && (r.dac.closed || r.dac.lost)) {
            Log.w(TAG, "[output] ${r.dac.name} lost, continuing on the next output")
            generationSeen = gen
            // A USB DAC went: the built-in one takes over as it is when that is on. A format Android refused goes the ordinary way.
            val next = if (dac != null && dac !== r.dac) buildRoute(dac, midStream(c)) else null
            if (next == null) { toDefault(c); return }
            r.dac.flush(); r.stage.close()
            (pending as? Pending.ToUsb)?.route?.stage?.let { closeUnless(it, next.stage.chain) }
            toUsb(next)
            return
        }
        if (gen == generationSeen) return
        generationSeen = gen
        // "Bit-perfect output" went on or off, or a USB DAC came while the built-in one plays: what is queued plays out first.
        if (r?.dac?.isBuiltin == true || (r == null && dac?.isBuiltin == true)) {
            configureWith(midStream(c))
            return
        }
        if (r == null && dac != null && pending == null) {
            val next = buildRoute(dac, c) ?: return
            Log.i(TAG, "[output/usb] kicking off old output")
            flushDefault()
            def?.stage?.close(); def = null
            if (!toUsb(next)) return
        }
    }

    /** [c] for the rest of a stream that has begun: its encoder delay is already gone. */
    private fun midStream(c: Config): Config = if (!fed || c.format.encoderDelay <= 0) c else c.copy(format = c.format.buildUpon().setEncoderDelay(0).build())

    /** MUSE settings changed: plan again; the same output keeps going with the new chain, another output is set up again. */
    private fun followMuse(c: Config) {
        val g = muse.generation
        if (g == museGeneration || pending != null) return
        museGeneration = g
        val r = route
        if (r != null) {
            val next = buildRoute(r.dac, c, r.stage.chain) ?: return
            if (next.plan == r.plan) { closeUnless(next.stage, r.stage.chain); return }
            val oldChain = r.stage.chain
            val newChain = next.stage.chain
            if (next.sameWire(r) && oldChain != null && newChain != null) {
                // Same wire format: swap the chain in place (the new settings from the next buffer on).
                if (oldChain !== newChain) oldChain.close()
                r.stage.chain = newChain
                route = Route(r.dac, r.format, next.plan, r.rate, r.channels, r.srcBytes, r.srcFloat, r.srcBits, r.mode, r.stage).also {
                    it.startMediaTimeUs = r.startMediaTimeUs; it.needsStart = r.needsStart; it.reanchor = r.reanchor
                }
                reportUsb(route!!)
                return
            }
            pending = Pending.ToUsb(next, reuse = next.sameWire(r))
            return
        }
        val d = def
        val nd = buildDef(c, d?.stage?.chain)
        if (d == null && nd == null) return
        if (d != null && nd != null) {
            val oldChain = d.stage.chain; val newChain = nd.stage.chain
            if (oldChain != null && newChain != null && newChain.params.sameOutput(oldChain.params)) {
                if (oldChain !== newChain) oldChain.close()
                d.stage.chain = newChain
                def = DefRoute(nd.plan, d.outFormat, d.stage).also { it.startPtsUs = d.startPtsUs; it.framesOut = d.framesOut; it.reanchor = d.reanchor }
                muse.report(nd.plan, OutputCaps.ANDROID)
                return
            }
        }
        closeUnless(nd?.stage, d?.stage?.chain)
        pending = Pending.ToDefault
    }

    /**
     * Queues [input] through the stage (trimming/mapping, then the chain) into [write]. True when [input] is consumed.
     * [write] takes from a buffer and says whether it took all of it.
     */
    private fun feed(s: Stage, input: ByteBuffer, write: (ByteBuffer) -> Boolean): Boolean {
        val chain = s.chain
        while (true) {
            if (!writeOut(s, write)) return false
            if (chain != null && chain.pending() > 0) { readChain(s, chain); continue }
            if (s.pipeline.isOperational) {
                val out = s.pipeline.output
                if (out.hasRemaining()) {
                    if (chain != null) { if (chain.process(out) == 0) return false } else s.pendingOutput = out
                    continue
                }
                if (!input.hasRemaining()) return true
                val before = input.position()
                s.pipeline.queueInput(input)
                if (input.position() == before && !s.pipeline.output.hasRemaining()) return false
            } else {
                if (!input.hasRemaining()) return true
                if (chain != null) { if (chain.process(input) == 0) return false }
                else { if (s.pendingOutput !== input) s.pendingOutput = input; return writeOut(s, write) }
            }
        }
    }

    private fun readChain(s: Stage, chain: MuseChain) {
        val b = s.outBuffer(chain.pending())
        b.clear(); chain.read(b); b.flip()
        s.pendingOutput = b
    }

    /** Writes the pending output. True when nothing is left. */
    private fun writeOut(s: Stage, write: (ByteBuffer) -> Boolean): Boolean {
        val b = s.pendingOutput ?: return true
        if (!write(b)) return false
        s.pendingOutput = null
        return true
    }

    /** Ends a stage's processing (trimming tail, then with [chainToo] the chain's tail) and writes all of it. True when done. */
    private fun drainStage(s: Stage, write: (ByteBuffer) -> Boolean, chainToo: Boolean): Boolean {
        if (!s.endOfStream) {
            s.pipeline.queueEndOfStream()
            s.endOfStream = true
        }
        val chain = s.chain
        while (true) {
            if (!writeOut(s, write)) return false
            if (chain != null && chain.pending() > 0) { readChain(s, chain); continue }
            if (s.pipeline.isOperational) {
                val o = s.pipeline.output
                if (o.hasRemaining()) { if (chain != null) chain.process(o) else s.pendingOutput = o; continue }
            }
            if (chain != null && chainToo && !s.chainDrained) {
                s.chainDrained = true
                chain.drain()
                continue
            }
            return true
        }
    }

    /** Ends [r]'s processing and writes its tail; [untilPlayed]: also waits for the DAC to play it all. True when done. */
    private fun drain(r: Route, untilPlayed: Boolean, chainToo: Boolean = true): Boolean {
        if (!drainStage(r.stage, { b -> writeDac(r, b) }, chainToo)) return false
        if (!untilPlayed) return true
        r.dac.endOfStream(true)
        val done = r.dac.closed || r.dac.played() >= r.dac.written()
        if (done) lastPositionUs = getCurrentPositionUs(false)
        return done
    }

    override fun playToEndOfStream() {
        val r = route
        if (r == null) {
            val d = def
            if (d != null && !drainStage(d.stage, ::writeDefault, chainToo = true)) return
            return default.playToEndOfStream()
        }
        drain(r, untilPlayed = true)
    }

    private fun Stage.holding() = pendingOutput != null || (chain?.pending() ?: 0) > 0

    override fun isEnded(): Boolean {
        val r = route
        if (r == null) {
            val d = def
            if (d != null && d.stage.holding()) return false
            return default.isEnded()
        }
        return r.stage.endOfStream && !r.stage.holding() && (r.dac.closed || r.dac.played() >= r.dac.written())
    }

    override fun hasPendingData(): Boolean {
        val r = route
        if (r == null) {
            val d = def
            if (d != null && d.stage.holding()) return true
            return default.hasPendingData()
        }
        return r.stage.holding() || (!r.dac.closed && r.dac.played() < r.dac.written())
    }

    // Bit-perfect: no speed change, no software volume, no silence skipping on the DAC.
    override fun setPlaybackParameters(playbackParameters: PlaybackParameters) = default.setPlaybackParameters(playbackParameters)
    override fun getPlaybackParameters(): PlaybackParameters = if (onUsb) PlaybackParameters.DEFAULT else default.playbackParameters
    override fun setSkipSilenceEnabled(skipSilenceEnabled: Boolean) = default.setSkipSilenceEnabled(skipSilenceEnabled)
    override fun getSkipSilenceEnabled(): Boolean = if (onUsb) false else default.skipSilenceEnabled
    override fun setAudioAttributes(audioAttributes: AudioAttributes) { default.setAudioAttributes(audioAttributes); builtin?.attributes = audioAttributes }
    override fun getAudioAttributes(): AudioAttributes? = default.audioAttributes
    override fun setAudioSessionId(audioSessionId: Int) { default.setAudioSessionId(audioSessionId); builtin?.sessionId = audioSessionId }
    override fun setAuxEffectInfo(auxEffectInfo: AuxEffectInfo) = default.setAuxEffectInfo(auxEffectInfo)
    override fun setOutputStreamOffsetUs(outputStreamOffsetUs: Long) = default.setOutputStreamOffsetUs(outputStreamOffsetUs)
    override fun getAudioTrackBufferSizeUs(): Long {
        val r = route ?: return default.audioTrackBufferSizeUs
        return r.dac.capacity() * 1_000_000L / r.rate
    }
    override fun enableTunnelingV21() = default.enableTunnelingV21()
    override fun disableTunneling() = default.disableTunneling()
    @androidx.annotation.RequiresApi(29) override fun setOffloadMode(offloadMode: Int) = default.setOffloadMode(offloadMode)
    @androidx.annotation.RequiresApi(29) override fun setOffloadDelayPadding(delayInFrames: Int, paddingInFrames: Int) = default.setOffloadDelayPadding(delayInFrames, paddingInFrames)
    override fun setVolume(volume: Float) = default.setVolume(volume)
    override fun setPreferredDevice(audioDeviceInfo: android.media.AudioDeviceInfo?) { default.setPreferredDevice(audioDeviceInfo); builtin?.preferredDevice = audioDeviceInfo }

    override fun pause() {
        playing = false
        route?.dac?.pause() ?: default.pause()
    }

    private fun resetStage(s: Stage) {
        s.pendingOutput = null
        s.endOfStream = false
        s.chainDrained = false
        s.pipeline.flush(AudioProcessor.StreamMetadata.DEFAULT)
        s.chain?.reset()
    }

    override fun flush() {
        route?.let { r ->
            r.dac.flush()
            resetStage(r.stage)
            r.needsStart = true
        }
        def?.let { d -> resetStage(d.stage); d.startPtsUs = -1L; d.framesOut = 0 }
        flushDefault()
        // A pending change has nothing left to wait for now.
        val c = config
        when (val p = pending) {
            null -> Unit
            Pending.ToDefault -> c?.let { toDefault(it) }
            is Pending.DefReuse -> { def?.stage = p.stage; resetStage(p.stage); pending = null }
            is Pending.ToUsb -> {
                route?.let { it.stage.pendingOutput = null; closeUnless(it.stage, p.route.stage.chain) }
                def?.stage?.close(); def = null
                p.route.stage.chain?.reset()
                toUsb(p.route)
            }
        }
        lastPositionUs = AudioSink.CURRENT_POSITION_NOT_SET
    }

    override fun reset() {
        route?.let { it.dac.flush(); it.stage.pipeline.reset(); it.stage.close() }
        def?.let { it.stage.pipeline.reset(); it.stage.close() }
        (pending as? Pending.ToUsb)?.route?.stage?.close()
        route = null
        def = null
        pending = null
        config = null
        lastPositionUs = AudioSink.CURRENT_POSITION_NOT_SET
        usb.reportStream(null)
        directHost?.report(null)
        muse.report(null, null)
        default.reset()
        defHeld = null
    }

    override fun release() { default.release(); builtin?.releaseProvider() }

    companion object {
        private const val TAG = "UsbAudioSink"
        /** Never one of UsbDacManager's (they count up from 1). */
        private const val BUILTIN_GENERATION = -2L
    }
}
