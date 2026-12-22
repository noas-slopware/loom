package codes.noa.arc.ui.screens

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.aspectRatio
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.LazyRow
import androidx.compose.foundation.lazy.grid.GridCells
import androidx.compose.foundation.lazy.grid.GridItemSpan
import androidx.compose.foundation.lazy.grid.LazyVerticalGrid
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.rounded.ArrowBack
import androidx.compose.material.icons.rounded.Add
import androidx.compose.material.icons.rounded.ArrowDropDown
import androidx.compose.material.icons.rounded.Bluetooth
import androidx.compose.material.icons.rounded.Cable
import androidx.compose.material.icons.rounded.AirportShuttle
import androidx.compose.material.icons.rounded.Cast
import androidx.compose.material.icons.rounded.Close
import androidx.compose.material.icons.rounded.DirectionsCar
import androidx.compose.material.icons.rounded.DragHandle
import androidx.compose.material.icons.rounded.Earbuds
import androidx.compose.material.icons.rounded.Headphones
import androidx.compose.material.icons.rounded.Laptop
import androidx.compose.material.icons.rounded.MoreHoriz
import androidx.compose.material.icons.rounded.Search
import androidx.compose.material.icons.rounded.Settings
import androidx.compose.material.icons.rounded.SettingsInputHdmi
import androidx.compose.material.icons.rounded.Smartphone
import androidx.compose.material.icons.rounded.Speaker
import androidx.compose.material.icons.rounded.SpeakerGroup
import androidx.compose.material.icons.rounded.Tablet
import androidx.compose.material.icons.rounded.Tune
import androidx.compose.material.icons.rounded.Usb
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.FilterChip
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.ListItem
import androidx.compose.material3.ListItemDefaults
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Slider
import androidx.compose.material3.Surface
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import codes.noa.arc.player.muse.MusePlanner
import codes.noa.arc.player.muse.MuseUi
import codes.noa.arc.proto.DeviceSettings
import codes.noa.arc.proto.DspPreset
import codes.noa.arc.proto.DspSettings
import codes.noa.arc.proto.EqBand
import codes.noa.arc.proto.HeadphoneEqSettings
import codes.noa.arc.proto.OPRA_DEFAULT_BASE
import codes.noa.arc.proto.Opra
import codes.noa.arc.proto.OpraDatabase
import codes.noa.arc.proto.OpraObject
import codes.noa.arc.proto.ParametricEqSettings
import codes.noa.arc.ui.components.Adaptive
import codes.noa.arc.ui.components.Artwork
import java.util.Locale
import kotlin.math.PI
import kotlin.math.cos
import kotlin.math.log10
import kotlin.math.pow
import kotlin.math.sin
import kotlin.math.sqrt

/** What the DSP tab and its pages do (MuseEngine behind them; no-ops in screenshots). */
data class MuseActions(
    val edit: ((DspSettings) -> DspSettings) -> Unit = {},
    val select: (String) -> Unit = {},
    val create: (String, String) -> Unit = { _, _ -> },
    val rename: (String, String, String) -> Unit = { _, _, _ -> },
    val remove: (String) -> Unit = {},
    val reorder: (List<String>) -> Unit = {},
    val saveEq: (String) -> Unit = {},
    val applyEq: (String) -> Unit = {},
    val removeEq: (String) -> Unit = {},
    val open: (String) -> Unit = {},
    val openPresets: () -> Unit = {},
    val close: () -> Unit = {},
    val setDevice: (DeviceSettings) -> Unit = {},
    val loadOpra: suspend () -> OpraDatabase? = { null },
    val opraBase: String = OPRA_DEFAULT_BASE,
)

/** The MUSE pages (arc-ux.md round 2 "MUSE sub-screens"), by key. */
val MUSE_PAGES = listOf("eq" to "Equalizer", "hpeq" to "Headphone EQ", "crossfeed" to "Crossfeed", "leveling" to "Volume leveling", "balance" to "Balance",
    "src" to "Sample rate conversion", "dsd" to "DSD", "headroom" to "Headroom management")

/**
 * A preset's round icon by its `DSPPresetIcon` (19.4), one glyph per ARC asset (the `_icon.svg` files of `image_icons/vector`):
 * headphones, earbuds, speaker / speaker2, car / car2, usb_dac (a dongle), usb (a stick), bluetooth, phone ...
 */
fun presetIcon(icon: String): ImageVector = when (icon) {
    "headphones" -> Icons.Rounded.Headphones; "earbuds" -> Icons.Rounded.Earbuds; "speaker" -> Icons.Rounded.Speaker; "smartSpeaker" -> Icons.Rounded.SpeakerGroup
    "car1" -> Icons.Rounded.DirectionsCar; "car2" -> Icons.Rounded.AirportShuttle
    "usbDAC" -> Icons.Rounded.Cable; "usbDrive" -> Icons.Rounded.Usb; "genericBluetooth" -> Icons.Rounded.Bluetooth
    "tablet" -> Icons.Rounded.Tablet; "chromecast", "airplay" -> Icons.Rounded.Cast; "hdmi" -> Icons.Rounded.SettingsInputHdmi; "phone" -> Icons.Rounded.Smartphone
    else -> Icons.Rounded.Laptop
}

private val Serif = FontFamily.Serif
private fun db(v: Double) = String.format(Locale.ROOT, "%s%.1fdB", if (v > 0) "+" else "", v).replace(".0dB", "dB")
private fun freqLabel(f: Int) = if (f >= 1000) (if (f % 1000 == 0) "${f / 1000}k" else String.format(Locale.ROOT, "%.1fk", f / 1000.0)) + "Hz" else "${f}Hz"

/** One-line summaries the tiles show ("700 Hz · +6dB", "Auto", "L: 0dB · R: 0dB"). */
fun museSummary(key: String, s: DspSettings): String {
    val d = s.withDefaults()
    return when (key) {
        "eq" -> d.peq!!.bands!!.count { it.enabled != false }.let { "$it bands" }
        "hpeq" -> d.hpeq!!.productName ?: "Not selected"
        "crossfeed" -> "${(d.crossfeed!!.frequency ?: 700.0).toInt()} Hz · ${db(d.crossfeed!!.feedLevelDb ?: 6.0)}"
        "leveling" -> (d.leveling!!.mode ?: "auto").replaceFirstChar { it.uppercase() }
        "balance" -> "L: ${db(d.balance!!.left)} · R: ${db(d.balance!!.right)}" + if (d.balance!!.mono == true) " · Mono" else ""
        "src" -> SRC_MODES.firstOrNull { it.first == d.src!!.mode }?.second ?: ""
        "dsd" -> DSD_FILTERS.firstOrNull { it.first == d.dsd!!.filter }?.second ?: ""
        "headroom" -> if (d.headroom!!.mode == "manual") "Manual" else if (d.headroom!!.mode == "off") "Off" else "Automatic"
        else -> ""
    }
}

private fun enabledOf(key: String, s: DspSettings): Boolean? {
    val d = s.withDefaults()
    return when (key) {
        "eq" -> d.peq!!.enabled; "hpeq" -> d.hpeq!!.enabled; "crossfeed" -> d.crossfeed!!.enabled; "leveling" -> d.leveling!!.enabled; "balance" -> d.balance!!.enabled
        else -> null
    }
}

private fun setEnabled(key: String, on: Boolean): (DspSettings) -> DspSettings = { s ->
    when (key) {
        "eq" -> s.copy(peq = s.peq!!.copy(enabled = on)); "hpeq" -> s.copy(hpeq = s.hpeq!!.copy(enabled = on))
        "crossfeed" -> s.copy(crossfeed = s.crossfeed!!.copy(enabled = on)); "leveling" -> s.copy(leveling = s.leveling!!.copy(enabled = on))
        "balance" -> s.copy(balance = s.balance!!.copy(enabled = on)); else -> s
    }
}

val SRC_MODES = listOf("for_compatibility_only" to "For Compatibility Only", "max_pcm_rate" to "Max PCM Rate", "max_pcm_rate_power_of_2" to "Max PCM Rate (Power of 2)", "fixed_rate" to "Fixed rate")
val SRC_FILTERS = listOf("minimum_phase_precise" to "Precise, Minimum Phase (default)", "linear_phase_precise" to "Precise, Linear Phase",
    "minimum_phase_smooth" to "Smooth, Minimum Phase", "linear_phase_smooth" to "Smooth, Linear Phase")
val DSD_FILTERS = listOf("lowpass_30KHz" to "Recommended (30kHz Low Pass Filter)", "lowpass_24KHz" to "Conservative (24kHz Low Pass Filter)",
    "lowpass_50KHz" to "Permissive (50kHz Low Pass Filter)", "unfiltered" to "Unfiltered (Use with caution)")
val DSD_MODULATORS = listOf("5th_order_clans" to "5th order (CLANS) (default)", "7th_order_clans" to "7th order (CLANS)", "5th_order" to "5th order", "7th_order" to "7th order")
val BAND_TYPES = listOf("peak_dip" to "Peak / Dip", "low_shelf" to "Low shelf", "high_shelf" to "High shelf", "low_pass" to "Low pass", "high_pass" to "High pass",
    "band_pass" to "Band pass", "band_stop" to "Band stop")

// ---- the curve (ARC's UI draws it with the RBJ cookbook at 44.1 kHz, models/iir_filter.dart, 19.3.2) ----

/** dB of the bands plus preamp at [f], at 44.1 kHz as ARC's graph computes it (the engine uses the stream's rate). */
fun eqCurveDb(p: ParametricEqSettings, f: Double, fs: Double = 44100.0): Double {
    var mag = 1.0
    for (b in p.withDefaults().bands!!) {
        if (b.enabled == false) continue
        val fc = b.frequency.toDouble().coerceIn(1.0, fs * 0.49)
        val q = maxOf(0.01, b.q ?: 1.0)
        val a = 10.0.pow((b.gainDb ?: 0.0) / 40.0); val w0 = 2 * PI * fc / fs; val cw = cos(w0); val sw = sin(w0); val al = sw / (2 * q); val sa = sqrt(a)
        val secs: List<DoubleArray> = when (b.type) {
            "peak_dip" -> listOf(doubleArrayOf(1 + al * a, -2 * cw, 1 - al * a, 1 + al / a, -2 * cw, 1 - al / a))
            "low_shelf" -> listOf(doubleArrayOf(a * ((a + 1) - (a - 1) * cw + 2 * sa * al), 2 * a * ((a - 1) - (a + 1) * cw), a * ((a + 1) - (a - 1) * cw - 2 * sa * al),
                (a + 1) + (a - 1) * cw + 2 * sa * al, -2 * ((a - 1) + (a + 1) * cw), (a + 1) + (a - 1) * cw - 2 * sa * al))
            "high_shelf" -> listOf(doubleArrayOf(a * ((a + 1) + (a - 1) * cw + 2 * sa * al), -2 * a * ((a - 1) + (a + 1) * cw), a * ((a + 1) + (a - 1) * cw - 2 * sa * al),
                (a + 1) - (a - 1) * cw + 2 * sa * al, 2 * ((a - 1) - (a + 1) * cw), (a + 1) - (a - 1) * cw - 2 * sa * al))
            "band_pass" -> listOf(doubleArrayOf(al, 0.0, -al, 1 + al, -2 * cw, 1 - al))
            "band_stop" -> listOf(doubleArrayOf(1.0, -2 * cw, 1.0, 1 + al, -2 * cw, 1 - al))
            "low_pass", "high_pass" -> {
                val n = ((b.slope ?: 6) / 6.0).let { Math.round(it).toInt() }.coerceIn(1, 6)
                val hp = b.type == "high_pass"
                (1..n / 2).map { k ->
                    val th = if (n % 2 == 1) PI * k / n else PI * (2 * k - 1) / (2.0 * n)
                    val qq = 1.0 / (2.0 * cos(th)); val aa = sw / (2 * qq)
                    if (hp) doubleArrayOf((1 + cw) / 2, -(1 + cw), (1 + cw) / 2, 1 + aa, -2 * cw, 1 - aa) else doubleArrayOf((1 - cw) / 2, 1 - cw, (1 - cw) / 2, 1 + aa, -2 * cw, 1 - aa)
                } + if (n % 2 == 1) { val k = kotlin.math.tan(PI * fc / fs)
                    listOf(if (hp) doubleArrayOf(1.0, -1.0, 0.0, 1 + k, k - 1, 0.0) else doubleArrayOf(k, k, 0.0, 1 + k, k - 1, 0.0)) } else emptyList()
            }
            else -> emptyList()
        }
        val w = 2 * PI * f / fs
        for (c in secs) {
            val br = c[0] + c[1] * cos(w) + c[2] * cos(2 * w); val bi = -(c[1] * sin(w) + c[2] * sin(2 * w))
            val ar = c[3] + c[4] * cos(w) + c[5] * cos(2 * w); val ai = -(c[4] * sin(w) + c[5] * sin(2 * w))
            mag *= sqrt((br * br + bi * bi) / (ar * ar + ai * ai))
        }
    }
    return 20 * log10(mag) + (p.gainDb ?: 0.0)
}

/** ARC's EQ graph: -24..+24 dB over 20 Hz..16 kHz (log), grid, the curve and the band handles. */
@Composable
fun EqGraph(p: ParametricEqSettings?, modifier: Modifier = Modifier, selected: Int = -1) {
    val line = MaterialTheme.colorScheme.primary
    val grid = MaterialTheme.colorScheme.outlineVariant
    val handle = MaterialTheme.colorScheme.tertiary
    val fill = MaterialTheme.colorScheme.primary.copy(alpha = 0.12f)
    Column(modifier) {
        Row {
            Column(Modifier.height(180.dp).width(28.dp), verticalArrangement = Arrangement.SpaceBetween) {
                listOf("+24", "+12", "0", "-12", "-24").forEach { Text(it, style = MaterialTheme.typography.labelSmall, color = MaterialTheme.colorScheme.onSurfaceVariant) }
            }
            Canvas(Modifier.weight(1f).height(180.dp)) {
                val fx = { f: Double -> (log10(f / 20.0) / log10(16000.0 / 20.0)).toFloat() * size.width }
                val y = { d: Double -> ((24 - d.coerceIn(-24.0, 24.0)) / 48.0).toFloat() * size.height }
                for (d in listOf(-24.0, -12.0, 0.0, 12.0, 24.0)) drawLine(grid, Offset(0f, y(d)), Offset(size.width, y(d)), strokeWidth = if (d == 0.0) 2f else 1f)
                for (f in listOf(32.0, 64.0, 125.0, 250.0, 500.0, 1000.0, 2000.0, 4000.0, 8000.0)) drawLine(grid, Offset(fx(f), 0f), Offset(fx(f), size.height), strokeWidth = 1f)
                if (p != null) {
                    val path = Path(); val area = Path()
                    val n = 160
                    for (i in 0..n) {
                        val f = 20.0 * (16000.0 / 20.0).pow(i / n.toDouble())
                        val pt = Offset(fx(f), y(eqCurveDb(p, f)))
                        if (i == 0) { path.moveTo(pt.x, pt.y); area.moveTo(pt.x, y(0.0)); area.lineTo(pt.x, pt.y) } else { path.lineTo(pt.x, pt.y); area.lineTo(pt.x, pt.y) }
                    }
                    area.lineTo(size.width, y(0.0)); area.close()
                    drawPath(area, fill)
                    drawPath(path, line, style = Stroke(width = 4f))
                    p.withDefaults().bands!!.forEachIndexed { i, b ->
                        if (b.enabled == false) return@forEachIndexed
                        val c = Offset(fx(b.frequency.toDouble().coerceIn(20.0, 16000.0)), y(eqCurveDb(p, b.frequency.toDouble())))
                        drawCircle(if (i == selected) line else handle, radius = if (i == selected) 14f else 10f, center = c)
                    }
                }
            }
        }
        Row(Modifier.padding(start = 28.dp).fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween) {
            listOf("20", "64", "250", "1K", "4K", "16K").forEach { Text(it, style = MaterialTheme.typography.labelSmall, color = MaterialTheme.colorScheme.onSurfaceVariant) }
        }
    }
}

// ---- the DSP tab ----

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun MuseScreen(ui: MuseUi = MuseUi(), a: MuseActions = MuseActions(), bitPerfect: Boolean = false) {
    val s = ui.preset?.dspSettings?.withDefaults() ?: DspSettings.DEFAULT
    var device by remember { mutableStateOf(false) }
    Adaptive { w ->
        LazyVerticalGrid(GridCells.Adaptive(if (w.twoPane) 220.dp else 160.dp), Modifier.fillMaxSize(),
            contentPadding = PaddingValues(start = 16.dp, end = 16.dp, bottom = 24.dp), horizontalArrangement = Arrangement.spacedBy(12.dp), verticalArrangement = Arrangement.spacedBy(12.dp)) {
            val full: androidx.compose.foundation.lazy.grid.LazyGridItemSpanScope.() -> GridItemSpan = { GridItemSpan(maxLineSpan) }
            item(span = full) {
                Column(Modifier.padding(top = 20.dp)) {
                    Text("MUSE", style = MaterialTheme.typography.displaySmall, fontFamily = Serif, fontWeight = FontWeight.SemiBold)
                    Text("Precision Audio Control", style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.onSurfaceVariant)
                    if (bitPerfect) Text("Bit-perfect output is on, so MUSE doesn't run on this device's own output. You can turn it off in Settings.",
                        Modifier.padding(top = 12.dp), style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.primary)
                    Row(Modifier.fillMaxWidth().padding(top = 16.dp), verticalAlignment = Alignment.CenterVertically) {
                        Text("Presets", style = MaterialTheme.typography.titleMedium, modifier = Modifier.weight(1f)); TextButton(onClick = a.openPresets) { Text("EDIT") }
                    }
                    LazyRow(horizontalArrangement = Arrangement.spacedBy(14.dp)) {
                        item { PresetBubble("New preset", Icons.Rounded.Add, false) { a.create("New preset", "custom") } }
                        val shown = (ui.presets + listOfNotNull(ui.preset?.takeIf { it.isVirtual })).distinctBy { it.dspPresetId }
                        items(shown, key = { it.dspPresetId }) { p -> PresetBubble(p.name, presetIcon(p.icon), p.dspPresetId == ui.preset?.dspPresetId) { a.select(p.dspPresetId) } }
                    }
                    Row(Modifier.fillMaxWidth().padding(top = 16.dp), verticalAlignment = Alignment.CenterVertically) {
                        Column(Modifier.weight(1f)) {
                            Text("Playing to", style = MaterialTheme.typography.labelMedium, color = MaterialTheme.colorScheme.onSurfaceVariant)
                            Text(ui.output.name, style = MaterialTheme.typography.titleMedium, maxLines = 1, overflow = TextOverflow.Ellipsis)
                        }
                        // The gear opens Device setup (dsp_device).
                        IconButton(onClick = { a.open("device") }) { Icon(Icons.Rounded.Settings, "Device setup") }
                    }
                }
            }
            val tiles = listOf("eq", "hpeq", "crossfeed", "leveling", "balance")
            items(tiles.size) { i -> val k = tiles[i]; MuseTile(MUSE_PAGES.first { it.first == k }.second, museSummary(k, s), enabledOf(k, s) == true, { a.edit(setEnabled(k, it)) }) { a.open(k) } }
            items(3) { i ->
                val k = listOf("src", "dsd", "headroom")[i]
                Card(onClick = { a.open(k) }, colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surfaceContainerHigh), shape = MaterialTheme.shapes.large) {
                    Column(Modifier.padding(16.dp).fillMaxWidth().height(72.dp)) {
                        Text(MUSE_PAGES.first { it.first == k }.second, style = MaterialTheme.typography.titleMedium, fontFamily = Serif, maxLines = 2)
                        Text(museSummary(k, s), style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant, maxLines = 1, overflow = TextOverflow.Ellipsis)
                    }
                }
            }
        }
    }
    if (device) DeviceSettingsDialog(ui, a) { device = false }
}

/** "48 kHz", "44.1 kHz", "384 kHz". */
fun khz(rate: Int): String = if (rate % 1000 == 0) "${rate / 1000} kHz" else String.format(Locale.ROOT, "%.1f kHz", rate / 1000.0)

/**
 * Device setup (dsp_device), from the gear next to "Playing to": close X, serif title, the device row (its icon and
 * name) and its rate chip ("• 48 kHz": the highest rate the output takes, or the cap set here). Below it, Loom's own
 * settings for the device: Max PCM sample rate and, on the USB driver, the DSD Playback Strategy.
 */
@Composable
fun DeviceSetupScreen(ui: MuseUi, a: MuseActions) {
    val d = ui.device
    val max = ui.activeOut?.rates?.maxOrNull()
    val shown = listOfNotNull(d.maxPcmRate, max).minOrNull()
    Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(horizontal = 20.dp)) {
        // The ✕ stands where the other MUSE pages have theirs, outside the content's margin.
        Row(Modifier.offset(x = (-16).dp).padding(top = 8.dp), verticalAlignment = Alignment.CenterVertically) {
            IconButton(onClick = a.close) { Icon(Icons.Rounded.Close, "Close") }
            Text("Device setup", style = MaterialTheme.typography.headlineMedium, fontFamily = Serif)
        }
        Row(Modifier.padding(top = 12.dp), verticalAlignment = Alignment.CenterVertically) {
            Icon(presetIcon(ui.output.icon), null, Modifier.size(20.dp), tint = MaterialTheme.colorScheme.onSurfaceVariant)
            Spacer(Modifier.width(8.dp))
            Text(ui.output.name, style = MaterialTheme.typography.titleMedium)
        }
        if (shown != null) Surface(shape = CircleShape, color = MaterialTheme.colorScheme.surfaceContainerHighest, modifier = Modifier.padding(top = 16.dp)) {
            Row(Modifier.padding(horizontal = 14.dp, vertical = 6.dp), verticalAlignment = Alignment.CenterVertically) {
                Box(Modifier.size(8.dp).background(MaterialTheme.colorScheme.tertiary, CircleShape)); Spacer(Modifier.width(6.dp))
                Text(khz(shown), style = MaterialTheme.typography.labelLarge)
            }
        }
        Spacer(Modifier.height(24.dp))
        val rates = listOf(null to "Device maximum", 48000 to "48 kHz", 96000 to "96 kHz", 192000 to "192 kHz", 384000 to "384 kHz")
        Choice("Max PCM sample rate", rates.map { (it.first?.toString() ?: "") to it.second }, d.maxPcmRate?.toString() ?: "") { v -> a.setDevice(d.copy(maxPcmRate = v.toIntOrNull())) }
        if (ui.output.type == "usbDAC") Choice("DSD Playback Strategy", listOf("dop" to "DSD over PCM v1.0 (DoP)", "dcs" to "Initial dCS method", "convert_to_pcm" to "Convert to PCM"),
            d.dsdStrategy ?: "dop") { v -> a.setDevice(d.copy(dsdStrategy = v)) }
    }
}

@Composable
private fun PresetBubble(name: String, icon: ImageVector, selected: Boolean, onClick: () -> Unit) {
    Column(Modifier.width(72.dp).clickable(onClick = onClick), horizontalAlignment = Alignment.CenterHorizontally) {
        Surface(shape = CircleShape, color = if (selected) MaterialTheme.colorScheme.primaryContainer else MaterialTheme.colorScheme.surfaceContainerHighest, modifier = Modifier.size(56.dp)) {
            Box(contentAlignment = Alignment.Center) { Icon(icon, null, tint = if (selected) MaterialTheme.colorScheme.onPrimaryContainer else MaterialTheme.colorScheme.onSurfaceVariant) }
        }
        Text(name, style = MaterialTheme.typography.labelSmall, maxLines = 2, overflow = TextOverflow.Ellipsis, modifier = Modifier.padding(top = 4.dp),
            color = if (selected) MaterialTheme.colorScheme.primary else MaterialTheme.colorScheme.onSurface, textAlign = androidx.compose.ui.text.style.TextAlign.Center)
    }
}

@Composable
private fun MuseTile(title: String, summary: String, on: Boolean, onToggle: (Boolean) -> Unit, onOpen: () -> Unit) {
    Card(onClick = onOpen, colors = CardDefaults.cardColors(containerColor = if (on) MaterialTheme.colorScheme.secondaryContainer else MaterialTheme.colorScheme.surfaceContainerHigh),
        shape = MaterialTheme.shapes.extraLarge) {
        Column(Modifier.padding(16.dp).fillMaxWidth().height(128.dp)) {
            Text(title, style = MaterialTheme.typography.titleLarge, fontFamily = Serif, maxLines = 2)
            Text(summary, style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant, maxLines = 1, overflow = TextOverflow.Ellipsis)
            Spacer(Modifier.weight(1f))
            Switch(checked = on, onCheckedChange = onToggle)
        }
    }
}

@Composable
private fun DeviceSettingsDialog(ui: MuseUi, a: MuseActions, onDismiss: () -> Unit) {
    val d = ui.device
    AlertDialog(onDismissRequest = onDismiss, confirmButton = { TextButton(onClick = onDismiss) { Text("Done") } }, title = { Text(ui.output.name) }, text = {
        Column {
            val rates = listOf(null to "Device maximum", 48000 to "48 kHz", 96000 to "96 kHz", 192000 to "192 kHz", 384000 to "384 kHz")
            Choice("Max PCM sample rate", rates.map { (it.first?.toString() ?: "") to it.second }, d.maxPcmRate?.toString() ?: "") { v -> a.setDevice(d.copy(maxPcmRate = v.toIntOrNull())) }
            if (ui.output.type == "usbDAC") Choice("DSD Playback Strategy", listOf("dop" to "DSD over PCM v1.0 (DoP)", "dcs" to "Initial dCS method", "convert_to_pcm" to "Convert to PCM"),
                d.dsdStrategy ?: "dop") { v -> a.setDevice(d.copy(dsdStrategy = v)) }
        }
    })
}

/** A labelled dropdown row (ARC's settings drawers). */
@Composable
fun Choice(label: String, options: List<Pair<String, String>>, current: String, onPick: (String) -> Unit) {
    var open by remember { mutableStateOf(false) }
    Column(Modifier.fillMaxWidth().padding(vertical = 8.dp)) {
        Text(label, style = MaterialTheme.typography.titleSmall)
        Box {
            Row(Modifier.clickable { open = true }.padding(vertical = 6.dp), verticalAlignment = Alignment.CenterVertically) {
                Text(options.firstOrNull { it.first == current }?.second ?: current, style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.primary)
                Icon(Icons.Rounded.ArrowDropDown, null, tint = MaterialTheme.colorScheme.primary)
            }
            DropdownMenu(open, { open = false }) { options.forEach { (k, v) -> DropdownMenuItem(text = { Text(v) }, onClick = { open = false; onPick(k) }) } }
        }
    }
}

@Composable
private fun LabeledSlider(label: String, value: Double, range: ClosedFloatingPointRange<Double>, step: Double, unit: String, display: ((Double) -> String)? = null,
                          onChange: (Double) -> Unit) {
    Column(Modifier.fillMaxWidth().padding(vertical = 6.dp)) {
        Row(verticalAlignment = Alignment.Bottom) {
            Text(label, style = MaterialTheme.typography.titleSmall, modifier = Modifier.weight(1f))
            Text(display?.invoke(value) ?: ((if (unit == "dB" && value > 0) "+" else "") + (if (step >= 1) value.toInt().toString() else String.format(Locale.ROOT, "%.1f", value))),
                style = MaterialTheme.typography.headlineSmall, fontFamily = Serif)
            Text(unit, style = MaterialTheme.typography.labelMedium, modifier = Modifier.padding(start = 2.dp, bottom = 4.dp))
        }
        val steps = ((range.endInclusive - range.start) / step).toInt() - 1
        Slider(value = value.toFloat(), onValueChange = { v -> onChange(Math.round(v / step) * step) }, valueRange = range.start.toFloat()..range.endInclusive.toFloat(),
            steps = if (steps in 1..12) steps else 0)
    }
}

// ---- a MUSE page ----

@OptIn(ExperimentalLayoutApi::class)
@Composable
fun MusePage(key: String, ui: MuseUi, a: MuseActions, opra: OpraDatabase? = null) {
    val s = ui.preset?.dspSettings?.withDefaults() ?: DspSettings.DEFAULT
    val title = MUSE_PAGES.firstOrNull { it.first == key }?.second ?: key
    val on = enabledOf(key, s)
    val running = ui.active?.stages?.any { st -> when (key) {
        "eq" -> st.type == "parametric_eq"; "hpeq" -> st.type == "headphone_eq"; "crossfeed" -> st.type == "crossfeed"; "leveling" -> st.type == "volume_leveling"
        "balance" -> st.type == "balance" || st.title == "Mono"; "src" -> st.type == "pcm_sample_rate_conversion"; "dsd" -> st.type == "dsd_to_pcm"; else -> st.type == "headroom_management" } } == true
    var saveEq by remember { mutableStateOf(false) }
    Column(Modifier.fillMaxSize()) {
        Row(Modifier.fillMaxWidth().padding(start = 4.dp, end = 12.dp, top = 8.dp), verticalAlignment = Alignment.CenterVertically) {
            IconButton(onClick = a.close) { Icon(Icons.Rounded.Close, "Close") }
            Column(Modifier.weight(1f)) {
                Text(title, style = MaterialTheme.typography.headlineMedium, fontFamily = Serif, maxLines = 1, overflow = TextOverflow.Ellipsis)
                if (key == "eq") Text("Save EQ preset", Modifier.clickable { saveEq = true }, style = MaterialTheme.typography.labelMedium, color = MaterialTheme.colorScheme.primary)
            }
            Box(Modifier.size(10.dp).clip(CircleShape).background(if (running) Color(0xFF3DBE6A) else MaterialTheme.colorScheme.outlineVariant))
            Spacer(Modifier.width(12.dp))
            if (on != null) Switch(checked = on, onCheckedChange = { a.edit(setEnabled(key, it)) })
        }
        Adaptive { w ->
            val body: @Composable (Boolean) -> Unit = { withText -> MuseControls(key, s, ui, a, opra, withText) }
            Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(horizontal = 20.dp, vertical = 8.dp)) {
                if (w.twoPane && key in setOf("eq", "hpeq")) Row(horizontalArrangement = Arrangement.spacedBy(24.dp)) {
                    Box(Modifier.weight(1f)) { EqGraph(if (key == "eq") s.peq else s.hpeq!!.parameters()) }
                    Column(Modifier.weight(1f)) { body(true) }
                } else if (w.twoPane) Row(Modifier.widthIn(max = 1040.dp).align(Alignment.CenterHorizontally), horizontalArrangement = Arrangement.spacedBy(32.dp)) {
                    // Expanded (the unfolded main screen): what the block does on the left, its controls on the right, each at a
                    // readable width instead of one column stretched across the screen.
                    Column(Modifier.weight(0.42f)) { museText(key)?.let { MuseAbout(it) } }
                    Column(Modifier.weight(0.58f).widthIn(max = 560.dp)) { body(false) }
                } else Column(Modifier.widthIn(max = 640.dp).align(Alignment.CenterHorizontally)) {
                    // One readable column, centred on the wide main screen.
                    if (key in setOf("eq", "hpeq") && (key == "eq" || s.hpeq!!.parameters() != null)) EqGraph(if (key == "eq") s.peq else s.hpeq!!.parameters(), Modifier.padding(bottom = 12.dp))
                    body(true)
                }
            }
        }
    }
    if (saveEq) NameDialog("Save EQ preset", "EQ preset name", "Save", onDismiss = { saveEq = false }) { n -> saveEq = false; a.saveEq(n) }
}

private const val CROSSFEED_TEXT = "Crossfeed provides a more authentic and immersive listening experience by simulating the sound of speakers when using headphones. This effect is most noticeable in early stereo recordings where instruments are hard-panned to each side."
private const val LEVELING_TEXT = "Volume Leveling ensures that your music plays at a consistent level by automatically adjusting playback volume based on the loudness of your content. Loom ARC complies with EBU R128 standards and recommendations made by the Music Loudness Alliance, providing a seamless listening experience without the need to constantly adjust the volume."
private const val BALANCE_TEXT = "The balance control in Loom ARC is tailored to the headphone listener where correction for a hearing imbalance is often required. Rather than focus on stereo center, Loom ARC’s control is designed to facilitate fine attenuations in either channel in order to match the listener’s hearing."
private const val SRC_TEXT = "Customize how upsampling and sample rate conversions are managed to tailor your audio playback to your preferences. This ensures that your content is played back accurately so that you can achieve optimal sound quality on your device."
private const val DSD_TEXT = "Direct Stream Digital (DSD) is a high-resolution digital audio format used by Super Audio CDs (SACD) and some digital downloads. It uses noise-shaping to achieve a low noise floor and high dynamic range, resulting in a precise and detailed representation of the original audio signal."
private const val HEADROOM_TEXT = "Digital signal processing can lead to clipping and distortion when audio samples exceed the allowed range. By default, Loom ARC applies a small negative gain to the audio signal based on your DSP settings in order to prevent clipping. You can also manually adjust the headroom to control the level of clipping prevention."
private const val OPRA_TEXT = "OPRA is an open, community-maintained directory of product information and EQ compensation curves that optimize a wide range of headphone models. For more information or to contribute see here."

/** The explanation a block's page starts with (ARC's texts). */
private fun museText(key: String): String? = when (key) {
    "crossfeed" -> CROSSFEED_TEXT; "leveling" -> LEVELING_TEXT; "balance" -> BALANCE_TEXT; "src" -> SRC_TEXT; "dsd" -> DSD_TEXT; "headroom" -> HEADROOM_TEXT; else -> null
}

/** The explanation as the left pane of an expanded MUSE page. */
@Composable
private fun MuseAbout(t: String) {
    Surface(shape = MaterialTheme.shapes.large, color = MaterialTheme.colorScheme.surfaceContainer, modifier = Modifier.fillMaxWidth().padding(top = 8.dp)) {
        Text(t, Modifier.padding(20.dp), style = MaterialTheme.typography.bodyLarge, color = MaterialTheme.colorScheme.onSurfaceVariant)
    }
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun MuseControls(key: String, s: DspSettings, ui: MuseUi, a: MuseActions, opra: OpraDatabase?, withText: Boolean = true) {
    @Composable fun text(t: String) = if (withText) Text(t, style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.onSurfaceVariant, modifier = Modifier.padding(bottom = 12.dp)) else Unit
    @Composable fun chips(opts: List<Pair<String, String>>, sel: String, pick: (String) -> Unit) =
        FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) { opts.forEach { (k, v) -> FilterChip(selected = k == sel, onClick = { pick(k) }, label = { Text(v) }) } }
    when (key) {
        "eq" -> EqEditor(s.peq!!, ui, a)
        "hpeq" -> HeadphoneEq(s.hpeq!!, a, opra)
        "crossfeed" -> {
            val c = s.crossfeed!!
            text(CROSSFEED_TEXT)
            val preset = when { c.frequency == 700.0 && c.feedLevelDb == 4.5 -> "LOW"; c.frequency == 700.0 && c.feedLevelDb == 6.0 -> "MEDIUM"; c.frequency == 700.0 && c.feedLevelDb == 9.0 -> "HIGH"; else -> "" }
            chips(listOf("LOW" to "LOW", "MEDIUM" to "MEDIUM", "HIGH" to "HIGH"), preset) { p ->
                val feed = when (p) { "LOW" -> 4.5; "HIGH" -> 9.0; else -> 6.0 }
                a.edit { it.copy(crossfeed = it.crossfeed!!.copy(frequency = 700.0, feedLevelDb = feed)) } }
            LabeledSlider("Frequency", c.frequency ?: 700.0, 300.0..2000.0, 1.0, "Hz") { v -> a.edit { it.copy(crossfeed = it.crossfeed!!.copy(frequency = v)) } }
            LabeledSlider("Feed level", c.feedLevelDb ?: 6.0, 1.0..15.0, 0.5, "dB") { v -> a.edit { it.copy(crossfeed = it.crossfeed!!.copy(feedLevelDb = v)) } }
        }
        "leveling" -> {
            val l = s.leveling!!
            text(LEVELING_TEXT)
            chips(listOf("auto" to "AUTO", "track" to "TRACK", "album" to "ALBUM"), l.mode ?: "auto") { m -> a.edit { it.copy(leveling = it.leveling!!.copy(mode = m)) } }
            LabeledSlider("Target volume level", l.targetLevelDb ?: -14.0, -25.0..-14.0, 1.0, "LUFS") { v -> a.edit { it.copy(leveling = it.leveling!!.copy(targetLevelDb = v)) } }
            LabeledSlider("Volume adjustment when loudness is unknown", l.defaultGainDb ?: -5.0, -15.0..-1.0, 1.0, "dB") { v -> a.edit { it.copy(leveling = it.leveling!!.copy(defaultGainDb = v)) } }
        }
        "balance" -> {
            val b = s.balance!!
            text(BALANCE_TEXT)
            LabeledSlider("Left gain", b.left, -15.0..0.0, 0.1, "dB") { v -> a.edit { it.copy(balance = it.balance!!.copy(channelGainDb = listOf(v, it.balance!!.right))) } }
            LabeledSlider("Right gain", b.right, -15.0..0.0, 0.1, "dB") { v -> a.edit { it.copy(balance = it.balance!!.copy(channelGainDb = listOf(it.balance!!.left, v))) } }
            ListItem(headlineContent = { Text("Enable Mono mode") }, trailingContent = { Switch(checked = b.mono == true, onCheckedChange = { v -> a.edit { it.copy(balance = it.balance!!.copy(mono = v)) } }) },
                colors = ListItemDefaults.colors(containerColor = Color.Transparent))
        }
        "src" -> {
            val r = s.src!!
            text(SRC_TEXT)
            Choice("Sample rate conversion", SRC_MODES, r.mode ?: "for_compatibility_only") { m -> a.edit { it.copy(src = it.src!!.copy(mode = m)) } }
            if (r.mode == "fixed_rate") Choice("Sample rate", listOf(44100, 48000, 88200, 96000, 176400, 192000).map { it.toString() to MusePlanner.rateLabel(it) },
                (r.sampleRate ?: 44100).toString()) { v -> a.edit { it.copy(src = it.src!!.copy(sampleRate = v.toInt())) } }
            Choice("Sample rate conversion filter", SRC_FILTERS, r.filter ?: "minimum_phase_precise") { f -> a.edit { it.copy(src = it.src!!.copy(filter = f)) } }
        }
        "dsd" -> {
            val d = s.dsd!!
            text(DSD_TEXT)
            Choice("DSD to PCM Filter", DSD_FILTERS, d.filter ?: "lowpass_30KHz") { f -> a.edit { it.copy(dsd = it.dsd!!.copy(filter = f)) } }
            LabeledSlider("DSD to PCM Gain", d.gainDb ?: 6.0, 0.0..6.0, 0.5, "dB") { v -> a.edit { it.copy(dsd = it.dsd!!.copy(gainDb = v)) } }
            Choice("Sigma-Delta modulator", DSD_MODULATORS, d.modulator ?: "5th_order_clans") { m -> a.edit { it.copy(dsd = it.dsd!!.copy(modulator = m)) } }
        }
        "headroom" -> {
            val h = s.headroom!!
            text(HEADROOM_TEXT)
            Choice("Headroom management", listOf("auto" to "Automatic", "manual" to "Manual", "off" to "Off"), h.mode ?: "auto") { m -> a.edit { it.copy(headroom = it.headroom!!.copy(mode = m)) } }
            if (h.mode == "manual") LabeledSlider("Headroom", h.manualGainDb ?: -3.0, -30.0..0.0, 0.5, "dB") { v -> a.edit { it.copy(headroom = it.headroom!!.copy(manualGainDb = v)) } }
        }
    }
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun EqEditor(p: ParametricEqSettings, ui: MuseUi, a: MuseActions) {
    val bands = p.bands!!
    var sel by remember { mutableIntStateOf(0) }
    if (sel >= bands.size) sel = 0
    fun setBand(i: Int, f: (EqBand) -> EqBand) = a.edit { s -> s.copy(peq = s.peq!!.copy(bands = s.peq!!.bands!!.mapIndexed { j, b -> if (j == i) f(b) else b })) }
    Row(verticalAlignment = Alignment.CenterVertically) {
        Text("Bands", style = MaterialTheme.typography.labelLarge, modifier = Modifier.padding(end = 8.dp))
        LazyRow(horizontalArrangement = Arrangement.spacedBy(6.dp), modifier = Modifier.weight(1f)) {
            itemsIndexed(bands) { i, _ -> FilterChip(selected = i == sel, onClick = { sel = i }, label = { Text("${i + 1}") }) }
            item { IconButton(onClick = { a.edit { s -> s.copy(peq = s.peq!!.copy(bands = s.peq!!.bands!! + EqBand("peak_dip", true, 1000))) }; sel = bands.size }) { Icon(Icons.Rounded.Add, "Add band") } }
        }
    }
    val b = bands.getOrNull(sel) ?: return
    Text("${db(b.gainDb ?: 0.0)} · ${freqLabel(b.frequency)} · ${String.format(Locale.ROOT, "%.2f", b.q ?: 1.0)}Q", style = MaterialTheme.typography.titleMedium,
        modifier = Modifier.padding(vertical = 8.dp))
    Choice("Filter type", BAND_TYPES, b.type) { t -> setBand(sel) { it.copy(type = t) } }
    ListItem(headlineContent = { Text("Band enabled") }, trailingContent = { Switch(checked = b.enabled != false, onCheckedChange = { v -> setBand(sel) { it.copy(enabled = v) } }) },
        colors = ListItemDefaults.colors(containerColor = Color.Transparent))
    if (b.type !in setOf("low_pass", "high_pass", "band_pass", "band_stop")) LabeledSlider("Gain", b.gainDb ?: 0.0, -24.0..24.0, 0.5, "dB") { v -> setBand(sel) { it.copy(gainDb = v) } }
    LabeledSlider("Frequency", log10(b.frequency.toDouble()), log10(20.0)..log10(22000.0), 0.005, "Hz", display = { v -> 10.0.pow(v).toInt().toString() }) { v ->
        setBand(sel) { it.copy(frequency = 10.0.pow(v).toInt()) } }
    if (b.type in setOf("low_pass", "high_pass")) LabeledSlider("Slope", (b.slope ?: 6).toDouble(), 6.0..36.0, 6.0, "dB/oct") { v -> setBand(sel) { it.copy(slope = v.toInt()) } }
    else LabeledSlider("Q", b.q ?: 1.0, 0.1..10.0, 0.05, "", display = { v -> String.format(Locale.ROOT, "%.2f", v) }) { v -> setBand(sel) { it.copy(q = v) } }
    LabeledSlider("Preamp", p.gainDb ?: 0.0, -24.0..24.0, 0.5, "dB") { v -> a.edit { s -> s.copy(peq = s.peq!!.copy(gainDb = v)) } }
    TextButton(onClick = { a.edit { s -> s.copy(peq = s.peq!!.copy(bands = s.peq!!.bands!!.filterIndexed { j, _ -> j != sel })) } }, enabled = bands.size > 1) { Text("Remove band ${sel + 1}") }
    HorizontalDivider(Modifier.padding(vertical = 8.dp))
    Text("Saved EQ presets", style = MaterialTheme.typography.titleSmall)
    if (ui.eqPresets.isEmpty()) Text("You have no saved EQ presets", style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
    ui.eqPresets.forEach { e ->
        ListItem(headlineContent = { Text(e.name) }, modifier = Modifier.clickable { a.applyEq(e.equalizerPresetId) },
            leadingContent = { Icon(Icons.Rounded.Tune, null) }, trailingContent = { IconButton(onClick = { a.removeEq(e.equalizerPresetId) }) { Icon(Icons.Rounded.Close, "Delete EQ preset") } },
            colors = ListItemDefaults.colors(containerColor = Color.Transparent))
    }
}

@Composable
private fun HeadphoneEq(h: HeadphoneEqSettings, a: MuseActions, opra: OpraDatabase?) {
    var picking by remember { mutableStateOf(false) }
    Text("opra", style = MaterialTheme.typography.headlineMedium, fontWeight = FontWeight.Bold)
    Text("from roon", style = MaterialTheme.typography.labelSmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
    Text(OPRA_TEXT, style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.onSurfaceVariant, modifier = Modifier.padding(vertical = 12.dp))
    if (h.parameters() != null) {
        Card(colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surfaceContainerHigh)) {
            ListItem(headlineContent = { Text(listOfNotNull(h.vendorName, h.productName).joinToString(" ")) },
                supportingContent = { Text(h.equalizer?.let { Opra.authorOf(it) }?.let { "Preset created by $it" } ?: "") },
                leadingContent = { Icon(Icons.Rounded.Headphones, null) }, trailingContent = { TextButton(onClick = { picking = true }) { Text("Change") } },
                colors = ListItemDefaults.colors(containerColor = Color.Transparent))
        }
    } else Card(colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surfaceContainerHigh)) {
        ListItem(headlineContent = { Text("Select your headphones") }, supportingContent = { Text("Browse by manufacturer or model and find the perfect preset for you.") },
            leadingContent = { Icon(Icons.Rounded.Headphones, null) }, trailingContent = { TextButton(onClick = { picking = true }) { Text("Select") } },
            colors = ListItemDefaults.colors(containerColor = Color.Transparent))
    }
    if (picking) androidx.compose.ui.window.Dialog(onDismissRequest = { picking = false }, properties = androidx.compose.ui.window.DialogProperties(usePlatformDefaultWidth = false)) {
        Surface(Modifier.fillMaxSize().padding(12.dp), shape = MaterialTheme.shapes.extraLarge) {
            HeadphonePicker(opra, a, onClose = { picking = false }) { v, p, e ->
                picking = false
                a.edit { it.copy(hpeq = HeadphoneEqSettings(true, a.opraBase, v.raw, p.raw, e.raw)) }
            }
        }
    }
}

/**
 * "Select headphone preset": the vendors as logo tiles, search over vendor and product names, a vendor's products, then
 * the product's equalizers ("Preset created by <author>"). Data from OPRA (19.5).
 */
@Composable
fun HeadphonePicker(db0: OpraDatabase?, a: MuseActions, onClose: () -> Unit = {}, onPick: (OpraObject, OpraObject, OpraObject) -> Unit) {
    var db by remember { mutableStateOf(db0) }
    var error by remember { mutableStateOf<String?>(null) }
    if (db == null) LaunchedEffect(Unit) { runCatching { a.loadOpra() }.onSuccess { db = it }.onFailure { error = it.message } }
    var query by remember { mutableStateOf("") }
    var vendor by remember { mutableStateOf<OpraObject?>(null) }
    var product by remember { mutableStateOf<OpraObject?>(null) }
    Column(Modifier.fillMaxSize().padding(16.dp)) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            if (vendor != null || product != null) IconButton(onClick = { if (product != null) product = null else vendor = null }) { Icon(Icons.AutoMirrored.Rounded.ArrowBack, "Back") }
            Text(product?.str("name") ?: vendor?.str("name") ?: "Select headphone preset", style = MaterialTheme.typography.titleLarge, modifier = Modifier.weight(1f))
            IconButton(onClick = onClose) { Icon(Icons.Rounded.Close, "Close") }
        }
        val d = db
        if (d == null) { Text(error ?: "Loading the Roon Open Headphone Database...", Modifier.padding(16.dp)); return@Column }
        if (product == null && vendor == null) OutlinedTextField(query, { query = it }, Modifier.fillMaxWidth().padding(vertical = 8.dp), singleLine = true,
            placeholder = { Text("Search by model name or manufacturer") }, leadingIcon = { Icon(Icons.Rounded.Search, null) })
        val p = product; val v = vendor
        when {
            p != null -> {
                val eqs = d.eqsOf(p.id)
                if (eqs.isEmpty()) Text("No presets found for this headphone model", Modifier.padding(16.dp))
                LazyColumn { items(eqs, key = { it.id }) { e ->
                    ListItem(headlineContent = { Text("Preset created by ${e.str("author") ?: ""}") }, supportingContent = { e.str("details")?.let { Text(it, maxLines = 2) } },
                        modifier = Modifier.clickable { onPick(d.vendor(p.str("vendor_id")) ?: v ?: p, p, e) })
                } }
            }
            v != null || query.isNotBlank() -> LazyColumn {
                items(if (v != null) d.productsOf(v.id) else d.search(query), key = { it.id }) { x ->
                    ListItem(headlineContent = { Text(x.str("name") ?: "") }, supportingContent = { Text(d.vendor(x.str("vendor_id"))?.str("name") ?: "") },
                        leadingContent = { Artwork(OpraDatabase.url(a.opraBase, x.str("line_art_96x64_png")), Modifier.size(48.dp, 32.dp), MaterialTheme.shapes.small, fallback = Icons.Rounded.Headphones) },
                        modifier = Modifier.clickable { product = x })
                }
            }
            else -> LazyVerticalGrid(GridCells.Adaptive(104.dp), horizontalArrangement = Arrangement.spacedBy(8.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                items(d.vendors.size) { i ->
                    val x = d.vendors[i]
                    Card(onClick = { vendor = x }, colors = CardDefaults.cardColors(containerColor = Color.White), modifier = Modifier.aspectRatio(1f)) {
                        Box(Modifier.fillMaxSize().padding(8.dp), contentAlignment = Alignment.Center) {
                            if (x.str("logo") != null) Artwork(OpraDatabase.url(a.opraBase, x.str("logo")), Modifier.fillMaxSize(), MaterialTheme.shapes.small)
                            else Text(x.str("name") ?: "", color = Color.Black, style = MaterialTheme.typography.titleSmall, fontWeight = FontWeight.Bold, maxLines = 2)
                        }
                    }
                }
            }
        }
    }
}

/** Presets EDIT (`muse_presets_edit`): New preset, then every preset with a drag handle, its device icon, name and ⋯. */
@Composable
fun PresetsEditScreen(ui: MuseUi, a: MuseActions) {
    var rename by remember { mutableStateOf<DspPreset?>(null) }
    var newOne by remember { mutableStateOf(false) }
    val list = ui.presets
    Column(Modifier.fillMaxSize()) {
        Row(Modifier.padding(start = 4.dp, top = 8.dp), verticalAlignment = Alignment.CenterVertically) {
            IconButton(onClick = a.close) { Icon(Icons.Rounded.Close, "Close") }
            Text("Presets", style = MaterialTheme.typography.headlineMedium, fontFamily = Serif)
        }
        // A readable column, centred on the wide main screen (M3: lists don't stretch edge to edge).
        LazyColumn(Modifier.widthIn(max = 640.dp).fillMaxWidth().align(Alignment.CenterHorizontally)) {
            item { ListItem(headlineContent = { Text("New preset") }, leadingContent = { Surface(shape = CircleShape, color = MaterialTheme.colorScheme.surfaceContainerHighest, modifier = Modifier.size(44.dp)) {
                Box(contentAlignment = Alignment.Center) { Icon(Icons.Rounded.Add, null) } } }, modifier = Modifier.clickable { newOne = true }) }
            itemsIndexed(list, key = { _, p -> p.dspPresetId }) { i, p ->
                var menu by remember { mutableStateOf(false) }
                ListItem(headlineContent = { Text(p.name) },
                    leadingContent = { Row(verticalAlignment = Alignment.CenterVertically) {
                        Icon(Icons.Rounded.DragHandle, null, tint = MaterialTheme.colorScheme.outline); Spacer(Modifier.width(8.dp))
                        Surface(shape = CircleShape, color = MaterialTheme.colorScheme.surfaceContainerHighest, modifier = Modifier.size(44.dp)) { Box(contentAlignment = Alignment.Center) { Icon(presetIcon(p.icon), null) } }
                    } },
                    trailingContent = { Box {
                        IconButton(onClick = { menu = true }) { Icon(Icons.Rounded.MoreHoriz, "More") }
                        DropdownMenu(menu, { menu = false }) {
                            DropdownMenuItem(text = { Text("Rename preset") }, onClick = { menu = false; rename = p })
                            if (i > 0) DropdownMenuItem(text = { Text("Move up") }, onClick = { menu = false; a.reorder(list.map { it.dspPresetId }.toMutableList().apply { add(i - 1, removeAt(i)) }) })
                            if (i < list.size - 1) DropdownMenuItem(text = { Text("Move down") }, onClick = { menu = false; a.reorder(list.map { it.dspPresetId }.toMutableList().apply { add(i + 1, removeAt(i)) }) })
                            DropdownMenuItem(text = { Text("Delete preset") }, onClick = { menu = false; a.remove(p.dspPresetId) })
                        }
                    } })
            }
        }
    }
    rename?.let { p -> NameDialog("Rename preset", p.name, "Rename", onDismiss = { rename = null }) { n -> rename = null; a.rename(p.dspPresetId, n, p.icon) } }
    if (newOne) NameDialog("New preset", "Preset name", "Create", onDismiss = { newOne = false }) { n -> newOne = false; a.create(n, ui.output.let { o -> codes.noa.arc.proto.MuseOutput(o.id, o.name, o.type).icon }) }
}
