package codes.noa.arc.ui

import androidx.compose.runtime.Stable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import codes.noa.arc.ui.model.SearchData
import codes.noa.arc.ui.screens.SearchMode
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Job
import kotlinx.coroutines.delay
import kotlinx.coroutines.ensureActive
import kotlinx.coroutines.launch

/**
 * The Search tab. What is on screen ([mode], [data]) only changes when an answer is there: typing keeps the last results
 * up until the new ones arrive, a request that a newer letter replaced says nothing, and a failed one shows [error]
 * over what was there instead of an empty page.
 */
@Stable
class SearchState(private val scope: CoroutineScope, private val instant: suspend (String) -> SearchData, private val full: suspend (String) -> SearchData,
                  private val landing: suspend () -> SearchData) {
    var query by mutableStateOf("")
        private set
    var mode by mutableStateOf(SearchMode.Empty)
        private set
    /** The results on screen: instant rows or the full results. */
    var data by mutableStateOf(SearchData())
        private set
    var services by mutableStateOf<List<String>>(emptyList())
        private set
    var loading by mutableStateOf(false)
        private set
    var error by mutableStateOf<String?>(null)
        private set
    private var job: Job? = null
    private var again: () -> Unit = {}

    fun type(q: String) {
        if (q == query) return
        query = q
        if (q.isBlank()) { job?.cancel(); mode = SearchMode.Empty; data = SearchData(); loading = false; error = null; return }
        ask(SearchMode.Instant, TYPING_MS) { instant(q) }
    }

    /** The whole results of [q] (the keyboard's search key, a recent search). */
    fun submit(q: String) {
        if (q.isBlank()) return
        query = q
        ask(SearchMode.Full, 0) { full(q) }
    }

    fun retry() = again()

    /** What the empty page offers (Services). Asked again each time the tab opens; a failure leaves what is there. */
    fun open() { scope.launch { try { services = landing().services } catch (e: CancellationException) { throw e } catch (_: Exception) {} } }

    private fun ask(want: SearchMode, wait: Long, get: suspend () -> SearchData) {
        again = { ask(want, 0, get) }
        job?.cancel()
        job = scope.launch {
            delay(wait)
            loading = true
            try {
                val d = get()
                ensureActive()   // an answer that came after a newer letter is not this query's any more
                error = null; loading = false
                // The Core doesn't look for one letter, it answers with nothing at once: no reason to clear the screen.
                if (want == SearchMode.Instant && d.instant.isEmpty() && query.trim().length < 2) return@launch
                data = d; mode = want
            } catch (e: CancellationException) {
                throw e   // a newer letter's request took over, and [loading] with it
            } catch (e: Exception) {
                ensureActive()   // a cancelled call can surface as an I/O error
                error = e.message ?: "Something went wrong"; loading = false
            }
        }
    }

    companion object { const val TYPING_MS = 250L }
}
