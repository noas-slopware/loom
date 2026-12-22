package codes.noa.arc.player

import codes.noa.arc.ui.model.TrackItem
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.channels.Channel
import kotlinx.coroutines.launch
import kotlinx.serialization.Serializable
import kotlinx.serialization.json.Json
import java.io.File

/**
 * The play queue as ARC stores it (`RoonQueue.toJSON`, transport/roon_queue.dart): the played part ([history]), the
 * [current] track, the [upcoming] tracks in their original order and, while shuffle is on, the shuffled order as
 * indices into [upcoming] ([upcomingShuffled]). Turning shuffle off after a restart brings the original order back.
 * [coreId] and [profileId] say whose queue it is: track ids belong to one Core, and another profile's queue never shows.
 */
@Serializable
data class StoredQueue(
    val coreId: String? = null,
    val profileId: String? = null,
    val shuffleActive: Boolean = false,
    val history: List<TrackItem> = emptyList(),
    val current: TrackItem? = null,
    val upcoming: List<TrackItem> = emptyList(),
    val upcomingShuffled: List<Int> = emptyList(),
)

/**
 * The small, often written part (ARC's `PlayQueuePreferences` `seekP`, `duration` and `loopMode`): where the current
 * track was, how long it is, and the repeat mode (`LoopMode` index: 0 off, 1 loop, 2 loopOne).
 */
@Serializable
data class StoredPosition(val seekP: Long = 0, val duration: Long = 0, val loopMode: Int = 0)

/** What a restore hands the hub: the queue in play order, the current index, the original order, shuffle and repeat. */
data class RestoredQueue(
    val queue: List<TrackItem>, val index: Int, val original: List<TrackItem>, val shuffle: Boolean,
    val repeat: RepeatMode, val positionMs: Long, val durationMs: Long,
)

object QueueSnapshot {
    /** ARC: "Attempt to store a large play queue (n entries) - the play queue will not be stored." */
    const val MAX_STORED = 25000

    fun loopMode(r: RepeatMode): Int = when (r) { RepeatMode.Off -> 0; RepeatMode.All -> 1; RepeatMode.One -> 2 }
    fun repeatOf(loopMode: Int): RepeatMode = when (loopMode) { 1 -> RepeatMode.All; 2 -> RepeatMode.One; else -> RepeatMode.Off }

    /**
     * [upcoming] in the order [original] has them (shuffle off): each original item takes one matching upcoming item,
     * so a track queued twice stays twice and one already played is not brought back. Items [original] doesn't know
     * keep their place at the end.
     */
    fun originalOrder(upcoming: List<TrackItem>, original: List<TrackItem>): List<TrackItem> {
        val left = upcoming.groupingBy { it.id }.eachCount().toMutableMap()
        val byId = upcoming.associateBy { it.id }
        val out = ArrayList<TrackItem>(upcoming.size)
        for (o in original) { val n = left[o.id] ?: 0; if (n > 0) { left[o.id] = n - 1; out += byId.getValue(o.id) } }
        for (u in upcoming) { val n = left[u.id] ?: 0; if (n > 0) { left[u.id] = n - 1; out += u } }
        return out
    }

    /** The queue as stored: [queue] is in play order with [index] current; [original] is the order before shuffling. */
    fun of(queue: List<TrackItem>, index: Int, original: List<TrackItem>, shuffle: Boolean, coreId: String?, profileId: String?): StoredQueue {
        if (index < 0 || index >= queue.size) return StoredQueue(coreId, profileId, shuffle, upcoming = queue)
        val played = queue.drop(index + 1)
        val upcoming = if (shuffle) originalOrder(played, original) else played
        val shuffled = if (!shuffle) emptyList() else {
            // Indices into [upcoming] in the shuffled order; a repeated track takes the next unused slot with its id.
            val slots = HashMap<String, ArrayDeque<Int>>()
            upcoming.forEachIndexed { i, t -> slots.getOrPut(t.id) { ArrayDeque() }.addLast(i) }
            played.map { t -> slots.getValue(t.id).removeFirst() }
        }
        return StoredQueue(coreId, profileId, shuffle, queue.take(index), queue[index], upcoming, shuffled)
    }

    /** The queue back in play order ([RoonQueue.fromJSON]); a shuffled order that doesn't fit [StoredQueue.upcoming] falls back to it. */
    fun restore(q: StoredQueue, p: StoredPosition): RestoredQueue? {
        val cur = q.current
        val shuffledOk = q.upcomingShuffled.size == q.upcoming.size && q.upcomingShuffled.sorted() == q.upcoming.indices.toList()
        val upcomingNow = if (q.shuffleActive && shuffledOk) q.upcomingShuffled.map { q.upcoming[it] } else q.upcoming
        val queue = q.history + listOfNotNull(cur) + upcomingNow
        if (queue.isEmpty()) return null
        return RestoredQueue(queue, if (cur == null) -1 else q.history.size, q.history + listOfNotNull(cur) + q.upcoming,
            q.shuffleActive, repeatOf(p.loopMode), p.seekP.coerceAtLeast(0), p.duration.coerceAtLeast(0))
    }
}

/**
 * Reads and writes the stored queue (`playqueue.json`) and position (`playqueue-position.json`) in [dir]. Writes run on
 * one IO coroutine each and are conflated: a burst of changes writes the last state once. Each write goes to a temp
 * file renamed over the old one, so a kill mid-write leaves the previous state.
 */
class QueueStore(private val dir: File, scope: CoroutineScope, io: kotlinx.coroutines.CoroutineDispatcher = Dispatchers.IO) {
    private val json = Json { ignoreUnknownKeys = true; encodeDefaults = false }
    private val queueFile get() = File(dir, "playqueue.json")
    private val positionFile get() = File(dir, "playqueue-position.json")
    /** A snapshot to work out on the writer (the lists it captures are never changed after): null deletes the file. */
    private val queueWrites = Channel<(() -> StoredQueue)?>(Channel.CONFLATED)
    private val positionWrites = Channel<StoredPosition>(Channel.CONFLATED)

    init {
        scope.launch(io) {
            for (f in queueWrites) runCatching {
                if (f == null) { queueFile.delete(); return@runCatching }
                val q = f()
                if (q.history.size + q.upcoming.size + 1 <= QueueSnapshot.MAX_STORED) write(queueFile, json.encodeToString(StoredQueue.serializer(), q))
            }
        }
        scope.launch(io) { for (p in positionWrites) runCatching { write(positionFile, json.encodeToString(StoredPosition.serializer(), p)) } }
    }

    private fun write(f: File, text: String) {
        val tmp = File(f.path + ".tmp"); tmp.writeText(text); tmp.renameTo(f)
    }

    /** A queue over [QueueSnapshot.MAX_STORED] entries is not stored (the last stored one stays, as in ARC). */
    fun saveQueue(snapshot: () -> StoredQueue) { queueWrites.trySend(snapshot) }
    fun clear() { queueWrites.trySend(null) }
    fun savePosition(p: StoredPosition) { positionWrites.trySend(p) }

    companion object {
        /** The stored queue and position in [dir] (blocking: AppGraph reads it off the main thread at start). */
        fun read(dir: File): Pair<StoredQueue, StoredPosition>? {
            val j = Json { ignoreUnknownKeys = true }
            val q = runCatching { j.decodeFromString(StoredQueue.serializer(), File(dir, "playqueue.json").readText()) }.getOrNull() ?: return null
            val p = runCatching { j.decodeFromString(StoredPosition.serializer(), File(dir, "playqueue-position.json").readText()) }.getOrNull() ?: StoredPosition()
            return q to p
        }

        fun encode(q: StoredQueue, p: StoredPosition): Pair<String, String> {
            val j = Json { encodeDefaults = false }
            return j.encodeToString(StoredQueue.serializer(), q) to j.encodeToString(StoredPosition.serializer(), p)
        }
        fun decode(q: String, p: String): Pair<StoredQueue, StoredPosition> {
            val j = Json { ignoreUnknownKeys = true }
            return j.decodeFromString(StoredQueue.serializer(), q) to j.decodeFromString(StoredPosition.serializer(), p)
        }
    }
}
