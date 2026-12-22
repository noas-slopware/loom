package codes.noa.arc

import codes.noa.arc.player.PagerSkip
import codes.noa.arc.player.pagerSkip
import codes.noa.arc.proto.BrowseSettings
import codes.noa.arc.ui.components.dominantVivid
import codes.noa.arc.ui.components.moved
import codes.noa.arc.ui.model.ArtistLink
import codes.noa.arc.ui.model.TrackItem
import codes.noa.arc.ui.screens.NAME_LANGUAGES
import codes.noa.arc.ui.screens.editorialOrder
import codes.noa.arc.ui.screens.languageOrder
import codes.noa.arc.ui.screens.toggleLanguage
import codes.noa.arc.ui.screens.toggleSource
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

/** The logic behind the Now Playing pager and artist line, the settings priority pages and the cover backdrop (arc-ux.md 51-55). */
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [36], application = TestApp::class)
class PolishTest {
    @Test fun pagerSettleSkipsLikeArc() {
        assertEquals(PagerSkip.None, pagerSkip(3, 3, 10))       // the pager followed the queue: nothing to do
        assertEquals(PagerSkip.Next, pagerSkip(3, 4, 10))       // next page: next()
        assertEquals(PagerSkip.Jump, pagerSkip(3, 2, 10))       // previous page: that track, never a restart
        assertEquals(PagerSkip.Jump, pagerSkip(3, 7, 10))       // farther page: play from that index
        assertEquals(PagerSkip.None, pagerSkip(3, 10, 10))      // a page that is gone
    }

    @Test fun artistLineLinksEachNameWithAnId() {
        val t = TrackItem("t", "Remember", "", null, artists = listOf("Milo Alder", "Guest", "Emil Marlow"), artistIds = listOf("a1", null, null),
            artistLinks = listOf(ArtistLink("a1", "Milo Alder"), ArtistLink("a3", "Emil Marlow"), ArtistLink("c1", "Composer")))
        // Its own id, none for a name-only artist, else the performer link of the same name; composers never join the line.
        assertEquals(listOf("Milo Alder" to "a1", "Guest" to null, "Emil Marlow" to "a3"), t.artistLine)
    }

    @Test fun reorderMovesOneItem() {
        assertEquals(listOf("b", "c", "a", "d"), listOf("a", "b", "c", "d").moved(0, 2))
        assertEquals(listOf("d", "a", "b", "c"), listOf("a", "b", "c", "d").moved(3, 0))
        assertEquals(listOf("a", "b"), listOf("a", "b").moved(0, 5))
    }

    @Test fun editorialSourcesPage() {
        val order = editorialOrder(listOf("wikipedia:ja", "rovi-albums:en", "gone:xx"))
        assertEquals(listOf("wikipedia:ja", "rovi-albums:en"), order.take(2))   // enabled first, in priority order
        assertEquals(BrowseSettings.ALL_EDITORIAL_SOURCES.size, order.size)     // all 24, unknown ids dropped
        assertEquals(listOf("a", "b", "c"), toggleSource(listOf("a", "b"), "c"))
        assertEquals(listOf("b"), toggleSource(listOf("a", "b"), "a"))
        assertEquals(emptyList<String>(), toggleSource(listOf("a"), "a"))       // every source may go off
    }

    @Test fun nameLanguagesPage() {
        val order = languageOrder(listOf("ja", "en"))
        assertEquals(listOf("ja", "en"), order.take(2))
        assertEquals(NAME_LANGUAGES.size, order.size)
        assertEquals("Dansk", NAME_LANGUAGES[order[2]])                         // the others by their own name
        assertEquals(listOf("en"), toggleLanguage(listOf("en"), "en"))          // the last one stays on
        assertEquals(listOf("en", "ko"), toggleLanguage(listOf("en"), "ko"))
        assertEquals(listOf("ko"), toggleLanguage(listOf("en", "ko"), "en"))
    }

    @Test fun coverColourIsTheVividHue() {
        val red = 0xFFD03030.toInt(); val grey = 0xFF808080.toInt()
        val c = dominantVivid(IntArray(64) { if (it < 16) red else grey })!!
        assertEquals(red, c)                                                    // a quarter of red beats three quarters of grey
        assertNull(dominantVivid(IntArray(64) { grey }))                         // a grey cover: no tint
    }
}
