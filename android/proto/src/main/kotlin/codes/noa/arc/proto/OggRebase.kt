package codes.noa.arc.proto

/**
 * The Core's HLS segments are standalone Ogg streams (own headers) but their granule positions continue from the
 * previous segment: segment 1 of an Opus transcode starts at granule 526392 (= 478080 + 48312), not 48312.
 * A player that treats each segment as its own file then computes segment k's duration as (k+1) x 9.96 s and maps
 * seek times wrongly. This rewrites every audio page's granule to start from the segment's own beginning and fixes
 * the page CRC, so each segment really is a standalone stream.
 */
object OggRebase {
    private val CRC = IntArray(256).also { t ->
        for (i in 0 until 256) {
            var r = i shl 24
            repeat(8) { r = if (r and 0x80000000.toInt() != 0) (r shl 1) xor 0x04C11DB7 else r shl 1 }
            t[i] = r
        }
    }

    fun crc(page: ByteArray, off: Int, len: Int): Int {
        var c = 0
        for (i in off until off + len) {
            val b = if (i - off in 22..25) 0 else page[i].toInt() and 0xff
            c = (c shl 8) xor CRC[((c ushr 24) xor b) and 0xff]
        }
        return c
    }

    private fun le64(b: ByteArray, o: Int): Long { var v = 0L; for (i in 7 downTo 0) v = (v shl 8) or (b[o + i].toLong() and 0xff); return v }
    private fun put64(b: ByteArray, o: Int, v: Long) { for (i in 0 until 8) b[o + i] = (v ushr (8 * i)).toByte() }
    private fun put32(b: ByteArray, o: Int, v: Int) { for (i in 0 until 4) b[o + i] = (v ushr (8 * i)).toByte() }

    /** Granule rate of the stream: 48000 for Opus, the STREAMINFO sample rate for Ogg FLAC, null if unknown. */
    fun granuleRate(data: ByteArray): Int? {
        if (data.size < 64 || !(data[0] == 'O'.code.toByte() && data[1] == 'g'.code.toByte())) return null
        val body = 27 + (data[26].toInt() and 0xff)
        fun at(s: String) = data.size >= body + s.length && String(data, body, s.length, Charsets.ISO_8859_1) == s
        if (at("OpusHead")) return 48000
        if (data.size > body + 30 && data[body] == 0x7f.toByte() && String(data, body + 1, 4, Charsets.ISO_8859_1) == "FLAC") {
            val p = body + 27 // 0x7F "FLAC" major minor nHeaders(2) "fLaC" blockHeader(4) + 10 bytes into STREAMINFO
            return ((data[p].toInt() and 0xff) shl 12) or ((data[p + 1].toInt() and 0xff) shl 4) or ((data[p + 2].toInt() and 0xff) ushr 4)
        }
        return null
    }

    /**
     * Subtracts [offsetSeconds] (the segment's start time in the playlist) from every positive granule, in place on a copy.
     * Returns the input unchanged when it is not a recognised Ogg Opus/FLAC stream or the offset is 0.
     */
    fun rebase(data: ByteArray, offsetSeconds: Double): ByteArray {
        if (offsetSeconds <= 0.0) return data
        val rate = granuleRate(data) ?: return data
        val shift = Math.round(offsetSeconds * rate)
        // The Core's segments restart their granules (first audio page near one page of samples). Only a segment whose
        // granules continue from the previous one (first audio granule at or past the offset) needs rebasing; touching a
        // restarted segment would make its granules non-monotonic.
        val firstAudio = granules(data).firstOrNull { it > 0 } ?: return data
        if (firstAudio < shift) return data
        val out = data.copyOf()
        var p = 0
        while (p + 27 <= out.size && out[p] == 'O'.code.toByte() && out[p + 1] == 'g'.code.toByte() && out[p + 2] == 'g'.code.toByte() && out[p + 3] == 'S'.code.toByte()) {
            val nseg = out[p + 26].toInt() and 0xff
            if (p + 27 + nseg > out.size) break
            var len = 27 + nseg
            for (i in 0 until nseg) len += out[p + 27 + i].toInt() and 0xff
            if (p + len > out.size) break
            val g = le64(out, p + 6)
            if (g > 0) {
                put64(out, p + 6, g - shift)
                put32(out, p + 22, crc(out, p, len))
            }
            p += len
        }
        return out
    }

    /** Test helper: add [shift] to every audio page's granule (fixes CRCs), to build a "continuing" segment. */
    internal fun shiftForTest(data: ByteArray, shift: Long): ByteArray {
        val out = data.copyOf(); var p = 0
        while (p + 27 <= out.size && out[p] == 'O'.code.toByte()) {
            val nseg = out[p + 26].toInt() and 0xff
            var len = 27 + nseg
            for (i in 0 until nseg) len += out[p + 27 + i].toInt() and 0xff
            val g = le64(out, p + 6)
            if (g > 0) { put64(out, p + 6, g + shift); put32(out, p + 22, crc(out, p, len)) }
            p += len
        }
        return out
    }

    /** Granule of every page, for tests and diagnostics. */
    fun granules(data: ByteArray): List<Long> {
        val r = ArrayList<Long>(); var p = 0
        while (p + 27 <= data.size && data[p] == 'O'.code.toByte()) {
            val nseg = data[p + 26].toInt() and 0xff
            var len = 27 + nseg; for (i in 0 until nseg) len += data[p + 27 + i].toInt() and 0xff
            r += le64(data, p + 6); p += len
        }
        return r
    }

    fun crcOk(data: ByteArray): Boolean {
        var p = 0
        while (p + 27 <= data.size && data[p] == 'O'.code.toByte()) {
            val nseg = data[p + 26].toInt() and 0xff
            var len = 27 + nseg; for (i in 0 until nseg) len += data[p + 27 + i].toInt() and 0xff
            val stored = (0 until 4).fold(0) { acc, i -> acc or ((data[p + 22 + i].toInt() and 0xff) shl (8 * i)) }
            if (stored != crc(data, p, len)) return false
            p += len
        }
        return true
    }
}
