package codes.noa.arc.proto

import kotlinx.serialization.Serializable
import okhttp3.OkHttpClient
import okhttp3.Request
import java.io.IOException
import java.io.InputStream
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.util.Base64
import java.util.zip.CRC32
import java.util.zip.Inflater

/**
 * The hex literals of ARC's `libapp.so` that can be the app constants (doc 14.1), from Roon's public APK.
 * Which is which is settled by use ([ConstantsResolver]); the order here is the file order, a hint only.
 */
@Serializable
data class ConstantCandidates(
    val url: String, val etag: String? = null, val libCrc: Long = 0,
    /** Distinct standalone 32-char lowercase hex runs (keyId candidates), file order. */
    val ids: List<String> = emptyList(),
    /** Distinct standalone 64-char lowercase hex runs (the four keys), file order. */
    val keys: List<String> = emptyList(),
)

class ApkCancelled : IOException("cancelled")
class ApkException(msg: String) : IOException(msg)

/**
 * Range reads of the public APK (doc 14.1): the ZIP end record, the central directory, then one `lib/<abi>/libapp.so`,
 * inflated and scanned as it streams in (the library is never held whole), size and CRC-32 checked at the end.
 * [client] is a normal system-trust client (never the Core-pinned one).
 */
class ApkKeys(private val client: OkHttpClient) {
    private class Range(val bytes: ByteArray, val etag: String?)

    private fun get(url: String, range: String): Range {
        val req = Request.Builder().url(url).header("Range", "bytes=$range").header("User-Agent", "arc-client").build()
        client.newCall(req).execute().use { r ->
            if (r.code != 206 && r.code != 200) throw ApkException("APK download: HTTP ${r.code}")
            return Range(r.body.bytes(), r.header("ETag"))
        }
    }

    /** `HEAD`: the APK's current ETag (to tell whether the cached candidates still describe it). */
    fun etag(url: String): String? =
        client.newCall(Request.Builder().url(url).head().header("User-Agent", "arc-client").build()).execute().use { r ->
            if (!r.isSuccessful) throw ApkException("APK check: HTTP ${r.code}")
            r.header("ETag")
        }

    /**
     * Fetches the candidates. [progress] gets (compressed bytes read, compressed size) of libapp.so; [cancelled] is
     * checked between chunks and ends the download with [ApkCancelled].
     */
    fun fetch(url: String, progress: (Long, Long) -> Unit = { _, _ -> }, cancelled: () -> Boolean = { false }): ConstantCandidates {
        val tail = get(url, "-$EOCD_SEARCH")
        val t = tail.bytes
        var i = t.size - 22
        while (i >= 0 && !(t[i] == 0x50.toByte() && t[i + 1] == 0x4b.toByte() && t[i + 2] == 5.toByte() && t[i + 3] == 6.toByte())) i--
        if (i < 0) throw ApkException("APK: no ZIP end record")
        val eocd = ByteBuffer.wrap(t, i, 22).order(ByteOrder.LITTLE_ENDIAN)
        val count = eocd.getShort(i + 10).toInt() and 0xffff
        val cdSize = eocd.getInt(i + 12).toLong() and 0xffffffffL
        val cdOff = eocd.getInt(i + 16).toLong() and 0xffffffffL
        if (cancelled()) throw ApkCancelled()
        val cd = ByteBuffer.wrap(get(url, "$cdOff-${cdOff + cdSize - 1}").bytes).order(ByteOrder.LITTLE_ENDIAN)
        class Entry(val method: Int, val crc: Long, val csize: Long, val usize: Long, val off: Long)
        val entries = HashMap<String, Entry>()
        var p = 0
        repeat(count) {
            if (cd.getInt(p) != 0x02014b50) throw ApkException("APK: bad central directory")
            val nlen = cd.getShort(p + 28).toInt() and 0xffff; val xlen = cd.getShort(p + 30).toInt() and 0xffff; val clen = cd.getShort(p + 32).toInt() and 0xffff
            val name = String(cd.array(), p + 46, nlen, Charsets.UTF_8)
            entries[name] = Entry(cd.getShort(p + 10).toInt() and 0xffff, cd.getInt(p + 16).toLong() and 0xffffffffL,
                cd.getInt(p + 20).toLong() and 0xffffffffL, cd.getInt(p + 24).toLong() and 0xffffffffL, cd.getInt(p + 42).toLong() and 0xffffffffL)
            p += 46 + nlen + xlen + clen
        }
        val name = ABIS.firstOrNull { it in entries } ?: throw ApkException("APK: no libapp.so")
        val e = entries.getValue(name)
        if (e.method != 0 && e.method != 8) throw ApkException("APK: unsupported compression ${e.method}")
        val lh = ByteBuffer.wrap(get(url, "${e.off}-${e.off + 29}").bytes).order(ByteOrder.LITTLE_ENDIAN)
        val dataOff = e.off + 30 + (lh.getShort(26).toInt() and 0xffff) + (lh.getShort(28).toInt() and 0xffff)
        if (cancelled()) throw ApkCancelled()

        val scan = HexScanner(); val crc = CRC32(); var total = 0L
        val req = Request.Builder().url(url).header("Range", "bytes=$dataOff-${dataOff + e.csize - 1}").header("User-Agent", "arc-client").build()
        client.newCall(req).execute().use { r ->
            if (r.code != 206) throw ApkException("APK download: HTTP ${r.code}")
            val input: InputStream = r.body.byteStream()
            val inf = if (e.method == 8) Inflater(true) else null
            val buf = ByteArray(64 * 1024); val out = ByteArray(256 * 1024); var read = 0L
            fun take(b: ByteArray, n: Int) { crc.update(b, 0, n); scan.feed(b, n); total += n }
            try {
                while (true) {
                    if (cancelled()) throw ApkCancelled()
                    val n = input.read(buf); if (n < 0) break
                    read += n; progress(read, e.csize)
                    if (inf == null) { take(buf, n); continue }
                    inf.setInput(buf, 0, n)
                    while (!inf.needsInput() && !inf.finished()) { val k = inf.inflate(out); if (k > 0) take(out, k) else if (inf.needsDictionary()) throw ApkException("APK: bad DEFLATE data") else break }
                    if (inf.finished()) break
                }
                if (inf != null) while (!inf.finished()) { val k = inf.inflate(out); if (k == 0) break; take(out, k) }
            } finally { inf?.end() }
        }
        scan.finish()
        if (total != e.usize || crc.value != e.crc) throw ApkException("APK: libapp.so failed its size or CRC check")
        return ConstantCandidates(url, tail.etag, e.crc, scan.ids.toList(), scan.keys.toList())
    }

    /**
     * Standalone lowercase hex runs of exactly 32 and 64 characters: `(?<![0-9A-Fa-f])[0-9a-f]{N}(?![0-9A-Fa-f])`
     * (doc 14.1). A run touching more hex, or holding uppercase hex, is not a candidate. Works across chunk borders.
     */
    class HexScanner {
        val ids = LinkedHashSet<String>(); val keys = LinkedHashSet<String>()
        private val run = StringBuilder(); private var len = 0; private var upper = false
        fun feed(b: ByteArray, n: Int) {
            for (j in 0 until n) {
                val c = b[j].toInt() and 0xff
                val lowerHex = c in 0x30..0x39 || c in 0x61..0x66
                val upperHex = c in 0x41..0x46
                if (lowerHex || upperHex) {
                    if (upperHex) upper = true
                    if (len < 65) run.append(c.toChar())
                    len++
                } else end()
            }
        }
        private fun end() {
            if (!upper && len == 32) ids += run.toString() else if (!upper && len == 64) keys += run.toString()
            run.setLength(0); len = 0; upper = false
        }
        fun finish() = end()
        fun scan(b: ByteArray): HexScanner { feed(b, b.size); finish(); return this }
    }

    companion object {
        const val PRODUCTION_URL = "https://download.roonlabs.net/builds/RoonARC.apk"
        const val EARLY_ACCESS_URL = "https://download.roonlabs.net/builds/earlyaccess/RoonARC.apk"
        /** End record (22 bytes) plus the longest possible comment. */
        const val EOCD_SEARCH = 65557
        val ABIS = listOf("lib/arm64-v8a/libapp.so", "lib/x86_64/libapp.so", "lib/armeabi-v7a/libapp.so")
    }
}

/** Where resolved constants and the APK candidates are kept (encrypted on Android). Values never go to logs. */
interface ConstantsCache {
    var constants: AppConstants?
    var candidates: ConstantCandidates?
}

class MemoryConstantsCache(override var constants: AppConstants? = null, override var candidates: ConstantCandidates? = null) : ConstantsCache

/**
 * Candidates from the cache, or fetched from [url]. With `refresh`, the cached constants were refused (arcv2 403) or the
 * user asked: the APK is checked again (a HEAD for its ETag) and downloaded only when it changed or [force] is set.
 */
class ApkConstantsSource(
    private val keys: ApkKeys, private val cache: ConstantsCache, private val url: () -> String,
    private val progress: (Long, Long) -> Unit = { _, _ -> }, private val cancelled: () -> Boolean = { false },
) {
    fun candidates(refresh: Boolean = false, force: Boolean = false): ConstantCandidates {
        val u = url()
        val cached = cache.candidates?.takeIf { it.url == u && it.keys.isNotEmpty() }
        if (cached != null && !refresh && !force) return cached
        if (cached != null && !force && cached.etag != null && runCatching { keys.etag(u) }.getOrNull() == cached.etag) return cached
        return keys.fetch(u, progress, cancelled).also { cache.candidates = it }
    }
}

/**
 * Doc 14.2: which candidate is which, by use. (signKey, keyId) pairs sign the real arcv2 grant until it is not 403
 * (observed order first, so normally one call); any status other than 200/401/403 stops. entitlementKey is the remaining
 * key that opens the entitlement box; serverKeypairA/B are the order that opens a Core keypair field.
 */
class ConstantsResolver(private val http: HttpClients) {
    data class Resolved(val constants: AppConstants, val grant: CloudClient.Grant, val arcv2Calls: Int)

    private fun <T> hintFirst(xs: List<T>, i: Int): List<T> {
        val k = if (i < 0) xs.size + i else i
        return if (k in xs.indices) listOf(xs[k]) + xs.filterIndexed { j, _ -> j != k } else xs
    }

    fun resolve(c: ConstantCandidates, mobileId: String, accountToken: String, userId: String): Resolved {
        if (c.ids.isEmpty() || c.keys.size < 4) throw ApkException("APK: not enough key candidates (${c.ids.size} ids, ${c.keys.size} keys)")
        val kp = Sodium.keypair(); var calls = 0
        var found: Triple<String, String, GrantResponse>? = null
        loop@ for (sign in hintFirst(c.keys, 2)) for (kid in hintFirst(c.ids, -1)) {
            calls++
            try {
                val g = CloudClient(http, AppConstants(kid, sign, "", "", "")).grantResponse(mobileId, accountToken, userId, kp)
                found = Triple(kid, sign, g); break@loop
            } catch (e: CloudException) { if (e.code != 401 && e.code != 403) throw e }
        }
        val (kid, sign, g) = found ?: throw ApkException("no keyId/signKey pair was accepted by the Roon cloud")
        val box = Base64.getDecoder().decode(g.mobileAppEntitlement)
        var ent: Entitlement? = null; var entKey: String? = null
        for (k in c.keys) {
            if (k == sign) continue
            val e = runCatching { ArcJson.decodeFromString(Entitlement.serializer(), Sodium.boxOpen(box, k.hexToBytes(), kp.secretKey).decodeToString()) }.getOrNull()
            if (e != null) { ent = e; entKey = k; break }
        }
        if (ent == null || entKey == null) throw ApkException("no candidate opened the entitlement")
        val rest = c.keys.filter { it != sign && it != entKey }
        val partial = AppConstants(kid, sign, "", "", entKey)
        val se = g.servicesEntitlement ?: throw ApkException("arcv2 gave no servicesEntitlement")
        val cloud = CloudClient(http, partial)
        var ab: Pair<String, String>? = null
        for (core in cloud.discover(se)) {
            val raw = try { cloud.keypairResponse(se, core.coreId) } catch (e: CloudException) { if (e.code == 404 || e.code == 403) continue else throw e }
            val field = raw.receiveKey.publicKey?.hexToBytes() ?: continue
            outer@ for (a in rest) for (b in rest) {
                if (a == b) continue
                if (runCatching { Sodium.boxOpen(field, a.hexToBytes(), b.hexToBytes()) }.isSuccess) { ab = a to b; break@outer }
            }
            if (ab != null) break
        }
        val (a, b) = ab ?: throw ApkException("the keypair did not open with the remaining candidates (is a Roon Server online?)")
        return Resolved(AppConstants(kid, sign, a, b, entKey).validate(), CloudClient.Grant(g, ent, kp), calls)
    }
}
