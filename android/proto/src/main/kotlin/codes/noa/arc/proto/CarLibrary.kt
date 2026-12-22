package codes.noa.arc.proto

import kotlinx.serialization.Serializable
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.buildJsonObject
import kotlinx.serialization.json.put

/** `POST /browse/carlibrary/{albums,artists}` (doc 21.1): ids, or chunks of at most `threshold` items. */
@Serializable data class CarChunk(val offset: Int, val count: Int, val label: String = "", val children: List<CarChunk>? = null)
@Serializable data class CarLibraryReply(val threshold: Int = 150, val totalCount: Int = 0, val ids: List<String>? = null, val chunks: List<CarChunk>? = null) {
    init { require(ids != null || chunks != null) { "reply has neither ids nor chunks" } }
}

object CarLibrary {
    /** Settings CAR LIBRARY SORT -> wire sort (21.2). */
    fun albumSort(setting: String) = when (setting) { "recentlyAdded" -> "date_added"; "mostPlayed" -> "most_played"; else -> "album_artist" }
    fun artistSort(setting: String) = when (setting) { "mostPlayed" -> "most_played"; else -> "name" }

    fun request(sort: String, profileId: String, browse: JsonObject, offset: Int? = null, count: Int? = null): JsonObject = buildJsonObject {
        put("surface", "android_auto"); put("sort", sort); put("profileId", profileId); put("browseSettings", browse)
        offset?.let { put("offset", it) }; count?.let { put("count", it) }
    }

    suspend fun fetch(core: CoreClient, kind: String, sort: String, profileId: String, browse: JsonObject, offset: Int? = null, count: Int? = null): CarLibraryReply =
        ArcJson.decodeFromJsonElement(CarLibraryReply.serializer(), core.callAsync("/browse/carlibrary/$kind", request(sort, profileId, browse, offset, count)))
}
