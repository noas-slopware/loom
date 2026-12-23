package codes.noa.arc.ui.screens

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.DownloadDone
import androidx.compose.material.icons.rounded.GraphicEq
import androidx.compose.material.icons.rounded.MusicNote
import androidx.compose.material.icons.rounded.PhoneAndroid
import androidx.compose.material.icons.rounded.Usb
import androidx.compose.material.icons.automirrored.rounded.VolumeUp
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.Icon
import androidx.compose.material3.ListItem
import androidx.compose.material3.ListItemDefaults
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Slider
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import codes.noa.arc.player.NowPlaying
import codes.noa.arc.player.usb.UsbDacState
import kotlin.math.roundToInt

/** One stage of the path, as ARC's signal path sheet lists them. */
data class PathStage(val title: String, val detail: String, val icon: ImageVector, val lossless: Boolean)

/** Source, MUSE's real stages (19.7, what the sink runs) and the output (docs/arc-usb.md "Signal path"). */
fun signalPath(np: NowPlaying, usb: UsbDacState, muse: codes.noa.arc.player.muse.MusePlan? = null, direct: codes.noa.arc.player.direct.DirectState = codes.noa.arc.player.direct.DirectState()): List<PathStage> {
    val out = mutableListOf<PathStage>()
    // The Core's own account of the track; without one (a live station), what the decoder gets.
    if (np.sourcePath.isEmpty()) np.sourceFormat?.let { out += PathStage("Source", it, Icons.Rounded.MusicNote, true) }
    np.sourcePath.forEach { st ->
        val icon = when (st.type) { "source" -> Icons.Rounded.MusicNote; "downloaded" -> Icons.Rounded.DownloadDone; else -> Icons.Rounded.GraphicEq }
        out += PathStage(st.title, st.detail, icon, st.quality == "lossless")
    }
    val stages = muse?.stages.orEmpty()
    stages.forEach { st -> out += PathStage(st.title, st.detail, Icons.Rounded.GraphicEq, st.quality == "lossless") }
    val dac = usb.active
    val s = usb.stream
    when {
        dac != null && s != null -> {
            if (stages.isEmpty()) when {
                s.sourceFloat && s.sourceBits > 0 ->
                    out += PathStage("Bit depth", "Decoder float back to the source's ${s.sourceBits}bit samples, exact", Icons.Rounded.GraphicEq, true)
                s.sourceFloat -> out += PathStage("Bit depth", "Decoder float to ${s.bits}bit", Icons.Rounded.GraphicEq, false)
                s.bits != s.sourceBits -> out += PathStage("Bit depth", "${s.sourceBits}bit in ${s.bits}bit slots, samples unchanged", Icons.Rounded.GraphicEq, true)
            }
            val rate = if (s.rate % 1000 == 0) "${s.rate / 1000} kHz" else "%.1f kHz".format(java.util.Locale.ROOT, s.rate / 1000.0)
            out += PathStage("Output", "${dac.name} · ${dac.versionLabel} · $rate ${s.bits}bit${if (s.bitPerfect) " · Bit-perfect" else ""}", Icons.Rounded.Usb, s.bitPerfect)
        }
        direct.stream != null -> out += builtinStage(direct.stream)
        dac != null -> out += PathStage("Output", "This phone. ${dac.name} can't take this format as is.", Icons.Rounded.PhoneAndroid, false)
        else -> out += PathStage("Output", when {
            direct.active && np.current != null -> "This phone. The format can't go out as it is, so Android's mixer gets it."
            usb.enabled -> "This phone. No USB DAC is connected."
            else -> "This phone"
        }, Icons.Rounded.PhoneAndroid, false)
    }
    return out
}

/**
 * The built-in DAC with "Bit-perfect output" on. What Android does after the hand-over can't be read back for certain,
 * so this says what was sent and which rate Android reports, never "bit-perfect" (docs/arc-bitperfect.md).
 */
private fun builtinStage(s: codes.noa.arc.player.direct.DirectStream): PathStage {
    val depth = when { !s.float -> "${s.bits}bit"; s.sourceBits > 0 -> "${s.sourceBits}bit in float"; else -> "float" }
    val android = when (s.androidRate) {
        null -> ""
        s.rate -> ". Android's output runs at the same rate"
        else -> ". Android reports ${khz(s.androidRate)} for its output, so it may resample"
    }
    return PathStage("Output", "Built-in output · Sent ${if (s.unchanged) "unchanged " else ""}at source rate, ${khz(s.rate)} $depth$android.", Icons.Rounded.PhoneAndroid,
        s.unchanged && s.androidRate == s.rate)
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun SignalPathContent(np: NowPlaying, usb: UsbDacState, onVolume: (Float) -> Unit, muse: codes.noa.arc.player.muse.MusePlan? = null,
                      direct: codes.noa.arc.player.direct.DirectState = codes.noa.arc.player.direct.DirectState()) {
    Column(Modifier.fillMaxWidth().padding(bottom = 24.dp)) {
        Text(np.qualityLabel ?: "Signal path", Modifier.padding(start = 24.dp, end = 24.dp, top = 24.dp), style = MaterialTheme.typography.headlineSmall, fontWeight = FontWeight.SemiBold)
        Text("Click on any stage of the path to learn more", Modifier.padding(start = 24.dp, bottom = 8.dp), style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
        signalPath(np, usb, muse, direct).forEach { st ->
            ListItem(
                headlineContent = { Text(st.title) },
                supportingContent = { Text(st.detail) },
                leadingContent = { Icon(st.icon, null, tint = MaterialTheme.colorScheme.primary) },
                trailingContent = {
                    Box(Modifier.size(10.dp).background(if (st.lossless) MaterialTheme.colorScheme.primary else MaterialTheme.colorScheme.outlineVariant, CircleShape))
                },
                colors = ListItemDefaults.colors(containerColor = MaterialTheme.colorScheme.surfaceContainerLow),
            )
        }
        val dac = usb.active
        if (dac != null && dac.volume) {
            var level by remember(usb.volume) { mutableFloatStateOf(usb.volume ?: 0.6f) }
            val db = dac.volMin + level * (dac.volMax - dac.volMin)
            Row(Modifier.fillMaxWidth().padding(horizontal = 24.dp, vertical = 8.dp), verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(16.dp)) {
                Icon(Icons.AutoMirrored.Rounded.VolumeUp, "DAC volume", tint = MaterialTheme.colorScheme.primary)
                Slider(value = level, onValueChange = { level = it }, onValueChangeFinished = { onVolume(level) }, modifier = Modifier.weight(1f))
                Text("${(db / 256f).roundToInt()} dB", style = MaterialTheme.typography.labelLarge)
            }
        }
    }
}
