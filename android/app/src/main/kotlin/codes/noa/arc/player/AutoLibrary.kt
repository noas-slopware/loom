package codes.noa.arc.player

import android.net.Uri
import android.os.Bundle
import androidx.annotation.OptIn
import androidx.media3.common.MediaItem
import androidx.media3.common.MediaMetadata
import androidx.media3.common.util.UnstableApi
import codes.noa.arc.data.ArcRepository
import codes.noa.arc.data.UserSettings
import codes.noa.arc.proto.ArcJson
import codes.noa.arc.proto.CarLibrary
import codes.noa.arc.proto.CoreClient
import codes.noa.arc.proto.Downloads
import codes.noa.arc.ui.model.TrackItem
import codes.noa.arc.ui.model.card
import codes.noa.arc.ui.model.item
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.contentOrNull
import kotlinx.serialization.json.jsonArray
import kotlinx.serialization.json.jsonObject

/**
 * Android Auto's browse tree, as ARC's (`roon_android_auto_core`, docs/arc-protocol.md 21.3): media ids are `roon://`
 * URIs, the root has Home, Library, Browse and Downloads; the library uses `/browse/carlibrary` with the CAR LIBRARY SORT
 * settings (chunk nodes when the Core chunks); Downloads works offline. Playable leaves carry their track so the
 * session's player can hand them to [PlayerHub].
 */
@OptIn(UnstableApi::class)
class AutoLibrary(private val repo: ArcRepository, private val downloads: () -> Downloads?, private val settings: () -> UserSettings) {
    class Notice(val code: String, msg: String) : Exception(msg)

    companion object {
        const val ROOT = "roon://root"
        private const val TRACK_KEY = "arc.track"

        fun node(id: String, title: String, subtitle: String? = null, art: String? = null, type: Int = MediaMetadata.MEDIA_TYPE_FOLDER_MIXED,
                 browsable: Boolean = true, playable: Boolean = false, extras: Bundle? = null): MediaItem =
            MediaItem.Builder().setMediaId(id).setMediaMetadata(MediaMetadata.Builder().setTitle(title).setSubtitle(subtitle)
                .setArtworkUri(art?.let(Uri::parse)).setIsBrowsable(browsable).setIsPlayable(playable).setMediaType(type).setExtras(extras).build()).build()

        /** The track a playable item stands for (the queue entry the hub plays). */
        fun trackOf(m: MediaItem): TrackItem? = m.mediaMetadata.extras?.getString(TRACK_KEY)?.let { runCatching { decode(it) }.getOrNull() }

        private fun encode(t: TrackItem) = ArcJson.encodeToString(JsonObject.serializer(), JsonObject(mapOf(
            "id" to JsonPrimitive(t.id), "title" to JsonPrimitive(t.title), "subtitle" to JsonPrimitive(t.subtitle), "image" to JsonPrimitive(t.image),
            "len" to JsonPrimitive(t.lengthSec), "albumId" to JsonPrimitive(t.albumId), "albumTitle" to JsonPrimitive(t.albumTitle),
            "artists" to kotlinx.serialization.json.JsonArray(t.artists.map { JsonPrimitive(it) }), "pid" to JsonPrimitive(t.playbackTrackId), "source" to JsonPrimitive(t.source),
            "lyrics" to JsonPrimitive(t.hasLyrics), "lrc" to JsonPrimitive(t.hasLrc))))

        private fun decode(s: String): TrackItem {
            val o = ArcJson.parseToJsonElement(s).jsonObject
            fun str(k: String) = (o[k] as? JsonPrimitive)?.contentOrNull
            return TrackItem(str("id")!!, str("title") ?: "", str("subtitle") ?: "", str("image"), str("len")?.toDoubleOrNull(), str("albumId"), str("albumTitle"),
                o["artists"]?.jsonArray?.mapNotNull { (it as? JsonPrimitive)?.contentOrNull } ?: emptyList(), playbackTrackId = str("pid"), source = str("source"),
                hasLyrics = str("lyrics") == "true", hasLrc = str("lrc") == "true")
        }

        fun parse(id: String): Pair<String, Map<String, String>> {
            val u = Uri.parse(id)
            val path = (u.host ?: "") + (u.path ?: "")
            return path to u.queryParameterNames.associateWith { u.getQueryParameter(it) ?: "" }
        }
    }

    /** Artwork through [ArtworkProvider] (the car host can't reach the Core itself); [direct] for tests. */
    var direct = false
    private fun art(uri: String?): String? = uri?.let { u -> repo.imageEndpoint?.let { CoreClient.expandImage(it, u, 300) } }?.let { if (direct) it else ArtworkProvider.uriFor(it).toString() }

    private fun trackNode(t: TrackItem, from: String, index: Int): MediaItem =
        node("roon://track/${t.id}?from=$from&index=$index", t.title, t.artists.joinToString(", ").ifEmpty { t.subtitle }, art(t.image),
            MediaMetadata.MEDIA_TYPE_MUSIC, browsable = false, playable = true, extras = Bundle().apply { putString(TRACK_KEY, encode(t)) })

    /** A playable leaf for a track (its metadata carries the track for the hub). */
    fun leafFor(t: TrackItem): MediaItem = trackNode(t, "track:${t.id}", 0)

    private fun offline() = settings().offlineMode

    fun root(): MediaItem = node(ROOT, "ARC")

    /** The children of a node; [Notice] for ARC's car error states. */
    suspend fun children(id: String): List<MediaItem> {
        val (path, q) = parse(id)
        if (path == "root") return listOf(node("roon://home", "Home"), node("roon://library", "Library"), node("roon://browse", "Browse"), node("roon://downloads", "Downloads"))
        if (path == "downloads") return downloadNodes()
        if (offline() && !path.startsWith("download")) throw Notice("offline", "Browse Offline Content while Loom ARC connects to your server")
        if (repo.session?.state?.signedIn != true) throw Notice("notAuthenticated", "Please login to use Loom ARC")
        if (repo.profile == null) throw Notice("noProfile", "No profile selected")
        return when {
            path == "home" -> listOf(
                node("roon://continue-listening", "Continue Listening", browsable = false, playable = true),
                node("roon://home/recently-played", "Recently played"), node("roon://home/listen-later", "Listen Later"),
                node("roon://home/new-releases", "New releases for you"), node("roon://home/roon-playlists", "Playlists by Roon"))
            path == "home/recently-played" -> repo.library.value.played(repo.profile).mapNotNull { r -> r.obj }.distinct().take(40).let { objNodes(it) }
            path == "home/listen-later" -> repo.library.value.listenLaterPending(repo.profile).mapNotNull { e -> e.objectType?.let { t -> e.objectId?.let { t to it } } }.let { objNodes(it) }
            path == "home/new-releases" || path == "home/roon-playlists" -> homeSection(if (path == "home/new-releases") "page.home.new_releases_for_you" else "page.home.roon_editorial_playlists")
            path == "library" -> listOf(node("roon://library/albums", "Albums"), node("roon://library/artists", "Artists"), node("roon://library/playlists", "Playlists"))
            path == "library/albums" || path == "library/artists" -> carList(path.substringAfter('/'), q)
            path == "library/playlists" -> playlistNodes()
            path == "browse" -> listOf(node("roon://browse/genres", "Genres"))
            path == "browse/genres" -> repo.genres().map { (g, label) -> node("roon://genre/${Uri.encode(g)}", label) }
            path.startsWith("genre/") -> {
                val g = Uri.decode(path.removePrefix("genre/"))
                val p = repo.page("/pages/genre") { put("genre", JsonPrimitive(g)) }
                val ids = p.sections.firstOrNull { it.type == "page.genre.your_albums" }?.value?.let { (it as? JsonObject)?.get("albums")?.jsonArray }
                    ?.mapNotNull { (it as? JsonObject)?.get("albumId")?.let { x -> (x as JsonPrimitive).content } }.orEmpty()
                ids.mapNotNull { p.albums[it]?.card() }.map { a -> node("roon://album/${a.id}", a.title, a.subtitle, art(a.image), MediaMetadata.MEDIA_TYPE_ALBUM, playable = true) }
            }
            path.startsWith("album/") -> { val a = repo.album(path.removePrefix("album/")) ?: throw Notice("notFound", "Not found"); a.tracks.mapIndexed { i, t -> trackNode(t, "album:${a.album.id}", i) } }
            path.startsWith("playlist/") -> { val p = repo.playlist(path.removePrefix("playlist/")) ?: throw Notice("notFound", "Not found"); p.tracks.mapIndexed { i, t -> trackNode(t, "playlist:${path.removePrefix("playlist/")}", i) } }
            path.startsWith("artist/") -> {
                val a = repo.artist(path.removePrefix("artist/")) ?: throw Notice("notFound", "Not found")
                a.popular.mapIndexed { i, t -> trackNode(t, "artist:${a.artist.id}", i) } +
                    a.libraryAlbums.map { al -> node("roon://album/${al.id}", al.title, al.subtitle, art(al.image), MediaMetadata.MEDIA_TYPE_ALBUM, playable = true) }
            }
            else -> throw Notice("notFound", "Not found")
        }
    }

    private suspend fun homeSection(type: String): List<MediaItem> {
        val p = repo.page("/pages/home") { put("localTime", JsonPrimitive(java.time.OffsetDateTime.now().withNano(0).toString())); put("whatYouveBeenListeningToPeriod", JsonPrimitive("week")) }
        val f = p.sections.firstOrNull { it.type == type }?.value as? JsonObject ?: return emptyList()
        val albums = f["albums"]?.jsonArray?.mapNotNull { (it as? JsonObject)?.get("albumId")?.let { x -> (x as JsonPrimitive).content } }.orEmpty()
        val pls = f["playlists"]?.jsonArray?.mapNotNull { (it as? JsonObject) }.orEmpty()
        return albums.mapNotNull { p.albums[it]?.card() }.map { a -> node("roon://album/${a.id}", a.title, a.subtitle, art(a.image), MediaMetadata.MEDIA_TYPE_ALBUM, playable = true) } +
            pls.mapNotNull { o -> (o["playlistId"] as? JsonPrimitive)?.contentOrNull?.let { pid -> node("roon://playlist/$pid", (o["name"] as? JsonPrimitive)?.contentOrNull ?: "",
                null, art((o["image"] ?: o["imageUri"])?.let { (it as? JsonPrimitive)?.contentOrNull }), MediaMetadata.MEDIA_TYPE_PLAYLIST, playable = true) } }
    }

    private suspend fun objNodes(objs: List<Pair<String, String>>): List<MediaItem> {
        val ids = objs.filter { it.first != "playlist" }.map { it.second }
        val p = if (ids.isEmpty()) null else repo.metadata(ids)
        return objs.mapNotNull { (t, id) ->
            when (t) {
                "album" -> p?.albums?.get(id)?.card()?.let { a -> node("roon://album/$id", a.title, a.subtitle, art(a.image), MediaMetadata.MEDIA_TYPE_ALBUM, playable = true) }
                "artist" -> p?.artists?.get(id)?.let { a -> node("roon://artist/$id", a.displayName, "Artist", art(a.photoUri ?: a.avatarUri), MediaMetadata.MEDIA_TYPE_ARTIST) }
                "playlist" -> repo.library.value.playlists[id]?.let { pl -> node("roon://playlist/$id", pl.name ?: "", "Playlist", art(pl.image), MediaMetadata.MEDIA_TYPE_PLAYLIST, playable = true) }
                "track" -> p?.tracks?.get(id)?.item(subtitleWithAlbum = true)?.let { t -> trackNode(t, "track:$id", 0) }
                else -> null
            }
        }
    }

    private suspend fun carList(kind: String, q: Map<String, String>): List<MediaItem> {
        val s = settings()
        val sort = if (kind == "albums") CarLibrary.albumSort(s.carAlbums) else CarLibrary.artistSort(s.carArtists)
        val r = repo.carLibrary(kind, sort, q["offset"]?.toIntOrNull(), q["count"]?.toIntOrNull())
        val chunks = r.chunks
        if (r.ids == null && chunks != null) {
            val list = q["chunk"]?.toIntOrNull()?.let { c -> chunks.getOrNull(c)?.children } ?: chunks
            return list.mapIndexed { i, c ->
                if (c.children != null) node("roon://library/$kind?chunk=$i", c.label)
                else node("roon://library/$kind?chunk=$i&offset=${c.offset}&count=${c.count}", c.label)
            }
        }
        val ids = r.ids.orEmpty()
        val p = if (ids.isEmpty()) null else repo.metadata(ids)
        return if (kind == "albums") ids.mapNotNull { p?.albums?.get(it)?.card() }.map { a -> node("roon://album/${a.id}", a.title, a.subtitle, art(a.image), MediaMetadata.MEDIA_TYPE_ALBUM, playable = true) }
        else ids.mapNotNull { p?.artists?.get(it) }.map { a -> node("roon://artist/${a.artistId}", a.displayName, null, art(a.photoUri ?: a.avatarUri), MediaMetadata.MEDIA_TYPE_ARTIST) }
    }

    private fun playlistNodes(): List<MediaItem> {
        val pls = repo.library.value.playlists.values.toList()
        val sorted = when (settings().carPlaylists) {
            "trackCount" -> pls.sortedByDescending { it.itemCount ?: 0 }
            "length" -> pls.sortedByDescending { it.lengthSeconds ?: 0.0 }
            "dateModified" -> pls.sortedByDescending { it.modificationTime?.toString() ?: "" }
            else -> pls.sortedBy { (it.name ?: "").lowercase() }
        }
        return sorted.map { pl -> node("roon://playlist/${pl.playlistId}", pl.name ?: "", "${pl.itemCount ?: 0} tracks", art(pl.image), MediaMetadata.MEDIA_TYPE_PLAYLIST, playable = true) }
    }

    private fun downloadNodes(): List<MediaItem> {
        val d = downloads() ?: return emptyList()
        return d.state.items.filter { it.status == "completed" }.sortedByDescending { it.completedAt }.map { i ->
            node("roon://${i.objectType}/${i.objectId}", i.title.ifEmpty { i.objectId }, i.subtitle, art(i.image),
                if (i.objectType == "album") MediaMetadata.MEDIA_TYPE_ALBUM else MediaMetadata.MEDIA_TYPE_PLAYLIST, playable = true)
        }
    }

    /** What a played item means: a track in its context (play from here), an album or playlist (play now), Continue Listening. */
    suspend fun resolvePlay(id: String): Pair<List<TrackItem>, Int> {
        val (path, q) = parse(id)
        val from = q["from"]; val index = q["index"]?.toIntOrNull() ?: 0
        if (path.startsWith("track/") && from != null) {
            val (kind, oid) = from.substringBefore(':') to from.substringAfter(':')
            val list = when (kind) {
                "album" -> albumTracks(oid)
                "playlist" -> playlistTracks(oid)
                "artist" -> repo.artist(oid)?.popular.orEmpty()
                else -> repo.tracks(listOf(oid)).map { it.item(subtitleWithAlbum = true) }
            }
            return list to index.coerceIn(0, (list.size - 1).coerceAtLeast(0))
        }
        if (path.startsWith("album/")) return albumTracks(path.removePrefix("album/")) to 0
        if (path.startsWith("playlist/")) return playlistTracks(path.removePrefix("playlist/")) to 0
        if (path == "continue-listening") {
            val p = repo.profile ?: return emptyList<TrackItem>() to 0
            val s = repo.session ?: return emptyList<TrackItem>() to 0
            val cs = s.withCore { codes.noa.arc.proto.ContinueListening.select(it, p, s.state.zoneId) } ?: return emptyList<TrackItem>() to 0
            return repo.continueQueue(codes.noa.arc.ui.model.ContinueCard(cs, cs.trackIds.size - cs.index, cs.zoneName ?: "", ""))
        }
        return emptyList<TrackItem>() to 0
    }

    /** Offline the album comes from the page cache of its download. */
    private suspend fun albumTracks(id: String): List<TrackItem> =
        (if (offline()) downloads()?.loadPage("album", id)?.let { codes.noa.arc.ui.model.AlbumMapper.map(it, id) } else repo.album(id))?.tracks.orEmpty()

    private suspend fun playlistTracks(id: String): List<TrackItem> =
        (if (offline()) downloads()?.loadPage("playlist", id)?.let { codes.noa.arc.ui.model.PageMappers.playlist(it) } else repo.playlist(id))?.tracks.orEmpty()

    /** Voice / car search (`onSearch`): `/pages/search` online, the downloads' titles offline. */
    suspend fun search(query: String): List<MediaItem> {
        if (offline()) {
            val hits = downloadNodes().filter { it.mediaMetadata.title?.toString()?.contains(query, ignoreCase = true) == true }
            if (hits.isEmpty()) throw Notice("search-no-downloads", "No downloads match \"$query\"")
            return hits
        }
        val r = repo.search(query)
        val out = ArrayList<MediaItem>()
        r.top?.let { a -> out += node("roon://${a.kind}/${a.id}", a.title, a.subtitle, art(a.image), playable = a.kind == "album" || a.kind == "playlist", browsable = a.kind != "track") }
        r.albums.forEach { a -> out += node("roon://album/${a.id}", a.title, a.subtitle, art(a.image), MediaMetadata.MEDIA_TYPE_ALBUM, playable = true) }
        r.artists.forEach { a -> out += node("roon://artist/${a.id}", a.name, "Artist", art(a.image), MediaMetadata.MEDIA_TYPE_ARTIST) }
        r.tracks.forEachIndexed { i, t -> out += trackNode(t, "track:${t.id}", 0).also { if (i > 30) return@forEachIndexed } }
        if (out.isEmpty()) throw Notice("search-no-results", "No results for \"$query\"")
        return out.distinctBy { it.mediaId }
    }
}
