package codes.noa.arc.proto

import kotlinx.serialization.KSerializer
import kotlinx.serialization.Serializable
import kotlinx.serialization.json.JsonElement
import kotlinx.serialization.json.JsonNull
import kotlinx.serialization.json.JsonObject
import java.io.ByteArrayInputStream
import java.util.zip.GZIPInputStream

/** One decoded page fragment: `X-Roonlabs-Fragment-Type`, `-Id`, and the opened JSON (null for Empty parts). */
@Serializable
data class Fragment(val type: String, val id: String? = null, val value: JsonElement? = null) {
    val isEmpty get() = value == null || value is JsonNull
}

object FragmentDecoder {
    /** Open + gunzip a JSON part (doc 3.4). Parts without `Content-Type: application/json` carry no body. */
    fun decode(part: RawPart, receivePk: ByteArray, receiveSk: ByteArray): Fragment {
        val type = part.header("X-Roonlabs-Fragment-Type") ?: "?"
        val id = part.header("X-Roonlabs-Fragment-Id")
        val ct = part.header("Content-Type")
        if (ct == null || !ct.startsWith("application/json", true) || part.body.isEmpty()) return Fragment(type, id, null)
        var plain = Sodium.sealOpen(part.body, receivePk, receiveSk)
        if (plain.size > 2 && plain[0] == 0x1f.toByte() && plain[1] == 0x8b.toByte())
            plain = GZIPInputStream(ByteArrayInputStream(plain)).readBytes()
        return Fragment(type, id, ArcJson.parseToJsonElement(plain.decodeToString()))
    }
}

/**
 * A received page: ordered data fragments plus the per-request object map (`object.album|track|artist|composition`),
 * de-duplicated by id (doc 5.4).
 */
class PageData(val fragments: List<Fragment>) {
    val albums = LinkedHashMap<String, AlbumLite>()
    val tracks = LinkedHashMap<String, TrackLite>()
    val artists = LinkedHashMap<String, PerformerLite>()
    val compositions = LinkedHashMap<String, WorkLite>()
    /** Non-object fragments, in arrival order. */
    val sections = ArrayList<Fragment>()
    val notFound: Boolean

    init {
        var nf = false
        for (f in fragments) {
            val v = f.value as? JsonObject
            when (f.type) {
                "object.album" -> v?.let { o -> decodeOrNull(AlbumLite.serializer(), o)?.let { albums[it.albumId] = it } }
                "object.track" -> v?.let { o -> decodeOrNull(TrackLite.serializer(), o)?.let { tracks[it.trackId] = it } }
                "object.artist" -> v?.let { o -> decodeOrNull(PerformerLite.serializer(), o)?.let { artists[it.artistId] = it } }
                "object.composition" -> v?.let { o -> decodeOrNull(WorkLite.serializer(), o)?.let { compositions[it.compositionId] = it } }
                "object.unknown" -> {}
                "page.not_found" -> nf = true
                else -> sections += f
            }
        }
        notFound = nf
    }

    fun section(type: String): Fragment? = sections.firstOrNull { it.type == type }
    fun <T> payload(type: String, s: KSerializer<T>): T? = section(type)?.value?.let { if (it is JsonNull) null else decodeOrNull(s, it) }

    companion object {
        fun <T> decodeOrNull(s: KSerializer<T>, e: JsonElement): T? = runCatching { ArcJson.decodeFromJsonElement(s, e) }.getOrNull()
        fun <T> decode(s: KSerializer<T>, e: JsonElement): T = ArcJson.decodeFromJsonElement(s, e)
    }
}

/** Typed payload per fragment type (doc 5.6). Unknown types return null and are skipped by the UI. */
object FragmentTypes {
    fun serializerFor(type: String): KSerializer<*>? = when {
        type == "page.home.daily_picks" -> DailyPicks.serializer()
        type == "page.home.your_daily_mixes" -> MixesPayload.serializer()
        type.startsWith("page.home.") && type.endsWith("_playlists") -> PlaylistsPayload.serializer()
        type == "page.home.recent_listening" -> RecentListening.serializer()
        type == "page.home.what_youve_been_listening_to" -> WhatYouveBeenListeningTo.serializer()
        type == "page.home.genres_for_you" -> GenresForYou.serializer()
        type == "page.home.your_recent_artists" -> ArtistsPayload.serializer()
        type == "page.home.local_stations" || type == "page.home.recently_played_stations" -> StationsPayload.serializer()
        type == "page.home.new_releases_for_you" -> AlbumsPayload.serializer()
        type == "page.home.performing_the_music_of" -> ArtistWithTracks.serializer()
        type == "page.home.collaborators" -> Collaborators.serializer()
        type == "page.album.info" -> AlbumInfo.serializer()
        type == "page.album.review" -> Review.serializer()
        type.startsWith("page.album.reviewv2.") -> ReviewV2.serializer()
        type == "page.album.tracks" -> AlbumTracks.serializer()
        type == "page.album.credits" -> AlbumCredits.serializer()
        type == "page.album.discs" -> Discs.serializer()
        type == "page.album.versions" -> AlbumVersions.serializer()
        type == "page.album.explore_albums" -> ExploreAlbums.serializer()
        type == "page.album.similar_artists" -> SimilarArtists.serializer()
        type in setOf("page.album.recommended_for_you", "page.album.selected_discography_in_library", "page.album.recommended_new_releases",
            "page.album.selected_discography", "page.album.more_from_collaborators", "page.album.similar_albums") -> AlbumsArtists.serializer()
        type == "object.album" -> AlbumLite.serializer()
        type == "object.track" -> TrackLite.serializer()
        type == "object.artist" -> PerformerLite.serializer()
        type == "object.composition" -> WorkLite.serializer()
        else -> null
    }
}
