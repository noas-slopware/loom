package codes.noa.arc.proto

import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonElement
import kotlinx.serialization.json.JsonNull
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.booleanOrNull
import kotlinx.serialization.json.buildJsonObject
import kotlinx.serialization.json.contentOrNull
import kotlinx.serialization.json.put
import java.time.Instant
import java.util.concurrent.ConcurrentLinkedQueue

/** Where the sync token and pending mutations live between runs. */
interface SyncStore {
    var syncToken: String?
    /** Mutations not delivered yet (offline mode keeps them across restarts, doc 18.3). */
    fun loadPending(): List<JsonObject> = emptyList()
    fun savePending(list: List<JsonObject>) {}
}

class MemorySyncStore(override var syncToken: String? = null) : SyncStore

/**
 * `POST /sync` (doc 7.2): syncApiVersion 5, token per Core, mutations queued and sent with the next sync.
 * Loops while `isPartial`. `reset:true` means drop local state and take the full answer.
 */
class SyncEngine(private val store: SyncStore, private val uiLanguage: () -> String = { "en" }) {
    private val pending = ConcurrentLinkedQueue<JsonObject>(store.loadPending())
    data class Result(val token: String?, val reset: Boolean, val responses: List<JsonObject>)

    fun enqueue(m: JsonObject) { pending += m; store.savePending(pending.toList()) }
    fun pendingList(): List<JsonObject> = pending.toList()
    fun pendingCount() = pending.size

    fun recentMutation(profileId: String, objectType: String, objectId: String, now: Instant = Instant.now()): JsonObject = buildJsonObject {
        put("mutationType", "recent"); put("timestamp", now.toString()); put("profileId", profileId)
        put("type", "play"); put("objectType", objectType); put("objectId", objectId); put("text", JsonNull)
    }

    fun request(mutations: List<JsonObject>, tok: String? = store.syncToken): JsonObject = buildJsonObject {
        put("syncApiVersion", 5)
        if (tok != null) put("token", tok) else put("token", JsonNull)
        put("supportsLocations", true); put("supportsSmartPlaylists", true); put("supportsListenLater", true)
        put("supportsShows", true); put("clientRendersPlaylistCoverImages", true)
        put("mutations", JsonArray(mutations)); put("uiLanguage", uiLanguage())
    }

    /**
     * Runs one sync round (plus partial continuations). [send] is `core.call("/sync", body)`. The new token comes back
     * in [Result.token] and is NOT stored: the caller applies the responses, keeps the library they built, then
     * [commit]s the token. A token stored before that would outlive a round that never got applied (cancelled,
     * failed mid-way), and the Core answers a known token with changes only: the library would stay empty for good.
     */
    fun sync(send: (JsonObject) -> JsonElement): Result {
        // Oldest first; each mutation keeps its own timestamp (the time of the action, 18.3).
        val batch = generateSequence { pending.poll() }.toList()
        val out = ArrayList<JsonObject>(); var reset = false
        var muts = batch
        var token = store.syncToken
        try {
            while (true) {
                val r = send(request(muts, token)) as JsonObject
                muts = emptyList()
                out += r
                val status = (r["status"] as? JsonPrimitive)?.contentOrNull
                if (status != null) throw CoreException(200, "sync status $status")
                if ((r["reset"] as? JsonPrimitive)?.booleanOrNull == true) reset = true
                (r["token"] as? JsonPrimitive)?.contentOrNull?.let { token = it }
                if ((r["isPartial"] as? JsonPrimitive)?.booleanOrNull != true) break
            }
        } catch (e: Exception) {
            if (muts.isNotEmpty()) {   // not delivered: retry next round, still first (resending is safe, doc 7.3)
                val later = pending.toList(); pending.clear(); pending += muts; pending += later
                store.savePending(pending.toList())
            }
            throw e
        }
        store.savePending(pending.toList())
        return Result(token, reset, out)
    }

    /** The token of a round whose responses are applied and kept. */
    fun commit(token: String?) { store.syncToken = token }
}

