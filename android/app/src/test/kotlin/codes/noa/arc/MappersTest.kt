package codes.noa.arc

import codes.noa.arc.ui.model.PageMappers
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

/** The page mappers behind the new screens, on a real Core's captured pages (tests/arc/fixtures). */
class MappersTest {
    @Test fun composition() {
        val c = Fixtures.composition
        assertEquals("Karl Ingram", c.composers.single().name)
        assertEquals(listOf("Form", "Period", "Composed", "Length"), c.meta.map { it.first })
        assertEquals(4, c.parts.size)
        assertTrue(c.performers.map { it.first }.containsAll(listOf("Top conductors", "Top ensembles")))
        assertTrue(c.more.isNotEmpty() && c.more.none { it.id == c.id })
        assertTrue(c.description!!.isNotBlank())
    }

    @Test fun folders() {
        assertEquals("Music", Fixtures.folderRoot.roots.single().name)
        assertTrue(Fixtures.folderTop.folders.size > 100)
        val leaf = Fixtures.folderLeaf
        assertEquals(11, leaf.sorts.size)   // name, length, album_artist, album, format, release_date, date_added, date_modified, size, most_played, last_played
        assertEquals(6, leaf.tracks("name").size)
        assertEquals(leaf.tracks("name").map { it.id }.toSet(), leaf.tracks("size").map { it.id }.toSet())
        assertTrue(leaf.fileInfo.values.all { it.startsWith("Alac") })
    }

    /** A real Core's Compositions page: every sort, Classical only on by default (6 of 2991), flips and filters. */
    @Test fun compositionBrowserSortsAndClassicalOnly() {
        val ui = Fixtures.compositionBrowser
        val page = ui.page!!
        assertEquals(listOf("composer_name", "date", "composition_title"), page.sorts.keys.toList())
        assertEquals(6, page.classical!!.size)
        val prefs = codes.noa.arc.ui.model.BrowserPrefs.of("composition", emptyMap())
        assertEquals("composer_name", prefs.sort)
        assertTrue(prefs.classicalOnly)
        assertEquals(page.classical, page.ids(prefs).toSet())
        assertEquals(2991, page.ids(prefs.copy(classicalOnly = false)).size)
        val all = page.ids(prefs.copy(classicalOnly = false))
        val flipped = page.ids(prefs.copy(classicalOnly = false, flipped = true))
        val fb = page.fallbacks["composer_name"] ?: 0
        assertEquals(all.dropLast(fb).reversed() + all.takeLast(fb), flipped)
        assertEquals("Composition date", PageMappers.sortLabel("composition", "date"))
        // The text filter matches the Core's filter keys (title, composer).
        assertTrue(page.ids(prefs, text = "norwood").isNotEmpty() && page.ids(prefs, text = "norwood").all { it in page.classical!! })
    }

    /** The TIDAL landing page from a real Core: ARC's five sections in ARC's order, each with items, MORE behind each. */
    @Test fun tidalLanding() {
        val t = Fixtures2.tidal
        assertEquals(listOf("Mixes for you", "Recommended new tracks", "Suggested new albums", "Popular playlists on TIDAL", "Your listening history"), t.sections.map { it.title })
        assertEquals(listOf("mixes/mixesForYou", "tracks/recommendedNewTracks", "albums/suggestedNewAlbums", "playlists/popular", "mixes/historyMixes"),
            t.sections.map { it.kind + "/" + it.category })
        assertTrue(t.sections.none { it.isEmpty })
        assertEquals("My Mix 1", t.sections.first().mixes.first().title)
        assertTrue(t.sections[1].tracks.all { it.title.isNotEmpty() })
        assertEquals("Nora Marlow 97, Vera Kestrel 253, Nora Garland 859 and more", t.sections.last().mixes.first().featuring)
        // ARC's four tabs and, on a real Core, the sections each one shows (null ones hidden).
        assertEquals(listOf("WHAT'S NEW", "EXPLORE", "PLAYLISTS", "MY TIDAL COLLECTION"), t.tabs.map { it.title })
        assertEquals(listOf("Genres", "HiRes: Headphone classics", "Staff picks: Albums", "Staff picks: Playlists", "Staff picks: Tracks", "Moods",
            "Top albums", "Top tracks", "TIDAL rising", "Rising tracks"), t.tabs[1].sections.map { it.title })
        assertEquals(listOf("New playlists", "Staff picks", "Popular playlists on TIDAL"), t.tabs[2].sections.map { it.title })
        assertEquals(listOf("Favorite albums"), t.tabs[3].sections.map { it.title })
        assertEquals(listOf("Blues", "Clásica", "Comedia", "Country"), t.tabs[1].sections.first().links.take(4).map { it.name })
        assertEquals("Classical", t.tabs[1].sections.first().links[1].path)
        assertEquals(listOf("Relajación", "Fiesta", "Ejercicio"), t.tabs[1].sections.first { it.kind == "moods" }.links.take(3).map { it.name })
        assertEquals(listOf(null, null), t.tabs[1].sections.filter { it.kind == "genres" || it.kind == "moods" }.map { it.category })
        // The genre page (TIDAL | Blues) and a mood page, from a real Core's captures.
        val blues = codes.noa.arc.ui.model.TidalMapper.subPage(codes.noa.arc.proto.PageData(Fixtures.load("page-landing-tidal-genre.json")), codes.noa.arc.ui.model.TidalLink("Blues", "Blues"), true)
        assertEquals(listOf("New playlists", "New albums", "New tracks"), blues.sections.map { it.title })
        assertTrue(blues.sections.all { it.category == "genre" && !it.isEmpty })
        val mood = codes.noa.arc.ui.model.TidalMapper.subPage(codes.noa.arc.proto.PageData(Fixtures.load("page-landing-tidal-mood.json")), codes.noa.arc.ui.model.TidalLink("Relajación", "relax"), false)
        assertEquals("Otto Garland 670", mood.sections.single().playlists.first().name)
        // A section the Core sends as null is hidden.
        val noMixes = codes.noa.arc.proto.PageData(Fixtures.load("page-landing-tidal.json").map { if (it.type == "page.tidallanding.mixes_for_you") it.copy(value = kotlinx.serialization.json.JsonNull) else it })
        assertEquals(4, codes.noa.arc.ui.model.TidalMapper.landing(noMixes).sections.size)
    }
}
