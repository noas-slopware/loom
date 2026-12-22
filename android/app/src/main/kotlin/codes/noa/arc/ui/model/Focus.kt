package codes.noa.arc.ui.model

import codes.noa.arc.proto.emptyFocusCriteria
import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonElement
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonArray
import kotlinx.serialization.json.contentOrNull
import kotlinx.serialization.json.intOrNull

/**
 * What the Core reads from a list of a `focusCriteria`: items of its own histograms, `{value, count}`, with the value as the
 * QueryInfo gave it ([core] `HistogramExtensions.To*Histograms`). Anything else in the list is dropped without an error.
 */
private fun histogram(key: String, values: Collection<String>) = buildJsonArray {
    for (v in values) add(JsonObject(mapOf("value" to when (key) {
        "requireGenres" -> JsonObject(mapOf("name" to JsonPrimitive(v)))
        "requirePerformers", "requireComposers", "requireProduction", "requireLocations" -> JsonObject(mapOf("id" to JsonPrimitive(v)))
        "requireSampleRates", "requireBitsPerSample" -> JsonPrimitive(v.toIntOrNull() ?: 0)
        else -> JsonPrimitive(v)
    }, "count" to JsonPrimitive(0))))
}

/** The Core's `NullDate.ToBinary`. */
private fun packedDate(year: Int, month: Int, day: Int) = JsonPrimitive((year shl 16) or (month shl 8) or day)

/** One checkbox row of a Focus section: "Name (count)"; [value] is what the criteria carry. */
data class FocusRow(val value: String, val label: String, val count: Int)
/** A Focus section with the Core's live histogram (arc-ux.md round 2 "Focus sheet"). */
data class FocusSection(val key: String, val title: String, val rows: List<FocusRow>)

/**
 * The album browser's Focus as the sheet edits it. Turned into `focusCriteria` (doc 5.1): histogram items in the lists,
 * packed dates, plain integers for most played / played / added in the last.
 */
data class FocusState(
    val genres: Set<String> = emptySet(), val performers: Set<String> = emptySet(), val composers: Set<String> = emptySet(),
    val production: Set<String> = emptySet(), val labels: Set<String> = emptySet(), val types: Set<String> = emptySet(),
    val locations: Set<String> = emptySet(), val fromYear: Int? = null, val toYear: Int? = null,
    val mostPlayed: Int? = null, val playedDays: Int? = null, val addedDays: Int? = null,
    val live: Boolean = false, val compilation: Boolean = false, val mqa: Boolean = false, val pick: Boolean = false, val bootleg: Boolean = false,
    /** Two-rings icon: any (Or, mode 1) instead of all (And, 0). */
    val genresAny: Boolean = false, val performersAny: Boolean = false,
) {
    val count: Int get() = genres.size + performers.size + composers.size + production.size + labels.size + types.size + locations.size +
        listOfNotNull(fromYear ?: toYear, mostPlayed, playedDays, addedDays).size + listOf(live, compilation, mqa, pick, bootleg).count { it }
    val active get() = count > 0

    fun criteria(): JsonObject {
        val m = LinkedHashMap<String, JsonElement>(emptyFocusCriteria())
        for ((key, values) in listOf("requireGenres" to genres, "requirePerformers" to performers, "requireComposers" to composers,
            "requireProduction" to production, "requireLabels" to labels, "requireTypes" to types, "requireLocations" to locations)) m[key] = histogram(key, values)
        m["genresMode"] = JsonPrimitive(if (genresAny) 1 else 0); m["performersMode"] = JsonPrimitive(if (performersAny) 1 else 0)
        fromYear?.let { m["minDate"] = packedDate(it, 0, 0) }
        toYear?.let { m["maxDate"] = packedDate(it, 12, 31) }
        mostPlayed?.let { m["requireInTheMostPlayedN"] = JsonPrimitive(it) }
        playedDays?.let { m["requirePlayedInLastNDays"] = JsonPrimitive(it) }
        addedDays?.let { m["requireImportedInLastNDays"] = JsonPrimitive(it) }
        if (live) m["requireIsLive"] = JsonPrimitive(true)
        if (compilation) m["requireIsCompilation"] = JsonPrimitive(true)
        if (mqa) m["requireIsMqa"] = JsonPrimitive(true)
        if (pick) m["requireIsPick"] = JsonPrimitive(true)
        if (bootleg) m["requireIsBootleg"] = JsonPrimitive(true)
        return JsonObject(m)
    }

    companion object {
        val MOST_PLAYED = listOf(25, 50, 100, 250, 500, 1000)
        /** ARC's spans in days ([app] `DayRangeOption`). */
        val PERIODS = listOf("Day" to 1, "Week" to 7, "Month" to 31, "3 Months" to 93, "6 Months" to 182, "Year" to 365, "All time" to 7300)
    }
}

/** The sections of a `/focus/albumbrowser` reply in the sheet's order, and its total. */
data class FocusInfoUi(val total: Int, val sections: List<FocusSection>, val liveCount: Int = 0, val compilationCount: Int = 0, val mqaCount: Int = 0,
                       val pickCount: Int = 0, val bootlegCount: Int = 0) {
    companion object {
        fun parse(o: JsonObject): FocusInfoUi {
            fun rows(key: String): List<FocusRow> = (o[key] as? JsonArray).orEmpty().mapNotNull { e ->
                val r = e as? JsonObject ?: return@mapNotNull null
                val count = (r["count"] as? JsonPrimitive)?.intOrNull ?: 0
                fun JsonObject.text(k: String) = (this[k] as? JsonPrimitive)?.contentOrNull
                when (val v = r["value"]) {   // a genre by its name, people and storage locations by their id
                    is JsonObject -> v.text("name")?.let { FocusRow(v.text("id") ?: it, v.text("localizedName") ?: it, count) }
                    is JsonPrimitive -> v.contentOrNull?.let { FocusRow(it, it, count) }
                    else -> null
                }
            }
            fun n(k: String) = (o[k] as? JsonPrimitive)?.intOrNull ?: 0
            return FocusInfoUi(n("totalCount"), listOf(
                FocusSection("genres", "Genres", rows("genres")), FocusSection("performers", "Performers", rows("performers")),
                FocusSection("composers", "Composers", rows("composers")), FocusSection("production", "Production", rows("production")),
                FocusSection("albumType", "Album Type", rows("albumType")), FocusSection("labels", "Labels", rows("labels")),
                FocusSection("storageLocations", "Storage Locations", rows("storageLocations")),
            ), n("isLiveCount"), n("isCompilationCount"), n("isMqaCount"), n("isPickCount"), n("isBootlegCount"))
        }
    }
}

/**
 * Focus of the Artists, Tracks, Composers and Compositions browsers: the histogram sections their `/focus/<x>browser`
 * reply carries ([core] `*QueryInfoExtensions`), each mapped to its criteria key ([core] `*QueryCriteriaHelpers`).
 */
data class GenericFocus(val kind: String, val picks: Map<String, Set<String>> = emptyMap()) {
    val count get() = picks.values.sumOf { it.size }
    val active get() = count > 0
    fun toggle(section: String, value: String): GenericFocus {
        val cur = picks[section].orEmpty()
        return copy(picks = picks + (section to (if (value in cur) cur - value else cur + value)))
    }
    fun criteria(): JsonObject {
        val m = LinkedHashMap<String, JsonElement>(emptyFocusCriteria())
        for ((section, values) in picks) {
            val key = SECTIONS[kind]?.firstOrNull { it.first == section }?.second ?: continue
            if (values.isNotEmpty()) m[key] = histogram(key, values)
        }
        return JsonObject(m)
    }

    companion object {
        /** (reply key, criteria key, title) per browser, in the sheet's order. */
        val SECTIONS: Map<String, List<Triple<String, String, String>>> = mapOf(
            "track" to listOf(Triple("allGenres", "requireGenres", "Genres"), Triple("performers", "requirePerformers", "Performers"),
                Triple("composers", "requireComposers", "Composers"), Triple("production", "requireProduction", "Production"),
                Triple("fileFormat", "requireFormats", "Format"), Triple("sampleRate", "requireSampleRates", "Sample Rate"),
                Triple("bitsPerSample", "requireBitsPerSample", "Bit Depth"), Triple("locations", "requireLocations", "Storage Locations")),
            "artist" to listOf(Triple("toplevelGenres", "requireGenres", "Genres"), Triple("countries", "requireCountries", "Countries"),
                Triple("types", "requireTypes", "Type"), Triple("locations", "requireLocations", "Storage Locations")),
            "composer" to listOf(Triple("allGenres", "requireGenres", "Genres"), Triple("periods", "requirePeriods", "Periods"),
                Triple("countries", "requireCountries", "Countries"), Triple("birthPlaces", "requireBirthPlaces", "Birth Places"),
                Triple("deathPlaces", "requireDeathPlaces", "Death Places"), Triple("locations", "requireLocations", "Storage Locations")),
            "composition" to listOf(Triple("composers", "requireComposers", "Composers"), Triple("forms", "requireForms", "Forms"),
                Triple("instrumentations", "requireInstrumentations", "Instrumentations"), Triple("periods", "requirePeriods", "Periods"),
                Triple("locations", "requireLocations", "Storage Locations")),
        )

        /** The sections of a `/focus/<kind>browser` reply in the sheet's order (empty ones left out) and its total. */
        fun parse(kind: String, o: JsonObject): FocusInfoUi {
            val all = FocusInfoUi.parse(JsonObject(emptyMap()))
            fun rows(key: String): List<FocusRow> = FocusInfoUi.parse(JsonObject(mapOf("genres" to (o[key] ?: JsonArray(emptyList()))))).sections.first().rows
            val total = (o["totalCount"] as? JsonPrimitive)?.intOrNull ?: all.total
            // Sample rates and bit depths come as numbers: "44.1 kHz", "24 bit".
            fun label(k: String, r: FocusRow) = when (k) {
                "sampleRate" -> r.value.toIntOrNull()?.let { if (it % 1000 == 0) "${it / 1000} kHz" else "%.1f kHz".format(java.util.Locale.ROOT, it / 1000.0) } ?: r.label
                "bitsPerSample" -> r.value.toIntOrNull()?.let { "$it bit" } ?: r.label
                else -> r.label
            }
            return FocusInfoUi(total, SECTIONS[kind].orEmpty().map { (k, _, t) -> FocusSection(k, t, rows(k).map { r -> r.copy(label = label(k, r)) }) }.filter { it.rows.isNotEmpty() })
        }
    }
}
