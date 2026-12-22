package codes.noa.arc.proto

import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.jsonArray
import kotlinx.serialization.json.jsonObject
import kotlinx.serialization.json.jsonPrimitive
import kotlinx.serialization.json.int
import kotlinx.serialization.json.double
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import java.time.Instant

class HlsAndHistoryTest {
    private val pl = "#EXTM3U\n#EXT-X-PLAYLIST-TYPE:VOD\n#EXT-X-TARGETDURATION:9.960\n#EXT-X-VERSION:4\n#EXT-X-MEDIA-SEQUENCE:0\n" +
        "#EXT-X-ROON-MEDIA-FORMAT:ogg/opus\n" +
        (0 until 3).joinToString("") { "#EXTINF:9.960,\n__PLAYBACK_URI__/0123456789abcdef0123456789abcdef/%05d.opus\n".format(it) } + "#EXT-X-ENDLIST\n"

    @Test fun parseAndSubstitute() {
        val p = HlsPlaylist.parse(pl)
        assertEquals("ogg/opus", p.mediaFormat)
        assertEquals(3, p.segments.size)
        assertEquals(29.88, p.totalDurationSec, 1e-9)
        val uri = "https://127.0.0.1:1/mobile/1/api/playback/kp/abcd"
        val r = p.resolved(uri)
        assertEquals("$uri/0123456789abcdef0123456789abcdef/00002.opus", r.segments[2].uri)
        assertFalse(HlsPlaylist.substitute(pl, uri).contains(HlsPlaylist.TOKEN))
    }

    @Test fun oggFlacTenSecond() {
        val t = "#EXTM3U\n#EXT-X-TARGETDURATION:10.000\n#EXT-X-ROONLABS-CACHE-MAX-AGE:3600\n#EXT-X-ROON-MEDIA-FORMAT:ogg/flac\n#EXTINF:10.000,\n__PLAYBACK_URI__/t/00000.ogg\n#EXT-X-ENDLIST"
        val p = HlsPlaylist.parse(t)
        assertEquals("ogg/flac", p.mediaFormat); assertEquals(10.0, p.segments.single().durationSec, 0.0)
    }

    @Test fun heardRangesSplitOnSeek() {
        // The doc 11.4 capture: 0 -> 38.75, seek to 283.606, play to the end at 288.606.
        val h = HeardRanges()
        h.play(0.0, Instant.parse("2026-12-11T00:00:00Z"))
        h.seek(38.75, 283.606, playing = true)
        h.stop(288.606)
        assertEquals(listOf(HeardRanges.Range(0.0, 38.75), HeardRanges.Range(283.606, 288.606)), h.ranges())
        assertEquals(43.75, h.playedSeconds(), 1e-9)
        val m = playHistoryMutation("p", "50:9:1", h, 288, "lossless", Instant.parse("2026-12-11T00:05:00Z"))
        assertEquals("playHistory", m["mutationType"]!!.jsonPrimitive.content)
        assertEquals(44, m["playedSeconds"]!!.jsonPrimitive.int) // the 11.4 capture: 43.75 s heard -> 44
        assertEquals(2, m["ranges"]!!.jsonArray.size)
        assertEquals(283.606, m["ranges"]!!.jsonArray[1].jsonObject["start"]!!.jsonPrimitive.double, 1e-9)
        assertEquals("2026-12-11T00:00:00Z", m["startedAt"]!!.jsonPrimitive.content)
    }

    @Test fun pauseResumeAndOverlapMerge() {
        val h = HeardRanges()
        h.play(0.0); h.stop(10.0); h.stop(12.0) // second stop without play is ignored
        h.play(10.0); h.stop(20.0)
        h.seek(20.0, 5.0, playing = false) // seek while paused opens nothing
        assertFalse(h.isOpen)
        h.play(5.0); h.stop(25.0)
        assertEquals(listOf(HeardRanges.Range(0.0, 25.0)), h.ranges())
        assertTrue(h.playedSeconds() == 25.0)
    }

    @Test fun syncRequeuesOnFailure() {
        val e = SyncEngine(MemorySyncStore())
        e.enqueue(e.recentMutation("p", "album", "47:9:1"))
        runCatching { e.sync { throw java.io.IOException("down") } }
        assertEquals(1, e.pendingCount())
        var sent: JsonArray? = null
        val r = e.sync { body -> sent = body["mutations"]!!.jsonArray; ArcJson.parseToJsonElement("""{"status":null,"token":"9:x:2","reset":false,"isPartial":false}""") }
        assertEquals(1, sent!!.size); assertEquals("9:x:2", r.token); assertEquals(0, e.pendingCount())
    }

    /**
     * A phone after an update: the first full sync was answered, then its coroutine was cancelled before the library
     * was applied. The token must not outlive that round, or every later sync gets "no changes" and the library (Recent
     * Activity, playlists) stays empty. Only [SyncEngine.commit] stores it.
     */
    @Test fun syncTokenWaitsForCommit() {
        val store = MemorySyncStore(); val e = SyncEngine(store)
        var seen: String? = "unset"
        val r = e.sync { body -> seen = (body["token"] as? kotlinx.serialization.json.JsonPrimitive)?.takeIf { it.isString }?.content
            ArcJson.parseToJsonElement("""{"status":null,"token":"9:new:1","reset":true,"isPartial":false}""") }
        assertEquals(null, seen); assertEquals("9:new:1", r.token)
        assertEquals(null, store.syncToken)            // not applied yet: a retry still asks for everything
        e.sync { body -> seen = (body["token"] as? kotlinx.serialization.json.JsonPrimitive)?.takeIf { it.isString }?.content
            ArcJson.parseToJsonElement("""{"status":null,"token":"9:new2:1","reset":true,"isPartial":false}""") }
        assertEquals(null, seen)
        e.commit("9:new2:1"); assertEquals("9:new2:1", store.syncToken)
    }
}
