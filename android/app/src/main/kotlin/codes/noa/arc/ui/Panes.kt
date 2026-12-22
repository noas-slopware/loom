package codes.noa.arc.ui

import androidx.compose.animation.core.CubicBezierEasing
import androidx.compose.animation.core.SeekableTransitionState
import androidx.compose.animation.core.animateDp
import androidx.compose.animation.core.animateFloat
import androidx.compose.animation.core.rememberTransition
import androidx.compose.animation.core.tween
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.width
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.VerticalDivider
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.saveable.rememberSaveableStateHolder
import androidx.compose.runtime.setValue
import androidx.compose.runtime.snapshotFlow
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clipToBounds
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.coerceIn
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.flow.collectLatest

/** Where a page sits: alone, or as one half of a list-detail pair. */
enum class Slot { Full, List, Detail }

data class Pane(val route: Route, val slot: Slot)

/** What is on screen for a back stack: one page, or a list with the page picked from it. [stack] is root first. */
data class Scene(val stack: List<Route>, val panes: List<Pane>) {
    fun pane(r: Route) = panes.firstOrNull { it.route == r }
    val paired get() = panes.size > 1
}

/** Room for a list and a detail side by side (the Fold8 main screen beside its rail, tablets). */
private val PAIR_MIN = 700.dp

/** Pages that lists open things from: they stay on the left while what was picked shows on the right. */
private fun isList(r: Route) = r == Route.Root(Tab.Search) || r == Route.Root(Tab.Library) || r is Route.Browser || r is Route.PlaylistFolder ||
    r == Route.Folders || r is Route.Folder || r == Route.Downloads

/** Pages with panes of their own, or that no list opened: always the whole width. */
private fun isWhole(r: Route) = r is Route.Muse || r == Route.Settings || r == Route.EditorialSources || r == Route.NameLanguages || r == Route.SmartDownloads ||
    r == Route.Tidal || r is Route.TidalList || r is Route.TidalSub

fun sceneOf(stack: List<Route>, width: Dp): Scene {
    if (width < PAIR_MIN) return Scene(stack, listOf(Pane(stack.last(), Slot.Full)))
    // My library beside nothing would be half a screen of nothing: its albums are there until something is picked.
    val s = if (stack.last() == Route.Root(Tab.Library)) stack + Route.Browser("album") else stack
    val top = s.last()
    val list = s.dropLast(1).lastOrNull { isList(it) || isWhole(it) }
    if (isWhole(top) || list == null || isWhole(list) || list == top) return Scene(s, listOf(Pane(top, Slot.Full)))
    return Scene(s, listOf(Pane(list, Slot.List), Pane(top, Slot.Detail)))
}

/** The list half's width: My library's few entries need little, results and browsers two fifths. */
fun listWidth(list: Route, width: Dp): Dp = if (list == Route.Root(Tab.Library)) 264.dp else (width * 0.4f).coerceIn(320.dp, 440.dp)

/** M3's emphasized decelerate easing (page enter). */
private val EmphasizedDecelerate = CubicBezierEasing(0.05f, 0.7f, 0.1f, 1f)

/** A page's key for its saved UI state (scroll positions come back with the page). */
fun routeKey(r: Route): String = "${r::class.simpleName}:${r.hashCode()}"

/**
 * The pages of [stack]. Every page is one instance under its own key wherever it sits, so a fold, an unfold or a pick from
 * a list moves it without building it again: scroll, typed text and focus stay. Changes run as one seekable transition
 * (M3 shared axis X forward and back, a fade-through between tabs) that [backProgress] drives during a predictive back;
 * [settle] changes when such a gesture was given up.
 */
@Composable
fun PaneHost(stack: List<Route>, modifier: Modifier = Modifier, backProgress: () -> Float? = { null }, settle: Int = 0, onScene: (Scene) -> Unit = {}, content: @Composable (Route, Slot, Scene) -> Unit) {
    val saved = rememberSaveableStateHolder()
    val keptStates = remember { mutableSetOf<String>() }
    BoxWithConstraints(modifier.fillMaxSize().clipToBounds()) {
        val w = maxWidth
        val scene = remember(stack, w >= PAIR_MIN) { sceneOf(stack, w) }
        val seek = remember { SeekableTransitionState(scene) }
        val before by rememberUpdatedState(if (stack.size > 1) sceneOf(stack.dropLast(1), w) else null)
        androidx.compose.runtime.SideEffect { onScene(scene) }
        val last = remember { arrayOf(stack, scene) }
        LaunchedEffect(scene, settle) {
            // A fold is not a page change (same stack, other scene): the panes are where they belong at once.
            if (last[0] == stack && last[1] != scene) seek.snapTo(scene) else seek.animateTo(scene)
            last[0] = stack; last[1] = scene
            // Saved UI state goes with the pages that left the stack (tabs keep theirs).
            val live = scene.stack.map(::routeKey).toSet()
            keptStates += live
            keptStates.filter { it !in live && !it.startsWith("Root:") }.forEach { saved.removeState(it); keptStates -= it }
        }
        LaunchedEffect(Unit) { snapshotFlow(backProgress).collectLatest { p -> val b = before; if (p != null && b != null) seek.seekTo(p, b) } }
        val t = rememberTransition(seek, label = "pages")
        val from = t.currentState; val to = t.targetState
        // A page a new change interrupted half way fades out from where it is instead of vanishing.
        val shown = remember { ShownPanes() }
        shown.update(from, to)
        // A gesture may still be given up: sizes only change once the page change is certain.
        val sizes = if (backProgress() != null) from else to
        for (p in shown.panes) key(routeKey(p.route)) {
            val r = p.route
            val slot = (sizes.pane(r) ?: to.pane(r) ?: from.pane(r))?.slot ?: p.slot
            val home = if (sizes.pane(r) != null) sizes else if (to.pane(r) != null) to else if (from.pane(r) != null) from else p.scene
            val lw = home.panes.firstOrNull { it.slot == Slot.List }?.let { listWidth(it.route, w) } ?: 0.dp
            fun rest(s: Scene): Dp {
                val here = s.pane(r)
                val split = s.panes.firstOrNull { it.slot == Slot.List }?.let { listWidth(it.route, w) } ?: 0.dp
                if (here != null) return if (here.slot == Slot.Detail) split else 0.dp
                val base = if (slot == Slot.Detail) lw else 0.dp
                return when {
                    s.stack.first() != home.stack.first() || s.stack.size == home.stack.size -> base
                    r in s.stack -> base - w / 10
                    else -> base + w / 10
                }
            }
            val x by t.animateDp({ tween(400, easing = EmphasizedDecelerate) }, label = "x") { rest(it) }
            val alpha by t.animateFloat({ if (targetState.pane(r) != null) tween(250, 50) else tween(150) }, label = "alpha") { if (it.pane(r) != null) 1f else 0f }
            val scale by t.animateFloat({ tween(300, easing = EmphasizedDecelerate) }, label = "scale") { s ->
                if (s.pane(r) == null && s.stack.first() != home.stack.first() && to.pane(r) != null) 0.96f else 1f }
            val width = when (slot) { Slot.Full -> w; Slot.List -> lw; Slot.Detail -> w - lw }
            Box(Modifier.width(width).fillMaxHeight().graphicsLayer { translationX = x.toPx(); this.alpha = alpha; scaleX = scale; scaleY = scale }) {
                saved.SaveableStateProvider(routeKey(r)) { content(r, slot, home) }
                if (slot == Slot.Detail) VerticalDivider(color = MaterialTheme.colorScheme.outlineVariant.copy(alpha = 0.5f))
            }
        }
    }
}

/** The pages to draw: those of both ends of a running change, and any that an interrupted one left half way. */
private class ShownPanes {
    class Shown(val route: Route, val slot: Slot, val scene: Scene)
    var panes: List<Shown> = emptyList()
        private set
    fun update(from: Scene, to: Scene) {
        fun Scene.shown() = panes.map { Shown(it.route, it.slot, this) }
        val all = to.shown() + from.shown() + if (from == to) emptyList() else panes
        // The page higher in the stack is drawn over the ones below it.
        panes = all.distinctBy { it.route }.sortedBy { p -> to.stack.lastIndexOf(p.route).takeIf { it >= 0 } ?: p.scene.stack.lastIndexOf(p.route) }
    }
}
