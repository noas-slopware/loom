package codes.noa.arc.proto

import kotlinx.serialization.json.buildJsonObject
import kotlinx.serialization.json.put

/** Lyrics, folder locations and composition performances: unary Core routes of the track and composition menus (doc 13.6-13.8). */
class LibraryApi(private val session: ArcSession) {

    private suspend fun <T> orNull404(block: suspend () -> T): T? =
        try { block() } catch (e: CoreException) { if (e.code == 404) null else throw e }

    /** `GET /tracks/<id>/lyrics` -> `{text, author, publisher}`; null when the track has none (404). */
    suspend fun lyrics(trackId: String): LyricsText? = orNull404 {
        ArcJson.decodeFromJsonElement(LyricsText.serializer(), session.withCore { it.callAsync("/tracks/${CoreClient.encodeId(trackId)}/lyrics") })
    }

    /** `GET /tracks/<id>/lrc` -> `{lrcText, author, publisher}`; null when there are no synced lyrics (404). */
    suspend fun lrc(trackId: String): LrcText? = orNull404 {
        ArcJson.decodeFromJsonElement(LrcText.serializer(), session.withCore { it.callAsync("/tracks/${CoreClient.encodeId(trackId)}/lrc") })
    }

    /** `GET /contentlocation/track/<id>` -> `{locationId, relativePath}`: the folder of a library file; null for other tracks (404). */
    suspend fun trackLocation(trackId: String): FolderLocation? = orNull404 {
        ArcJson.decodeFromJsonElement(FolderLocation.serializer(), session.withCore { it.callAsync("/contentlocation/track/${CoreClient.encodeId(trackId)}") })
    }

    /**
     * ARC sends its browser spec plus `compositionId` and `profileId` ([app] api.dart `browseRecordingsByComposition`):
     * `ordering` (popularity, date, releaseDate, title, albumTitle; [core] `ParseTrackBrowserSpec`, default popularity),
     * `ascending`, and for recordings `requireIsComplete` (Only complete performances).
     */
    private fun compositionBody(id: String, ordering: String?, ascending: Boolean, complete: Boolean?) = buildJsonObject {
        put("compositionId", id); put("profileId", requireNotNull(session.state.profileId) { "no profile" })
        ordering?.let { put("ordering", it); put("ascending", ascending) }
        complete?.let { put("requireIsComplete", it) }
    }

    /** `POST /browse/composition/recordings`: one group per performance, its tracks in order. */
    suspend fun compositionRecordings(id: String, ordering: String? = null, ascending: Boolean = false, complete: Boolean? = null): List<List<String>> =
        compositionRecordingGroups(id, ordering, ascending, complete).groups.map { g -> g.items.mapNotNull { it.trackId } }.filter { it.isNotEmpty() }

    suspend fun compositionRecordingGroups(id: String, ordering: String? = null, ascending: Boolean = false, complete: Boolean? = null): BrowseGroups =
        ArcJson.decodeFromJsonElement(BrowseGroups.serializer(), session.withCore { it.callAsync("/browse/composition/recordings", compositionBody(id, ordering, ascending, complete)) })

    /**
     * An artist's DISCOGRAPHY and COMPOSITIONS tabs (ARC's `browseAlbumsByArtist`, `browseCompositionsByArtist`): `POST
     * /browse/artist/albums` answers groups `mainAlbums`, `otherAlbums`, `appearanceAlbums`, `compilations` (a real Core,
     * Mina: 25, 37, 20, 3); `/browse/artist/compositions` one group of compositions. Orderings: albums popularity,
     * releaseDate, originalReleaseDate, title; compositions popularity, compositionDate, title, catalogNumber.
     */
    suspend fun artistList(list: String, artistId: String, ordering: String = "popularity", ascending: Boolean = false): BrowseGroups {
        require(list == "albums" || list == "compositions") { "unknown list $list" }
        val body = buildJsonObject {
            put("artistId", artistId); put("profileId", requireNotNull(session.state.profileId) { "no profile" })
            put("ordering", ordering); put("ascending", ascending)
        }
        return ArcJson.decodeFromJsonElement(BrowseGroups.serializer(), session.withCore { it.callAsync("/browse/artist/$list", body) })
    }

    /** `POST /browse/composition/albums`: the albums the composition is on. */
    suspend fun compositionAlbums(id: String, ordering: String? = null, ascending: Boolean = false): List<String> =
        ArcJson.decodeFromJsonElement(BrowseGroups.serializer(), session.withCore { it.callAsync("/browse/composition/albums", compositionBody(id, ordering, ascending, null)) })
            .groups.flatMap { g -> g.items.mapNotNull { it.albumId } }.distinct()
}

/** LRC (`[mm:ss.xx]line`), as ARC's lyrics view reads it (`_parseLrcLine`, [app]): timed lines in time order. */
object Lrc {
    data class Line(val ms: Long, val text: String)

    private val TIME = Regex("""\[(\d{1,3}):(\d{1,2})(?:[.:](\d{1,3}))?]""")
    private val OFFSET = Regex("""\[offset:\s*([+-]?\d+)\s*]""", RegexOption.IGNORE_CASE)

    fun parse(text: String): List<Line> {
        val offset = OFFSET.find(text)?.groupValues?.get(1)?.toLongOrNull() ?: 0L
        val out = ArrayList<Line>()
        for (raw in text.lineSequence()) {
            var rest = raw.trim(); val times = ArrayList<Long>()
            while (true) {
                val m = TIME.matchAt(rest, 0) ?: break
                val (mm, ss, frac) = m.destructured
                val f = when (frac.length) { 0 -> 0L; 1 -> frac.toLong() * 100; 2 -> frac.toLong() * 10; else -> frac.toLong() }
                times += mm.toLong() * 60_000 + ss.toLong() * 1000 + f
                rest = rest.substring(m.value.length)
            }
            times.forEach { out += Line((it - offset).coerceAtLeast(0), rest.trim()) }
        }
        return out.sortedBy { it.ms }
    }

    /** The line being sung at [positionMs]: the last line that started, -1 before the first. */
    fun indexAt(lines: List<Line>, positionMs: Long): Int {
        var lo = 0; var hi = lines.size - 1; var ans = -1
        while (lo <= hi) { val mid = (lo + hi) ushr 1; if (lines[mid].ms <= positionMs) { ans = mid; lo = mid + 1 } else hi = mid - 1 }
        return ans
    }
}
