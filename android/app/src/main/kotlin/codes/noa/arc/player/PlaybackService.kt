package codes.noa.arc.player

import androidx.annotation.OptIn
import androidx.media3.common.MediaItem
import androidx.media3.common.util.UnstableApi
import androidx.media3.session.LibraryResult
import androidx.media3.session.MediaLibraryService
import androidx.media3.session.MediaSession
import androidx.media3.session.SessionError
import codes.noa.arc.ArcApp
import codes.noa.arc.player.usb.UsbVolumePlayer
import com.google.common.collect.ImmutableList
import com.google.common.util.concurrent.Futures
import com.google.common.util.concurrent.ListenableFuture
import com.google.common.util.concurrent.SettableFuture
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.cancel
import kotlinx.coroutines.launch

/**
 * Media3 library session around the hub's ExoPlayer: notification, lock screen, Bluetooth and headset controls, and
 * Android Auto's browse tree and search (docs/arc-protocol.md 21.3, [AutoLibrary]).
 */
@OptIn(UnstableApi::class)
class PlaybackService : MediaLibraryService() {
    private var session: MediaLibrarySession? = null
    private var volume: UsbVolumePlayer? = null
    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.Main.immediate)
    private lateinit var library: AutoLibrary

    override fun onCreate() {
        super.onCreate()
        val g = (application as ArcApp).graph
        library = AutoLibrary(g.repo, { g.downloads.store }, { g.currentSettingsValue() })
        // The DAC's hardware volume rides on the session's device volume while the USB driver plays (docs/arc-usb.md).
        val p = UsbVolumePlayer(g.player.player, g.usb).also { volume = it }
        // The restored queue shows before it is loaded (paused at its track), and a play here loads it.
        p.dormant = { g.player.dormantItem() }
        p.onWake = { g.player.wake() }
        p.onDormantSeek = { g.player.seekTo(it) }
        g.player.onDormantChanged = { p.dormantChanged() }
        // The paused, not yet loaded restored track has its notification too (an idle player has none by default).
        setShowNotificationForIdlePlayer(SHOW_NOTIFICATION_FOR_IDLE_PLAYER_ALWAYS)
        // Loom ARC's own glyph in the status bar and the notification, not Media3's generic note.
        setMediaNotificationProvider(androidx.media3.session.DefaultMediaNotificationProvider.Builder(this).build()
            .apply { setSmallIcon(codes.noa.arc.R.drawable.ic_notification) })
        // Items Android Auto plays become the hub's queue (resolved in onSetMediaItems, carrying their tracks).
        p.onSetItems = { items, start, pos ->
            val tracks = items.mapNotNull { AutoLibrary.trackOf(it) }
            if (tracks.isEmpty()) false else { g.player.play(tracks, start.coerceAtLeast(0), pos.coerceAtLeast(0)); true }
        }
        // A tap on the notification or the lock screen player opens Loom.
        val open = android.app.PendingIntent.getActivity(this, 0,
            android.content.Intent(this, codes.noa.arc.MainActivity::class.java).addFlags(android.content.Intent.FLAG_ACTIVITY_SINGLE_TOP),
            android.app.PendingIntent.FLAG_IMMUTABLE or android.app.PendingIntent.FLAG_UPDATE_CURRENT)
        session = MediaLibrarySession.Builder(this, p, Callback()).setSessionActivity(open).build()
    }

    private fun <T : Any> async(block: suspend () -> LibraryResult<T>): ListenableFuture<LibraryResult<T>> {
        val f = SettableFuture.create<LibraryResult<T>>()
        scope.launch {
            val r: LibraryResult<T> = try { block() } catch (e: AutoLibrary.Notice) { LibraryResult.ofError<T>(SessionError(SessionError.ERROR_NOT_SUPPORTED, e.message ?: e.code)) }
                catch (e: Exception) { LibraryResult.ofError<T>(SessionError(SessionError.ERROR_IO, e.message ?: "browseFailed")) }
            f.set(r)
        }
        return f
    }

    private inner class Callback : MediaLibrarySession.Callback {
        private val searches = HashMap<String, List<MediaItem>>()

        override fun onGetLibraryRoot(session: MediaLibrarySession, browser: MediaSession.ControllerInfo, params: LibraryParams?) =
            Futures.immediateFuture(LibraryResult.ofItem(library.root(), params))

        override fun onGetChildren(session: MediaLibrarySession, browser: MediaSession.ControllerInfo, parentId: String, page: Int, pageSize: Int,
                                   params: LibraryParams?) = async {
            val all = library.children(parentId)
            LibraryResult.ofItemList(ImmutableList.copyOf(all.drop(page * pageSize).take(pageSize)), params)
        }

        override fun onGetItem(session: MediaLibrarySession, browser: MediaSession.ControllerInfo, mediaId: String) =
            Futures.immediateFuture(LibraryResult.ofItem(AutoLibrary.node(mediaId, mediaId), null))

        override fun onSearch(session: MediaLibrarySession, browser: MediaSession.ControllerInfo, query: String, params: LibraryParams?) = async {
            val r = runCatching { library.search(query) }.getOrElse { if (it is AutoLibrary.Notice) emptyList() else throw it }
            searches[query] = r
            session.notifySearchResultChanged(browser, query, r.size, params)
            LibraryResult.ofVoid()
        }

        override fun onGetSearchResult(session: MediaLibrarySession, browser: MediaSession.ControllerInfo, query: String, page: Int, pageSize: Int,
                                       params: LibraryParams?) = async {
            val r = searches[query] ?: library.search(query)
            LibraryResult.ofItemList(ImmutableList.copyOf(r.drop(page * pageSize).take(pageSize)), params)
        }

        /** A played node: its tracks in context (play from here, play now, Continue Listening), handed to the hub. */
        override fun onSetMediaItems(mediaSession: MediaSession, controller: MediaSession.ControllerInfo, mediaItems: MutableList<MediaItem>, startIndex: Int,
                                     startPositionMs: Long): ListenableFuture<MediaSession.MediaItemsWithStartPosition> {
            val f = SettableFuture.create<MediaSession.MediaItemsWithStartPosition>()
            scope.launch {
                // Voice "play X" (requestMetadata.searchQuery): the first playable search result; unspecific: the downloads.
                val voice = mediaItems.firstOrNull()?.requestMetadata?.searchQuery
                val id = if (voice != null) {
                    if (voice.isBlank()) library.children("roon://downloads").firstOrNull()?.mediaId
                    else runCatching { library.search(voice) }.getOrNull()?.firstOrNull { it.mediaMetadata.isPlayable == true }?.mediaId
                } else mediaItems.getOrNull(startIndex.coerceAtLeast(0))?.mediaId ?: mediaItems.firstOrNull()?.mediaId
                val (tracks, idx) = runCatching { id?.let { library.resolvePlay(it) } }.getOrNull() ?: (emptyList<codes.noa.arc.ui.model.TrackItem>() to 0)
                if (tracks.isEmpty()) { f.set(MediaSession.MediaItemsWithStartPosition(mediaItems, startIndex, startPositionMs)); return@launch }
                val items = tracks.map { t -> library.leafFor(t) }
                f.set(MediaSession.MediaItemsWithStartPosition(items, idx, if (idx == startIndex) startPositionMs else 0))
            }
            return f
        }
    }

    override fun onGetSession(controllerInfo: MediaSession.ControllerInfo): MediaLibrarySession? = session

    override fun onTaskRemoved(rootIntent: android.content.Intent?) {
        (application as ArcApp).graph.player.saveNow()
        val p = session?.player
        if (p == null || !p.playWhenReady || p.mediaItemCount == 0) stopSelf()
    }

    override fun onDestroy() {
        (application as ArcApp).graph.player.onDormantChanged = {}
        session?.release(); session = null
        volume?.detach(); volume = null
        scope.cancel()
        super.onDestroy()
    }
}
