package codes.noa.arc.ui.model

import codes.noa.arc.proto.AlbumLite
import codes.noa.arc.proto.ContinueSession
import codes.noa.arc.proto.PerformerLite
import codes.noa.arc.proto.TrackLite
import java.time.LocalDate
import java.time.format.DateTimeFormatter
import java.util.Locale

data class AlbumCard(
    val id: String, val title: String, val subtitle: String, val image: String?,
    val overline: String? = null, val date: String? = null, val type: String? = null,
    /** What the tile opens: album, track, artist, playlist or composition (recents and Listen Later mix them). */
    val kind: String = "album",
    /** `Local` for library files; streaming albums carry their service (`source`, and `contentSource` for where the audio is). */
    val source: String? = null,
    val contentSource: String? = null,
    /** Main artists with ids (Go to <artist>). */
    val artists: List<ArtistLink> = emptyList(),
    /** `containsExplicitContent`: ARC's "E" on the cover. */
    val explicit: Boolean = false,
)
/** An artist a menu can go to. */
@kotlinx.serialization.Serializable data class ArtistLink(val id: String, val name: String)
/** [image] is the round portrait (the avatar, else the photo); [photo] the wide picture of the artist page's banner. */
data class ArtistCard(val id: String, val name: String, val image: String?, val source: String? = null, val photo: String? = null)
data class PlaylistCard(val id: String, val name: String, val subtitle: String, val image: String?)
data class MixCard(val id: String, val title: String, val featuring: String, val image: String?)
/** A Daily Mix page (dailymix): "<name> Mix", "Featuring ... and more", its tracks. */
data class MixData(val id: String, val title: String, val featuring: String, val image: String?, val tracks: List<TrackItem>) {
    val totalSec get() = tracks.sumOf { it.lengthSec ?: 0.0 }
}
/** The Daily Picks page (dailypicks): the day ("DECEMBER 12TH") and the picks; the Core keeps one day (`generatedForDate`). */
data class DailyPicksData(val date: String, val albums: List<AlbumCard>)
data class StationCard(val id: String, val name: String, val subtitle: String, val image: String?)

@kotlinx.serialization.Serializable
data class TrackItem(
    val id: String, val title: String, val subtitle: String, val image: String?,
    val lengthSec: Double? = null, val albumId: String? = null, val albumTitle: String? = null,
    val artists: List<String> = emptyList(), val trackNumber: Int? = null, val mediaNumber: Int? = null,
    val playbackTrackId: String? = null, val source: String? = null, val compositionId: String? = null,
    /** `playedHow` of the playHistory this item reports (doc 7.3): `radio` for tracks Roon Radio queued, else `manual`. */
    val playedHow: String = "manual",
    /** Performers, then composers, with ids: the menu's "Go to <artist>" entries. */
    val artistLinks: List<ArtistLink> = emptyList(),
    /** The track's credits, one line per artist (View credits). */
    val credits: List<CreditLine> = emptyList(),
    val hasLyrics: Boolean = false, val hasLrc: Boolean = false,
    /** The artist id of each name in [artists] (same order), null for a name-only artist: Now Playing's artist line taps. */
    val artistIds: List<String?> = emptyList(),
) {
    /** A file in the library (Go to folder, favorites). */
    val isLocal get() = source == "Local"
    /** [artists] with their ids: each one its own tap target on Now Playing (ARC opens that artist's page). */
    val artistLine: List<Pair<String, String?>> get() = artists.mapIndexed { i, n -> n to (artistIds.getOrNull(i) ?: artistLinks.firstOrNull { it.name == n }?.id) }
}

data class ContinueCard(val session: ContinueSession, val tracksLeft: Int, val from: String, val with: String)

sealed interface HomeSection {
    val key: String
    /**
     * Recent Activity: [played] and [added] are Home's tiles, [playedRows] and [addedRows] the rows of its MORE page
     * (where a played track is listed as its album, like ARC).
     */
    data class RecentActivity(val played: List<AlbumCard>, val added: List<AlbumCard>, val cont: ContinueCard?,
        val playedRows: List<AlbumCard> = played, val addedRows: List<AlbumCard> = added) : HomeSection { override val key = "recent" }
    data class ListenLater(val items: List<AlbumCard>) : HomeSection { override val key = "listenlater" }
    data class BecauseYouPlayed(val seedTitle: String, val seedArtist: String, val seedImage: String?, val albums: List<AlbumCard>, override val key: String) : HomeSection
    data class DailyPicks(val date: String, val fromArtists: String, val albums: List<AlbumCard>) : HomeSection { override val key = "dailypicks" }
    data class NewReleases(val albums: List<AlbumCard>, val singles: List<AlbumCard>) : HomeSection { override val key = "newreleases" }
    data class DailyMixes(val mixes: List<MixCard>) : HomeSection { override val key = "mixes" }
    data class Playlists(val title: String, val action: String?, val playlists: List<PlaylistCard>, override val key: String) : HomeSection
    data class Artists(val title: String, val artists: List<ArtistCard>, override val key: String) : HomeSection
    data class Feature(val overline: String, val title: String, val image: String?, val tracks: List<TrackItem>, override val key: String) : HomeSection
    data class Stations(val title: String, val stations: List<StationCard>, override val key: String) : HomeSection
    data class Listening(val artists: List<ArtistCard>, val albums: List<AlbumCard>, val minutes: List<Int>) : HomeSection { override val key = "listening" }
}

data class HomeData(val sections: List<HomeSection>)

@kotlinx.serialization.Serializable data class CreditLine(val name: String, val roles: String, val artistId: String?)
data class AlbumData(
    val album: AlbumCard,
    val releaseDate: String?,
    val tracks: List<TrackItem>,
    val discTitles: Map<Int, String> = emptyMap(),
    val info: List<Pair<String, String>>,
    val review: String?,
    val credits: List<CreditLine>,
    val more: List<Pair<String, List<AlbumCard>>>,
    /** INFO stats line pieces (20.2): "54 min", "Album", "FLAC 48 kHz 24bit", DR, "Added January 4, 2023". */
    val stats: List<String> = emptyList(),
    val dynamicRange: Int? = null,
    /** Genre chips: (English name for /pages/genre, label). */
    val genres: List<Pair<String, String>> = emptyList(),
    /** VERSIONS tab (20.1). */
    val versions: List<VersionRow> = emptyList(),
    /** The artist's block under the tracks: Selected discography / My library tabs (`page.album.selected_discography[_in_library]`). */
    val discography: List<AlbumCard> = emptyList(), val discographyInLibrary: List<AlbumCard> = emptyList(),
    /** "All tracks also performed by <artist>" above the tracks. */
    val alsoPerformedBy: String? = null,
    /** The album's artist line with its links (`albumArtistWithLinks`, ARC's AlbumArtistNameLinks): "[[id|name]] / [[id|name]]". */
    val artistWithLinks: String? = null,
    /** The "also performed by" people with their artist ids. */
    val alsoLinks: List<ArtistLink> = emptyList(),
    /** Similar artists with their "If you like ..." names (`page.album.similar_artists`). */
    val similar: List<ArtistCard> = emptyList(), val similarLike: Map<String, List<String>> = emptyMap(),
    /** Credited on "<title>": the people of `page.album.credits.creditedOn` and their first role ("Vocals"). */
    val creditedOn: List<Pair<ArtistCard, String>> = emptyList(),
) { val totalSec get() = tracks.sumOf { it.lengthSec ?: 0.0 } }

/** One row of the VERSIONS tab: [group] library | other | streaming. */
data class VersionRow(val albumId: String, val title: String, val artist: String, val image: String?, val version: String?, val formats: String,
                      val source: String, val group: String, val primary: Boolean)

/** Genre page (20.3). */
data class GenreData(val name: String, val label: String, val description: String?, val albums: List<AlbumCard>, val artists: List<ArtistCard>,
                     val newReleases: List<AlbumCard>, val recommended: List<AlbumCard>, val recommendedArtists: List<ArtistCard>, val subGenres: List<Pair<String, String>>)

data class ArtistData(
    val artist: ArtistCard, val nativeName: String?, val popular: List<TrackItem>, val libraryAlbums: List<AlbumCard>,
    val sections: List<Pair<String, List<AlbumCard>>>, val similar: List<ArtistCard>, val bio: String?,
    /** A composer's page (composer_0..3): the COMPOSITIONS tab, Compositions in my library, Notable Compositions by form, Similar composers, Top conductors. */
    val isComposer: Boolean = false,
    val libraryCompositions: List<BrowserRow> = emptyList(),
    val notable: List<Pair<String, List<BrowserRow>>> = emptyList(),
    val similarComposers: List<ArtistCard> = emptyList(),
    val topConductors: List<ArtistCard> = emptyList(),
    val topPerformers: List<ArtistCard> = emptyList(),
    /** "Erik" / "Satie" for the two-line hero (from `lastFirstName` "Satie, Erik"). */
    val firstName: String? = null, val lastName: String? = null,
    /** Popular tracks of the library only (`popular_tracks_in_library`): the My library tab next to Popular. */
    val popularInLibrary: List<TrackItem> = emptyList(),
    /** Ids of Compositions in my library; [libraryCompositions] are drawn from them. */
    val libraryCompositionIds: List<String> = emptyList(),
    /** Albums in my library with the Core's sort keys, for ARC's Popularity / Release date / Title menu. */
    val libraryAlbumsSorted: List<LibAlbum> = emptyList(),
    /** Similar artists' "If you like ..." names, by artist id. */
    val similarLike: Map<String, List<String>> = emptyMap(),
    /** INFO: Around the web (the link types ARC draws) and Member of. */
    val webRefs: List<codes.noa.arc.proto.WebRef> = emptyList(),
    val memberOf: List<ArtistCard> = emptyList(),
    /** How many compositions `/browse/artist/compositions` has: ARC's COMPOSITIONS tab shows when there are any. */
    val compositionCount: Int = 0,
)

/** An album of "Albums in my library" and its sort keys (popularity highest first; date and title ascending). */
data class LibAlbum(val card: AlbumCard, val popularity: Double, val date: String, val title: String,
                    /** `mainAlbums` (Albums in my library), `otherAlbums` (Singles & EPs), `appearanceAlbums` (Appearances). */
                    val group: String = "mainAlbums")

data class PlaylistData(val playlist: PlaylistCard, val tracks: List<TrackItem>, val description: String?,
                        /** Each track's place in the playlist's items (entries without a track object are not shown): Remove and drag edit these. */
                        val itemIndexes: List<Int> = tracks.indices.toList()) {
    val totalSec get() = tracks.sumOf { it.lengthSec ?: 0.0 }
}

/**
 * One browser row as ARC draws it: title, subtitle, cover (or a 2x2 collage for playlists, initials for portraits
 * without a photo); [track] for track rows (play, ⋯), [card] for album rows (⋯), [source] for the source icon.
 */
data class BrowserRow(val id: String, val title: String, val subtitle: String, val image: String?, val kind: String = "album",
                      val images: List<String> = emptyList(), val track: TrackItem? = null, val source: String? = null,
                      val artists: List<ArtistLink> = emptyList(), val card: AlbumCard? = null)

/** One RECENT search: a submitted text, or a tapped result ([kind] + [objectId]). */
data class RecentSearch(val recentId: String, val label: String, val kind: String? = null, val objectId: String? = null,
                        /** The object's picture (ARC draws it in the row; a typed search gets the search icon). */
                        val image: String? = null, val subtitle: String? = null)
/** One instant-search row: "Artist | ..." and the object it opens. */
data class InstantRow(val kind: String, val text: String, val objectType: String? = null, val objectId: String? = null,
                       /** Second line (an album's artist, a track's artists) and the object's picture. */
                       val subtitle: String = "", val image: String? = null)

data class CompositionData(
    val id: String, val title: String, val composers: List<ArtistCard>, val image: String?, val meta: List<Pair<String, String>>,
    val description: String?, val parts: List<String>, val performers: List<Pair<String, List<ArtistCard>>>,
    val moreTitle: String?, val more: List<BrowserRow>,
    /** `/browse/composition/recordings`: each performance's tracks in order (doc 13.8). */
    val performances: List<Performance> = emptyList(),
    /** `/browse/composition/albums`. */
    val albums: List<AlbumCard> = emptyList(),
    val source: String? = null,
    /** Hero lines (comp_page): "1888", "2 RECORDINGS", "Modern, 9 minutes". */
    val year: String? = null, val recordings: Int = 0, val periodLength: String? = null,
    /** All recordings' view and sort as loaded. */
    val options: RecordingOptions = RecordingOptions(),
)

/**
 * The composition page's All recordings menu (comp_recsort): VIEW Albums / Recordings, SORT BY, Only complete
 * performances ([app] `CompositionRecordingsBrowserPreferences` popularity, `CompositionAlbumsBrowserPreferences` popularity).
 */
data class RecordingOptions(val albums: Boolean = false, val sort: String = "popularity", val ascending: Boolean = false, val complete: Boolean = false,
                            /** The library toggle left of the label (comp_page2): recordings in the library only (`isInLibrary` of the reply, filtered here). */
                            val libraryOnly: Boolean = false) {
    val label: String get() = (if (albums) "Albums" else "Recordings") + " by " + (sorts(albums).firstOrNull { it.first == sort }?.second?.lowercase() ?: sort)
    companion object {
        /** (Core `ordering`, label): recordings Recording date, Release date, Popularity, Track; albums [inf] Release date, Popularity, Album title. */
        fun sorts(albums: Boolean) = if (albums) listOf("date" to "Release date", "popularity" to "Popularity", "title" to "Album title")
            else listOf("date" to "Recording date", "releaseDate" to "Release date", "popularity" to "Popularity", "title" to "Track")
    }
}

/** One recording of a composition: its tracks (movements) in order, who performs, where it is from. */
data class Performance(val tracks: List<TrackItem>, val performers: String, val album: String?, val image: String?,
                       val title: String? = null, val releaseDate: String? = null, val albumId: String? = null, val composers: String? = null,
                       val inLibrary: Boolean = true) {
    val totalSec get() = tracks.sumOf { it.lengthSec ?: 0.0 }
}

/** Lyrics of a track: plain text, and LRC lines when the Core has synced ones. */
data class LyricsData(val text: String?, val lines: List<codes.noa.arc.proto.Lrc.Line>, val author: String?, val publisher: String?)

/** A folder row: subfolder or root location. */
data class FolderRow(val location: codes.noa.arc.proto.FolderLocation, val name: String, val subtitle: String)
data class FolderRootData(val favorites: List<FolderRow>, val roots: List<FolderRow>)
data class FolderData(
    val location: codes.noa.arc.proto.FolderLocation, val name: String, val subtitle: String, val folders: List<FolderRow>,
    /** Track order per Core sort key (`page.folderdetails.tracks.sorted.<key>`). */
    val sorts: Map<String, List<TrackItem>>, val fileInfo: Map<String, String>,
) { fun tracks(key: String) = sorts[key] ?: sorts.values.firstOrNull() ?: emptyList() }

data class SearchData(
    val recent: List<RecentSearch> = emptyList(),
    val services: List<String> = emptyList(),
    val instant: List<InstantRow> = emptyList(),
    val top: AlbumCard? = null,
    val artists: List<ArtistCard> = emptyList(),
    val albums: List<AlbumCard> = emptyList(),
    val tracks: List<TrackItem> = emptyList(),
    val composers: List<ArtistCard> = emptyList(),
    val compositions: List<BrowserRow> = emptyList(),
    /** Genre names (Genres row; a tap opens the genre page). */
    val genres: List<String> = emptyList(),
)

// ---- mapping helpers ---------------------------------------------------------------------------------

fun AlbumLite.card(overline: String? = null) = AlbumCard(
    id = albumId, title = title ?: "", subtitle = albumArtist ?: mainArtists.joinToString(", ") { it.displayName },
    image = imageUri, overline = overline, date = formatRoonDate(releaseDate ?: originalReleaseDate), type = albumType,
    source = source, contentSource = contentSource, artists = mainArtists.filter { it.isNameOnly != true }.map { ArtistLink(it.artistId, it.displayName) },
    explicit = containsExplicitContent == true,
)
fun PerformerLite.card() = ArtistCard(artistId, displayName, avatarUri ?: photoUri, source, photoUri ?: avatarUri)
fun TrackLite.item(subtitleWithAlbum: Boolean = false): TrackItem {
    val perf = performers
    // The ids of the names in [perf]: the main performers' credits, else the album's main artists (name-only ones have none).
    val perfIds: List<String?> = credits.filter { it.type == "MainPerformer" && it.artist?.name != null }.map { it.artist?.artistId }.ifEmpty {
        album?.mainArtists?.map { if (it.isNameOnly == true) null else it.artistId } ?: emptyList()
    }
    val sub = if (subtitleWithAlbum) listOfNotNull(perf.joinToString(", ").ifEmpty { null }, album?.title).joinToString(" · ")
        else perf.joinToString(", ").let { if (it.isEmpty()) "" else "Performed by $it" }
    val performers = credits.filter { it.type == "MainPerformer" }.mapNotNull { c -> c.artist?.let { a -> a.artistId?.let { ArtistLink(it, a.name ?: "") } } }
        .ifEmpty { album?.mainArtists?.filter { it.isNameOnly != true }?.map { ArtistLink(it.artistId, it.displayName) } ?: emptyList() }
    val composers = composition?.composers?.mapNotNull { c -> c.artistId?.let { ArtistLink(it, c.name ?: "") } } ?: emptyList()
    val creditLines = credits.filter { it.artist?.name != null }.groupBy { it.artist!!.artistId ?: it.artist!!.name!! }.map { (_, cs) ->
        CreditLine(cs.first().artist!!.name!!, cs.mapNotNull { it.localizedRole?.text ?: it.role }.distinct().joinToString(", "), cs.first().artist!!.artistId)
    }
    return TrackItem(trackId, title ?: partName ?: "", sub, album?.imageUri, lengthSeconds, album?.albumId, album?.title, perf,
        trackNumber, mediaNumber, playbackTrackId ?: trackId, source, composition?.compositionId,
        artistLinks = (performers + composers).filter { it.name.isNotEmpty() }.distinctBy { it.id }, credits = creditLines,
        hasLyrics = hasLyrics == true, hasLrc = hasLRC == true, artistIds = perfIds)
}

/** `20260909` -> `September 9, 2026`. */
fun formatRoonDate(d: String?): String? {
    if (d == null || d.length < 8) return d?.take(4)
    return runCatching { LocalDate.parse(d.take(8), DateTimeFormatter.BASIC_ISO_DATE).format(DateTimeFormatter.ofPattern("MMMM d, yyyy", Locale.US)) }.getOrNull()
}

/** `2026-12-11` -> `DECEMBER 11TH`, as the Daily Picks card shows it. */
fun dailyPicksDate(iso: String?): String {
    val d = iso?.let { runCatching { LocalDate.parse(it.take(10)) }.getOrNull() } ?: return ""
    val n = d.dayOfMonth
    val suf = if (n in 11..13) "th" else when (n % 10) { 1 -> "st"; 2 -> "nd"; 3 -> "rd"; else -> "th" }
    return (d.month.getDisplayName(java.time.format.TextStyle.FULL, Locale.US) + " $n$suf").uppercase(Locale.US)
}

/** "A, B, and C": ARC's Daily Picks line puts a comma before the last name. */
fun joinNamesSerial(names: List<String>): String = when (names.size) {
    0 -> ""; 1 -> names[0]; 2 -> "${names[0]} and ${names[1]}"
    else -> names.dropLast(1).joinToString(", ") + ", and " + names.last()
}

/** ARC's mix line: up to [n] touchstones, then "and more" once there are [n] (a real Core: five names, "..., lena and more"). */
fun featuring(names: List<String>, n: Int): String = "Featuring " + if (names.size >= n) names.take(n).joinToString(", ") + " and more" else joinNames(names)

fun joinNames(names: List<String>): String = when (names.size) {
    0 -> ""; 1 -> names[0]; 2 -> "${names[0]} and ${names[1]}"
    else -> names.dropLast(1).joinToString(", ") + " and " + names.last()
}
