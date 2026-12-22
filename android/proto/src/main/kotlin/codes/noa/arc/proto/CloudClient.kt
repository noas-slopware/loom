package codes.noa.arc.proto

import kotlinx.serialization.encodeToString
import okhttp3.FormBody
import okhttp3.HttpUrl.Companion.toHttpUrl
import okhttp3.MediaType.Companion.toMediaType
import okhttp3.Request
import okhttp3.RequestBody
import okhttp3.RequestBody.Companion.toRequestBody
import okhttp3.Response
import okio.BufferedSink
import java.io.IOException
import java.util.Base64

class CloudException(val code: Int, msg: String) : IOException(msg)

/**
 * Roon cloud calls. Mirrors tools/arc-probe: login-finish, grant, discover, keypair, playbackuri.
 * Bodies are sent as raw bytes with an exact Content-Type so the signed string matches the header byte for byte.
 */
class CloudClient(private val http: HttpClients, private val constantsOrNull: AppConstants?) {
    private val bases get() = http.config.bases
    /** Login steps 4-5 are unsigned and work before the constants are known (doc 14: they are resolved at arcv2). */
    private val constants: AppConstants get() = requireNotNull(constantsOrNull) { "no app constants" }
    private val signer by lazy { RoonSigner(constants) }

    /** A body whose Content-Type is exactly [ctype] (OkHttp would add `; charset=utf-8` to String bodies). */
    private class RawBody(private val bytes: ByteArray, private val ctype: String) : RequestBody() {
        override fun contentType() = ctype.toMediaType()
        override fun contentLength() = bytes.size.toLong()
        override fun writeTo(sink: BufferedSink) { sink.write(bytes) }
    }

    private fun Response.bodyOrThrow(what: String): ByteArray = use { r ->
        val b = r.body.bytes()
        if (!r.isSuccessful) throw CloudException(r.code, "$what ${r.code}: ${b.decodeToString().take(200)}")
        b
    }

    private fun signedCall(method: String, url: String, sessionToken: String, body: ByteArray? = null, ctype: String = ""): ByteArray {
        val u = url.toHttpUrl()
        val path = u.encodedPath + (u.encodedQuery?.let { "?$it" } ?: "")
        val h = signer.headers(method, path, body ?: ByteArray(0), ctype, sessionToken)
        val rb = Request.Builder().url(u)
        h.forEach { (k, v) -> rb.header(k, v) }
        if (body != null) rb.method(method, RawBody(body, ctype)) else rb.method(method, null)
        return http.cloud.newCall(rb.build()).execute().bodyOrThrow("${u.encodedPath}")
    }

    /** SSO step 4: `GET account.roon.app/api/token?code=&verifier=`. */
    fun exchangeCode(code: String, verifier: String): LoginInformation {
        val u = "${bases.account}/api/token".toHttpUrl().newBuilder().addQueryParameter("code", code).addQueryParameter("verifier", verifier).build()
        val b = http.cloud.newCall(Request.Builder().url(u).get().build()).execute().bodyOrThrow("api/token")
        return ArcJson.decodeFromString(LoginInformation.serializer(), b.decodeToString())
    }

    /** SSO step 5: `POST accounts/3/login` form `token=<access_token>`. */
    fun accountsLogin(accessToken: String): LoginResult {
        val body = FormBody.Builder().add("token", accessToken).build().let { f ->
            val buf = okio.Buffer(); f.writeTo(buf); buf.readByteArray()
        }
        val req = Request.Builder().url("${bases.accounts}/accounts/3/login")
            .post(RawBody(body, "application/x-www-form-urlencoded;charset=utf-8")).build()
        val r = ArcJson.decodeFromString(LoginResult.serializer(), http.cloud.newCall(req).execute().bodyOrThrow("accounts/3/login").decodeToString())
        if (r.status != "Success" || r.token == null) throw CloudException(200, "accounts/3/login status ${r.status}")
        return r
    }

    data class Grant(val response: GrantResponse, val entitlement: Entitlement, val grantKeys: Sodium.KeyPair)

    /** arcv2 grant: own crypto_box keypair, signed with an EMPTY session token (doc 10). */
    fun grant(mobileId: String, accountToken: String, userId: String): Grant {
        val kp = Sodium.keypair()
        val g = grantResponse(mobileId, accountToken, userId, kp)
        val ent = Sodium.boxOpen(Base64.getDecoder().decode(g.mobileAppEntitlement), constants.entitlementKey.hexToBytes(), kp.secretKey)
        return Grant(g, ArcJson.decodeFromString(Entitlement.serializer(), ent.decodeToString()), kp)
    }

    /** The signed arcv2 call alone. Throws [CloudException] with the HTTP status (403 = wrong keyId/signKey, doc 14.2). */
    fun grantResponse(mobileId: String, accountToken: String, userId: String, kp: Sodium.KeyPair): GrantResponse {
        val body = ArcJson.encodeToString(
            mapOf("product" to "RoonARC", "mobileId" to mobileId, "token" to accountToken, "userId" to userId,
                "publicKey" to Base64.getEncoder().encodeToString(kp.publicKey))
        ).toByteArray()
        val b = signedCall("POST", "${bases.auth}/1/auth/arcv2?format=json", "", body, "application/json")
        return ArcJson.decodeFromString(GrantResponse.serializer(), b.decodeToString())
    }

    fun discover(servicesEntitlement: String, refresh: Boolean = true): List<DiscoveredCore> {
        val b = signedCall("GET", "${bases.roonservice}/2/arc/discover?refresh=$refresh", servicesEntitlement)
        return ArcJson.decodeFromString(DiscoverResponse.serializer(), b.decodeToString()).cores
    }

    fun keypair(servicesEntitlement: String, coreId: String): CoreKeypair = openKeypair(keypairResponse(servicesEntitlement, coreId), coreId, constants)

    /** `GET /2/arc/<coreId>/keypair`, fields still boxed. */
    fun keypairResponse(servicesEntitlement: String, coreId: String): KeypairResponse {
        val b = signedCall("GET", "${bases.roonservice}/2/arc/$coreId/keypair", servicesEntitlement)
        return ArcJson.decodeFromString(KeypairResponse.serializer(), b.decodeToString())
    }

    fun playbackUri(servicesEntitlement: String, coreId: String, req: PlaybackUriRequest): PlaybackUriResponse {
        val body = ArcJson.encodeToString(req).toByteArray()
        val b = signedCall("POST", "${bases.roonservice}/2/arc/$coreId/playbackuri", servicesEntitlement, body, "application/json")
        return ArcJson.decodeFromString(PlaybackUriResponse.serializer(), b.decodeToString())
    }

    /** `POST /2/arc/sync` (doc 19.6): MUSE presets, ROONv1-signed with the services entitlement, plain JSON both ways. */
    fun arcSync(servicesEntitlement: String, body: kotlinx.serialization.json.JsonObject): kotlinx.serialization.json.JsonObject {
        val b = signedCall("POST", "${bases.roonservice}/2/arc/sync", servicesEntitlement, ArcJson.encodeToString(kotlinx.serialization.json.JsonObject.serializer(), body).toByteArray(), "application/json")
        return ArcJson.parseToJsonElement(b.decodeToString()) as? kotlinx.serialization.json.JsonObject ?: kotlinx.serialization.json.JsonObject(emptyMap())
    }

    companion object {
        /** Each field is hex(nonce || box); the two constants open it in one of the two orders (doc 3.1). */
        fun openKeypair(kp: KeypairResponse, coreId: String, c: AppConstants): CoreKeypair {
            val a = c.serverKeypairA.hexToBytes(); val b = c.serverKeypairB.hexToBytes()
            fun op(hex: String?): String {
                val raw = requireNotNull(hex) { "keypair field missing" }.hexToBytes()
                for ((pk, sk) in listOf(a to b, b to a)) runCatching { return Sodium.boxOpen(raw, pk, sk).toHex() }
                throw SodiumException("keypair field did not open with either order")
            }
            return CoreKeypair(kp.keypairId, coreId, op(kp.transmitKey.publicKey), op(kp.receiveKey.publicKey), op(kp.receiveKey.privateKey), kp.receiveKey.validTo)
        }
    }
}
