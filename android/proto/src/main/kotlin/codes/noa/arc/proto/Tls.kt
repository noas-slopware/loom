package codes.noa.arc.proto

import okhttp3.Dns
import okhttp3.OkHttpClient
import java.net.UnknownHostException
import java.security.MessageDigest
import java.security.cert.CertificateException
import java.security.cert.X509Certificate
import java.util.concurrent.TimeUnit
import javax.net.ssl.SSLContext
import javax.net.ssl.X509TrustManager

/**
 * Trusts exactly one leaf certificate, by SHA-256 over its DER encoding. Chain, expiry and hostname are not
 * checked: the Core's bundled RoonBroker cert is self-issued, expired and only names localhost (doc section 4).
 */
class PinnedLeafTrustManager(pinHex: String) : X509TrustManager {
    private val pin = pinHex.hexToBytes()
    override fun checkClientTrusted(chain: Array<out X509Certificate>?, authType: String?) = throw CertificateException("no client auth")
    override fun checkServerTrusted(chain: Array<out X509Certificate>?, authType: String?) {
        val leaf = chain?.firstOrNull() ?: throw CertificateException("empty chain")
        val got = MessageDigest.getInstance("SHA-256").digest(leaf.encoded)
        if (!MessageDigest.isEqual(got, pin)) throw CertificateException("Core certificate pin mismatch")
    }
    override fun getAcceptedIssuers(): Array<X509Certificate> = emptyArray()
}

@kotlinx.serialization.Serializable
/** Network policy. [cloudPin] is null in release (public CA trust); tests and debug mock runs pin the mock cert. */
data class NetConfig(
    val bases: CloudBases = CloudBases(),
    val corePin: String = ROON_CORE_CERT_SHA256,
    val cloudPin: String? = null,
    /** When set, only these hosts resolve. Tests use it to fail closed on anything but the mock. */
    val allowHosts: Set<String>? = null,
)

class HttpClients(val config: NetConfig, base: OkHttpClient = OkHttpClient()) {
    private val dns: Dns = config.allowHosts?.let { allowed ->
        Dns { host -> if (host in allowed) Dns.SYSTEM.lookup(host) else throw UnknownHostException("blocked host in test mode: $host") }
    } ?: Dns.SYSTEM

    private fun pinned(pin: String, b: OkHttpClient.Builder): OkHttpClient.Builder {
        val tm = PinnedLeafTrustManager(pin)
        val ctx = SSLContext.getInstance("TLS").apply { init(null, arrayOf(tm), null) }
        return b.sslSocketFactory(ctx.socketFactory, tm).hostnameVerifier { _, _ -> true }
    }

    /** Cloud: normal public TLS (or the mock pin in tests). */
    val cloud: OkHttpClient = base.newBuilder().dns(dns)
        .connectTimeout(15, TimeUnit.SECONDS).readTimeout(30, TimeUnit.SECONDS)
        .let { b -> config.cloudPin?.let { pinned(it, b) } ?: b }.build()

    /** Core: pinned leaf, hostname check off. Only ever used for Core endpoint hosts. */
    val core: OkHttpClient = pinned(config.corePin, base.newBuilder().dns(dns))
        .connectTimeout(8, TimeUnit.SECONDS).readTimeout(30, TimeUnit.SECONDS).build()

    /** Streaming bodies (multipart pages, media): no read timeout per call beyond the stall guard. */
    val coreStreaming: OkHttpClient = core.newBuilder().readTimeout(60, TimeUnit.SECONDS).build()

    /** Public media hosts (TIDAL CDN, radio, artwork). Same trust as the cloud client. */
    val public: OkHttpClient = cloud.newBuilder().readTimeout(60, TimeUnit.SECONDS).build()

}
