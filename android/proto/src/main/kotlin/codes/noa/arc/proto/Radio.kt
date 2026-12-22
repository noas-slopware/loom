package codes.noa.arc.proto

import kotlinx.serialization.Serializable
import kotlinx.serialization.json.JsonElement
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.buildJsonObject
import kotlinx.serialization.json.put
import kotlinx.serialization.json.putJsonArray

/** `type` of `/radio/session/new` (doc 5.5, Core report 2.8). */
enum class RadioType(val wire: String, /** The seed's kind. */ val seed: String) {
    Track("trackRadio", "track"), Album("albumRadio", "album"), Artist("artistRadio", "artist"), Genre("genreRadio", "genre"),
    /** ARC's Play now of an artist: a session that stays with them. */
    PlayArtist("playArtist", "artist")
}

/** What a radio session was started from; `radioSeed` of a Continue Listening report (doc 7.1). */
@Serializable data class RadioSeed(val type: String, val objectId: String)

@Serializable data class RadioItem(val tracks: List<TrackLite> = emptyList())
@Serializable data class RadioNewResponse(
    val sessionId: String? = null, val status: String? = null, val items: List<RadioItem> = emptyList(),
    val supportsFeedback: Boolean? = null,
)
@Serializable data class RadioNextResponse(val items: List<RadioItem> = emptyList())

/** A started session and its first tracks. */
data class RadioStart(val sessionId: String, val status: String, val seed: RadioSeed, val tracks: List<TrackLite>)

class RadioException(msg: String) : Exception(msg)

/**
 * Roon Radio on the Core (`/radio/session/...`). The session is created against `Sooid(22, zoneId)` on the Core, so a
 * Roon zone id here would drive that real zone (doc 5.7). This class therefore takes no zone argument: it always sends
 * the app's own `arc:<uuid>` zone (the one Continue Listening reports use) and refuses to send anything else.
 */
class RadioApi(private val session: ArcSession, private val browse: () -> JsonObject = { browseSettings() }) {

    /** The only zone id radio requests ever carry. */
    fun zoneId(): String {
        val z = session.state.zoneId
        require(ContinueListening.ZONE_RE.matches(z)) { "radio needs the app's own arc:<uuid> zone, not '$z'" }
        return z
    }

    /** Request body of `/radio/session/new` (field order as `_$RoonRadioSessionNewRequestToJson`, [app]). */
    fun newBody(type: RadioType, objectId: String, preplayTrackFromSeed: Boolean, limitToLibrary: Boolean, filterExplicitContent: Boolean): JsonObject =
        buildJsonObject {
            put("zoneId", zoneId())
            put("profileId", requireNotNull(session.state.profileId) { "no profile" })
            put("type", type.wire); put("objectId", objectId)
            put("preplayTrackFromSeed", preplayTrackFromSeed); put("limitToLibrary", limitToLibrary)
            put("filterExplicitContent", filterExplicitContent); put("browseSettings", browse())
        }

    suspend fun start(type: RadioType, objectId: String, preplayTrackFromSeed: Boolean, limitToLibrary: Boolean = false, filterExplicitContent: Boolean = false): RadioStart {
        val body = newBody(type, objectId, preplayTrackFromSeed, limitToLibrary, filterExplicitContent)
        val r = ArcJson.decodeFromJsonElement(RadioNewResponse.serializer(), session.withCore { it.callAsync("/radio/session/new", body) })
        val id = r.sessionId
        if (id == null || r.status == null || !r.status.startsWith("started")) throw RadioException(r.status ?: "failedUnknown")
        return RadioStart(id, r.status, RadioSeed(type.wire, objectId), r.items.flatMap { it.tracks })
    }

    /** More tracks for [sessionId]; null when the Core no longer knows the session (404, sessions idle out after 120 min). */
    suspend fun next(sessionId: String, itemCount: Int): List<TrackLite>? {
        val body = buildJsonObject {
            putJsonArray("flushTrackIds") {}; put("itemCount", itemCount); put("browseSettings", browse())
        }
        return try {
            ArcJson.decodeFromJsonElement(RadioNextResponse.serializer(), session.withCore { it.callAsync("/radio/session/$sessionId/next", body) })
                .items.flatMap { it.tracks }
        } catch (e: CoreException) {
            if (e.code == 404) null else throw e
        }
    }

    /** Ends the session; a session the Core already dropped counts as ended. */
    suspend fun end(sessionId: String) {
        try { session.withCore { it.callAsync("/radio/session/$sessionId/end", JsonObject(emptyMap())) } }
        catch (e: CoreException) { if (e.code != 404) throw e }
    }
}

/**
 * One radio session's track buffer, as ARC keeps it (`RoonRadio` in transport/roon_radio.dart, [app]): while 80 or
 * fewer tracks are buffered it asks `next` for `min(20, 100 - buffered)` more, one request at a time. Nothing here runs
 * on a timer: the player calls [take] when it needs the next track, and that is when the buffer is topped up.
 */
class RadioController(private val api: RadioApi) {
    data class Active(val sessionId: String, val seed: RadioSeed)

    @Volatile var active: Active? = null
        private set
    private val buffer = ArrayDeque<TrackLite>()
    private var fetching = false
    private var exhausted = false
    private val lock = Any()

    val buffered: Int get() = synchronized(lock) { buffer.size }

    /** Starts a new session (ending the previous one) and returns its first tracks; the rest stay buffered. */
    suspend fun start(type: RadioType, objectId: String, preplay: Boolean, limitToLibrary: Boolean, filterExplicit: Boolean, firstCount: Int = Int.MAX_VALUE): Pair<Active, List<TrackLite>> {
        end()
        val s = api.start(type, objectId, preplay, limitToLibrary, filterExplicit)
        val a = Active(s.sessionId, s.seed)
        val first: List<TrackLite>
        synchronized(lock) {
            active = a; exhausted = false
            first = s.tracks.take(firstCount)
            buffer.clear(); buffer.addAll(s.tracks.drop(first.size))
        }
        return a to first
    }

    /** Removes up to [n] buffered tracks for the queue, then tops the buffer up. Empty when the session ended. */
    suspend fun take(n: Int = 1): List<TrackLite> {
        val a = active ?: return emptyList()
        if (buffered < n) refill(a)
        val out = synchronized(lock) { if (active != a) emptyList() else List(minOf(n, buffer.size)) { buffer.removeFirst() } }
        refill(a)
        return out
    }

    /** One `next` round when the buffer is at or below [LOW_WATER]. Replies for a session that was ended meanwhile are dropped. */
    suspend fun refill(a: Active? = active) {
        if (a == null) return
        val count: Int
        synchronized(lock) {
            if (active != a || fetching || exhausted || buffer.size > LOW_WATER) return
            fetching = true
            count = minOf(BATCH, CAPACITY - buffer.size)
        }
        try {
            val got = api.next(a.sessionId, count)
            synchronized(lock) {
                if (active != a) return
                when {
                    got == null -> { active = null; buffer.clear() }   // session lost (404)
                    got.isEmpty() -> exhausted = true                  // "received empty item list; session has ended"
                    else -> buffer.addAll(got)
                }
            }
        } finally { synchronized(lock) { fetching = false } }
    }

    /** Ends the current session on the Core (when the queue is replaced, the switch goes off, or playback stops). */
    suspend fun end() {
        val a = synchronized(lock) { val x = active; active = null; buffer.clear(); exhausted = false; x } ?: return
        runCatching { api.end(a.sessionId) }
    }

    companion object { const val LOW_WATER = 80; const val BATCH = 20; const val CAPACITY = 100 }
}

/** Continue Listening `radioSeed` (doc 7.1). */
fun RadioSeed.toJson(): JsonElement = ArcJson.encodeToJsonElement(RadioSeed.serializer(), this)

