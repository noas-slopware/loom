package codes.noa.arc

import codes.noa.arc.player.QueueSnapshot
import codes.noa.arc.player.QueueStore
import codes.noa.arc.player.RepeatMode
import codes.noa.arc.player.StoredPosition
import codes.noa.arc.player.StoredQueue
import codes.noa.arc.ui.model.ArtistLink
import codes.noa.arc.ui.model.CreditLine
import codes.noa.arc.ui.model.TrackItem
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Test

/** The stored play queue (ARC's RoonQueue.toJSON / fromJSON and PlayQueuePreferences): what a relaunch brings back. */
class QueueStoreTest {
    private fun t(id: String) = TrackItem(id, "Title $id", "Artist", "api:/image/$id", lengthSec = 200.0, albumId = "a1", albumTitle = "Album",
        artists = listOf("Artist"), artistLinks = listOf(ArtistLink("ar1", "Artist")), credits = listOf(CreditLine("Artist", "Performer", "ar1")),
        artistIds = listOf("ar1"), playedHow = if (id == "r") "radio" else "manual")

    private val original = listOf("1", "2", "3", "4", "5", "6").map(::t)

    @Test fun roundTripKeepsEverything() {
        val shuffled = listOf(original[0], original[1], original[5], original[3], original[2], original[4])
        val q = QueueSnapshot.of(shuffled, 1, original, shuffle = true, coreId = "core", profileId = "prof")
        val p = StoredPosition(seekP = 83_250, duration = 200_000, loopMode = QueueSnapshot.loopMode(RepeatMode.One))
        val (qs, ps) = QueueStore.encode(q, p)
        val (q2, p2) = QueueStore.decode(qs, ps)
        assertEquals(q, q2)
        assertEquals(p, p2)
        // ARC's fields: history, current, upcoming in the original order, the shuffled order as indices into it.
        assertEquals(listOf("1"), q2.history.map { it.id })
        assertEquals("2", q2.current?.id)
        assertEquals(listOf("3", "4", "5", "6"), q2.upcoming.map { it.id })
        assertEquals(listOf(3, 1, 0, 2), q2.upcomingShuffled)
        // Every field of a track comes back (menus, credits, artist links).
        assertEquals(original[1], q2.current)
    }

    @Test fun restoreKeepsShuffledOrderOriginalOrderAndRepeat() {
        val shuffled = listOf(original[0], original[1], original[5], original[3], original[2], original[4])
        val q = QueueSnapshot.of(shuffled, 1, original, shuffle = true, coreId = "core", profileId = "prof")
        val (qs, ps) = QueueStore.encode(q, StoredPosition(42_000, 200_000, QueueSnapshot.loopMode(RepeatMode.All)))
        val r = QueueSnapshot.restore(QueueStore.decode(qs, ps).first, QueueStore.decode(qs, ps).second)
        assertNotNull(r); r!!
        assertEquals(shuffled.map { it.id }, r.queue.map { it.id })
        assertEquals(1, r.index)
        assertEquals(true, r.shuffle)
        assertEquals(RepeatMode.All, r.repeat)
        assertEquals(42_000L, r.positionMs)
        assertEquals(200_000L, r.durationMs)
        // Shuffle off after the restore brings the original order back for what is still to come.
        val upcoming = r.queue.drop(r.index + 1)
        assertEquals(listOf("3", "4", "5", "6"), QueueSnapshot.originalOrder(upcoming, r.original).map { it.id })
    }

    @Test fun unshuffledQueueAndEveryRepeatMode() {
        for (mode in RepeatMode.entries) {
            val q = QueueSnapshot.of(original, 3, original, shuffle = false, coreId = "c", profileId = "p")
            assertEquals(emptyList<Int>(), q.upcomingShuffled)
            val r = QueueSnapshot.restore(q, StoredPosition(0, 0, QueueSnapshot.loopMode(mode)))!!
            assertEquals(original, r.queue)
            assertEquals(3, r.index)
            assertEquals(false, r.shuffle)
            assertEquals(mode, r.repeat)
        }
        // ARC's LoopMode order: off, loop, loopOne.
        assertEquals(listOf(0, 1, 2), listOf(RepeatMode.Off, RepeatMode.All, RepeatMode.One).map(QueueSnapshot::loopMode))
    }

    @Test fun repeatedTrackKeepsBothPlaces() {
        val orig = listOf(t("1"), t("2"), t("1"), t("3"))
        val shuffled = listOf(t("2"), t("1"), t("3"), t("1"))
        val q = QueueSnapshot.of(shuffled, 0, orig, shuffle = true, coreId = null, profileId = null)
        assertEquals(listOf("1", "1", "3"), q.upcoming.map { it.id })
        assertEquals(listOf(0, 2, 1), q.upcomingShuffled)
        val r = QueueSnapshot.restore(q, StoredPosition())!!
        assertEquals(shuffled.map { it.id }, r.queue.map { it.id })
    }

    @Test fun badShuffledOrderFallsBackAndEmptyRestoresNothing() {
        val q = StoredQueue(shuffleActive = true, current = t("1"), upcoming = listOf(t("2"), t("3")), upcomingShuffled = listOf(0, 0))
        assertEquals(listOf("1", "2", "3"), QueueSnapshot.restore(q, StoredPosition())!!.queue.map { it.id })
        assertNull(QueueSnapshot.restore(StoredQueue(), StoredPosition()))
    }

    @OptIn(kotlinx.coroutines.ExperimentalCoroutinesApi::class)
    @Test fun storeWritesAndReadsFiles() {
        val dir = java.nio.file.Files.createTempDirectory("queue").toFile()
        // The writers run at once on the test dispatcher, so the files are there when trySend returns.
        val io = kotlinx.coroutines.test.UnconfinedTestDispatcher()
        val scope = kotlinx.coroutines.CoroutineScope(kotlinx.coroutines.SupervisorJob() + io)
        val store = QueueStore(dir, scope, io)
        val q = QueueSnapshot.of(original, 2, original, shuffle = false, coreId = "c", profileId = "p")
        store.saveQueue { q }
        store.savePosition(StoredPosition(1234, 200_000, 2))
        val (q2, p2) = QueueStore.read(dir)!!
        assertEquals(q, q2)
        assertEquals(StoredPosition(1234, 200_000, 2), p2)
        store.clear()
        assertNull(QueueStore.read(dir))
        scope.coroutineContext[kotlinx.coroutines.Job]!!.cancel()
        dir.deleteRecursively()
    }
}
