package codes.noa.arc.ui.model

import codes.noa.arc.proto.AlbumsPayload
import codes.noa.arc.proto.ArtistsPayload
import codes.noa.arc.proto.MixesPayload
import codes.noa.arc.proto.PageData
import codes.noa.arc.proto.PlaylistsPayload
import codes.noa.arc.proto.TracksPayload
import kotlinx.serialization.Serializable

/**
 * One section of a TIDAL page (r3_tidal_*): its title, the Core's view-all list behind MORE (`POST /tidal/<kind>/<category>`,
 * or `/tidal/genre/<kind>/<path>` on a genre page; [core] TidalLandingPage / API_tidal_*; null category = no MORE), and
 * the items the page carries. Genres and moods are tiles that open their own page.
 */
data class TidalSection(val key: String, val title: String, val kind: String, val category: String?,
                        val mixes: List<MixCard> = emptyList(), val tracks: List<TrackItem> = emptyList(),
                        val albums: List<AlbumCard> = emptyList(), val playlists: List<PlaylistCard> = emptyList(),
                        val artists: List<ArtistCard> = emptyList(), val links: List<TidalLink> = emptyList()) {
    val isEmpty get() = mixes.isEmpty() && tracks.isEmpty() && albums.isEmpty() && playlists.isEmpty() && artists.isEmpty() && links.isEmpty()
}

/** A genre or mood tile: its name and the `path` its page and lists take. */
@Serializable data class TidalLink(val name: String = "", val path: String = "", val image: String? = null)
@Serializable private data class GenresPayload(val genres: List<TidalLink> = emptyList())
@Serializable private data class MoodsPayload(val moods: List<TidalLink> = emptyList())

/** One tab of the TIDAL page and its sections (empty ones left out). */
data class TidalTab(val title: String, val sections: List<TidalSection>)
data class TidalData(val tabs: List<TidalTab>) {
    /** WHAT'S NEW, the first tab. */
    val sections: List<TidalSection> get() = tabs.firstOrNull()?.sections.orEmpty()
}

/** A view-all list (MORE): the items of one category. */
data class TidalList(val title: String, val kind: String, val mixes: List<MixCard> = emptyList(), val tracks: List<TrackItem> = emptyList(),
                     val albums: List<AlbumCard> = emptyList(), val playlists: List<PlaylistCard> = emptyList())

/** A genre page ("TIDAL | Blues": New playlists, New albums, New tracks) or a mood page (its playlists). */
data class TidalSubPage(val title: String, val path: String, val genre: Boolean, val sections: List<TidalSection>)

object TidalMapper {
    /** (page.tidallanding.<key>, title, kind, view-all category) per tab, in ARC's order (r3_tidal_0, tidal_explore_*, tidal_playlists_*, tidal_collection_*). */
    data class Spec(val key: String, val title: String, val kind: String, val category: String?)

    val TABS: List<Pair<String, List<Spec>>> = listOf(
        "WHAT'S NEW" to listOf(
            Spec("mixes_for_you", "Mixes for you", "mixes", "mixesForYou"),
            Spec("recommended_new_tracks", "Recommended new tracks", "tracks", "recommendedNewTracks"),
            Spec("suggested_new_albums", "Suggested new albums", "albums", "suggestedNewAlbums"),
            Spec("playlists_popular", "Popular playlists on TIDAL", "playlists", "popular"),
            Spec("history_mixes", "Your listening history", "mixes", "historyMixes")),
        "EXPLORE" to listOf(
            Spec("explore_genres", "Genres", "genres", null),
            Spec("hires_headphone_playlists", "HiRes: Headphone classics", "playlists", "hiresHeadphone"),
            Spec("staff_picks_albums", "Staff picks: Albums", "albums", "staffPicksAlbums"),
            Spec("staff_picks_playlists", "Staff picks: Playlists", "playlists", "staffPicks"),
            Spec("staff_picks_tracks", "Staff picks: Tracks", "tracks", "staffPicksTracks"),
            Spec("explore_moods", "Moods", "moods", null),
            Spec("top_albums", "Top albums", "albums", "topAlbums"),
            Spec("top_tracks", "Top tracks", "tracks", "topTracks"),
            Spec("rising_albums", "TIDAL rising", "albums", "risingAlbums"),
            Spec("rising_tracks", "Rising tracks", "tracks", "risingTracks")),
        // The two after Popular were null on the test account; their titles are ARC's strings (essentialsToExploreTitle, justUpdatedTitle) [inf: place].
        "PLAYLISTS" to listOf(
            Spec("playlists_new", "New playlists", "playlists", "new"),
            Spec("playlists_staff_picks", "Staff picks", "playlists", "staffPicks"),
            Spec("playlists_popular_playlist_tab", "Popular playlists on TIDAL", "playlists", "popular"),
            Spec("playlists_essential", "Essentials to explore", "playlists", "essentials"),
            Spec("just_updated_playlists", "Just updated", "playlists", "justUpdated")),
        // Favorite albums was the only non-null one on the test account; the others follow it when the Core sends them [inf: order].
        "MY TIDAL COLLECTION" to listOf(
            Spec("collection_favorite_albums", "Favorite albums", "albums", "favoriteAlbums"),
            Spec("collection_favorite_tracks", "Favorite tracks", "tracks", "favoriteTracks"),
            Spec("collection_favorite_artists", "Favorite artists", "artists", null)),
    )

    /** "Ines Sable, Otto, Paper Engine and more": a TIDAL mix's line under its name. */
    fun mixLine(names: List<String>) = if (names.size > 3) names.take(3).joinToString(", ") + " and more" else names.joinToString(", ")

    fun mixCard(m: codes.noa.arc.proto.Mix) = MixCard(m.mixId, m.title, mixLine(m.touchstones), m.image)

    fun playlistCard(pl: codes.noa.arc.proto.Playlist) = PlaylistCard(pl.playlistId, pl.name ?: "", "Playlist", pl.image)

    private fun section(p: PageData, type: String, s: Spec): TidalSection? {
        val out = when (s.kind) {
            "mixes" -> TidalSection(s.key, s.title, s.kind, s.category, mixes = p.payload(type, MixesPayload.serializer())?.mixes.orEmpty().map(::mixCard))
            "tracks" -> TidalSection(s.key, s.title, s.kind, s.category, tracks = p.payload(type, TracksPayload.serializer())?.tracks.orEmpty()
                .mapNotNull { p.tracks[it.trackId]?.item(subtitleWithAlbum = true) })
            "albums" -> TidalSection(s.key, s.title, s.kind, s.category, albums = p.payload(type, AlbumsPayload.serializer())?.albums.orEmpty().mapNotNull { p.albums[it.albumId]?.card() })
            "artists" -> TidalSection(s.key, s.title, s.kind, s.category, artists = p.payload(type, ArtistsPayload.serializer())?.artists.orEmpty().mapNotNull { p.artists[it.artistId]?.card() })
            "genres" -> TidalSection(s.key, s.title, s.kind, s.category, links = p.payload(type, GenresPayload.serializer())?.genres.orEmpty())
            "moods" -> TidalSection(s.key, s.title, s.kind, s.category, links = p.payload(type, MoodsPayload.serializer())?.moods.orEmpty())
            else -> TidalSection(s.key, s.title, s.kind, s.category, playlists = p.payload(type, PlaylistsPayload.serializer())?.playlists.orEmpty().map(::playlistCard))
        }
        return out.takeIf { !it.isEmpty }
    }

    /** The landing page (`POST /pages/landing-page/tidal`): ARC's four tabs; sections the Core sends as null are left out. */
    fun landing(p: PageData): TidalData = TidalData(TABS.map { (t, specs) -> TidalTab(t, specs.mapNotNull { section(p, "page.tidallanding.${it.key}", it) }) })

    /**
     * A genre page (`/pages/landing-page/tidal/genre {genrePath, genreName}`: New playlists, New albums, New tracks, each
     * with MORE = `/tidal/genre/<kind>/<path>`) or a mood page (`/mood {moodPath, moodName}`: its playlists, no MORE).
     */
    fun subPage(p: PageData, link: TidalLink, genre: Boolean): TidalSubPage {
        val specs = if (genre) listOf(Spec("genre.new_playlists", "New playlists", "playlists", "genre"), Spec("genre.new_albums", "New albums", "albums", "genre"),
            Spec("genre.new_tracks", "New tracks", "tracks", "genre")) else listOf(Spec("mood.playlists", "Playlists", "playlists", null))
        return TidalSubPage(link.name, link.path, genre, specs.mapNotNull { section(p, "page.tidallanding.${it.key}", it) })
    }
}
