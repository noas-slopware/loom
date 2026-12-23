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

    @Test fun nothingKnown() = assertNull(Tier.worst(emptyList()))
}
