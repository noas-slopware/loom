package codes.noa.arc.ui.model

import codes.noa.arc.proto.ArtistInfo
import codes.noa.arc.proto.ArtistsPayload
import codes.noa.arc.proto.InstantResults
import codes.noa.arc.proto.LibraryAlbums
import codes.noa.arc.proto.PageData
import codes.noa.arc.proto.Playlist
import codes.noa.arc.proto.PlaylistInfo
import codes.noa.arc.proto.PlaylistItems
import codes.noa.arc.proto.RecommendedAlbums
import codes.noa.arc.proto.Review
import codes.noa.arc.proto.SearchAlbums
import codes.noa.arc.proto.SearchArtists
import codes.noa.arc.proto.SearchComposers
import codes.noa.arc.proto.SearchTracks
import codes.noa.arc.proto.Services
import codes.noa.arc.proto.SortedList
import codes.noa.arc.proto.TopResult
import codes.noa.arc.proto.TracksPayload
import codes.noa.arc.proto.AlbumsArtists
import codes.noa.arc.proto.CompositionInfo
import codes.noa.arc.proto.CompositionPart
import codes.noa.arc.proto.CompositionParts
import codes.noa.arc.proto.FolderInfo
import codes.noa.arc.proto.FolderItem
import codes.noa.arc.proto.FolderList
import codes.noa.arc.proto.FolderLocation
import codes.noa.arc.proto.FormCompositions
import codes.noa.arc.proto.ReviewV2
import codes.noa.arc.proto.RootFolders
import codes.noa.arc.proto.TrackFileInfo
import codes.noa.arc.ui.components.formatTotal
import kotlinx.serialization.builtins.ListSerializer
import kotlinx.serialization.builtins.MapSerializer
import kotlinx.serialization.builtins.serializer

object PageMappers {
    /** Around the web: the types ARC shows (X, the globe; Facebook and Instagram [inf]). */
    val WEB_TYPES = setOf("Twitter", "Facebook", "Instagram", "OfficialWebsite", "Website")

    fun artist(p: PageData, id: String): ArtistData? {
        val a = p.artists[p.payload("page.artist.info", ArtistInfo.serializer())?.artistId ?: id] ?: p.artists[id] ?: return null
        val popular = (p.payload("page.artist.popular_tracks", TracksPayload.serializer()) ?: p.payload("page.artist.popular_tracks_in_library", TracksPayload.serializer()))
            ?.tracks?.mapNotNull { p.tracks[it.trackId]?.item(subtitleWithAlbum = true) } ?: emptyList()
        val libSorted = p.payload("page.artist.library_albums", LibraryAlbums.serializer())?.groups?.flatMap { gr -> gr.items.map { gr.type to it } }?.distinctBy { it.second.albumId }
            ?.mapNotNull { (type, g) -> p.albums[g.albumId]?.let { al -> LibAlbum(al.card(), g.sortKeys?.popularityValue ?: 0.0, g.sortKeys?.date ?: "", g.sortKeys?.albumTitle ?: (al.title ?: ""), type ?: "mainAlbums") } }
            ?.sortedByDescending { it.popularity } ?: emptyList()
        val lib = libSorted.map { it.card.copy(subtitle = it.card.date ?: "") }
        val rec = p.payload("page.artist.recommended_albums", RecommendedAlbums.serializer())
        fun ids(l: List<String>?) = l?.mapNotNull { p.albums[it]?.card() } ?: emptyList()
        val sections = listOf(
            "Recommended albums" to ids(rec?.recommendedAlbumIds),
            "Latest" to ids(rec?.latestAlbumIds),
            "Appears on" to ids(rec?.appearsOnAlbumIds),
            "NEW RELEASES FOR FANS OF ${a.displayName.uppercase()}" to (p.payload("page.artist.new_releases_for_fans_of", AlbumsArtists.serializer())?.albums?.mapNotNull { p.albums[it.albumId]?.card() } ?: emptyList()),
        ).filter { it.second.isNotEmpty() }
        val similarRefs = p.payload("page.artist.similar_artists", codes.noa.arc.proto.SimilarArtistsPayload.serializer())?.artists ?: emptyList()
        val similar = similarRefs.mapNotNull { p.artists[it.artistId]?.card() }
        // ARC draws only the reference types it has an icon for (InternetReferenceSection); a real Core's Mina page sends
        // Twitter, YouTube, SoundCloud, Discogs and OfficialWebsite and ARC shows X and the globe [inf: the rest of the list].
        val webRefs = p.payload("page.artist.around_the_web", codes.noa.arc.proto.WebRefs.serializer())?.refs
            ?.filter { it.url != null && it.type in WEB_TYPES } ?: emptyList()
        val bio = p.sections.filter { it.type.startsWith("page.artist.biography") }.firstNotNullOfOrNull { p.payload(it.type, Review.serializer())?.text }
        fun people(t: String) = p.payload(t, ArtistsPayload.serializer())?.artists?.mapNotNull { p.artists[it.artistId]?.card() } ?: emptyList()
        fun compRow(id: String) = p.compositions[id]?.let { w -> BrowserRow(id, w.title ?: "", w.year ?: "", w.imageUri, "composition", source = w.source,
            artists = w.composers.map { ArtistLink(it.artistId, it.displayName) }) }
        val notable = p.payload("page.artist.notable_compositions", codes.noa.arc.proto.NotableCompositions.serializer())?.forms?.mapNotNull { f ->
            val rows = f.compositions.mapNotNull(::compRow)
            if (rows.isEmpty()) null else (f.localizedForm ?: f.form ?: "").uppercase() to rows
        } ?: emptyList()
        val libComps = p.payload("page.artist.library_compositions", codes.noa.arc.proto.LibraryCompositions.serializer())?.items?.map { it.compositionId } ?: emptyList()
        val similarComposers = people("page.artist.similar_composers")
        val composer = rec?.isComposer == true || notable.isNotEmpty() || libComps.isNotEmpty() || similarComposers.isNotEmpty()
        val (last, first) = a.lastFirstName?.split(", ", limit = 2)?.takeIf { it.size == 2 }?.let { it[0] to it[1] } ?: (null to null)
        val inLib = p.payload("page.artist.popular_tracks_in_library", TracksPayload.serializer())?.tracks?.mapNotNull { p.tracks[it.trackId]?.item(subtitleWithAlbum = true) } ?: emptyList()
        return ArtistData(a.card(), a.nativeName?.takeIf { it != a.name }, popular, lib, sections, similar, bio, isComposer = composer,
            libraryCompositions = libComps.mapNotNull(::compRow), notable = notable, similarComposers = similarComposers,
            topConductors = people("page.artist.top_conductors_of"), topPerformers = people("page.artist.top_performers"),
            firstName = first, lastName = last, popularInLibrary = inLib, libraryCompositionIds = libComps,
            libraryAlbumsSorted = libSorted, similarLike = similarRefs.associate { it.artistId to it.touchstones },
            webRefs = webRefs, memberOf = people("page.artist.member_of"))
    }

    fun playlist(p: PageData): PlaylistData? {
        val info = p.payload("page.playlist.info", PlaylistInfo.serializer()) ?: return null
        val pl = info.playlist ?: return null
        val shown = p.payload("page.playlist.items", PlaylistItems.serializer())?.items?.mapIndexedNotNull { i, it -> p.tracks[it.trackId]?.item(subtitleWithAlbum = true)?.let { t -> t to i } } ?: emptyList()
        val tracks = shown.map { it.first }
        return PlaylistData(playlistCard(pl, tracks.size, tracks.sumOf { it.lengthSec ?: 0.0 }), tracks, info.description, shown.map { it.second })
    }

    fun playlistCard(pl: Playlist, count: Int? = null, secs: Double? = null): PlaylistCard {
        val n = count ?: pl.itemCount ?: 0
        val len = secs ?: pl.lengthSeconds ?: 0.0
        return PlaylistCard(pl.playlistId, pl.name ?: "", "${codes.noa.arc.ui.components.tracksCount(n)} · ${codes.noa.arc.ui.components.longDuration(len)}", pl.image)
    }

    fun instant(p: PageData): SearchData {
        val items = p.payload("page.instantsearch.results", InstantResults.serializer())?.items ?: emptyList()
        val rows = items.mapNotNull { i ->
            val ar = i.artist; val al = i.album; val tr = i.track; val co = i.composition; val ge = i.genre; val pl = i.playlist
            when {
                ar != null -> (ar.artistId ?: ar.id)?.let { id -> p.artists[id]?.let { InstantRow("Artist", it.displayName, "artist", id, image = it.photoUri ?: it.avatarUri) } }
                al != null -> (al.albumId ?: al.id)?.let { id -> p.albums[id]?.let { InstantRow("Album", it.title ?: "", "album", id, it.albumArtist ?: "", it.imageUri) } }
                tr != null -> (tr.trackId ?: tr.id)?.let { id -> p.tracks[id]?.let { InstantRow("Track", it.title ?: "", "track", id, it.performers.joinToString(", "), it.album?.imageUri) } }
                co != null -> (co.compositionId ?: co.id)?.let { id -> p.compositions[id]?.let { InstantRow("Composition", it.title ?: "", "composition", id, it.composers.joinToString(", ") { c -> c.displayName }, it.imageUri) } }
                ge != null -> InstantRow("Genre", ge.localizedName ?: ge.name ?: "")
                pl != null -> InstantRow("Playlist", pl.name ?: "", "playlist", pl.playlistId, image = pl.image)
                else -> null
            }
        }
        return SearchData(instant = rows)
    }

    fun search(p: PageData): SearchData {
        val top = p.payload("page.search.top_result", TopResult.serializer())
        val topAlbum = (top?.libraryAlbum ?: top?.album)?.let { p.albums[it.albumId]?.card(overline = "Album") }
            ?: (top?.libraryArtist ?: top?.artist)?.let { p.artists[it.artistId]?.let { a -> AlbumCard(a.artistId, a.displayName, "Artist", a.photoUri ?: a.avatarUri, "Artist") } }
        // ARC lists each section in the Core's own order, the main list (library items are in it already, ranked); the
        // library list only when the main one is empty. A real Core, "Mina": Artists Mina, Mina, Mina; Tracks "To you on
        // the other side ...", "MINA'S EVENING SHOW!!"; Composers Hugo Birch first.
        fun <T> pick(main: List<T>, lib: List<T>) = main.ifEmpty { lib }
        val albums = p.payload("page.search.albums", SearchAlbums.serializer())?.let { pick(it.albums, it.libraryAlbums) }?.distinctBy { it.albumId }?.mapNotNull { p.albums[it.albumId]?.card() } ?: emptyList()
        val artists = p.payload("page.search.artists", SearchArtists.serializer())?.let { pick(it.artists, it.libraryArtists) }?.distinctBy { it.artistId }?.mapNotNull { p.artists[it.artistId]?.card() } ?: emptyList()
        val tracks = p.payload("page.search.tracks", SearchTracks.serializer())?.let { pick(it.tracks, it.libraryTracks) }?.distinctBy { it.trackId }?.mapNotNull { p.tracks[it.trackId]?.item(subtitleWithAlbum = true) } ?: emptyList()
        val composers = p.payload("page.search.composers", SearchComposers.serializer())?.let { pick(it.artists, it.libraryArtists) }?.distinctBy { it.artistId }?.mapNotNull { p.artists[it.artistId]?.card() } ?: emptyList()
        val compositions = p.payload("page.search.compositions", codes.noa.arc.proto.SearchCompositions.serializer())?.let { pick(it.compositions, it.libraryCompositions) }
            ?.distinctBy { it.compositionId }?.mapNotNull { r -> p.compositions[r.compositionId]?.let { w -> BrowserRow(w.compositionId, w.title ?: "", w.composers.joinToString(", ") { it.displayName }, w.imageUri, "composition",
                source = w.source, artists = w.composers.map { ArtistLink(it.artistId, it.displayName) }) } } ?: emptyList()
        val genres = p.payload("page.search.genres", codes.noa.arc.proto.SearchGenres.serializer())?.genres?.mapNotNull { it.localizedName ?: it.name } ?: emptyList()
        return SearchData(top = topAlbum, artists = artists, albums = albums, tracks = tracks, composers = composers, compositions = compositions, genres = genres)
    }

    fun landing(p: PageData): SearchData = SearchData(services = p.payload("page.searchlanding.services", Services.serializer())?.services ?: emptyList())

    /** The folder page's sort names (arc-l10n-en.tsv); the library browsers use [BrowserSorts]. */
    fun sortLabel(kind: String, key: String): String = when (key) {
        "album_artist" -> "Artist"; "album_title", "track_title" -> "Title"; "date_added" -> "Date added"
        "date" -> if (kind == "composition") "Composition date" else "Release date"
        "most_played" -> "Most played"; "most_played_ascending" -> "Least played"; "name" -> "Name"
        "composer_name" -> "Composer name"; "composition_title" -> "Composition title"; "composition_count" -> "Composition count"
        "album_count" -> "Album count"; "length" -> "Length"; "album" -> "Album"; "format" -> "Format"; "release_date" -> "Release date"
        "date_modified" -> "Date modified"; "size" -> "Size"; "last_played" -> "Last played"
        else -> key
    }

    fun composition(p: PageData, id: String): CompositionData? {
        val w = p.compositions[id] ?: return null
        val info = p.payload("page.composition.info", CompositionInfo.serializer())
        val composers = w.composers.map { c -> p.artists[c.artistId]?.card() ?: c.card() }
        val meta = buildList {
            info?.form?.let { add("Form" to it) }
            info?.period?.let { add("Period" to it) }
            val y0 = info?.compositionStartDate?.take(4)?.takeIf { it != "0000" }; val y1 = info?.compositionEndDate?.take(4)?.takeIf { it != "0000" }
            if (y0 != null) add("Composed" to (if (y1 != null && y1 != y0) "$y0-$y1" else y0))
            info?.lengthSeconds?.takeIf { it > 0 }?.let { add("Length" to formatTotal(it)) }
        }
        val desc = p.sections.filter { it.type.startsWith("page.composition.descriptionv2.") }.firstNotNullOfOrNull { f -> p.payload(f.type, ReviewV2.serializer())?.text }
            ?: p.payload("page.composition.description", Review.serializer())?.text
        fun flat(ps: List<CompositionPart>, depth: Int = 0): List<String> = ps.flatMap { listOf("  ".repeat(depth) + (it.title ?: "")) + flat(it.parts, depth + 1) }
        val parts = flat(p.payload("page.composition.parts", CompositionParts.serializer())?.parts ?: emptyList())
        val performers = listOf("page.composition.top_performers" to "Top performers", "page.composition.top_conductors" to "Top conductors",
            "page.composition.top_ensembles" to "Top ensembles").mapNotNull { (t, title) ->
            val a = p.payload(t, ArtistsPayload.serializer())?.artists?.mapNotNull { p.artists[it.artistId]?.card() } ?: emptyList()
            if (a.isEmpty()) null else title to a
        }
        val form = p.payload("page.composition.popular_form_by_composer", FormCompositions.serializer())
        val more = form?.compositions?.filter { it.compositionId != id }?.mapNotNull { r -> p.compositions[r.compositionId]?.let { c ->
            BrowserRow(c.compositionId, c.title ?: "", c.composers.joinToString(", ") { it.displayName }, c.imageUri) } } ?: emptyList()
        val moreTitle = if (more.isEmpty()) null else "Popular ${form?.form ?: "works"} by ${composers.firstOrNull()?.name ?: ""}".trim()
        // Hero lines (comp_page): the year, "Modern, 9 minutes": period and `page.composition.info.lengthSeconds` in whole
        // minutes, cut down ([app] DurationDisplayFormatter.shortDurationPhrase divides with sdiv: 9:40 is "9 minutes").
        val minutes = info?.lengthSeconds?.takeIf { it > 0 }?.let { (it / 60).toInt() }
        val periodLength = listOfNotNull(info?.period, minutes?.let { if (it == 0) "less than a minute" else "$it minute${if (it == 1) "" else "s"}" }).joinToString(", ").ifEmpty { null }
        return CompositionData(id, w.title ?: "", composers, w.imageUri, meta, desc, parts, performers, moreTitle, more, source = w.source,
            // "N RECORDINGS" is the composition object's own performanceCount ([app] composition_attribution_tile selects
            // Composition.performanceCount), not the recordings list's filterInfo (every recording, streaming ones too).
            year = w.year ?: info?.compositionStartDate?.take(4)?.takeIf { it != "0000" }, recordings = w.performanceCount ?: 0, periodLength = periodLength)
    }

    fun folderRoot(p: PageData): FolderRootData {
        val fav = p.payload("page.folderbrowser.favorites", FolderList.serializer())?.folders?.mapNotNull { it.row() } ?: emptyList()
        val roots = p.payload("page.folderbrowser.root_folders", RootFolders.serializer())?.folders?.map { r ->
            FolderRow(FolderLocation(r.locationId, r.relativePath), r.name ?: r.pathComponents.lastOrNull() ?: "", r.pathComponents.joinToString("").trim())
        } ?: emptyList()
        return FolderRootData(fav, roots)
    }

    private fun FolderItem.row(): FolderRow? = contentLocation?.let { FolderRow(it, pathName ?: it.relativePath.substringAfterLast('/'), folderSubtitle(trackCount, fileSizeBytes)) }

    fun folderSubtitle(tracks: Int?, bytes: Long?): String = listOfNotNull(tracks?.let { "$it track${if (it == 1) "" else "s"}" }, bytes?.let { formatBytes(it) }).joinToString(" · ")

    fun formatBytes(b: Long): String = when {
        b >= 1L shl 30 -> "%.1f GB".format(b / (1L shl 30).toDouble())
        b >= 1L shl 20 -> "%.1f MB".format(b / (1L shl 20).toDouble())
        else -> "${(b / 1024).coerceAtLeast(1)} KB"
    }

    fun folder(p: PageData, loc: FolderLocation): FolderData {
        val cur = p.payload("page.folderdetails.info", FolderInfo.serializer())?.currentFolder
        val folders = (p.payload("page.folderdetails.folders", FolderList.serializer())?.folders ?: emptyList()).mapNotNull { it.row() }
        val prefix = "page.folderdetails.tracks.sorted."
        val sorts = LinkedHashMap<String, List<TrackItem>>()
        for (f in p.sections.filter { it.type.startsWith(prefix) }) {
            val ids = p.payload(f.type, SortedList.serializer())?.let { it.primarySort + it.fallbackSort } ?: continue
            sorts[f.type.removePrefix(prefix)] = ids.mapNotNull { p.tracks[it]?.item(subtitleWithAlbum = true) }
        }
        val extra = p.payload("page.folderdetails.tracksExtraInfo", MapSerializer(String.serializer(), TrackFileInfo.serializer())) ?: emptyMap()
        val info = extra.mapValues { (_, x) -> listOfNotNull(x.format, x.sampleRate?.let { "%.1f kHz".format(it / 1000.0) }, x.bitDepth?.let { "$it bit" }).joinToString(" ") }
        return FolderData(cur?.contentLocation ?: loc, cur?.pathName ?: loc.relativePath.substringAfterLast('/'), folderSubtitle(cur?.trackCount, cur?.fileSizeBytes), folders, sorts, info)
    }

}
