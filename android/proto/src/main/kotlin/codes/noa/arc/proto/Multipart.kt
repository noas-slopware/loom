package codes.noa.arc.proto

import okio.Buffer
import okio.BufferedSource
import okio.ByteString.Companion.encodeUtf8
import java.io.EOFException
import java.io.IOException

/** One raw multipart part: headers (case preserved, looked up case-insensitively) and the body bytes. */
class RawPart(val headers: Map<String, String>, val body: ByteArray) {
    fun header(name: String): String? = headers.entries.firstOrNull { it.key.equals(name, true) }?.value
}

/**
 * Streaming parser for the Core's `Multipart/Related` pages (doc 3.4, 11.3).
 *
 * Layout: `--B` first (no leading CRLF), then for each part `\r\n<headers>\r\n\r\n<body>\r\n--B`, and finally `--`.
 * The Core sends no chunk terminator and does not close after the final `--`, so this parser never asks the
 * source for a byte past that point: after each boundary it requests exactly two bytes and stops on `--`.
 */
class MultipartParser(private val source: BufferedSource, boundary: String) {
    private val open = "--$boundary".encodeUtf8()
    private val sep = "\r\n--$boundary".encodeUtf8()
    private val crlf2 = "\r\n\r\n".encodeUtf8()
    private var started = false
    var finished = false
        private set

    /** Next part, or null after the closing `--`. Throws [IOException] if the stream ends early. */
    fun next(): RawPart? {
        if (finished) return null
        if (!started) {
            source.require(open.size.toLong())
            if (source.readByteString(open.size.toLong()) != open) throw IOException("multipart stream does not start with the boundary")
            started = true
        }
        source.require(2)
        if (source.buffer[0] == '-'.code.toByte() && source.buffer[1] == '-'.code.toByte()) {
            source.skip(2); finished = true; return null
        }
        val hEnd = source.indexOf(crlf2)
        if (hEnd < 0) throw EOFException("multipart headers not terminated")
        val headerText = source.readUtf8(hEnd); source.skip(crlf2.size.toLong())
        val headers = LinkedHashMap<String, String>()
        headerText.removePrefix("\r\n").split("\r\n").forEach { l ->
            val i = l.indexOf(':'); if (i > 0) headers[l.substring(0, i).trim()] = l.substring(i + 1).trim()
        }
        val bEnd = source.indexOf(sep)
        if (bEnd < 0) throw EOFException("multipart part not terminated")
        val body = source.readByteArray(bEnd); source.skip(sep.size.toLong())
        return RawPart(headers, body)
    }

    companion object {
        fun boundaryOf(contentType: String): String? =
            Regex("boundary=\"?([^\";]+)\"?", RegexOption.IGNORE_CASE).find(contentType)?.groupValues?.get(1)?.trim()

        /** Convenience for tests and small inputs. */
        fun parseAll(bytes: ByteArray, boundary: String): List<RawPart> {
            val p = MultipartParser(Buffer().write(bytes), boundary)
            return generateSequence { p.next() }.toList()
        }
    }
}
