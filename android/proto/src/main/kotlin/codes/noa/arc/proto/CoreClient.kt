package codes.noa.arc.proto

import kotlinx.coroutines.channels.Channel
import kotlinx.coroutines.coroutineScope
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.flow.flow
import kotlinx.coroutines.launch
import kotlinx.coroutines.runInterruptible
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withTimeoutOrNull
import kotlinx.serialization.json.JsonElement
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.buildJsonObject
import kotlinx.serialization.json.put
import kotlinx.serialization.json.putJsonArray
import okhttp3.MediaType.Companion.toMediaType
import okhttp3.OkHttpClient
import okhttp3.Request
import okhttp3.RequestBody.Companion.toRequestBody
import java.io.IOException

class CoreException(val code: Int, msg: String) : IOException(msg)

/** `browseSettings` with ARC's defaults (doc 5.1); the app passes the user's [BrowseSettings] instead. */
fun browseSettings(language: String = "en", orderAlbumsByDate: String = BrowseSettings.ORIGINAL_RELEASE_DATE): JsonObject =
    BrowseSettings(orderAlbumsByDate = orderAlbumsByDate, languages = listOf(language), uiLanguage = language).toJson()

/** Empty `focusCriteria` (doc 5.1). Modes are integers, 0 = And. */
fun emptyFocusCriteria(): JsonObject = buildJsonObject {
    for (k in listOf("genres", "performers", "production", "composers", "labels")) {
        put("${k}Mode", 0)
        val cap = k.replaceFirstChar { it.uppercase() }
        putJsonArray("require$cap") {}; putJsonArray("exclude$cap") {}
    }
    for (k in listOf("Ratings", "SampleRates", "BitsPerSample", "ChannelLayout", "Types", "Locations", "Formats", "MainImageSizes")) {
        putJsonArray("require$k") {}; putJsonArray("exclude$k") {}
    }
    put("requireFavorite", false); putJsonArray("requireTagIds") {}; putJsonArray("requireDownloadedIds") {}
}

/**
 * Sealed JSON API of one Core endpoint (doc 3.3-3.5, 5). Requests are sealed to `transmitKey`, replies opened with
 * `receiveKey`. Uses only the pinned Core client.
 */
class CoreClient(private val http: HttpClients, val endpoint: String, val keypair: CoreKeypair) {
    private val tx = keypair.transmitPk.hexToBytes()
    private val rxPk = keypair.receivePk.hexToBytes()
    private val rxSk = keypair.receiveSk.hexToBytes()
    private val jsonType = "application/json".toMediaType()

    private fun url(route: String) = endpoint.trimEnd('/') + route

    private fun build(route: String, body: JsonElement?): Request {
        val rb = Request.Builder().url(url(route)).header("X-RoonMobile-Keypair-Id", keypair.keypairId)
        if (body == null) rb.get() else rb.post(Sodium.seal(ArcJson.encodeToString(JsonElement.serializer(), body).toByteArray(), tx).toRequestBody(jsonType))
        return rb.build()
    }

    /** Sealed unary call. GET when [body] is null. Returns the opened JSON (or `{}` for empty 2xx). */
    fun call(route: String, body: JsonElement? = null, client: OkHttpClient = http.core): JsonElement {
        require(!route.startsWith("/coreupdate")) { "never call /coreupdate" }
        client.newCall(build(route, body)).execute().use { r ->
            val bytes = r.body.bytes()
            if (!r.isSuccessful) throw CoreException(r.code, "$route ${r.code}: ${bytes.decodeToString().take(200)}")
            if (bytes.isEmpty()) return JsonObject(emptyMap())
            val kid = r.header("X-RoonMobile-Keypair-Id")
            val plain = if (kid != null) {
                if (kid != keypair.keypairId) throw CoreException(r.code, "reply sealed for unknown keypair $kid")
                Sodium.sealOpen(bytes, rxPk, rxSk)
            } else bytes
            return ArcJson.parseToJsonElement(plain.decodeToString())
        }
    }

    suspend fun callAsync(route: String, body: JsonElement? = null): JsonElement = runInterruptible(Dispatchers.IO) { call(route, body) }

    /** `/hello`: reachable = 2xx and the keypair header present. The reply is not opened (as the app does). */
    fun hello(coreId: String): Boolean {
        val body = buildJsonObject { put("coreId", coreId) }
        return runCatching {
            http.core.newCall(build("/hello", body)).execute().use { it.isSuccessful && it.header("X-RoonMobile-Keypair-Id") != null }
        }.getOrDefault(false)
    }

    fun profiles(): List<Profile> = ArcJson.decodeFromJsonElement(ProfilesResponse.serializer(), call("/profiles")).profiles

    fun playbackInfo(trackId: String, quality: Quality): PlaybackInfo =
        ArcJson.decodeFromJsonElement(PlaybackInfo.serializer(), call("/playback/info/${encodeId(trackId)}?quality=${quality.wire}"))

    /**
     * Multipart page (doc 3.4, 11.3): fragments are emitted as they arrive. Reading stops at the closing boundary
     * and the call is cancelled, because the Core neither terminates the chunked body nor closes.
     */
    fun page(route: String, body: JsonObject): Flow<Fragment> = flow {
        val call = http.coreStreaming.newCall(
            build(route, body).newBuilder().header("Accept-Encoding", "identity").build()
        )
        try {
            val r = runInterruptible(Dispatchers.IO) { call.execute() }
            r.use {
                if (!r.isSuccessful) throw CoreException(r.code, "$route ${r.code}")
                val ct = r.header("Content-Type") ?: ""
                val boundary = MultipartParser.boundaryOf(ct) ?: throw CoreException(r.code, "$route: not multipart ($ct)")
                val parser = MultipartParser(r.body.source(), boundary)
                while (true) {
                    val part = runInterruptible(Dispatchers.IO) { parser.next() } ?: break
                    emit(FragmentDecoder.decode(part, rxPk, rxSk))
                }
            }
        } finally {
            call.cancel()
        }
    }

    suspend fun pageData(route: String, body: JsonObject): PageData {
        val list = ArrayList<Fragment>(); page(route, body).collect { list += it }; return PageData(list)
    }

    /** `api:image/<key>.__ROON_IMAGE_SIZE__.jpg` -> `<endpoint>/image/<key>.<scale>.jpg` (doc 5.2). */
    fun imageUrl(uri: String?, size: Int = 300): String? = expandImage(endpoint, uri, size)

    companion object {
        fun encodeId(id: String) = id // ids are `n:n:n` or GUIDs, path-safe as is
        /**
         * [aspect] fills the `__ROON_IMAGE_SIZE_ASPECT__` token, which the Core answers only in the aspect form
         * `<a>by<b>_<n>[w|h|sq]` (a plain `300sq` there is a 404: artist photos and avatars never loaded). ARC's
         * `ImageHelpers.populateImageSpec` writes `<aspect>_<size>`: "1by1" nearly everywhere, "4by3" for wide art such
         * as the artist page's photo banner (`4by3_1080w` is 1080x810).
         */
        fun expandImage(endpoint: String, uri: String?, size: Int = 300, aspect: String = "1by1"): String? {
            if (uri.isNullOrBlank()) return null
            val scaled = if (aspect == "1by1") "1by1_${size}sq" else "${aspect}_${size}w"
            // The plain token takes the bare pixel count, as ARC writes it: `300sq` there is a 500 on a cover that is
            // not square (SV01's on a real Core). Full Core URLs carry the tokens too.
            val s = uri.removePrefix("api:").replace("__ROON_IMAGE_SIZE_ASPECT__", scaled).replace("__ROON_IMAGE_SIZE__", "$size")
            return if (uri.startsWith("api:")) endpoint.trimEnd('/') + "/" + s else s
        }
        /** `api:`-prefixed media URIs are Core-relative (doc 6.1). */
        fun expandApi(endpoint: String, uri: String): String = if (uri.startsWith("api:")) endpoint.trimEnd('/') + "/" + uri.removePrefix("api:") else uri

        /**
         * Race `/hello` across [candidates]; the first endpoint that answers wins (doc 1 step 7, 10).
         * Returns null when none answers within [timeoutMs].
         */
        suspend fun race(http: HttpClients, candidates: List<String>, keypair: CoreKeypair, timeoutMs: Long = 6000): CoreClient? = coroutineScope {
            if (candidates.isEmpty()) return@coroutineScope null
            val ch = Channel<CoreClient?>(candidates.size)
            val jobs = candidates.map { ep ->
                launch(Dispatchers.IO) {
                    val c = CoreClient(http, ep, keypair)
                    ch.send(if (runInterruptible { c.hello(keypair.coreId) }) c else null)
                }
            }
            val winner = withTimeoutOrNull(timeoutMs) {
                var w: CoreClient? = null
                repeat(candidates.size) { if (w == null) w = ch.receive() }
                w
            }
            jobs.forEach { it.cancel() }
            winner
        }
    }
}
