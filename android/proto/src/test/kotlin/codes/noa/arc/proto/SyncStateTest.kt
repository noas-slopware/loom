package codes.noa.arc.proto

import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.jsonObject
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

/** The synced library kept on disk with its token (sync-<coreId>.json) and the playlist / folder mutations of round 3. */
class SyncStateTest {
    private fun response(json: String) = ArcJson.decodeFromString(SyncResponse.serializer(), json)

    @Test fun stateAndTokenRoundTrip() {
        val st = SyncState().apply(response("""{"token":"9:a:1","reset":true,
            "playlists":{"added":[{"playlistId":"130:0:p1","name":"Songs for walking","itemCount":180,"parentId":null,"canEdit":true,"canDelete":true,
               "items":[{"playlistItemId":"pi1","trackId":"t1"}]}]},
            "playlistFolders":{"added":[{"playlistFolderId":"131:0:f1","name":"TIDAL","folderType":"tidal","childrenIds":[],"isVisible":true}]},
            "recents":{"added":[{"profileId":"p","recentId":"5:2:r1","type":"play","album":{"albumId":"47:9:1"}}]},
            "listenLaterItems":{"added":[{"objectType":"album","objectId":"47:9:2","profileId":"p","status":"listenLater"}]},
            "markers":{"added":[{"objectType":"album","objectId":"47:9:1","profileId":"p","marker":"favorite"}]},
            "tags":{"added":[{"tagId":"53:1:t","name":"Rain","items":[{"objectType":"album","objectId":"47:9:1"}]}]},
            "profileSettings":[{"profileId":"p","hasUsedListenLater":true,"listenLaterImageUris":["api:image/x"]}]}"""), reset = true)
        val (back, token) = SyncState.fromJson(ArcJson.parseToJsonElement(ArcJson.encodeToString(JsonObject.serializer(), st.toJson("9:a:1"))).jsonObject)
        assertEquals("9:a:1", token)
        assertEquals(st, back)
        assertEquals("TIDAL", back.foldersIn(null).single().name)
        assertEquals(listOf("api:image/x"), back.settingsFor("p")!!.listenLaterImageUris)
        // A later delta removes a folder and keeps the rest.
        val next = back.apply(response("""{"token":"9:a:2","playlistFolders":{"removed":["131:0:f1"]}}"""))
        assertTrue(next.playlistFolders.isEmpty() && next.playlists.size == 1)
        // Written by an older build (no schema, or a lower one): dropped with its token, so the next sync is a full one.
        val saved = st.toJson("9:a:1")
        assertEquals(SyncState.SCHEMA.toString(), saved["schema"].toString())
        assertEquals(SyncState() to null, SyncState.fromJson(JsonObject(saved - "schema")))
        assertEquals(SyncState() to null, SyncState.fromJson(JsonObject(saved + ("schema" to JsonPrimitive(SyncState.SCHEMA - 1)))))
        assertEquals(st to "9:a:1", SyncState.fromJson(JsonObject(saved + ("schema" to JsonPrimitive(SyncState.SCHEMA)))))
        // Unreadable or missing: an empty state and no token, so the next sync is a full one.
        assertEquals(SyncState() to null, SyncState.fromJson(JsonObject(mapOf("schema" to JsonPrimitive(SyncState.SCHEMA), "sections" to JsonPrimitive("bad")))))
        assertNull(SyncState.fromJson(JsonObject(emptyMap())).second)
    }

    @Test fun playlistAndFolderMutationsHaveTheCoresShapes() {
        val rename = Mutations.renamePlaylist("p", "40:1:x", "Old", "New")
        assertEquals("editPlaylist", rename["mutationType"]!!.let { (it as JsonPrimitive).content })
        assertEquals("""{"oldName":"Old","newName":"New"}""", rename["name"].toString())
        assertEquals("null", rename["parentId"].toString())
        val move = Mutations.movePlaylist("p", "40:1:x", null, "10:1:f")
        assertEquals("""{"oldParentId":null,"newParentId":"10:1:f"}""", move["parentId"].toString())
        assertEquals("null", move["name"].toString())
        val folder = Mutations.createPlaylistFolder("p", "Road", null, "10:1:f")
        assertEquals(setOf("mutationType", "timestamp", "profileId", "name", "playlistFolderId", "parentId"), folder.keys)
        assertTrue(Mutations.newPlaylistFolderId().startsWith("10:1:"))
        assertEquals("deletePlaylist", (Mutations.deletePlaylist("p", "40:1:x")["mutationType"] as JsonPrimitive).content)
        assertEquals("\"10:1:f\"", Mutations.createPlaylistIn("p", "In folder", listOf("t1"), "10:1:f")["parentId"].toString())
    }

    /** RECENT as ARC shows it: newest first, each text or object once, tag recents out, three at most. */
    @Test fun recentSearchesDedupeAndLimit() {
        fun text(id: String, t: String, time: String) = RecentEntry("p", id, time, 1, "search", text = t)
        val r = listOf(text("1", "Harbor FM", "2026-12-12T10:00:00Z"), text("2", "Glass Parade", "2026-12-12T10:00:01Z"),
            text("3", "Harbor FM", "2026-12-12T10:00:02.5Z"), text("4", "zzzqqxx", "2026-12-12T10:00:02.56Z"),
            text("5", "zzzqqxx", "2026-12-12T10:00:03Z"), text("6", "GO GO ENGINE", "2026-12-12T10:00:04Z"),
            RecentEntry("p", "7", "2026-12-12T10:00:05Z", 1, "search", artist = ArtistRef("122:9:m")),
            RecentEntry("p", "8", "2026-12-12T10:00:06Z", 1, "search", artist = ArtistRef("122:9:m")),
            RecentEntry("p", "9", "2026-12-12T10:00:07Z", 1, "search", tag = JsonPrimitive("53:1:t")),
            text("10", "Harbor 2", "2026-12-12T09:00:00Z"), text("11", "Other profile", "2026-12-12T11:00:00Z").copy(profileId = "q"))
        val st = SyncState(recents = r.associateBy { it.recentId!! })
        assertEquals(listOf("8", "6", "5"), st.recentSearches("p", SyncState.RECENT_SEARCHES_TAB).map { it.recentId })
        assertEquals(listOf("8", "6", "5", "3", "2", "10"), st.recentSearches("p").map { it.recentId })
        // By time, not by string: 02.56 is newer than 02.5 (as strings "02.5Z" would sort first).
        assertEquals(listOf("4", "3"), st.searches("p").map { it.recentId }.filter { it == "3" || it == "4" })
    }

    /** Recent Activity "Played" (a real Core, 2026-12-12): one entry per album or track, newest first, 50 at most. */
    @Test fun recentlyPlayedDedupeAndLimit() {
        fun play(id: String, album: String?, track: String?, sec: Int) = RecentEntry("p", id, "2026-12-11T10:%02d:%02dZ".format(sec / 60, sec % 60), 0, "play",
            album = album?.let { AlbumRef(it) }, track = track?.let { TrackRef(it) })
        val r = listOf(
            play("1", "A", null, 1), play("2", "A", null, 2), play("3", "A", "a1", 3),   // newest of album A names a track
            play("4", "B", "b1", 4), play("5", "C", "b1", 5),                           // same track on another album: one entry
            play("6", "D", "x", 6), play("7", "E", "x2", 7),
            RecentEntry("p", "8", "2026-12-11T10:00:08Z", 0, "play", playlist = PlaylistRef("pl")),
            RecentEntry("p", "9", "2026-12-11T10:00:09Z", 0, "play", playlist = PlaylistRef("pl")),
            RecentEntry("p", "10", "2026-12-11T10:00:10Z", 0, "search", album = AlbumRef("Z")))
        val st = SyncState(recents = r.associateBy { it.recentId!! })
        assertEquals(listOf("9", "7", "6", "5", "3"), st.recentlyPlayed("p").map { it.recentId })
        val many = (0 until 80).map { play("m$it", "al$it", null, it) }
        assertEquals(SyncState.RECENT_ACTIVITY, SyncState(recents = many.associateBy { it.recentId!! }).recentlyPlayed("p").size)
    }
}
