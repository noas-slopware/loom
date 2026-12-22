package codes.noa.arc.ui

import androidx.compose.runtime.staticCompositionLocalOf
import codes.noa.arc.proto.SyncState

/**
 * The synced markers a screen needs to draw hearts and pick menu entries (doc 13.5): the profile's favorites and the
 * Core's `library` markers. Provided once by the app from `/sync`; screenshots provide their own.
 */
data class Marks(val favorites: Set<Pair<String, String>> = emptySet(), val library: Set<Pair<String, String>> = emptySet(),
                 val banned: Set<Pair<String, String>> = emptySet()) {
    fun isFavorite(type: String, id: String) = (type to id) in favorites
    fun isBanned(type: String, id: String) = (type to id) in banned

    /** In the library: a `library` marker, or a library file (`Local` source; the Core marks every library object). */
    fun inLibrary(type: String, id: String, source: String?) = source == "Local" || (type to id) in library

    /**
     * ARC offers Favorite only for library objects (`FavoriteManager.canFavorite` compares the source with "Local", and
     * the Core's `FavoriteOrBan` needs a library object, [core] SyncMarkerMutation).
     */
    fun canFavorite(type: String, id: String, source: String?) = inLibrary(type, id, source) || isFavorite(type, id)

    /**
     * "Remove from library" is only for streaming albums and tracks someone added: both `source` and `contentSource` known
     * and neither `Local`. For library files ARC offers "Permanently delete from library" instead, which the removal
     * marker would do on the Core (doc 13.5); the album sheet offers it after ARC's confirm prompt.
     */
    fun canRemoveFromLibrary(type: String, id: String, source: String?, contentSource: String?) =
        type in setOf("album", "track") && isStreaming(source, contentSource) && (type to id) in library

    fun canAddToLibrary(type: String, id: String, source: String?) = type in setOf("album", "track") && !inLibrary(type, id, source)

    companion object {
        fun isStreaming(vararg origins: String?) = origins.isNotEmpty() && origins.all { it != null && it != "Local" }
        fun of(s: SyncState, profileId: String?) = Marks(
            favorites = s.markers.filter { it.marker == SyncState.FAVORITE && (profileId == null || it.profileId == null || it.profileId == profileId) }
                .mapNotNull { m -> m.objectType?.let { t -> m.objectId?.let { t to it } } }.toSet(),
            library = s.markers.filter { it.marker == SyncState.LIBRARY }.mapNotNull { m -> m.objectType?.let { t -> m.objectId?.let { t to it } } }.toSet(),
            banned = s.markers.filter { it.marker == "banned" && (profileId == null || it.profileId == null || it.profileId == profileId) }
                .mapNotNull { m -> m.objectType?.let { t -> m.objectId?.let { t to it } } }.toSet(),
        )
    }
}

val LocalMarks = staticCompositionLocalOf { Marks() }
