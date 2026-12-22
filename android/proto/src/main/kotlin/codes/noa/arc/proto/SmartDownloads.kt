package codes.noa.arc.proto

import kotlin.math.ceil

/** Smart Downloads, the app side (docs/arc-protocol.md 17.4): what to ask the Core for and when. */
object SmartDownloads {
    const val GIB = 1L shl 30
    /** `roonmobile.download_manager.out_of_storage_threshold` default, MiB. */
    const val BUFFER_MIB = 5120L
    const val MIN_BUDGET = 5L * GIB
    const val INTERVAL_MS = 15 * 60 * 1000L

    fun buffer(): Long = BUFFER_MIB shl 20
    /** Available capacity: free space minus the buffer. */
    fun capacity(freeBytes: Long) = freeBytes - buffer()
    /** `validateOperationalStorageCapacityRequirements`: at least 5 GiB above the buffer ("at least 10 GB of free space"). */
    fun canRun(freeBytes: Long) = capacity(freeBytes) >= MIN_BUDGET
    /** The free space the warning names: buffer + 5 GiB. */
    fun requiredFree(): Long = buffer() + MIN_BUDGET
    /** `availableStorageBytes` sent (`remainingMediaStorageCapacity`): min(budget, capacity) minus what Smart Downloads use; negative = remove. */
    fun available(budget: Long, freeBytes: Long, smartBytes: Long): Long = minOf(budget, capacity(freeBytes)) - smartBytes

    /** Slider range (17.4): 5 GiB up to what Smart Downloads could use (capacity plus what they hold). */
    fun sliderMax(freeBytes: Long, smartBytes: Long) = maxOf(MIN_BUDGET, capacity(freeBytes) + smartBytes)

    /**
     * Slider position 0..1 to bytes: ARC's non-linear `pow(x, 20/7)` curve over min..max; rounded to whole GB below 100 GB
     * and to 10 GB above [inf for the steps].
     */
    fun sliderValue(x: Double, max: Long): Long {
        val v = MIN_BUDGET + Math.pow(x.coerceIn(0.0, 1.0), 20.0 / 7.0) * (max - MIN_BUDGET)
        val step = if (v < 100.0 * GIB) GIB else 10 * GIB
        return (Math.round(v / step) * step).coerceIn(MIN_BUDGET, maxOf(MIN_BUDGET, max))
    }
    fun sliderPosition(bytes: Long, max: Long): Double =
        if (max <= MIN_BUDGET) 0.0 else Math.pow(((bytes - MIN_BUDGET).toDouble() / (max - MIN_BUDGET)).coerceIn(0.0, 1.0), 7.0 / 20.0)

    /** Environment rules: Wi-Fi, not paused, no manual download waiting, charging or >= 20 % (checked in the background only). */
    fun allowed(wifi: Boolean, paused: Boolean, manualQueued: Boolean, background: Boolean, charging: Boolean, battery: Double): Boolean =
        wifi && !paused && !manualQueued && (!background || charging || battery >= 0.2)

    /** "<N> days of music": budget over the library's bytes per second at the quality; rounded up [inf]. */
    fun durationSeconds(budget: Long, bytesPerSecond: Double): Double = if (bytesPerSecond > 0) budget / bytesPerSecond else 0.0

    fun durationLabel(seconds: Double): String {
        val hours = seconds / 3600
        return if (hours < 48) { val h = ceil(hours).toInt(); "$h ${if (h == 1) "hour" else "hours"} of music" }
        else { val d = ceil(hours / 24).toInt(); "$d days of music" }
    }

    /** The 23 tiers of `_durationRelationDescription` (hours, two texts each; 17.4). */
    val TIERS: List<Pair<Int, List<String>>> = listOf(
        1 to listOf("🚗 Enough music for a drive from San Francisco to Palo Alto", "🚂 Enough music for a train journey from London to Oxford"),
        2 to listOf("🚂 Enough music for a train journey from Washington DC to Philadelphia", "⛵️ Enough music for a sail from Porto to the Douro valley"),
        4 to listOf("🧩 Enough music to complete a 1000-piece jigsaw puzzle", "🎒 Enough time for a 10 mile hike"),
        8 to listOf("🛩️ Enough music for a flight from Paris to Mombasa", "🛩️ Enough music for a flight from New York to London"),
        12 to listOf("🚂 Enough music for a train journey from Madrid to Marseille", "🛩️ Enough music for a flight from San Francisco to Tokyo"),
        16 to listOf("🚗 Enough music for a drive from Vancouver to San Francisco", "🚂 Enough music for a train journey from Paris to Budapest"),
        20 to listOf("🛩️ Enough time for the world's longest nonstop flight (New York to Singapore)", "🚗 Enough for a nonstop drive from Los Angeles to Chicago"),
        24 to listOf("🚗 Enough music for a nonstop drive from Chicago to Phoenix", "🚗 Enough music for a nonstop drive from Berlin to Istanbul"),
        48 to listOf("🛩️ Enough music for a hypothetical flight around the world", "🚗 Enough music for a drive from Rio de Janeiro to Asunción"),
        72 to listOf("🚗 Enough music for a drive from Nordkapp to Gibraltar", "🏺 Enough music to learn the basics of pottery"),
        96 to listOf("🚗 Enough music for a leisurely drive from Bogotá to Lima", "⛵️ Enough music for a sail from Los Angeles to Cabo San Lucas"),
        120 to listOf("🚗 Enough music for a scenic drive from Scotland to Greece", "🧘🏽 Enough music to soundtrack a yoga retreat"),
        144 to listOf("🏡 Enough time to build an elaborate treehouse", "🚂 Enough music to travel the entire Trans-Siberian Railway"),
        168 to listOf("⛵️ Enough time for a sail across the Atlantic", "🚗 Enough music for a drive from Portugal to Siberia"),
        336 to listOf("🏖️ Enough time for a long, well deserved vacation", "🤸🏼 Enough time to learn the basics of capoeira"),
        504 to listOf("🎨 Enough time to get the gist of watercolor painting", "🗽 Enough time to weld a metal sculpture"),
        720 to listOf("📖 Enough time to write a novella", "🥶 Enough time to get lost in Alaska"),
        2160 to listOf("📝 Enough time to become pretty decent at forgery", "⛺️ Enough time to send your kids to summer camp"),
        4320 to listOf("📖 Enough time to write your first great novel", "🚂 Enough time to traverse the entire global railway system"),
        8760 to listOf("👟 Enough time to walk from Cape Town to Magadan, Russia", "🎤 Enough time to watch every Beatles show in Hamburg"),
        17520 to listOf("🚗 Enough time to drive around the Earth multiple times", "🗣️ Enough time to become fluent in a new language"),
        43800 to listOf("🌴 Enough time for a cork tree to mature for harvest", "👽 Enough time to fly to Mars and back"),
        87600 to listOf("🕰️ Enough music for a lifetime", "🛸 Enough time to space travel to Pluto"),
    )

    /** The fun line: from the longest tier down, the first strictly shorter than [seconds] (else the first); [pick] 0 or 1. */
    fun funLine(seconds: Double, pick: Int): String {
        val t = TIERS.lastOrNull { it.first * 3600.0 < seconds } ?: TIERS.first()
        return t.second[pick.coerceIn(0, 1)]
    }
}
