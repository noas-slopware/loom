package codes.noa.arc

import codes.noa.arc.data.ConnState
import codes.noa.arc.data.Phase
import codes.noa.arc.player.NowPlaying
import codes.noa.arc.player.RepeatMode
import codes.noa.arc.proto.ArcJson
import codes.noa.arc.proto.ClientData
import codes.noa.arc.proto.ContinueSession
import codes.noa.arc.proto.DiscoveredCore
import codes.noa.arc.proto.Fragment
import codes.noa.arc.proto.PageData
import codes.noa.arc.proto.PlaylistsPayload
import codes.noa.arc.proto.Profile
import codes.noa.arc.ui.model.AlbumData
import codes.noa.arc.ui.model.AlbumMapper
import codes.noa.arc.ui.model.ArtistData
import codes.noa.arc.ui.model.BrowserPage
import codes.noa.arc.ui.model.BrowserPrefs
import codes.noa.arc.ui.screens.BrowserUi
import codes.noa.arc.ui.model.BrowserRow
import codes.noa.arc.ui.model.ContinueCard
import codes.noa.arc.ui.model.HomeData
import codes.noa.arc.ui.model.HomeMapper
import codes.noa.arc.ui.model.HomeSection
import codes.noa.arc.ui.model.PageMappers
import codes.noa.arc.ui.model.PlaylistData
import codes.noa.arc.ui.model.SearchData
import codes.noa.arc.ui.model.AlbumCard
import codes.noa.arc.ui.model.CompositionData
import codes.noa.arc.ui.model.FolderData
import codes.noa.arc.ui.model.FolderRootData
import codes.noa.arc.ui.model.InstantRow
import codes.noa.arc.ui.model.RecentSearch
import codes.noa.arc.proto.FolderLocation
import codes.noa.arc.proto.TrackLite
import kotlinx.serialization.json.jsonArray
import kotlinx.serialization.json.jsonObject
import kotlinx.serialization.json.jsonPrimitive
import codes.noa.arc.ui.model.card
import codes.noa.arc.ui.model.item
import kotlinx.serialization.builtins.ListSerializer
import java.io.File

/** Screen data built from the fixture pages (a real Core's /pages/home and /pages/album), read in place. */
object Fixtures {
    fun load(name: String): List<Fragment> =
        ArcJson.decodeFromString(ListSerializer(Fragment.serializer()), File(System.getProperty("arc.fixtures"), name).readText())

    val homePage by lazy { PageData(load("page-home.json")) }
    val albumPage by lazy { PageData(load("page-album.json")) }

    val album: AlbumData by lazy { AlbumMapper.map(albumPage, "47:9:903422")!! }

    val home: HomeData by lazy {
        val p = homePage
        val played = p.albums.values.filter { it.source == "Local" }.take(8).map { it.card(overline = "Album") }
            .ifEmpty { p.albums.values.take(8).map { it.card(overline = "Album") } }
        HomeMapper.map(p, recentActivity, HomeSection.ListenLater(listenLater))
    }
    /** Home as a new user sees Listen Later: empty, "You're all caught up". */
    val homeNothingLater: HomeData by lazy { HomeMapper.map(homePage, recentActivity, HomeSection.ListenLater(emptyList())) }

    /** Recent Activity as [codes.noa.arc.data.ArcRepository.recentActivity] builds it: Home tiles and the MORE page's rows. */
    val recentActivity by lazy {
        val p = homePage
        val albums = p.albums.values.filter { it.source == "Local" }.ifEmpty { p.albums.values }.map { it.card(overline = "Album") }
        val t = p.tracks.values.first(); val a = p.artists.values.first()
        val trackAlbum = albums[0].copy(id = t.album?.albumId ?: albums[0].id, title = t.album?.title ?: albums[0].title, image = t.album?.imageUri ?: albums[0].image)
        val artist = AlbumCard(a.artistId, a.displayName, "Artist", a.photoUri ?: a.avatarUri, "Artist", kind = "artist")
        val rows = listOf(albums[0], trackAlbum, albums[1], artist) + albums.drop(2).take(5)
        val tiles = listOf(albums[0].copy(overline = null), AlbumCard(t.trackId, t.title ?: "", listOfNotNull(t.album?.albumArtist, t.album?.title).joinToString(" · "),
            t.album?.imageUri, "Track", kind = "track"), albums[1].copy(overline = null), artist) + albums.drop(2).take(5).map { it.copy(overline = null) }
        val cont = ContinueCard(ContinueSession(zoneId = "a1b2c3d4", zoneName = "Living Room", trackIds = List(12) { "t$it" }, index = 11), 1, "Living Room",
            album.tracks.firstOrNull()?.artists?.firstOrNull() ?: "")
        val added = p.albums.values.drop(8).take(8).mapIndexed { i, x -> x.card(overline = when (i) { 0 -> "Added today"; 1 -> "Added yesterday"; else -> "Added ${i * 9} days ago" }) }
        HomeSection.RecentActivity(tiles, added, cont, rows, added)
    }

    /** Listen Later items: albums, a track and an artist, as /sync and /metadata give them. */
    val listenLater: List<AlbumCard> by lazy {
        val p = homePage
        val t = p.tracks.values.drop(3).first(); val a = p.artists.values.drop(5).first()
        p.albums.values.drop(30).take(4).map { it.card(overline = "Album") } +
            AlbumCard(t.trackId, t.title ?: "", t.performers.joinToString(", "), t.album?.imageUri, "Track", kind = "track") +
            AlbumCard(a.artistId, a.displayName, "Artist", a.photoUri ?: a.avatarUri, "Artist", kind = "artist") +
            p.albums.values.drop(40).take(6).map { it.card(overline = "Album") }
    }

    /** The captured composition page, with performances and albums as /browse/composition gives them (stand-in tracks from Home). */
    val composition: CompositionData by lazy {
        val base = PageMappers.composition(PageData(load("page-composition.json")), "174:9:236496")!!
        val t = homePage.tracks.values.toList()
        val n = t.size
        val perfs = listOf(t.take(3), t.drop(n / 3).take(3), t.drop(2 * n / 3).take(4)).filter { it.isNotEmpty() }.mapIndexed { i, g ->
            val items = g.map { it.item(subtitleWithAlbum = true) }
            codes.noa.arc.ui.model.Performance(items, listOf("Mock Philharmonic", "Second Orchestra", "Chamber Ensemble")[i] + ", " + (g.first().performers.firstOrNull() ?: ""),
                g.first().album?.title, g.first().album?.imageUri)
        }
        base.copy(performances = perfs, albums = homePage.albums.values.drop(12).take(4).map { it.card() })
    }

    /** Favorites the screenshots show: the album, its first track and one artist. */
    val marks: codes.noa.arc.ui.Marks by lazy {
        codes.noa.arc.ui.Marks(favorites = setOf("album" to album.album.id, "track" to album.tracks.first().id, "artist" to artist.artist.id))
    }

    /** Synced lyrics for the playing track (made-up lines), the current one at 1:11. */
    val lyrics: codes.noa.arc.ui.model.LyricsData by lazy {
        val words = listOf("Streetlights hum a quiet tune", "I count the windows, one by one", "The night bus sways, the city sleeps", "And every stop is somewhere new",
            "", "Hold the moment, let it ring", "A melody I almost knew", "Turn the corner, find the light", "And sing it back to you")
        val lines = (0 until 36).map { i -> codes.noa.arc.proto.Lrc.Line(8_000L + i * 6_000L, words[i % words.size]) }
        codes.noa.arc.ui.model.LyricsData(null, lines, "Mock Writer", "Mock Lyrics")
    }
    val playlistRows by lazy {
        val covers = homePage.albums.values.mapNotNull { it.imageUri }
        listOf("Songs for walking" to 14, "夜の作業用" to 11, "Late night" to 2, "Sunday morning" to 23).mapIndexed { i, (n, c) ->
            codes.noa.arc.ui.screens.PickRow("40:1:p$i", n, "$c tracks", covers.getOrNull(i * 3)) }
    }
    val tagRows by lazy {
        val covers = homePage.albums.values.mapNotNull { it.imageUri }
        listOf("Rainy days" to 6, "Workout" to 18, "Vocaloid" to 41).mapIndexed { i, (n, c) -> codes.noa.arc.ui.screens.PickRow("53:1:t$i", n, "$c items", covers.getOrNull(20 + i)) }
    }
    /** The Compositions browser from a real Core's page: Classical only on (6 of 2991), rows as /metadata draws them (filter keys stand in: title, composer). */
    val compositionBrowser: BrowserUi by lazy {
        val page = BrowserPage.from("composition", PageData(load("page-compositionbrowser.json")))
        val objs = PageData(load("page-composition-objects.json")).compositions
        val rows = page.filterKeys.mapValues { (id, k) -> objs[id]?.let { w -> BrowserRow(id, w.title ?: "", listOfNotNull(w.year, w.composers.firstOrNull()?.displayName).joinToString(" · "), w.imageUri, "composition") }
            ?: BrowserRow(id, k.getOrNull(0) ?: id, listOfNotNull(YEARS.entries.firstOrNull { (k.getOrNull(0) ?: "").startsWith(it.key) }?.value,
                k.getOrNull(1)?.substringBefore('|')).joinToString(" · "), null, "composition") }
        BrowserUi("Compositions", "composition", page, BrowserPrefs.of("composition", emptyMap()), rows)
    }
    /** Years of the six classical compositions on a real Core (comp_list), by title, for rows /metadata would draw. */
    private val YEARS = mapOf("Hollow Compass" to "1742", "Northern Engine" to "1700", "Little Satellite" to "1889", "Velvet Garden" to "1888", "Amber Balcony" to "1897", "Amber Lighthouse" to "1941")
    val composerBrowser: BrowserUi by lazy {
        val people = homePage.artists.values.filter { it.artistId.startsWith("122:") }.ifEmpty { homePage.artists.values.toList() }.sortedBy { it.displayName.lowercase() }
        val ids = people.map { it.artistId }
        val rows = people.associate { it.artistId to BrowserRow(it.artistId, it.displayName, "", it.photoUri ?: it.avatarUri, "composer") }
        BrowserUi("Composers", "composer", BrowserPage("composer", mapOf("name" to ids, "most_played" to ids.reversed()), classical = ids.filterIndexed { i, _ -> i % 3 == 0 }.toSet()),
            BrowserPrefs.of("composer", emptyMap()), rows)
    }
    val folderRoot: FolderRootData by lazy { PageMappers.folderRoot(PageData(load("page-folderbrowser.json"))) }
    val folderTop: FolderData by lazy {
        val loc = folderRoot.roots.first().location
        PageMappers.folder(PageData(load("page-folderdetails-root.json")), loc)
    }
    /** A leaf folder: the captured page, with home-page tracks standing in for its six tracks (the capture has no track objects). */
    val folderLeaf: FolderData by lazy {
        val leaf = load("page-folderdetails-leaf.json")
        val ids = leaf.first { it.type == "page.folderdetails.tracks.sorted.name" }.value!!.jsonObject["primarySort"]!!.jsonArray.map { it.jsonPrimitive.content }
        val stand = homePage.tracks.values.drop(10).take(ids.size).zip(ids).map { (t, id) ->
            Fragment("object.track", id, ArcJson.encodeToJsonElement(TrackLite.serializer(), t.copy(trackId = id)))
        }
        PageMappers.folder(PageData(stand + leaf), FolderLocation("x", "Nora Dorn/青い駅 5224"))
    }

    val artist: ArtistData by lazy {
        val p = homePage
        // The home page has no artist page; take the artist with the most albums in its object map.
        val byArtist = p.albums.values.groupBy { it.mainArtistsIds.firstOrNull() }.filterKeys { it != null && p.artists.containsKey(it) }
        val (id, albums) = byArtist.maxBy { it.value.size }
        val a = p.artists[id]!!
        val tracks = p.tracks.values.filter { t -> t.credits.any { it.artist?.artistId == id } }.ifEmpty { p.tracks.values.take(6) }.map { it.item(subtitleWithAlbum = true) }
        val similar = p.artists.values.filter { it.artistId != id }.take(8).map { it.card() }
        ArtistData(a.card(), a.nativeName?.takeIf { it != a.name }, tracks, albums.map { it.card().copy(subtitle = it.card().date ?: "") },
            listOf("Recommended albums" to p.albums.values.drop(20).take(8).map { it.card() }), similar, null)
    }

    private val playlists by lazy {
        val p = homePage
        (p.payload("page.home.roon_editorial_playlists", PlaylistsPayload.serializer())?.playlists ?: emptyList()) +
            (p.payload("page.home.tidal_playlists", PlaylistsPayload.serializer())?.playlists ?: emptyList())
    }

    val playlist: PlaylistData by lazy {
        val tracks = homePage.tracks.values.take(14).map { it.item(subtitleWithAlbum = true) }
        PlaylistData(PageMappers.playlistCard(playlists.first(), tracks.size, tracks.sumOf { it.lengthSec ?: 0.0 }), tracks, null)
    }

    val albumBrowser: BrowserUi by lazy {
        val albums = homePage.albums.values.sortedBy { (it.albumArtist ?: "").lowercase() }
        val rows = albums.associate { a -> val c = a.card(); a.albumId to BrowserRow(a.albumId, c.title, c.subtitle, c.image, "album", card = c) }
        val ids = albums.map { it.albumId }
        BrowserUi("Albums", "album", BrowserPage("album", mapOf("album_artist" to ids, "album_title" to albums.sortedBy { it.title }.map { it.albumId }), downloadable = ids.toSet()),
            BrowserPrefs.of("album", emptyMap()), rows, focusCount = 2)
    }
    /** Artists: about one in three without a photo, drawn as initials like ARC (lib_Artists). */
    val artistBrowser: BrowserUi by lazy {
        val people = homePage.artists.values.sortedBy { it.displayName.lowercase() }
        val rows = people.mapIndexed { i, a -> a.artistId to BrowserRow(a.artistId, a.displayName, "", if (i % 3 == 0) null else a.photoUri ?: a.avatarUri, "artist") }.toMap()
        BrowserUi("Artists", "artist", BrowserPage("artist", mapOf("name" to people.map { it.artistId })), BrowserPrefs.of("artist", emptyMap()), rows)
    }
    val trackBrowser: BrowserUi by lazy {
        val tracks = homePage.tracks.values.sortedBy { (it.album?.albumArtist ?: "").lowercase() }
        val rows = tracks.associate { t -> val i = t.item(subtitleWithAlbum = true); t.trackId to BrowserRow(t.trackId, i.title, i.subtitle, i.image, "track", track = i) }
        BrowserUi("Tracks", "track", BrowserPage("track", mapOf("album_artist" to tracks.map { it.trackId })), BrowserPrefs.of("track", emptyMap()), rows)
    }
    /** Playlists from /sync: the TIDAL folder and a folder of one's own as tiles, then the playlists at the top level (lib_Playlists). */
    val playlistBrowser: BrowserUi by lazy {
        val pls = playlists.map { it.copy(modificationTime = kotlinx.serialization.json.JsonPrimitive("2026-12-0${(it.playlistId.hashCode() and 7) + 1}T10:00:00Z")) }
        val rows = pls.associate { pl -> val c = PageMappers.playlistCard(pl); pl.playlistId to BrowserRow(pl.playlistId, c.name, c.subtitle, pl.image, "playlist", images = pl.imageUris.take(4)) }
        BrowserUi("Playlists", "playlists", BrowserPage("playlists", codes.noa.arc.ui.model.playlistSorts(pls), rows = rows,
            folders = listOf(BrowserRow("10:1:tidal", "TIDAL", "", null, "folder", source = "tidal"), BrowserRow("10:1:road", "Road trips", "", null, "folder", source = "custom"))),
            BrowserPrefs.of("playlists", emptyMap()))
    }

    val searchEmpty: SearchData by lazy {
        val a = homePage.artists.values.first()
        SearchData(recent = listOf(RecentSearch("5:2:s1", "Milo Alder"), RecentSearch("5:2:s2", a.displayName, "artist", a.artistId), RecentSearch("5:2:s3", "Remember")),
            services = listOf("tidal"))
    }
    val searchInstant: SearchData by lazy {
        val p = homePage
        SearchData(instant = p.artists.values.take(2).map { InstantRow("Artist", it.displayName, "artist", it.artistId, image = it.photoUri ?: it.avatarUri) } +
            p.albums.values.take(3).map { InstantRow("Album", it.title ?: "", "album", it.albumId, it.albumArtist ?: "", it.imageUri) } +
            p.tracks.values.take(3).map { InstantRow("Track", it.title ?: "", "track", it.trackId, it.performers.joinToString(", "), it.album?.imageUri) })
    }
    val searchFull: SearchData by lazy {
        val p = homePage
        SearchData(top = p.albums.values.first().card(overline = "Album"), artists = p.artists.values.take(8).map { it.card() },
            albums = p.albums.values.drop(3).take(8).map { it.card() }, tracks = p.tracks.values.take(5).map { it.item(subtitleWithAlbum = true) },
            composers = p.artists.values.drop(8).take(6).map { it.card() })
    }

    val nowPlaying: NowPlaying by lazy { NowPlaying(queue = album.tracks, index = 0, isPlaying = true, positionMs = 71_000, durationMs = ((album.tracks[0].lengthSec ?: 232.0) * 1000).toLong(), repeat = RepeatMode.Off, qualityLabel = "High Quality") }
    /** The album's last track playing, with Roon Radio's next track queued behind it. */
    val nowPlayingRadio: NowPlaying by lazy {
        val radio = homePage.tracks.values.drop(20).take(2).map { it.item(subtitleWithAlbum = true).copy(playedHow = "radio") }
        val q = album.tracks.takeLast(2) + radio
        NowPlaying(queue = q, index = 1, isPlaying = true, positionMs = 30_000, durationMs = 200_000, qualityLabel = "High Quality", radioActive = true)
    }

    private val core = DiscoveredCore("5f1d2c3b-4a59-4e6f-8a7b-9c0d1e2f3a4b", name = "Mock Core", displayVersion = "2.76 (build 1732) earlyaccess",
        clientData = ClientData(loadStatus = "ready"))
    fun conn(phase: Phase, download: Pair<Long, Long>? = null, failed: Boolean = false, error: String? = null) = ConnState(phase, download = download, downloadFailed = failed, error = error, email = "listener@example.invalid",
        signedIn = phase !in setOf(Phase.NeedsConstants, Phase.Welcome, Phase.Login), cores = listOf(core), coreName = core.name,
        profiles = listOf(Profile("p1", "Listener"), Profile("p2", "Guest")), profileName = "Listener", endpoint = "https://192.0.2.10:50000/mobile/1/api")
}
