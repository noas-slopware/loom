package codes.noa.arc.proto

import java.net.URI
import java.net.URLDecoder
import java.net.URLEncoder
import java.security.MessageDigest
import java.util.Base64
import java.util.UUID

/** Browser SSO with a PKCE-like challenge (protocol doc 2.4, 10). */
object Sso {
    fun newVerifier(): String = UUID.randomUUID().toString()

    /** URL-safe base64 of SHA-256(verifier), padding stripped. */
    fun challenge(verifier: String): String =
        Base64.getUrlEncoder().withoutPadding().encodeToString(MessageDigest.getInstance("SHA-256").digest(verifier.toByteArray()))

    fun loginUrl(verifier: String, base: String = SSO_LOGIN_URL): String =
        "$base?id=$SSO_ID&challenge=${URLEncoder.encode(challenge(verifier), "UTF-8")}"

    /** `roonarc://login?code=...` -> code, or null when the URL is not a login callback. */
    fun codeFromCallback(url: String): String? {
        val u = runCatching { URI(url) }.getOrNull() ?: return null
        if (!u.scheme.equals("roonarc", true) || !u.host.equals("login", true)) return null
        return u.rawQuery?.split('&')?.map { it.split('=', limit = 2) }
            ?.firstOrNull { it[0] == "code" && it.size == 2 }?.let { URLDecoder.decode(it[1], "UTF-8") }
    }
}
