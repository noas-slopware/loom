package codes.noa.arc.proto

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File

/** On the HLS segment fixtures (Core Ogg Opus transcode, 9.96 s segments). */
class OggRebaseTest {
    private fun seg(i: Int) = File(System.getProperty("arc.fixtures"), "hls-%05d.opus".format(i)).readBytes()

    /** Fixtures have the real Core's shape: every segment restarts its granules. */
    @Test fun fixtureSegmentsRestartGranules() {
        for (i in 0..2) {
            assertTrue(OggRebase.crcOk(seg(i)))
            assertEquals(478392L, OggRebase.granules(seg(i)).last())
        }
        assertEquals(48000, OggRebase.granuleRate(seg(1)))
    }

    @Test fun restartedSegmentsAreLeftAlone() {
        assertArrayEquals(seg(1), OggRebase.rebase(seg(1), 9.96))
        assertArrayEquals(seg(2), OggRebase.rebase(seg(2), 19.92))
        assertArrayEquals(seg(0), OggRebase.rebase(seg(0), 0.0))
    }

    /** A segment whose granules continue from the previous one (as some muxers write) is rebased to start at zero. */
    @Test fun continuingSegmentIsRebased() {
        val shift = Math.round(9.96 * 48000)
        val continuing = OggRebase.shiftForTest(seg(1), shift)
        assertTrue(OggRebase.crcOk(continuing))
        val r = OggRebase.rebase(continuing, 9.96)
        assertTrue(OggRebase.crcOk(r))
        assertEquals(OggRebase.granules(seg(1)), OggRebase.granules(r))
    }
}
