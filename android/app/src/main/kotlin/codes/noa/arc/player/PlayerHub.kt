package codes.noa.arc.player

import codes.noa.arc.data.streamQuality
import android.content.ComponentName
import android.content.Context
import android.net.ConnectivityManager
import android.net.NetworkCapabilities
import android.net.Uri
import android.os.Bundle
import androidx.annotation.OptIn
import androidx.media3.common.AudioAttributes
import androidx.media3.common.C
import androidx.media3.common.Format
import androidx.media3.common.MimeTypes
import androidx.media3.exoplayer.DecoderReuseEvaluation
import androidx.media3.exoplayer.analytics.AnalyticsListener
import androidx.media3.common.MediaItem
import androidx.media3.common.MediaMetadata
import androidx.media3.common.Player
import androidx.media3.common.util.UnstableApi
import androidx.media3.datasource.okhttp.OkHttpDataSource
import androidx.media3.exoplayer.ExoPlayer
import androidx.media3.exoplayer.source.ConcatenatingMediaSource2
import androidx.media3.exoplayer.source.MediaSource
import androidx.media3.exoplayer.source.ProgressiveMediaSource
import androidx.media3.session.MediaController
import androidx.media3.session.SessionToken
import codes.noa.arc.data.ArcRepository
import codes.noa.arc.data.UserSettings
import codes.noa.arc.proto.ContinueSession
import codes.noa.arc.proto.HeardRanges
import codes.noa.arc.proto.Quality
import codes.noa.arc.proto.RadioType
import codes.noa.arc.proto.toJson
import codes.noa.arc.ui.model.item
import codes.noa.arc.proto.SessionArtist
import codes.noa.arc.proto.playHistoryMutation
import codes.noa.arc.ui.model.TrackItem
import codes.noa.arc.player.usb.UsbDacManager
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import java.time.Instant
import kotlin.math.min
import kotlin.math.pow

enum class RepeatMode { Off, All, One }

/** ARC's signal path source line: codec, rate, depth, channels ("FLAC 48 kHz 24bit 2ch"). */
fun sourceLabel(f: Format): String {
    val codec = when (f.sampleMimeType) {
        MimeTypes.AUDIO_FLAC -> "FLAC"; MimeTypes.AUDIO_ALAC -> "ALAC"; MimeTypes.AUDIO_AAC -> "AAC"; MimeTypes.AUDIO_MPEG -> "MP3"
        MimeTypes.AUDIO_OPUS -> "Opus"; MimeTypes.AUDIO_VORBIS -> "Vorbis"; MimeTypes.AUDIO_RAW, MimeTypes.AUDIO_WAV -> "PCM"
        else -> f.sampleMimeType?.substringAfter('/')?.uppercase() ?: "Audio"
    }
    val rate = if (f.sampleRate > 0) (if (f.sampleRate % 1000 == 0) "${f.sampleRate / 1000} kHz" else "%.1f kHz".format(java.util.Locale.ROOT, f.sampleRate / 1000.0)) else null
    val bits = when (f.pcmEncoding) { C.ENCODING_PCM_16BIT -> "16bit"; C.ENCODING_PCM_24BIT -> "24bit"; C.ENCODING_PCM_32BIT -> "32bit"; C.ENCODING_PCM_FLOAT -> "32bit float"; else -> null }
    val ch = if (f.channelCount > 0) "${f.channelCount}ch" else null
    return listOfNotNull(codec, rate, bits, ch).joinToString(" ")
}

/** What a settled Now Playing pager page asks of the player. */
enum class PagerSkip { None, Next, Jump }

/** The pager settled on [target] while the queue is at [current]: nothing, the next track, or a jump. */
fun pagerSkip(current: Int, target: Int, size: Int): PagerSkip = when {
    target == current || target !in 0 until size -> PagerSkip.None
    target == current + 1 -> PagerSkip.Next
    else -> PagerSkip.Jump
}

data class NowPlaying(
    val queue: List<TrackItem> = emptyList(),
    val index: Int = -1,
    val isPlaying: Boolean = false,
    val positionMs: Long = 0,
    val durationMs: Long = 0,
    /** The track is asked for but not heard yet: its file is looked up or its stream is still filling. */
    val buffering: Boolean = false,
    val shuffle: Boolean = false,
    val repeat: RepeatMode = RepeatMode.Off,
    /** The worst tier of the whole signal path ("Lossless", "Lossy"). */
    val qualityLabel: String? = null,
    /** What the Core did to the track before it got here ([codes.noa.arc.proto.sourcePath]). */
    val sourcePath: List<codes.noa.arc.proto.PathStep> = emptyList(),
    /** What the decoder gets, ARC's signal path "Source" ("FLAC 96 kHz 24bit 2ch"). */
    val sourceFormat: String? = null,
    val error: String? = null,
    /** A Roon Radio session is feeding the queue. */
    val radioActive: Boolean = false,
) {
    val current: TrackItem? get() = queue.getOrNull(index)
    val upcoming: List<TrackItem> get() = if (index < 0) queue else queue.drop(index + 1)
}

/**
 * Owns the ExoPlayer, the ARC queue and the reporting around it (playHistory, continue_listening).
 * The [PlaybackService] wraps [player] in a MediaSession for the notification and system controls.
 */
@OptIn(UnstableApi::class)
class PlayerHub(private val ctx: Context, private val repo: ArcRepository, private val routing: RoutingCallFactory,
                val usb: UsbDacManager? = null, private val muse: codes.noa.arc.player.usb.MuseHost = codes.noa.arc.player.usb.NoMuseHost,
                private val downloads: () -> codes.noa.arc.proto.Downloads? = { null }, private val direct: codes.noa.arc.player.direct.DirectHost? = null, private val streamRetries: Int = 6,
                private val settings: () -> UserSettings) {
    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.Main.immediate)
    private val resolver = MediaResolver { repo.session }
    private val _state = MutableStateFlow(NowPlaying())
    val state: StateFlow<NowPlaying> = _state.asStateFlow()
    private var controller: MediaController? = null
    private var resolveJob: Job? = null

    // ---- the stored queue (ARC's PlayQueuePreferences, transport/playqueue2.dart storeState/loadState) ----
    private val store = QueueStore(ctx.filesDir, CoroutineScope(SupervisorJob() + Dispatchers.IO))
    /**
     * A queue that is not loaded into the player, restored at start or left by a stream that failed ([failed]): it shows
     * (mini player, Now Playing, the session) paused at its position, and nothing goes to the Core until play ([wake]).
     */
    @Volatile var dormant = false
        private set
    /** The session player follows [dormant] (it shows the restored track while the ExoPlayer is empty). */
    var onDormantChanged: () -> Unit = {}

    /**
     * The queue stored last time, read off the main thread by AppGraph before the first frame: same queue and current
     * track, its position, shuffle (with the original order kept) and repeat, paused. Only the same Core and profile's.
     */
    fun restore(saved: Pair<StoredQueue, StoredPosition>?) {
        val (q, p) = saved ?: return
        val session = repo.session?.state ?: return
        if (q.coreId != session.coreId || q.profileId != session.profileId) return
        val r = QueueSnapshot.restore(q, p) ?: return
        val cur = r.queue.getOrNull(r.index)
        val restored = NowPlaying(queue = r.queue, index = r.index, shuffle = r.shuffle, repeat = r.repeat, positionMs = r.positionMs,
            durationMs = r.durationMs.takeIf { it > 0 } ?: ((cur?.lengthSec ?: 0.0) * 1000).toLong())
        // Only into an untouched hub: a play that came first wins.
        if (_state.compareAndSet(NowPlaying(), restored)) { original = r.original; dormant = cur != null }
    }

    /**
     * After the first frame: the media session (notification, lock screen, Bluetooth) is bound, so it shows the
     * restored track. Its player is created here rather than during start.
     */
    fun attachSession() { if (dormant) { ensureService(); onDormantChanged() } }

    /** The restored track as the session shows it before it is loaded (no URI: it never reaches the ExoPlayer). */
    fun dormantItem(): Triple<MediaItem, Long, Long>? {
        if (!dormant) return null
        val s = _state.value; val t = s.current ?: return null
        val md = MediaMetadata.Builder().setTitle(t.title).setArtist(t.artists.joinToString(", ")).setAlbumTitle(t.albumTitle)
            .setArtworkUri(repo.imageEndpoint?.let { ep -> codes.noa.arc.proto.CoreClient.expandImage(ep, t.image, 600)?.let { ArtworkProvider.uriFor(it) } }).build()
        return Triple(MediaItem.Builder().setMediaId(t.id).setMediaMetadata(md).build(), s.positionMs, s.durationMs)
    }

    /** Play on the restored queue (the play button, the notification, a headset): the current track resolves now, at its position. */
    fun wake() {
        if (!dormant) return
        val s = _state.value
        if (s.index < 0) { setDormant(false); return }
        startAt(s.queue, s.index, s.positionMs)
    }

    private fun setDormant(on: Boolean) { if (dormant != on) { dormant = on; onDormantChanged() } }

    /** Queue, current index and shuffle (with the original order) go to disk when they change; worked out and written off the main thread. */
    private fun persistQueue() {
        val s = _state.value; val orig = original
        val core = repo.session?.state?.coreId; val prof = repo.profile
        if (s.queue.isEmpty()) { store.clear(); return }
        store.saveQueue { QueueSnapshot.of(s.queue, s.index, orig, s.shuffle, core, prof) }
    }

    /** Position, duration and repeat: on pause, seek, track change, stop and when the app goes to the background. */
    private fun persistPosition() {
        val s = _state.value
        val pos = if (dormant || controllerless()) s.positionMs else player.currentPosition.coerceAtLeast(0)
        val dur = if (dormant || controllerless()) s.durationMs else player.duration.takeIf { it > 0 } ?: s.durationMs
        store.savePosition(StoredPosition(pos, dur, QueueSnapshot.loopMode(s.repeat)))
    }
    private var playerMade = false
    private fun controllerless() = !playerMade

    /** The app leaves the screen or its task goes: the position is written as it is now. */
    fun saveNow() { if (_state.value.queue.isNotEmpty()) persistPosition() }

    private val dataSource by lazy {
        SegmentDataSource.Factory(OkHttpDataSource.Factory(routing)).apply {
            renew = { id, q -> kotlinx.coroutines.runBlocking { resolver.resolve(id, q) }.uris }
        }
    }
    @Volatile private var wantsToPlay = false
    private val retry = SegmentDataSource.RetryPolicy(streamRetries) { wantsToPlay }
    private val progressive by lazy { streaming(dataSource, retry) }

    val player: ExoPlayer by lazy {
        playerMade = true
        // ALAC goes to Apple's reference decoder ahead of MediaCodec (doc 15); everything else as Media3 picks.
        // Audio goes bit-perfect to a USB DAC when the driver is on (docs/arc-usb.md), else to Android's output.
        // MUSE (docs/arc-protocol.md 19) runs in the sink, in front of both outputs.
        ExoPlayer.Builder(ctx, codes.noa.arc.player.alac.ArcRenderersFactory(ctx, usb, muse, direct))
            .setAudioAttributes(AudioAttributes.Builder().setUsage(C.USAGE_MEDIA).setContentType(C.AUDIO_CONTENT_TYPE_MUSIC).build(), true)
            .setHandleAudioBecomingNoisy(true)
            // On the USB driver no AudioTrack runs, so nothing in the audio HAL keeps the CPU awake: hold a wake
            // lock while playing (network: streams are fetched as they play).
            .setWakeMode(C.WAKE_MODE_NETWORK)
            .build().also {
                it.addListener(listener)
                usb?.let { u -> followUsb(it, u) }
                it.addAnalyticsListener(object : AnalyticsListener {
                    override fun onAudioInputFormatChanged(eventTime: AnalyticsListener.EventTime, format: Format, decoderReuseEvaluation: DecoderReuseEvaluation?) {
                        _state.value = _state.value.copy(sourceFormat = sourceLabel(format))
                    }
                })
            }
    }

    /**
     * USB driver and "audio becoming noisy": when the driver takes the DAC from Android's USB audio, Android sees its
     * output go away and would pause us; so while the driver has (or is about to take) a DAC, that pause is off, and
     * an unplug of the playing DAC pauses instead, as Android does when headphones go.
     */
    private fun followUsb(p: ExoPlayer, u: UsbDacManager) {
        u.onUnplugged = { if (p.playWhenReady) p.pause() }
        scope.launch {
            u.state.collect { st -> p.setHandleAudioBecomingNoisy(!(st.enabled && (st.active != null || st.devices.isNotEmpty()))) }
        }
    }

    // ---- reporting state ----
    private var heard = HeardRanges()
    private var heardTrack: TrackItem? = null
    private var heardFormat: String? = null

    private fun quality(): Quality {
        val s = settings()
        val cm = ctx.getSystemService(ConnectivityManager::class.java)
        val caps = cm?.getNetworkCapabilities(cm.activeNetwork)
        val cellular = caps?.hasTransport(NetworkCapabilities.TRANSPORT_CELLULAR) == true
        return s.streamQuality(cellular)
    }

    /*
     * Queue model (doc 6.1): the ARC queue lives in [state]; the ExoPlayer playlist only ever holds the current track
     * and the next one. Each is resolved (playback/info + playbackuri) just before it is needed, because transcodes
     * expire 30 min after their /playback/info and TIDAL URLs are signed, so resolving a whole album up front fails
     * half way through. The next track is resolved while the current one plays, which keeps gapless transitions.
     */
    private var nextJob: Job? = null
    @Volatile private var original: List<TrackItem> = emptyList()

    /** Downloaded files (any format the store has: FLAC, Ogg FLAC/Opus, MP4 ALAC/AAC, MP3, WAV/AIFF, DSF/DFF). */
    private val files by lazy { ProgressiveMediaSource.Factory(androidx.media3.datasource.DefaultDataSource.Factory(ctx), codes.noa.arc.player.dsd.ArcExtractors) }

    /**
     * A downloaded track plays from its file with the playback info stored with it (16.6: ARC short-circuits to the file
     * when the download is complete); otherwise it is resolved on the Core, which offline mode never asks.
     */
    private suspend fun resolveSource(t: TrackItem, q: Quality): MediaSource = withContext(Dispatchers.IO) {
        val id = t.playbackTrackId ?: t.id
        val dl = downloads()
        val f = dl?.fileFor(id) ?: dl?.fileFor(t.id)
        if (f != null) {
            val info = dl!!.playbackInfoFor(id) ?: dl.playbackInfoFor(t.id) ?: codes.noa.arc.proto.PlaybackInfo()
            val r = ResolvedMedia(id, Uri.fromFile(f).toString(), null, info, q, dl.track(id) ?: dl.track(t.id))
            return@withContext files.createMediaSource(metadata(t, r).buildUpon().setUri(Uri.fromFile(f)).build())
        }
        if (settings().offlineMode) throw PlaybackException("This track isn't downloaded. Go online to play it.")
        source(t, resolver.resolve(id, q))
    }

    /** Offline, only downloaded tracks play (18.2): the queue keeps the rest out. */
    private fun playable(tracks: List<TrackItem>): List<TrackItem> {
        if (!settings().offlineMode) return tracks
        val dl = downloads() ?: return emptyList()
        return tracks.filter { dl.fileFor(it.playbackTrackId ?: it.id) != null || dl.fileFor(it.id) != null }
    }

    /**
     * Replace the queue with [tracks] and start at [start]. A running radio session is replaced, so it ends. [from] is the
     * album, playlist, artist or composition the play starts from (objectType to objectId): it goes to Recent Activity
     * as ARC sends it, a `recent` mutation of type `play` and a sync (captured: 2 s after the play). A lone track,
     * the queue, a mix or a folder record nothing, like ARC (its Track tile play left no recent on a real Core).
     */
    fun play(all: List<TrackItem>, start0: Int = 0, positionMs: Long = 0, from: Pair<String, String>? = null) {
        val tracks = playable(all)
        if (tracks.isEmpty()) { if (all.isNotEmpty()) _state.value = _state.value.copy(error = "Nothing here is downloaded. Go online or listen to your Downloads."); return }
        val start = all.getOrNull(start0)?.let { s -> tracks.indexOfFirst { it.id == s.id } }?.takeIf { it >= 0 } ?: 0
        endRadio()
        original = tracks
        startAt(tracks, start.coerceIn(0, tracks.size - 1), positionMs)
        from?.let { (t, id) -> scope.launch { runCatching { repo.recordPlay("play", t, id) } } }
    }

    // ---- Roon Radio (doc 5.5, Core report 2.8; flow from ARC's RoonRadio, transport/roon_radio.dart) ----
    private var radioJob: Job? = null

    /** "Start radio" on a track, album or artist: a new session whose first track (the seed's, `preplayTrackFromSeed`) plays now. */
    fun startRadio(type: RadioType, objectId: String) {
        val ctl = repo.radio ?: return
        radioJob?.cancel()
        _state.value = _state.value.copy(error = null, buffering = true)
        radioJob = scope.launch {
            val s = settings()
            val first = runCatching { ctl.start(type, objectId, preplay = true, limitToLibrary = s.radioLibraryOnly, filterExplicit = s.radioExplicitFilter, firstCount = 1).second }
                .getOrElse { e -> _state.value = _state.value.copy(error = (if (type == RadioType.PlayArtist) "Couldn't play this artist" else "Couldn't Start Roon Radio") + (e.message?.let { ": $it" } ?: ""), buffering = false); return@launch }
            if (first.isEmpty()) { _state.value = _state.value.copy(error = if (type == RadioType.PlayArtist) "Nothing by this artist to play." else "Roon Radio: Nothing similar to play!", buffering = false); return@launch }
            // Recent Activity: a `recent` of type `radio` on the seed (real recents carry `radio` album entries).
            if (type != RadioType.Genre) runCatching { repo.recordPlay("radio", type.seed, objectId) }
            val items = first.map { it.item(subtitleWithAlbum = true).copy(playedHow = "radio") }
            original = items
            _state.value = _state.value.copy(radioActive = true)
            startAt(items, 0)
        }
    }

    /** Auto radio (the queue sheet's switch) starts when the last item has about 30 s left (doc 13.1). */
    private val autoRadio = AutoRadioTimer(scope) { startAutoRadio() }

    /**
     * Radio around the end of the queue. With a session running, the next radio track is queued as soon as the last
     * item starts (ARC's `_manageSessionActive` sets the radio's next item right away). Without one, the auto radio
     * timer is (re-)armed. Driven by player and queue events only.
     */
    private fun radioCheck(autoRadioOn: Boolean = settings().autoRadio) {
        val s = _state.value
        val ctl = repo.radio ?: return
        if (ctl.active == null) { armAutoRadio(autoRadioOn); return }
        autoRadio.cancel()
        if (s.index < 0 || s.repeat != RepeatMode.Off || s.index + 1 < s.queue.size) return
        if (radioJob?.isActive == true) return
        val seed = s.current ?: return
        radioJob = scope.launch { appendRadio(seed, runCatching { ctl.take(1) }.getOrDefault(emptyList())) }
    }

    private fun armAutoRadio(on: Boolean = settings().autoRadio) {
        val s = _state.value
        val dur = player.duration.takeIf { it > 0 } ?: ((s.current?.lengthSec ?: 0.0) * 1000).toLong()
        autoRadio.update(AutoRadioTimer.Facts(s.index, s.queue.size, s.repeat == RepeatMode.Off,
            enabled = on && repo.radio?.active == null && radioJob?.isActive != true, playing = player.isPlaying,
            positionMs = player.currentPosition.coerceAtLeast(0), durationMs = dur))
    }

    /** The timer fired: a `trackRadio` session seeded from the playing (last) track, its first track queued behind it. */
    private fun startAutoRadio() {
        val ctl = repo.radio ?: return
        val seed = _state.value.current ?: return
        if (ctl.active != null || radioJob?.isActive == true) return
        radioJob = scope.launch {
            val set = settings()
            val got = runCatching { ctl.start(RadioType.Track, seed.id, preplay = false, limitToLibrary = set.radioLibraryOnly, filterExplicit = set.radioExplicitFilter, firstCount = 1).second }
                .getOrDefault(emptyList())
            _state.value = _state.value.copy(radioActive = ctl.active != null)
            appendRadio(seed, got)
        }
    }

    /**
     * Queue radio tracks behind [seed] if it is still the last item. When the seed already ended while the request ran
     * (a short last track, a seek into its tail), playback goes on with the first radio track instead of stopping.
     */
    private fun appendRadio(seed: TrackItem, got: List<codes.noa.arc.proto.TrackLite>) {
        val now = _state.value
        if (got.isEmpty() || now.index + 1 < now.queue.size || now.current?.id != seed.id) return
        val items = got.map { it.item(subtitleWithAlbum = true).copy(playedHow = "radio") }
        _state.value = now.copy(queue = now.queue + items, radioActive = true)
        original = original + items
        persistQueue()
        if (player.playbackState == Player.STATE_ENDED) startAt(_state.value.queue, now.index + 1) else ensureNext()
    }

    /** Ends the session on the Core (queue replaced, switch off, playback stopped) and drops queued radio tracks. */
    private fun endRadio(dropUpcoming: Boolean = false) {
        val ctl = repo.radio ?: return
        autoRadio.cancel()
        radioJob?.cancel()
        if (dropUpcoming) {
            val s = _state.value
            val keep = s.queue.take(s.index + 1) + s.queue.drop(s.index + 1).filter { it.playedHow != "radio" }
            if (keep.size != s.queue.size) { _state.value = s.copy(queue = keep); upcomingChanged(); persistQueue() }
        }
        _state.value = _state.value.copy(radioActive = false)
        if (ctl.active != null) scope.launch { runCatching { ctl.end() } }
    }

    /** The queue sheet's Roon Radio switch ("Starts after the music ends"). */
    fun setAutoRadio(on: Boolean) { if (on) radioCheck(autoRadioOn = true) else endRadio(dropUpcoming = true) }

    /**
     * The current track can't go on (no network, a server that refuses): it stays where it was, unloaded, and any play
     * button starts it again from there ([wake]).
     */
    private fun failed(message: String, positionMs: Long) {
        resolveJob?.cancel(); nextJob?.cancel()
        player.stop(); player.clearMediaItems()
        val s = _state.value
        _state.value = s.copy(error = message, buffering = false, isPlaying = false, positionMs = positionMs,
            durationMs = ((s.current?.lengthSec ?: 0.0) * 1000).toLong().takeIf { it > 0 } ?: s.durationMs)
        setDormant(true)
        persistPosition()
    }

    /** The track heard until its stream failed: started again, it is still the same listen (one playHistory). */
    private var heardGoesOn: String? = null

    private fun startAt(tracks: List<TrackItem>, start: Int, positionMs: Long = 0) {
        if (heardGoesOn != tracks[start].id || heardTrack?.id != heardGoesOn) { heardGoesOn = null; finishHeard(player.currentPosition) }
        resolveJob?.cancel(); nextJob?.cancel()
        player.stop(); player.clearMediaItems()
        // Repeat one is the player's own mode: a restored one is applied with the first load.
        player.repeatMode = if (_state.value.repeat == RepeatMode.One) Player.REPEAT_MODE_ONE else Player.REPEAT_MODE_OFF
        _state.value = _state.value.copy(queue = tracks, index = start, error = null, buffering = true, positionMs = positionMs, sourcePath = emptyList())
        setDormant(false)
        persistQueue()
        ensureService()
        val q = quality()
        resolveJob = scope.launch {
            val src = runCatching { resolveSource(tracks[start], q) }
                .getOrElse { e ->
                    if (e is kotlinx.coroutines.CancellationException) throw e
                    android.util.Log.w("ArcPlayer", "resolving ${tracks[start].id} failed", e)
                    failed(e.message ?: e.javaClass.simpleName, positionMs); return@launch
                }
            player.setMediaSource(src, positionMs); player.prepare(); player.play()
            ensureNext()
            radioCheck()
        }
    }

    /** Index in the ARC queue of the track that follows the current one (wraps with repeat all). */
    private fun nextIndex(): Int? {
        val s = _state.value
        val n = s.index + 1
        return when { n < s.queue.size -> n; s.repeat == RepeatMode.All && s.queue.isNotEmpty() -> 0; else -> null }
    }

    /** Make sure the player has the next queue item appended (resolving it now). */
    private fun ensureNext() {
        if (player.currentMediaItemIndex + 1 < player.mediaItemCount) return
        val ni = nextIndex() ?: return
        val t = _state.value.queue[ni]
        val q = quality()
        nextJob?.cancel()
        nextJob = scope.launch {
            val src = runCatching { resolveSource(t, q) }.getOrNull() ?: return@launch
            if (_state.value.queue.getOrNull(nextIndex() ?: -1)?.id == t.id && player.currentMediaItemIndex + 1 >= player.mediaItemCount) player.addMediaSource(src)
        }
    }

    /** The upcoming part of the queue changed: drop the prepared next item and prepare the new one. */
    private fun upcomingChanged() {
        nextJob?.cancel()
        if (dormant) return   // nothing is loaded yet: the next track is resolved after play
        val cur = player.currentMediaItemIndex
        if (cur + 1 < player.mediaItemCount) player.removeMediaItems(cur + 1, player.mediaItemCount)
        ensureNext()
        armAutoRadio()   // the queue's tail changed
    }

    /** ARC ends radio when non-radio tracks are added ("radio session ended because non-radio tracks have been added to the queue"). */
    private fun manualAdd() { if (repo.radio?.active != null || _state.value.radioActive) endRadio(dropUpcoming = true) }

    fun addNext(t: TrackItem) {
        manualAdd()
        val s = _state.value
        if (s.index < 0) { play(listOf(t)); return }
        _state.value = s.copy(queue = s.queue.toMutableList().apply { add(s.index + 1, t) })
        original = original + t
        upcomingChanged()
        persistQueue()
    }

    fun addToQueue(t: TrackItem) {
        manualAdd()
        val s = _state.value
        if (s.index < 0) { play(listOf(t)); return }
        _state.value = s.copy(queue = s.queue + t)
        original = original + t
        if (s.index + 1 == s.queue.size) upcomingChanged()
        persistQueue()
    }

    fun clearUpcoming() {
        val s = _state.value
        _state.value = s.copy(queue = s.queue.take(s.index + 1))
        upcomingChanged()
        persistQueue()
        if (!dormant) radioCheck()
    }

    /** ARC's "Clear all" (shown when nothing comes after the current track): the queue goes, the current track too. */
    fun clearAll() {
        finishHeard(player.currentPosition)
        resolveJob?.cancel(); nextJob?.cancel()
        endRadio(dropUpcoming = true)
        player.stop(); player.clearMediaItems()
        original = emptyList()
        _state.value = _state.value.copy(queue = emptyList(), index = -1, isPlaying = false, positionMs = 0, durationMs = 0, buffering = false, error = null)
        setDormant(false)
        upcomingChanged()
        persistQueue()
    }

    fun toggle() {
        if (dormant) { wake(); return }
        if (player.isPlaying || (player.playbackState == Player.STATE_BUFFERING && player.playWhenReady)) player.pause() else { if (player.playbackState == Player.STATE_ENDED) player.seekTo(0, 0); player.play() }
    }
    fun next() {
        if (!dormant && player.currentMediaItemIndex + 1 < player.mediaItemCount) player.seekToNextMediaItem()
        else nextIndex()?.let { startAt(_state.value.queue, it) }
    }
    fun previous() {
        val s = _state.value
        val pos = if (dormant) s.positionMs else player.currentPosition
        if (pos > 3000 || s.index <= 0) seekTo(0) else startAt(s.queue, s.index - 1)
    }
    fun seekTo(ms: Long) {
        // Before play the restored track only moves its position (seek bar, the session's seek).
        if (dormant) { _state.value = _state.value.copy(positionMs = ms.coerceAtLeast(0)); persistPosition(); onDormantChanged(); return }
        player.seekTo(ms)
    }

    /**
     * The Now Playing pager (ARC's `ActiveTrackPagedBuilder`) settled on queue item [index]: the next page skips ahead
     * like next(), any other page starts that item. Unlike [play] the queue, its original order and a running radio
     * session stay; unlike [previous] the page before always goes back a track (no restart after 3 s).
     */
    fun skipTo(index: Int) {
        val s = _state.value
        when (pagerSkip(s.index, index, s.queue.size)) {
            PagerSkip.None -> {}
            PagerSkip.Next -> next()
            PagerSkip.Jump -> startAt(s.queue, index)
        }
    }

    /** Shuffle reorders the upcoming part of the ARC queue; turning it off restores the original order. */
    fun setShuffle(on: Boolean) {
        val s = _state.value
        val done = s.queue.take(s.index + 1)
        val upcoming = if (on) s.queue.drop(s.index + 1).shuffled() else QueueSnapshot.originalOrder(s.queue.drop(s.index + 1), original)
        _state.value = s.copy(queue = done + upcoming, shuffle = on)
        upcomingChanged()
        persistQueue()
    }

    fun cycleRepeat() {
        val n = when (_state.value.repeat) { RepeatMode.Off -> RepeatMode.All; RepeatMode.All -> RepeatMode.One; RepeatMode.One -> RepeatMode.Off }
        // Repeat all is handled by the queue (nextIndex wraps); only repeat one is the player's own mode.
        if (!dormant) player.repeatMode = if (n == RepeatMode.One) Player.REPEAT_MODE_ONE else Player.REPEAT_MODE_OFF
        _state.value = _state.value.copy(repeat = n)
        upcomingChanged()
        persistPosition()
        if (!dormant) radioCheck()
    }
    fun tick() {
        if (dormant) return   // the restored position stays until the track is loaded
        _state.value = _state.value.copy(positionMs = player.currentPosition.coerceAtLeast(0), durationMs = player.duration.takeIf { it > 0 } ?: 0)
    }

    // ---- media sources ----
    private fun metadata(t: TrackItem, r: ResolvedMedia): MediaItem {
        // Volume leveling's loudness travels with the item to the sink (19.3.5); Auto uses the album pair while the
        // queue plays an album's tracks in a row (a neighbour from the same album) [inf].
        val q = _state.value.queue
        val i = q.indexOfFirst { it.id == t.id }
        val albumRun = t.albumId != null && i >= 0 && (q.getOrNull(i - 1)?.albumId == t.albumId || q.getOrNull(i + 1)?.albumId == t.albumId)
        val extras = Bundle().apply {
            putString("trackId", t.id); putString("format", r.format)
            r.info.trackGainDb?.let { putDouble("gainDb", it) }; r.info.trackPeakDb?.let { putDouble("peakDb", it) }
            r.info.albumGainDb?.let { putDouble("albumGainDb", it) }; r.info.albumPeakDb?.let { putDouble("albumPeakDb", it) }
            putBoolean("albumRun", albumRun)
            putString("sourcePath", codes.noa.arc.proto.ArcJson.encodeToString(pathSerializer, codes.noa.arc.proto.sourcePath(r.info, r.quality, r.file)))
        }
        return MediaItem.Builder().setMediaId(t.id)
            .setMediaMetadata(MediaMetadata.Builder().setTitle(t.title).setArtist(t.artists.joinToString(", ")).setAlbumTitle(t.albumTitle)
                // Through the artwork provider: it fetches with the Core's pinned certificate, which the session's
                // bitmap loader (notification, lock screen, Bluetooth) cannot.
                .setArtworkUri(repo.imageEndpoint?.let { ep -> codes.noa.arc.proto.CoreClient.expandImage(ep, t.image, 600)?.let { ArtworkProvider.uriFor(it) } })
                .setExtras(extras).build())
            .build()
    }

    /** Direct file: one progressive item. HLS: the per-segment Ogg streams concatenated into one timeline item. */
    fun source(t: TrackItem, r: ResolvedMedia): MediaSource = mediaSourceFor(progressive, dataSource, metadata(t, r), r)

    companion object {
        private val pathSerializer = kotlinx.serialization.builtins.ListSerializer(codes.noa.arc.proto.PathStep.serializer())

        /** Media sources over [segments], which outlive an expired URL and a lost connection. */
        fun streaming(segments: SegmentDataSource.Factory, retry: SegmentDataSource.RetryPolicy): ProgressiveMediaSource.Factory =
            ProgressiveMediaSource.Factory(segments, codes.noa.arc.player.dsd.ArcExtractors).setLoadErrorHandlingPolicy(retry)

        /**
         * Direct file: one progressive item (Range-capable). HLS: the Core's segments are standalone Ogg Opus/FLAC
         * streams, which Media3's HLS extractors do not read, so each segment is a progressive Ogg source and the
         * segments are concatenated into ONE timeline item (gapless enough per doc 11.1). [segments] must be the data
         * source factory behind [progressive]; it learns each segment's start time to rebase the Ogg granules.
         */
        fun mediaSourceFor(progressive: ProgressiveMediaSource.Factory, segments: SegmentDataSource.Factory, item: MediaItem, r: ResolvedMedia): MediaSource {
            segments.lease(r.trackId, r.quality, r.uris)
            val hls = r.hls ?: return progressive.createMediaSource(item.buildUpon().setUri(r.directUri).build())
            val b = ConcatenatingMediaSource2.Builder().setMediaItem(item)
            var start = 0.0
            for (seg in hls.segments) {
                segments.offsets[seg.uri] = start
                start += seg.durationSec
                val segItem = MediaItem.Builder().setUri(seg.uri).setMimeType("audio/ogg").build()
                b.add(progressive.createMediaSource(segItem), (seg.durationSec * 1000).toLong())
            }
            return b.build()
        }
    }

    private val listener = object : Player.Listener {
        override fun onPlayWhenReadyChanged(playWhenReady: Boolean, reason: Int) {
            wantsToPlay = playWhenReady
            if (player.playbackState != Player.STATE_IDLE) _state.value = _state.value.copy(buffering = playWhenReady && player.playbackState == Player.STATE_BUFFERING)
        }

        override fun onIsPlayingChanged(isPlaying: Boolean) {
            if (isPlaying) heard.play(player.currentPosition / 1000.0) else heard.stop(player.currentPosition / 1000.0)
            _state.value = _state.value.copy(isPlaying = isPlaying)
            report(if (isPlaying) "playing" else "paused")
            tick()
            if (!isPlaying) persistPosition()
            armAutoRadio()   // paused: no timer; playing again: armed from the current position
        }

        override fun onPlaybackStateChanged(playbackState: Int) {
            if (playbackState != Player.STATE_IDLE) _state.value = _state.value.copy(buffering = player.playWhenReady && playbackState == Player.STATE_BUFFERING)
            if (playbackState == Player.STATE_READY) armAutoRadio()   // the duration is known now
            if (playbackState == Player.STATE_ENDED) {
                finishHeard(player.duration.coerceAtLeast(player.currentPosition)); report("stopped"); persistPosition()
                // A radio request still running continues playback when it answers (appendRadio); otherwise the session ends.
                val next = nextIndex()
                if (next != null) startAt(_state.value.queue, next)   // it could not be resolved while this one played: try now
                else if (radioJob?.isActive != true) endRadio()
            }
        }

        override fun onPositionDiscontinuity(oldPosition: Player.PositionInfo, newPosition: Player.PositionInfo, reason: Int) {
            val sameItem = oldPosition.mediaItemIndex == newPosition.mediaItemIndex
            if (sameItem && reason == Player.DISCONTINUITY_REASON_SEEK) {
                heard.seek(oldPosition.positionMs / 1000.0, newPosition.positionMs / 1000.0, player.isPlaying)
                tick()           // the position shows at once (seek bar, synced lyrics), also while paused
                armAutoRadio()
                persistPosition()
            }
            else if (!sameItem) finishHeard(oldPosition.positionMs)
        }

        override fun onMediaItemTransition(mediaItem: MediaItem?, reason: Int) {
            val id = mediaItem?.mediaId ?: return   // unloaded: what plays next is loaded by whoever emptied it
            val s = _state.value
            val expected = nextIndex()
            val idx = when {
                reason == Player.MEDIA_ITEM_TRANSITION_REASON_REPEAT -> s.index
                s.queue.getOrNull(s.index)?.id == id -> s.index
                expected != null && s.queue[expected].id == id -> expected
                else -> s.queue.indexOfFirst { it.id == id }.takeIf { it >= 0 } ?: s.index
            }
            val path = mediaItem.mediaMetadata.extras?.getString("sourcePath")?.let { codes.noa.arc.proto.ArcJson.decodeFromString(pathSerializer, it) }.orEmpty()
            _state.value = s.copy(index = idx, sourcePath = path)
            // Keep only the current item and its successor in the player.
            if (player.currentMediaItemIndex > 0) player.removeMediaItems(0, player.currentMediaItemIndex)
            ensureNext()
            if (heardGoesOn != id) { heardTrack = s.queue.getOrNull(idx); heard = HeardRanges() }
            heardGoesOn = null
            heardFormat = mediaItem.mediaMetadata.extras?.getString("format")
            if (player.isPlaying) heard.play(player.currentPosition / 1000.0)
            report(if (player.isPlaying) "playing" else "paused")
            radioCheck()
            if (idx != s.index) persistQueue()
            persistPosition()
        }

        override fun onPlayerError(error: androidx.media3.common.PlaybackException) {
            // Loading had stopped during a pause, and what was buffered then has played: load on from here.
            if (retry.gaveUp && player.playWhenReady) { retry.gaveUp = false; player.prepare(); return }
            android.util.Log.w("ArcPlayer", "playback failed: ${error.errorCodeName}", error)
            val at = player.currentPosition.coerceAtLeast(0)
            heardGoesOn = heardTrack?.id
            val network = error.errorCode in 2000..2999   // ERROR_CODE_IO_*
            failed(if (network) "The stream stopped. Press play to go on from here." else "This track can't be played (${error.errorCodeName}).", at)
        }
    }

    /** End of a track (natural end, skip, new queue): queue the playHistory mutation and sync (doc 11.4). */
    private fun finishHeard(posMs: Long) {
        val t = heardTrack ?: return
        heard.stop(posMs / 1000.0)
        val profile = repo.profile
        if (profile != null && heard.playedSeconds() > 0) {
            repo.enqueueMutation(playHistoryMutation(profile, t.id, heard, t.lengthSec?.toInt(), heardFormat, Instant.now(), zoneId = repo.zoneId, playedHow = t.playedHow))
            scope.launch { repo.runSync() }
        }
        heardTrack = null; heard = HeardRanges()
    }

    /** continue_listening/report on play, pause and track change (doc 11.5). */
    private fun report(state: String) {
        val s = _state.value; val cur = s.current ?: return
        repo.profile ?: return; val zone = repo.zoneId ?: return
        val seed = repo.radio?.active?.seed?.takeIf { cur.playedHow == "radio" }
        val session = ContinueSession(
            zoneId = zone, zoneName = "Loom ARC", state = state, kind = if (seed != null) "radio" else "tracks", radioSeed = seed?.toJson(),
            trackIds = s.queue.map { it.id }, index = s.index.coerceAtLeast(0),
            seekSeconds = player.currentPosition / 1000.0, title = cur.albumTitle ?: cur.title, subtitle = cur.artists.joinToString(", "),
            albumId = cur.albumId, artists = cur.artists.take(3).map { SessionArtist(it, null) }, lineArtists = cur.artists,
            shuffle = s.shuffle, loop = when (s.repeat) { RepeatMode.Off -> "off"; RepeatMode.All -> "loop"; RepeatMode.One -> "loopOne" },
        )
        scope.launch { runCatching { repo.reportContinue(session) } }
    }

    private fun ensureService() {
        if (controller != null) return
        val token = SessionToken(ctx, ComponentName(ctx, PlaybackService::class.java))
        val f = MediaController.Builder(ctx, token).buildAsync()
        f.addListener({ controller = runCatching { f.get() }.getOrNull() }, ctx.mainExecutor)
    }
}
