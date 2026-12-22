package codes.noa.arc.player

import codes.noa.arc.proto.HttpClients
import okhttp3.Call
import okhttp3.HttpUrl
import okhttp3.HttpUrl.Companion.toHttpUrlOrNull
import okhttp3.Request

/**
 * Sends requests for Core endpoint hosts through the pinned Core client and everything else (TIDAL CDN, radio,
 * artwork hosts) through the public client. Used by the media DataSource and by Coil.
 */
class RoutingCallFactory(private val http: () -> HttpClients?, private val coreEndpoints: () -> Collection<String>) : Call.Factory {
    override fun newCall(request: Request): Call {
        val h = requireNotNull(http()) { "not configured" }
        val client = if (isCore(request.url)) h.coreStreaming else h.public
        return client.newCall(request)
    }

    fun isCore(url: HttpUrl): Boolean = coreEndpoints().any { ep ->
        val e = ep.toHttpUrlOrNull() ?: return@any false
        e.host == url.host && e.port == url.port
    }
}
