package codes.noa.arc.proto

import kotlinx.serialization.Serializable
import kotlinx.serialization.json.JsonElement

@Serializable data class LoginInformation(val v: Int? = null, val userid: String? = null, val access_token: String, val logout_token: String? = null)
@Serializable data class LoginResult(val status: String? = null, val token: String? = null, val userid: String? = null, val expiration: Double? = null, val email: String? = null)
@Serializable data class GrantResponse(val mobileAppEntitlement: String, val servicesEntitlement: String, val refreshTime: String? = null)
@Serializable data class Entitlement(
    val resource: String? = null, val user_id: String? = null, val mobile_id: String? = null,
    val start: Double? = null, val end: Double? = null, val machine_ids: List<String> = emptyList(),
)

@Serializable data class ClientData(
    val accessStatus: String? = null, val accountStatus: String? = null, val machineStatus: String? = null,
    val loadStatus: String? = null, val updateStatus: String? = null,
    val currentSyncApiVersion: Int? = null, val minSyncApiVersion: Int? = null,
)
@Serializable data class DiscoveredCore(
    val coreId: String,
    val machineId: String? = null,
    val name: String? = null,
    val platform: String? = null,
    val displayVersion: String? = null,
    val endpoints: List<String> = emptyList(),
    val localEndpoints: List<String> = emptyList(),
    val publicEndpoints: List<String> = emptyList(),
    val sameNetworkAsDevice: Boolean? = null,
    val lastSeen: JsonElement? = null,
    val clientData: ClientData? = null,
) {
    /** Candidates in race order: local first, then public, then the combined list; IPv6 `[[x]]` normalized. */
    fun candidateEndpoints(): List<String> = (localEndpoints + publicEndpoints + endpoints).map(::normalizeEndpoint).distinct()
}
@Serializable data class DiscoverResponse(val cores: List<DiscoveredCore> = emptyList())

@Serializable data class KeyField(val publicKey: String? = null, val privateKey: String? = null, val validFrom: String? = null, val validTo: String? = null)
@Serializable data class KeypairResponse(val keypairId: String, val transmitKey: KeyField, val receiveKey: KeyField)

/** Opened keypair: seal requests to [transmitPk], open replies with [receivePk]/[receiveSk] (doc 3.2). */
@Serializable data class CoreKeypair(
    val keypairId: String, val coreId: String,
    val transmitPk: String, val receivePk: String, val receiveSk: String,
    val validTo: String? = null,
)

@Serializable data class PlaybackUriRequest(val mobileId: String, val trackId: String, val quality: String, val deviceTakeover: String = "allow")
@Serializable data class PlaybackUriResponse(val status: String? = null, val playbackUris: List<String> = emptyList())

fun normalizeEndpoint(ep: String): String = ep.replace("[[", "[").replace("]]", "]").trimEnd('/')
