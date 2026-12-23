package codes.noa.arc.proto

import org.junit.Test
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import kotlinx.serialization.json.JsonObject

class SourcePathTest {
    private val flac = SignalStep(type = "source", format = "Flac", quality = "lossless", sample_rate = 44100, bits_per_sample = 16, channels = 2)
    private fun label(steps: List<PathStep>, vararg muse: String) = Tier.worst(steps.map { it.quality } + muse)?.label

    @Test fun streamedAsItIs() {
        val p = sourcePath(PlaybackInfo(sourceSignalPath = listOf(flac)), Quality.Original)
        assertEquals(listOf("Source" to "FLAC 44.1 kHz 16bit 2ch", "Streaming to ARC" to "MUSE Precision Audio Control"), p.map { it.title to it.detail })
        assertEquals("Lossless", label(p))
        assertEquals("High Quality", label(p, "lossless", "high"))
    }

    @Test fun aLossyStreamStaysLossyBehindMuse() {
        val p = sourcePath(PlaybackInfo(sourceSignalPath = listOf(flac)), Quality.LossyHigh)
        assertEquals("Lossy", label(p))
        assertEquals("Lossy", label(p, "enhanced", "lossless"))
    }

    @Test fun anOpusDownloadOfAFlacIsLossy() {
        val meta = ArcJson.parseToJsonElement("""{"quality":"LossyHigh","track_format":{"format":"Opus","sample_rate":48000,"quality":"low"},"signal_path":[
            {"type":"source","format":"Flac","quality":"lossless","sample_rate":44100,"bits_per_sample":16,"channels":2},
            {"type":"encoding","quality":"low","description":"Opus 48kHz 2ch 256kbps"}]}""") as JsonObject
        val p = sourcePath(PlaybackInfo(sourceSignalPath = listOf(flac)), Quality.Original, TrackFile("50:9:1", meta = meta, quality = "LossyHigh"))
        assertEquals(listOf("Source", "Converted for download", "Downloaded"), p.map { it.title })
        assertEquals("Opus 48kHz 2ch 256kbps", p[1].detail)
        assertEquals("Balanced" to "low", p[2].detail to p[2].quality)
        assertEquals("Lossy", label(p))
    }

    @Test fun theCoresConversionsHaveNames() {
        val p = sourcePath(PlaybackInfo(sourceSignalPath = listOf(flac,
            SignalStep(type = "upgrade_bit_depth", quality = "lossless", from_bits_per_sample = 16, to_bits_per_sample = 64),
            SignalStep(type = "pcm_sample_rate_conversion", quality = "high", from_sample_rate = 44100, to_sample_rate = 48000),
            SignalStep(type = "truncate", quality = "lossless", from_bits_per_sample = 64, to_bits_per_sample = 24),
            SignalStep(type = "encoding", quality = "low", description = "Opus 48kHz 2ch 256kbps"))), Quality.LossyHigh)
        assertEquals(listOf("Bit depth conversion" to "16bit to 64bit Float", "Sample rate conversion" to "44.1kHz to 48kHz",
            "Bit depth conversion" to "64bit Float to 24bit", "Streaming to ARC" to "Opus 48kHz 2ch 256kbps"), p.drop(1).map { it.title to it.detail })
        assertEquals("Lossy", label(p))
    }

    @Test fun nothingKnown() = assertNull(Tier.worst(emptyList()))
}
