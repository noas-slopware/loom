package codes.noa.arc

import androidx.activity.ComponentActivity
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.requiredSize
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.LazyListState
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.material3.Text
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.test.assertIsFocused
import androidx.compose.ui.test.assertTextContains
import androidx.compose.ui.test.junit4.createAndroidComposeRule
import androidx.compose.ui.test.onNodeWithTag
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performTextInput
import androidx.compose.ui.unit.DpSize
import androidx.compose.ui.unit.dp
import codes.noa.arc.player.NowPlaying
import codes.noa.arc.ui.Actions
import codes.noa.arc.ui.ArcShell
import codes.noa.arc.ui.PaneHost
import codes.noa.arc.ui.Route
import codes.noa.arc.ui.Scene
import codes.noa.arc.ui.Slot
import codes.noa.arc.ui.Tab
import codes.noa.arc.ui.sceneOf
import codes.noa.arc.ui.theme.ArcTheme
import codes.noa.arc.ui.theme.ThemeMode
import kotlinx.coroutines.runBlocking
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

/** Folding and unfolding (the same activity, another width) and picking from a list: no page is built again. */
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [36], application = TestApp::class, qualifiers = "w1000dp-h800dp-160dpi")
class FoldTest {
    @get:Rule val compose = createAndroidComposeRule<ComponentActivity>()
    private val cover = DpSize(475.dp, 751.dp)
    private val main = DpSize(933.dp, 704.dp)
    private var size by mutableStateOf(cover)
    private val stack = mutableStateListOf<Route>(Route.Root(Tab.Search))
    private val lists = HashMap<Route, LazyListState>()
    private val built = HashMap<Route, Int>()
    private var scene: Scene? = null

    private fun show() = compose.setContent {
        ArcTheme(ThemeMode.Light) { Box(Modifier.requiredSize(size)) {
            ArcShell(Tab.Search, {}, NowPlaying(), Actions()) {
                PaneHost(stack.toList(), onScene = { scene = it }) { r, _, _ ->
                    remember { built[r] = (built[r] ?: 0) + 1 }
                    val list = rememberLazyListState(); lists[r] = list
                    LazyColumn(state = list) {
                        item { if (r is Route.Root) { var t by remember { mutableStateOf("") }; BasicTextField(t, { t = it }, Modifier.testTag("field")) } else Text("top") }
                        items(200) { Text("row $it") }
                    }
                }
            }
        } }
    }
    private fun scroll(r: Route, to: Int) { compose.runOnUiThread { runBlocking { lists.getValue(r).scrollToItem(to) } }; compose.waitForIdle() }

    @Test fun textAndFocusSurviveFolds() {
        show()
        compose.onNodeWithTag("field").performClick(); compose.onNodeWithTag("field").performTextInput("yui")
        for (s in listOf(main, cover)) { size = s; compose.waitForIdle(); compose.onNodeWithTag("field").assertIsFocused().assertTextContains("yui") }
        assertEquals(1, built[Route.Root(Tab.Search)])
    }

    @Test fun thePageAndItsPlaceSurviveFolds() {
        val a = Route.Album("a"); stack += a
        show(); scroll(a, 60)
        size = main; compose.waitForIdle()
        assertTrue(scene!!.paired); assertEquals(60, lists.getValue(a).firstVisibleItemIndex)
        scroll(Route.Root(Tab.Search), 40)
        size = cover; compose.waitForIdle()
        assertFalse(scene!!.paired); assertEquals(60, lists.getValue(a).firstVisibleItemIndex); assertEquals(1, built[a])
        stack.removeAt(1); compose.waitForIdle()
        assertEquals("the results are where they were", 40, lists.getValue(Route.Root(Tab.Search)).firstVisibleItemIndex)
    }

    @Test fun theResultsStayWhilePicksChange() {
        size = main; show()
        scroll(Route.Root(Tab.Search), 40)
        for (id in listOf("a", "b")) { stack += Route.Album(id); compose.waitForIdle() }
        repeat(2) { stack.removeAt(stack.lastIndex); compose.waitForIdle() }
        assertEquals(1, built[Route.Root(Tab.Search)]); assertEquals(40, lists.getValue(Route.Root(Tab.Search)).firstVisibleItemIndex)
    }

    /** A second page opened before the first one finished coming in. */
    @Test fun fastPicksEndOnTheLastOne() {
        size = main; show(); compose.waitForIdle()
        compose.mainClock.autoAdvance = false
        for (id in listOf("a", "b", "c")) { stack += Route.Album(id); compose.mainClock.advanceTimeBy(90) }
        compose.mainClock.autoAdvance = true; compose.waitForIdle()
        assertEquals(Route.Album("c"), scene!!.panes.last().route)
        assertEquals("only the pages on screen are kept built", 0, compose.onAllNodes(androidx.compose.ui.test.hasText("top")).fetchSemanticsNodes().size - 1)
    }

    @Test fun whatStandsBesideWhat() {
        val lib = Route.Root(Tab.Library); val albums = Route.Browser("album"); val x = Route.Album("x")
        fun s(vararg r: Route) = sceneOf(r.toList(), 853.dp).panes.map { it.route to it.slot }
        assertEquals(listOf(lib to Slot.List, albums to Slot.Detail), s(lib))
        assertEquals(listOf(lib to Slot.List, Route.Folders to Slot.Detail), s(lib, Route.Folders))
        assertEquals(listOf(albums to Slot.List, x to Slot.Detail), s(lib, albums, x))
        assertEquals(listOf(albums to Slot.List, Route.Artist("y") to Slot.Detail), s(lib, albums, x, Route.Artist("y")))
        assertEquals(listOf(x to Slot.Full), s(Route.Root(Tab.Home), x))
        assertEquals(listOf(Route.Root(Tab.Search) to Slot.Full), s(Route.Root(Tab.Search)))
        assertEquals(listOf(x to Slot.Full), s(Route.Root(Tab.Search), Route.Tidal, x))
        assertEquals(listOf(Route.Settings to Slot.Full), s(lib, albums, Route.Settings))
        assertEquals(listOf(x to Slot.Full), sceneOf(listOf(lib, albums, x), 475.dp).panes.map { it.route to it.slot })
    }
}
