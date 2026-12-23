package codes.noa.arc.proto

import java.util.Locale
import kotlinx.serialization.Serializable
import kotlinx.serialization.builtins.ListSerializer
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.contentOrNull

/** One row of the signal path before MUSE and the output (docs/arc-protocol.md 19.7). [quality] is a [Tier] by name. */
@Serializable data class PathStep(val type: String, val title: String, val detail: String, val quality: String)

/** The tiers of the signal path from best to worst; a path is as good as its worst step. */
enum class Tier(val wire: String, val label: String) {
    Lossless("lossless", "Lossless"), Enhanced("enhanced", "Enhanced"), High("high", "High Quality"), Low("low", "Lossy");

    companion object {
        fun of(wire: String?): Tier = entries.firstOrNull { it.wire == wire?.lowercase() } ?: if (wire?.lowercase() == "lossy") Low else Lossless
        /** Null when there is no step to judge by. */
        fun worst(steps: Iterable<String?>): Tier? = steps.map(::of).maxOrNull()
    }
}

/**
 * What the Core did to the track before it got here: the source it has, and the conversion to the quality asked for.
 * [file] is the downloaded file when it plays from one; it has its own path in its meta (an Opus download of a FLAC is lossy).
 */
fun sourcePath(info: PlaybackInfo, quality: Quality, file: TrackFile? = null): List<PathStep> {
    val own = (file?.meta?.get("signal_path"))?.let { runCatching { ArcJson.decodeFromJsonElement(ListSerializer(SignalStep.serializer()), it) }.getOrNull() }
    val ofFile = file?.format?.let { runCatching { ArcJson.decodeFromJsonElement(SignalStep.serializer(), it) }.getOrNull() }?.copy(type = "source")
    val steps = own?.takeIf { it.isNotEmpty() } ?: info.sourceSignalPath?.takeIf { it.isNotEmpty() } ?: listOfNotNull(ofFile)
    val out = steps.mapTo(mutableListOf()) { s ->
        val tier = Tier.of(s.quality).wire
        when (s.type ?: "source") {
            "source" -> PathStep("source", "Source", s.sourceText(), tier)
            "encoding" -> PathStep("encoding", if (file != null) "Converted for download" else "Streaming to ARC", s.description.orEmpty(), tier)
            else -> PathStep(s.type!!, s.title ?: CONVERSIONS[s.type] ?: s.type, s.conversionText(), tier)
        }
    }
    if (file != null) {
        val got = Quality.entries.firstOrNull { it.wire.equals(file.quality ?: file.meta.text("quality"), ignoreCase = true) } ?: Quality.Original
        val name = when (got) { Quality.LossyHigh -> "Balanced"; Quality.Lossy -> "Bandwidth Optimized"; Quality.Cd -> "CD Quality"; Quality.Original -> "Original Format" }
        out += PathStep("downloaded", "Downloaded", name, Tier.of(file.format.text("quality")).wire)
    } else if (steps.none { it.type == "encoding" }) {   // the encoder's row already is the stream's
        out += PathStep("stream", "Streaming to ARC", "MUSE Precision Audio Control", (if (quality == Quality.Original || quality == Quality.Cd) Tier.Lossless else Tier.Low).wire)
    }
    return out
}

/** The Core's own conversions before it encodes (its TranscodeStream), in the words of MUSE's steps. */
private val CONVERSIONS = mapOf("upgrade_bit_depth" to "Bit depth conversion", "truncate" to "Bit depth conversion", "dither" to "Bit depth conversion",
    "pcm_sample_rate_conversion" to "Sample rate conversion", "dsd_to_pcm" to "DSD to PCM conversion",
    "channel_mixing" to "Channel mixing", "channel_mapping" to "Channel mapping")

private fun SignalStep.conversionText(): String {
    description?.takeIf { it.isNotEmpty() }?.let { return it }
    fun depth(bits: Int) = if (bits == 64) "64bit Float" else "${bits}bit"
    fun rate(hz: Int) = if (hz % 1000 == 0) "${hz / 1000}kHz" else "%.1fkHz".format(Locale.ROOT, hz / 1000.0)
    return when {
        from_bits_per_sample != null && to_bits_per_sample != null -> "${depth(from_bits_per_sample)} to ${depth(to_bits_per_sample)}"
        from_sample_rate != null && to_sample_rate != null -> "${rate(from_sample_rate)} to ${rate(to_sample_rate)}"
        else -> ""
    }
}

private fun JsonObject?.text(key: String): String? = (this?.get(key) as? JsonPrimitive)?.contentOrNull

/** ARC's source line: "FLAC 96 kHz 24bit 2ch". */
private fun SignalStep.sourceText(): String = listOfNotNull(
    format?.uppercase(Locale.ROOT)?.takeIf { it.isNotEmpty() },
    sample_rate?.takeIf { it > 0 }?.let { if (it % 1000 == 0) "${it / 1000} kHz" else "%.1f kHz".format(Locale.ROOT, it / 1000.0) },
    bits_per_sample?.takeIf { it > 0 }?.let { "${it}bit" },
    channels?.takeIf { it > 0 }?.let { "${it}ch" },
).joinToString(" ")
