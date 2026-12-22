package codes.noa.arc.ui.model

import kotlinx.serialization.builtins.serializer

/**
 * My library browsers as ARC has them (arc-ux.md round 3): the Core sends every sort as its own id list
 * (`page.<x>browser.items.sorted.<key>`) and the text filter keys; the app picks a list, may flip it, filters it
 * (Classical only, the text filter) and draws the rows from the objects (`/metadata`, `/tracks`), a window at a time.
 */
data class SortOption(
    val key: String, val label: String,
    /** The Core's list in the other direction, when it sends one (`most_played_ascending`, `album_count_ascending`). */
    val otherKey: String? = null,
    /** Whether the Core's [key] list runs ascending (A to Z) rather than most / newest first. */
    val ascending: Boolean = true,
)

object BrowserSorts {
    const val RANDOM = "random"

    /** SORT BY entries in ARC's order (albums_sort, lib_Artists_sort, lib_Tracks_sort, lib_Composers_sort, comp_sort, pl_sort). */
    fun options(kind: String): List<SortOption> = when (kind) {
        "album" -> listOf(SortOption("album_artist", "Artist"), SortOption("most_played", "Most played", "most_played_ascending", false),
            SortOption("date_added", "Date added", ascending = false), SortOption("date", "Date", ascending = false),
            SortOption("album_title", "Album title"), SortOption(RANDOM, "Random"))
        "artist" -> listOf(SortOption("name", "Artist name"), SortOption("most_played", "Most played", "most_played_ascending", false),
            SortOption("album_count", "Album count", "album_count_ascending", false))
        "track" -> listOf(SortOption("album_artist", "Artist"), SortOption("album_title", "Album title"), SortOption("track_title", "Track title"),
            SortOption("most_played", "Most played", ascending = false))
        "composer" -> listOf(SortOption("name", "Composer name"), SortOption("most_played", "Most played", "most_played_ascending", false),
            SortOption("composition_count", "Composition count", "composition_count_ascending", false))
        "composition" -> listOf(SortOption("composer_name", "Composer name"), SortOption("date", "Date"), SortOption("composition_title", "Composition title"))
        "playlists" -> listOf(SortOption("name", "Name"), SortOption("track_count", "Track count", ascending = false),
            SortOption("length", "Length", ascending = false), SortOption("date_modified", "Date modified", ascending = false))
        "downloads" -> listOf(SortOption("date_downloaded", "Date downloaded", ascending = false), SortOption("file_size", "File size", ascending = false),
            SortOption("download_format", "Download format"))
        else -> emptyList()
    }

    /** ARC's defaults (`*BrowserPreferences`): albums and tracks by artist, playlists by date modified, the rest by name. */
    fun default(kind: String): String = when (kind) { "playlists" -> "date_modified"; else -> options(kind).firstOrNull()?.key ?: "" }

    /** Composers and Compositions have the Classical only switch, on by default. */
    fun hasClassicalOnly(kind: String) = kind == "composer" || kind == "composition"
}

/** One browser's remembered choices: sort, flipped direction, Classical only. */
data class BrowserPrefs(val sort: String, val flipped: Boolean = false, val classicalOnly: Boolean = true) {
    fun isAscending(kind: String): Boolean = (BrowserSorts.options(kind).firstOrNull { it.key == sort }?.ascending ?: true) != flipped

    companion object {
        fun of(kind: String, saved: Map<String, String>): BrowserPrefs = BrowserPrefs(
            sort = saved["$kind.sort"]?.takeIf { s -> BrowserSorts.options(kind).any { it.key == s } } ?: BrowserSorts.default(kind),
            flipped = saved["$kind.flipped"] == "true", classicalOnly = saved["$kind.classical"] != "false")
        fun save(kind: String, p: BrowserPrefs): Map<String, String> = mapOf("$kind.sort" to p.sort, "$kind.flipped" to p.flipped.toString(), "$kind.classical" to p.classicalOnly.toString())
    }
}

/** A loaded browser page: the Core's sorted id lists, Classical ids, download-supported albums, text filter keys. */
data class BrowserPage(
    val kind: String,
    val sorts: Map<String, List<String>>,
    /** `items.is_classical` (composers, compositions); null when the Core sent none. */
    val classical: Set<String>? = null,
    /** `page.albumbrowser.items.is_download_supported`. */
    val downloadable: Set<String> = emptySet(),
    val filterKeys: Map<String, List<String>> = emptyMap(),
    /** Rows known up front (playlists from /sync, offline downloads); the others come from the objects. */
    val rows: Map<String, BrowserRow> = emptyMap(),
    /** Playlist folders shown before the playlists (the TIDAL folder tile, the user's own folders). */
    val folders: List<BrowserRow> = emptyList(),
    /** How many ids at the end of each sorted list are its `fallbackSort` (items without a sort key: they stay last when flipped). */
    val fallbacks: Map<String, Int> = emptyMap(),
) {
    /** The ids to show, in order: the chosen sort, flipped when asked, Classical only, the text filter. Random shuffles by [seed]. */
    fun ids(p: BrowserPrefs, seed: Long = 0, text: String = ""): List<String> {
        val opt = BrowserSorts.options(kind).firstOrNull { it.key == p.sort }
        var ids: List<String> = when {
            p.sort == BrowserSorts.RANDOM -> (sorts["album_title"] ?: sorts.values.firstOrNull() ?: emptyList()).shuffled(java.util.Random(seed))
            p.flipped && opt?.otherKey != null && sorts.containsKey(opt.otherKey) -> sorts.getValue(opt.otherKey)
            else -> {
                val key = p.sort.takeIf { sorts.containsKey(it) } ?: BrowserSorts.default(kind).takeIf { sorts.containsKey(it) } ?: sorts.keys.firstOrNull()
                val list = key?.let { sorts[it] } ?: emptyList()
                val fb = (key?.let { fallbacks[it] } ?: 0).coerceIn(0, list.size)
                if (p.flipped) list.subList(0, list.size - fb).asReversed() + list.subList(list.size - fb, list.size) else list
            }
        }
        if (BrowserSorts.hasClassicalOnly(kind) && p.classicalOnly && classical != null) ids = ids.filter { it in classical }
        if (text.isNotBlank()) {
            val q = text.trim().lowercase()
            ids = ids.filter { id -> (filterKeys[id] ?: listOfNotNull(rows[id]?.title, rows[id]?.subtitle)).any { k -> k.replace('|', ' ').lowercase().contains(q) } }
        }
        return ids
    }

    val total: Int get() = (sorts.values.firstOrNull() ?: emptyList()).size

    companion object {
        /** A page's Core fragments (doc 5.6): `items.sorted.<key>` (primary then fallback), `items.filter`, `items.is_classical`, `is_download_supported`. */
        fun from(kind: String, p: codes.noa.arc.proto.PageData): BrowserPage {
            val prefix = "page.${kind}browser."
            val sorts = LinkedHashMap<String, List<String>>(); val fallbacks = HashMap<String, Int>()
            for (f in p.sections.filter { it.type.startsWith(prefix + "items.sorted.") }) {
                val l = p.payload(f.type, codes.noa.arc.proto.SortedList.serializer()) ?: continue
                val key = f.type.removePrefix(prefix + "items.sorted.")
                sorts[key] = l.primarySort + l.fallbackSort; fallbacks[key] = l.fallbackSort.size
            }
            val filter = p.payload(prefix + "items.filter", kotlinx.serialization.builtins.MapSerializer(String.serializer(),
                kotlinx.serialization.builtins.ListSerializer(String.serializer()))) ?: emptyMap()
            fun idSet(type: String): Set<String>? = (p.section(type)?.value as? kotlinx.serialization.json.JsonObject)?.values?.flatMap { e ->
                (e as? kotlinx.serialization.json.JsonArray).orEmpty().mapNotNull { (it as? kotlinx.serialization.json.JsonPrimitive)?.content } }?.toSet()
            return BrowserPage(kind, sorts, idSet(prefix + "items.is_classical"), idSet("page.albumbrowser.items.is_download_supported") ?: emptySet(), filter,
                fallbacks = fallbacks)
        }
    }
}

/** Rows' sort for playlists (the Core sends no playlist browser: /sync has them) by the PLAYLISTS sorts. */
fun playlistSorts(pls: List<codes.noa.arc.proto.Playlist>): Map<String, List<String>> {
    fun mod(p: codes.noa.arc.proto.Playlist) = (p.modificationTime as? kotlinx.serialization.json.JsonPrimitive)?.content ?: ""
    return linkedMapOf(
        "name" to pls.sortedBy { (it.name ?: "").lowercase() }.map { it.playlistId },
        "track_count" to pls.sortedByDescending { it.itemCount ?: it.items?.size ?: 0 }.map { it.playlistId },
        "length" to pls.sortedByDescending { it.lengthSeconds ?: 0.0 }.map { it.playlistId },
        "date_modified" to pls.sortedByDescending { mod(it) }.map { it.playlistId },
    )
}

/** Initials for a portrait without a photo, as ARC draws them ("Aimi Tanaka" -> "AT", "3年B組の庭" -> "2年", "48ka" -> "32"). */
/**
 * ARC's `_nameInitialsString` (general_display_formatters.dart, read from the disassembly): apostrophes dropped,
 * trimmed, split on whitespace. One word: a word starting with a digit gives its first two characters ("48ka" -> "32",
 * "3年B組の庭" -> "2年"), any other its first and last ("Room97" -> "R7", "Makoto" -> "Mo", "twinkle" -> "te");
 * several words: the first character of the first and of the last word ("Alma room" -> "Ar", "Aimi Tanaka" -> "AT").
 * Case is kept; characters are UTF-16 units, as Dart's codeUnits.
 */
fun initials(name: String): String {
    val words = name.replace("'", "").trim().split(Regex("\\s+")).filter { it.isNotEmpty() }
    return when {
        words.isEmpty() -> ""
        words.size == 1 -> words[0].let { w -> when { w.length == 1 -> w; w[0] in '0'..'9' -> w.substring(0, 2); else -> "${w.first()}${w.last()}" } }
        else -> "${words.first().first()}${words.last().first()}"
    }
}
