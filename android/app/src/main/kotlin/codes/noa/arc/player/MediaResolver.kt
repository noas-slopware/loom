package codes.noa.arc.player

import codes.noa.arc.proto.ArcSession
import codes.noa.arc.proto.CoreClient
import codes.noa.arc.proto.HlsPlaylist
import codes.noa.arc.proto.PlaybackInfo
import codes.noa.arc.proto.Quality
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.async
import kotlinx.coroutines.coroutineScope
import kotlinx.coroutines.runInterruptible
import kotlinx.coroutines.withContext
import okhttp3.HttpUrl.Companion.toHttpUrlOrNull

/** What the player needs for one queue item: a direct URI or the resolved HLS segments, plus gain. */
data class ResolvedMedia(
    val trackId: String,
    val directUri: String?,
    val hls: HlsPlaylist?,
    val info: PlaybackInfo,
    val quality: Quality,
    /** The downloaded file it plays from. */
    val file: codes.noa.arc.proto.TrackFile? = null,
) {
    /** What the player opens: the file, or every segment. */
    val uris: List<String> get() = hls?.segments?.map { it.uri } ?: listOfNotNull(directUri)
    /** `format` for playHistory: lossless when the source path says so. */
    val format: String? get() = info.sourceSignalPath?.firstOrNull()?.quality ?: if (hls != null) "lossy" else null
}

class PlaybackException(msg: String) : Exception(msg)

/**
 * Doc 6.1: in parallel, Core `/playback/info/<id>?quality=` and cloud `playbackuri`. If an HLS playlist comes back,
 * substitute `__PLAYBACK_URI__` with the media URI; otherwise play the URI directly.
 */
class MediaResolver(private val session: () -> ArcSession?) {
    suspend fun resolve(trackId: String, quality: Quality): ResolvedMedia = coroutineScope {
        val s = session() ?: throw PlaybackException("not signed in")
        val urisD = async(Dispatchers.IO) { runInterruptible { s.playbackUris(trackId, quality) } }
        val (core, info) = s.withCore { c -> c to withContext(Dispatchers.IO) { runInterruptible { c.playbackInfo(trackId, quality) } } }
        val uris = urisD.await()
        if (uris.status != null && uris.status != "Success") throw PlaybackException("playbackuri: ${uris.status}")
        val uri = pick(uris.playbackUris, core) ?: throw PlaybackException("no playback URI")
        val hls = info.hlsPlaylist?.let { HlsPlaylist.parse(it).resolved(uri) }
        ResolvedMedia(trackId, if (hls == null) uri else null, hls, info, quality)
    }

    /** One URI per Core endpoint comes back: take the one on the endpoint we are connected to. */
    private fun pick(uris: List<String>, core: CoreClient): String? {
        val expanded = uris.map { CoreClient.expandApi(core.endpoint, it) }
        val ep = core.endpoint.toHttpUrlOrNull()
        return expanded.firstOrNull { u -> u.toHttpUrlOrNull()?.let { it.host == ep?.host && it.port == ep?.port } == true } ?: expanded.firstOrNull()
    }
}
