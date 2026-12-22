package codes.noa.arc.proto

import kotlinx.serialization.Serializable
import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonNull
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonObject
import kotlinx.serialization.json.contentOrNull
import kotlinx.serialization.json.put
import kotlinx.serialization.json.putJsonArray
import java.time.Instant
import java.time.ZoneOffset
import java.time.format.DateTimeFormatter
import java.util.UUID

/** Everything MUSE keeps on the device (ARC's objectbox DSP tables and `DSPPreferences`, 19.4, 19.6). */
@Serializable data class MuseStore(
    val presets: List<DspPreset> = emptyList(),
    val eqPresets: List<EqualizerPreset> = emptyList(),
    /** `dspPresetByProfileAudioOutputId`: "<profileId>|<output id>" -> preset id. */
    val byOutput: Map<String, String> = emptyMap(),
    /** Cloud sync token (`CloudSyncToken`). */
    val token: String? = null,
    /** `PendingCloudMutation` rows, oldest first. */
    val pending: List<JsonObject> = emptyList(),
    /** Per output device (`DeviceSettings`, by output id). */
    val devices: Map<String, DeviceSettings> = emptyMap(),
    /** `registry` key/values from the cloud (kept, not used by the UI). */
    val registry: Map<String, kotlinx.serialization.json.JsonElement> = emptyMap(),
)

/**
 * An audio output as MUSE ties presets to it: ARC's id for it (see [ArcOutputs]), its name and ARC's device type (19.4
 * `AudioOutputDeviceType`). [aliases]: other ids the same device has in presets made elsewhere (an iPhone's
 * `<MAC>-tacl` for a Bluetooth output); a preset created for one of them is this output's too [impl]. [legacyId]: the
 * id Loom used before it followed ARC, whose remembered presets and device settings move to [id].
 */
data class MuseOutput(val id: String, val name: String, val type: String, val aliases: List<String> = emptyList(), val legacyId: String? = null) {
    fun matches(deviceId: String?) = deviceId != null && (deviceId == id || deviceId in aliases)

    /** `getIconFor` (19.4). */
    val icon: String get() = when (type) {
        "headphones" -> "headphones"; "bluetooth" -> "genericBluetooth"; "genericUSB" -> "usbDrive"; "usbDAC" -> "usbDAC"; "car" -> "car1"
        "tablet" -> "tablet"; "internal", "phone" -> "phone"; "chromecast", "airplay", "hdmi", "speaker" -> type; else -> "phone"
    }
}

/**
 * ARC on Android's audio output ids (docs/arc-protocol.md 19.4 "Output ids"), which `createdForDeviceId` and the
 * remembered presets use. From ARC 1.88.451: `AudioOutputTracker` (the routed device of a media AudioTrack) sends
 * `deviceId` = `AudioDeviceInfo.getProductName()` for every Android route, "Android Auto" while Android Auto is the route;
 * `USBManager` (ARC's own USB driver) sends decimal `"<vendorId>:<productId>"`. iOS ARC uses CoreAudio port UIDs instead
 * (`<MAC>-tacl` for Bluetooth A2DP, `AppleUSBAudioEngine:...` for USB, `carplay`).
 */
object ArcOutputs {
    const val ANDROID_AUTO = "Android Auto"
    /** `RouteTypes.hostAppDeviceType`: Android `AudioDeviceInfo` type -> the type string on the channel. */
    fun hostType(androidType: Int): String = when (androidType) {
        3, 4, 22, 23 -> "headphones"
        5, 6, 13, 14, 16, 19, 20, 21 -> "speaker"
        7, 8, 26, 27, 30 -> "bluetooth"
        9, 10, 29 -> "hdmi"
        11, 12 -> "usb"
        else -> "internal"
    }
    /** `_getAudioOutputDevice`: the channel's type string -> `AudioOutputDeviceType` (the names [MuseOutput.type] uses). */
    fun deviceType(host: String): String = when (host) { "usb" -> "genericUSB"; "usbdac" -> "usbDAC"; else -> host }
    /** The id an iPhone's ARC gives the same Bluetooth A2DP device (`AVAudioSessionPortDescription.UID`). */
    fun iosBluetoothId(address: String): String = address.uppercase() + "-tacl"
    /** A real MAC (Android shows "XX:XX:XX:XX:ab:cd" to apps without BLUETOOTH_CONNECT). */
    fun isMac(address: String?): Boolean = address != null && Regex("^[0-9A-Fa-f]{2}(:[0-9A-Fa-f]{2}){5}$").matches(address)

    /**
     * An Android route as ARC names it: [androidType] `AudioDeviceInfo.getType()`, [productName] its `getProductName()`,
     * [address] `getAddress()`, [alias] the Bluetooth device's alias (ARC's `BluetoothAliasGetter`), [carConnected] the
     * car connection state (`CarConnection`: native or projection), [tablet] for the internal speaker's icon and name.
     */
    fun androidRoute(androidType: Int, productName: String, address: String?, alias: String?, carConnected: Boolean, tablet: Boolean): MuseOutput {
        // AndroidAutoDeviceTypeResolution: the REMOTE_SUBMIX route (25) while Android Auto is connected.
        if (androidType == 25 && carConnected) return MuseOutput(ANDROID_AUTO, ANDROID_AUTO, "car")
        var type = deviceType(hostType(androidType))
        if (type == "internal" && tablet) type = "tablet"
        val bt = type == "bluetooth"
        val name = (if (bt) alias?.takeIf { it.isNotBlank() } else null) ?: productName
        val aliases = if (bt && isMac(address)) listOf(iosBluetoothId(address!!)) else emptyList()
        return MuseOutput(productName, name, type, aliases)
    }

    /** ARC's own USB driver (`USBManager.getUSBAudioDeviceInformation`): decimal vendor and product id. */
    fun usbDriver(vendorId: Int, productId: Int, productName: String): MuseOutput =
        MuseOutput("$vendorId:$productId", productName, "usbDAC", legacyId = "usb:%04x:%04x".format(vendorId, productId))
}

/**
 * MUSE presets (19.4) and their cloud sync (19.6), without any Android: the app persists [store] and runs [syncRequest]
 * / [applyReply] against `POST /2/arc/sync`.
 */
class MusePresets(initial: MuseStore = MuseStore(), private val now: () -> Instant = Instant::now) {
    @Volatile var store: MuseStore = initial
        private set

    private fun ts(): String = TS.format(now())

    private fun key(profile: String?, output: String) = "${profile ?: ""}|$output"

    /** Saved presets of a profile in their order (virtual ones are not listed until edited). */
    fun listed(profile: String?): List<DspPreset> = store.presets.filter { !it.isVirtual && (it.profileId == null || profile == null || it.profileId == profile) }
        .sortedBy { it.order }

    fun preset(id: String?): DspPreset? = store.presets.firstOrNull { it.dspPresetId == id }
    fun eq(id: String?): EqualizerPreset? = store.eqPresets.firstOrNull { it.equalizerPresetId == id }

    /**
     * ARC's `getPresetFor`: the preset last used with this output by this profile, else one created for this output,
     * else a new virtual one with default settings named after the output (unique with " 2", " 3" ...).
     */
    fun presetFor(profile: String?, out: MuseOutput): DspPreset {
        out.legacyId?.let { adoptLegacy(it, out.id) }
        val created = store.presets.filter { out.matches(it.createdForDeviceId) && (it.profileId == null || it.profileId == profile) }
            .sortedWith(compareBy<DspPreset>({ it.isVirtual }, { it.createdForDeviceId != out.id }, { it.order }))
        val remembered = preset(store.byOutput[key(profile, out.id)])
        // A remembered virtual preset never hides a saved one made for this output that arrived later (a cloud sync after
        // the output was first seen): the saved one is what the user set up for it [impl].
        if (remembered != null && !(remembered.isVirtual && created.firstOrNull()?.isVirtual == false)) return remembered
        created.firstOrNull()?.let { store = store.copy(byOutput = store.byOutput + (key(profile, out.id) to it.dspPresetId)); return it }
        val base = when (out.type) {
            "internal", "phone" -> "Android Phone"; "tablet" -> "Android Tablet"
            "usbDAC", "genericUSB" -> out.name.removePrefix("USB-Audio -").trim().ifEmpty { "USB" }
            else -> out.name.ifEmpty { "Output" }
        }
        val p = DspPreset(UUID.randomUUID().toString(), uniqueName(base), out.icon, ts(), 1, profile, DspSettings.DEFAULT, null,
            (store.presets.maxOfOrNull { it.order } ?: -1) + 1, isVirtual = true, createdForDeviceId = out.id)
        store = store.copy(presets = store.presets + p, byOutput = store.byOutput + (key(profile, out.id) to p.dspPresetId))
        return p
    }

    private fun uniqueName(base: String): String {
        val names = store.presets.map { it.name }.toSet()
        if (base !in names) return base
        var i = 2
        while ("$base $i" in names) i++
        return "$base $i"
    }

    /**
     * Moves what was keyed by an output's old Loom id ([old]: remembered presets, device settings, presets created for it)
     * to its ARC id [new]; saved presets go out to the cloud with the new id.
     */
    fun adoptLegacy(old: String, new: String) {
        if (old == new) return
        val suffix = "|$old"
        val moved = store.byOutput.filterKeys { it.endsWith(suffix) }
        val dev = store.devices[old]
        val made = store.presets.filter { it.createdForDeviceId == old }
        if (moved.isEmpty() && dev == null && made.isEmpty()) return
        store = store.copy(
            byOutput = store.byOutput - moved.keys + moved.mapKeys { (k, _) -> k.removeSuffix(suffix) + "|" + new }.filterKeys { it !in store.byOutput },
            devices = if (dev != null) (store.devices - old).let { if (new in it) it else it + (new to dev) } else store.devices,
            presets = store.presets.map { if (it.createdForDeviceId == old && it.isVirtual) it.copy(createdForDeviceId = new) else it },
        )
        made.filter { !it.isVirtual }.forEach { p -> update(p.dspPresetId) { it.copy(createdForDeviceId = new) } }
    }

    /** `selectPreset`: remembered for (profile, output). */
    fun select(profile: String?, out: MuseOutput, presetId: String) {
        store = store.copy(byOutput = store.byOutput + (key(profile, out.id) to presetId))
    }

    /** Unused virtual presets go when the output changes (`_removeUnusedVirtualPresets`): the ones no output points at. */
    fun dropUnusedVirtual(keepId: String?) {
        val used = store.byOutput.values.toSet()
        store = store.copy(presets = store.presets.filter { !it.isVirtual || it.dspPresetId == keepId || it.dspPresetId in used })
    }

    private fun queue(m: JsonObject) { store = store.copy(pending = store.pending + m) }

    private fun queueUpdate(p: DspPreset) = queue(buildJsonObject {
        put("type", "dspPreset.update"); put("timestamp", ts()); put("dspPresetId", p.dspPresetId)
        put("data", MuseJson.encodeToJsonElement(DspPreset.serializer(), p))
    })

    private fun queueEq(e: EqualizerPreset) = queue(buildJsonObject {
        put("type", "equalizerPreset.update"); put("timestamp", ts()); put("equalizerPresetId", e.equalizerPresetId)
        put("data", MuseJson.encodeToJsonElement(EqualizerPreset.serializer(), e))
    })

    /** Edits a preset; a virtual one becomes a saved preset (and syncs from then on) [impl]. */
    fun update(presetId: String, f: (DspPreset) -> DspPreset): DspPreset? {
        val old = preset(presetId) ?: return null
        val n = f(old).copy(isVirtual = false, modificationTime = ts())
        store = store.copy(presets = store.presets.map { if (it.dspPresetId == presetId) n else it })
        queueUpdate(n)
        return n
    }

    /** "New preset": default settings (or [from]'s), for this profile. */
    fun create(name: String, icon: String, profile: String?, output: MuseOutput? = null, from: DspSettings = DspSettings.DEFAULT): DspPreset {
        val p = DspPreset(UUID.randomUUID().toString(), uniqueName(name), icon, ts(), 1, profile, from, null,
            (store.presets.maxOfOrNull { it.order } ?: -1) + 1, false, output?.id, null, null)
        store = store.copy(presets = store.presets + p)
        queueUpdate(p)
        return p
    }

    fun remove(presetId: String) {
        val p = preset(presetId) ?: return
        store = store.copy(presets = store.presets - p, byOutput = store.byOutput.filterValues { it != presetId })
        if (!p.isVirtual) queue(buildJsonObject { put("type", "dspPreset.remove"); put("timestamp", ts()); put("dspPresetId", presetId); put("data", JsonNull) })
    }

    /** Presets EDIT page: new order of the listed presets. */
    fun reorder(ids: List<String>) {
        ids.forEachIndexed { i, id -> if (preset(id)?.order != i) update(id) { it.copy(order = i) } }
    }

    /** "Save EQ preset": the parametric EQ as an equalizer preset, linked from [linkTo]. */
    fun saveEq(name: String, eq: ParametricEqSettings, profile: String?, linkTo: String? = null): EqualizerPreset {
        val e = EqualizerPreset(UUID.randomUUID().toString(), name, profile, 1, eq.withDefaults(), null)
        store = store.copy(eqPresets = store.eqPresets + e)
        queueEq(e)
        linkTo?.let { id -> update(id) { it.copy(equalizerPreset = e.equalizerPresetId) } }
        return e
    }

    fun removeEq(id: String) {
        if (eq(id) == null) return
        store = store.copy(eqPresets = store.eqPresets.filter { it.equalizerPresetId != id })
        queue(buildJsonObject { put("type", "equalizerPreset.remove"); put("timestamp", ts()); put("equalizerPresetId", id); put("data", JsonNull) })
    }

    fun setDevice(outputId: String, d: DeviceSettings) { store = store.copy(devices = store.devices + (outputId to d)) }

    /** One request with the pending rows grouped by preset (the last one wins) and the rows it covers. */
    fun syncRequest(): Pair<JsonObject, List<JsonObject>> {
        val sent = store.pending
        val byId = LinkedHashMap<String, JsonObject>()
        for (m in sent) {
            val id = (m["dspPresetId"] as? JsonPrimitive)?.contentOrNull?.let { "d:$it" } ?: (m["equalizerPresetId"] as? JsonPrimitive)?.contentOrNull?.let { "e:$it" } ?: continue
            byId.remove(id); byId[id] = m
        }
        val body = buildJsonObject {
            put("application", "arc")
            val tok = store.token
            if (tok != null) put("token", tok) else put("token", JsonNull)
            putJsonArray("registryPaths") { add(JsonPrimitive("arc/*")) }
            put("mutations", JsonArray(byId.values.toList()))
        }
        return body to sent
    }

    /** A 2xx reply: drop the sent rows, apply equalizer presets, then DSP presets (upsert / remove), then the token. */
    fun applyReply(reply: JsonObject, sent: List<JsonObject>) {
        var s = store.copy(pending = store.pending.drop(sent.size.coerceAtMost(store.pending.size)).let { rest ->
            // Rows queued while the request ran stay.
            if (store.pending.take(sent.size) == sent) rest else store.pending.filter { it !in sent }
        })
        (reply["equalizerPreset"] as? JsonObject)?.let { e ->
            val upd = (e["updated"] as? JsonArray).orEmpty().mapNotNull { (it as? JsonObject)?.get("data")?.let { d -> runCatching { MuseJson.decodeFromJsonElement(EqualizerPreset.serializer(), d) }.getOrNull() } }
            val rem = idList(e["removed"], "equalizerPresetId").toSet() + upd.map { it.equalizerPresetId }
            s = s.copy(eqPresets = s.eqPresets.filter { it.equalizerPresetId !in rem } + upd)
        }
        (reply["dspPreset"] as? JsonObject)?.let { e ->
            val upd = (e["updated"] as? JsonArray).orEmpty().mapNotNull { (it as? JsonObject)?.get("data")?.let { d -> runCatching { MuseJson.decodeFromJsonElement(DspPreset.serializer(), d) }.getOrNull() } }
            val removed = idList(e["removed"], "dspPresetId").toSet()
            val rem = removed + upd.map { it.dspPresetId }
            s = s.copy(presets = s.presets.filter { it.dspPresetId !in rem } + upd, byOutput = s.byOutput.filterValues { it !in removed })
        }
        (reply["registry"] as? JsonObject)?.let { r ->
            val upd = (r["updated"] as? JsonArray).orEmpty().mapNotNull { o -> (o as? JsonObject)?.let { ((it["path"] as? JsonPrimitive)?.contentOrNull ?: return@mapNotNull null) to (it["value"] ?: JsonNull) } }
            s = s.copy(registry = s.registry - idList(r["removed"], "path").toSet() + upd)
        }
        (reply["token"] as? JsonPrimitive)?.contentOrNull?.let { s = s.copy(token = it) }
        store = s
    }

    companion object {
        /** `DateTime.now().toUtc().toIso8601String()`: microseconds and Z (19.6). */
        val TS: DateTimeFormatter = DateTimeFormatter.ofPattern("yyyy-MM-dd'T'HH:mm:ss.SSSSSS'Z'").withZone(ZoneOffset.UTC)
    }
}
