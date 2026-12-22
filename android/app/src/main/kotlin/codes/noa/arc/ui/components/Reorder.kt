package codes.noa.arc.ui.components

import androidx.compose.foundation.gestures.detectDragGestures
import androidx.compose.foundation.gestures.scrollBy
import androidx.compose.foundation.lazy.LazyItemScope
import androidx.compose.foundation.lazy.LazyListState
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.Stable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.runtime.withFrameNanos
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.hapticfeedback.HapticFeedbackType
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalHapticFeedback
import androidx.compose.ui.unit.dp
import androidx.compose.ui.zIndex
import androidx.compose.material3.MaterialTheme

/** [this] with the item at [from] moved to [to]. */
fun <T> List<T>.moved(from: Int, to: Int): List<T> =
    if (from == to || from !in indices || to !in indices) this else toMutableList().apply { add(to, removeAt(from)) }

/**
 * Drag-to-reorder for a LazyColumn whose rows have a drag handle (ARC's settings lists, M3's list reordering):
 * the row follows the finger, the others make room with `animateItem()`, the order is handed over once on drop.
 * [keys] are the LazyColumn item keys of the movable rows, in order; [movable] limits where a row can go
 * (ARC: only among the enabled entries).
 */
@Stable
class ReorderState internal constructor(val list: LazyListState) {
    var keys by mutableStateOf<List<Any>>(emptyList()); internal set
    var dragging by mutableStateOf<Any?>(null); private set
    var offset by mutableFloatStateOf(0f); private set
    internal var movable: (Any) -> Boolean = { true }
    internal var onDrop: (List<Any>) -> Unit = {}
    private var startKeys: List<Any> = emptyList()

    internal fun start(key: Any) { startKeys = keys; dragging = key; offset = 0f }
    internal fun drag(dy: Float) { offset += dy; swapIfPassed() }
    internal fun end() {
        val changed = keys != startKeys
        dragging = null; offset = 0f
        if (changed) onDrop(keys)
    }
    internal fun cancel() { keys = startKeys; dragging = null; offset = 0f }

    /** Swaps the dragged row with the row its centre has moved onto. */
    internal fun swapIfPassed() {
        val key = dragging ?: return
        val info = list.layoutInfo.visibleItemsInfo
        val me = info.firstOrNull { it.key == key } ?: return
        val center = me.offset + offset + me.size / 2f
        val target = info.firstOrNull { it.key != key && it.key in keys && movable(it.key) && center > it.offset && center < it.offset + it.size } ?: return
        val from = keys.indexOf(key); val to = keys.indexOf(target.key)
        if (from < 0 || to < 0) return
        keys = keys.moved(from, to)
        offset -= (target.offset - me.offset).toFloat()
    }

    /** Pixels per frame to scroll while the dragged row is held near an edge of the list. */
    internal fun edgeSpeed(): Float {
        val key = dragging ?: return 0f
        val li = list.layoutInfo
        val me = li.visibleItemsInfo.firstOrNull { it.key == key } ?: return 0f
        val top = me.offset + offset; val bottom = top + me.size
        val zone = me.size.toFloat()
        return when {
            top < li.viewportStartOffset + zone -> -((li.viewportStartOffset + zone - top) / zone).coerceAtMost(1f) * 18f
            bottom > li.viewportEndOffset - zone -> ((bottom - (li.viewportEndOffset - zone)) / zone).coerceAtMost(1f) * 18f
            else -> 0f
        }
    }
}

@Composable
fun rememberReorderState(list: LazyListState, keys: List<Any>, movable: (Any) -> Boolean = { true }, onDrop: (List<Any>) -> Unit): ReorderState {
    val s = remember(list) { ReorderState(list) }
    // A new order from outside (the saved settings) replaces the local one, except while a row is held.
    if (s.dragging == null && s.keys != keys) s.keys = keys
    s.movable = movable; s.onDrop = onDrop
    // Scrolls while a row is held at an edge; runs only during a drag.
    LaunchedEffect(s.dragging) {
        if (s.dragging == null) return@LaunchedEffect
        while (true) {
            withFrameNanos { }
            val v = s.edgeSpeed()
            if (v != 0f) { val used = list.scrollBy(v); if (used != 0f) { s.drag(0f) } }
        }
    }
    return s
}

/** The dragged row lifts above the others and follows the finger; the rest glide into place. */
@Composable
fun LazyItemScope.reorderable(state: ReorderState, key: Any): Modifier {
    val held = state.dragging == key
    return if (held) Modifier.zIndex(1f).graphicsLayer { translationY = state.offset; shadowElevation = 8.dp.toPx(); scaleX = 1.02f; scaleY = 1.02f }
    else Modifier.animateItem(fadeInSpec = null, fadeOutSpec = null, placementSpec = MaterialTheme.motionScheme.fastSpatialSpec())
}

/** Put on the drag handle: long-press free, the drag starts on the handle itself (with a haptic tick on pick-up). */
@Composable
fun Modifier.reorderHandle(state: ReorderState, key: Any, enabled: Boolean = true): Modifier {
    if (!enabled) return this
    val haptic = LocalHapticFeedback.current
    return pointerInput(state, key) {
        detectDragGestures(
            onDragStart = { state.start(key); haptic.performHapticFeedback(HapticFeedbackType.GestureThresholdActivate) },
            onDragEnd = { state.end(); haptic.performHapticFeedback(HapticFeedbackType.GestureEnd) },
            onDragCancel = { state.cancel() },
        ) { change, amount -> change.consume(); state.drag(amount.y) }
    }
}
