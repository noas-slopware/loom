package codes.noa.arc

import androidx.media3.common.MediaItem
import androidx.media3.common.Player
import androidx.media3.datasource.okhttp.OkHttpDataSource
import androidx.media3.exoplayer.source.ProgressiveMediaSource
import androidx.media3.test.utils.TestExoPlayerBuilder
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
@Config(sdk = [36], application = TestApp::class)
class PlaybackSmokeTest {
    companion object {
        private lateinit var proc: Process
        private lateinit var dir: File
        lateinit var session: ArcSession
        lateinit var http: HttpClients
        lateinit var tracks: Map<String, String>

        @BeforeClass @JvmStatic fun start() {
            dir = Files.createTempDirectory(File(System.getProperty("arc.tmp")).apply { mkdirs() }.toPath(), "mock-app-").toFile()
            proc = ProcessBuilder("python3", "-I", System.getProperty("arc.mock"), "--port", "0", "--state", dir.absolutePath)
                .redirectError(File(dir, "stderr.log")).start()
            val info = ArcJson.parseToJsonElement(proc.inputStream.bufferedReader().readLine()).jsonObject
            fun s(k: String) = info[k]!!.jsonPrimitive.content
            val b = info["bases"]!!.jsonObject.mapValues { it.value.jsonPrimitive.content }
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

    private fun playToEnd(trackId: String, q: Quality): Long {
        val r = runBlocking { MediaResolver { session }.resolve(trackId, q) }
        val routing = RoutingCallFactory({ http }, { listOfNotNull(session.core?.endpoint) })
        val segs = SegmentDataSource.Factory(OkHttpDataSource.Factory(routing))
        val src = PlayerHub.mediaSourceFor(ProgressiveMediaSource.Factory(segs), segs, MediaItem.Builder().setMediaId(trackId).build(), r)
        val player = TestExoPlayerBuilder(ApplicationProvider.getApplicationContext()).build()
        try {
            player.setMediaSource(src); player.prepare(); player.play()
            TestPlayerRunHelper.run(player).untilState(Player.STATE_ENDED)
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

    @Test fun tidalCdn() {
        val d = playToEnd(tracks.getValue("tidal"), Quality.Original)
        assertTrue(d in 11_000..13_000)
    }
}
