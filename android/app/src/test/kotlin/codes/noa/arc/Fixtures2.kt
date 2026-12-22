package codes.noa.arc

import codes.noa.arc.data.DownloadsUi
import codes.noa.arc.data.StorageLine
import codes.noa.arc.player.muse.MusePlan
import codes.noa.arc.player.muse.MuseUi
import codes.noa.arc.player.muse.PathStage
import codes.noa.arc.proto.CrossfeedSettings
import codes.noa.arc.proto.DownloadItem
import codes.noa.arc.proto.DownloadsState
import codes.noa.arc.proto.DspPreset
import codes.noa.arc.proto.DspSettings
import codes.noa.arc.proto.EqBand
import codes.noa.arc.proto.EqualizerPreset
import codes.noa.arc.proto.HeadphoneEqSettings
import codes.noa.arc.proto.LevelingSettings
import codes.noa.arc.proto.MuseOutput
import codes.noa.arc.proto.OpraDatabase
import codes.noa.arc.proto.ParametricEqSettings
import codes.noa.arc.proto.TrackFile
import codes.noa.arc.ui.model.FocusInfoUi
import codes.noa.arc.ui.model.FocusRow
import codes.noa.arc.ui.model.FocusSection
import codes.noa.arc.ui.model.FocusState
import codes.noa.arc.ui.model.GenreData
import codes.noa.arc.ui.model.VersionRow
import codes.noa.arc.ui.screens.ListenLaterData

/** Round 2 fixtures: MUSE, downloads, versions, genre, focus, Listen Later (made up, like the rest of Fixtures). */
object Fixtures2 {
    val opra: OpraDatabase by lazy { OpraDatabase.parse("""
        {"type":"vendor","id":"mockaudio","data":{"name":"Mock Audio"}}
        {"type":"vendor","id":"sampleacoustics","data":{"name":"Sample Acoustics"}}
        {"type":"vendor","id":"testear","data":{"name":"TestEar"}}
        {"type":"vendor","id":"loom","data":{"name":"Loom Labs"}}
        {"type":"vendor","id":"yuru","data":{"name":"Yuru Audio"}}
        {"type":"vendor","id":"mockvendor","data":{"name":"Mock Audio"}}
        {"type":"product","id":"mockaudio-hp1","data":{"vendor_id":"mockaudio","name":"HP-1","type":"headphones","subtype":"over_the_ear"}}
        {"type":"eq","id":"mockaudio-hp1-a","data":{"product_id":"mockaudio-hp1","author":"Mock Lab","type":"parametric_eq","parameters":{"gain_db":-6.2,"bands":[
          {"type":"low_shelf","frequency":105,"gain_db":5.5,"q":0.71},{"type":"peak_dip","frequency":180,"gain_db":-2.4,"q":0.9},{"type":"peak_dip","frequency":3100,"gain_db":-3.0,"q":2.5},
          {"type":"peak_dip","frequency":5600,"gain_db":2.1,"q":4.0},{"type":"high_shelf","frequency":10000,"gain_db":-1.5,"q":0.71}]}}}
    """.trimIndent().lines().joinToString("") { it.trim() }.replace("}{", "}\n{")) }

    private val eq = ParametricEqSettings(true, -2.0, listOf(EqBand("low_shelf", true, 100, 3.5, 0.7), EqBand("peak_dip", true, 250, -2.0, 1.2),
        EqBand("peak_dip", true, 1000, 0.0, 1.0), EqBand("peak_dip", true, 3500, 2.5, 2.0), EqBand("high_shelf", true, 8000, -1.5, 0.7)))
    val settings = DspSettings(peq = eq, crossfeed = CrossfeedSettings(true, 6.0, 700.0), leveling = LevelingSettings(true, "auto", -5.0, -14.0)).withDefaults()
    val hpSettings = settings.copy(hpeq = HeadphoneEqSettings(true, "https://opra.invalid/", opra.vendor("mockaudio")!!.raw, opra.products.first().raw, opra.eqs.first().raw))
    private fun preset(id: String, name: String, icon: String, order: Int, s: DspSettings = DspSettings.DEFAULT) =
        DspPreset(id, name, icon, "2026-12-01T10:00:00.000000Z", 1, null, s, null, order)
    val presets = listOf(preset("p1", "CarPlay", "car1", 0), preset("p2", "Studio headphones", "headphones", 1, settings), preset("p3", "AirPods Pro", "earbuds", 2),
        preset("p4", "Topping D10s", "usbDAC", 3), preset("p5", "Living room", "speaker", 4))
    val plan = MusePlan(null, 0, listOf(PathStage("upgrade_bit_depth", "Bit depth conversion", "24bit to 64bit Float", "lossless"),
        PathStage("headroom_management", "Headroom adjustment", "-3.5dB", "high"), PathStage("volume_leveling", "Volume leveling", "-8.9dB", "high"),
        PathStage("crossfeed", "Crossfeed", "700 Hz, 6.0 dB", "enhanced"), PathStage("parametric_eq", "Equalizer", "5 bands", "enhanced"),
        PathStage("dither", "Bit depth conversion", "64bit Float to 24bit", "lossless")))
    val muse = MuseUi(MuseOutput("bt:AirPods", "Mina's AirPods Pro", "bluetooth"), presets[1], presets, listOf(EqualizerPreset("e1", "Warm", null, 1, eq)), plan)
    val museHp = muse.copy(preset = presets[1].copy(dspSettings = hpSettings))

    private fun item(i: Int, status: String, context: String, size: Long) = Fixtures.home.let {
        val a = Fixtures.album.album
        DownloadItem("album", "${a.id}$i", "2026-12-1${i}T10:00:00Z", listOf("t$i-1", "t$i-2", "t$i-3"), status, "lossyHigh", context,
            if (status == "completed") "2026-12-1${i}T11:00:00Z" else null, listOf("Glass Parade", "Re:Kessoku", "Shine Brighter", "Morning Sun", "Late Night Bus", "Glass Ocean")[i % 6],
            listOf("glass parade", "Mock Artist", "Loom Ensemble")[i % 3], Fixtures.albumBrowser.ids.getOrNull(i)?.let { Fixtures.albumBrowser.rows[it] }?.image, size)
    }
    /** `track_format` of a downloaded file (16.1 meta): an Opus 256 kbps download and a FLAC 44.1/16 one. */
    private val opusMeta = kotlinx.serialization.json.buildJsonObject { put("track_format", kotlinx.serialization.json.buildJsonObject {
        put("format", kotlinx.serialization.json.JsonPrimitive("Opus")); put("sample_rate", kotlinx.serialization.json.JsonPrimitive(48000)); put("bit_rate", kotlinx.serialization.json.JsonPrimitive(256000)) }) }
    private val flacMeta = kotlinx.serialization.json.buildJsonObject { put("track_format", kotlinx.serialization.json.buildJsonObject {
        put("format", kotlinx.serialization.json.JsonPrimitive("Flac")); put("sample_rate", kotlinx.serialization.json.JsonPrimitive(44100)); put("bit_rate", kotlinx.serialization.json.JsonPrimitive(0))
        put("bits_per_sample", kotlinx.serialization.json.JsonPrimitive(16)) }) }
    val downloads = DownloadsUi(DownloadsState(listOf(item(0, "completed", "manual", 412_734_211),
        // Download quality changed to Original Format: converting, 1 of 3 tracks fetched again (16.6 waitingToConvert).
        item(1, "completed", "manual", 96_000_000).copy(quality = "original", converting = true), item(2, "completed", "smart", 255_000_000),
        item(3, "inProgress", "manual", 0), item(4, "pending", "smart", 0), item(5, "failed", "manual", 0)),
        mapOf("t0-1" to TrackFile("t0-1", status = "completed", meta = opusMeta), "t2-1" to TrackFile("t2-1", status = "completed", meta = flacMeta),
            "t3-1" to TrackFile("t3-1", status = "completed"), "t3-2" to TrackFile("t3-2", status = "inProgress"),
            "t1-1" to TrackFile("t1-1", status = "completed", requestedQuality = "original"), "t1-2" to TrackFile("t1-2", status = "completed", requestedQuality = "lossyHigh", estimatedBytes = 40_000_000),
            "t1-3" to TrackFile("t1-3", status = "completed", requestedQuality = "lossyHigh"))), "active", progress = mapOf("t1-2" to 14_000_000L))
    val storage = StorageLine(256_000_000_000, 41_000_000_000, 763_000_000)
    val bytesPerSecond = mapOf("original" to 110_000.0, "cd" to 97_500.0, "lossyHigh" to 32_000.0, "lossy" to 12_000.0)

    val albumWithVersions by lazy {
        val a = Fixtures.album
        a.copy(stats = listOf("54 min", "Album", "FLAC 48 kHz 24bit", "Added January 4, 2023"), dynamicRange = 4, genres = listOf("Pop/Rock" to "Pop/Rock", "Japanese Pop" to "J-Pop"),
            versions = listOf(VersionRow(a.album.id, a.album.title, a.album.subtitle, a.album.image, null, "FLAC 48kHz 24bit", "Local", "library", true),
                VersionRow("47:9:2", a.album.title, a.album.subtitle, a.album.image, "Deluxe", "FLAC 44.1kHz 16bit", "Local", "library", false),
                VersionRow("166:9:3", a.album.title, a.album.subtitle, a.album.image, null, "FLAC 44.1kHz 24bit", "Tidal", "streaming", false)))
    }
    val genre by lazy {
        val albums = Fixtures.albumBrowser.ids.take(6).mapNotNull { Fixtures.albumBrowser.rows[it] }.map { codes.noa.arc.ui.model.AlbumCard(it.id, it.title, it.subtitle, it.image, source = "Local") }
        GenreData("Pop/Rock", "Pop/Rock", "Pop/Rock (mock genre).", albums, Fixtures.artist.similar.take(6), albums.reversed().take(4), albums.take(4), Fixtures.artist.similar.take(4),
            listOf("Alternative/Indie Rock", "Asian Pop", "Dance-Rock", "Glam Rock", "Heavy Metal").map { it to it })
    }
    val focusState = FocusState(genres = setOf("Stage & Screen"), fromYear = 2005, toYear = 2026)
    val focusInfo = FocusInfoUi(776, listOf(
        FocusSection("genres", "Genres", listOf(FocusRow("Stage & Screen", "Stage & Screen", 156), FocusRow("Soundtracks", "Soundtracks", 152), FocusRow("Anime Music", "Anime Music", 141), FocusRow("Pop/Rock", "Pop/Rock", 90))),
        FocusSection("performers", "Performers", listOf(FocusRow("a1", "Nora Dorn", 69), FocusRow("a2", "Mina", 56), FocusRow("a3", "Ines Sable", 47))),
        FocusSection("albumType", "Album Type", listOf(FocusRow("Single", "Single", 312), FocusRow("Main", "Main", 280), FocusRow("ExtendedPlay", "EP", 101))),
        FocusSection("storageLocations", "Storage Locations", listOf(FocusRow("loc", "Music", 640), FocusRow("tidal", "TIDAL Library", 136)))), liveCount = 12, compilationCount = 40)
    val listenLater by lazy {
        val l = Fixtures.listenLater
        ListenLaterData(l.take(2), l.drop(2).take(4), l.mapNotNull { it.image }.take(4))
    }

    // ---- round 3 (arc-ux.md "Round 3 survey") --------------------------------------------------------------------

    /** A two-disc album with the artist's discography block and "All tracks also performed by" (album_0, album_2, dl_album). */
    val albumDiscs by lazy {
        val a = Fixtures.album
        val tracks = a.tracks.mapIndexed { i, t -> t.copy(mediaNumber = if (i < a.tracks.size / 2) 1 else 2) }
        val more = Fixtures.home.sections.filterIsInstance<codes.noa.arc.ui.model.HomeSection.DailyPicks>().firstOrNull()?.albums.orEmpty()
        a.copy(tracks = tracks, discography = more.take(6), discographyInLibrary = more.drop(6).take(4), alsoPerformedBy = "Makoto",
            more = listOf("RECOMMENDED ALBUMS" to more.take(5)))
    }

    /** A composer's page (composer_0..3): name on two lines, Compositions in my library, Notable Compositions by form, Similar composers, Top conductors. */
    val composer by lazy {
        val a = Fixtures.artist
        val comps = Fixtures.compositionBrowser.let { ui -> ui.ids.mapNotNull { ui.rows[it] } }
        val people = Fixtures.artist.similar
        a.copy(artist = a.artist.copy(name = "Erik Satie"), nativeName = null, isComposer = true, firstName = "Erik", lastName = "Satie",
            libraryCompositions = comps.take(3).map { it.copy(artists = listOf(codes.noa.arc.ui.model.ArtistLink("122:9:satie", "Erik Satie"))) },
            notable = listOf("SONGS" to comps.take(2).map { it.copy(subtitle = it.subtitle.substringBefore(" · ")) }, "BALLETS" to comps.drop(2).take(2).map { it.copy(subtitle = it.subtitle.substringBefore(" · ")) }),
            similarComposers = people.take(4), topConductors = people.drop(4).take(3))
    }

    val mix by lazy {
        val t = Fixtures.playlist.tracks
        codes.noa.arc.ui.model.MixData("mix1", "Glass Parade Mix", "Featuring Harbor, Ado, Amber Trio and more", t.firstOrNull()?.image, t)
    }

    val dailyPicks by lazy {
        val d = Fixtures.home.sections.filterIsInstance<codes.noa.arc.ui.model.HomeSection.DailyPicks>().first()
        codes.noa.arc.ui.model.DailyPicksData(d.date, d.albums)
    }

    /** Focus of the Tracks browser (GenericFocus): Genres and Performers with counts. */
    val trackFocus = codes.noa.arc.ui.model.GenericFocus("track", mapOf("allGenres" to setOf("Pop/Rock")))
    val trackFocusInfo = FocusInfoUi(1312, listOf(FocusSection("allGenres", "Genres", listOf(FocusRow("Pop/Rock", "Pop/Rock", 3402), FocusRow("Electronic", "Electronic", 1210),
        FocusRow("Stage & Screen", "Stage & Screen", 880), FocusRow("Jazz", "Jazz", 112))), FocusSection("performers", "Performers", listOf(FocusRow("1", "Milo Alder", 41), FocusRow("2", "glass parade", 37)))))

    /** A real Core's TIDAL landing page and the Popular playlists list behind its MORE (tests/arc/fixtures, captured). */
    val tidal by lazy { codes.noa.arc.ui.model.TidalMapper.landing(codes.noa.arc.proto.PageData(Fixtures.load("page-landing-tidal.json"))) }
    val tidalPopular by lazy {
        val body = codes.noa.arc.proto.ArcJson.decodeFromString(codes.noa.arc.proto.PlaylistsPayload.serializer(),
            java.io.File(System.getProperty("arc.fixtures")!!, "page-tidal-playlists-popular.json").readText())
        codes.noa.arc.ui.model.TidalList("Popular playlists on TIDAL", "playlists", playlists = body.playlists.map { codes.noa.arc.ui.model.PlaylistCard(it.playlistId, it.name ?: "", "Playlist", it.image) })
    }
    val tidalBlues by lazy { codes.noa.arc.ui.model.TidalMapper.subPage(codes.noa.arc.proto.PageData(Fixtures.load("page-landing-tidal-genre.json")),
        codes.noa.arc.ui.model.TidalLink("Blues", "Blues"), true) }
}
