package codes.noa.arc.proto

import kotlinx.serialization.Serializable
import kotlinx.serialization.json.JsonElement
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.buildJsonObject
import kotlinx.serialization.json.put
import java.time.Instant

@Serializable data class SessionArtist(val name: String? = null, val imageKey: String? = null)

/** `ContinueListeningSession` (doc 7.1, 11.5). */
@Serializable data class ContinueSession(
    val zoneId: String,
    val zoneName: String? = null,
    val state: String? = null,
    val kind: String = "tracks",
    val trackIds: List<String> = emptyList(),
    val index: Int = 0,
    val seekSeconds: Double = 0.0,
    val title: String? = null,
    val subtitle: String? = null,
    val imageKeys: List<String> = emptyList(),
    val radioSeed: JsonElement? = null,
    val albumId: String? = null,
    val artists: List<SessionArtist> = emptyList(),
    val lineArtists: List<String> = emptyList(),
    val radioArtist: JsonElement? = null,
    val line: JsonElement? = null,
    val playedCount: Int = 0,
    val shuffle: Boolean = false,
    val loop: String = "off",
    val standsFor: String = "queue",
    val updatedAt: String? = null,
    val startedAt: String? = null,
)
@Serializable data class SelectResponse(val session: ContinueSession? = null)

object ContinueListening {
    fun selectBody(profileId: String, zoneId: String): JsonObject = buildJsonObject {
        put("profileId", profileId); put("zoneId", zoneId); put("offersOwn", true)
    }

    fun reportBody(profileId: String, session: ContinueSession, now: Instant = Instant.now()): JsonObject = buildJsonObject {
        put("profileId", profileId)
        put("session", ArcJson.encodeToJsonElement(ContinueSession.serializer(), session.copy(updatedAt = session.updatedAt ?: now.toString(), startedAt = null)))
        put("sentAt", now.toString())
    }

    fun select(core: CoreClient, profileId: String, zoneId: String): ContinueSession? =
        ArcJson.decodeFromJsonElement(SelectResponse.serializer(), core.call("/continue_listening/select", selectBody(profileId, zoneId))).session

    /**
     * `dismiss` (doc 7.1): the offered session's own `zoneId` and `startedAt` (ContinueListeningClient.dismiss, [app];
     * Transport.DismissContinueListening, [core]). This only hides the offer; nothing is sent to that zone.
     */
    fun dismissBody(profileId: String, offered: ContinueSession): JsonObject = buildJsonObject {
        put("profileId", profileId); put("zoneId", offered.zoneId)
        if (offered.startedAt != null) put("startedAt", offered.startedAt) else put("startedAt", kotlinx.serialization.json.JsonNull)
    }

    fun dismiss(core: CoreClient, profileId: String, offered: ContinueSession) { core.call("/continue_listening/dismiss", dismissBody(profileId, offered)) }

    fun report(core: CoreClient, profileId: String, session: ContinueSession) { core.call("/continue_listening/report", reportBody(profileId, session)) }

    /** Zone ids must match `arc:[0-9A-Za-z-]{1,64}` or the Core rewrites them (doc 7.1). */
    fun newZoneId(): String = "arc:" + java.util.UUID.randomUUID().toString()
    val ZONE_RE = Regex("arc:[0-9A-Za-z-]{1,64}")
}

