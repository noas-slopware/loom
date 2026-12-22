package codes.noa.arc.player.muse

import androidx.annotation.OptIn
import androidx.media3.common.C
import androidx.media3.common.Format
import androidx.media3.common.MimeTypes
import androidx.media3.common.util.UnstableApi
import codes.noa.arc.proto.DspSettings
import codes.noa.arc.proto.EqBand
import codes.noa.arc.proto.levelingGainDb
import codes.noa.arc.muse.jni.MuseFmt
import codes.noa.arc.muse.jni.MuseParams
import codes.noa.arc.muse.jni.NativeBand
import java.util.Locale

/** The DSD stream Loom ARC's DSF/DFF extractors produce: bytes of 8 one-bit samples, MSB first, channels byte-interleaved. */
const val MIME_DSD = "audio/x-arc-dsd"

/** One element of the signal path (19.7): engine `type`, row title, detail, quality tier. */
data class PathStage(val type: String, val title: String, val detail: String, val quality: String)

/** What an output takes. Android's mixer takes float at common rates; a USB DAC what its alt settings list. */
data class OutputCaps(
    val usb: Boolean,
    /** PCM rates for 2 channels. */
    val rates: List<Int>,
    /** Deepest integer PCM the output takes (USB); 0 = float (Android). */
    val bits: Int,
    /** DoP/dCS at this PCM rate (24-bit words) works. */
    val dop: (Int) -> Boolean = { false },
    val name: String = "",
    /** Deepest integer depth at a rate (one alt setting carries both; 0 = float). */
    val bitsAt: (Int) -> Int = { bits },
) {
    companion object {
        /** Android's output (AudioTrack float; the mixer resamples what it must). */
        val ANDROID = OutputCaps(false, listOf(44100, 48000, 88200, 96000, 176400, 192000), 0, name = "Android")
    }
}

/** Loudness of the playing track from the Core (`/playback/info`, 19.3.5) and whether the album pair applies. */
data class Loudness(val trackGainDb: Double?, val trackPeakDb: Double?, val albumGainDb: Double?, val albumPeakDb: Double?, val album: Boolean = false)

/**
 * What the sink does with one stream: [chain] null = bypass (bit-perfect, today's path); [dsdDirect] DoP/dCS straight
 * to the DAC; otherwise the native chain with its output format.
 */
data class MusePlan(val chain: MuseParams?, val dsdDirect: Int = 0, val stages: List<PathStage> = emptyList()) {
    val bypass: Boolean get() = chain == null && dsdDirect == 0
}

@OptIn(UnstableApi::class)
object MusePlanner {
    val BAND_TYPES = listOf("peak_dip", "low_shelf", "high_shelf", "low_pass", "high_pass", "band_pass", "band_stop")
    private val SRC_MODES = listOf("for_compatibility_only", "max_pcm_rate", "max_pcm_rate_power_of_2", "fixed_rate")

    fun bandType(t: String) = BAND_TYPES.indexOf(t).coerceAtLeast(0)
    private fun bands(b: List<EqBand>) = b.map { NativeBand(bandType(it.type), it.enabled != false, it.frequency.toDouble(), it.gainDb ?: 0.0, it.q ?: 1.0, (it.slope ?: 6).toDouble()) }

    /** Rate pick of 19.3.7 (the same rule as muse::pickRate; [MuseTest] checks they agree). */
    fun pickRate(src: Int, rates: List<Int>, mode: Int, fixed: Int): Int {
        val r = rates.distinct().sorted()
        if (r.isEmpty()) return src
        fun fam(a: Int, b: Int) = (a % 11025 == 0) == (b % 11025 == 0)
        fun compat(): Int {
            if (src in r) return src
            val f = r.filter { fam(it, src) }
            return f.firstOrNull { it >= src } ?: r.firstOrNull { it >= src } ?: f.lastOrNull() ?: r.last()
        }
        return when (mode) {
            1 -> r.last()
            2 -> r.filter { it >= src && it % src == 0 && Integer.bitCount(it / src) == 1 }.maxOrNull() ?: compat()
            3 -> if (fixed in r) fixed else compat()
            else -> compat()
        }
    }

    /** The PCM rate the DSD decimator gives (muse::DsdToPcm). */
    fun dsdPcmRate(dsdRate: Int): Int { val d = maxOf(1, dsdRate / 176400 / 8); return dsdRate / (8 * d) }

    fun rateLabel(hz: Int): String = if (hz % 1000 == 0) "${hz / 1000}kHz" else String.format(Locale.ROOT, "%.1fkHz", hz / 1000.0)
    fun dbLabel(db: Double): String { val v = if (kotlin.math.abs(db) < 0.05) 0.0 else db; return String.format(Locale.ROOT, "%s%.1fdB", if (v > 0) "+" else "", v) }

    private fun bitsOf(enc: Int, floatBits: Int): Int = when (enc) {
        C.ENCODING_PCM_16BIT -> 16; C.ENCODING_PCM_24BIT -> 24; C.ENCODING_PCM_32BIT -> 32; C.ENCODING_PCM_FLOAT -> floatBits; else -> 0
    }

    private fun fmtOf(enc: Int): Int? = when (enc) {
        C.ENCODING_PCM_16BIT -> MuseFmt.S16; C.ENCODING_PCM_24BIT -> MuseFmt.S24; C.ENCODING_PCM_32BIT -> MuseFmt.S32; C.ENCODING_PCM_FLOAT -> MuseFmt.F32; else -> null
    }

    /**
     * Plans one stream (19.2). [settings] are the preset's (with defaults); [floatBits] the integer depth a float stream
     * stands for (0 unknown); [dsdStrategy] the device setting ("dop", "dcs" or "convert_to_pcm"); [museOn] false when
     * the library is missing (then only bypass and DSD direct are possible).
     */
    fun plan(settings: DspSettings, input: Format, floatBits: Int, out: OutputCaps, loudness: Loudness?, dsdStrategy: String = "dop", museOn: Boolean = true,
             force: Boolean = false): MusePlan {
        val s = settings.withDefaults()
        val dsd = input.sampleMimeType == MIME_DSD
        val rate = input.sampleRate
        val ch = input.channelCount
        val any = s.anyEnabled()
        // DSD straight to the DAC as DoP/dCS: only when nothing needs PCM (19.2 step 3).
        if (dsd) {
            val dopRate = rate / 16
            if (out.usb && dsdStrategy != "convert_to_pcm" && !any && ch == 2 && out.dop(dopRate))
                return MusePlan(null, if (dsdStrategy == "dcs") 2 else 1, listOf(PathStage("dsd_encapsulate",
                    if (dsdStrategy == "dcs") "Initial dCS method" else "DSD over PCM v1.0 (DoP)", "DSD${rate / 44100} to ${rateLabel(dopRate)} 24bit", "lossless")))
        }
        if (!museOn) return MusePlan(null)
        val inFmt = if (dsd) MuseFmt.DSD else fmtOf(input.pcmEncoding) ?: return MusePlan(null)
        val srcBits = if (dsd) 1 else bitsOf(input.pcmEncoding, floatBits)
        val pcmRate = if (dsd) dsdPcmRate(rate) else rate
        val srcS = s.src!!
        val mode = SRC_MODES.indexOf(srcS.mode).coerceAtLeast(0)
        val outRate = pickRate(pcmRate, out.rates, mode, srcS.sampleRate ?: 44100)
        val outBitsCap = if (out.usb) out.bitsAt(outRate).takeIf { it > 0 } ?: out.bits else 0
        val tooDeep = out.usb && outBitsCap > 0 && srcBits > outBitsCap
        val mixdown = ch > 2 && (out.usb || any)
        val active = force || dsd || any || outRate != pcmRate || tooDeep || mixdown
        if (!active) return MusePlan(null)

        val stages = ArrayList<PathStage>()
        val depth = when { dsd -> "1bit"; srcBits > 0 -> "${srcBits}bit"; else -> "32bit Float" }
        stages += PathStage("upgrade_bit_depth", "Bit depth conversion", "$depth to 64bit Float", "lossless")
        var dsdCut = 30000.0; var dsdGain = 6.0
        if (dsd) {
            val d = s.dsd!!
            dsdCut = when (d.filter) { "lowpass_24KHz" -> 24000.0; "lowpass_50KHz" -> 50000.0; "unfiltered" -> 0.0; else -> 30000.0 }
            dsdGain = d.gainDb ?: 6.0
            stages += PathStage("dsd_to_pcm", "DSD to PCM conversion",
                (if (dsdCut > 0) "${(dsdCut / 1000).toInt()}kHz Low Pass Filter" else "Unfiltered") + ", " + dbLabel(dsdGain) + ", " + rateLabel(pcmRate), "high")
        }
        val bal = s.balance!!
        val mono = bal.enabled == true && bal.mono == true
        if (ch > 2 && mixdown) stages += PathStage("channel_mixing", "Channel mixing", "${ch}ch to 2ch", "high")
        if (mono) stages += PathStage("channel_mixing", "Mono", "${ch}ch to mono", "high")
        val filter = srcS.filter ?: "minimum_phase_precise"
        if (outRate != pcmRate) stages += PathStage("pcm_sample_rate_conversion", "Sample rate conversion", "${rateLabel(pcmRate)} to ${rateLabel(outRate)}", "high")
        var gain = 0.0
        val headroom = if (any) s.headroomDb() else 0.0
        if (headroom > 0) { gain -= headroom; stages += PathStage("headroom_management", "Headroom adjustment", dbLabel(-headroom), "high") }
        val lev = s.leveling!!
        if (lev.enabled == true) {
            val album = lev.mode == "album" || (lev.mode == "auto" && loudness?.album == true)
            val useAlbum = album && loudness?.albumGainDb != null
            val (g, _) = levelingGainDb(lev, if (useAlbum) loudness?.albumGainDb else loudness?.trackGainDb, if (useAlbum) loudness?.albumPeakDb else loudness?.trackPeakDb)
            gain += g
            stages += PathStage("volume_leveling", "Volume leveling", dbLabel(g), "high")
        }
        val cf = s.crossfeed!!
        val crossfeed = cf.enabled == true && !mono && ch >= 2
        if (crossfeed) stages += PathStage("crossfeed", "Crossfeed", String.format(Locale.ROOT, "%d Hz, %.1f dB", (cf.frequency ?: 700.0).toInt(), cf.feedLevelDb ?: 6.0), "enhanced")
        val peq = s.peq!!
        val peqOn = peq.enabled == true
        if (peqOn) { val n = peq.bands!!.count { it.enabled != false }; stages += PathStage("parametric_eq", "Equalizer", "$n ${if (n == 1) "band" else "bands"}", "enhanced") }
        val hpS = s.hpeq!!
        val hp = hpS.parameters()
        val hpOn = s.hpeqOn && hp != null
        if (hpOn) stages += PathStage("headphone_eq", "Headphone EQ", hpS.productName ?: "", "enhanced")
        val balOn = bal.enabled == true && (bal.left != 0.0 || bal.right != 0.0)
        if (balOn) stages += PathStage("balance", "Balance", "L: ${dbLabel(minOf(0.0, bal.left))}  R: ${dbLabel(minOf(0.0, bal.right))}", "high")
        val (outFmt, outBits) = if (!out.usb) MuseFmt.F32 to 0 else when {
            outBitsCap <= 16 -> MuseFmt.S16 to 16
            outBitsCap <= 24 -> MuseFmt.S24 to 24
            else -> MuseFmt.S32 to outBitsCap
        }
        stages += if (outFmt == MuseFmt.F32) PathStage("truncate", "Bit depth conversion", "64bit Float to 32bit Float", "lossless")
            else PathStage("dither", "Bit depth conversion", "64bit Float to ${outBits}bit", "lossless")
        val params = MuseParams(
            inRate = rate, inChannels = ch, inFmt = inFmt, dsdPcmRate = 176400, dsdCutoffHz = dsdCut, dsdGainDb = dsdGain, mono = mono,
            outRate = if (outRate != pcmRate) outRate else 0, srcLinearPhase = filter.startsWith("linear_phase"), srcSmooth = filter.endsWith("_smooth"),
            gainDb = gain, crossfeed = crossfeed, cfFreq = cf.frequency ?: 700.0, cfFeedDb = cf.feedLevelDb ?: 6.0,
            peq = peqOn, peqBands = bands(peq.bands!!), peqGainDb = peq.gainDb ?: 0.0,
            hpeq = hpOn, hpeqBands = hp?.let { bands(it.bands ?: emptyList()) } ?: emptyList(), hpeqGainDb = hp?.gainDb ?: 0.0,
            balance = balOn, balLDb = bal.left, balRDb = bal.right, outFmt = outFmt, outBits = outBits, outChannels = 2,
        )
        return MusePlan(params, 0, stages)
    }
}
