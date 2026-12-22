package codes.noa.arc.proto

/**
 * The Core's inline HLS playlist (doc 6.3, 11.1): VOD, `#EXT-X-ROON-MEDIA-FORMAT:ogg/opus|ogg/flac`, segment lines
 * `__PLAYBACK_URI__/<transcodeId>/NNNNN.<opus|ogg>`. Each segment is a standalone Ogg stream.
 */
data class HlsPlaylist(val mediaFormat: String?, val targetDuration: Double?, val segments: List<Segment>, val text: String) {
    data class Segment(val durationSec: Double, val uri: String)
    val totalDurationSec get() = segments.sumOf { it.durationSec }

    companion object {
        const val TOKEN = "__PLAYBACK_URI__"

        fun parse(text: String): HlsPlaylist {
            val lines = text.replace("\r\n", "\n").split('\n').map { it.trim() }
            require(lines.firstOrNull() == "#EXTM3U") { "not an HLS playlist" }
            var fmt: String? = null; var target: Double? = null; var pending: Double? = null
            val segs = ArrayList<Segment>()
            for (l in lines) when {
                l.startsWith("#EXT-X-ROON-MEDIA-FORMAT:") -> fmt = l.substringAfter(':')
                l.startsWith("#EXT-X-TARGETDURATION:") -> target = l.substringAfter(':').toDoubleOrNull()
                l.startsWith("#EXTINF:") -> pending = l.substringAfter(':').substringBefore(',').toDoubleOrNull()
                l.isEmpty() || l.startsWith("#") -> {}
                else -> { segs += Segment(pending ?: target ?: 0.0, l); pending = null }
            }
            return HlsPlaylist(fmt, target, segs, text)
        }

        /** Replace every `__PLAYBACK_URI__` with the media URI from the cloud's `playbackUris`. */
        fun substitute(text: String, playbackUri: String): String = text.replace(TOKEN, playbackUri.trimEnd('/'))
    }

    fun resolved(playbackUri: String): HlsPlaylist = parse(substitute(text, playbackUri))

    /** MIME of each segment, for a player that feeds segments as progressive Ogg. */
    val segmentMime: String get() = "audio/ogg"
}
