package codes.noa.arc.player.muse

import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.net.Uri
import androidx.core.content.ContextCompat
import java.util.concurrent.Executors

/**
 * Whether Android Auto is connected, read the way androidx.car.app's `CarConnection` (and ARC's `AutoConnectionDetector`)
 * reads it: one query of the `androidx.car.app.connection` provider's `CarConnectionState` (0 not connected, 1 native,
 * 2 projection) and then the host's `CAR_CONNECTION_UPDATED` broadcasts. No provider (no Android Auto installed) =
 * not connected. Event driven: nothing runs between changes.
 */
class CarConnectionWatcher(private val ctx: Context, private val onChange: (Boolean) -> Unit) {
    fun start() {
        ContextCompat.registerReceiver(ctx, object : BroadcastReceiver() {
            override fun onReceive(c: Context?, i: Intent?) {
                if (i?.action == ACTION) onChange(i.getIntExtra(STATE, 0) != 0)
            }
        }, IntentFilter(ACTION), ContextCompat.RECEIVER_EXPORTED)
        // The first state comes from the provider, off the main thread (a provider query may block).
        val pool = Executors.newSingleThreadExecutor()
        pool.execute {
            val connected = runCatching {
                ctx.contentResolver.query(URI, arrayOf(STATE), null, null, null)?.use { c ->
                    val col = c.getColumnIndex(STATE)
                    col >= 0 && c.moveToNext() && c.getInt(col) != 0
                } ?: false
            }.getOrDefault(false)
            ContextCompat.getMainExecutor(ctx).execute { onChange(connected) }
            pool.shutdown()
        }
    }

    companion object {
        const val ACTION = "androidx.car.app.connection.action.CAR_CONNECTION_UPDATED"
        const val STATE = "CarConnectionState"
        val URI: Uri = Uri.Builder().scheme("content").authority("androidx.car.app.connection").build()
    }
}
