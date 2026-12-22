package codes.noa.arc.proto

import kotlinx.serialization.SerialName
import kotlinx.serialization.Serializable
import kotlinx.serialization.json.Json
import kotlinx.serialization.json.JsonElement
import kotlinx.serialization.json.JsonNull
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.contentOrNull
import kotlinx.serialization.json.doubleOrNull
import kotlinx.serialization.json.jsonArray
import kotlinx.serialization.json.jsonObject

/*
 * MUSE settings, presets and the OPRA headphone EQ database (docs/arc-protocol.md 19.1, 19.4, 19.5). The JSON is
 * ARC's own (the cloud keeps it, `POST /2/arc/sync`), so keys and enum strings are the wire ones, nulls are written
 * (unset values are `null` on the wire = the block's default, live check of 19.6) and unknown keys are kept out.
 */

/** JSON for MUSE objects: nulls written, as ARC's cloud copy has them. */
val MuseJson = Json { ignoreUnknownKeys = true; explicitNulls = true; encodeDefaults = true; coerceInputValues = true; isLenient = true }

@Serializable data class DsdSettings(
    @SerialName("dsd_to_pcm_filter") val filter: String? = null,
    @SerialName("dsd_to_pcm_gain_db") val gainDb: Double? = null,
    val modulator: String? = null,
) {
    fun withDefaults() = DsdSettings(filter ?: "lowpass_30KHz", gainDb ?: 6.0, modulator ?: "5th_order_clans")
}

@Serializable data class SrcSettings(
    val mode: String? = null,
    @SerialName("sample_rate") val sampleRate: Int? = null,
    val filter: String? = null,
) {
    fun withDefaults() = SrcSettings(mode ?: "for_compatibility_only", sampleRate ?: 44100, filter ?: "minimum_phase_precise")
}

@Serializable data class BalanceSettings(
    @SerialName("is_enabled") val enabled: Boolean? = null,
    @SerialName("channel_gain_db") val channelGainDb: List<Double>? = null,
    @SerialName("mono_mode") val mono: Boolean? = null,
) {
    fun withDefaults() = BalanceSettings(enabled ?: false, (channelGainDb ?: listOf(0.0, 0.0)).let { if (it.size >= 2) it.take(2) else listOf(0.0, 0.0) }, mono ?: false)
    val left get() = channelGainDb?.getOrNull(0) ?: 0.0
    val right get() = channelGainDb?.getOrNull(1) ?: 0.0
}

@Serializable data class HeadroomSettings(
    val mode: String? = null,
    @SerialName("manual_gain_db") val manualGainDb: Double? = null,
) {
    fun withDefaults() = HeadroomSettings(mode ?: "auto", manualGainDb ?: -3.0)
}

@Serializable data class LevelingSettings(
    @SerialName("is_enabled") val enabled: Boolean? = null,
    val mode: String? = null,
    @SerialName("default_gain_db") val defaultGainDb: Double? = null,
    @SerialName("target_level_db") val targetLevelDb: Double? = null,
) {
    fun withDefaults() = LevelingSettings(enabled ?: false, mode ?: "auto", defaultGainDb ?: -5.0, targetLevelDb ?: -14.0)
}

@Serializable data class CrossfeedSettings(
    @SerialName("is_enabled") val enabled: Boolean? = null,
    @SerialName("feed_level_db") val feedLevelDb: Double? = null,
    val frequency: Double? = null,
) {
    fun withDefaults() = CrossfeedSettings(enabled ?: false, feedLevelDb ?: 6.0, frequency ?: 700.0)
}

/** An int on the wire that also reads `100.0` (another client may write it as a double). */
object LenientInt : kotlinx.serialization.KSerializer<Int> {
    override val descriptor = kotlinx.serialization.descriptors.PrimitiveSerialDescriptor("LenientInt", kotlinx.serialization.descriptors.PrimitiveKind.INT)
    override fun serialize(encoder: kotlinx.serialization.encoding.Encoder, value: Int) = encoder.encodeInt(value)
    override fun deserialize(decoder: kotlinx.serialization.encoding.Decoder): Int {
        val j = decoder as? kotlinx.serialization.json.JsonDecoder ?: return decoder.decodeInt()
        return (j.decodeJsonElement() as? JsonPrimitive)?.contentOrNull?.toDoubleOrNull()?.toInt() ?: 0
    }
}

object LenientNullableInt : kotlinx.serialization.KSerializer<Int?> {
    override val descriptor = kotlinx.serialization.descriptors.PrimitiveSerialDescriptor("LenientNullableInt", kotlinx.serialization.descriptors.PrimitiveKind.INT)
    @OptIn(kotlinx.serialization.ExperimentalSerializationApi::class)
    override fun serialize(encoder: kotlinx.serialization.encoding.Encoder, value: Int?) { if (value == null) encoder.encodeNull() else encoder.encodeInt(value) }
    override fun deserialize(decoder: kotlinx.serialization.encoding.Decoder): Int? {
        val j = decoder as? kotlinx.serialization.json.JsonDecoder ?: return decoder.decodeInt()
        return (j.decodeJsonElement() as? JsonPrimitive)?.contentOrNull?.toDoubleOrNull()?.toInt()
    }
}

@Serializable data class EqBand(
    val type: String = "peak_dip",
    @SerialName("is_enabled") val enabled: Boolean? = true,
    /** Hz, an int on the wire (19.1). */
    @Serializable(with = LenientInt::class) val frequency: Int = 1000,
    @SerialName("gain_db") val gainDb: Double? = 0.0,
    val q: Double? = 1.0,
    /** dB per octave for low/high pass, an int on the wire. */
    @Serializable(with = LenientNullableInt::class) val slope: Int? = 6,
) {
    fun withDefaults() = EqBand(type, enabled ?: true, frequency, gainDb ?: 0.0, q ?: 1.0, slope ?: 6)
}

@Serializable data class ParametricEqSettings(
    @SerialName("is_enabled") val enabled: Boolean? = null,
    @SerialName("gain_db") val gainDb: Double? = null,
    val bands: List<EqBand>? = null,
) {
    fun withDefaults() = ParametricEqSettings(enabled ?: false, gainDb ?: 0.0, (bands ?: DEFAULT_BANDS).map { it.withDefaults() })
    companion object {
        /** The 5 default bands (19.1). */
        val DEFAULT_BANDS = listOf(EqBand("low_shelf", true, 100), EqBand("peak_dip", true, 200), EqBand("peak_dip", true, 1000),
            EqBand("peak_dip", true, 2000), EqBand("high_shelf", true, 6000))
    }
}

@Serializable data class HeadphoneEqSettings(
    @SerialName("is_enabled") val enabled: Boolean? = null,
    val repositoryUrl: String? = null,
    val vendor: JsonElement? = null,
    val product: JsonElement? = null,
    val equalizer: JsonElement? = null,
) {
    fun withDefaults() = copy(enabled = enabled ?: false, repositoryUrl = repositoryUrl ?: OPRA_DEFAULT_BASE)
    /** The chosen OPRA equalizer as parametric settings (19.3.3), or null. */
    fun parameters(): ParametricEqSettings? = equalizer?.let { Opra.parametersOf(it) }
    val productName: String? get() = product?.let { Opra.nameOf(it) }
    val vendorName: String? get() = vendor?.let { Opra.nameOf(it) }
}

const val OPRA_DEFAULT_BASE = "https://opra.roonlabs.net/"

/** ARC's `DSPSettings` (19.1). */
@Serializable data class DspSettings(
    val dsd: DsdSettings? = null,
    @SerialName("sample_rate_conversion") val src: SrcSettings? = null,
    val balance: BalanceSettings? = null,
    @SerialName("headroom_management") val headroom: HeadroomSettings? = null,
    @SerialName("volume_leveling") val leveling: LevelingSettings? = null,
    val crossfeed: CrossfeedSettings? = null,
    @SerialName("parametric_eq") val peq: ParametricEqSettings? = null,
    @SerialName("headphone_eq") val hpeq: HeadphoneEqSettings? = null,
) {
    /** Every block and value filled from ARC's defaults (`withDefaults`; null = default). */
    fun withDefaults() = DspSettings((dsd ?: DsdSettings()).withDefaults(), (src ?: SrcSettings()).withDefaults(), (balance ?: BalanceSettings()).withDefaults(),
        (headroom ?: HeadroomSettings()).withDefaults(), (leveling ?: LevelingSettings()).withDefaults(), (crossfeed ?: CrossfeedSettings()).withDefaults(),
        (peq ?: ParametricEqSettings()).withDefaults(), (hpeq ?: HeadphoneEqSettings()).withDefaults())

    private val d: DspSettings get() = withDefaults()
    val hpeqOn: Boolean get() { val h = d.hpeq!!; return h.enabled == true && h.parameters() != null }
    val balanceOn: Boolean get() = d.balance!!.let { it.enabled == true && (it.mono == true || it.left != 0.0 || it.right != 0.0) }

    /** Whether any block changes the signal (headroom alone does not: it only comes with other blocks). */
    fun anyEnabled(): Boolean {
        val s = d
        return s.peq!!.enabled == true || hpeqOn || s.crossfeed!!.enabled == true || s.leveling!!.enabled == true || balanceOn ||
            s.src!!.mode != "for_compatibility_only"
    }

    /** Headroom attenuation in dB, positive (19.3.9). */
    fun headroomDb(): Double {
        val s = d
        val h = s.headroom!!
        return when (h.mode) {
            "off" -> 0.0
            "manual" -> maxOf(0.0, -(h.manualGainDb ?: -3.0))
            else -> {
                val peqOn = s.peq!!.enabled == true
                if (peqOn || hpeqOn) {
                    var m = 0.0
                    if (peqOn) m = maxOf(0.0, s.peq.bands!!.filter { it.enabled != false }.maxOfOrNull { it.gainDb ?: 0.0 } ?: 0.0) + (s.peq.gainDb ?: 0.0)
                    if (hpeqOn) {
                        val p = s.hpeq!!.parameters()!!
                        m = maxOf(m, p.bands!!.filter { it.enabled != false }.maxOfOrNull { it.gainDb ?: 0.0 } ?: 0.0) + (p.gainDb ?: 0.0)
                    }
                    maxOf(3.0, maxOf(0.0, m))
                } else if (s.crossfeed!!.enabled == true) 0.5 else 0.0
            }
        }
    }

    fun encode(): String = MuseJson.encodeToString(serializer(), this)

    companion object {
        val DEFAULT = DspSettings().withDefaults()
        fun parse(s: String): DspSettings = MuseJson.decodeFromString(serializer(), s)
    }
}

/** Volume leveling gain g in dB (19.3.5) from the Core's playback info; null gain data = the "unknown" setting. */
fun levelingGainDb(l: LevelingSettings, gainDb: Double?, peakDb: Double?): Pair<Double, Boolean> {
    val target = l.targetLevelDb ?: -14.0
    if (gainDb == null) return (l.defaultGainDb ?: -5.0) to true
    var g = gainDb + target + 23.0
    val pk = peakDb ?: 0.0
    if (g > 0 && g > -pk) g = -pk   // a boost never lifts the peak above 0 dBFS
    return g to false
}

/** ARC's `DSPPreset` (19.4), keys in `_$DSPPresetToJson` order. */
@Serializable data class DspPreset(
    val dspPresetId: String,
    val name: String,
    val icon: String = "headphones",
    val modificationTime: String? = null,
    val version: Int = 1,
    val profileId: String? = null,
    val dspSettings: DspSettings = DspSettings.DEFAULT,
    val restorePointSettings: DspSettings? = null,
    val order: Int = 0,
    val isVirtual: Boolean = false,
    val createdForDeviceId: String? = null,
    val equalizerPreset: String? = null,
    val restorePointEqPreset: String? = null,
)

/** ARC's `EqualizerPreset` (19.4). */
@Serializable data class EqualizerPreset(
    val equalizerPresetId: String,
    val name: String,
    val profileId: String? = null,
    val version: Int = 1,
    val equalizerSettings: ParametricEqSettings = ParametricEqSettings().withDefaults(),
    val restorePointSettings: ParametricEqSettings? = null,
)

/** Preset icons (wire strings, 19.4). */
val PRESET_ICONS = listOf("headphones", "earbuds", "speaker", "smartSpeaker", "car1", "car2", "usbDAC", "genericBluetooth", "usbDrive", "phone",
    "tablet", "chromecast", "airplay", "hdmi", "custom")

/** Per output device settings (`DeviceSettings`, 19.1). */
@Serializable data class DeviceSettings(
    @SerialName("max_pcm_sample_rate") val maxPcmRate: Int? = null,
    @SerialName("max_dsd_sample_rate") val maxDsdRate: Int? = null,
    @SerialName("dsd_playback_strategy") val dsdStrategy: String? = null,
)

// ---- OPRA (19.5) -------------------------------------------------------------------------------------------

/** One line of `database_v1.jsonl`: top-level `type` and `id`, everything else under `data`. */
data class OpraObject(val type: String, val id: String, val data: JsonObject, val raw: JsonObject) {
    fun str(k: String): String? = (data[k] as? JsonPrimitive)?.contentOrNull
}

class OpraDatabase(val vendors: List<OpraObject>, val products: List<OpraObject>, val eqs: List<OpraObject>) {
    private val productsByVendor = products.groupBy { it.str("vendor_id") }
    private val eqsByProduct = eqs.groupBy { it.str("product_id") }
    fun vendor(id: String?) = vendors.firstOrNull { it.id == id }
    fun productsOf(vendorId: String) = productsByVendor[vendorId].orEmpty().sortedBy { it.str("name")?.lowercase() }
    fun eqsOf(productId: String) = eqsByProduct[productId].orEmpty()
    /** "Search by model name or manufacturer": vendor and product names, case-insensitive. */
    fun search(q: String): List<OpraObject> {
        val t = q.trim().lowercase()
        if (t.isEmpty()) return emptyList()
        val vendorHits = vendors.filter { it.str("name")?.lowercase()?.contains(t) == true }.map { it.id }.toSet()
        return products.filter { p -> p.str("name")?.lowercase()?.contains(t) == true || p.str("vendor_id") in vendorHits }
            .sortedBy { it.str("name")?.lowercase() }
    }

    companion object {
        fun parse(text: String): OpraDatabase {
            val v = ArrayList<OpraObject>(); val p = ArrayList<OpraObject>(); val e = ArrayList<OpraObject>()
            for (line in text.lineSequence()) {
                if (line.isBlank()) continue
                val o = runCatching { MuseJson.parseToJsonElement(line).jsonObject }.getOrNull() ?: continue
                val type = (o["type"] as? JsonPrimitive)?.contentOrNull ?: continue
                val id = (o["id"] as? JsonPrimitive)?.contentOrNull ?: continue
                val data = o["data"] as? JsonObject ?: JsonObject(emptyMap())
                val obj = OpraObject(type, id, data, o)
                when (type) { "vendor" -> v += obj; "product" -> p += obj; "eq" -> e += obj }
            }
            return OpraDatabase(v.sortedBy { it.str("name")?.lowercase() }, p, e)
        }

        /** `<base>/<relative path>` joined with one slash (`_getFullUrl`). */
        fun url(base: String, rel: String?): String? = rel?.let { base.trimEnd('/') + "/" + it.trimStart('/') }
    }
}

object Opra {
    /** An OPRA eq object (the line, or its `data`) as parametric settings (19.3.3): frequency truncated to int. */
    fun parametersOf(eq: JsonElement): ParametricEqSettings? {
        val o = eq as? JsonObject ?: return null
        val params = ((o["data"] as? JsonObject)?.get("parameters") ?: o["parameters"]) as? JsonObject ?: return null
        val bands = (params["bands"] as? kotlinx.serialization.json.JsonArray)?.mapNotNull { b ->
            val bo = b as? JsonObject ?: return@mapNotNull null
            fun d(k: String) = (bo[k] as? JsonPrimitive)?.doubleOrNull
            val f = d("frequency") ?: return@mapNotNull null
            EqBand((bo["type"] as? JsonPrimitive)?.contentOrNull ?: "peak_dip", true, f.toInt(), d("gain_db") ?: 0.0, d("q") ?: 1.0, d("slope")?.toInt() ?: 6)
        } ?: return null
        return ParametricEqSettings(true, (params["gain_db"] as? JsonPrimitive)?.doubleOrNull ?: 0.0, bands)
    }

    fun nameOf(e: JsonElement): String? {
        val o = e as? JsonObject ?: return null
        return ((o["data"] as? JsonObject)?.get("name") as? JsonPrimitive)?.contentOrNull ?: (o["name"] as? JsonPrimitive)?.contentOrNull
    }

    fun authorOf(e: JsonElement): String? {
        val o = e as? JsonObject ?: return null
        return ((o["data"] as? JsonObject)?.get("author") as? JsonPrimitive)?.contentOrNull ?: (o["author"] as? JsonPrimitive)?.contentOrNull
    }

    fun idOf(e: JsonElement?): String? = ((e as? JsonObject)?.get("id") as? JsonPrimitive)?.contentOrNull
}

/** `JsonNull` helper for code building settings by hand. */
val NoJson: JsonElement = JsonNull

/** Reads `[...]` of strings ("removed" lists in the cloud reply may be ids or objects, 19.8 point 6). */
fun idList(e: JsonElement?, key: String): List<String> = (e as? kotlinx.serialization.json.JsonArray)?.mapNotNull {
    (it as? JsonPrimitive)?.contentOrNull ?: ((it as? JsonObject)?.get(key) as? JsonPrimitive)?.contentOrNull
} ?: emptyList()

@Suppress("unused") private fun JsonElement.arr() = jsonArray
