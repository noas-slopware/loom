package codes.noa.arc.ui

import codes.noa.arc.ui.model.TrackItem

/** Navigation and playback callbacks shared by every screen. Defaults are no-ops so screenshots need none. */
data class Actions(
    val openAlbum: (String) -> Unit = {},
    val openArtist: (String) -> Unit = {},
    val openPlaylist: (String) -> Unit = {},
    val openBrowser: (String) -> Unit = {},
    val openNowPlaying: () -> Unit = {},
    val openSettings: () -> Unit = {},
    val openDownloads: () -> Unit = {},
    val back: () -> Unit = {},
    val play: (List<TrackItem>, Int) -> Unit = { _, _ -> },
    /** A play from an album, playlist, artist or composition page: [play] plus the object, for Recent Activity. */
    val playFrom: (List<TrackItem>, Int, String, String) -> Unit = { l, i, _, _ -> play(l, i) },
    val trackMenu: (TrackItem) -> Unit = {},
    val toggle: () -> Unit = {},
    val next: () -> Unit = {},
    val previous: () -> Unit = {},
    /** The Now Playing pager or mini player settled on this queue index (ARC's `ActiveTrackPagedBuilder`). */
    val skipTo: (Int) -> Unit = {},
    /** Closes Now Playing (the collapse button, a swipe down, back). */
    val closeNowPlaying: () -> Unit = {},
    val seek: (Long) -> Unit = {},
    val shuffle: (Boolean) -> Unit = {},
    val repeat: () -> Unit = {},
    val openQueue: () -> Unit = {},
    val clearUpcoming: () -> Unit = {},
    val clearAll: () -> Unit = {},
    val addNext: (TrackItem) -> Unit = {},
    val addToQueue: (TrackItem) -> Unit = {},
    val search: (String) -> Unit = {},
    val instant: (String) -> Unit = {},
    val continueListening: (codes.noa.arc.ui.model.ContinueCard) -> Unit = {},
    /** Continue Listening tile's x. */
    val dismissContinue: (codes.noa.arc.ui.model.ContinueCard) -> Unit = {},
    /** "Start radio" from a track, album or artist (type, objectId). */
    val startRadio: (codes.noa.arc.proto.RadioType, String) -> Unit = { _, _ -> },
    /** Queue sheet "Roon Radio" switch. */
    val setAutoRadio: (Boolean) -> Unit = {},
    /** Add to (true) or remove from (false) Listen Later: objectType, objectId. */
    val listenLater: (String, String, Boolean) -> Unit = { _, _, _ -> },
    val isListenLater: (String, String) -> Boolean = { _, _ -> false },
    val openListenLater: () -> Unit = {},
    /** Recent Activity's MORE: its page on the given tab (0 Played, 1 Added). */
    val openRecentActivity: (Int) -> Unit = {},
    /** A section's MORE (docs/arc-ux.md 38): its whole list on a page of its own. [singles] adds ALBUMS / SINGLES tabs. */
    val openAlbumList: (String, List<codes.noa.arc.ui.model.AlbumCard>, List<codes.noa.arc.ui.model.AlbumCard>?) -> Unit = { _, _, _ -> },
    val openArtistList: (String, List<codes.noa.arc.ui.model.ArtistCard>) -> Unit = { _, _ -> },
    val openTrackList: (String, List<TrackItem>) -> Unit = { _, _ -> },
    val openComposition: (String) -> Unit = {},
    val openFolders: () -> Unit = {},
    val openFolder: (codes.noa.arc.proto.FolderLocation) -> Unit = {},
    /** Play a folder's tracks in the Core's [sortBy] order, or shuffled. */
    val playFolder: (codes.noa.arc.proto.FolderLocation, String, Boolean) -> Unit = { _, _, _ -> },
    /** Open whatever a mixed tile stands for (album, track, artist, playlist, composition). */
    val openTile: (codes.noa.arc.ui.model.AlbumCard) -> Unit = {},
    val removeRecentSearch: (codes.noa.arc.ui.model.RecentSearch) -> Unit = {},
    val openRecentSearch: (codes.noa.arc.ui.model.RecentSearch) -> Unit = {},
    val openInstant: (codes.noa.arc.ui.model.InstantRow) -> Unit = {},
    /** Favorite (true) or Remove from favorites (false): objectType, objectId. */
    val favorite: (String, String, Boolean) -> Unit = { _, _, _ -> },
    /** Add to library (true) or Remove from library (false) for a streaming album or track: objectType, objectId, its origins (source, contentSource). */
    val library: (String, String, List<String?>, Boolean) -> Unit = { _, _, _, _ -> },
    /** Opens the Add to playlist picker for these tracks. */
    val addToPlaylist: (AddTarget) -> Unit = {},
    /** Opens the Add to tag picker for one object. */
    val addToTag: (TagTarget) -> Unit = {},
    val viewLyrics: (TrackItem) -> Unit = {},
    val viewCredits: (TrackItem) -> Unit = {},
    /** The folder of a library track (`/contentlocation/track`), or null; the menu shows Go to folder only when there is one. */
    val trackFolder: suspend (TrackItem) -> codes.noa.arc.proto.FolderLocation? = { null },
    /** Download an album or playlist (kind, id, title, subtitle, image) (16.4). */
    val download: (String, String, String, String, String?) -> Unit = { _, _, _, _, _ -> },
    val removeDownload: (String, String) -> Unit = { _, _ -> },
    /** Download state of an album or playlist: null, pending, inProgress, completed, failed. */
    val downloadStatus: (String, String) -> String? = { _, _ -> null },
    /** Ban this album / track (`banned` marker). */
    val ban: (String, String, Boolean) -> Unit = { _, _, _ -> },
    /** "Permanently delete from library" (after ARC's confirm prompt). */
    val deleteFromLibrary: (String, String) -> Unit = { _, _ -> },
    val openGenre: (String) -> Unit = {},
    /** The ⋯ sheet of an album (round buttons and ARC's entries). */
    val albumMenu: (codes.noa.arc.ui.model.AlbumCard, List<TrackItem>) -> Unit = { _, _ -> },
    /** Total duration of the queue, for "Add to queue" (np_more: "49:53"). */
    val queueSeconds: () -> Double = { 0.0 },
    val openSmartDownloads: () -> Unit = {},
    /** A track's ⋯ in a context: on its album page (no Go to album), in a playlist (Remove from playlist). */
    val trackMenuIn: (TrackItem, TrackContext) -> Unit = { _, _ -> },
    /** The ⋯ sheets of an artist (composer), a composition, a playlist, and of an album known only by id (browser rows). */
    val artistMenu: (codes.noa.arc.ui.model.ArtistCard) -> Unit = {},
    val compositionMenu: (CompositionTarget) -> Unit = {},
    val playlistMenu: (String) -> Unit = {},
    val albumMenuById: (String) -> Unit = {},
    val openMix: (String) -> Unit = {},
    val openDailyPicks: () -> Unit = {},
    val openPlaylistFolder: (String) -> Unit = {},
    /** The download state sheet of an album's (or playlist's) download icon: "<title> | OPUS · 6 MB · Balanced". */
    val downloadInfo: (String, String, String) -> Unit = { _, _, _ -> },
    /** Search > Services > TIDAL (and Home's BROWSE TIDAL): the TIDAL landing page. */
    val openTidal: () -> Unit = {},
    /** A TIDAL section's MORE: kind, category, title (and the genre path on a genre page). */
    val openTidalList: (String, String, String) -> Unit = { _, _, _ -> },
    val openTidalGenreList: (String, String, String) -> Unit = { _, _, _ -> },
    /** A TIDAL genre (true) or mood tile. */
    val openTidalSub: (codes.noa.arc.ui.model.TidalLink, Boolean) -> Unit = { _, _ -> },
    /** Play a mix from its tile's Play now (TIDAL mixes). */
    val playMix: (String) -> Unit = {},
)

/** Where a track's ⋯ was opened. */
sealed interface TrackContext {
    data object None : TrackContext
    data object Album : TrackContext
    /** In a playlist at [index]; [canEdit]: the user may remove it (`canEdit` of the synced playlist). */
    data class Playlist(val playlistId: String, val index: Int, val canEdit: Boolean) : TrackContext
}

/** What a composition's ⋯ needs. */
data class CompositionTarget(val id: String, val title: String, val composers: List<codes.noa.arc.ui.model.ArtistLink>, val image: String?, val source: String?)

/** What Add to playlist adds: a title for the prompts and the track ids (fetched when needed, e.g. an album's tracks). */
data class AddTarget(val title: String, val trackIds: suspend () -> List<String>)
/** What Add to tag adds. */
data class TagTarget(val title: String, val objectType: String, val objectId: String)
