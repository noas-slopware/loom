package codes.noa.arc.proto

import kotlinx.serialization.Serializable
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.buildJsonObject
import kotlinx.serialization.json.put
import kotlinx.serialization.json.putJsonArray
import kotlinx.serialization.json.addJsonObject
import kotlinx.serialization.json.JsonNull
import java.time.Instant

/**
 * Collects the stretches of a track that were actually heard (doc 11.4). Seeks and pauses close the current range;
 * `playedSeconds` is the sum of the ranges.
 */
class HeardRanges {
    @Serializable data class Range(val start: Double, val end: Double)

    private val done = ArrayList<Range>()
    private var openStart: Double? = null
    var startedAt: Instant? = null
        private set

    /** Playback (re)started at [posSec]. */
    fun play(posSec: Double, now: Instant = Instant.now()) {
        if (startedAt == null) startedAt = now
        if (openStart == null) openStart = posSec
    }

    /** Playback stopped being audible at [posSec] (pause, seek-away, stop, end). */
    fun stop(posSec: Double) {
        val s = openStart ?: return
        if (posSec > s) done += Range(s, posSec)
        openStart = null
    }

    /** Seek from [fromSec] to [toSec]; keeps playing state. */
    fun seek(fromSec: Double, toSec: Double, playing: Boolean) {
        stop(fromSec); if (playing) openStart = toSec
    }

    val isOpen get() = openStart != null
    fun ranges(): List<Range> = merged(done)
    fun playedSeconds(): Double = ranges().sumOf { it.end - it.start }

    companion object {
        fun merged(rs: List<Range>): List<Range> {
            val sorted = rs.sortedBy { it.start }; val out = ArrayList<Range>()
            for (r in sorted) {
                val last = out.lastOrNull()
                if (last != null && r.start <= last.end) out[out.size - 1] = Range(last.start, maxOf(last.end, r.end)) else out += r
            }
            return out
        }
    }
}

/** `playHistory` /sync mutation (doc 11.4). */
fun playHistoryMutation(
    profileId: String, trackId: String, ranges: HeardRanges, lengthSeconds: Int?, format: String?,
    endedAt: Instant, zoneId: String? = null, contextType: String = "track", contextId: String? = null, playedHow: String = "manual",
): JsonObject = buildJsonObject {
    put("mutationType", "playHistory")
    put("timestamp", endedAt.toString())
    put("profileId", profileId)
    zoneId?.let { put("zoneId", it) }
    put("trackId", trackId)
    put("playedSeconds", Math.round(ranges.playedSeconds()).toInt())
    if (lengthSeconds != null) put("lengthSeconds", lengthSeconds) else put("lengthSeconds", JsonNull)
    put("contextType", contextType)
    if (contextId != null) put("contextId", contextId) else put("contextId", JsonNull)
    put("playedHow", playedHow)
    if (format != null) put("format", format) else put("format", JsonNull)
    put("startedAt", (ranges.startedAt ?: endedAt).toString())
    put("endedAt", endedAt.toString())
    putJsonArray("ranges") { ranges.ranges().forEach { r -> addJsonObject { put("start", r.start); put("end", r.end) } } }
}
