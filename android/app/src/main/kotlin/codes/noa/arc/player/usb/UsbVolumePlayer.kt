package codes.noa.arc.player.usb

import android.os.Handler
import android.os.Looper
import androidx.annotation.OptIn
import androidx.media3.common.DeviceInfo
import androidx.media3.common.ForwardingSimpleBasePlayer
import androidx.media3.common.Player
import androidx.media3.common.util.UnstableApi
import com.google.common.util.concurrent.Futures
import com.google.common.util.concurrent.ListenableFuture
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.cancel
import kotlinx.coroutines.flow.distinctUntilChanged
import kotlinx.coroutines.flow.map
import kotlinx.coroutines.launch
import kotlin.math.roundToInt

/**
 * The player the media session shows: while a DAC with a volume control plays, the session's device volume is the
 * DAC's (feature unit), so the volume keys and the system volume panel turn the DAC up and down, as ARC's
 * android-usb volume plugin does. Without one, everything is the wrapped player's.
 */
@OptIn(UnstableApi::class)
class UsbVolumePlayer(player: Player, private val usb: UsbDacManager) : ForwardingSimpleBasePlayer(player) {
    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.Main.immediate)
    private val main = Handler(Looper.getMainLooper())

    init {
        scope.launch {
            usb.state.map { (it.active?.volume == true) to it.volume }.distinctUntilChanged().collect { main.post { invalidateState() } }
        }
    }

    private fun steps(level: Float) = (level * STEPS).roundToInt()

    /**
     * The hub's restored queue before it is loaded (item, position, duration): the session shows that track paused while
     * the ExoPlayer is still empty, and a play from the session ([onWake]) loads it instead of preparing the empty player.
     */
    var dormant: () -> Triple<androidx.media3.common.MediaItem, Long, Long>? = { null }
    var onWake: () -> Unit = {}
    var onDormantSeek: (Long) -> Unit = {}

    /** The restored track changed (shown, moved, loaded): the session reads the state again. */
    fun dormantChanged() { main.post { invalidateState() } }

    private fun dormantNow() = dormant()?.takeIf { super.getState().playlist.isEmpty() }

    override fun getState(): State = withVolume(withDormant(super.getState()))

    private fun withDormant(s: State): State {
        val (item, pos, dur) = dormantNow() ?: return s
        val data = MediaItemData.Builder(item.mediaId).setMediaItem(item).setMediaMetadata(item.mediaMetadata)
            .setDurationUs(if (dur > 0) dur * 1000 else androidx.media3.common.C.TIME_UNSET).setIsSeekable(true).build()
        val cmds = s.availableCommands.buildUpon().addAll(Player.COMMAND_PLAY_PAUSE, Player.COMMAND_PREPARE, Player.COMMAND_GET_CURRENT_MEDIA_ITEM,
            Player.COMMAND_GET_METADATA, Player.COMMAND_GET_TIMELINE, Player.COMMAND_SEEK_IN_CURRENT_MEDIA_ITEM).build()
        return s.buildUpon().setPlaylist(listOf(data)).setCurrentMediaItemIndex(0).setContentPositionMs(pos)
            .setPlayWhenReady(false, Player.PLAY_WHEN_READY_CHANGE_REASON_USER_REQUEST).setPlaybackState(Player.STATE_IDLE).setAvailableCommands(cmds).build()
    }

    override fun handleSetPlayWhenReady(playWhenReady: Boolean): ListenableFuture<*> {
        if (playWhenReady && dormantNow() != null) { onWake(); return Futures.immediateVoidFuture() }
        return super.handleSetPlayWhenReady(playWhenReady)
    }

    /** A play from the session prepares first: the restored track is loaded by [onWake] instead. */
    override fun handlePrepare(): ListenableFuture<*> = if (dormantNow() != null) Futures.immediateVoidFuture() else super.handlePrepare()

    override fun handleSeek(mediaItemIndex: Int, positionMs: Long, seekCommand: Int): ListenableFuture<*> {
        if (dormantNow() != null) { onDormantSeek(positionMs.coerceAtLeast(0)); return Futures.immediateVoidFuture() }
        return super.handleSeek(mediaItemIndex, positionMs, seekCommand)
    }

    private fun withVolume(s: State): State {
        val st = usb.state.value
        if (st.active?.volume != true) return s
        val cmds = s.availableCommands.buildUpon()
            .addAll(Player.COMMAND_GET_DEVICE_VOLUME, Player.COMMAND_SET_DEVICE_VOLUME_WITH_FLAGS, Player.COMMAND_ADJUST_DEVICE_VOLUME_WITH_FLAGS)
            .build()
        return s.buildUpon()
            .setAvailableCommands(cmds)
            .setDeviceInfo(DeviceInfo.Builder(DeviceInfo.PLAYBACK_TYPE_REMOTE).setMinVolume(0).setMaxVolume(STEPS).build())
            .setDeviceVolume(steps(st.volume ?: VolumeTable.DEFAULT_LEVEL))
            .build()
    }

    private fun usbOr(set: () -> Unit, fallback: () -> ListenableFuture<*>): ListenableFuture<*> {
        if (usb.state.value.active?.volume != true) return fallback()
        set()
        return Futures.immediateVoidFuture()
    }

    override fun handleSetDeviceVolume(deviceVolume: Int, flags: Int) =
        usbOr({ usb.setVolume(deviceVolume.toFloat() / STEPS) }) { super.handleSetDeviceVolume(deviceVolume, flags) }

    override fun handleIncreaseDeviceVolume(flags: Int) =
        usbOr({ usb.setVolume((steps(usb.state.value.volume ?: VolumeTable.DEFAULT_LEVEL) + 1).toFloat() / STEPS) }) { super.handleIncreaseDeviceVolume(flags) }

    override fun handleDecreaseDeviceVolume(flags: Int) =
        usbOr({ usb.setVolume((steps(usb.state.value.volume ?: VolumeTable.DEFAULT_LEVEL) - 1).toFloat() / STEPS) }) { super.handleDecreaseDeviceVolume(flags) }

    /** Items a controller (Android Auto) sets go to the hub's queue instead of replacing the player's sources. */
    var onSetItems: ((List<androidx.media3.common.MediaItem>, Int, Long) -> Boolean)? = null

    override fun handleSetMediaItems(mediaItems: MutableList<androidx.media3.common.MediaItem>, startIndex: Int, startPositionMs: Long): ListenableFuture<*> {
        if (onSetItems?.invoke(mediaItems, startIndex, startPositionMs) == true) return Futures.immediateVoidFuture()
        return super.handleSetMediaItems(mediaItems, startIndex, startPositionMs)
    }

    /** Stops following the DAC state. Leaves the wrapped player alone: the hub owns it, not the session. */
    fun detach() = scope.cancel()

    companion object {
        /** Volume key steps over the DAC's range (linear in dB). */
        const val STEPS = 50
    }
}
