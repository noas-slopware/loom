package codes.noa.arc.proto

import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.runInterruptible
import kotlinx.serialization.Serializable
import kotlinx.serialization.builtins.ListSerializer
import kotlinx.serialization.json.JsonElement
import kotlinx.serialization.json.JsonNull
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonObject
import kotlinx.serialization.json.contentOrNull
import kotlinx.serialization.json.put
import kotlinx.serialization.json.putJsonObject
import okhttp3.HttpUrl.Companion.toHttpUrlOrNull
import okhttp3.Request
import java.io.DataInputStream
import java.io.EOFException
import java.io.File
import java.io.IOException
import java.io.InputStream
import java.io.OutputStream
import java.time.Instant

/*
 * Downloads (docs/arc-protocol.md 16, 17): the Core routes, the ETDP transfer and the store of downloaded items and
 * track files, plain JVM so the mock tests drive it. The app runs [Downloads.runQueue] from WorkManager.
 */

class EtdpException(msg: String) : IOException(msg)

/** ETDP framing (16.3): `meta` once, `data`*, `end ` with length 0; 4-byte ASCII type, 4-byte big-endian length. */
object Etdp {
    /** Reads one whole stream: the meta JSON, data payloads appended to [out]. Throws when the stream ends without `end `. */
    fun read(input: InputStream, out: OutputStream, progress: (Long) -> Unit = {}): Pair<JsonObject, Long> {
        val d = DataInputStream(input)
        val head = ByteArray(8)
        var meta: JsonObject? = null
        var total = 0L
        val buf = ByteArray(1 shl 16)
        while (true) {
            try { d.readFully(head) } catch (_: EOFException) { throw EtdpException("stream ended without 'end '") }
            val type = String(head, 0, 4, Charsets.US_ASCII)
            val len = ((head[4].toLong() and 0xff) shl 24) or ((head[5].toLong() and 0xff) shl 16) or ((head[6].toLong() and 0xff) shl 8) or (head[7].toLong() and 0xff)
            when (type) {
                "meta" -> {
                    if (meta != null) throw EtdpException("second meta packet")
                    val b = ByteArray(len.toInt()); d.readFully(b)
                    meta = ArcJson.parseToJsonElement(b.decodeToString()) as? JsonObject ?: throw EtdpException("meta is not an object")
                }
                "data" -> {
                    if (meta == null) throw EtdpException("data before meta")
                    var left = len
                    while (left > 0) {
                        val n = d.read(buf, 0, minOf(buf.size.toLong(), left).toInt())
                        if (n < 0) throw EtdpException("stream ended inside a data packet")
                        out.write(buf, 0, n); left -= n; total += n
                        progress(total)
                    }
                }
                "end " -> {
                    if (len != 0L) throw EtdpException("end packet with length $len")
                    return (meta ?: throw EtdpException("end before meta")) to total
                }
                else -> throw EtdpException("unknown packet '$type'")
            }
        }
    }
}

@Serializable data class DownloadInfoTrack(val trackId: String, val estimatedSizeBytes: Double = 0.0)
@Serializable data class DownloadInfo(val tracks: List<DownloadInfoTrack> = emptyList())
@Serializable data class DlRef(val objectType: String, val objectId: String)
@Serializable data class SmartReply(val status: String? = null, val download: List<DlRef>? = null, val remove: List<DlRef>? = null)

/** The Core download routes (16.1, 17.1) and the media URI (16.2). */
class DownloadApi(private val session: ArcSession) {
    private suspend fun <T> core(block: suspend (CoreClient) -> T): T = session.withCore(block)

    /** `GET /download/<album|playlist>/<id>/info?quality=`; null on 404 (nothing downloadable). */
    suspend fun info(kind: String, id: String, q: Quality): DownloadInfo? = core { c ->
        try { ArcJson.decodeFromJsonElement(DownloadInfo.serializer(), c.callAsync("/download/$kind/$id/info?quality=${q.wire}")) }
        catch (e: CoreException) { if (e.code == 404) null else throw e }
    }

    /** Playback info for a download (`mode=download`, never HLS): stored with the track for offline leveling (16.2). */
    suspend fun playbackInfo(trackId: String, q: Quality): JsonObject = core { c ->
        c.callAsync("/playback/info/$trackId?quality=${q.wire}&mode=download") as? JsonObject ?: JsonObject(emptyMap())
    }

    /** `POST /download/smart` (17.1). */
    suspend fun smart(profileId: String, token: String?, q: Quality, available: Long): SmartReply = core { c ->
        ArcJson.decodeFromJsonElement(SmartReply.serializer(), c.callAsync("/download/smart", buildJsonObject {
            put("profileId", profileId); if (token != null) put("token", token) else put("token", JsonNull); put("downloadQuality", q.wire); put("availableStorageBytes", available)
        }))
    }

    /** `POST /download/library/estimatedsize`: bytes per second of audio per quality (16.1). */
    suspend fun bytesPerSecond(): Map<String, Double> = core { c ->
        (c.callAsync("/download/library/estimatedsize", JsonObject(emptyMap())) as? JsonObject).orEmpty()
            .mapNotNull { (k, v) -> (v as? JsonPrimitive)?.contentOrNull?.toDoubleOrNull()?.let { k to it } }.toMap()
    }

    /** The cloud `playbackuri` for the track and quality, on this Core's endpoint, plus `mode=download&quality=` (16.2). */
    suspend fun mediaUrl(trackId: String, q: Quality): String = core { c ->
        val r = runInterruptible(Dispatchers.IO) { session.playbackUris(trackId, q) }
        if (r.status != null && r.status != "Success") throw IOException("playbackuri: ${r.status}")
        val expanded = r.playbackUris.map { CoreClient.expandApi(c.endpoint, it) }
        val ep = c.endpoint.toHttpUrlOrNull()
        val u = expanded.firstOrNull { x -> x.toHttpUrlOrNull()?.let { it.host == ep?.host && it.port == ep?.port } == true }
            ?: expanded.firstOrNull() ?: throw IOException("no playback URI")
        u + (if ('?' in u) "&" else "?") + "mode=download&quality=${q.wire}"
    }

    /**
     * Fetches one ETDP stream into [dest] (via `<dest>.part`, renamed on `end `). The Core answers exactly `roon/etdp`
     * or the download is refused (16.2 step 3); 406 = not a local file. Returns the meta.
     */
    fun fetch(url: String, dest: File, progress: (Long) -> Unit = {}): JsonObject {
        val http = session.http
        val client = if (url.contains("/mobile/") || url.contains("/playback/")) http.coreStreaming else http.public
        val part = File(dest.path + ".part")
        client.newCall(Request.Builder().url(url).build()).execute().use { r ->
            if (!r.isSuccessful) throw DownloadHttpException(r.code, "download ${r.code}")
            val ct = r.header("Content-Type")
            if (ct != "roon/etdp") throw EtdpException("the core does not support ETDP protocol ($ct)")
            val meta = part.outputStream().buffered().use { o -> Etdp.read(r.body.byteStream(), o, progress).first }
            if (!part.renameTo(dest)) { dest.delete(); if (!part.renameTo(dest)) throw IOException("rename ${part.name}") }
            return meta
        }
    }
}

class DownloadHttpException(val code: Int, msg: String) : IOException(msg)

// ---- the store (16.4) -------------------------------------------------------------------------------------------

@Serializable data class DownloadItem(
    val objectType: String, val objectId: String,
    val requestedAt: String, val trackIds: List<String> = emptyList(),
    /** pending | inProgress | completed | failed */
    val status: String = "pending",
    val quality: String = "lossyHigh",
    /** manual | smart (`DownloadableRequestContextType`) */
    val context: String = "manual",
    val completedAt: String? = null,
    val title: String = "", val subtitle: String = "", val image: String? = null,
    val sizeBytes: Long = 0, val estimatedBytes: Long = 0,
    /** The `downloadCompleted` mutation was queued for this Core (false while it waits for this Core/user to sign in again). */
    val completionSent: Boolean = false,
    val error: String? = null,
    /**
     * `waitingToConvert` (16.6): the Download quality changed and the tracks are fetched again at [quality]. The item stays
     * `completed` meanwhile: its old files play until each replacement is complete (doc 22, as arcd does).
     */
    val converting: Boolean = false,
) {
    val key get() = "$objectType:$objectId"
    /** Something to fetch: queued, running, or converting to a new quality. */
    val hasWork: Boolean get() = status == "pending" || status == "inProgress" || converting
}

@Serializable data class TrackFile(
    val trackId: String,
    val referencedBy: List<String> = emptyList(),
    val fileName: String? = null,
    val fileSize: Long = 0,
    val downloadedSize: Long = 0,
    val estimatedBytes: Long = 0,
    /** pending | inProgress | completed | failed */
    val status: String = "pending",
    val playbackInfo: JsonObject? = null,
    val meta: JsonObject? = null,
    val quality: String? = null,
    val attempts: Int = 0,
    /** The Download quality (wire name) this file was fetched at; [quality] is what the Core delivered ("Original" ...). */
    val requestedQuality: String? = null,
) {
    /** Complete at the quality [want] (files from before this field existed count as fetched at their item's quality). */
    fun isCurrent(want: String) = status == "completed" && (requestedQuality == null || requestedQuality == want)
    val contentType: String? get() = (meta?.get("mime_type") as? JsonPrimitive)?.contentOrNull
    /** `track_format` of the meta (what the file is). */
    val format: JsonObject? get() = meta?.get("track_format") as? JsonObject
}

@Serializable data class DownloadsState(val items: List<DownloadItem> = emptyList(), val tracks: Map<String, TrackFile> = emptyMap())

/**
 * Downloaded albums and playlists and their track files (16.4): `<dir>/downloads.json`, files `<trackId ":"->"_"><ext>`
 * (temp `.part`, written from offset 0 on every attempt). Each change saves the state. Thread-safe.
 */
class Downloads(val dir: File, private val api: () -> DownloadApi?, private val mutation: (JsonObject) -> Boolean, private val profile: () -> String?,
                private val now: () -> Instant = Instant::now) {
    private val file = File(dir, "downloads.json")
    @Volatile var state: DownloadsState = runCatching { ArcJson.decodeFromString(DownloadsState.serializer(), file.readText()) }.getOrDefault(DownloadsState())
        private set
    private val lock = Any()
    var listener: (DownloadsState) -> Unit = {}

    init { dir.mkdirs() }

    private fun commit(f: (DownloadsState) -> DownloadsState) {
        val s = synchronized(lock) {
            state = f(state)
            val tmp = File(dir, "downloads.json.tmp")
            tmp.writeText(ArcJson.encodeToString(DownloadsState.serializer(), state))
            tmp.renameTo(file)
            state
        }
        listener(s)
    }

    fun item(kind: String, id: String) = state.items.firstOrNull { it.objectType == kind && it.objectId == id }
    fun isDownloaded(kind: String, id: String) = item(kind, id)?.status == "completed"
    fun track(id: String) = state.tracks[id]

    /** The file of a completed track, or null. */
    fun fileFor(trackId: String): File? = state.tracks[trackId]?.takeIf { it.status == "completed" }?.fileName?.let { File(dir, it) }?.takeIf { it.exists() }

    /** Stored playback info of a completed track (16.2 step 1). */
    fun playbackInfoFor(trackId: String): PlaybackInfo? = state.tracks[trackId]?.playbackInfo?.let { runCatching { ArcJson.decodeFromJsonElement(PlaybackInfo.serializer(), it) }.getOrNull() }

    /** Bytes on disk of completed files, optionally for one context. */
    fun bytes(context: String? = null): Long {
        val s = state
        val keys = s.items.filter { context == null || it.context == context }.map { it.key }.toSet()
        return s.tracks.values.filter { t -> t.status == "completed" && t.referencedBy.any { it in keys } }.sumOf { it.fileSize }
    }

    /** Queues an album or playlist (or turns a smart one into a manual one: "Keep in downloads", 16.6). */
    fun enqueue(kind: String, id: String, quality: Quality, context: String = "manual", title: String = "", subtitle: String = "", image: String? = null) {
        val existing = item(kind, id)
        if (existing != null) {
            if (existing.context == "smart" && context == "manual") {
                commit { s -> s.copy(items = s.items.map { if (it.key == existing.key) it.copy(context = "manual", completionSent = false) else it }) }
                if (existing.status == "completed") {
                    val sent = mutation(completed(existing.copy(context = "manual")))
                    commit { s -> s.copy(items = s.items.map { if (it.key == existing.key) it.copy(completionSent = sent) else it }) }
                }
            } else if (existing.status == "failed") commit { s -> s.copy(items = s.items.map { if (it.key == existing.key) it.copy(status = "pending", error = null) else it }) }
            return
        }
        val it = DownloadItem(kind, id, now().toString(), quality = quality.wire, context = context, title = title, subtitle = subtitle, image = image)
        commit { s -> s.copy(items = s.items + it) }
    }

    fun hasWork(): Boolean = state.items.any { it.hasWork }
    fun hasManualWork(): Boolean = state.items.any { it.context == "manual" && it.hasWork }

    /**
     * The Download quality changed (`change_quality`, 16.6): every item takes [q] and its tracks are fetched again at it,
     * track by track. A completed item stays playable from its old files while it converts ([DownloadItem.converting]);
     * each old file is replaced only when its new one is complete. Returns true when something has to be fetched.
     */
    fun changeQuality(q: Quality): Boolean {
        var any = false
        commit { s ->
            // Files from before requestedQuality existed were fetched at their item's quality: pin that first.
            val pinned = s.tracks.mapValues { (_, t) ->
                if (t.status != "completed" || t.requestedQuality != null) t
                else t.copy(requestedQuality = s.items.firstOrNull { it.key in t.referencedBy }?.quality)
            }
            val items = s.items.map { it ->
                if (it.quality == q.wire) return@map it
                any = true
                when (it.status) {
                    "completed" -> it.copy(quality = q.wire, converting = it.trackIds.any { t -> pinned[t]?.isCurrent(q.wire) != true }, error = null)
                    "failed" -> it.copy(quality = q.wire)
                    else -> it.copy(quality = q.wire)
                }
            }
            s.copy(items = items, tracks = pinned.mapValues { (_, t) -> if (t.status == "failed") t.copy(attempts = 0) else t })
        }
        return any && hasWork()
    }

    private fun fileNameFor(trackId: String, ext: String?) = trackId.replace(':', '_').replace(Regex("[:*?\"<>|\\\\/]"), "_") + (ext ?: ".bin")

    /**
     * Runs the queue: per item the track list (`/info`), then per track playback info, media URI and the ETDP stream.
     * [proceed] is asked between tracks (Wi-Fi rule, cancellation). A track that fails is retried up to 3 times (16.4
     * step 6); then the item shows as failed. Returns true when nothing is left to do.
     */
    suspend fun runQueue(proceed: () -> Boolean = { true }, progress: (String, Long) -> Unit = { _, _ -> }): Boolean {
        while (proceed()) {
            val it = state.items.firstOrNull { it.hasWork } ?: return true
            val a = api() ?: return false
            val q = Quality.entries.firstOrNull { q -> q.wire == it.quality } ?: Quality.LossyHigh
            var cur = it
            if (cur.trackIds.isEmpty()) {
                val info = try { a.info(cur.objectType, cur.objectId, q) } catch (e: IOException) { return false }
                if (info == null || info.tracks.isEmpty()) { fail(cur, "Nothing in this ${cur.objectType} can be downloaded"); continue }
                val ids = info.tracks.map { t -> t.trackId }
                cur = cur.copy(trackIds = ids, status = if (cur.status == "completed") "completed" else "inProgress", estimatedBytes = info.tracks.sumOf { t -> maxOf(0.0, t.estimatedSizeBytes).toLong() })
                val k = cur.key
                commit { s -> s.copy(items = s.items.map { x -> if (x.key == k) cur else x },
                    tracks = s.tracks + info.tracks.associate { t -> t.trackId to (s.tracks[t.trackId]?.let { old -> old.copy(referencedBy = (old.referencedBy + k).distinct()) }
                        ?: TrackFile(t.trackId, listOf(k), estimatedBytes = maxOf(0.0, t.estimatedSizeBytes).toLong())) }) }
            }
            for (tid in cur.trackIds) {
                if (!proceed()) return false
                val tf = state.tracks[tid] ?: continue
                if (tf.isCurrent(q.wire) && fileFor(tid) != null) continue
                if (tf.attempts >= MAX_ATTEMPTS) continue
                val ok = downloadTrack(a, tid, q) { n -> progress(tid, n) }
                if (!ok && (state.tracks[tid]?.attempts ?: 0) < MAX_ATTEMPTS) return false   // retriable: the worker runs again
            }
            finish(cur.key)
        }
        return false
    }

    private suspend fun downloadTrack(a: DownloadApi, tid: String, q: Quality, progress: (Long) -> Unit): Boolean {
        // A file being replaced by another quality stays `completed` (and playable) until the new one is complete.
        val had = state.tracks[tid]?.takeIf { it.status == "completed" && fileFor(tid) != null }
        setTrack(tid) { if (had != null) it.copy(downloadedSize = 0) else it.copy(status = "inProgress", downloadedSize = 0) }
        return try {
            val info = a.playbackInfo(tid, q)
            val url = a.mediaUrl(tid, q)
            val tmp = File(dir, fileNameFor(tid, ".tmp"))
            val meta = runInterruptible(Dispatchers.IO) { a.fetch(url, tmp) { n -> progress(n); setTrackQuiet(tid, n) } }
            val ext = (meta["file_extension"] as? JsonPrimitive)?.contentOrNull
            val name = fileNameFor(tid, ext)
            val dest = File(dir, name)
            if (!tmp.renameTo(dest)) { dest.delete(); if (!tmp.renameTo(dest)) throw IOException("rename") }
            // The old quality's file goes once the new one is in place (another extension, another name).
            had?.fileName?.takeIf { it != name }?.let { File(dir, it).delete() }
            setTrack(tid) { it.copy(status = "completed", fileName = name, fileSize = dest.length(), downloadedSize = dest.length(), playbackInfo = info, meta = meta,
                quality = (meta["quality"] as? JsonPrimitive)?.contentOrNull, requestedQuality = q.wire, attempts = 0) }
            true
        } catch (e: DownloadHttpException) {
            setTrack(tid) { it.copy(status = if (had != null) "completed" else "failed", attempts = if (e.code == 406 || e.code == 404) MAX_ATTEMPTS else it.attempts + 1) }
            false
        } catch (e: IOException) {
            setTrack(tid) { it.copy(status = if (had != null) "completed" else "failed", attempts = it.attempts + 1) }
            false
        }
    }

    private fun setTrack(id: String, f: (TrackFile) -> TrackFile) = commit { s -> s.tracks[id]?.let { s.copy(tracks = s.tracks + (id to f(it))) } ?: s }
    /** Progress without a save per chunk. */
    private fun setTrackQuiet(id: String, n: Long) { synchronized(lock) { state.tracks[id]?.let { state = state.copy(tracks = state.tracks + (id to it.copy(downloadedSize = n))) } } }

    private fun fail(it: DownloadItem, why: String) = commit { s -> s.copy(items = s.items.map { x -> if (x.key == it.key) x.copy(status = "failed", error = why) else x }) }

    /** Every track done (or permanently failed): the item is complete and `downloadCompleted` is queued (16.4 step 5). */
    private fun finish(key: String) {
        val s = state
        val it = s.items.firstOrNull { x -> x.key == key } ?: return
        val files = it.trackIds.mapNotNull { s.tracks[it] }
        val done = files.filter { f -> f.status == "completed" }
        if (done.isEmpty()) { fail(it, "Download failed"); return }
        val size = done.sumOf { f -> f.fileSize }
        val stale = done.count { f -> !f.isCurrent(it.quality) }
        val n = it.copy(status = "completed", completedAt = now().toString(), sizeBytes = size, converting = false,
            error = when {
                done.size < files.size -> "${files.size - done.size} tracks failed"
                stale > 0 -> "$stale tracks stayed at the previous quality"
                else -> null
            })
        commit { st -> st.copy(items = st.items.map { x -> if (x.key == key) n else x }) }
        // Once per item and quality: a quality change sends a new one (doc 22).
        val sent = mutation(completed(n))
        commit { st -> st.copy(items = st.items.map { x -> if (x.key == key) x.copy(completionSent = sent) else x }) }
    }

    private fun base(type: String) = buildJsonObject { put("mutationType", type); put("timestamp", now().toString()); put("profileId", profile() ?: "") }

    /** `downloadCompleted` (16.5). */
    fun completed(it: DownloadItem): JsonObject = JsonObject(base("downloadCompleted") + buildJsonObject {
        putJsonObject("item") { put("objectType", it.objectType); put("objectId", it.objectId) }
        put("downloadMode", it.context); put("downloadQuality", it.quality); put("downloadSizeBytes", it.sizeBytes)
    })

    /** `downloadRemoved` (16.5). */
    fun removed(it: DownloadItem, reason: String): JsonObject = JsonObject(base("downloadRemoved") + buildJsonObject {
        putJsonObject("item") { put("objectType", it.objectType); put("objectId", it.objectId) }
        put("downloadMode", it.context); put("removalReason", reason)
    })

    /** Removes an item; files no other item references are deleted; `downloadRemoved` for completed or started ones. */
    fun remove(kind: String, id: String, reason: String = "manual") {
        val it = item(kind, id) ?: return
        val key = it.key
        commit { s ->
            val tracks = s.tracks.mapValues { (_, t) -> t.copy(referencedBy = t.referencedBy - key) }
            val gone = tracks.filterValues { t -> t.referencedBy.isEmpty() }
            gone.values.forEach { t -> t.fileName?.let { n -> File(dir, n).delete() }; File(dir, fileNameFor(t.trackId, ".tmp.part")).delete() }
            s.copy(items = s.items.filter { x -> x.key != key }, tracks = tracks - gone.keys)
        }
        File(dir, "pages/${it.objectType}_${it.objectId.replace(':', '_')}.json").delete()
        // The Core only knows completed items; a smart item still queued is cancelled (doc 22, the arcd choice).
        when {
            it.status == "completed" -> mutation(removed(it, reason))
            it.context == "smart" -> mutation(removed(it, "cancel_pending_smart_download"))
            else -> {}
        }
    }

    /** "Remove all downloads from device" (16.6): every item, reason `manual` [inf]. */
    fun removeAll(reason: String = "manual") { state.items.toList().forEach { remove(it.objectType, it.objectId, reason) } }

    /** After a `/sync` reset the Core has no download state for this client: completions go out again [inf, 18.3]. */
    fun resendCompletions() { state.items.filter { it.status == "completed" }.forEach { mutation(completed(it)) } }

    /** Completions that could not be queued (this Core/user was not signed in) go out now ("Unsent download completion mutations are being resent"). */
    fun resendUnsent() {
        state.items.filter { it.status == "completed" && !it.completionSent }.forEach { i ->
            if (mutation(completed(i))) commit { s -> s.copy(items = s.items.map { x -> if (x.key == i.key) x.copy(completionSent = true) else x }) }
        }
    }

    /** "Retry failed downloads": failed items, and items whose conversion left tracks at the previous quality. */
    fun retryFailed() = commit { s -> s.copy(
        items = s.items.map {
            when {
                it.status == "failed" -> it.copy(status = "pending", error = null)
                it.status == "completed" && it.trackIds.any { t -> s.tracks[t]?.let { f -> f.status == "completed" && !f.isCurrent(it.quality) } == true } ->
                    it.copy(converting = true, error = null)
                else -> it
            }
        },
        tracks = s.tracks.mapValues { (_, t) -> if (t.status == "failed") t.copy(status = "pending", attempts = 0) else if (t.attempts > 0) t.copy(attempts = 0) else t }) }

    // ---- page cache (16.4 step 2: the album page kept for offline) ----

    fun savePage(kind: String, id: String, fragments: List<Fragment>) {
        val f = File(dir, "pages/${kind}_${id.replace(':', '_')}.json"); f.parentFile.mkdirs()
        f.writeText(ArcJson.encodeToString(ListSerializer(CachedFragment.serializer()), fragments.map { CachedFragment(it.type, it.id, it.value) }))
    }

    fun loadPage(kind: String, id: String): PageData? = runCatching {
        val f = File(dir, "pages/${kind}_${id.replace(':', '_')}.json")
        PageData(ArcJson.decodeFromString(ListSerializer(CachedFragment.serializer()), f.readText()).map { Fragment(it.type, it.id, it.value) })
    }.getOrNull()

    @Serializable data class CachedFragment(val type: String, val id: String? = null, val value: JsonElement? = null)

    companion object { const val MAX_ATTEMPTS = 3 }
}
