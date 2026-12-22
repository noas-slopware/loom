package codes.noa.arc.proto

import kotlinx.coroutines.runBlocking
import kotlinx.serialization.json.buildJsonObject
import kotlinx.serialization.json.jsonObject
import kotlinx.serialization.json.jsonPrimitive
import kotlinx.serialization.json.put
import okhttp3.Request
import org.junit.Assert.assertNotEquals
import okhttp3.RequestBody.Companion.toRequestBody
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
import java.time.Instant

/** Full client walk against tests/arc/mock/mockarc.py, the same sequence tools/arc-probe runs against the real services. */
@FixMethodOrder(MethodSorters.NAME_ASCENDING)
class MockIntegrationTest {
    companion object {
        lateinit var mock: MockArc
        lateinit var http: HttpClients
        lateinit var session: ArcSession
        val store = MemoryStateStore()

        @BeforeClass @JvmStatic fun start() {
            mock = MockArc()
            http = HttpClients(mock.netConfig())
            session = ArcSession(http, mock.constants, store)
        }
        @AfterClass @JvmStatic fun stop() { mock.close() }
    }

    @Test fun a_loginGrantDiscoverKeypair() {
        val url = session.beginLogin()
        assertTrue(url.startsWith("https://go.roonlabs.com/Roon/account-login?id=$SSO_ID&challenge="))
        session.finishLogin(Sso.codeFromCallback("roonarc://login?code=mock")!!)
        val st = session.state
        assertEquals("acct-1", st.accountToken); assertEquals("u-1", st.userId)
        assertNotNull(st.servicesEntitlement); assertNotNull(st.entitlementEnd); assertNull(st.verifier)
        val cores = session.discover()
        assertEquals(mock.coreId, cores.single().coreId)
        assertEquals(mock.coreId, session.state.coreId)
        val kp = session.keypair()
        assertEquals(64, kp.transmitPk.length); assertEquals(64, kp.receiveSk.length)
        assertTrue(ContinueListening.ZONE_RE.matches(st.zoneId))
    }

    @Test fun b_unsignedAndWrongTokenAreRejected() {
        val r = http.cloud.newCall(Request.Builder().url("${mock.bases.roonservice}/2/arc/discover?refresh=true").build()).execute()
        assertEquals(401, r.code); r.close()
        val bad = CloudClient(http, mock.constants)
        try { bad.discover("not-the-entitlement"); error("expected 401") } catch (e: CloudException) { assertEquals(401, e.code) }
    }

    @Test fun c_helloRaceAndProfiles() = runBlocking {
        val kp = session.keypair()
        // A dead candidate first: the race must still pick the live endpoint.
        val live = session.state.core!!.candidateEndpoints().single()
        val dead = "https://127.0.0.1:1/mobile/1/api"
        val won = CoreClient.race(http, listOf(dead, live), kp)!!
        assertEquals(live, won.endpoint)
        assertFalse(CoreClient(http, dead, kp).hello(kp.coreId))
        val core = session.connect()
        val profiles = core.profiles()
        assertEquals(mock.profileId, profiles.single().profileId)
        session.selectProfile(profiles.single())
    }

    @Test fun d_homePage() = runBlocking {
        val core = session.core!!
        val body = buildJsonObject {
            put("profileId", session.state.profileId); put("browseSettings", browseSettings())
            put("localTime", "2026-12-11T18:00:00+09:00"); put("whatYouveBeenListeningToPeriod", "week")
        }
        val t0 = System.nanoTime()
        val page = core.pageData("/pages/home", body)
        val secs = (System.nanoTime() - t0) / 1e9
        assertTrue("page must end at the closing boundary, not the mock's 30 s stall (took $secs s)", secs < 10)
        assertEquals(15, page.sections.size)
        assertEquals("page.home.daily_picks", page.sections.first().type)
        assertTrue(page.albums.size > 100)
        assertNotNull(page.payload("page.home.your_daily_mixes", MixesPayload.serializer()))
    }

    @Test fun e_albumPage() = runBlocking {
        val core = session.core!!
        val body = buildJsonObject { put("profileId", session.state.profileId); put("browseSettings", browseSettings()); put("albumId", "47:9:903422") }
        val page = core.pageData("/pages/album", body)
        val rows = page.payload("page.album.tracks", AlbumTracks.serializer())!!.tracks
        assertEquals(12, rows.size)
        assertTrue(rows.all { page.tracks.containsKey(it.trackId) })
        val missing = core.pageData("/pages/artist", buildJsonObject { put("profileId", session.state.profileId); put("browseSettings", browseSettings()); put("artistId", "x") })
        assertTrue(missing.notFound)
    }

    private fun rangeFetch(url: String, from: Long, to: Long): Pair<Int, ByteArray> {
        val client = if (url.startsWith(session.core!!.endpoint)) http.core else http.public
        client.newCall(Request.Builder().url(url).header("Range", "bytes=$from-$to").build()).execute().use { r ->
            return r.code to r.body.bytes()
        }
    }

    @Test fun f_playFlacDirect() {
        val core = session.core!!
        val t = mock.track("flac")
        val info = core.playbackInfo(t, Quality.Original)
        assertNull(info.hlsPlaylist); assertEquals(-6.0, info.trackGainDb!!, 0.0)
        val uris = session.playbackUris(t, Quality.Original)
        assertEquals("Success", uris.status)
        val u = uris.playbackUris.single()
        assertTrue(u.startsWith(core.endpoint + "/playback/"))
        val (code, bytes) = rangeFetch(u, 0, 3)
        assertEquals(206, code); assertEquals("fLaC", bytes.decodeToString())
    }

    @Test fun g_playHlsLossy() {
        val core = session.core!!
        for ((t, q) in listOf(mock.track("hls") to Quality.Original, mock.track("flac") to Quality.Lossy)) {
            val info = core.playbackInfo(t, q)
            val pl = HlsPlaylist.parse(info.hlsPlaylist!!)
            assertEquals("ogg/opus", pl.mediaFormat)
            val uri = session.playbackUris(t, q).playbackUris.single()
            val seg = pl.resolved(uri).segments.first().uri
            val (code, bytes) = rangeFetch(seg, 0, 3)
            assertEquals(206, code); assertEquals("OggS", bytes.decodeToString())
        }
    }

    @Test fun h_playTidal() {
        val core = session.core!!
        val t = mock.track("tidal")
        val info = core.playbackInfo(t, Quality.Original)
        assertNull(info.hlsPlaylist); assertNull(info.sourceSignalPath)
        val u = session.playbackUris(t, Quality.Original).playbackUris.single()
        assertFalse("TIDAL URIs are not Core URLs", u.startsWith(core.endpoint))
        val (code, bytes) = rangeFetch(u, 0, 3)
        assertEquals(206, code); assertEquals("fLaC", bytes.decodeToString())
        val (code2, tail) = rangeFetch(u, 100, 199)
        assertEquals(206, code2); assertEquals(100, tail.size)
    }

    @Test fun i_syncHistoryAndContinueListening() {
        val core = session.core!!
        val profile = session.state.profileId!!
        val engine = SyncEngine(session.syncStore)
        val first = engine.sync { core.call("/sync", it) }.also { engine.commit(it.token) }
        assertTrue(first.reset); assertNotNull(first.token)
        val h = HeardRanges(); h.play(0.0); h.seek(5.0, 9.0, true); h.stop(12.0)
        engine.enqueue(playHistoryMutation(profile, mock.track("flac"), h, 12, "lossless", Instant.now(), zoneId = session.state.zoneId))
        val second = engine.sync { core.call("/sync", it) }.also { engine.commit(it.token) }
        assertFalse(second.reset); assertTrue(second.token != first.token)
        assertTrue(mock.requestLog().contains("\"mutationType\": \"playHistory\""))
        assertNull(ContinueListening.select(core, profile, session.state.zoneId))
        ContinueListening.report(core, profile, ContinueSession(zoneId = session.state.zoneId, zoneName = "ARC", state = "playing", trackIds = listOf(mock.track("flac"))))
        assertTrue(mock.requestLog().contains("/continue_listening/report"))
    }

    @Test fun j_regrantBeforeRefresh() {
        val before = session.state.servicesEntitlement
        val early = ArcSession(http, mock.constants, MemoryStateStore(session.state.copy(refreshTime = Instant.now().epochSecond + 10)))
        early.ensureGrant()
        assertNotNull(early.state.servicesEntitlement)
        assertTrue(early.state.refreshTime!! > Instant.now().epochSecond + 3600)
        assertEquals(before, early.state.servicesEntitlement) // the mock hands out one entitlement string
    }

    @Test fun k_imageThroughCore() {
        val u = CoreClient.expandImage(session.core!!.endpoint, "api:image/ucrzlbeu.__ROON_IMAGE_SIZE_ASPECT__.jpg", 300)!!
        assertTrue(u, u.endsWith("/mobile/1/api/image/ucrzlbeu.1by1_300sq.jpg"))
        http.core.newCall(Request.Builder().url(u).build()).execute().use { assertEquals(200, it.code) }
        // The artist page's banner: 4:3, by width.
        val b = CoreClient.expandImage(session.core!!.endpoint, "api:image/ucrzlbeu.__ROON_IMAGE_SIZE_ASPECT__.jpg", 1080, "4by3")!!
        assertTrue(b, b.endsWith("/image/ucrzlbeu.4by3_1080w.jpg"))
        http.core.newCall(Request.Builder().url(b).build()).execute().use { assertEquals(200, it.code) }
        // What Loom used to ask: the Core (and the mock) answer 404 for a plain scale on an aspect image.
        http.core.newCall(Request.Builder().url(u.replace("1by1_300sq", "300sq")).build()).execute().use { assertEquals(404, it.code) }
    }

    /** Doc 10: a stale keypair id gets 500 with an empty body; withCore fetches a new keypair and runs once more. */
    @Test fun l_staleKeypairRenewsOnce() = runBlocking {
        val old = session.state.keypair!!.keypairId
        val rotate = Request.Builder().url("https://127.0.0.1:${mock.port}/_test/rotate-keypair").post(ByteArray(0).toRequestBody()).build()
        http.core.newCall(rotate).execute().use { assertEquals(200, it.code) }
        try { session.core!!.profiles(); error("expected 500") } catch (e: CoreException) { assertEquals(500, e.code) }
        assertTrue(session.withCore { it.profiles() }.isNotEmpty())
        assertNotEquals(old, session.state.keypair!!.keypairId)
        assertEquals(session.state.keypair!!.keypairId, session.core!!.keypair.keypairId)
    }
}
