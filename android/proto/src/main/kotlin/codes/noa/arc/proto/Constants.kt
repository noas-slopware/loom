package codes.noa.arc.proto

import kotlinx.serialization.Serializable

/** App constants: resolved from Roon's public ARC APK (doc 14) or, as a fallback, imported from a file. Never shipped in the source. */
@Serializable
data class AppConstants(
    val keyId: String,
    val signKey: String,
    val serverKeypairA: String,
    val serverKeypairB: String,
    val entitlementKey: String,
) {
    fun validate(): AppConstants {
        require(Regex("[0-9a-fA-F]{32}").matches(keyId)) { "keyId must be 32 hex characters" }
        for ((n, v) in listOf("signKey" to signKey, "serverKeypairA" to serverKeypairA, "serverKeypairB" to serverKeypairB, "entitlementKey" to entitlementKey))
            require(Regex("[0-9a-fA-F]{64}").matches(v)) { "$n must be 64 hex characters" }
        return this
    }

    companion object {
        fun parse(json: String): AppConstants = ArcJson.decodeFromString(serializer(), json).validate()
    }
}

/** Base URLs. Defaults are the real services; tests and debug builds point every one at the mock. */
@Serializable
data class CloudBases(
    val account: String = "https://account.roon.app",
    val accounts: String = "https://accounts5.roonlabs.com",
    val auth: String = "https://auth.roonlabs.net",
    val roonservice: String = "https://roonservice.roonlabs.net",
    /** Host of Roon's public ARC APK (doc 14.1). */
    val download: String = "https://download.roonlabs.net",
    /** OPRA, the headphone EQ database (doc 19.5); presets store it as `repositoryUrl`. */
    val opra: String = "https://opra.roonlabs.net/",
) {
    /** The public APK the app constants come from; early access is the beta channel's build. */
    fun apkUrl(earlyAccess: Boolean = false) = download.trimEnd('/') + if (earlyAccess) "/builds/earlyaccess/RoonARC.apk" else "/builds/RoonARC.apk"
}

const val SSO_LOGIN_URL = "https://go.roonlabs.com/Roon/account-login"
const val SSO_ID = "e666e25b-59b3-49eb-b035-c5fbefa8a882"
/** SHA-256 of the RoonBroker leaf certificate every Core serves (protocol doc section 4). */
const val ROON_CORE_CERT_SHA256 = "4F7EB8535A33D65043D2671C93D4F07518E2EE70BBEFFD20EC23DA02BAD356A5"
