package codes.noa.arc.player

import android.net.Uri
import androidx.annotation.OptIn
import androidx.media3.common.C
import androidx.media3.common.util.UnstableApi
import androidx.media3.datasource.BaseDataSource
import androidx.media3.datasource.DataSource
import androidx.media3.datasource.DataSpec
import androidx.media3.datasource.DataSourceUtil
import android.os.SystemClock
import codes.noa.arc.proto.HlsPlaylist
import codes.noa.arc.proto.OggRebase
import codes.noa.arc.proto.Quality
import java.io.IOException
import java.util.concurrent.ConcurrentHashMap

/**
 * Serves HLS segments with their Ogg granules rebased to the segment start ([OggRebase]). Other URIs pass through.
 * A segment is read whole (about 160 KB for Opus, about 1 MB for Ogg FLAC) and then served from memory, so seeks
 * inside it never go back to the Core (whose segment GET blocks until the encoder has written it).
 */
@OptIn(UnstableApi::class)
class SegmentDataSource(private val upstream: DataSource, private val factory: Factory) : BaseDataSource(true) {
    private var data: ByteArray? = null
    private var pos = 0
    private var left = 0L
    private var uri: Uri? = null
    private var passthrough = false

    override fun open(dataSpec: DataSpec): Long {
        uri = dataSpec.uri
        val key = dataSpec.uri.toString()
        val off = factory.offsets[key]
        if (off == null) { passthrough = true; return upstream.open(dataSpec) }
        passthrough = false
        transferInitializing(dataSpec)
        val at = Uri.parse(factory.current(key))
        val whole = try { upstream.open(dataSpec.buildUpon().setUri(at).setPosition(0).setLength(C.LENGTH_UNSET.toLong()).build()); DataSourceUtil.readToEnd(upstream) } finally { upstream.close() }
        val bytes = OggRebase.rebase(whole, off)
        data = bytes
        pos = dataSpec.position.toInt().coerceAtMost(bytes.size)
        left = if (dataSpec.length != C.LENGTH_UNSET.toLong()) minOf(dataSpec.length, (bytes.size - pos).toLong()) else (bytes.size - pos).toLong()
        transferStarted(dataSpec)
        return left
    }

    override fun read(buffer: ByteArray, offset: Int, length: Int): Int {
        if (passthrough) return upstream.read(buffer, offset, length)
        if (length == 0) return 0
        if (left == 0L) return C.RESULT_END_OF_INPUT
        val n = minOf(length.toLong(), left).toInt()
        System.arraycopy(data!!, pos, buffer, offset, n)
        pos += n; left -= n
        bytesTransferred(n)
        return n
    }

    override fun getUri(): Uri? = if (passthrough) upstream.uri else uri

    override fun close() {
        if (passthrough) upstream.close() else if (data != null) { data = null; transferEnded() }
        passthrough = false
    }

    /**
     * One resolved HLS item. The Core drops a transcode 30 minutes after the `/playback/info` call that created or last
     * renewed it, and segment requests don't extend it (TranscodeManager: `Expiration`, only `GetOrCreateTranscode`
     * calls `UpdateExpiration`; a later segment GET answers 404 "transcode not found. Maybe it expired"). Repeat one
     * reads the same segments again and again, and a long pause, a long track or a next track resolved early come back
     * to them late, so a segment opened [RENEW_AFTER_MS] after the last renewal first asks the Core again: the same
     * transcode if it is still there (its expiry moves on), otherwise a new one under new URIs.
     */
    class Lease(val trackId: String, val quality: Quality, val original: List<String>, renewedAt: Long) {
        @Volatile var renewedAt: Long = renewedAt
        /** Original segment URI -> the URI of the same segment in the latest answer. */
        @Volatile var current: Map<String, String> = emptyMap()
    }

    class Factory(private val upstream: DataSource.Factory, private val clock: () -> Long = SystemClock::elapsedRealtime) : DataSource.Factory {
        /** Segment URI -> its start time in the playlist (seconds). */
        val offsets = ConcurrentHashMap<String, Double>()
        /** Segment URI -> the lease of the item it belongs to. */
        private val leases = ConcurrentHashMap<String, Lease>()
        /** Asks the Core for the item's playlist again (`/playback/info`); runs on the loader thread. */
        @Volatile var renew: ((trackId: String, quality: Quality) -> HlsPlaylist)? = null

        fun lease(trackId: String, quality: Quality, playlist: HlsPlaylist) {
            val l = Lease(trackId, quality, playlist.segments.map { it.uri }, clock())
            for (u in l.original) leases[u] = l
        }

        /** Where segment [uri] is fetched now, renewing its transcode first when the last renewal is getting old. */
        fun current(uri: String): String {
            val l = leases[uri] ?: return uri
            val r = renew
            if (r != null && clock() - l.renewedAt >= RENEW_AFTER_MS) synchronized(l) {
                if (clock() - l.renewedAt >= RENEW_AFTER_MS) {
                    val got = try { r(l.trackId, l.quality) } catch (e: Exception) { throw IOException("renewing the transcode: ${e.message}", e) }
                    if (got.segments.size != l.original.size) throw IOException("renewed playlist has ${got.segments.size} segments, not ${l.original.size}")
                    l.current = l.original.zip(got.segments.map { it.uri }).toMap()
                    l.renewedAt = clock()
                    android.util.Log.i("ArcSegments", "renewed the transcode of ${l.trackId} (${l.quality.wire})")
                }
            }
            return l.current[uri] ?: uri
        }

        override fun createDataSource(): DataSource = SegmentDataSource(upstream.createDataSource(), this)
    }

    companion object {
        /** The Core keeps a transcode 30 minutes; renew with room for the read-ahead and a slow answer. */
        const val RENEW_AFTER_MS = 20 * 60 * 1000L
    }
}
