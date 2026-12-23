package codes.noa.arc.proto

import kotlinx.serialization.Serializable
import kotlinx.serialization.json.JsonElement

// Lite objects (doc 5.6). Everything except ids is nullable or defaulted: the Core sends null freely.

@Serializable data class PerformerLite(
    val artistId: String, val source: String? = null, val name: String? = null, val nativeName: String? = null,
    val lastFirstName: String? = null, val avatarUri: String? = null, val photoUri: String? = null,
    val composerPopularity: Double? = null, val artistPopularity: Double? = null, val isNameOnly: Boolean? = null,
) { val displayName get() = name ?: nativeName ?: "" }

@Serializable data class AlbumFormat(
    val isMixed: Boolean? = null, val format: String? = null, val sampleRate: Int? = null, val bitsPerSample: Int? = null,
    val channels: Int? = null, val mqaOriginalSampleRate: Int? = null, val lossyBitrate: Int? = null,
)

@Serializable data class AlbumLite(
    val albumId: String, val albumType: String? = null, val source: String? = null, val contentSource: String? = null,
    val title: String? = null, val version: String? = null, val albumArtist: String? = null,
    val mainArtistsIds: List<String> = emptyList(), val mainArtists: List<PerformerLite> = emptyList(),
    val isCompilation: Boolean? = null, val isLive: Boolean? = null, val isBootleg: Boolean? = null, val isPick: Boolean? = null,
    val containsExplicitContent: Boolean? = null, val originalReleaseDate: String? = null, val releaseDate: String? = null,
    val imageUri: String? = null, val albumFormat: AlbumFormat? = null, val isDownloadSupported: Boolean? = null,
    val importDate: String? = null, val isAvailableForPlayback: Boolean? = null, val locationId: String? = null,
    val isClassical: Boolean? = null,
    /** Dynamic range from the Core's analysis (20.2), null when not analysed. */
    val loudnessRange: Double? = null,
)

@Serializable data class CreditArtist(val artistId: String? = null, val name: String? = null, val avatarUri: String? = null, val photoUri: String? = null)
@Serializable data class LocalizedName(val name: String? = null, val localizedName: String? = null) { val text get() = localizedName ?: name }
@Serializable data class Credit(val artist: CreditArtist? = null, val role: String? = null, val localizedRole: LocalizedName? = null, val type: String? = null)

@Serializable data class TrackAlbum(
    val albumId: String? = null, val title: String? = null, val albumArtist: String? = null,
    val mainArtists: List<PerformerLite> = emptyList(), val imageUri: String? = null, val releaseDate: String? = null,
    val originalReleaseDate: String? = null,
)
@Serializable data class TrackComposition(val compositionId: String? = null, val title: String? = null, val composers: List<CreditArtist> = emptyList())

@Serializable data class TrackLite(
    val trackId: String, val source: String? = null, val contentSource: String? = null, val title: String? = null,
    val album: TrackAlbum? = null, val composition: TrackComposition? = null, val lengthSeconds: Double? = null,
    val credits: List<Credit> = emptyList(), val hasLyrics: Boolean? = null, val hasLRC: Boolean? = null,
    val containsExplicitContent: Boolean? = null, val isDownloadSupported: Boolean? = null,
    val playbackTrackId: String? = null, val isAvailableForPlayback: Boolean? = null, val locationId: String? = null,
    val trackNumber: Int? = null, val mediaNumber: Int? = null, val partName: String? = null,
) {
    /** Main performers first, as ARC shows "Performed by ...". */
    val performers: List<String> get() = credits.filter { it.type == "MainPerformer" }.mapNotNull { it.artist?.name }.ifEmpty {
        album?.mainArtists?.map { it.displayName } ?: emptyList()
    }
}

@Serializable data class WorkLite(
    val compositionId: String, val source: String? = null, val title: String? = null, val performanceCount: Int? = null,
    val imageUri: String? = null, val composers: List<PerformerLite> = emptyList(),
    /** YYYYMMDD (0000 parts unknown); the row's year is the end date, else the start ([core] `CompositionDate`). */
    val compositionStartDate: String? = null, val compositionEndDate: String? = null,
) {
    val year: String? get() = (compositionEndDate ?: compositionStartDate)?.take(4)?.takeIf { it.length == 4 && it != "0000" }
}

@Serializable data class Playlist(
    val playlistId: String, val name: String? = null, val type: String? = null, val curatedBy: String? = null,
    val imageUris: List<String> = emptyList(), val coverImageUri: String? = null, val isDownloadSupported: Boolean? = null,
    val lengthSeconds: Double? = null, val itemCount: Int? = null,
    /** Sync-only fields (doc 7.2, CM 2.12): owner, whether the user may edit it, and its items with their ids. */
    val profileId: String? = null, val canEdit: Boolean? = null, val items: List<PlaylistItem>? = null,
    val modificationTime: JsonElement? = null,
    /** The playlist folder it is in (null = top level) and whether the user may delete it (`MobileSyncPlaylist`, [core]). */
    val parentId: String? = null, val canDelete: Boolean? = null,
) { val image get() = coverImageUri ?: imageUris.firstOrNull() }

@Serializable data class Channel(
    val stationId: String, val name: String? = null, val isExplicit: Boolean? = null, val hasAdvertising: Boolean? = null,
    val location: String? = null, val frequency: String? = null, val band: String? = null, val imageUri: String? = null,
)

@Serializable data class GenreMixDescription(val genreName: String? = null, val touchstones: List<String> = emptyList(), val imageUris: List<String> = emptyList())
@Serializable data class ArtistMixDescription(val artistName: String? = null, val touchstones: List<String> = emptyList(), val avatarUri: String? = null, val photoUri: String? = null)
@Serializable data class Mix(
    val mixId: String, val descriptionType: String? = null,
    val genreMixDescription: GenreMixDescription? = null, val artistMixDescription: ArtistMixDescription? = null,
) {
    val title get() = artistMixDescription?.artistName ?: genreMixDescription?.genreName ?: ""
    val touchstones get() = artistMixDescription?.touchstones ?: genreMixDescription?.touchstones ?: emptyList()
    val image get() = artistMixDescription?.photoUri ?: artistMixDescription?.avatarUri ?: genreMixDescription?.imageUris?.firstOrNull()
}

@Serializable data class Genre(val name: String? = null, val localizedName: String? = null, val imageUri: String? = null, val parentGenre: JsonElement? = null)
@Serializable data class Profile(val profileId: String, val name: String? = null, val imageUrl: String? = null)
@Serializable data class ProfilesResponse(val profiles: List<Profile> = emptyList())

// ---- id refs --------------------------------------------------------------------------------------------
@Serializable data class AlbumRef(val albumId: String, val review: Review? = null)
@Serializable data class ArtistRef(val artistId: String)
@Serializable data class TrackRef(val trackId: String)
@Serializable data class Review(val text: String? = null, val author: String? = null)

// ---- home fragments (doc 5.6) -----------------------------------------------------------------------------
@Serializable data class DailyPickBox(
    val oneBoxType: String? = null, val reason: String? = null, val itemType: String? = null,
    val seedAlbum: AlbumRef? = null, val seedArtist: ArtistRef? = null, val albums: List<AlbumRef> = emptyList(),
)
@Serializable data class DailyPicks(val generatedForDate: String? = null, val boxes: List<DailyPickBox> = emptyList())
@Serializable data class MixesPayload(val mixes: List<Mix> = emptyList())
@Serializable data class PlaylistsPayload(val playlists: List<Playlist> = emptyList())
@Serializable data class RecentListening(
    val dailyMinutesPlayed: List<Int> = emptyList(), val dates: List<String> = emptyList(),
    val weeklyMinutesPlayed: List<Int> = emptyList(), val totalMinutesPlayed: Int? = null,
)
@Serializable data class MinutesArtist(val artistId: String, val minutesPlayed: Int? = null)
@Serializable data class MinutesAlbum(val albumId: String, val minutesPlayed: Int? = null)
@Serializable data class WhatYouveBeenListeningTo(
    val isProfileEmpty: Boolean? = null, val period: String? = null, val validPeriods: List<String> = emptyList(),
    val topArtists: List<MinutesArtist> = emptyList(), val topAlbums: List<MinutesAlbum> = emptyList(),
)
@Serializable data class GenresForYouItem(val genre: Genre? = null, val localizedGenre: Genre? = null, val artists: List<ArtistRef> = emptyList())
@Serializable data class GenresForYou(val genres: List<GenresForYouItem> = emptyList())
@Serializable data class ArtistsPayload(val artists: List<ArtistRef> = emptyList())
@Serializable data class StationsPayload(val stations: List<Channel> = emptyList())
@Serializable data class AlbumsPayload(val albums: List<AlbumRef> = emptyList())
@Serializable data class ArtistWithTracks(val artist: ArtistRef? = null, val tracks: List<TrackRef> = emptyList())
@Serializable data class Collaborators(val artists: List<ArtistRef> = emptyList(), val tracks: List<TrackRef> = emptyList())

// ---- album fragments ------------------------------------------------------------------------------------
@Serializable data class TagRef(val tagId: String? = null, val name: String? = null)
@Serializable data class AlbumInfo(
    val albumId: String? = null, val mainArtistsIds: List<String> = emptyList(), val rating: JsonElement? = null,
    val tags: List<TagRef> = emptyList(), val localizedGenres: List<Genre> = emptyList(),
    val releaseCatalogNumber: String? = null, val releaseProductCode: String? = null, val labels: List<String> = emptyList(),
    val isIdentified: Boolean? = null, val addedDate: String? = null,
    /** The album's artist line with its links, as ARC shows it: "[[94:9:130343|Vera]] / [[94:9:188964|Ruth Birch]]". */
    val albumArtistWithLinks: String? = null,
)
@Serializable data class AlbumTrackRow(
    val trackId: String, val isTrackHidden: Boolean? = null, val sectionName: String? = null, val partName: String? = null,
    val credits: List<Credit> = emptyList(),
)
@Serializable data class AlbumTracks(val tracks: List<AlbumTrackRow> = emptyList())
@Serializable data class CreditSummary(
    val artistId: String, val types: List<String> = emptyList(), val roles: List<String> = emptyList(),
    val localizedRoles: List<LocalizedName> = emptyList(), val trackIds: List<String> = emptyList(),
)
@Serializable data class AlbumCredits(
    val creditedOn: List<CreditSummary> = emptyList(), val alsoPerformsOn: List<CreditSummary> = emptyList(),
    val composers: List<CreditSummary> = emptyList(), val production: List<CreditSummary> = emptyList(),
) { val all get() = creditedOn + alsoPerformsOn + composers + production }
@Serializable data class Disc(val mediaNumber: Int? = null, val title: String? = null, val trackCount: Int? = null)
@Serializable data class Discs(val discs: List<Disc> = emptyList())
@Serializable data class ContentLocation(val location: String? = null, val path: List<String> = emptyList())
@Serializable data class AlbumVersion(
    val albumId: String, val version: String? = null, val trackCount: Int? = null, val formats: List<String> = emptyList(),
    val contentSources: List<String> = emptyList(), val isPrimary: Boolean? = null, val contentLocations: List<ContentLocation> = emptyList(),
)
@Serializable data class AlbumVersions(
    val libraryGroupVersions: List<AlbumVersion> = emptyList(), val libraryOtherVersions: List<AlbumVersion> = emptyList(),
    val streamingVersions: List<AlbumVersion> = emptyList(),
)
@Serializable data class ReviewV2(val text: String? = null, val source: String? = null, val language: String? = null, val author: String? = null)
@Serializable data class SimilarArtists(val artists: List<ArtistRef> = emptyList())

// ---- playback / sessions ---------------------------------------------------------------------------------
@Serializable data class SignalStep(
    val type: String? = null, val format: String? = null, val content_source: String? = null, val quality: String? = null,
    val sample_rate: Int? = null, val bits_per_sample: Int? = null, val channels: Int? = null, val bitrate: Int? = null,
    val title: String? = null, val description: String? = null,
    val from_bits_per_sample: Int? = null, val to_bits_per_sample: Int? = null, val from_sample_rate: Int? = null, val to_sample_rate: Int? = null,
)
@Serializable data class PlaybackInfo(
    val playbackTrackId: String? = null, val noiseStartMs: Long? = null, val noiseEndMs: Long? = null,
    val trackGainDb: Double? = null, val trackPeakDb: Double? = null, val albumGainDb: Double? = null, val albumPeakDb: Double? = null,
    val hlsPlaylist: String? = null, val sourceSignalPath: List<SignalStep>? = null, val lossyBitrate: Int? = null,
)

enum class Quality(val wire: String) { Lossy("lossy"), LossyHigh("lossyHigh"), Cd("cd"), Original("original") }

@Serializable data class ExploreSection(val type: String? = null, val albums: List<AlbumRef> = emptyList(), val genre: Genre? = null, val startYear: Int? = null, val endYear: Int? = null)
@Serializable data class ExploreAlbums(val sections: List<ExploreSection> = emptyList())
@Serializable data class AlbumsArtists(val albums: List<AlbumRef> = emptyList(), val artists: List<ArtistRef> = emptyList(), val isFallback: Boolean? = null, val similarityType: String? = null)
