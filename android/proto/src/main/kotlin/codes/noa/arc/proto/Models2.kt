package codes.noa.arc.proto

import kotlinx.serialization.Serializable
import kotlinx.serialization.json.JsonElement

// Artist page (doc 5.6)
@Serializable data class ArtistInfo(val artistId: String? = null, val birthPlace: String? = null, val isInLibrary: Boolean? = null, val type: String? = null)
@Serializable data class TracksPayload(val tracks: List<TrackRef> = emptyList())
/**
 * `page.artist.library_albums` sort keys as the Core writes them: strings led by the key and then tie-breakers,
 * `"5816\nchoko\t..."`, `"20221030\nchoko\t..."`, `"<title>\nchoko\t20221030\t..."` (a real Core). ARC's sort menu
 * (Popularity, Release date, Title) orders by them: popularity highest first, the other two ascending.
 */
@Serializable data class SortKeys(val date: String? = null, val popularity: String? = null, val albumTitle: String? = null) {
    val popularityValue: Double get() = popularity?.substringBefore('\n')?.trim()?.toDoubleOrNull() ?: 0.0
}
@Serializable data class GroupItem(val albumId: String, val sortKeys: SortKeys? = null)
@Serializable data class AlbumGroup(val type: String? = null, val collaboratorName: String? = null, val items: List<GroupItem> = emptyList())
@Serializable data class LibraryAlbums(val groups: List<AlbumGroup> = emptyList())
/** `page.artist.similar_artists`: each with the artists it is like ("If you like GLASS PARADE, TIN90K and Iris Lorne"). */
@Serializable data class SimilarArtistRef(val artistId: String, val touchstones: List<String> = emptyList())
@Serializable data class SimilarArtistsPayload(val artists: List<SimilarArtistRef> = emptyList())
/** `page.artist.around_the_web`: `{type, url}` with ARC's `InternetReferenceType` names (Twitter, OfficialWebsite, ...). */
@Serializable data class WebRef(val type: String? = null, val url: String? = null)
@Serializable data class WebRefs(val refs: List<WebRef> = emptyList())
@Serializable data class RecommendedAlbums(val isComposer: Boolean? = null, val appearsOnAlbumIds: List<String> = emptyList(), val latestAlbumIds: List<String> = emptyList(), val recommendedAlbumIds: List<String> = emptyList())

// Playlist page
@Serializable data class PlaylistInfo(val playlist: Playlist? = null, val externalLink: String? = null, val description: String? = null)
@Serializable data class PlaylistItem(val playlistItemId: String? = null, val trackId: String)
@Serializable data class PlaylistItems(val items: List<PlaylistItem> = emptyList())

// Search
@Serializable data class TopResult(
    val album: AlbumRef? = null, val track: TrackRef? = null, val artist: ArtistRef? = null,
    val libraryAlbum: AlbumRef? = null, val libraryTrack: TrackRef? = null, val libraryArtist: ArtistRef? = null,
)
@Serializable data class SearchAlbums(val albums: List<AlbumRef> = emptyList(), val libraryAlbums: List<AlbumRef> = emptyList())
@Serializable data class SearchArtists(val artists: List<ArtistRef> = emptyList(), val libraryArtists: List<ArtistRef> = emptyList())
@Serializable data class SearchTracks(val tracks: List<TrackRef> = emptyList(), val libraryTracks: List<TrackRef> = emptyList())
/** `page.search.composers` carries `artists` / `libraryArtists` (a real Core, 2026-12-12; not `composers`). */
@Serializable data class SearchComposers(val artists: List<ArtistRef> = emptyList(), val libraryArtists: List<ArtistRef> = emptyList())
@Serializable data class SearchCompositions(val compositions: List<CompositionRef> = emptyList(), val libraryCompositions: List<CompositionRef> = emptyList())
@Serializable data class SearchGenres(val genres: List<Genre> = emptyList())
@Serializable data class IdObj(val id: String? = null, val albumId: String? = null, val trackId: String? = null, val artistId: String? = null, val compositionId: String? = null)
@Serializable data class InstantItem(val album: IdObj? = null, val track: IdObj? = null, val artist: IdObj? = null, val composition: IdObj? = null, val genre: Genre? = null, val playlist: Playlist? = null)
@Serializable data class InstantResults(val items: List<InstantItem> = emptyList())
@Serializable data class Services(val services: List<String> = emptyList())

// Library browsers (v3)
@Serializable data class IndexEntry(val offset: Int, val text: String)
@Serializable data class SortedList(val primarySort: List<String> = emptyList(), val fallbackSort: List<String> = emptyList(), val ascendingIndex: List<IndexEntry>? = null)
@Serializable data class FocusInfo(val totalCount: Int? = null)

// Sync pieces the UI uses (doc 7.2; element shapes from MobileSyncManager.cs, [core])
@Serializable data class PlaylistRef(val playlistId: String)
@Serializable data class CompositionRef(val compositionId: String)
@Serializable data class RecentEntry(
    val profileId: String? = null, val recentId: String? = null, val time: String? = null, val count: Int? = null, val type: String? = null,
    val album: AlbumRef? = null, val track: TrackRef? = null, val artist: ArtistRef? = null, val playlist: PlaylistRef? = null,
    val composition: CompositionRef? = null, val text: String? = null,
    /** A tag recent (`tag`): ARC's RECENT list leaves these out (`_processedRecentSet`). */
    val tag: JsonElement? = null, val genre: JsonElement? = null, val station: JsonElement? = null,
) {
    /**
     * ARC's `Recent.dedupeKeys`: one key per recent, the object it stands for or the searched text; two recents with
     * the same key are one entry in RECENT.
     */
    val dedupeKey: String? get() = obj?.let { "${it.first}:${it.second}" } ?: text?.let { "text:$it" }
        ?: genre?.let { "genre:$it" } ?: station?.let { "station:$it" } ?: tag?.let { "tag:$it" }
    /**
     * ARC's `Recent.dedupeKeys` for Recent Activity: a play of an album that names its track carries both, so a later
     * recent of the same album or the same track is the same entry; any other recent has its one [dedupeKey].
     */
    val dedupeKeys: List<String> get() = if (album != null && track != null) listOf("album:${album.albumId}", "track:${track.trackId}") else listOfNotNull(dedupeKey)
    /** The object this recent stands for, as (objectType, objectId); null for a text search. */
    val obj: Pair<String, String>? get() = album?.let { "album" to it.albumId } ?: track?.let { "track" to it.trackId }
        ?: artist?.let { "artist" to it.artistId } ?: playlist?.let { "playlist" to it.playlistId } ?: composition?.let { "composition" to it.compositionId }
}
@Serializable data class RecentsDelta(val added: List<RecentEntry> = emptyList(), val removed: List<String> = emptyList())
@Serializable data class PlaylistsDelta(val added: List<Playlist> = emptyList(), val updated: List<Playlist> = emptyList(), val removed: List<String> = emptyList())
/** `MobileSyncListenLaterItem`: status `listenLater` (pending) or `played`. */
@Serializable data class ListenLaterEntry(
    val objectType: String? = null, val objectId: String? = null, val profileId: String? = null, val timestamp: String? = null, val status: String? = null,
)
/** `removed` holds `ObjectIdProfile` objects `{objectType, objectId, profileId}`. */
@Serializable data class ListenLaterDelta(val added: List<ListenLaterEntry> = emptyList(), val updated: List<ListenLaterEntry> = emptyList(), val removed: List<ListenLaterEntry> = emptyList())
@Serializable data class SyncResponse(
    val status: String? = null, val token: String? = null, val reset: Boolean? = null, val isPartial: Boolean? = null,
    val recents: RecentsDelta? = null, val playlists: PlaylistsDelta? = null, val listenLaterItems: ListenLaterDelta? = null,
    val markers: MarkersDelta? = null, val tags: TagsDelta? = null, val playlistFolders: PlaylistFoldersDelta? = null,
    val profileSettings: List<ProfileSettings>? = null,
)
/** `MobileSyncPlaylistFolder` ([core]): a playlist folder; `parentId` null = top level, `folderType` custom/profile/shared/imported/... */
@Serializable data class PlaylistFolder(
    val playlistFolderId: String, val name: String? = null, val folderType: String? = null, val modificationTime: String? = null,
    val parentId: String? = null, val childrenIds: List<String> = emptyList(), val canEdit: Boolean? = null, val canDelete: Boolean? = null,
    val allowSubFolders: Boolean? = null, val canAddContent: Boolean? = null, val isVisible: Boolean? = null,
)
@Serializable data class PlaylistFoldersDelta(val added: List<PlaylistFolder> = emptyList(), val updated: List<PlaylistFolder> = emptyList(), val removed: List<String> = emptyList())
/** `MobileSyncProfileSettings` ([core]): sent whole each time, one per profile. */
@Serializable data class ProfileSettings(val profileId: String? = null, val hasUsedListenLater: Boolean? = null, val listenLaterImageUris: List<String> = emptyList())
/** `MobileSyncMarker {objectType, objectId, profileId, marker}`: `library` markers carry no profile, `favorite` ones do ([core]). */
@Serializable data class Marker(val objectType: String? = null, val objectId: String? = null, val profileId: String? = null, val marker: String? = null)
@Serializable data class MarkersDelta(val added: List<Marker> = emptyList(), val removed: List<Marker> = emptyList())
/** A tag item: `{objectType, objectId, localizedName, imageUri}` in /sync; mutations send `{objectType, objectId}`. */
@Serializable data class TagItem(val objectType: String, val objectId: String, val localizedName: String? = null, val imageUri: String? = null)
@Serializable data class Tag(
    val tagId: String, val profileId: String? = null, val name: String? = null, val imageUris: List<String> = emptyList(), val itemCount: Int? = null,
    val modificationTime: JsonElement? = null, val creationTime: JsonElement? = null, val items: List<TagItem> = emptyList(),
)
@Serializable data class TagsDelta(val added: List<Tag> = emptyList(), val updated: List<Tag> = emptyList(), val removed: List<String> = emptyList())

// Lyrics (doc 5.5): `GET /tracks/<id>/lyrics` and `/lrc`, 404 when the track has none.
@Serializable data class LyricsText(val text: String? = null, val author: String? = null, val publisher: String? = null)
@Serializable data class LrcText(val lrcText: String? = null, val author: String? = null, val publisher: String? = null)

// `/browse/composition/{recordings,albums}` (doc 13.8): one group per performance (recordings) or one group of albums.
@Serializable data class BrowseGroupItem(
    val trackId: String? = null, val albumId: String? = null, val compositionId: String? = null, val sortKey: String? = null,
    val sources: List<String> = emptyList(), val librarySources: List<String> = emptyList(), val isInLibrary: Boolean? = null,
)
@Serializable data class BrowseGroup(val type: String? = null, val items: List<BrowseGroupItem> = emptyList())
/** `filterInfo` of the recordings list: complete and incomplete performances ([core] `API_browse_composition_recordings`). */
@Serializable data class RecordingsFilterInfo(val isCompleteCount: Int? = null, val isNotCompleteCount: Int? = null)
@Serializable data class BrowseGroups(val groups: List<BrowseGroup> = emptyList(), val filterInfo: RecordingsFilterInfo? = null)

// Composition page (doc 5.6)
@Serializable data class CompositionInfo(
    val compositionId: String? = null, val lengthSeconds: Double? = null, val period: String? = null, val form: String? = null,
    val compositionStartDate: String? = null, val compositionEndDate: String? = null, val isClassical: Boolean? = null,
)
@Serializable data class CompositionPart(val sequenceNumber: Int? = null, val title: String? = null, val firstLine: String? = null, val role: String? = null, val parts: List<CompositionPart> = emptyList())
@Serializable data class CompositionParts(val parts: List<CompositionPart> = emptyList())
@Serializable data class FormCompositions(val form: String? = null, val compositions: List<CompositionRef> = emptyList())
/** `page.artist.notable_compositions {forms:[{form, localizedForm, compositions:[id]}]}` ([core] ArtistPage). */
@Serializable data class NotableForm(val form: String? = null, val localizedForm: String? = null, val compositions: List<String> = emptyList())
@Serializable data class NotableCompositions(val forms: List<NotableForm> = emptyList())
/** `page.artist.library_compositions {items:[{compositionId}]}`: ids only (rows come from /metadata). */
@Serializable data class LibraryCompositions(val items: List<CompositionRef> = emptyList())

// Folders (doc 5.6). `contentLocation` names a folder: a watched location plus a path inside it ("" = its root).
@Serializable data class FolderLocation(val locationId: String, val relativePath: String = "")
@Serializable data class FolderItem(
    val pathName: String? = null, val fileSizeBytes: Long? = null, val trackCount: Int? = null, val modificationTime: String? = null,
    val addedTime: String? = null, val contentLocation: FolderLocation? = null, val type: String? = null,
)
@Serializable data class RootFolder(val name: String? = null, val locationId: String, val relativePath: String = "", val locationType: String? = null, val pathComponents: List<String> = emptyList())
@Serializable data class FolderList(val folders: List<FolderItem> = emptyList())
@Serializable data class RootFolders(val folders: List<RootFolder> = emptyList())
@Serializable data class FolderInfo(val currentFolder: FolderItem? = null)
@Serializable data class TrackFileInfo(val fileName: String? = null, val fileSize: Long? = null, val format: String? = null, val sampleRate: Int? = null, val bitDepth: Int? = null, val channels: Int? = null)
