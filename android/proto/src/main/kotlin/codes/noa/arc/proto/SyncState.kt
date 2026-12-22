package codes.noa.arc.proto

import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonElement
import kotlinx.serialization.json.JsonNull
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.buildJsonObject
import kotlinx.serialization.json.put
import java.time.Instant

/**
 * What `/sync` keeps on the client (doc 7.2): the user's playlists, recents (plays, radio, searches and the Core's
 * `add_to_library` list) and Listen Later items. [apply] folds one response in; `reset:true` starts from empty.
 */
data class SyncState(
    val playlists: Map<String, Playlist> = emptyMap(),
    val recents: Map<String, RecentEntry> = emptyMap(),
    val listenLater: Map<LlKey, ListenLaterEntry> = emptyMap(),
    /** `library` (profile null) and `favorite` (per profile) markers; the Core sends one per library object ([core] SyncMarkersAndMetadataObjects). */
    val markers: Set<Marker> = emptySet(),
    val tags: Map<String, Tag> = emptyMap(),
    val playlistFolders: Map<String, PlaylistFolder> = emptyMap(),
    /** `profileSettings` (one per profile, sent whole): Listen Later use and its collage covers. */
    val profileSettings: List<ProfileSettings> = emptyList(),
) {
    /** Listen Later items are keyed by object and profile (`ObjectIdProfile`, MobileSyncManager.cs). */
    data class LlKey(val objectType: String?, val objectId: String?, val profileId: String?)

    fun apply(r: SyncResponse, reset: Boolean = r.reset == true): SyncState {
        var s = if (reset) SyncState() else this
        r.playlists?.let { d ->
            val m = LinkedHashMap(s.playlists)
            (d.added + d.updated).forEach { m[it.playlistId] = it }; d.removed.forEach { m.remove(it) }
            s = s.copy(playlists = m)
        }
        r.recents?.let { d ->
            val m = LinkedHashMap(s.recents)
            d.removed.forEach { m.remove(it) }
            d.added.forEach { e -> e.recentId?.let { m[it] = e } }
            s = s.copy(recents = m)
        }
        r.listenLaterItems?.let { d ->
            val m = LinkedHashMap(s.listenLater)
            d.removed.forEach { m.remove(it.key()) }
            (d.added + d.updated).forEach { m[it.key()] = it }
            s = s.copy(listenLater = m)
        }
        r.markers?.let { d ->
            val m = LinkedHashSet(s.markers); m.removeAll(d.removed.toSet()); m.addAll(d.added)
            s = s.copy(markers = m)
        }
        r.tags?.let { d ->
            val m = LinkedHashMap(s.tags)
            (d.added + d.updated).forEach { m[it.tagId] = it }; d.removed.forEach { m.remove(it) }
            s = s.copy(tags = m)
        }
        r.playlistFolders?.let { d ->
            val m = LinkedHashMap(s.playlistFolders)
            (d.added + d.updated).forEach { m[it.playlistFolderId] = it }; d.removed.forEach { m.remove(it) }
            s = s.copy(playlistFolders = m)
        }
        r.profileSettings?.let { s = s.copy(profileSettings = it) }
        return s
    }

    /**
     * What is kept on disk per Core, next to the token it belongs to (the Linux daemon's `sync-<coreId>.json` shape:
     * `token`, `sections` by id, `markers`, `profileSettings`). The Core answers a known token with changes only, so
     * the state and its token are only ever stored and loaded together.
     */
    fun toJson(token: String?): JsonObject = buildJsonObject {
        put("schema", SCHEMA)
        put("token", token)
        put("sections", buildJsonObject {
            put("playlists", JsonObject(playlists.mapValues { ArcJson.encodeToJsonElement(Playlist.serializer(), it.value) }))
            put("playlistFolders", JsonObject(playlistFolders.mapValues { ArcJson.encodeToJsonElement(PlaylistFolder.serializer(), it.value) }))
            put("tags", JsonObject(tags.mapValues { ArcJson.encodeToJsonElement(Tag.serializer(), it.value) }))
            put("recents", JsonObject(recents.mapValues { ArcJson.encodeToJsonElement(RecentEntry.serializer(), it.value) }))
            put("listenLaterItems", JsonObject(listenLater.entries.associate { (k, v) ->
                "${k.objectType} :: ${k.objectId} :: ${k.profileId}" to ArcJson.encodeToJsonElement(ListenLaterEntry.serializer(), v) }))
        })
        put("markers", JsonObject(markers.associate { m -> "${m.marker}|${m.objectType}|${m.objectId}|${m.profileId}" to ArcJson.encodeToJsonElement(Marker.serializer(), m) }))
        put("profileSettings", JsonArray(profileSettings.map { ArcJson.encodeToJsonElement(ProfileSettings.serializer(), it) }))
    }

    /** Profile settings of this profile (Listen Later collage covers). */
    fun settingsFor(profileId: String?): ProfileSettings? = profileSettings.firstOrNull { it.profileId == profileId }

    /** Folders inside [parentId] (null = top level) visible to the user, by name. */
    fun foldersIn(parentId: String?): List<PlaylistFolder> =
        playlistFolders.values.filter { it.parentId == parentId && it.isVisible != false }.sortedBy { (it.name ?: "").lowercase() }

    /** A favorite of this profile (markers of other profiles do not count). */
    fun isFavorite(profileId: String?, objectType: String, objectId: String): Boolean =
        Marker(objectType, objectId, profileId, FAVORITE) in markers || (profileId == null && markers.any { it.marker == FAVORITE && it.objectType == objectType && it.objectId == objectId })

    /** In the library: the Core's `library` marker (album, track, artist, composition). */
    fun hasLibraryMarker(objectType: String, objectId: String): Boolean = Marker(objectType, objectId, null, LIBRARY) in markers

    /** The profile's favorites of one object type ("album", "track", "artist", "composition"). */
    fun favorites(profileId: String?, objectType: String): List<String> =
        markers.filter { it.marker == FAVORITE && it.objectType == objectType && mine(profileId, it.profileId) }.mapNotNull { it.objectId }

    /** Playlists the user may add to (Add to playlist...): `canEdit` not false, own or shared, newest change first. */
    fun editablePlaylists(profileId: String?): List<Playlist> = playlists.values
        .filter { it.canEdit != false && mine(profileId, it.profileId) }
        .sortedByDescending { it.modificationTime?.toString() ?: "" }

    /** Tags of the profile plus shared ones (Add to tag...). */
    fun tagsFor(profileId: String?): List<Tag> = tags.values.filter { mine(profileId, it.profileId) }.sortedBy { (it.name ?: "").lowercase() }

    private fun mine(profileId: String?, p: String?) = p == null || profileId == null || p == profileId

    /** ARC's "Played" tab (`RecentManager.getRecentlyPlayed`, [app]): plays and radio of albums, tracks, playlists, artists, compositions. */
    fun played(profileId: String?): List<RecentEntry> = recents.values
        .filter { mine(profileId, it.profileId) && it.type in PLAYED_TYPES && it.obj?.first in PLAYED_OBJECTS }
        .sortedByDescending { timeKey(it.time) }

    /**
     * Recent Activity "Played" as ARC lists it on Home and on its page (`RecentManager.getRecentlyPlayed`, [app], and
     * what ARC shows on a real Core): [played] newest first, a recent left out when any of its [RecentEntry.dedupeKeys]
     * was seen already, at most [limit] of them.
     */
    fun recentlyPlayed(profileId: String?, limit: Int = RECENT_ACTIVITY): List<RecentEntry> {
        val seen = HashSet<String>()
        return played(profileId).asSequence().filter { r -> val k = r.dedupeKeys; k.isNotEmpty() && k.none { it in seen }.also { if (it) seen += k } }
            .take(limit).toList()
    }

    /** ARC's "Added" tab (`getRecentlyAdded`, [app]): `add_to_library` albums, which the Core builds from album import dates ([core] `SyncRecents`). */
    fun added(profileId: String?): List<RecentEntry> = recents.values
        .filter { mine(profileId, it.profileId) && it.type == "add_to_library" && it.album != null }
        .sortedByDescending { timeKey(it.time) }

    /** Search history (`getRecentSearches`, [app]): newest first. */
    fun searches(profileId: String?): List<RecentEntry> = recents.values
        .filter { mine(profileId, it.profileId) && it.type == "search" }
        .sortedByDescending { timeKey(it.time) }

    /**
     * The Search tab's RECENT as ARC builds it ([app] `RecentManager.getRecentSearches` -> `_getRecents(["search"], limit)`,
     * `_RecentSearchesSectionState._processedRecentSet`): the profile's search recents newest first, tag recents left
     * out, each key (`Recent.dedupeKeys`: the object, or the text) once, at most [limit] of them.
     */
    fun recentSearches(profileId: String?, limit: Int = RECENT_SEARCHES): List<RecentEntry> {
        val seen = HashSet<String>()
        return searches(profileId).asSequence().filter { it.tag == null }.filter { r -> r.dedupeKey?.let(seen::add) == true }.take(limit).toList()
    }

    /** Pending Listen Later items of the profile, newest first; `played` ones are left out. */
    fun listenLaterPending(profileId: String?): List<ListenLaterEntry> = listenLater.values
        .filter { mine(profileId, it.profileId) && it.status != "played" && it.objectId != null }
        .sortedByDescending { it.timestamp ?: "" }

    fun isListenLater(profileId: String?, objectType: String, objectId: String): Boolean =
        listenLaterPending(profileId).any { it.objectType == objectType && it.objectId == objectId }

    companion object {
        const val FAVORITE = "favorite"
        /** ISO times as instants: as strings, "…:12.3456Z" would sort after "…:12.345678Z". Unreadable ones go last. */
        fun timeKey(t: String?): java.time.Instant = t?.let { runCatching { java.time.Instant.parse(it) }.getOrNull()
            ?: runCatching { java.time.OffsetDateTime.parse(it).toInstant() }.getOrNull() } ?: java.time.Instant.EPOCH
        /**
         * RECENT keeps ten (the decompiled limit; a real Core, 2026-12-12: the focused search field lists ten); the Search
         * tab itself shows the first [RECENT_SEARCHES_TAB] above Services.
         */
        const val RECENT_SEARCHES = 10
        const val RECENT_SEARCHES_TAB = 3
        /** Recent Activity lists 50, on Home and on its page (a real Core, 2026-12-12: 50 played albums, both places). */
        const val RECENT_ACTIVITY = 50
        const val LIBRARY = "library"
        val PLAYED_TYPES = setOf("play", "radio")
        val PLAYED_OBJECTS = setOf("album", "track", "playlist", "artist", "composition")
        private fun ListenLaterEntry.key() = LlKey(objectType, objectId, profileId)

        /**
         * What [toJson] writes: raise it whenever SyncState keeps something new. A file from before carries a state the
         * Core will not fill in again (it answers a known token with changes only), so it is dropped with its token.
         * 2: playlist folders and profile settings (files without `schema` are 1).
         * 3: builds before it could save an empty library with a token whose round was never applied (a full sync cut
         *    off after the Core answered, [SyncEngine.commit]); every one of those files is dropped once, so the next
         *    sync is a full one.
         */
        const val SCHEMA = 3

        /**
         * Reads what [toJson] wrote: the state and its token. Anything unreadable, or written by an older schema, gives an
         * empty state and no token, so the next `/sync` is a full one.
         */
        fun fromJson(o: JsonObject): Pair<SyncState, String?> = if (((o["schema"] as? kotlinx.serialization.json.JsonPrimitive)?.content?.toIntOrNull() ?: 1) < SCHEMA)
            SyncState() to null else runCatching {
            val sec = o["sections"] as? JsonObject ?: JsonObject(emptyMap())
            fun <T> list(name: String, ser: kotlinx.serialization.KSerializer<T>): List<T> =
                (sec[name] as? JsonObject)?.values.orEmpty().map { ArcJson.decodeFromJsonElement(ser, it) }
            val token = (o["token"] as? kotlinx.serialization.json.JsonPrimitive)?.takeIf { it.isString }?.content
            SyncState(
                playlists = list("playlists", Playlist.serializer()).associateByTo(LinkedHashMap()) { it.playlistId },
                recents = list("recents", RecentEntry.serializer()).filter { it.recentId != null }.associateByTo(LinkedHashMap()) { it.recentId!! },
                listenLater = list("listenLaterItems", ListenLaterEntry.serializer()).associateByTo(LinkedHashMap()) { it.key() },
                markers = (o["markers"] as? JsonObject)?.values.orEmpty().mapTo(LinkedHashSet()) { ArcJson.decodeFromJsonElement(Marker.serializer(), it) },
                tags = list("tags", Tag.serializer()).associateByTo(LinkedHashMap()) { it.tagId },
                playlistFolders = list("playlistFolders", PlaylistFolder.serializer()).associateByTo(LinkedHashMap()) { it.playlistFolderId },
                profileSettings = (o["profileSettings"] as? JsonArray).orEmpty().map { ArcJson.decodeFromJsonElement(ProfileSettings.serializer(), it) },
            ) to token
        }.getOrElse { SyncState() to null }
    }
}

/** `/sync` mutations (doc 7.2). Every one carries `mutationType` and an ISO `timestamp`. */
object Mutations {
    private fun base(type: String, profileId: String, now: Instant) = buildJsonObject {
        put("mutationType", type); put("timestamp", now.toString()); put("profileId", profileId)
    }

    private fun JsonObject.plus(vararg kv: Pair<String, JsonElement>) = JsonObject(this + kv)
    private fun str(v: String?): JsonElement = if (v == null) JsonNull else kotlinx.serialization.json.JsonPrimitive(v)

    fun addListenLater(profileId: String, objectType: String, objectId: String, now: Instant = Instant.now()) =
        base("addListenLaterItem", profileId, now).plus("objectType" to str(objectType), "objectId" to str(objectId))

    fun removeListenLater(profileId: String, objectType: String, objectId: String, now: Instant = Instant.now()) =
        base("removeListenLaterItem", profileId, now).plus("objectType" to str(objectType), "objectId" to str(objectId))

    /** A submitted search (`RecentSearchMutation.textSearch`, [app]). */
    fun searchText(profileId: String, text: String, now: Instant = Instant.now()) =
        base("recent", profileId, now).plus("type" to str("search"), "objectType" to str("text"), "objectId" to JsonNull, "text" to str(text))

    /** A tapped instant-search result (`RecentSearchMutation.instantSearchResult`, [app]). */
    fun searchObject(profileId: String, objectType: String, objectId: String, now: Instant = Instant.now()) =
        base("recent", profileId, now).plus("type" to str("search"), "objectType" to str(objectType), "objectId" to str(objectId), "text" to JsonNull)

    fun deleteRecent(profileId: String, recentId: String, now: Instant = Instant.now()) =
        base("deleteRecent", profileId, now).plus("recentId" to str(recentId))

    /** `addMarker`/`removeMarker` (`MarkerMutation`, [app] models/mutations.dart; [core] SyncMarkerMutation). Always with a profile. */
    fun marker(add: Boolean, profileId: String, objectType: String, objectId: String, marker: String, now: Instant = Instant.now()) =
        base(if (add) "addMarker" else "removeMarker", profileId, now)
            .plus("objectType" to str(objectType), "objectId" to str(objectId), "marker" to str(marker))

    /** New playlist and tag ids are made on the client: `"40:1:" + uuid v4` and `"53:1:" + uuid v4` ([app] PlaylistMutations.create, TagMutations.create). */
    fun newPlaylistId() = "40:1:" + java.util.UUID.randomUUID()
    fun newTagId() = "53:1:" + java.util.UUID.randomUUID()

    private fun playlistItems(items: List<PlaylistItem>) = JsonArray(items.map { i ->
        buildJsonObject { put("playlistItemId", str(i.playlistItemId)); put("trackId", i.trackId) }
    })
    private fun tagItems(items: List<TagItem>) = JsonArray(items.map { i -> buildJsonObject { put("objectType", i.objectType); put("objectId", i.objectId) } })

    /** `createPlaylist {timestamp, playlistId, name, items, profileId, parentId, focusFilterBlob}`; new items carry no id. */
    fun createPlaylist(profileId: String, name: String, trackIds: List<String>, playlistId: String = newPlaylistId(), now: Instant = Instant.now()) =
        base("createPlaylist", profileId, now).plus("playlistId" to str(playlistId), "name" to str(name),
            "items" to playlistItems(trackIds.map { PlaylistItem(null, it) }), "parentId" to JsonNull, "focusFilterBlob" to JsonNull)

    /**
     * `editPlaylist` with `items: {oldItems, newItems}` (`PlaylistItemsMutation`); `name`, `profileId`, `parentId` stay null.
     * On the Core those three are objects (`{oldName,newName}`, `{oldProfileId,newProfileId}`, `{oldParentId,newParentId}`,
     * `EditPlaylistMutation.cs`), so the owner must never go out as a plain string here
     * (the Core skips null parts, [core] SyncEditPlaylistMutation). Entries made on the client go out with `playlistItemId: null`
     * ([app] `PlaylistItem.withoutLocalIds`).
     */
    fun editPlaylistItems(profileId: String, playlistId: String, oldItems: List<PlaylistItem>, newItems: List<PlaylistItem>, now: Instant = Instant.now()) =
        base("editPlaylist", profileId, now).plus("modificationTime" to str(now.toString()), "playlistId" to str(playlistId), "name" to JsonNull, "profileId" to JsonNull,
            "items" to buildJsonObject { put("oldItems", playlistItems(oldItems)); put("newItems", playlistItems(newItems)) }, "parentId" to JsonNull)

    /** New playlist folder ids, made on the client like playlists ([app] `PlaylistFolderMutations.create`: `"10:1:" + uuid v4`). */
    fun newPlaylistFolderId() = "10:1:" + java.util.UUID.randomUUID()

    /** `createPlaylist` into a folder ([parentId], null = top level); Copy playlist sends the source's tracks under a new name. */
    fun createPlaylistIn(profileId: String, name: String, trackIds: List<String>, parentId: String?, playlistId: String = newPlaylistId(), now: Instant = Instant.now()) =
        JsonObject(createPlaylist(profileId, name, trackIds, playlistId, now) + ("parentId" to str(parentId)))

    /** `deletePlaylist {timestamp, playlistId}` ([core] `DeletePlaylistMutation`). */
    fun deletePlaylist(profileId: String, playlistId: String, now: Instant = Instant.now()) =
        base("deletePlaylist", profileId, now).plus("playlistId" to str(playlistId))

    /** Rename playlist...: `editPlaylist` with `name: {oldName, newName}` (`EditPlaylistMutation_Name`), everything else null. */
    fun renamePlaylist(profileId: String, playlistId: String, oldName: String?, newName: String, now: Instant = Instant.now()) =
        base("editPlaylist", profileId, now).plus("modificationTime" to str(now.toString()), "playlistId" to str(playlistId),
            "name" to buildJsonObject { put("oldName", str(oldName)); put("newName", newName) }, "profileId" to JsonNull, "items" to JsonNull, "parentId" to JsonNull)

    /** Move playlist...: `editPlaylist` with `parentId: {oldParentId, newParentId}` (`EditPlaylistMutation_Folder`); null = top level. */
    fun movePlaylist(profileId: String, playlistId: String, oldParentId: String?, newParentId: String?, now: Instant = Instant.now()) =
        base("editPlaylist", profileId, now).plus("modificationTime" to str(now.toString()), "playlistId" to str(playlistId), "name" to JsonNull,
            "profileId" to JsonNull, "items" to JsonNull, "parentId" to buildJsonObject { put("oldParentId", str(oldParentId)); put("newParentId", str(newParentId)) })

    /** New folder...: `createPlaylistFolder {timestamp, name, playlistFolderId, parentId}` ([core] `CreatePlaylistFolderMutation`). */
    fun createPlaylistFolder(profileId: String, name: String, parentId: String?, folderId: String = newPlaylistFolderId(), now: Instant = Instant.now()) =
        base("createPlaylistFolder", profileId, now).plus("name" to str(name), "playlistFolderId" to str(folderId), "parentId" to str(parentId))

    /** `createTag {timestamp, tagId, name, items:[{objectType, objectId}], profileId}`. */
    fun createTag(profileId: String, name: String, items: List<TagItem>, tagId: String = newTagId(), now: Instant = Instant.now()) =
        base("createTag", profileId, now).plus("tagId" to str(tagId), "name" to str(name), "items" to tagItems(items))

    /** `editTag` with `items: {oldItems, newItems}`; the Core applies `newItems` ([core] SyncEditTagMutation). `name` and `profileId` are objects on the Core and stay null (a profile change would clear the owner). */
    fun editTagItems(profileId: String, tagId: String, oldItems: List<TagItem>, newItems: List<TagItem>, now: Instant = Instant.now()) =
        base("editTag", profileId, now).plus("modificationTime" to str(now.toString()), "tagId" to str(tagId), "name" to JsonNull, "profileId" to JsonNull,
            "items" to buildJsonObject { put("oldItems", tagItems(oldItems)); put("newItems", tagItems(newItems)) })
}

/** Adding to a playlist or tag (ARC's flow: duplicates are asked about first, then appended at the end). */
object CollectionEdits {
    fun duplicateTracks(old: List<PlaylistItem>, trackIds: List<String>): List<String> { val have = old.map { it.trackId }.toSet(); return trackIds.filter { it in have } }
    /** Old items unchanged, then the new tracks (no ids); [skipDuplicates] drops tracks already in the playlist. */
    fun appendTracks(old: List<PlaylistItem>, trackIds: List<String>, skipDuplicates: Boolean = false): List<PlaylistItem> {
        val have = old.map { it.trackId }.toSet()
        return old + trackIds.filter { !skipDuplicates || it !in have }.map { PlaylistItem(null, it) }
    }
    fun appendTagItem(old: List<TagItem>, item: TagItem): List<TagItem> =
        if (old.any { it.objectType == item.objectType && it.objectId == item.objectId }) old else old.map { TagItem(it.objectType, it.objectId) } + item
}
