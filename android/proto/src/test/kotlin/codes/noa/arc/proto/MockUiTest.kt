package codes.noa.arc.proto

import kotlinx.coroutines.runBlocking
import kotlinx.serialization.builtins.ListSerializer
import kotlinx.serialization.builtins.MapSerializer
import kotlinx.serialization.builtins.serializer
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonObjectBuilder
import kotlinx.serialization.json.buildJsonObject
import kotlinx.serialization.json.jsonArray
import kotlinx.serialization.json.jsonObject
import kotlinx.serialization.json.jsonPrimitive
import kotlinx.serialization.json.put
import org.junit.AfterClass
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.BeforeClass
import org.junit.FixMethodOrder
import org.junit.Test
import org.junit.runners.MethodSorters

/** The ARC features beyond playback, against the mock in UI mode (`--ui`): radio, sync items, Continue Listening, library pages. */
@FixMethodOrder(MethodSorters.NAME_ASCENDING)
class MockUiTest {
    companion object {
        lateinit var mock: MockArc
        lateinit var session: ArcSession
        var sync = SyncState()
        lateinit var engine: SyncEngine

        @BeforeClass @JvmStatic fun start() {
            mock = MockArc(ui = true)
            session = ArcSession(HttpClients(mock.netConfig()), mock.constants, MemoryStateStore())
            session.beginLogin(); session.finishLogin("mock")
            session.discover()
            session.selectCore(mock.coreId)   // UI mode lists a second Core
            runBlocking { session.connect() }
            session.selectProfile(session.profiles().first { it.profileId == mock.profileId })
            engine = SyncEngine(session.syncStore)
        }
        @AfterClass @JvmStatic fun stop() { mock.close() }

        fun runSync() {
            val r = runBlocking { session.withCore { c -> engine.sync { c.call("/sync", it) } } }.also { engine.commit(it.token) }
            for (x in r.responses) sync = sync.apply(ArcJson.decodeFromJsonElement(SyncResponse.serializer(), x), reset = r.reset && x === r.responses.first())
        }
        fun page(route: String, extra: JsonObjectBuilder.() -> Unit = {}): PageData = runBlocking {
            session.withCore { it.pageData(route, buildJsonObject { put("profileId", session.state.profileId); put("browseSettings", browseSettings()); extra() }) }
        }
        fun loggedLines(prefix: String) = mock.requestLog().lines().filter { it.startsWith(prefix) }
    }

    private val profile get() = session.state.profileId!!

    // ---- Roon Radio ----------------------------------------------------------------------------------------------

    @Test fun a_radioAlwaysUsesTheAppsOwnZone() = runBlocking {
        val api = RadioApi(session)
        val ctl = RadioController(api)
        val (a, first) = ctl.start(RadioType.Track, "50:9:1", preplay = true, limitToLibrary = false, filterExplicit = false, firstCount = 2)
        assertEquals(2, first.size)
        assertEquals(RadioSeed("trackRadio", "50:9:1"), a.seed)
        val more = ctl.take(1)
        assertEquals(1, more.size)
        assertTrue("next fetched more tracks into the buffer", ctl.buffered >= RadioController.BATCH)
        ctl.end()
        assertNull(ctl.active)
        val radio = loggedLines("RADIO ")
        assertTrue(radio.any { it.startsWith("RADIO /radio/session/new ") })
        assertTrue(radio.any { it.contains("/next ") && it.contains("\"itemCount\": 20") })
        assertTrue(radio.any { it.startsWith("RADIO /radio/session/${a.sessionId}/end") })
        val zone = session.state.zoneId
        val newLine = radio.first { it.startsWith("RADIO /radio/session/new ") }
        assertTrue("zoneId sent is the app's own: $newLine", newLine.contains("\"zoneId\": \"$zone\""))
        // After `end` the Core no longer knows the session: `next` answers 404, which means "session lost".
        assertNull(api.next(a.sessionId, 3))
    }

    @Test fun a2_playingAnArtistIsASessionThatStaysWithThem() = runBlocking {
        val ctl = RadioController(RadioApi(session))
        val (a, first) = ctl.start(RadioType.PlayArtist, "94:9:1", preplay = true, limitToLibrary = false, filterExplicit = false, firstCount = 1)
        assertEquals(1, first.size); assertEquals(RadioSeed("playArtist", "94:9:1"), a.seed)
        assertTrue(loggedLines("RADIO /radio/session/new ").last().contains("\"type\": \"playArtist\""))
        ctl.end()
    }

    @Test fun b_radioRefusesAnyOtherZone() {
        val before = loggedLines("RADIO ").size
        val roonZone = ArcSession(HttpClients(mock.netConfig()), mock.constants, MemoryStateStore(session.state.copy(zoneId = "a1b2c3d4")))
        val api = RadioApi(roonZone)
        try { runBlocking { api.start(RadioType.Album, "47:9:903422", preplayTrackFromSeed = true) }; error("a Roon zone id must never be sent") }
        catch (e: IllegalArgumentException) { assertTrue(e.message!!.contains("arc:")) }
        assertEquals("nothing reached the Core", before, loggedLines("RADIO ").size)
    }

    @Test fun c_radioPlayHistoryAndContinueReport() {
        val h = HeardRanges(); h.play(0.0); h.stop(40.0)
        val m = playHistoryMutation(profile, "50:9:1", h, 200, "lossless", java.time.Instant.now(), zoneId = session.state.zoneId, playedHow = "radio")
        assertEquals("radio", m["playedHow"]!!.jsonPrimitive.content)
        val seed = RadioSeed("albumRadio", "47:9:903422")
        val body = ContinueListening.reportBody(profile, ContinueSession(zoneId = session.state.zoneId, kind = "radio", radioSeed = seed.toJson(), trackIds = listOf("50:9:1")))
        val s = body["session"]!!.jsonObject
        assertEquals("radio", s["kind"]!!.jsonPrimitive.content)
        assertEquals("albumRadio", s["radioSeed"]!!.jsonObject["type"]!!.jsonPrimitive.content)
        assertEquals("47:9:903422", s["radioSeed"]!!.jsonObject["objectId"]!!.jsonPrimitive.content)
        assertEquals(session.state.zoneId, s["zoneId"]!!.jsonPrimitive.content)
    }

    // ---- /sync items -----------------------------------------------------------------------------------------------

    @Test fun d_listenLaterAddAndRemove() {
        runSync()
        val initial = sync.listenLaterPending(profile)
        assertEquals(3, initial.size)
        val album = listOf("47:9:903422", "47:9:154535").first { a -> initial.none { it.objectId == a } }
        engine.enqueue(Mutations.addListenLater(profile, "album", album))
        runSync()
        assertTrue(sync.isListenLater(profile, "album", album))
        engine.enqueue(Mutations.removeListenLater(profile, "album", initial.first().objectId!!))
        runSync()
        assertFalse(sync.isListenLater(profile, "album", initial.first().objectId!!))
        assertEquals(3, sync.listenLaterPending(profile).size)
        assertTrue(mock.requestLog().contains("\"mutationType\": \"removeListenLaterItem\""))
    }

    @Test fun e_searchHistorySynced() {
        val before = sync.searches(profile)
        assertEquals(listOf("Vera", "ka").sorted(), before.mapNotNull { it.text }.sorted())
        engine.enqueue(Mutations.searchText(profile, "Milo Alder"))
        runSync()
        val after = sync.searches(profile)
        assertEquals(3, after.size)
        val added = after.first { it.text == "Milo Alder" }
        engine.enqueue(Mutations.deleteRecent(profile, added.recentId!!))
        engine.enqueue(Mutations.deleteRecent(profile, before.first().recentId!!))
        runSync()
        assertEquals(1, sync.searches(profile).size)
        // Searches never show up as played.
        assertTrue(sync.played(profile).none { it.type == "search" })
        assertTrue(sync.played(profile).isNotEmpty())
    }

    @Test fun f_addedTabReducer() {
        // The Core's own shape (MobileSyncManager.SyncRecents): the 500 newest imported albums as add_to_library recents.
        val json = """{"recents":{"added":[
            {"profileId":"$profile","recentId":"5:2:a1","time":"2026-12-01T10:00:00Z","count":1,"type":"add_to_library","album":{"albumId":"47:9:1"}},
            {"profileId":"$profile","recentId":"5:2:a2","time":"2026-12-09T10:00:00Z","count":1,"type":"add_to_library","album":{"albumId":"47:9:2"}},
            {"profileId":"$profile","recentId":"5:2:p1","time":"2026-12-10T10:00:00Z","count":1,"type":"play","album":{"albumId":"47:9:3"}},
            {"profileId":"$profile","recentId":"5:2:r1","time":"2026-12-10T11:00:00Z","count":1,"type":"radio","artist":{"artistId":"94:9:1"}}],"removed":[]}}"""
        val s = SyncState().apply(ArcJson.decodeFromString(SyncResponse.serializer(), json), reset = true)
        assertEquals(listOf("47:9:2", "47:9:1"), s.added(profile).map { it.album!!.albumId })
        assertEquals(listOf("94:9:1", "47:9:3"), s.played(profile).map { it.obj!!.second })
        val gone = s.apply(ArcJson.decodeFromString(SyncResponse.serializer(), """{"recents":{"added":[],"removed":["5:2:a2"]}}"""))
        assertEquals(listOf("47:9:1"), gone.added(profile).map { it.album!!.albumId })
    }

    // ---- Continue Listening -------------------------------------------------------------------------------------------

    @Test fun g_continueListeningDismiss() = runBlocking {
        val offered = session.withCore { ContinueListening.select(it, profile, session.state.zoneId) }
        assertNotNull(offered)
        session.withCore { ContinueListening.dismiss(it, profile, offered!!) }
        assertNull(session.withCore { ContinueListening.select(it, profile, session.state.zoneId) })
        val line = loggedLines("CL /continue_listening/dismiss ").single()
        assertTrue(line, line.contains("\"zoneId\": \"${offered!!.zoneId}\""))
    }

    // ---- Library: composers, compositions, folders --------------------------------------------------------------------

    @Test fun h_composerAndCompositionBrowsers() {
        val comp = page("/pages/composerbrowser") { put("version", 3); put("focusCriteria", emptyFocusCriteria()) }
        assertNotNull(comp.payload("page.composerbrowser.items.sorted.name", SortedList.serializer()))
        val works = page("/pages/compositionbrowser") { put("version", 3); put("focusCriteria", emptyFocusCriteria()) }
        val sorted = works.payload("page.compositionbrowser.items.sorted.composition_title", SortedList.serializer())!!
        assertTrue(sorted.primarySort.size > 100)
        val filter = works.payload("page.compositionbrowser.items.filter", MapSerializer(String.serializer(), ListSerializer(String.serializer())))!!
        assertTrue(sorted.primarySort.take(20).all { filter.containsKey(it) })
    }

    @Test fun i_compositionPage() {
        val p = page("/pages/composition") { put("compositionId", "174:9:236496") }
        val w = p.compositions["174:9:236496"]!!
        assertEquals("Karl Ingram", w.composers.single().name)
        val info = p.payload("page.composition.info", CompositionInfo.serializer())!!
        assertEquals("Symphony", info.form)
        assertEquals(4, p.payload("page.composition.parts", CompositionParts.serializer())!!.parts.size)
        val more = p.payload("page.composition.popular_form_by_composer", FormCompositions.serializer())!!
        assertTrue(more.compositions.all { p.compositions.containsKey(it.compositionId) })
    }

    @Test fun j_foldersBrowseAndPlay() {
        val root = page("/pages/folderbrowser").payload("page.folderbrowser.root_folders", RootFolders.serializer())!!.folders.single()
        val loc = FolderLocation(root.locationId, root.relativePath)
        val top = page("/pages/folderdetails") { put("contentLocation", ArcJson.encodeToJsonElement(FolderLocation.serializer(), loc)) }
        val subs = top.payload("page.folderdetails.folders", FolderList.serializer())!!.folders
        assertTrue(subs.size > 10)
        val leafLoc = FolderLocation(root.locationId, "Nora Dorn/青い駅 5224")
        val leaf = page("/pages/folderdetails") { put("contentLocation", ArcJson.encodeToJsonElement(FolderLocation.serializer(), leafLoc)) }
        val byName = leaf.payload("page.folderdetails.tracks.sorted.name", SortedList.serializer())!!.primarySort
        val bySize = leaf.payload("page.folderdetails.tracks.sorted.size", SortedList.serializer())!!.primarySort
        assertEquals(6, byName.size); assertEquals(byName.toSet(), bySize.toSet())
        assertTrue(byName.all { leaf.tracks.containsKey(it) })
        val body = buildJsonObject {
            put("profileId", profile); put("browseSettings", browseSettings())
            put("contentLocation", ArcJson.encodeToJsonElement(FolderLocation.serializer(), leafLoc)); put("sortBy", "name"); put("order", "asc")
        }
        val tracks = runBlocking { session.withCore { it.callAsync("/folder/tracks", body) } }.jsonObject["tracks"]!!.jsonArray
        assertEquals(6, tracks.size)
    }

    // ---- Browse settings ----------------------------------------------------------------------------------------------

    @Test fun k_browseSettingsJson() {
        fun j(b: BrowseSettings): JsonObject = b.toJson()
        val d = j(BrowseSettings())
        assertEquals(browseSettings(), d)
        assertEquals("releaseDate", j(BrowseSettings(orderAlbumsByDate = BrowseSettings.RELEASE_DATE))["orderAlbumsByDate"]!!.jsonPrimitive.content)
        assertEquals("true", j(BrowseSettings(orderArtistsByLastFirstName = true))["orderArtistsByLastFirstName"]!!.jsonPrimitive.content)
        assertEquals("false", j(BrowseSettings(orderComposersByLastFirstName = false))["orderComposersByLastFirstName"]!!.jsonPrimitive.content)
        assertEquals("false", j(BrowseSettings(orderVariousArtistsAlbumsByAlbumTitle = false))["orderVariousArtistsAlbumsByAlbumTitle"]!!.jsonPrimitive.content)
        assertEquals("true", j(BrowseSettings(includeHiddenItems = true))["includeHiddenItems"]!!.jsonPrimitive.content)
        assertEquals(listOf("ja", "en"), j(BrowseSettings(languages = listOf("ja", "en")))["localizationLanguages"]!!.jsonArray.map { it.jsonPrimitive.content })
        assertEquals(listOf("wikipedia:en"), j(BrowseSettings(contentSources = listOf("wikipedia")))["localizationContentSources"]!!.jsonArray.map { it.jsonPrimitive.content })
        // And the Core takes a non-default set.
        val p = runBlocking { session.withCore { it.pageData("/pages/albumbrowser", buildJsonObject {
            put("profileId", profile); put("browseSettings", j(BrowseSettings(orderAlbumsByDate = "releaseDate", includeHiddenItems = true, languages = listOf("ja", "en"))))
            put("version", 3); put("focusCriteria", emptyFocusCriteria())
        }) } }
        assertNotNull(p.payload("page.albumbrowser.focus_query_info", FocusInfo.serializer()))
    }

    // ---- Context menus: markers, playlists, tags, lyrics, folders, compositions ----------------------------------------

    @Test fun l_favoriteMarkersAndFavoritesFilter() {
        runSync()
        val album = sync.added(profile).first().album!!.albumId
        assertFalse(sync.isFavorite(profile, "album", album))
        engine.enqueue(Mutations.marker(true, profile, "album", album, "favorite"))
        runSync()
        assertTrue(sync.isFavorite(profile, "album", album))
        assertEquals(listOf(album), sync.favorites(profile, "album"))
        assertFalse("another profile's favorite is not ours", sync.isFavorite("66666666-7777-4888-9999-aaaaaaaaaaaa", "album", album))
        // ARC's Favorites filter in the album browser: focusCriteria.requireFavorite.
        val fav = page("/pages/albumbrowser") { put("version", 3); put("focusCriteria", JsonObject(emptyFocusCriteria() + ("requireFavorite" to kotlinx.serialization.json.JsonPrimitive(true)))) }
        assertEquals(listOf(album), fav.payload("page.albumbrowser.items.sorted.album_title", SortedList.serializer())!!.primarySort)
        engine.enqueue(Mutations.marker(false, profile, "album", album, "favorite"))
        runSync()
        assertFalse(sync.isFavorite(profile, "album", album))
        val line = mock.requestLog().lines().first { it.startsWith("SYNC ") && it.contains("addMarker") }
        assertTrue(line, line.contains("\"marker\": \"favorite\"") && line.contains("\"profileId\": \"$profile\""))
    }

    @Test fun m_createPlaylistAndAddToOne() {
        val t = page("/pages/album") { put("albumId", sync.added(profile)[1].album!!.albumId) }.tracks.keys.toList()
        val id = Mutations.newPlaylistId()
        assertTrue(id.startsWith("40:1:"))
        engine.enqueue(Mutations.createPlaylist(profile, "Late night", t.take(2), playlistId = id))
        runSync()
        val created = sync.playlists[id]!!
        assertEquals("Late night", created.name); assertEquals(t.take(2), created.items!!.map { it.trackId })
        assertTrue(created.items!!.all { it.playlistItemId != null })
        assertTrue(sync.editablePlaylists(profile).any { it.playlistId == id })
        // Add to a seeded playlist whose items only the page knows: old items from page.playlist.items, one new at the end.
        val pid = "130:0:mock-playlist-1"
        val old = page("/pages/playlist") { put("playlistId", pid) }.payload("page.playlist.items", PlaylistItems.serializer())!!.items
        val add = t.last()
        assertTrue(old.first().trackId in CollectionEdits.duplicateTracks(old, listOf(add, old.first().trackId)))
        assertTrue("the new track is not in it yet", old.none { it.trackId == add })
        val new = CollectionEdits.appendTracks(old, listOf(add, old.first().trackId), skipDuplicates = true)
        assertEquals(old.size + 1, new.size); assertNull(new.last().playlistItemId)
        engine.enqueue(Mutations.editPlaylistItems(profile, pid, old, new))
        runSync()
        assertEquals(old.size + 1, sync.playlists[pid]!!.itemCount)
        val after = page("/pages/playlist") { put("playlistId", pid) }.payload("page.playlist.items", PlaylistItems.serializer())!!.items
        assertEquals(add, after.last().trackId); assertNotNull(after.last().playlistItemId)
        val line = mock.requestLog().lines().first { it.startsWith("SYNC ") && it.contains("editPlaylist") }
        assertTrue(line, line.contains("\"oldItems\"") && line.contains("\"newItems\"") && line.contains("\"playlistItemId\": null"))
        // The owner is an object {oldProfileId, newProfileId} on the Core: an edit that keeps it sends null.
        assertEquals(kotlinx.serialization.json.JsonNull, Mutations.editPlaylistItems(profile, pid, old, new)["profileId"])
        assertTrue(loggedLines("SYNC-ERROR").isEmpty())
    }

    @Test fun n_createTagAndAddToOne() {
        assertTrue(sync.tagsFor(profile).isEmpty())
        val album = sync.added(profile)[2].album!!.albumId
        val tagId = Mutations.newTagId()
        assertTrue(tagId.startsWith("53:1:"))
        engine.enqueue(Mutations.createTag(profile, "Rainy days", listOf(TagItem("album", album)), tagId = tagId))
        runSync()
        val tag = sync.tagsFor(profile).single()
        assertEquals("Rainy days", tag.name); assertEquals(listOf(album), tag.items.map { it.objectId })
        val artist = sync.played(profile).firstNotNullOf { it.artist?.artistId }
        engine.enqueue(Mutations.editTagItems(profile, tagId, tag.items, CollectionEdits.appendTagItem(tag.items, TagItem("artist", artist))))
        runSync()
        assertEquals(listOf("album" to album, "artist" to artist), sync.tags[tagId]!!.items.map { it.objectType to it.objectId })
        val edit = Mutations.editTagItems(profile, tagId, emptyList(), emptyList())
        assertEquals(kotlinx.serialization.json.JsonNull, edit["profileId"]); assertEquals(kotlinx.serialization.json.JsonNull, edit["name"])
        assertTrue(loggedLines("SYNC-ERROR").isEmpty())
    }

    @Test fun o_lyricsAndLrc() = runBlocking {
        val lib = LibraryApi(session)
        var withLyrics: TrackLite? = null
        for (a in sync.added(profile)) {
            val ts = ArcJson.decodeFromJsonElement(TracksOnly.serializer(), session.withCore { it.callAsync("/albums/${a.album!!.albumId}/tracks") }).tracks
            withLyrics = ts.firstOrNull { it.hasLyrics == true } ?: continue
            break
        }
        withLyrics!!
        val text = lib.lyrics(withLyrics.trackId)!!
        assertTrue(text.text!!.contains("second line"))
        val lines = Lrc.parse(lib.lrc(withLyrics.trackId)!!.lrcText!!)
        assertEquals(listOf(1000L to "first line", 4000L to "second line"), lines.map { it.ms to it.text })
        assertEquals(0, Lrc.indexAt(lines, 3999)); assertEquals(1, Lrc.indexAt(lines, 4000)); assertEquals(-1, Lrc.indexAt(lines, 10))
        assertNull(lib.lyrics("50:9:999999"))
    }

    @Test fun p_goToFolderOnlyForLibraryTracks() = runBlocking {
        val lib = LibraryApi(session)
        val local = page("/pages/album") { put("albumId", "47:9:903422") }.tracks.values.first { it.source == "Local" }
        val loc = lib.trackLocation(local.trackId)!!
        assertTrue(loc.locationId.isNotEmpty() && loc.relativePath.isNotEmpty())
        assertNull(lib.trackLocation(mock.track("tidal")))
    }

    @Test fun q_compositionPerformancesAndAlbums() = runBlocking {
        val lib = LibraryApi(session)
        val perf = lib.compositionRecordings("174:9:236496")
        assertEquals(3, perf.size); assertTrue(perf.all { it.isNotEmpty() })
        assertEquals(4, lib.compositionAlbums("174:9:236496").size)
        val line = loggedLines("").lastOrNull { it.contains("/browse/composition/recordings") }
        assertNotNull(line)
    }

    @Test fun r_addedTabFromAFullSync() {
        // A fresh client (no token) gets the Core's add_to_library list: 12 albums in the mock, newest first, recentId = album id.
        val fresh = SyncEngine(MemorySyncStore())
        val r = runBlocking { session.withCore { c -> fresh.sync { c.call("/sync", it) } } }.also { fresh.commit(it.token) }
        assertTrue(r.reset)
        var st = SyncState()
        r.responses.forEach { st = st.apply(ArcJson.decodeFromJsonElement(SyncResponse.serializer(), it), reset = r.reset && it === r.responses.first()) }
        val added = st.added(profile)
        assertEquals(12, added.size)
        assertTrue(added.all { it.recentId == it.album!!.albumId && it.type == "add_to_library" })
        assertEquals(added.map { it.time ?: "" }, added.map { it.time ?: "" }.sortedDescending())
        assertTrue("no add_to_library entry shows as played", st.played(profile).none { it.type == "add_to_library" })
        // The tiles resolve: every album id has an object in /metadata.
        val objs = runBlocking { session.withCore { c -> c.pageData("/metadata", buildJsonObject {
            put("objectIds", kotlinx.serialization.json.JsonArray(added.map { kotlinx.serialization.json.JsonPrimitive(it.album!!.albumId) })); put("browseSettings", browseSettings()) }) } }
        assertEquals(12, added.count { objs.albums.containsKey(it.album!!.albumId) })
    }

    @kotlinx.serialization.Serializable private data class TracksOnly(val tracks: List<TrackLite> = emptyList())
}
