package codes.noa.arc.proto

import kotlinx.serialization.json.jsonObject
import kotlinx.serialization.json.jsonPrimitive
import okio.Buffer
import okio.Source
import okio.Timeout
import okio.buffer
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.ByteArrayOutputStream
import java.io.IOException
import java.util.zip.GZIPOutputStream

class MultipartTest {
    private val b = "0123456789abcdef0123456789abcdef"
    private val kp = Sodium.keypair()

    private fun gz(s: String) = ByteArrayOutputStream().also { GZIPOutputStream(it).use { g -> g.write(s.toByteArray()) } }.toByteArray()

    /** Exactly the Core's byte layout (doc 3.4), as in mockarc.frag_stream. */
    private fun stream(parts: List<Triple<String, String?, String?>>): List<ByteArray> {
        val out = ArrayList<ByteArray>(); out += "--$b".toByteArray()
        for ((type, id, json) in parts) {
            val h = mutableListOf("X-Roonlabs-Fragment-Type: $type"); id?.let { h += "X-Roonlabs-Fragment-Id: $it" }
            h += "Content-Encoding: gzip"; var body = ByteArray(0)
            if (json != null) { h += "Content-Type: application/json"; h += "X-RoonMobile-Keypair-Id: k"; body = Sodium.seal(gz(json), kp.publicKey) }
            out += ("\r\n" + h.joinToString("\r\n") + "\r\n\r\n").toByteArray() + body + "\r\n--$b".toByteArray()
        }
        out += "--".toByteArray()
        return out
    }

    /** Hands out one chunk per read, like the chunked body, and throws if asked for anything after the last chunk. */
    private class ChunkSource(chunks: List<ByteArray>) : Source {
        private val q = ArrayDeque(chunks)
        var overread = false
        override fun read(sink: Buffer, byteCount: Long): Long {
            val c = q.removeFirstOrNull() ?: run { overread = true; throw IOException("read past the closing boundary (the Core would stall here)") }
            sink.write(c); return c.size.toLong()
        }
        override fun timeout() = Timeout.NONE
        override fun close() {}
    }

    @Test fun parsesPartsAndStopsAtClosingBoundaryWithoutTerminator() {
        val chunks = stream(listOf(
            Triple("object.album", "47:9:1", """{"albumId":"47:9:1","title":"A"}"""),
            Triple("Empty", null, null),
            Triple("page.album.info", null, """{"albumId":"47:9:1","labels":["L"]}"""),
        ))
        val src = ChunkSource(chunks)
        val p = MultipartParser(src.buffer(), b)
        val frags = generateSequence { p.next() }.map { FragmentDecoder.decode(it, kp.publicKey, kp.secretKey) }.toList()
        assertEquals(3, frags.size)
        assertEquals("object.album", frags[0].type); assertEquals("47:9:1", frags[0].id)
        assertEquals("A", frags[0].value!!.jsonObject["title"]!!.jsonPrimitive.content)
        assertTrue(frags[1].isEmpty)
        assertEquals("page.album.info", frags[2].type)
        assertTrue(p.finished); assertTrue(!src.overread)
        assertNull(p.next())
    }

    @Test fun splitAcrossTinyChunks() {
        val all = stream(listOf(Triple("page.home.daily_picks", null, """{"boxes":[]}"""))).reduce { a, c -> a + c }
        val tiny = all.toList().chunked(3).map { it.toByteArray() }
        val src = ChunkSource(tiny)
        val p = MultipartParser(src.buffer(), b)
        val parts = generateSequence { p.next() }.toList()
        assertEquals(1, parts.size); assertTrue(p.finished); assertTrue(!src.overread)
    }

    @Test fun truncatedStreamFails() {
        val chunks = stream(listOf(Triple("x", null, """{}"""))).dropLast(1) + listOf("\r\n".toByteArray())
        val p = MultipartParser(ChunkSource(chunks).buffer(), b)
        p.next()
        var failed = false
        try { p.next() } catch (e: IOException) { failed = true }
        assertTrue(failed)
    }

    @Test fun boundaryFromHeader() {
        assertEquals(b, MultipartParser.boundaryOf("Multipart/Related; boundary=$b"))
    }
}
