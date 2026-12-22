package codes.noa.arc.proto

import org.junit.Assert.assertEquals
import org.junit.Test
import java.time.ZoneOffset
import java.time.ZonedDateTime

class SignerTest {
    private val constants = AppConstants(
        keyId = "0123456789abcdef0123456789abcdef",
        signKey = (0 until 32).joinToString("") { "%02x".format(it) },
        serverKeypairA = "00".repeat(32), serverKeypairB = "00".repeat(32), entitlementKey = "00".repeat(32),
    )

    // Vectors computed with the reference libsodium (python ctypes crypto_auth), same inputs.
    @Test fun postVector() {
        val body = """{"mobileId":"0123456789abcdef","trackId":"50:9:1","quality":"original","deviceTakeover":"allow"}""".toByteArray()
        assertEquals("f0b07799508f06b478295c971cb5022ec203d716", RoonSigner.sha1Hex(body))
        val h = RoonSigner(constants).headers("POST", "/2/arc/00000000-1111-4222-8333-444444444444/playbackuri", body,
            "application/json", "svc", date = "Fri, 11 Dec 2026 08:31:47 GMT")
        assertEquals("ROONv1 0123456789abcdef0123456789abcdef:svc:atiZTeqyeRoES7FPpMgY9b+JGF/8D+74bm1k+Jx5DbY=", h["Authorization"])
        assertEquals("Fri, 11 Dec 2026 08:31:47 GMT", h["Roon-Date"])
    }

    @Test fun getVectorWithQueryAndEmptyToken() {
        val s = RoonSigner(constants)
        assertEquals("GET\nda39a3ee5e6b4b0d3255bfef95601890afd80709\n\nFri, 01 Jan 2027 00:00:00 GMT\n/2/arc/discover?refresh=true",
            s.stringToSign("GET", ByteArray(0), "", "Fri, 01 Jan 2027 00:00:00 GMT", "/2/arc/discover?refresh=true"))
        val h = s.headers("GET", "/2/arc/discover?refresh=true", ByteArray(0), "", "", date = "Fri, 01 Jan 2027 00:00:00 GMT")
        assertEquals("ROONv1 0123456789abcdef0123456789abcdef::rHaDvTp+R9nZgucfatKuxx8ZRY3kQmV8PSu9CQkFC10=", h["Authorization"])
    }

    @Test fun dateIsZeroPaddedEnglishGmt() {
        val t = ZonedDateTime.of(2027, 1, 1, 9, 5, 3, 0, ZoneOffset.ofHours(9))
        java.util.Locale.setDefault(java.util.Locale.KOREA)
        try { assertEquals("Fri, 01 Jan 2027 00:05:03 GMT", RoonSigner.httpDate(t)) } finally { java.util.Locale.setDefault(java.util.Locale.US) }
    }

    @Test fun ssoChallengeIsUrlSafeUnpadded() {
        // sha256("abc") = ba7816bf..., base64url without padding
        assertEquals("ungWv48Bz-pBQUDeXa4iI7ADYaOWF3qctBD_YfIAFa0", Sso.challenge("abc"))
        assertEquals("the-code", Sso.codeFromCallback("roonarc://login?code=the-code"))
        assertEquals(null, Sso.codeFromCallback("https://example.invalid/?code=x"))
    }
}
