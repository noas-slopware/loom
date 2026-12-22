package codes.noa.arc.proto

import kotlinx.serialization.Serializable
import java.time.Instant
import java.util.UUID
import kotlinx.coroutines.sync.withLock

/** Everything that survives a restart. Stored encrypted on Android (see app/storage). */
@Serializable
data class AuthState(
    val mobileId: String = UUID.randomUUID().toString().replace("-", "").take(16),
    val zoneId: String = ContinueListening.newZoneId(),
    val verifier: String? = null,
    val userId: String? = null,
    val email: String? = null,
    val accountToken: String? = null,
    val servicesEntitlement: String? = null,
    val refreshTime: Long? = null,
    val entitlementEnd: Double? = null,
    val cores: List<DiscoveredCore> = emptyList(),
    val coreId: String? = null,
    val keypair: CoreKeypair? = null,
    val profileId: String? = null,
    val profileName: String? = null,
    val lastEndpoint: String? = null,
    /** Before tokens were kept per Core; read once for the Core selected then. */
    val syncToken: String? = null,
    /** The `/sync` token per Core (doc 7.2): each Core knows only its own. */
    val syncTokens: Map<String, String> = emptyMap(),
) {
    val signedIn get() = servicesEntitlement != null && accountToken != null
    val core get() = cores.firstOrNull { it.coreId == coreId }
}

interface StateStore {
    fun load(): AuthState
    fun save(s: AuthState)
}

class MemoryStateStore(private var s: AuthState = AuthState()) : StateStore {
    override fun load() = s
    override fun save(s: AuthState) { this.s = s }
}

/**
 * The login and connect sequence of tools/arc-probe, as one object:
 * SSO -> api/token -> accounts/3/login -> arcv2 grant -> discover -> keypair -> /hello race -> profiles.
 */
class ArcSession(
    val http: HttpClients, constants: AppConstants?, private val store: StateStore, private val clock: () -> Instant = Instant::now,
    /** Where the app constants come from when there are none yet or the cloud refuses them (doc 14); null = imported only. */
    private val constantsSource: ApkConstantsSource? = null,
    /** Told about newly resolved constants, to cache them. */
    private val onConstants: (AppConstants) -> Unit = {},
) {
    var constants: AppConstants? = constants
        private set
    /** Offline mode (doc 18.1): every Core and cloud call fails at once with [OfflineException], nothing goes out. */
    @Volatile var offline: () -> Boolean = { false }
    private fun online() { if (offline()) throw OfflineException() }
    private var cloudClient: CloudClient? = null
    val cloud: CloudClient get() = cloudClient ?: CloudClient(http, constants).also { cloudClient = it }
    @Volatile var state: AuthState = store.load()
        private set
    @Volatile var core: CoreClient? = null
        private set

    private val stateLock = Any()
    /**
     * One read-modify-write of the session state at a time. Unlocked, two threads could each copy the same state and
     * the later write drop the other's change: the connect path (endpoint, keypair) wrote back a sync token that
     * [syncStore] had just dropped, so a missing library went out with an old token, the Core answered "no changes",
     * and Recent Activity, playlists and the rest stayed empty for good.
     */
    private fun update(f: (AuthState) -> AuthState) = synchronized(stateLock) { state = f(state); store.save(state) }

    /** Step 1-2: returns the browser URL and remembers the verifier. */
    fun beginLogin(ssoBase: String = SSO_LOGIN_URL): String {
        val v = Sso.newVerifier(); update { it.copy(verifier = v) }
        return Sso.loginUrl(v, ssoBase)
    }

    /** Steps 4-8 for the code from `roonarc://login?code=...`. */
    fun finishLogin(code: String) { accountLogin(code); grant() }

    /** Steps 4-5 alone (unsigned; no app constants needed): the account token the arcv2 grant is made for. */
    fun accountLogin(code: String) {
        val v = requireNotNull(state.verifier) { "no login in progress" }
        val li = cloud.exchangeCode(code, v)
        val lr = cloud.accountsLogin(li.access_token)
        update { it.copy(accountToken = lr.token, userId = lr.userid ?: li.userid, email = lr.email, verifier = null) }
    }

    /**
     * arcv2 grant. Without constants they are resolved from the APK first (doc 14.2, which grants on the way). A 403 for
     * constants that worked before means Roon changed them: check the APK again and resolve anew.
     */
    fun grant() {
        val s = state
        if (constants == null) { resolveConstants(); return }
        val g = try { cloud.grant(s.mobileId, requireNotNull(s.accountToken), requireNotNull(s.userId)) }
            catch (e: CloudException) { if (e.code == 403 && constantsSource != null) { resolveConstants(refresh = true); return } else throw e }
        applyGrant(g)
    }

    private fun applyGrant(g: CloudClient.Grant) =
        update { it.copy(servicesEntitlement = g.response.servicesEntitlement, refreshTime = g.response.refreshTime?.let { java.time.Instant.parse(it).epochSecond }, entitlementEnd = g.entitlement.end) }

    /** Identify the APK candidates by use (needs the account login) and keep the grant that did it. [force]: download the APK again. */
    fun resolveConstants(refresh: Boolean = false, force: Boolean = false): ConstantsResolver.Resolved {
        val src = requireNotNull(constantsSource) { "no app constants" }
        val s = state
        val r = ConstantsResolver(http).resolve(src.candidates(refresh, force), s.mobileId, requireNotNull(s.accountToken) { "not signed in" }, requireNotNull(s.userId))
        constants = r.constants; cloudClient = null
        onConstants(r.constants)
        applyGrant(r.grant)
        return r
    }

    /** Re-grant when `refreshTime` is within [marginSec]. */
    fun ensureGrant(marginSec: Long = 600) {
        val rt = state.refreshTime ?: return
        if (clock().epochSecond + marginSec >= rt) grant()
    }

    fun discover(): List<DiscoveredCore> {
        online()
        ensureGrant()
        val cores = cloud.discover(requireNotNull(state.servicesEntitlement))
        update { it.copy(cores = cores, coreId = it.coreId ?: cores.singleOrNull()?.coreId) }
        return cores
    }

    /** An account signed in elsewhere (debug import): kept as after `accounts/3/login`, with a grant due at once. */
    fun importAccount(userId: String, accountToken: String, email: String?) =
        update { it.copy(userId = userId, accountToken = accountToken, email = email, servicesEntitlement = "", refreshTime = 0) }

    fun selectCore(coreId: String) = update { it.copy(coreId = coreId, keypair = if (it.keypair?.coreId == coreId) it.keypair else null, profileId = null) }

    /** Cached keypair while its receiveKey is valid (doc 9); refetch otherwise. */
    fun keypair(force: Boolean = false): CoreKeypair {
        val s = state; val coreId = requireNotNull(s.coreId) { "no Core selected" }
        val cached = s.keypair
        if (!force && cached != null && cached.coreId == coreId && !expired(cached.validTo)) return cached
        ensureGrant()
        // The entitlement as it is after the grant above, not as it was before it.
        val kp = cloud.keypair(requireNotNull(state.servicesEntitlement), coreId)
        update { it.copy(keypair = kp) }
        return kp
    }

    private fun expired(validTo: String?): Boolean {
        val t = validTo?.let { runCatching { Instant.parse(it) }.getOrNull() } ?: return false
        return clock().plusSeconds(300).isAfter(t)
    }

    /** Race /hello over the Core's endpoints; last good endpoint first. */
    suspend fun connect(renewKeypair: Boolean = false): CoreClient {
        online()
        val kp = keypair(force = renewKeypair)
        val c = requireNotNull(state.core) { "Core not discovered" }
        val cands = (listOfNotNull(state.lastEndpoint) + c.candidateEndpoints()).distinct()
        val won = CoreClient.race(http, cands, kp) ?: run {
            val kp2 = keypair(force = true)
            CoreClient.race(http, cands, kp2)
        } ?: throw CoreException(0, "no Core endpoint answered /hello")
        core = won
        update { it.copy(lastEndpoint = won.endpoint) }
        return won
    }

    /**
     * The connected Core client, reconnected with a fresh keypair when the current one's receiveKey is about to
     * end (validTo is about 2 h after issue, doc 10). Use this instead of reading [core] before a request.
     */
    suspend fun ensureCore(): CoreClient {
        core?.takeIf { !expired(it.keypair.validTo) }?.let { return it }
        // One handshake at a time: the first page loads and the background connect share it.
        return connectLock.withLock { core?.takeIf { !expired(it.keypair.validTo) } ?: connect() }
    }
    private val connectLock = kotlinx.coroutines.sync.Mutex()

    /**
     * Run [block] on the Core. A stale keypair id gets HTTP 500 with an empty body (doc 10, measured): on a 500,
     * fetch a new keypair, reconnect and run it once more.
     */
    suspend fun <T> withCore(block: suspend (CoreClient) -> T): T =
        if (offline()) throw OfflineException() else try {
            block(ensureCore())
        } catch (e: CoreException) {
            if (e.code != 500) throw e
            block(connect(renewKeypair = true))
        }

    fun profiles(): List<Profile> = requireNotNull(core).profiles()
    fun selectProfile(p: Profile) = update { it.copy(profileId = p.profileId, profileName = p.name) }

    fun playbackUris(trackId: String, quality: Quality): PlaybackUriResponse {
        online()
        ensureGrant()
        return cloud.playbackUri(requireNotNull(state.servicesEntitlement), requireNotNull(state.coreId),
            PlaybackUriRequest(state.mobileId, trackId, quality.wire, "allow"))
    }

    val syncStore = object : SyncStore {
        override var syncToken: String?
            get() = state.coreId?.let { state.syncTokens[it] ?: state.syncToken }
            set(v) {
                update { st ->
                    val id = st.coreId ?: return@update st
                    st.copy(syncToken = null, syncTokens = if (v == null) st.syncTokens - id else st.syncTokens + (id to v))
                }
            }
    }

    /** MUSE preset sync with the cloud (doc 19.6). */
    fun arcSync(body: kotlinx.serialization.json.JsonObject): kotlinx.serialization.json.JsonObject {
        online()
        ensureGrant()
        return cloud.arcSync(requireNotNull(state.servicesEntitlement) { "not signed in" }, body)
    }

    fun signOut() = update { AuthState(mobileId = it.mobileId, zoneId = it.zoneId) }
}

/** A Core or cloud call while offline mode is on (doc 18.1). */
class OfflineException : java.io.IOException("Loom ARC is offline. Go online or listen to your Downloads")
