package codes.noa.arc.proto

import java.security.MessageDigest
import java.time.ZoneOffset
import java.time.ZonedDateTime
import java.time.format.DateTimeFormatter
import java.util.Base64
import java.util.Locale

/** ROONv1 request signing (protocol doc 2.3, verified in section 10). */
class RoonSigner(private val constants: AppConstants, private val clock: () -> ZonedDateTime = { ZonedDateTime.now(ZoneOffset.UTC) }) {
    private val key = constants.signKey.hexToBytes()

    fun stringToSign(method: String, body: ByteArray, contentType: String, date: String, pathAndQuery: String): String =
        listOf(method.uppercase(Locale.US), sha1Hex(body), contentType, date, pathAndQuery).joinToString("\n")

    /** Headers to add: Roon-Date and Authorization. [sessionToken] is servicesEntitlement, or "" for arcv2. */
    fun headers(method: String, pathAndQuery: String, body: ByteArray, contentType: String, sessionToken: String, date: String = httpDate(clock())): Map<String, String> {
        val mac = Base64.getEncoder().encodeToString(Sodium.auth(stringToSign(method, body, contentType, date, pathAndQuery).toByteArray(), key))
        return mapOf("Roon-Date" to date, "Authorization" to "ROONv1 ${constants.keyId}:$sessionToken:$mac")
    }

    companion object {
        private val DATE = DateTimeFormatter.ofPattern("EEE, dd MMM yyyy HH:mm:ss 'GMT'", Locale.US)
        fun httpDate(t: ZonedDateTime): String = DATE.format(t.withZoneSameInstant(ZoneOffset.UTC))
        fun sha1Hex(b: ByteArray): String = MessageDigest.getInstance("SHA-1").digest(b).toHex()
    }
}
