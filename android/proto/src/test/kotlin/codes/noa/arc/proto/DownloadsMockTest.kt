package codes.noa.arc.proto

import kotlinx.coroutines.runBlocking
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.jsonArray
import kotlinx.serialization.json.jsonObject
import kotlinx.serialization.json.jsonPrimitive
import kotlinx.serialization.json.long
import kotlinx.serialization.json.put
import okhttp3.Request
import org.junit.AfterClass
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.BeforeClass
import org.junit.FixMethodOrder
import org.junit.Test
import org.junit.runners.MethodSorters
import java.io.ByteArrayInputStream
import java.io.ByteArrayOutputStream
import java.io.File
import java.nio.file.Files

/** Downloads over ETDP, Smart Downloads, MUSE preset cloud sync and OPRA against the mock in UI mode (docs/arc-protocol.md 16, 17, 19). */
@FixMethodOrder(MethodSorters.NAME_ASCENDING)
class DownloadsMockTest {
    companion object {
        lateinit var mock: MockArc
        lateinit var session: ArcSession
        lateinit var engine: SyncEngine
        val muts = ArrayList<JsonObject>()
        lateinit var dir: File
        lateinit var dl: Downloads
        lateinit var albums: List<String>

        @BeforeClass @JvmStatic fun start() {
            mock = MockArc(ui = true)
            session = ArcSession(HttpClients(mock.netConfig()), mock.constants, MemoryStateStore())
            session.beginLogin(); session.finishLogin("mock")
            session.discover(); session.selectCore(mock.coreId)
            runBlocking { session.connect() }
            session.selectProfile(session.profiles().first { it.profileId == mock.profileId })
            engine = SyncEngine(session.syncStore)
            dir = Files.createTempDirectory(File(System.getProperty("arc.tmp")).toPath(), "dl-").toFile()
            dl = Downloads(dir, { DownloadApi(session) }, { muts += it; engine.enqueue(it); true }, { session.state.profileId })
            // Downloadable albums: what Smart Downloads offers (local library albums).
            sync()
            albums = runBlocking { DownloadApi(session).smart(session.state.profileId!!, session.syncStore.syncToken, Quality.Lossy, 50L * SmartDownloads.GIB) }
                .download!!.filter { it.objectType == "album" }.map { it.objectId }
        }
        @AfterClass @JvmStatic fun stop() { mock.close() }
        fun sync() = runBlocking { session.withCore { c -> engine.sync { c.call("/sync", it) }.also { r -> engine.commit(r.token) } } }
    }

    private fun etdp(vararg packets: Pair<String, ByteArray>): ByteArray {
        val o = ByteArrayOutputStream()
        for ((t, b) in packets) { o.write(t.toByteArray()); o.write(byteArrayOf((b.size ushr 24).toByte(), (b.size ushr 16).toByte(), (b.size ushr 8).toByte(), b.size.toByte())); o.write(b) }
        return o.toByteArray()
    }

    @Test fun a_etdpFraming() {
        val data = ByteArray(3000) { it.toByte() }
        val ok = etdp("meta" to """{"track_id":1,"quality":"Original"}""".toByteArray(), "data" to data.copyOf(1000), "data" to data.copyOfRange(1000, 3000), "end " to ByteArray(0))
        val out = ByteArrayOutputStream()
        val (meta, n) = Etdp.read(ByteArrayInputStream(ok), out)
        assertEquals("Original", meta["quality"]!!.jsonPrimitive.content)
        assertEquals(3000L, n); assertArrayEquals(data, out.toByteArray())
        // No `end `: incomplete, never a finished file.
        val cut = ok.copyOf(ok.size - 8)
        assertTrue(runCatching { Etdp.read(ByteArrayInputStream(cut), ByteArrayOutputStream()) }.exceptionOrNull() is EtdpException)
    }

    @Test fun b_albumDownloadsOverEtdpAndReportsCompletion() = runBlocking {
        val api = DownloadApi(session)
        val id = albums.first { runBlocking { api.info("album", it, Quality.LossyHigh) } != null }
        dl.enqueue("album", id, Quality.LossyHigh, title = "Album")
        assertTrue(dl.runQueue())
        val it = dl.item("album", id)!!
        assertEquals("completed", it.status)
        assertTrue(it.trackIds.isNotEmpty())
        for (t in it.trackIds) {
            val f = dl.fileFor(t)!!
            assertTrue(f.name.endsWith(".opus"))
            assertEquals("OggS", String(f.readBytes().copyOf(4)))
            assertNotNull(dl.playbackInfoFor(t)?.trackGainDb)
            assertEquals("LossyHigh", dl.track(t)!!.quality)
        }
        val m = muts.last()
        assertEquals("downloadCompleted", m["mutationType"]!!.jsonPrimitive.content)
        assertEquals("manual", m["downloadMode"]!!.jsonPrimitive.content)
        assertEquals("lossyHigh", m["downloadQuality"]!!.jsonPrimitive.content)
        assertEquals(it.sizeBytes, m["downloadSizeBytes"]!!.jsonPrimitive.long)
        assertEquals(id, m["item"]!!.jsonObject["objectId"]!!.jsonPrimitive.content)
        sync()
        assertTrue(mock.requestLog().lines().any { l -> l.startsWith("SYNC ") && "downloadCompleted" in l && id in l })
        assertTrue(mock.requestLog().lines().any { l -> l.startsWith("ETDP ") && "lossyHigh LossyHigh" in l })
    }

    @Test fun c_originalIsTheLibraryFileAndRemoveTellsTheCore() = runBlocking {
        val api = DownloadApi(session)
        val id = albums.filter { runBlocking { api.info("album", it, Quality.Original) } != null }.last()
        dl.enqueue("album", id, Quality.Original)
        assertTrue(dl.runQueue())
        val t = dl.item("album", id)!!.trackIds.first()
        val f = dl.fileFor(t)!!
        assertEquals("fLaC", String(f.readBytes().copyOf(4)))
        assertArrayEquals(File(System.getProperty("arc.fixtures"), "sine-12s.flac").readBytes(), f.readBytes())
        dl.remove("album", id)
        assertNull(dl.item("album", id))
        assertFalse(f.exists())
        assertEquals("downloadRemoved", muts.last()["mutationType"]!!.jsonPrimitive.content)
        assertEquals("manual", muts.last()["removalReason"]!!.jsonPrimitive.content)
    }

    @Test fun d_smartDownloadsAsksTheCoreWithTheSyncToken() = runBlocking {
        sync()
        val api = DownloadApi(session)
        val free = 40L * SmartDownloads.GIB
        val avail = SmartDownloads.available(5 * SmartDownloads.GIB, free, dl.bytes("smart"))
        assertEquals(5 * SmartDownloads.GIB, avail)
        val r = api.smart(session.state.profileId!!, session.syncStore.syncToken, Quality.LossyHigh, avail)
        assertNull(r.status)
        assertTrue(r.download!!.isNotEmpty())
        assertEquals("unknownToken", api.smart(session.state.profileId!!, "9:mock:99999", Quality.LossyHigh, avail).status)
        assertTrue(mock.requestLog().lines().any { it.startsWith("SMART ") && "availableStorageBytes" in it })
        val bps = api.bytesPerSecond()
        assertTrue(bps["lossyHigh"]!! > 0)
        assertEquals("6 days of music", SmartDownloads.durationLabel(SmartDownloads.durationSeconds(5 * SmartDownloads.GIB, 12000.0)))
        assertEquals("🚂 Enough music for a train journey from Washington DC to Philadelphia", SmartDownloads.funLine(3 * 3600.0, 0))
        assertFalse(SmartDownloads.canRun(9L * SmartDownloads.GIB)); assertTrue(SmartDownloads.canRun(11L * SmartDownloads.GIB))
    }

    @Test fun e_presetsSyncWithTheCloud() {
        val p = MusePresets()
        fun run() { val (body, sent) = p.syncRequest(); p.applyReply(session.arcSync(body), sent) }
        run()
        assertEquals(2, p.listed(null).size)
        assertEquals(1, p.store.eqPresets.size)
        val made = p.create("Mina's AirPods", "earbuds", session.state.profileId)
        p.update(made.dspPresetId) { it.copy(dspSettings = it.dspSettings.copy(crossfeed = CrossfeedSettings(true, 4.5, 700.0))) }
        assertEquals(2, p.store.pending.size)
        run()
        assertTrue(p.store.pending.isEmpty())
        val sentLine = mock.requestLog().lines().last { it.startsWith("CLOUDSYNCFULL ") }
        val req = ArcJson.parseToJsonElement(sentLine.removePrefix("CLOUDSYNCFULL ")).jsonObject
        assertEquals("arc", req["application"]!!.jsonPrimitive.content)
        assertEquals(1, req["mutations"]!!.jsonArray.size)   // grouped by preset: the last one wins
        assertTrue(Regex("""\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d\.\d{6}Z""").matches(req["mutations"]!!.jsonArray[0].jsonObject["timestamp"]!!.jsonPrimitive.content))
        assertEquals(3, p.listed(null).size)
        // Another device's view: a fresh store gets all three, with the crossfeed setting.
        val q = MusePresets(); val (b2, s2) = q.syncRequest(); q.applyReply(session.arcSync(b2), s2)
        assertEquals(true, q.preset(made.dspPresetId)!!.dspSettings.crossfeed!!.enabled)
        p.remove(made.dspPresetId); run()
        val (b3, s3) = q.syncRequest(); q.applyReply(session.arcSync(b3), s3)
        assertNull(q.preset(made.dspPresetId))
    }

    @Test fun e2_settingsJsonIsArcs() {
        // 19.1's literal, with the live check's nulls for the headphone EQ objects: ints stay ints.
        val lit = ArcJson.parseToJsonElement("""{"dsd":{"dsd_to_pcm_filter":"lowpass_30KHz","dsd_to_pcm_gain_db":6.0,"modulator":"5th_order_clans"},
          "sample_rate_conversion":{"mode":"for_compatibility_only","sample_rate":44100,"filter":"minimum_phase_precise"},
          "balance":{"is_enabled":false,"channel_gain_db":[0.0,0.0],"mono_mode":false},"headroom_management":{"mode":"auto","manual_gain_db":-3.0},
          "volume_leveling":{"is_enabled":false,"mode":"auto","default_gain_db":-5.0,"target_level_db":-14.0},
          "crossfeed":{"is_enabled":false,"feed_level_db":6.0,"frequency":700.0},
          "parametric_eq":{"is_enabled":false,"gain_db":0.0,"bands":[
            {"type":"low_shelf","is_enabled":true,"frequency":100,"gain_db":0.0,"q":1.0,"slope":6},{"type":"peak_dip","is_enabled":true,"frequency":200,"gain_db":0.0,"q":1.0,"slope":6},
            {"type":"peak_dip","is_enabled":true,"frequency":1000,"gain_db":0.0,"q":1.0,"slope":6},{"type":"peak_dip","is_enabled":true,"frequency":2000,"gain_db":0.0,"q":1.0,"slope":6},
            {"type":"high_shelf","is_enabled":true,"frequency":6000,"gain_db":0.0,"q":1.0,"slope":6}]},
          "headphone_eq":{"is_enabled":false,"repositoryUrl":"https://opra.roonlabs.net/","vendor":null,"product":null,"equalizer":null}}""")
        assertEquals(lit.toString(), ArcJson.parseToJsonElement(DspSettings.DEFAULT.encode()).toString())
        // The mock's seeded cloud preset round-trips through our model unchanged.
        val raw = session.arcSync(MusePresets().syncRequest().first)["dspPreset"]!!.jsonObject["updated"]!!.jsonArray.first().jsonObject["data"]!!
        val back = MuseJson.encodeToJsonElement(DspPreset.serializer(), MuseJson.decodeFromJsonElement(DspPreset.serializer(), raw))
        assertEquals(raw.toString(), back.toString())
        // Another client writing 100.0 for an int field still reads.
        assertEquals(100, MuseJson.decodeFromString(EqBand.serializer(), """{"type":"low_shelf","frequency":100.0,"slope":12.0}""").frequency)
    }

    @Test fun f_opraFromTheStandIn() {
        val base = session.http.config.bases.opra
        assertTrue(base.startsWith("https://127.0.0.1"))
        val text = session.http.public.newCall(Request.Builder().url(base.trimEnd('/') + "/database_v1.jsonl").build()).execute().use { it.body.string() }
        val db = OpraDatabase.parse(text)
        assertEquals(3, db.vendors.size)
        assertEquals("Bud Pro", db.search("bud").single().str("name"))
        assertEquals(listOf("Bud Pro", "HP-1"), db.search("mock audio").map { it.str("name") ?: "" }.sorted())
        val eq = db.eqsOf("mockaudio-hp1").first()
        val params = Opra.parametersOf(eq.raw)!!
        assertEquals(-6.2, params.gainDb!!, 1e-9)
        assertEquals(105, params.bands!!.first().frequency)
        assertEquals("Mock Lab", Opra.authorOf(eq.raw))
        val hp = DspSettings(hpeq = HeadphoneEqSettings(true, base, db.vendor("mockaudio")!!.raw, db.products.first { it.id == "mockaudio-hp1" }.raw, eq.raw))
        assertTrue(hp.hpeqOn)
        assertEquals(3.0, hp.headroomDb(), 1e-9)   // max band +5.5 with the -6.2 preamp is below 3 dB: the 3 dB floor
        assertEquals("HP-1", hp.withDefaults().hpeq!!.productName)
        // The settings JSON keeps nulls and the OPRA objects (works offline).
        val js = hp.encode()
        assertTrue(js.contains("\"vendor\":{") && js.contains("\"dsd\":null"))
    }
}

class CarLibraryMockTest {
    @Test fun albumsComeChunkedAndSlicedArtistsAsIds() {
        MockArc(ui = true).use { mock ->
            val session = ArcSession(HttpClients(mock.netConfig()), mock.constants, MemoryStateStore())
            session.beginLogin(); session.finishLogin("mock"); session.discover(); session.selectCore(mock.coreId)
            runBlocking { session.connect() }
            val p = mock.profileId
            runBlocking {
                session.withCore { c ->
                    val a = CarLibrary.fetch(c, "albums", CarLibrary.albumSort("alphabetical"), p, browseSettings())
                    assertTrue(a.totalCount > a.threshold)
                    val chunks = a.chunks!!
                    assertEquals(a.totalCount, chunks.sumOf { it.count })
                    assertTrue(chunks.all { it.count <= a.threshold })
                    assertTrue(chunks.first().label.contains('–'))
                    val slice = CarLibrary.fetch(c, "albums", "album_artist", p, browseSettings(), chunks[1].offset, chunks[1].count)
                    assertEquals(chunks[1].count, slice.ids!!.size)
                    val r = CarLibrary.fetch(c, "artists", CarLibrary.artistSort("name"), p, browseSettings())
                    assertNotNull(r.ids)
                    val top = CarLibrary.fetch(c, "albums", CarLibrary.albumSort("mostPlayed"), p, browseSettings())
                    assertEquals(minOf(top.threshold, top.totalCount), top.ids!!.size)
                    val bad = runCatching { c.callAsync("/browse/carlibrary/albums", CarLibrary.request("nope", p, browseSettings())) }.exceptionOrNull()
                    assertEquals(400, (bad as CoreException).code)
                }
            }
        }
    }
}
