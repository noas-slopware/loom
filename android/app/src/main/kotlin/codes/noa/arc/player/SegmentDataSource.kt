package codes.noa.arc.player

import android.net.Uri
import androidx.annotation.OptIn
import androidx.media3.common.C
import androidx.media3.common.util.UnstableApi
import androidx.media3.datasource.BaseDataSource
import androidx.media3.datasource.DataSource
import androidx.media3.datasource.DataSpec
import androidx.media3.datasource.DataSourceUtil
import androidx.media3.datasource.HttpDataSource
import androidx.media3.exoplayer.upstream.DefaultLoadErrorHandlingPolicy
import androidx.media3.exoplayer.upstream.LoadErrorHandlingPolicy
import android.os.SystemClock
import codes.noa.arc.proto.OggRebase
import codes.noa.arc.proto.Quality
import java.io.IOException
import java.io.InterruptedIOException
import java.util.concurrent.ConcurrentHashMap

/**
 * Streams with a [Lease] (a direct file, or the segments of an HLS item) are opened at the URL that is good now; other
 * URIs pass through. HLS segments also get their Ogg granules rebased to the segment start ([OggRebase]): a segment is
 * read whole (about 160 KB for Opus, about 1 MB for Ogg FLAC) and then served from memory, so seeks inside it never go
 * back to the Core (whose segment GET blocks until the encoder has written it).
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
        if (off == null) { passthrough = true; return openLeased(key, dataSpec) }
        passthrough = false
        transferInitializing(dataSpec)
        val whole = try { openLeased(key, dataSpec.buildUpon().setPosition(0).setLength(C.LENGTH_UNSET.toLong()).build()); DataSourceUtil.readToEnd(upstream) } finally { upstream.close() }
        val bytes = OggRebase.rebase(whole, off)
        data = bytes
        pos = dataSpec.position.toInt().coerceAtMost(bytes.size)
        left = if (dataSpec.length != C.LENGTH_UNSET.toLong()) minOf(dataSpec.length, (bytes.size - pos).toLong()) else (bytes.size - pos).toLong()
        transferStarted(dataSpec)
        return left
    }

    /** Opens [spec] at the lease's current URL, and once more under a new one when that is refused or can't be reached. */
    private fun openLeased(key: String, spec: DataSpec): Long {
        val at = factory.current(key)
        try {
            return upstream.open(if (at == key) spec else spec.withUri(Uri.parse(at)))
        } catch (e: IOException) {
            // Cancelled, or a position past the end: a new URL changes nothing.
            if (e is InterruptedIOException && e !is java.net.SocketTimeoutException || Thread.currentThread().isInterrupted) throw e
            if ((e as? HttpDataSource.InvalidResponseCodeException)?.responseCode == 416) throw e
            upstream.close()
            val again = try { factory.replace(key, at) } catch (x: IOException) { e.addSuppressed(x); null } ?: throw e
            return upstream.open(spec.withUri(Uri.parse(again)))
        }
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
     * The URLs of one resolved item; none of them lasts. A Core's file or segment URL is sealed to a playback keypair the
     * cloud gives out for about two hours (afterwards the Core answers 500), a TIDAL URL is signed for a while (403), and
     * the Core drops a transcode 30 minutes after the `/playback/info` call that created or last renewed it, whatever
     * segments are read meanwhile (404). A long pause, a long track, repeat one and a next track resolved early all come
     * back late, so a URL opened [RENEW_AFTER_MS] after the last answer, or refused, is asked for again first.
     */
    class Lease(val trackId: String, val quality: Quality, val original: List<String>, renewedAt: Long) {
        @Volatile var renewedAt: Long = renewedAt
        /** Original URL -> the URL of the same file or segment in the latest answer. */
        @Volatile var current: Map<String, String> = emptyMap()
        fun at(uri: String) = current[uri] ?: uri
    }

    /** [clock] counts deep sleep too: the servers' clocks don't stop with the phone's. */
    class Factory(private val upstream: DataSource.Factory, private val clock: () -> Long = SystemClock::elapsedRealtime) : DataSource.Factory {
        /** Segment URI -> its start time in the playlist (seconds). */
        val offsets = ConcurrentHashMap<String, Double>()
        /** URL as first resolved -> the lease of the item it belongs to. */
        private val leases = ConcurrentHashMap<String, Lease>()
        /** Resolves the item again: its URLs in the same order. Runs on the loader thread. */
        @Volatile var renew: ((trackId: String, quality: Quality) -> List<String>)? = null

        fun lease(trackId: String, quality: Quality, uris: List<String>) {
            val l = Lease(trackId, quality, uris, clock())
            for (u in uris) leases[u] = l
        }

        /** Where [uri] is fetched now; an old lease is renewed first, and when that fails its last URL still gets a try. */
        fun current(uri: String): String {
            val l = leases[uri] ?: return uri
            if (clock() - l.renewedAt >= RENEW_AFTER_MS) synchronized(l) {
                if (clock() - l.renewedAt >= RENEW_AFTER_MS) try { renewNow(l) } catch (e: InterruptedIOException) { throw e } catch (e: IOException) {
                    android.util.Log.w("ArcSegments", "no new stream URLs for ${l.trackId}: ${e.message}")
                }
            }
            return l.at(uri)
        }

        /** The URL that replaces [failed] for [uri]; null when [uri] has no lease. */
        fun replace(uri: String, failed: String): String? {
            val l = leases[uri] ?: return null
            synchronized(l) { if (l.at(uri) == failed && !renewNow(l)) return null }   // else another load got new ones already
            return l.at(uri)
        }

        private fun renewNow(l: Lease): Boolean {
            val r = renew ?: return false
            val got = try { r(l.trackId, l.quality) } catch (e: InterruptedException) {
                throw InterruptedIOException("cancelled")
            } catch (e: Exception) { throw IOException("renewing the stream: ${e.message}", e) }
            if (got.size != l.original.size) throw IOException("the renewed stream has ${got.size} parts, not ${l.original.size}")
            l.current = l.original.zip(got).toMap()
            l.renewedAt = clock()
            android.util.Log.i("ArcSegments", "new stream URLs for ${l.trackId} (${l.quality.wire})")
            return true
        }

        override fun createDataSource(): DataSource = SegmentDataSource(upstream.createDataSource(), this)
    }

    /**
     * How long a stream keeps trying. Playback fails only when its buffer is empty and [retries] attempts in a row brought
     * nothing (0+1+2+3+4+5 s, enough for a switch from Wi-Fi to mobile data); while buffered audio plays on it keeps
     * trying, slowly. Paused it stops there ([gaveUp]): nobody waits for the data, and play loads again. A server that
     * refuses the new URL as well means it.
     */
    class RetryPolicy(private val retries: Int, private val playing: () -> Boolean = { true }) : DefaultLoadErrorHandlingPolicy(retries) {
        /** Loading stopped because of the pause, not because the stream is lost. */
        @Volatile var gaveUp = false

        override fun getRetryDelayMsFor(info: LoadErrorHandlingPolicy.LoadErrorInfo): Long {
            val code = (info.exception as? HttpDataSource.InvalidResponseCodeException)?.responseCode ?: 0
            if (code in 400..499 && info.errorCount > 1) return C.TIME_UNSET
            val d = super.getRetryDelayMsFor(info)
            if (d == C.TIME_UNSET || info.errorCount <= retries) return d
            if (playing()) return SLOW_RETRY_MS
            gaveUp = true
            return C.TIME_UNSET
        }
    }

    companion object {
        /** The Core keeps a transcode 30 minutes; renew with room for the read-ahead and a slow answer. */
        const val RENEW_AFTER_MS = 20 * 60 * 1000L
        const val SLOW_RETRY_MS = 30_000L
    }
}
