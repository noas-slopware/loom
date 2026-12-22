package codes.noa.arc.proto

import kotlinx.serialization.builtins.ListSerializer
import kotlinx.serialization.json.JsonNull
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File

/** Decodes every fragment of both fixture pages (a real Core's /pages/home and /pages/album), strictly. */
class FixtureModelsTest {
    private fun load(name: String): List<Fragment> {
        val f = File(System.getProperty("arc.fixtures"), name)
        return ArcJson.decodeFromString(ListSerializer(Fragment.serializer()), f.readText())
    }

    private fun decodeAll(frags: List<Fragment>): Int {
        var n = 0
        for (f in frags) {
            val v = f.value ?: continue
            if (v is JsonNull) continue
            val s = FragmentTypes.serializerFor(f.type) ?: error("no model for fragment type ${f.type}")
            ArcJson.decodeFromJsonElement(s, v) // throws on a mismatch
            n++
        }
        return n
    }

    @Test fun homeEveryFragment() {
        val frags = load("page-home.json")
        assertEquals(440, frags.size)
        val decoded = decodeAll(frags)
        val page = PageData(frags)
        assertEquals(frags.filter { it.type == "object.album" }.map { it.id }.distinct().size, page.albums.size)
        assertTrue(decoded > 400)
        // Every referenced id resolves in the object map.
        page.payload("page.home.your_recent_artists", ArtistsPayload.serializer())!!.artists.forEach { assertNotNull(it.artistId, page.artists[it.artistId]) }
        page.payload("page.home.new_releases_for_you", AlbumsPayload.serializer())!!.albums.forEach { assertNotNull(it.albumId, page.albums[it.albumId]) }
        page.payload("page.home.daily_picks", DailyPicks.serializer())!!.boxes.flatMap { it.albums }.forEach { assertNotNull(it.albumId, page.albums[it.albumId]) }
        page.payload("page.home.collaborators", Collaborators.serializer())!!.tracks.forEach { assertNotNull(it.trackId, page.tracks[it.trackId]) }
        assertTrue(page.payload("page.home.your_daily_mixes", MixesPayload.serializer())!!.mixes.isNotEmpty())
        assertTrue(page.section("page.home.qobuz_playlists")!!.isEmpty)
    }

    @Test fun albumEveryFragment() {
        val frags = load("page-album.json")
        assertEquals(101, frags.size)
        decodeAll(frags)
        val page = PageData(frags)
        val info = page.payload("page.album.info", AlbumInfo.serializer())!!
        val album = page.albums[info.albumId]!!
        assertNotNull(album.title)
        val rows = page.payload("page.album.tracks", AlbumTracks.serializer())!!.tracks
        assertEquals(12, rows.size)
        rows.forEach { assertNotNull(it.trackId, page.tracks[it.trackId]) }
        val t = page.tracks[rows.first().trackId]!!
        assertTrue(t.performers.isNotEmpty())
        assertTrue(page.payload("page.album.credits", AlbumCredits.serializer())!!.all.isNotEmpty())
        assertEquals("FLAC 44.1kHz 16bit", page.payload("page.album.versions", AlbumVersions.serializer())!!.libraryGroupVersions.first().formats.first())
    }
}
