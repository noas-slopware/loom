package codes.noa.arc.proto

import kotlinx.coroutines.runBlocking
import org.junit.AfterClass
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertTrue
import org.junit.Assert.fail
import org.junit.BeforeClass
import org.junit.FixMethodOrder
import org.junit.Test
import org.junit.runners.MethodSorters

/**
 * App constants from the public APK (doc 14), against the mock's stand-in APK: its literals are in another order than the
 * real APK's and come with decoys, so only identification by use passes. Values are never printed: assertions compare
 * them without putting them in a message.
 */
@FixMethodOrder(MethodSorters.NAME_ASCENDING)
class ApkConstantsTest {
    companion object {
        lateinit var mock: MockArc
        val cache = MemoryConstantsCache()
        @BeforeClass @JvmStatic fun start() { mock = MockArc() }
        @AfterClass @JvmStatic fun stop() { mock.close() }
        fun apkGets() = mock.requestLog().lines().count { it.contains("GET /builds/RoonARC.apk") }
        fun apkHeads() = mock.requestLog().lines().count { it.contains("HEAD /builds/RoonARC.apk") }
        fun same(a: AppConstants?, b: AppConstants) = a != null && a.keyId == b.keyId && a.signKey == b.signKey &&
            a.entitlementKey == b.entitlementKey && a.serverKeypairA == b.serverKeypairA && a.serverKeypairB == b.serverKeypairB
    }

    private fun session(store: StateStore = MemoryStateStore(), constants: AppConstants? = null, progress: (Long, Long) -> Unit = { _, _ -> }): ArcSession {
        val http = HttpClients(mock.netConfig())
        val src = ApkConstantsSource(ApkKeys(http.public), cache, { mock.apkUrl }, progress)
        return ArcSession(http, constants, store, constantsSource = src, onConstants = { cache.constants = it })
    }

    private fun loginAndConnect(s: ArcSession) {
        s.beginLogin(); s.finishLogin("mock")
        s.discover(); s.selectCore(mock.coreId)
        runBlocking { s.connect() }
        assertTrue(s.profiles().any { it.profileId == mock.profileId })
    }

    @Test fun a_scannerTakesOnlyStandaloneLowercaseRuns() {
        val k = "0123456789abcdef".repeat(4); val id = "fedcba9876543210".repeat(2)
        val blob = ("xx$k\u0000$id;" + "A$k " + "${k}0 " + k.uppercase() + " " + "$id-$k").toByteArray()
        val one = ApkKeys.HexScanner().scan(blob)
        assertEquals(listOf(id), one.ids.toList()); assertEquals(listOf(k), one.keys.toList())
        // Same result when the bytes arrive in pieces that split the runs.
        val parts = ApkKeys.HexScanner()
        blob.toList().chunked(7).forEach { c -> parts.feed(c.toByteArray(), c.size) }; parts.finish()
        assertEquals(one.ids, parts.ids); assertEquals(one.keys, parts.keys)
    }

    @Test fun b_freshSessionLogsInWithOnlyTheApkUrl() {
        var last = 0L to 0L
        val s = session(progress = { d, t -> last = d to t })
        assertFalse(apkGets() > 0)
        loginAndConnect(s)
        assertTrue("resolved constants are the mock's own", same(cache.constants, mock.constants))
        assertTrue("the session uses them", same(s.constants, mock.constants))
        val c = cache.candidates!!
        assertEquals(4, c.keys.size); assertEquals(2, c.ids.size)
        assertNotNull(c.etag)
        assertTrue("progress reached the compressed size", last.first == last.second && last.second > 0)
        // Range reads only: end record, central directory, local header, the library itself.
        assertEquals(4, apkGets())
    }

    @Test fun c_cachedConstantsNeedNoSecondFetch() {
        val before = apkGets()
        val s = session(constants = cache.constants)
        loginAndConnect(s)
        assertEquals(before, apkGets())
        // The source answers from the cache too.
        val src = ApkConstantsSource(ApkKeys(HttpClients(mock.netConfig()).public), cache, { mock.apkUrl })
        assertTrue("answered from the cache", cache.candidates == src.candidates())
        assertEquals(before, apkGets())
    }

    @Test fun d_refusedConstantsAreResolvedAgainWithoutRedownload() {
        val good = cache.constants!!
        val decoy = cache.candidates!!.ids.first { it != good.keyId }
        val stale = good.copy(keyId = decoy)
        val gets = apkGets(); val heads = apkHeads()
        val s = session(constants = stale)
        loginAndConnect(s)
        assertTrue(same(s.constants, mock.constants)); assertTrue(same(cache.constants, mock.constants))
        assertEquals("ETag unchanged: candidates reused", gets, apkGets())
        assertEquals(heads + 1, apkHeads())
        assertTrue("the stale keyId got 403 first", mock.requestLog().lines().any { it.contains("/1/auth/arcv2") && it.contains(" 403 ") })
    }

    @Test fun e_cancelStopsTheDownload() {
        val keys = ApkKeys(HttpClients(mock.netConfig()).public)
        var chunks = 0
        try { keys.fetch(mock.apkUrl, progress = { _, _ -> chunks++ }, cancelled = { chunks > 0 }); fail("not cancelled") }
        catch (_: ApkCancelled) {}
        val full = keys.fetch(mock.apkUrl)
        assertTrue("same candidates after a cancelled try", cache.candidates!!.keys.toSet() == full.keys.toSet())
    }

    @Test fun f_searchByUseWhenTheOrderHintIsWrong() {
        // The stand-in APK happens to match the observed-order hint (signKey third, keyId last), so reverse the lists to
        // make the arcv2 search run: wrong pairs answer 403 until the right one is found.
        val c = cache.candidates!!
        val st = MemoryStateStore(); val http = HttpClients(mock.netConfig())
        val s = ArcSession(http, null, st); s.beginLogin(); s.accountLogin("mock")
        val r = ConstantsResolver(http).resolve(c.copy(ids = c.ids.reversed(), keys = c.keys.reversed()), s.state.mobileId, s.state.accountToken!!, s.state.userId!!)
        assertTrue("took more than one arcv2 call (${r.arcv2Calls})", r.arcv2Calls > 1)
        assertTrue(same(r.constants, mock.constants))
    }
}
