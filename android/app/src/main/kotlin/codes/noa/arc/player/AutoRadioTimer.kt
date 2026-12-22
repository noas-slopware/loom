package codes.noa.arc.player

import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Job
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch

/**
 * When auto radio starts (doc 13.1): ARC configures it while the queue's last item plays, loop is off and about 30 s
 * remain (`_manageNoSession`). One timer, armed from the known position and duration and re-armed by the player's
 * events (track start, play/pause, seek, duration known, queue tail or repeat changed, the switch); nothing polls.
 */
class AutoRadioTimer(private val scope: CoroutineScope, private val leadMs: Long = LEAD_MS, private val fire: () -> Unit) {
    /** What the decision needs; [enabled] = the Roon Radio switch is on and no radio session runs yet. */
    data class Facts(
        val index: Int, val queueSize: Int, val repeatOff: Boolean, val enabled: Boolean,
        val playing: Boolean, val positionMs: Long, val durationMs: Long,
    ) { val lastItem get() = index >= 0 && index + 1 >= queueSize }

    private var job: Job? = null
    val armed: Boolean get() = job?.isActive == true

    /** Cancels any pending timer and arms a new one when the facts call for it; fires at once inside the last 30 s. */
    fun update(f: Facts) {
        job?.cancel(); job = null
        if (!f.enabled || !f.repeatOff || !f.lastItem || !f.playing || f.durationMs <= 0) return
        val wait = (f.durationMs - leadMs - f.positionMs).coerceAtLeast(0)
        job = scope.launch { delay(wait); job = null; fire() }
    }

    fun cancel() { job?.cancel(); job = null }

    companion object { const val LEAD_MS = 30_000L }
}
