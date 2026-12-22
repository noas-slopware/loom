package codes.noa.arc.player.direct

import android.media.AudioDeviceInfo
import android.media.AudioManager
import android.media.AudioTrack
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update

/** The "Bit-perfect output" switch as the app shows it. */
data class DirectState(val enabled: Boolean = false, /** Media plays on the built-in DAC. */ val builtin: Boolean = true, val stream: DirectStream? = null) {
    /** MUSE stays out of the way. */
    val active: Boolean get() = enabled && builtin
}

/** The switch, and whether media goes to the built-in DAC (docs/arc-bitperfect.md). */
class BuiltinOutput : DirectHost {
    private val _state = MutableStateFlow(DirectState())
    val state: StateFlow<DirectState> = _state.asStateFlow()

    fun setEnabled(on: Boolean) = _state.update { it.copy(enabled = on) }
    fun setRoute(androidType: Int) = _state.update { it.copy(builtin = isBuiltin(androidType)) }

    override fun allowed() = _state.value.active
    override fun report(s: DirectStream?) = _state.update { it.copy(stream = s) }
    override fun androidRate(): Int? = AudioTrack.getNativeOutputSampleRate(AudioManager.STREAM_MUSIC).takeIf { it > 0 }

    companion object {
        /** The DAC in the device: its speaker, headphone jack and line or digital outputs. Everything else (Bluetooth, USB, HDMI, a car, a cast) isn't it. */
        fun isBuiltin(androidType: Int) = androidType in setOf(AudioDeviceInfo.TYPE_BUILTIN_EARPIECE, AudioDeviceInfo.TYPE_BUILTIN_SPEAKER,
            AudioDeviceInfo.TYPE_BUILTIN_SPEAKER_SAFE, AudioDeviceInfo.TYPE_WIRED_HEADSET, AudioDeviceInfo.TYPE_WIRED_HEADPHONES,
            AudioDeviceInfo.TYPE_LINE_ANALOG, AudioDeviceInfo.TYPE_LINE_DIGITAL, AudioDeviceInfo.TYPE_AUX_LINE)
    }
}
