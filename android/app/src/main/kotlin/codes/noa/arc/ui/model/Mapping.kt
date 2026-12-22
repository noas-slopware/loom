package codes.noa.arc.ui.model

import codes.noa.arc.proto.AlbumCredits
import codes.noa.arc.proto.AlbumLite
import codes.noa.arc.proto.AlbumInfo
import codes.noa.arc.proto.AlbumTracks
import codes.noa.arc.proto.AlbumsArtists
import codes.noa.arc.proto.AlbumsPayload
import codes.noa.arc.proto.ArtistWithTracks
import codes.noa.arc.proto.ArtistsPayload
import codes.noa.arc.proto.Collaborators
import codes.noa.arc.proto.DailyPicks
import codes.noa.arc.proto.Discs
import codes.noa.arc.proto.MixesPayload
import codes.noa.arc.proto.PageData
import codes.noa.arc.proto.PlaylistsPayload
import codes.noa.arc.proto.Review
import codes.noa.arc.proto.ReviewV2
import codes.noa.arc.proto.StationsPayload
import codes.noa.arc.proto.WhatYouveBeenListeningTo
import codes.noa.arc.proto.RecentListening

/**
 * Home sections. The Core streams fragments in completion order, which is not the order ARC shows them
 * (arc-ux.md, Home). So known fragments go in ARC's order, and fragments this client does not know are kept,
 * in arrival order, after them.
 */
object HomeMapper {
    private val ORDER = listOf(
        "page.home.daily_picks", "page.home.new_releases_for_you", "page.home.your_daily_mixes", "page.home.roon_editorial_playlists",
        "page.home.your_recent_artists", "page.home.performing_the_music_of", "page.home.collaborators",
        "page.home.tidal_playlists", "page.home.qobuz_playlists", "page.home.kkbox_playlists",
        "page.home.what_youve_been_listening_to", "page.home.genres_for_you", "page.home.recently_played_stations", "page.home.local_stations",
    )

    fun map(page: PageData, recent: HomeSection.RecentActivity? = null, listenLater: HomeSection.ListenLater? = HomeSection.ListenLater(emptyList())): HomeData {
        val out = ArrayList<HomeSection>()
        recent?.let { out += it }
        listenLater?.let { out += it }
        val types = page.sections.map { it.type }
        val ordered = ORDER.filter { it in types } + types.filter { it !in ORDER }
        for (t in ordered) out += section(page, t)
        return HomeData(out)
    }

    private fun albums(page: PageData, ids: List<String>) = ids.mapNotNull { page.albums[it]?.card() }

    private fun section(p: PageData, type: String): List<HomeSection> = when (type) {
        "page.home.daily_picks" -> {
            val dp = p.payload(type, DailyPicks.serializer()) ?: return emptyList()
            val res = ArrayList<HomeSection>()
            dp.boxes.filter { it.seedAlbum != null }.take(1).forEachIndexed { i, b ->
                val seed = p.albums[b.seedAlbum!!.albumId]
                val list = albums(p, b.albums.map { it.albumId })
                if (seed != null && list.isNotEmpty()) res += HomeSection.BecauseYouPlayed(seed.title ?: "", seed.albumArtist ?: "", seed.imageUri, list, "byp$i")
            }
            val all = albums(p, dp.boxes.flatMap { it.albums.map { a -> a.albumId } }.distinct())
            if (all.isNotEmpty()) res += HomeSection.DailyPicks(dailyPicksDate(dp.generatedForDate), joinNamesSerial(all.map { it.subtitle }.distinct().take(3)), all)
            res
        }
        "page.home.new_releases_for_you" -> {
            val a = albums(p, p.payload(type, AlbumsPayload.serializer())?.albums?.map { it.albumId } ?: emptyList())
            if (a.isEmpty()) emptyList() else listOf(HomeSection.NewReleases(a.filter { it.type != "Single" && it.type != "EP" }, a.filter { it.type == "Single" || it.type == "EP" }))
        }
        "page.home.your_daily_mixes" -> {
            val m = p.payload(type, MixesPayload.serializer())?.mixes ?: emptyList()
            if (m.isEmpty()) emptyList() else listOf(HomeSection.DailyMixes(m.map { MixCard(it.mixId, it.title + " Mix", featuring(it.touchstones, 5), it.image) }))
        }
        "page.home.roon_editorial_playlists", "page.home.tidal_playlists", "page.home.qobuz_playlists", "page.home.kkbox_playlists" -> {
            val pl = p.payload(type, PlaylistsPayload.serializer())?.playlists ?: emptyList()
            val (title, action, svc) = when (type) {
                "page.home.roon_editorial_playlists" -> Triple("Playlists by Roon", "MORE", "Roon")
                "page.home.tidal_playlists" -> Triple("TIDAL Playlists", "BROWSE TIDAL", "TIDAL")
                "page.home.qobuz_playlists" -> Triple("Qobuz Playlists", "BROWSE QOBUZ", "Qobuz")
                else -> Triple("KKBOX Playlists", "BROWSE KKBOX", "KKBOX")
            }
            if (pl.isEmpty()) emptyList() else listOf(HomeSection.Playlists(title, action, pl.map { PlaylistCard(it.playlistId, it.name ?: "", "Playlist · ${it.curatedBy ?: svc}", it.image) }, type))
        }
        "page.home.your_recent_artists" -> {
            val a = p.payload(type, ArtistsPayload.serializer())?.artists?.mapNotNull { p.artists[it.artistId]?.card() } ?: emptyList()
            if (a.isEmpty()) emptyList() else listOf(HomeSection.Artists("Your recent artists", a, type))
        }
        "page.home.performing_the_music_of" -> {
            val v = p.payload(type, ArtistWithTracks.serializer()) ?: return emptyList()
            val artist = v.artist?.artistId?.let { p.artists[it] }
            val tracks = v.tracks.mapNotNull { p.tracks[it.trackId]?.item(subtitleWithAlbum = true) }
            if (tracks.isEmpty()) emptyList() else listOf(HomeSection.Feature("PERFORMING THE MUSIC OF", artist?.displayName ?: "", artist?.photoUri ?: artist?.avatarUri, tracks, type))
        }
        "page.home.collaborators" -> {
            val v = p.payload(type, Collaborators.serializer()) ?: return emptyList()
            val names = v.artists.mapNotNull { p.artists[it.artistId]?.displayName }
            val tracks = v.tracks.mapNotNull { p.tracks[it.trackId]?.item(subtitleWithAlbum = true) }
            val img = v.artists.firstNotNullOfOrNull { p.artists[it.artistId]?.let { a -> a.photoUri ?: a.avatarUri } }
            if (tracks.isEmpty()) emptyList() else listOf(HomeSection.Feature("COLLABORATORS", joinNames(names), img, tracks, type))
        }
        "page.home.what_youve_been_listening_to" -> {
            val v = p.payload(type, WhatYouveBeenListeningTo.serializer()) ?: return emptyList()
            val mins = p.payload("page.home.recent_listening", RecentListening.serializer())?.dailyMinutesPlayed ?: emptyList()
            val ar = v.topArtists.mapNotNull { p.artists[it.artistId]?.card() }
            val al = v.topAlbums.mapNotNull { p.albums[it.albumId]?.card() }
            if (ar.isEmpty() && al.isEmpty()) emptyList() else listOf(HomeSection.Listening(ar, al, mins))
        }
        "page.home.local_stations", "page.home.recently_played_stations" -> {
            val s = p.payload(type, StationsPayload.serializer())?.stations ?: emptyList()
            val title = if (type == "page.home.local_stations") "Local stations" else "Recently played stations"
            if (s.isEmpty()) emptyList() else listOf(HomeSection.Stations(title, s.map { StationCard(it.stationId, it.name ?: "", it.location ?: "", it.imageUri) }, type))
        }
        else -> emptyList() // recent_listening feeds Listening; genres_for_you (empty in practice) and unknown types render nothing
    }
}

object AlbumMapper {
    fun map(p: PageData, albumId: String): AlbumData? {
        val info = p.payload("page.album.info", AlbumInfo.serializer())
        val album = p.albums[info?.albumId ?: albumId] ?: return null
        val rows = p.payload("page.album.tracks", AlbumTracks.serializer())?.tracks ?: emptyList()
        val tracks = rows.filter { it.isTrackHidden != true }.mapNotNull { r -> p.tracks[r.trackId]?.item() }
        val discs = p.payload("page.album.discs", Discs.serializer())?.discs?.mapNotNull { d -> d.mediaNumber?.let { it to (d.title ?: "Disc $it") } }?.toMap() ?: emptyMap()
        val infoLines = buildList {
            formatRoonDate(album.releaseDate ?: album.originalReleaseDate)?.let { add("Release date" to it) }
            info?.labels?.takeIf { it.isNotEmpty() }?.let { add("Label" to it.joinToString(", ")) }
            info?.localizedGenres?.mapNotNull { it.localizedName ?: it.name }?.takeIf { it.isNotEmpty() }?.let { add("Genres" to it.joinToString(", ")) }
            info?.releaseCatalogNumber?.let { add("Catalog number" to it) }
            info?.releaseProductCode?.let { add("Product code" to it) }
            album.albumFormat?.let { formatLabel(it) }?.let { add("Format" to it) }
            formatRoonDate(info?.addedDate)?.let { add("Added" to it) }
        }
        val review = p.sections.filter { it.type.startsWith("page.album.reviewv2.") }.firstNotNullOfOrNull { f -> p.payload(f.type, ReviewV2.serializer())?.text }
            ?: p.payload("page.album.review", Review.serializer())?.text
        val credits = p.payload("page.album.credits", AlbumCredits.serializer())?.all?.mapNotNull { c ->
            val a = p.artists[c.artistId] ?: return@mapNotNull null
            CreditLine(a.displayName, (c.localizedRoles.mapNotNull { it.text }.ifEmpty { c.roles }).joinToString(", "), a.artistId)
        } ?: emptyList()
        fun cards(t: String) = p.payload(t, AlbumsArtists.serializer())?.albums?.mapNotNull { p.albums[it.albumId]?.card() } ?: emptyList()
        val more = listOf(
            "page.album.recommended_for_you" to "RECOMMENDED ALBUMS",
            "page.album.similar_albums" to "Similar albums",
            "page.album.recommended_new_releases" to "New releases",
            "page.album.more_from_collaborators" to "More from collaborators",
        ).mapNotNull { (t, title) ->
            val a = p.payload(t, AlbumsArtists.serializer())?.albums?.mapNotNull { p.albums[it.albumId]?.card() } ?: emptyList()
            if (a.isEmpty()) null else title to a
        }
        val total = tracks.sumOf { it.lengthSec ?: 0.0 }
        val stats = listOfNotNull(
            // ARC's shortDurationPhrase (abbreviated): whole minutes, rounded down; "54 min", "1hr 26min".
            if (total > 0) (total / 60).toInt().let { m -> if (m >= 60) "${m / 60}hr ${m % 60}min" else "$m min" } else null,
            albumTypeLabel(album),
            album.albumFormat?.let { formatLabel(it) },
            info?.addedDate?.let { formatRoonDate(it) }?.let { "Added $it" },
        )
        val genres = info?.localizedGenres?.mapNotNull { g -> g.name?.let { it to (g.localizedName ?: it) } } ?: emptyList()
        // "All tracks also performed by <artist>" (dl_album): someone on every track who is not an album artist.
        val main = album.mainArtists.map { it.displayName }.toSet() + setOfNotNull(album.albumArtist)
        val also = tracks.map { it.artists.toSet() }.reduceOrNull { a, b -> a intersect b }.orEmpty().filter { it !in main && tracks.size > 0 }
        // ARC (Quiet Window on a real Core): when every track is performed only by the album's artists and the "also
        // performed by" people, the rows carry no performer line [inf: from that album and Determination's rows].
        val covered = main + also
        val rowsTracks = if (also.isNotEmpty() && tracks.all { t -> t.artists.all { it in covered } }) tracks.map { it.copy(subtitle = "") } else tracks
        val similarRefs = p.payload("page.album.similar_artists", codes.noa.arc.proto.SimilarArtistsPayload.serializer())?.artists ?: emptyList()
        val creditedOn = p.payload("page.album.credits", AlbumCredits.serializer())?.creditedOn?.mapNotNull { c ->
            p.artists[c.artistId]?.let { a -> a.card() to (c.localizedRoles.mapNotNull { it.text }.firstOrNull() ?: c.roles.firstOrNull() ?: "") } } ?: emptyList()
        return AlbumData(album.card(), formatRoonDate(album.releaseDate ?: album.originalReleaseDate), rowsTracks, discs, infoLines, review, credits, more,
            stats, album.loudnessRange?.let { Math.round(it).toInt() }, genres, versions(p, albumId),
            discography = cards("page.album.selected_discography"), discographyInLibrary = cards("page.album.selected_discography_in_library"),
            alsoPerformedBy = also.takeIf { it.isNotEmpty() }?.let { joinNames(it) },
            artistWithLinks = info?.albumArtistWithLinks?.takeIf { it.isNotBlank() },
            alsoLinks = also.mapNotNull { n -> tracks.firstNotNullOfOrNull { t -> t.artistLine.firstOrNull { it.first == n }?.second }?.let { ArtistLink(it, n) } },
            similar = similarRefs.mapNotNull { p.artists[it.artistId]?.card() }, similarLike = similarRefs.associate { it.artistId to it.touchstones },
            creditedOn = creditedOn)
    }

    /** 20.2: "Album" for a main album [inf, as the survey shows], EP, Single, Soundtrack, Other; compilation/bootleg flags win. */
    fun albumTypeLabel(a: AlbumLite): String? = when {
        a.isCompilation == true -> "Compilation"
        a.isBootleg == true -> "Bootleg"
        else -> when (a.albumType) { "Main", null -> "Album"; "Single" -> "Single"; "ExtendedPlay" -> "EP"; "Soundtrack" -> "Soundtrack"; "Other" -> "Other"; else -> null }
    }

    /**
     * ARC's `audioFormatString`: the format ("FLAC", "ALAC", "Opus", ...), the sample rate ("48 kHz", "44.1 kHz"), the
     * bit depth for a lossless format ("24bit"), the channels unless stereo ("Mono", "5.1"), ", MQA <rate>", and for a
     * lossy format the bitrate as the Core gives it, in kbps ("320kbps"). The Core fills `lossyBitrate` for lossless
     * files too (the average, 1873 on a 48/24 FLAC), so the format decides. Mixed: "Mixed Track Formats".
     */
    fun formatLabel(f: codes.noa.arc.proto.AlbumFormat): String? {
        if (f.isMixed == true) return "Mixed Track Formats"
        val raw = f.format ?: return null
        val codec = FILE_FORMATS[raw.lowercase()] ?: raw
        val lossy = raw.lowercase() in LOSSY
        val parts = mutableListOf(codec)
        f.sampleRate?.let { parts += rateKhz(it) }
        f.bitsPerSample?.takeIf { !lossy && it != 1 }?.let { parts += "${it}bit" }
        f.channels?.takeIf { it != 2 }?.let { parts += CHANNELS[it] ?: "${it}ch" }
        var s = parts.joinToString(" ")
        f.mqaOriginalSampleRate?.let { s += ", MQA " + rateKhz(it) }
        if (lossy) f.lossyBitrate?.let { s += " ${it}kbps" }
        return s
    }
    private val FILE_FORMATS = mapOf("flac" to "FLAC", "aac" to "AAC", "alac" to "ALAC", "mp3" to "MP3", "wav" to "WAV", "ogg" to "OGG", "opus" to "Opus",
        "aiff" to "AIFF", "wma" to "WMA", "dsf" to "DSF", "dff" to "DFF", "tidal" to "Tidal", "qobuz" to "Qobuz", "unknown" to "Unknown")
    private val LOSSY = setOf("aac", "mp3", "ogg", "opus", "wma")
    private val CHANNELS = mapOf(1 to "Mono", 3 to "2.1", 4 to "4.0", 5 to "5.0", 6 to "5.1", 7 to "7.0", 8 to "7.1")
    private fun rateKhz(r: Int) = if (r % 1000 == 0) "${r / 1000} kHz" else "%.1f kHz".format(java.util.Locale.ROOT, r / 1000.0)

    private fun versions(p: PageData, current: String): List<VersionRow> {
        val v = p.sections.firstOrNull { it.type == "page.album.versions" }?.value as? kotlinx.serialization.json.JsonObject ?: return emptyList()
        fun rows(key: String, group: String) = (v[key] as? kotlinx.serialization.json.JsonArray).orEmpty().mapNotNull { e ->
            val o = e as? kotlinx.serialization.json.JsonObject ?: return@mapNotNull null
            fun str(k: String) = (o[k] as? kotlinx.serialization.json.JsonPrimitive)?.takeIf { it.isString }?.content
            val id = str("albumId") ?: return@mapNotNull null
            val a = p.albums[id]
            VersionRow(id, a?.title ?: "", a?.albumArtist ?: a?.mainArtists?.joinToString(", ") { it.displayName } ?: "", a?.imageUri, str("version") ?: a?.version,
                (o["formats"] as? kotlinx.serialization.json.JsonArray)?.joinToString(", ") { (it as kotlinx.serialization.json.JsonPrimitive).content } ?: "",
                (o["contentSources"] as? kotlinx.serialization.json.JsonArray)?.firstOrNull()?.let { (it as kotlinx.serialization.json.JsonPrimitive).content } ?: (a?.source ?: ""),
                group, (o["isPrimary"] as? kotlinx.serialization.json.JsonPrimitive)?.content == "true")
        }
        return rows("libraryGroupVersions", "library") + rows("libraryOtherVersions", "other") + rows("streamingVersions", "streaming")
    }
}
