package codes.noa.arc.proto

import com.sun.jna.Library
import com.sun.jna.Native

/**
 * Thin libsodium binding over JNA. On Android the library comes from lazysodium-android's bundled
 * libsodium.so; on the JVM (tests) from the system (jna.library.path or the default search path).
 */
internal interface SodiumLib : Library {
    fun sodium_init(): Int
    fun crypto_box_keypair(pk: ByteArray, sk: ByteArray): Int
    fun crypto_box_seal(c: ByteArray, m: ByteArray, mlen: Long, pk: ByteArray): Int
    fun crypto_box_seal_open(m: ByteArray, c: ByteArray, clen: Long, pk: ByteArray, sk: ByteArray): Int
    fun crypto_box_easy(c: ByteArray, m: ByteArray, mlen: Long, n: ByteArray, pk: ByteArray, sk: ByteArray): Int
    fun crypto_box_open_easy(m: ByteArray, c: ByteArray, clen: Long, n: ByteArray, pk: ByteArray, sk: ByteArray): Int
    fun crypto_auth(out: ByteArray, m: ByteArray, mlen: Long, k: ByteArray): Int
    fun randombytes_buf(buf: ByteArray, size: Long)
}

class SodiumException(msg: String) : Exception(msg)

object Sodium {
    const val SEALBYTES = 48
    const val NONCEBYTES = 24
    const val MACBYTES = 16
    const val KEYBYTES = 32

    private val lib: SodiumLib by lazy {
        val l = Native.load(System.getProperty("arc.sodium.lib") ?: "sodium", SodiumLib::class.java)
        check(l.sodium_init() >= 0) { "sodium_init failed" }
        l
    }

    data class KeyPair(val publicKey: ByteArray, val secretKey: ByteArray)

    fun keypair(): KeyPair {
        val pk = ByteArray(KEYBYTES); val sk = ByteArray(KEYBYTES)
        check(lib.crypto_box_keypair(pk, sk) == 0)
        return KeyPair(pk, sk)
    }

    fun seal(m: ByteArray, pk: ByteArray): ByteArray {
        val c = ByteArray(m.size + SEALBYTES)
        if (lib.crypto_box_seal(c, m, m.size.toLong(), pk) != 0) throw SodiumException("crypto_box_seal failed")
        return c
    }

    fun sealOpen(c: ByteArray, pk: ByteArray, sk: ByteArray): ByteArray {
        if (c.size < SEALBYTES) throw SodiumException("sealed box too short")
        val m = ByteArray(c.size - SEALBYTES)
        if (lib.crypto_box_seal_open(m, c, c.size.toLong(), pk, sk) != 0) throw SodiumException("crypto_box_seal_open failed")
        return m
    }

    /** `nonce(24) || crypto_box_easy ciphertext`, as the cloud sends keypair and entitlement fields. */
    fun boxOpen(nonceAndCipher: ByteArray, pk: ByteArray, sk: ByteArray): ByteArray {
        if (nonceAndCipher.size < NONCEBYTES + MACBYTES) throw SodiumException("box too short")
        val n = nonceAndCipher.copyOfRange(0, NONCEBYTES)
        val c = nonceAndCipher.copyOfRange(NONCEBYTES, nonceAndCipher.size)
        val m = ByteArray(c.size - MACBYTES)
        if (lib.crypto_box_open_easy(m, c, c.size.toLong(), n, pk, sk) != 0) throw SodiumException("crypto_box_open_easy failed")
        return m
    }

    /** Test helper: the sending side of [boxOpen]. */
    fun box(m: ByteArray, pk: ByteArray, sk: ByteArray): ByteArray {
        val n = ByteArray(NONCEBYTES).also { lib.randombytes_buf(it, NONCEBYTES.toLong()) }
        val c = ByteArray(m.size + MACBYTES)
        check(lib.crypto_box_easy(c, m, m.size.toLong(), n, pk, sk) == 0)
        return n + c
    }

    /** crypto_auth = HMAC-SHA-512-256, 32-byte key, 32-byte tag. */
    fun auth(m: ByteArray, key: ByteArray): ByteArray {
        require(key.size == KEYBYTES) { "crypto_auth key must be 32 bytes" }
        val out = ByteArray(32)
        check(lib.crypto_auth(out, m, m.size.toLong(), key) == 0)
        return out
    }
}

fun ByteArray.toHex(): String = joinToString("") { "%02x".format(it) }
fun String.hexToBytes(): ByteArray {
    val s = trim().replace(":", "")
    require(s.length % 2 == 0) { "odd hex length" }
    return ByteArray(s.length / 2) { s.substring(it * 2, it * 2 + 2).toInt(16).toByte() }
}
