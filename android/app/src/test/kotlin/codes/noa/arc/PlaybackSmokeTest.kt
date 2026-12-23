package codes.noa.arc

import androidx.media3.common.MediaItem
import androidx.media3.common.Player
import androidx.media3.datasource.okhttp.OkHttpDataSource
import androidx.media3.test.utils.robolectric.ShadowMediaCodecConfig
import androidx.media3.test.utils.robolectric.TestPlayerRunHelper
import androidx.test.core.app.ApplicationProvider
import codes.noa.arc.player.MediaResolver
import codes.noa.arc.player.PlayerHub
import codes.noa.arc.player.RoutingCallFactory
import codes.noa.arc.player.SegmentDataSource
import codes.noa.arc.proto.AppConstants
import codes.noa.arc.proto.ArcJson
import codes.noa.arc.proto.ArcSession
import codes.noa.arc.proto.CloudBases
import codes.noa.arc.proto.HttpClients
import codes.noa.arc.proto.MemoryStateStore
import codes.noa.arc.proto.NetConfig
import codes.noa.arc.proto.Quality
import codes.noa.arc.proto.Sso
import kotlinx.coroutines.runBlocking
import kotlinx.serialization.json.jsonObject
import kotlinx.serialization.json.jsonPrimitive
import org.junit.AfterClass
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertTrue
import org.junit.BeforeClass
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config
import java.io.File
import java.nio.file.Files
import java.util.concurrent.TimeUnit

/**
 * The app's real player path against the mock: resolve (playback/info + playbackuri), build the media source
 * exactly as PlayerHub does, and play to STATE_ENDED with Media3 for the direct FLAC, the HLS Ogg Opus and the TIDAL tracks.
 */
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [28, 36], application = TestApp::class)
class PlaybackSmokeTest {
    companion object {
        private lateinit var proc: Process
        private lateinit var dir: File
        lateinit var session: ArcSession
        lateinit var http: HttpClients
        lateinit var tracks: Map<String, String>
        private lateinit var base: String

        fun hook(name: String) = hook(base, name)
        /** The mock's hooks: expire-playback, drop-after/<bytes>, media-offline, offline, online. */
        fun hook(base: String, name: String) {
            val url = java.net.URL("$base/_test/$name")
            val c = url.openConnection() as javax.net.ssl.HttpsURLConnection
            val any = object : javax.net.ssl.X509TrustManager {
                override fun checkClientTrusted(c: Array<java.security.cert.X509Certificate>?, a: String?) {}
                override fun checkServerTrusted(c: Array<java.security.cert.X509Certificate>?, a: String?) {}
                override fun getAcceptedIssuers() = arrayOf<java.security.cert.X509Certificate>()
            }
            c.sslSocketFactory = javax.net.ssl.SSLContext.getInstance("TLS").apply { init(null, arrayOf(any), null) }.socketFactory
            c.setHostnameVerifier { _, _ -> true }
            c.requestMethod = "POST"; c.doOutput = true; c.outputStream.use {}
            check(c.responseCode == 200) { "$name: ${c.responseCode}" }
        }
        fun requests() = File(dir, "requests.log").readText()

        @BeforeClass @JvmStatic fun start() {
            dir = Files.createTempDirectory(File(System.getProperty("arc.tmp")).apply { mkdirs() }.toPath(), "mock-app-").toFile()
            proc = ProcessBuilder("python3", "-I", System.getProperty("arc.mock"), "--port", "0", "--state", dir.absolutePath)
                .redirectError(File(dir, "stderr.log")).start()
            val info = ArcJson.parseToJsonElement(proc.inputStream.bufferedReader().readLine()).jsonObject
            fun s(k: String) = info[k]!!.jsonPrimitive.content
            val b = info["bases"]!!.jsonObject.mapValues { it.value.jsonPrimitive.content }
            base = "https://127.0.0.1:${s("port")}"
            http = HttpClients(NetConfig(CloudBases(b["account"]!!, b["accounts"]!!, b["auth"]!!, b["roonservice"]!!), s("coreCertSha256"), s("coreCertSha256"), setOf("127.0.0.1")))
            tracks = info["tracks"]!!.jsonObject.mapValues { it.value.jsonPrimitive.content }
            session = ArcSession(http, AppConstants.parse(File(s("constants")).readText()), MemoryStateStore())
            session.beginLogin(); session.finishLogin(Sso.codeFromCallback("roonarc://login?code=mock")!!)
            session.discover()
            runBlocking { session.connect() }
            session.selectProfile(session.profiles().first())
        }

        @AfterClass @JvmStatic fun stop() {
            proc.destroy(); if (!proc.waitFor(3, TimeUnit.SECONDS)) proc.destroyForcibly(); dir.deleteRecursively()
        }
    }

    @get:Rule val codecs: ShadowMediaCodecConfig = ShadowMediaCodecConfig.withAllDefaultSupportedCodecs()

    private fun segments() = SegmentDataSource.Factory(OkHttpDataSource.Factory(RoutingCallFactory({ http }, { listOfNotNull(session.core?.endpoint) }))).apply {
        renew = { id, q -> runBlocking { MediaResolver { session }.resolve(id, q) }.uris }
    }

    private fun playToEnd(trackId: String, q: Quality, dropped: Boolean = false, beforeLoading: () -> Unit = {}): Long {
        val r = runBlocking { MediaResolver { session }.resolve(trackId, q) }
        beforeLoading()
        val segs = segments()
        val src = PlayerHub.mediaSourceFor(PlayerHub.streaming(segs, SegmentDataSource.RetryPolicy(6)), segs, MediaItem.Builder().setMediaId(trackId).build(), r)
        // The fake clock runs ahead while the loader waits for real requests: "stuck" for 10 fake minutes means nothing here.
        val player = androidx.media3.exoplayer.ExoPlayer.Builder(ApplicationProvider.getApplicationContext())
            .setClock(androidx.media3.test.utils.FakeClock(true)).setStuckBufferingDetectionTimeoutMs(Int.MAX_VALUE).build()
        try {
            player.setMediaSource(src); player.prepare(); player.play()
            TestPlayerRunHelper.run(player).let { if (dropped) it.ignoringNonFatalErrors() else it }.untilState(Player.STATE_ENDED)
            assertNotNull(player.currentMediaItem)
            return player.duration
        } finally { player.release() }
    }

    @Test fun directFlac() {
        val d = playToEnd(tracks.getValue("flac"), Quality.Original)
        assertTrue("12 s sine, got $d ms", d in 11_000..13_000)
    }

    @Test fun hlsOggOpusSegmentsConcatenated() {
        val r = runBlocking { MediaResolver { session }.resolve(tracks.getValue("hls"), Quality.Original) }
        assertEquals(3, r.hls!!.segments.size)
        val d = playToEnd(tracks.getValue("hls"), Quality.Original)
        // Three 9.96 s segments that restart their granules, like the real Core's: the joined item lasts their sum.
        assertTrue("segment durations, got $d ms", d in 29_600..30_200)
    }

    /** URLs that ended before they were opened (a long pause, a next track resolved early): new ones, and it plays on. */
    @Test fun expiredUrlsAreAskedForAgain() {
        for ((kind, len) in listOf("flac" to 11_000..13_000, "tidal" to 11_000..13_000, "hls" to 29_600..30_200)) {
            val before = requests().length
            val d = playToEnd(tracks.getValue(kind), Quality.Original) { hook("expire-playback") }
            assertTrue("$kind: the old URL was never tried", "EXPIRED" in requests().substring(before))
            assertTrue("$kind: $d ms", d in len)
        }
    }

    /** The connection ends in the middle of the file, and its URL has ended too: the same bytes come from a new one. */
    @Test fun aBrokenOffFileGoesOnUnderANewUrl() {
        val r = runBlocking { MediaResolver { session }.resolve(tracks.getValue("flac"), Quality.Original) }
        val segs = segments(); segs.lease(r.trackId, r.quality, r.uris)
        fun read(at: Long): ByteArray {
            val out = java.io.ByteArrayOutputStream(); val buf = ByteArray(8192); val ds = segs.createDataSource()
            try {
                ds.open(androidx.media3.datasource.DataSpec(android.net.Uri.parse(r.directUri), at, androidx.media3.common.C.LENGTH_UNSET.toLong()))
                while (true) { val n = ds.read(buf, 0, buf.size); if (n < 0) break; out.write(buf, 0, n) }
            } catch (e: java.io.IOException) { if (at > 0) throw e } finally { ds.close() }
            return out.toByteArray()
        }
        val whole = read(0)
        hook("drop-after/90000")
        val first = read(0)
        assertTrue("broke off, got ${first.size}", first.size in 1..90_000)
        hook("expire-playback")
        org.junit.Assert.assertArrayEquals(whole, first + read(first.size.toLong()))
        // And the player itself rides over a drop.
        assertTrue(playToEnd(tracks.getValue("flac"), Quality.Original, dropped = true) { hook("drop-after/90000") } in 11_000..13_000)
    }

    @Test fun tidalCdn() {
        val d = playToEnd(tracks.getValue("tidal"), Quality.Original)
        assertTrue(d in 11_000..13_000)
    }
}
