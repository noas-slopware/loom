package codes.noa.arc

import codes.noa.arc.proto.Quality
import codes.noa.arc.data.streamQuality
import codes.noa.arc.player.AutoRadioTimer
import codes.noa.arc.proto.Marker
import codes.noa.arc.proto.SyncState
import codes.noa.arc.ui.Marks
import kotlinx.coroutines.ExperimentalCoroutinesApi
import kotlinx.coroutines.test.advanceTimeBy
import kotlinx.coroutines.test.runCurrent
import kotlinx.coroutines.test.runTest
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

/** Context menu logic that needs no device: auto radio timing (virtual time), menu data on tracks, marker gating. */
@OptIn(ExperimentalCoroutinesApi::class)
class MenusTest {
    private fun facts(index: Int = 4, size: Int = 5, repeatOff: Boolean = true, enabled: Boolean = true, playing: Boolean = true, pos: Long = 0, dur: Long = 200_000) =
        AutoRadioTimer.Facts(index, size, repeatOff, enabled, playing, pos, dur)

    @Test fun autoRadioFiresThirtySecondsBeforeTheEnd() = runTest {
        var fired = 0
        val t = AutoRadioTimer(this) { fired++ }
        t.update(facts())
        advanceTimeBy(169_999); runCurrent(); assertEquals(0, fired)
        advanceTimeBy(2); runCurrent(); assertEquals(1, fired)
        assertFalse(t.armed)
    }

    @Test fun autoRadioReArmsOnSeekPauseAndResume() = runTest {
        var fired = 0
        val t = AutoRadioTimer(this) { fired++ }
        t.update(facts())
        advanceTimeBy(60_000)
        t.update(facts(pos = 20_000))          // seek back to 0:20 at 1:00: 150 s left before the 30 s mark
        advanceTimeBy(149_000); runCurrent(); assertEquals(0, fired)
        t.update(facts(pos = 169_000, playing = false))   // paused: nothing fires while paused
        advanceTimeBy(600_000); runCurrent(); assertEquals(0, fired)
        t.update(facts(pos = 169_000))          // resumed 1 s before the mark
        advanceTimeBy(999); runCurrent(); assertEquals(0, fired)
        advanceTimeBy(2); runCurrent(); assertEquals(1, fired)
        t.update(facts(pos = 190_000))          // inside the last 30 s: at once
        runCurrent(); assertEquals(2, fired)
    }

    @Test fun autoRadioNeverFiresForANonLastItemRepeatOrSwitchOff() = runTest {
        var fired = 0
        val t = AutoRadioTimer(this) { fired++ }
        for (f in listOf(facts(index = 2), facts(repeatOff = false), facts(enabled = false), facts(dur = 0))) {
            t.update(f); assertFalse(t.armed)
        }
        advanceTimeBy(1_000_000); runCurrent(); assertEquals(0, fired)
        t.update(facts()); assertTrue(t.armed); t.update(facts(index = 3, size = 6)); assertFalse("queue grew: disarmed", t.armed)
    }

    @Test fun tracksCarryWhatTheMenuNeeds() {
        val t = Fixtures.album.tracks.first()
        assertTrue(t.artistLinks.isNotEmpty() && t.artistLinks.all { it.id.isNotEmpty() && it.name.isNotEmpty() })
        assertTrue(t.credits.isNotEmpty())
        assertEquals(t.artistLinks.map { it.id }.distinct(), t.artistLinks.map { it.id })
        val lyr = Fixtures.albumPage.tracks.values.firstOrNull { it.hasLyrics == true }
        if (lyr != null) assertTrue(Fixtures.album.tracks.first { it.id == lyr.trackId }.hasLyrics)
    }

    @Test fun markerGating() {
        val p = "p1"
        val st = SyncState(markers = setOf(Marker("album", "a1", p, "favorite"), Marker("album", "a2", null, "library"), Marker("album", "a3", "p2", "favorite")))
        val m = Marks.of(st, p)
        assertTrue(m.isFavorite("album", "a1")); assertFalse(m.isFavorite("album", "a3"))
        assertTrue(m.canFavorite("album", "x", "Local")); assertFalse(m.canFavorite("album", "x", "Tidal"))
        assertTrue(m.canFavorite("album", "a2", "Tidal"))
        assertTrue(m.canAddToLibrary("album", "x", "Tidal")); assertFalse(m.canAddToLibrary("album", "x", "Local"))
        assertTrue(m.canRemoveFromLibrary("album", "a2", "Tidal", "Tidal"))
        assertFalse("a library file is never removed", m.canRemoveFromLibrary("album", "a2", "Local", "Local"))
        // A real Core's fixtures hold (Local, null) albums: an unknown origin is never removable either.
        assertFalse(m.canRemoveFromLibrary("album", "a2", "Local", null)); assertFalse(m.canRemoveFromLibrary("album", "a2", "Tidal", null))
        assertFalse(m.canRemoveFromLibrary("album", "a2", null, "Tidal")); assertFalse(m.canRemoveFromLibrary("album", "a2", "Tidal", "Local"))
        assertFalse(m.canAddToLibrary("artist", "x", "Tidal"))
    }

    // ---- round 3: library browsers, names, downloads, composition menu (arc-ux.md "Round 3 survey") ----------------

    @Test fun browserDefaultsAndSortMenusFollowArc() {
        val p = { k: String -> codes.noa.arc.ui.model.BrowserPrefs.of(k, emptyMap()) }
        assertEquals(listOf("album_artist", "album_artist", "name", "name", "composer_name", "date_modified"),
            listOf("album", "track", "artist", "composer", "composition", "playlists").map { p(it).sort })
        val labels = { k: String -> codes.noa.arc.ui.model.BrowserSorts.options(k).map { it.label } }
        assertEquals(listOf("Artist", "Most played", "Date added", "Date", "Album title", "Random"), labels("album"))
        assertEquals(listOf("Artist name", "Most played", "Album count"), labels("artist"))
        assertEquals(listOf("Artist", "Album title", "Track title", "Most played"), labels("track"))
        assertEquals(listOf("Composer name", "Most played", "Composition count"), labels("composer"))
        assertEquals(listOf("Composer name", "Date", "Composition title"), labels("composition"))
        assertEquals(listOf("Name", "Track count", "Length", "Date modified"), labels("playlists"))
        assertEquals(listOf("Date downloaded", "File size", "Download format"), labels("downloads"))
        assertTrue(p("composer").classicalOnly && p("composition").classicalOnly)
        // Remembered choices round-trip through the settings map.
        val saved = codes.noa.arc.ui.model.BrowserPrefs.save("artist", codes.noa.arc.ui.model.BrowserPrefs("album_count", flipped = true))
        assertEquals(codes.noa.arc.ui.model.BrowserPrefs("album_count", flipped = true), codes.noa.arc.ui.model.BrowserPrefs.of("artist", saved))
        assertEquals("unknown sorts fall back to the default", "name", codes.noa.arc.ui.model.BrowserPrefs.of("artist", mapOf("artist.sort" to "colour")).sort)
    }

    @Test fun browserListsFlipFilterAndShuffle() {
        val page = codes.noa.arc.ui.model.BrowserPage("album", mapOf("album_title" to listOf("a", "b", "c", "x"), "most_played" to listOf("c", "a", "b", "x"),
            "most_played_ascending" to listOf("b", "a", "c", "x")), fallbacks = mapOf("album_title" to 1), filterKeys = mapOf("a" to listOf("Alpha", "Ann|"), "b" to listOf("Beta", "Bob|ボブ")))
        val title = codes.noa.arc.ui.model.BrowserPrefs("album_title")
        assertEquals(listOf("a", "b", "c", "x"), page.ids(title))
        assertEquals("flipped, the fallback stays last", listOf("c", "b", "a", "x"), page.ids(title.copy(flipped = true)))
        assertEquals("the Core's other list when it sends one", listOf("b", "a", "c", "x"), page.ids(codes.noa.arc.ui.model.BrowserPrefs("most_played", flipped = true)))
        assertTrue(codes.noa.arc.ui.model.BrowserPrefs("most_played").isAscending("album").not())
        val r1 = page.ids(codes.noa.arc.ui.model.BrowserPrefs("random"), seed = 1); val r1b = page.ids(codes.noa.arc.ui.model.BrowserPrefs("random"), seed = 1)
        assertEquals("one order until Random is chosen again", r1, r1b)
        assertEquals(setOf("a", "b", "c", "x"), r1.toSet())
        assertTrue((2L..30L).any { page.ids(codes.noa.arc.ui.model.BrowserPrefs("random"), seed = it) != r1 })
        assertEquals("text filter on the Core's keys, | as a space", listOf("b"), page.ids(title, text = "ボブ"))
        val comp = codes.noa.arc.ui.model.BrowserPage("composition", mapOf("composer_name" to listOf("w1", "w2", "w3")), classical = setOf("w2"))
        assertEquals(listOf("w2"), comp.ids(codes.noa.arc.ui.model.BrowserPrefs("composer_name")))
        assertEquals(3, comp.ids(codes.noa.arc.ui.model.BrowserPrefs("composer_name", classicalOnly = false)).size)
    }

    @Test fun portraitInitialsAndArcLines() {
        assertEquals("AT", codes.noa.arc.ui.model.initials("Aimi Tanaka"))
        assertEquals("3年", codes.noa.arc.ui.model.initials("3年B組の庭"))
        assertEquals("48", codes.noa.arc.ui.model.initials("48ka"))
        // A real Core's artist pages (2026-12-12): ARC writes these.
        assertEquals("R7", codes.noa.arc.ui.model.initials("Room97"))
        assertEquals("Mi", codes.noa.arc.ui.model.initials("MaRi"))
        assertEquals("Mo", codes.noa.arc.ui.model.initials("Makoto"))
        assertEquals("te", codes.noa.arc.ui.model.initials("twinkle"))
        assertEquals("Ar", codes.noa.arc.ui.model.initials("Alma room"))
        assertEquals("Ma", codes.noa.arc.ui.model.initials("Mina"))
        assertEquals("Recommendations from Hugo Birch, FredThomas, and Clara Osborne",
            "Recommendations from " + codes.noa.arc.ui.model.joinNamesSerial(listOf("Hugo Birch", "FredThomas", "Clara Osborne")))
        assertEquals("Featuring Harbor, Ado, Amber Trio and more", codes.noa.arc.ui.model.featuring(listOf("Harbor", "Ado", "Amber Trio", "Emil Quill"), 3))
        assertEquals("Featuring Harbor and Ado", codes.noa.arc.ui.model.featuring(listOf("Harbor", "Ado"), 3))
        // A real Core's Home (2026-12-12): five touchstones, ARC still adds "and more".
        assertEquals("Featuring Harbor, Ado, Amber Trio, Emil Quill, lena and more",
            codes.noa.arc.ui.model.featuring(listOf("Harbor", "Ado", "Amber Trio", "Emil Quill", "lena"), 5))
        assertEquals("1hr 26min", codes.noa.arc.ui.screens.mixLength(86 * 60.0))
        assertEquals("Recordings by popularity", codes.noa.arc.ui.model.RecordingOptions().label)
        assertEquals("Albums by album title", codes.noa.arc.ui.model.RecordingOptions(albums = true, sort = "title").label)
    }

    /** Settings PLAYBACK Volume leveling is ARC's device preference, Auto out of the box (`TransportPreferences.volumeLevelType` default 3). */
    @Test fun mobileDataHasItsOwnQuality() {
        val auto = codes.noa.arc.data.UserSettings(autoQuality = true, streamingQuality = Quality.Cd, cellularQuality = Quality.Original)
        assertEquals(Quality.Original to Quality.LossyHigh, auto.streamQuality(false) to auto.streamQuality(true))
        val manual = codes.noa.arc.data.UserSettings(autoQuality = false, streamingQuality = Quality.Cd, cellularQuality = Quality.Lossy)
        assertEquals(Quality.Cd to Quality.Lossy, manual.streamQuality(false) to manual.streamQuality(true))
    }

    @Test fun volumeLevelingDefaultsToAuto() = assertEquals("auto", codes.noa.arc.data.UserSettings().volumeLeveling)

    @Test fun albumFormatAsArcWritesIt() {
        // Quiet Window on a real Core: lossless with the Core's average bitrate filled in; ARC: "FLAC 48 kHz 24bit".
        val f = codes.noa.arc.ui.model.AlbumMapper::formatLabel
        assertEquals("FLAC 48 kHz 24bit", f(codes.noa.arc.proto.AlbumFormat(false, "Flac", 48000, 24, 2, null, 1873)))
        assertEquals("ALAC 44.1 kHz 16bit", f(codes.noa.arc.proto.AlbumFormat(false, "Alac", 44100, 16, 2, null, 900)))
        assertEquals("MP3 44.1 kHz 320kbps", f(codes.noa.arc.proto.AlbumFormat(false, "Mp3", 44100, 16, 2, null, 320)))
        assertEquals("FLAC 96 kHz 24bit Mono", f(codes.noa.arc.proto.AlbumFormat(false, "Flac", 96000, 24, 1, null, null)))
        assertEquals("Mixed Track Formats", f(codes.noa.arc.proto.AlbumFormat(true, "Flac", 192000, 24, 2, null, 5020)))
    }

    @Test fun downloadLinesAsArcWritesThem() {
        val d = Fixtures2.downloads.state
        val opus = d.items.first { it.trackIds.contains("t0-1") }.copy(sizeBytes = 6L * 1048576)
        assertEquals("OPUS 48 kHz, 256kbps · 6 MB", codes.noa.arc.ui.screens.downloadRowLine(opus, d))
        assertEquals("OPUS · 6 MB · Balanced", codes.noa.arc.ui.screens.downloadLine(opus, d))
        val flac = d.items.first { it.trackIds.contains("t2-1") }
        assertEquals("FLAC 44.1 kHz, 16bit", codes.noa.arc.ui.screens.downloadFormat(flac, d))
    }

    @Test fun genericFocusSendsTheBrowsersCriteria() {
        val f = codes.noa.arc.ui.model.GenericFocus("composition").toggle("forms", "Song").toggle("periods", "Modern").toggle("forms", "Song").toggle("forms", "Ballet")
        val c = f.criteria()
        assertEquals("""[{"value":"Ballet","count":0}]""", c["requireForms"].toString())
        assertEquals("""[{"value":"Modern","count":0}]""", c["requirePeriods"].toString())
        assertEquals(2, f.count)
        val info = codes.noa.arc.ui.model.GenericFocus.parse("track", kotlinx.serialization.json.Json.parseToJsonElement(
            """{"totalCount":42,"allGenres":[{"value":{"name":"Jazz","localizedName":"Jazz"},"count":3}],"performers":[],"years":[]}""") as kotlinx.serialization.json.JsonObject)
        assertEquals(42, info.total)
        assertEquals(listOf("Genres"), info.sections.map { it.title })
    }

    /** The album criteria as the Core reads them: histogram items, dates as year << 16 | month << 8 | day, plain numbers. */
    @Test fun albumFocusSendsWhatTheCoreReads() {
        val c = codes.noa.arc.ui.model.FocusState(genres = setOf("Jazz"), performers = setOf("94:9:1"), types = setOf("Main"), fromYear = 1990, toYear = 1999,
            mostPlayed = 100, playedDays = 7300).criteria()
        assertEquals("""[{"value":{"name":"Jazz"},"count":0}]""", c["requireGenres"].toString())
        assertEquals("""[{"value":{"id":"94:9:1"},"count":0}]""", c["requirePerformers"].toString())
        assertEquals("""[{"value":"Main","count":0}]""", c["requireTypes"].toString())
        assertEquals("130416640", c["minDate"].toString())
        assertEquals("131009567", c["maxDate"].toString())
        assertEquals("100", c["requireInTheMostPlayedN"].toString())
        assertEquals("7300", c["requirePlayedInLastNDays"].toString())
        val info = codes.noa.arc.ui.model.FocusInfoUi.parse(kotlinx.serialization.json.Json.parseToJsonElement(
            """{"totalCount":2,"performers":[{"value":{"name":"Mina Alder","id":"94:9:1"},"count":2}],"labels":[{"value":null,"count":1}]}""") as kotlinx.serialization.json.JsonObject)
        assertEquals(listOf(codes.noa.arc.ui.model.FocusRow("94:9:1", "Mina Alder", 2)), info.sections.first { it.key == "performers" }.rows)
        assertTrue(info.sections.first { it.key == "labels" }.rows.isEmpty())
    }
}
