package codes.noa.arc.data

import android.content.Context
import android.content.SharedPreferences
import androidx.security.crypto.EncryptedSharedPreferences
import androidx.security.crypto.MasterKey
import codes.noa.arc.proto.AppConstants
import codes.noa.arc.proto.ArcJson
import codes.noa.arc.proto.AuthState
import codes.noa.arc.proto.ConstantCandidates
import codes.noa.arc.proto.ConstantsCache
import codes.noa.arc.proto.NetConfig
import codes.noa.arc.proto.StateStore

/**
 * Tokens, keys and the app constants (resolved or imported), in EncryptedSharedPreferences (AES-256 keys held by the Android
 * Keystore). Nothing secret goes to DataStore or logs.
 */
class SecureStore(private val prefs: SharedPreferences) : StateStore, ConstantsCache {
    override fun load(): AuthState = prefs.getString(K_STATE, null)?.let { runCatching { ArcJson.decodeFromString(AuthState.serializer(), it) }.getOrNull() }
        ?: AuthState().also { save(it) }
    override fun save(s: AuthState) { prefs.edit().putString(K_STATE, ArcJson.encodeToString(AuthState.serializer(), s)).apply() }

    override var constants: AppConstants?
        get() = prefs.getString(K_CONST, null)?.let { runCatching { AppConstants.parse(it) }.getOrNull() }
        set(v) { prefs.edit().apply { if (v == null) remove(K_CONST) else putString(K_CONST, ArcJson.encodeToString(AppConstants.serializer(), v)) }.apply() }

    /** The APK's key candidates with its ETag and libapp CRC (doc 14.3), so a refused key can be resolved again without a download. */
    override var candidates: ConstantCandidates?
        get() = prefs.getString(K_CAND, null)?.let { runCatching { ArcJson.decodeFromString(ConstantCandidates.serializer(), it) }.getOrNull() }
        set(v) { prefs.edit().apply { if (v == null) remove(K_CAND) else putString(K_CAND, ArcJson.encodeToString(ConstantCandidates.serializer(), v)) }.apply() }

    /** Debug builds only: a network override (mock bases and pins) for lab runs. */
    var netOverride: NetConfig?
        get() = prefs.getString(K_NET, null)?.let { runCatching { ArcJson.decodeFromString(NetConfig.serializer(), it) }.getOrNull() }
        set(v) { prefs.edit().apply { if (v == null) remove(K_NET) else putString(K_NET, ArcJson.encodeToString(NetConfig.serializer(), v)) }.apply() }

    companion object {
        private const val K_STATE = "auth_state"
        private const val K_CONST = "app_constants"
        private const val K_CAND = "app_constant_candidates"
        private const val K_NET = "net_override"

        fun open(ctx: Context): SecureStore {
            val key = MasterKey.Builder(ctx).setKeyScheme(MasterKey.KeyScheme.AES256_GCM).build()
            val prefs = EncryptedSharedPreferences.create(ctx, "arc_secure", key,
                EncryptedSharedPreferences.PrefKeyEncryptionScheme.AES256_SIV, EncryptedSharedPreferences.PrefValueEncryptionScheme.AES256_GCM)
            return SecureStore(prefs)
        }
    }
}
