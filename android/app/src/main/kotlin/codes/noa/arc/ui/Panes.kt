package codes.noa.arc.ui

import androidx.compose.animation.core.Animatable
import androidx.compose.animation.core.CubicBezierEasing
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
import androidx.compose.runtime.SideEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableStateListOf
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
import kotlinx.coroutines.coroutineScope
import kotlinx.coroutines.launch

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
private fun isWhole(r: Route) = r is Route.Muse || r == Route.Settings || r is Route.Licenses || r == Route.EditorialSources || r == Route.NameLanguages || r == Route.SmartDownloads ||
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

/** One page on screen: where it sits and how it is drawn right now. A change animates it from wherever it is, also from half way. */
private class PaneMotion(val route: Route, slot: Slot, scene: Scene) {
    var slot by mutableStateOf(slot)
    /** The scene [slot] is from; a page on its way out keeps its last one. */
    var scene by mutableStateOf(scene)
    var x = Animatable(0f); private set
    var alpha = Animatable(0f); private set
    var scale = Animatable(1f); private set
    /** The first look, before the page is composed. */
    fun start(l: Look) = apply { x = Animatable(l.x); alpha = Animatable(l.alpha); scale = Animatable(l.scale) }
}

private data class Look(val x: Float, val alpha: Float, val scale: Float)

/** How [p] looks once [to] is on screen: in its place, or gone to the side its place in the stack says (x in dp). */
private fun look(p: PaneMotion, to: Scene, width: Dp): Look {
    fun split(s: Scene) = s.panes.firstOrNull { it.slot == Slot.List }?.let { listWidth(it.route, width).value } ?: 0f
    to.pane(p.route)?.let { return Look(if (it.slot == Slot.Detail) split(to) else 0f, 1f, 1f) }
    val base = if (p.slot == Slot.Detail) split(p.scene) else 0f
    val shift = width.value / 10
    return when {
        to.stack.first() != p.scene.stack.first() -> Look(base, 0f, 0.96f)       // another tab: fade through
        to.stack.size == p.scene.stack.size -> Look(base, 0f, 1f)                // one page in place of another
        p.route in to.stack -> Look(base - shift, 0f, 1f)                        // covered by a page above it
        else -> Look(base + shift, 0f, 1f)                                       // closed, or not open yet
    }
}

/**
 * The pages of [stack]. Every page is one instance under its own key wherever it sits, so a fold, an unfold or a pick from
 * a list moves it without building it again: scroll, typed text and focus stay. A change is M3's shared axis X forward and
 * back and a fade-through between tabs; a predictive back moves the same values with the finger ([backProgress]), and
 * [settle] changes when such a gesture was given up.
 */
@Composable
fun PaneHost(stack: List<Route>, modifier: Modifier = Modifier, backProgress: () -> Float? = { null }, settle: Int = 0, onScene: (Scene) -> Unit = {}, content: @Composable (Route, Slot, Scene) -> Unit) {
    val saved = rememberSaveableStateHolder()
    val keptStates = remember { mutableSetOf<String>() }
    BoxWithConstraints(modifier.fillMaxSize().clipToBounds()) {
        val w = maxWidth
        val scene = remember(stack, w) { sceneOf(stack, w) }
        SideEffect { onScene(scene) }
        val panes = remember { mutableStateListOf<PaneMotion>().apply { scene.panes.forEach { add(PaneMotion(it.route, it.slot, scene).let { p -> p.start(look(p, scene, w)) }) } } }
        /** Builds the pages of [s] that are not there yet, looking as they do in [from]. */
        fun enter(s: Scene, from: Scene) {
            for (n in s.panes) if (panes.none { it.route == n.route }) {
                val m = PaneMotion(n.route, n.slot, s).let { it.start(look(it, from, w)) }
                // The page higher in the stack is drawn over the ones below it.
                val at = panes.indexOfFirst { it.scene.stack.lastIndexOf(it.route) > s.stack.lastIndexOf(n.route) }
                if (at < 0) panes += m else panes.add(at, m)
            }
        }
        val last = remember { arrayOf(stack, scene, w) }
        LaunchedEffect(scene, w, settle) {
            @Suppress("UNCHECKED_CAST") val oldStack = last[0] as List<Route>; val old = last[1] as Scene
            // Same stack, another width: a fold, not a page change. The pages are where they belong at once.
            val fold = oldStack == stack && last[2] != w
            last[0] = stack; last[1] = scene; last[2] = w
            enter(scene, if (fold) scene else old)
            for (p in panes) scene.pane(p.route)?.let { p.slot = it.slot; p.scene = scene }
            if (fold) for (p in panes) p.snap(look(p, scene, w))
            else coroutineScope { for (p in panes.toList()) launch { p.animate(look(p, scene, w)) } }
            // A back gesture that began meanwhile has brought its own page in; the gesture's end comes back here.
            if (backProgress() == null) panes.removeAll { scene.pane(it.route) == null }
            // Saved UI state goes with the pages that left the stack (tabs keep theirs).
            val live = scene.stack.map(::routeKey).toSet()
            keptStates += live
            keptStates.filter { it !in live && !it.startsWith("Root:") }.forEach { saved.removeState(it); keptStates -= it }
        }
        val now by rememberUpdatedState(scene)
        val before by rememberUpdatedState(if (stack.size > 1) sceneOf(stack.dropLast(1), w) else null)
        LaunchedEffect(w) {
            snapshotFlow(backProgress).collect { f ->
                val b = before ?: return@collect
                if (f == null) return@collect
                enter(b, now)
                for (p in panes) p.snap(between(look(p, now, w), look(p, b, w), f))
            }
        }
        for (p in panes) key(routeKey(p.route)) {
            val lw = p.scene.panes.firstOrNull { it.slot == Slot.List }?.let { listWidth(it.route, w) } ?: 0.dp
            val width = when (p.slot) { Slot.Full -> w; Slot.List -> lw; Slot.Detail -> w - lw }
            Box(Modifier.width(width).fillMaxHeight().graphicsLayer { translationX = p.x.value.dp.toPx(); alpha = p.alpha.value; scaleX = p.scale.value; scaleY = p.scale.value }) {
                saved.SaveableStateProvider(routeKey(p.route)) { content(p.route, p.slot, p.scene) }
                if (p.slot == Slot.Detail) VerticalDivider(color = MaterialTheme.colorScheme.outlineVariant.copy(alpha = 0.5f))
            }
        }
    }
}

private fun between(a: Look, b: Look, f: Float) = Look(a.x + (b.x - a.x) * f, a.alpha + (b.alpha - a.alpha) * f, a.scale + (b.scale - a.scale) * f)
private suspend fun PaneMotion.snap(l: Look) { x.snapTo(l.x); alpha.snapTo(l.alpha); scale.snapTo(l.scale) }
private suspend fun PaneMotion.animate(l: Look) = coroutineScope {
    launch { x.animateTo(l.x, tween(400, easing = EmphasizedDecelerate)) }
    launch { alpha.animateTo(l.alpha, if (l.alpha > 0f) tween(250, 50) else tween(150)) }
    launch { scale.animateTo(l.scale, tween(300, easing = EmphasizedDecelerate)) }
}
