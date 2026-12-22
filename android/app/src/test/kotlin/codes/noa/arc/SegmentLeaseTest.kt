package codes.noa.arc

import android.net.Uri
import androidx.media3.datasource.DataSpec
import androidx.media3.datasource.FileDataSource
import codes.noa.arc.player.SegmentDataSource
import codes.noa.arc.proto.Quality
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner

/** The Core drops a transcode 30 min after the last /playback/info; segments opened later renew it first. */
@RunWith(RobolectricTestRunner::class)
class SegmentLeaseTest {
    @get:Rule val tmp = TemporaryFolder()
    private var now = 0L
    private val min = 60_000L

    private fun playlist(vararg uris: String) = uris.toList()

    @Test fun aFreshLeaseIsNotRenewed() {
        val f = SegmentDataSource.Factory(FileDataSource.Factory()) { now }
        var calls = 0
        f.renew = { _, _ -> calls++; playlist("x", "y") }
        f.lease("t", Quality.Cd, playlist("a", "b"))
        now = SegmentDataSource.RENEW_AFTER_MS - 1
        assertEquals("a", f.current("a"))
        assertEquals(0, calls)
    }

    @Test fun anOldLeaseRenewsOnceAndMovesToTheNewTranscode() {
        val f = SegmentDataSource.Factory(FileDataSource.Factory()) { now }
        val asked = mutableListOf<Pair<String, Quality>>()
        f.renew = { id, q -> asked += id to q; playlist("a2", "b2") }
        f.lease("t", Quality.Lossy, playlist("a", "b"))
        now = 45 * min   // e.g. the fifth loop of a 9-minute track, or a long pause
        assertEquals("a2", f.current("a"))
        assertEquals("b2", f.current("b"))
        assertEquals(listOf("t" to Quality.Lossy), asked)
        now += SegmentDataSource.RENEW_AFTER_MS   // and again on the loops after that
        assertEquals("b2", f.current("b"))
        assertEquals(2, asked.size)
    }

    @Test fun aRefusedUrlIsReplacedAtOnce() {
        val gone = tmp.newFile("ended").also { it.delete() }
        val fresh = tmp.newFile("next").apply { writeBytes(ByteArray(10) { it.toByte() }) }
        val old = Uri.fromFile(gone).toString()
        val f = SegmentDataSource.Factory(FileDataSource.Factory()) { now }
        var calls = 0
        f.renew = { _, _ -> calls++; playlist(Uri.fromFile(fresh).toString()) }
        f.lease("t", Quality.Original, playlist(old))
        repeat(2) {   // the second load goes straight to the new URL
            val ds = f.createDataSource()
            assertEquals(4L, ds.open(DataSpec(Uri.parse(old), 6, androidx.media3.common.C.LENGTH_UNSET.toLong())))
            val buf = ByteArray(4); assertEquals(4, ds.read(buf, 0, 4))
            ds.close()
            assertArrayEquals("goes on at the same byte", byteArrayOf(6, 7, 8, 9), buf)
        }
        assertEquals(1, calls)
    }

    @Test fun retriesEndWhilePausedAndGoOnWhilePlaying() {
        var playing = true
        val p = SegmentDataSource.RetryPolicy(6) { playing }
        fun delay(n: Int, e: java.io.IOException = java.io.IOException("gone")) = p.getRetryDelayMsFor(
            androidx.media3.exoplayer.upstream.LoadErrorHandlingPolicy.LoadErrorInfo(
                androidx.media3.exoplayer.source.LoadEventInfo(1, DataSpec(Uri.parse("a")), 0), androidx.media3.exoplayer.source.MediaLoadData(1), e, n))
        assertEquals(listOf(0L, 1000L, 5000L), listOf(delay(1), delay(2), delay(6)))
        assertEquals(SegmentDataSource.SLOW_RETRY_MS, delay(7))
        playing = false
        assertEquals("the first tries run while paused too", 5000L, delay(6))
        assertEquals(false, p.gaveUp)
        assertEquals(androidx.media3.common.C.TIME_UNSET, delay(7))
        assertEquals(true, p.gaveUp)
    }

    @Test fun anOldLeaseThatCannotBeRenewedStillTriesItsUrl() {
        val f = SegmentDataSource.Factory(FileDataSource.Factory()) { now }
        f.renew = { _, _ -> throw java.io.IOException("offline") }
        f.lease("t", Quality.Cd, playlist("a"))
        now = 45 * min
        assertEquals("a", f.current("a"))
    }

    @Test fun anOpenAfterRenewalReadsTheRenewedSegment() {
        val gone = tmp.newFile("expired").also { it.delete() }   // what an expired transcode answers: nothing there
        val fresh = tmp.newFile("fresh").apply { writeBytes(byteArrayOf(1, 2, 3, 4)) }
        val old = Uri.fromFile(gone).toString(); val new = Uri.fromFile(fresh).toString()
        val f = SegmentDataSource.Factory(FileDataSource.Factory()) { now }
        f.renew = { _, _ -> playlist(new) }
        f.lease("t", Quality.Cd, playlist(old))
        f.offsets[old] = 0.0
        now = 31 * min
        val ds = f.createDataSource()
        assertEquals(4L, ds.open(DataSpec(Uri.parse(old))))
        val buf = ByteArray(4); var n = 0
        while (n < 4) n += ds.read(buf, n, 4 - n)
        ds.close()
        assertArrayEquals(byteArrayOf(1, 2, 3, 4), buf)
    }
}
