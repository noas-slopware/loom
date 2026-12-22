package codes.noa.arc

import codes.noa.arc.ui.SearchState
import codes.noa.arc.ui.model.InstantRow
import codes.noa.arc.ui.model.SearchData
import codes.noa.arc.ui.screens.SearchMode
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.delay
import kotlinx.coroutines.test.TestScope
import kotlinx.coroutines.test.advanceTimeBy
import kotlinx.coroutines.test.runCurrent
import kotlinx.coroutines.test.runTest
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

/** Results stay up while typing, a replaced request is silent, a failure shows and can be tried again. */
class SearchStateTest {
    private var fail = false
    private val asked = mutableListOf<String>()
    private fun row(q: String) = SearchData(instant = listOf(InstantRow("Artist", q)))
    private fun TestScope.state() = SearchState(backgroundScope,
        instant = { q -> asked += q; delay(500); if (fail) error("Core said no"); row(q) },
        full = { q -> asked += "full:$q"; delay(500); if (fail) error("Core said no"); SearchData(genres = listOf(q)) },
        landing = { SearchData(services = listOf("tidal")) })
    private fun TestScope.pass(ms: Long) { advanceTimeBy(ms); runCurrent() }

    @Test fun theLastResultsStayUntilTheNextOnesArrive() = runTest {
        val s = state()
        s.type("y"); assertEquals(SearchMode.Empty, s.mode)
        pass(300); assertTrue(s.loading); assertEquals("recents stay up", SearchMode.Empty, s.mode)
        pass(500); assertEquals(SearchMode.Instant, s.mode); assertEquals("y", s.data.instant.single().text); assertFalse(s.loading)
        s.type("yu"); pass(400)
        assertEquals("y", s.data.instant.single().text)
        s.type("yui"); pass(100)   // replaces "yu" half way
        assertEquals("y", s.data.instant.single().text); assertNull(s.error)
        pass(700); assertEquals("yui", s.data.instant.single().text)
    }

    @Test fun fastTypingAsksOnce() = runTest {
        val s = state()
        for (q in listOf("y", "yu", "yui")) { s.type(q); pass(50) }
        pass(1000); assertEquals(listOf("yui"), asked)
    }

    @Test fun fullResultsStayWhileTypingGoesOn() = runTest {
        val s = state()
        s.type("yui"); s.submit("yui"); pass(600)
        assertEquals(listOf("full:yui"), asked); assertEquals(SearchMode.Full, s.mode)
        s.type("yui y"); pass(300); assertEquals(SearchMode.Full, s.mode); assertEquals(listOf("yui"), s.data.genres)
        pass(500); assertEquals(SearchMode.Instant, s.mode)
    }

    @Test fun aFailureShowsOverTheOldResultsAndRetryWorks() = runTest {
        val s = state()
        s.type("y"); pass(800); fail = true
        s.type("yu"); pass(800)
        assertEquals("Core said no", s.error); assertEquals("y", s.data.instant.single().text); assertFalse(s.loading)
        fail = false; s.retry(); pass(600)
        assertNull(s.error); assertEquals("yu", s.data.instant.single().text)
    }

    /** The HTTP layer may turn the cancel into an I/O error, or finish anyway: neither may touch the newer search. */
    @Test fun aReplacedRequestNeverShows() = runTest {
        for (late in listOf(true, false)) {
            val s = SearchState(backgroundScope, instant = { q ->
                if (q == "y") try { delay(500) } catch (e: CancellationException) { if (!late) throw java.io.IOException("Canceled") }
                else delay(500)
                row(q)
            }, full = { row(it) }, landing = { SearchData() })
            s.type("y"); pass(300)
            s.type("yu"); pass(100)
            assertNull(s.error); assertEquals(SearchMode.Empty, s.mode)
            pass(800); assertEquals("yu", s.data.instant.single().text); assertNull(s.error); assertFalse(s.loading)
        }
    }

    @Test fun oneLetterIsNoReasonToClearTheScreen() = runTest {
        val s = SearchState(backgroundScope, instant = { q -> if (q.length < 2) SearchData() else row(q) }, full = { row(it) }, landing = { SearchData() })
        s.type("y"); pass(300); assertEquals(SearchMode.Empty, s.mode); assertFalse(s.loading)
        s.type("yu"); pass(300); assertEquals(SearchMode.Instant, s.mode)
        s.type("y"); pass(300); assertEquals("yu", s.data.instant.single().text)
    }

    @Test fun clearingGoesBackToRecentAtOnce() = runTest {
        val s = state()
        s.open(); pass(1); assertEquals(listOf("tidal"), s.services)
        s.type("y"); pass(800); s.type("yu"); s.type("")
        assertEquals(SearchMode.Empty, s.mode); pass(2000); assertEquals(SearchMode.Empty, s.mode); assertFalse(s.loading)
    }
}
