#include "Player.h"

#include "loom/Rows.h"

#include "arc/Cloud.h"
#include "base/Log.h"
#include "base/Strings.h"
#include "base/System.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <numeric>
#include <random>

namespace arc::player {

using namespace loom::base;

namespace {

std::string artistsOf(const Json &meta)
{
    std::vector<std::string> names;
    for (const auto &c : jget(meta, "credits")) {
        const std::string type = jstr(c, "type"), role = jstr(c, "role");
        if (type == "MainPerformer" || role == "Primary Artist" || role == "Main Artist") {
            const std::string n = jstr(jget(c, "artist"), "name");
            if (!n.empty() && std::find(names.begin(), names.end(), n) == names.end())
                names.push_back(n);
        }
    }
    if (names.empty())
        for (const auto &a : jget(jget(meta, "album"), "mainArtists"))
            if (const std::string n = jstr(a, "name"); !n.empty())
                names.push_back(n);
    std::string out;
    for (const auto &n : names)
        out += (out.empty() ? "" : ", ") + n;
    if (out.empty())
        out = jstr(jget(meta, "album"), "albumArtist");
    return out;
}

// The main performers of a track ({artistId, name}), else its album's main artists.
Json artistRefs(const Json &meta)
{
    Json out = Json::array();
    auto add = [&](const Json &a) {
        const std::string id = jstr(a, "artistId"), name = jstr(a, "name");
        if (name.empty())
            return;
        for (const auto &o : out)
            if (jstr(o, "name") == name)
                return;
        out.push_back({{"artistId", id.empty() ? Json() : Json(id)}, {"name", name}});
    };
    for (const auto &c : jget(meta, "credits"))
        if (jstr(c, "type") == "MainPerformer" || jstr(c, "role") == "Primary Artist" || jstr(c, "role") == "Main Artist")
            add(jget(c, "artist"));
    if (out.empty())
        for (const auto &a : jget(jget(meta, "album"), "mainArtists"))
            add(a);
    return out;
}

// arcd's own zone id, as the Core accepts it for ARC (arc:[0-9A-Za-z-]{1,64}, docs/arc-protocol.md 7.1).
bool isArcZone(const std::string &z)
{
    if (!z.starts_with("arc:") || z.size() < 5 || z.size() > 4 + 64)
        return false;
    for (size_t i = 4; i < z.size(); ++i) {
        const char c = z[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-'))
            return false;
    }
    return true;
}

// Radio session types a frontend may start, and the seed's object type for Continue Listening's radioSeed.
const std::map<std::string, std::string> kRadioTypes = {{"trackRadio", "track"}, {"albumRadio", "album"},
                                                        {"artistRadio", "artist"}, {"genreRadio", "genre"},
                                                        {"playArtist", "artist"}};   // ARC's Play now of an artist: a session that stays with them
// ARC keeps up to 100 radio tracks and asks for more (at most 20 at a time) once 80 or fewer are left
// (RoonRadio._manageSessionActive / _requestMoreTracks, [app]).
constexpr size_t kRadioBufferMax = 100, kRadioRefillAt = 80, kRadioBatch = 20;

// /folder/tracks sortBy values (FolderDetails.GetFolderItemComparerBySortBy, [core]).
// A Live Radio station in the queue: {stationId, title, stream, album {imageUri}}, without a track id.
bool isStation(const Json &meta) { return !jstr(meta, "stationId").empty() && !jstr(meta, "stream").empty(); }

const std::set<std::string> kFolderSorts = {"name", "length", "album_artist", "album", "format", "release_date",
                                            "date_added", "date_modified", "size", "most_played", "last_played"};

} // namespace

Player::Player(Config &config, Store &store, Session &session, Library &library, SyncManager &sync, Images &images,
               ipc::PropStore &props, ipc::ModelStore &models, ipc::Server &server)
    : m_config(config), m_store(store), m_session(session), m_library(library), m_sync(sync), m_images(images),
      m_props(props), m_models(models), m_server(server), m_loop(Loop::instance())
{
    const Json &st = jget(store.data(), "settings");
    m_qualityAuto = jboolOr(st, "qualityAuto", true);
    m_wifiQuality = jstrOr(st, "wifiQuality", "original");
    m_cellularQuality = jstrOr(st, "cellularQuality", "lossyHigh");
    if (!st.contains("qualityAuto") && jstrOr(st, "quality", "original") != "original") {
        // the single setting of earlier versions
        m_qualityAuto = false;
        m_wifiQuality = m_cellularQuality = jstr(st, "quality");
    }
    m_shuffle = jbool(st, "shuffle");
    m_repeat = jstrOr(st, "repeat", "off");
    m_volumeLeveling = jstrOr(st, "volumeLeveling", "auto");
    m_radio.autoOn = jboolOr(st, "autoRadio", true);
    m_radio.limitToLibrary = jbool(st, "radioLimitToLibrary");
    m_radio.filterExplicit = jbool(st, "radioFilterExplicitContent");

    m_library.outdated.connect(m_life, [this] { refreshQueueMeta(); });
    m_decoder = std::make_unique<Decoder>(m_queue, m_loop);
    m_decoder->onInfo = [this](uint64_t serial, const Json &info) {
        auto it = m_playing.find(serial);
        if (it == m_playing.end())
            return;
        for (auto i = info.begin(); i != info.end(); ++i)
            it->second.info[i.key()] = i.value();
        if (it->second.length <= 0)
            it->second.length = jdouble(info, "duration");
        if (serial == m_current)
            publish();
    };
    m_decoder->onError = [this](uint64_t serial, const std::string &err, bool unplayable) { onDecodeError(serial, err, unplayable); };
    // Tests shorten the renewal (the mock's transcodes live seconds, not 30 minutes).
    if (const char *e = std::getenv("ARC_HLS_RENEW_SECONDS"); e && *e)
        m_renewAfterMs = uint64_t(std::llround(std::atof(e) * 1000));
    PlayEvents ev;
    ev.trackStarted = [this, g = m_life.guard()](uint64_t s, double pos) {
        m_loop.post([this, g, s, pos] {
            if (g)
                onTrackStarted(s, pos);
        });
    };
    ev.trackFinished = [this, g = m_life.guard()](uint64_t s, double end) {
        m_loop.post([this, g, s, end] {
            if (g) {
                if (auto it = m_playing.find(s); it != m_playing.end() && end > 0)
                    it->second.ranges.playedTo(end);
                onTrackFinished(s);
            }
        });
    };
    ev.streamFinished = [this, g = m_life.guard()] {
        m_loop.post([this, g] {
            if (g)
                onStreamFinished();
        });
    };
    m_queue.setEvents(ev);
    m_sink = Sink::create(m_config.audioSink, m_queue, m_loop);
    m_sink->onLost = [this](const std::string &why, bool gone) {
        if (gone && m_outputs)
            m_outputs->refreshCards();   // so it is known to be unplugged, when it is
        outputLost(why);
    };
    m_sink->onDevice = [this](const DeviceState &d) {
        if (m_outputs)
            m_outputs->setDevice(d);
    };
    m_sink->onCapabilities = [this](const std::string &id, const std::vector<int> &rates, int channels, bool refused) {
        const bool news = m_outputs && m_outputs->setCapabilities(id, rates, channels);
        Playing *p = current();
        if (news && !refused && p && dropPrefetched())
            prefetchNext();   // planned before this was known
        if (!refused || !p || m_state == "stopped")
            return;
        // The device doesn't take the track as it is: converted to the nearest it does, from the same place. When that is
        // how it was sent already, asking again changes nothing.
        if (!planJob(*p))
            return outputLost(m_outputs->target().name + " doesn't take this track's rate or channels.");
        if (p->job.live)
            startAt(m_cur, 0);
        else
            seek(position());
    };
    m_sink->onVolume = [this](double linear, bool muted) {
        if (m_outputs)
            m_outputs->volumeSeen(linear, muted);
        changed.emit();
    };
    logInfo("arcd: audio output: {}", m_config.audioSink);

    m_tick.setInterval(1000);
    m_tick.setCallback([this] { tick(); });
    m_models.rows("queue", {"id", "index", "trackId", "title", "artist", "album", "imageUri", "lengthSeconds", "current"});
    m_session.loggedOut.connect(m_life, [this] {
        endRadio();
        stop();
        m_items.clear();
        m_order.clear();
        m_cur = -1;
        publishQueue();
        publish();
    });
    m_session.offlineChanged.connect(m_life, [this] {
        // Gone offline while a track was being resolved over the network: again, from its download or skipped.
        if (!m_session.offline())
            return;
        Playing *p = current();
        if (p && !p->resolved && m_cur >= 0)
            startAt(m_cur, m_pausedPos, m_state == "paused");
    });
    m_props.set("continueListening", Json());
    restoreQueue();
    publish();
    publishQueue();
    publishRadio();
}

Player::~Player()
{
    saveQueue();   // the position as it was at exit
    m_life.reset();
    m_tick.stop();
    m_queue.setEvents({});
    m_decoder.reset();
    m_sink.reset();
}

// ---- IPC -----------------------------------------------------------------------------------------

void Player::registerCalls(ipc::Server &server)
{
    auto ok = [](ipc::Reply r) { r(true, Json::object()); };
    server.addCall("play", [this, ok](const Json &a, ipc::Reply r) {
        Json tracks = a.contains("tracks") ? a["tracks"] : jget(a, "trackIds");
        if (!tracks.is_array() || tracks.empty())
            return r(false, "tracks or trackIds required");
        play(tracks, jint(a, "index"), jdouble(a, "start"), jget(a, "context"));
        ok(r);
    });
    auto playFrom = [this](const std::string &route, const Json &context, ipc::Reply r, int index, bool shuffle = false) {
        if (!safeRouteId(jstr(context, "id")))
            return r(false, "a valid id is required");
        if (m_session.offline() && m_downloads) {
            // Offline: a downloaded album or playlist plays from what was stored with it.
            Json tracks = m_downloads->itemTracks(jstr(context, "type"), jstr(context, "id"));
            if (tracks.empty())
                return r(false, "ARC is offline. Go online or listen to your Downloads");
            play(tracks, index, 0, context);
            if (shuffle)
                setShuffle(true);
            return r(true, Json {{"count", tracks.size()}});
        }
        m_session.coreCall(route, {{"browseSettings", m_library.browseSettings()}}, [this, context, r, index, shuffle](CoreReply &rep) {
            if (!rep.ok())
                return r(false, rep.error.empty() ? "HTTP " + std::to_string(rep.status) : rep.error);
            Json tracks = jget(rep.value, "tracks");
            m_session.core().expandAll(tracks);
            if (!tracks.is_array() || tracks.empty())
                return r(false, "no tracks");
            // Shuffle (a playlist's or mix's Shuffle button): a random first track, shuffle on.
            play(tracks, shuffle ? int(std::random_device {}() % tracks.size()) : index, 0, context);
            if (shuffle)
                setShuffle(true);
            r(true, Json {{"count", tracks.size()}});
        });
    };
    server.addCall("playAlbum", [playFrom](const Json &a, ipc::Reply r) {
        const std::string id = jstr(a, "albumId");
        playFrom("/albums/" + id + "/tracks", {{"type", "album"}, {"id", id}}, r, jint(a, "index"), jbool(a, "shuffle"));
    });
    server.addCall("playPlaylist", [playFrom](const Json &a, ipc::Reply r) {
        const std::string id = jstr(a, "playlistId");
        playFrom("/playlists/" + id + "/tracks", {{"type", "playlist"}, {"id", id}}, r, jint(a, "index"), jbool(a, "shuffle"));
    });
    server.addCall("playMix", [playFrom](const Json &a, ipc::Reply r) {
        const std::string id = jstr(a, "mixId");
        playFrom("/mixes/" + id + "/tracks", {{"type", "mix"}, {"id", id}}, r, jint(a, "index"), jbool(a, "shuffle"));
    });
    // The tracks of an album, playlist or mix (Add to playlist... and Save as a playlist... of a whole one).
    server.addCall("fetchContainerTracks", [this](const Json &a, ipc::Reply r) {
        const std::string type = jstr(a, "type"), id = jstr(a, "id");
        if ((type != "album" && type != "playlist" && type != "mix") || !safeRouteId(id))
            return r(false, "type (album, playlist, mix) and id required");
        if (m_session.offline() && m_downloads)
            return r(true, Json {{"tracks", m_downloads->itemTracks(type, id)}});
        m_session.coreCall("/" + type + (type == "mix" ? "es/" : "s/") + id + "/tracks", {{"browseSettings", m_library.browseSettings()}},
                           [this, r](CoreReply &rep) {
            if (!rep.ok())
                return r(false, rep.error.empty() ? "HTTP " + std::to_string(rep.status) : rep.error);
            Json tracks = jget(rep.value, "tracks");
            m_session.core().expandAll(tracks);
            r(true, Json {{"tracks", tracks.is_array() ? tracks : Json::array()}});
        });
    });
    // Add next / Add to queue of a whole album, playlist or mix (their ⋯ sheets): the Core's track list, queued.
    server.addCall("queueContainer", [this](const Json &a, ipc::Reply r) {
        const std::string type = jstr(a, "type"), id = jstr(a, "id"), mode = jstrOr(a, "mode", "end");
        if ((type != "album" && type != "playlist" && type != "mix") || !safeRouteId(id) || (mode != "next" && mode != "end"))
            return r(false, "type (album, playlist, mix), id and mode (next, end) required");
        if (m_session.offline() && m_downloads) {
            Json tracks = m_downloads->itemTracks(type, id);
            if (tracks.empty())
                return r(false, "ARC is offline. Go online or listen to your Downloads");
            addTracks(tracks, mode);
            return r(true, Json {{"count", tracks.size()}});
        }
        m_session.coreCall("/" + type + (type == "mix" ? "es/" : "s/") + id + "/tracks", {{"browseSettings", m_library.browseSettings()}},
                           [this, r, mode](CoreReply &rep) {
            if (!rep.ok())
                return r(false, rep.error.empty() ? "HTTP " + std::to_string(rep.status) : rep.error);
            Json tracks = jget(rep.value, "tracks");
            m_session.core().expandAll(tracks);
            if (!tracks.is_array() || tracks.empty())
                return r(false, "no tracks");
            addTracks(tracks, mode);
            r(true, Json {{"count", tracks.size()}});
        });
    });
    server.addCall("playList", [this](const Json &a, ipc::Reply r) { playList(jstr(a, "kind"), jstringList(jget(a, "ids")), jbool(a, "shuffle"), r); });
    server.addCall("queueTracks", [this, ok](const Json &a, ipc::Reply r) {
        Json tracks = a.contains("tracks") ? a["tracks"] : jget(a, "trackIds");
        if (!tracks.is_array() || tracks.empty())
            return r(false, "tracks or trackIds required");
        addTracks(tracks, jstrOr(a, "mode", "end"));
        ok(r);
    });
    server.addCall("next", [this, ok](const Json &, ipc::Reply r) { next(); ok(r); });
    server.addCall("previous", [this, ok](const Json &, ipc::Reply r) { previous(); ok(r); });
    server.addCall("pause", [this, ok](const Json &, ipc::Reply r) { pause(); ok(r); });
    server.addCall("resume", [this, ok](const Json &, ipc::Reply r) { resume(); ok(r); });
    server.addCall("playpause", [this, ok](const Json &, ipc::Reply r) { playPause(); ok(r); });
    server.addCall("stop", [this, ok](const Json &, ipc::Reply r) { stop(); ok(r); });
    server.addCall("seek", [this, ok](const Json &a, ipc::Reply r) { seek(jdouble(a, "sec")); ok(r); });
    server.addCall("jump", [this, ok](const Json &a, ipc::Reply r) {
        const int i = jint(a, "index");
        if (i < 0 || i >= int(m_order.size()))
            return r(false, "index out of range");
        startAt(i, 0);
        ok(r);
    });
    server.addCall("removeFromQueue", [this, ok](const Json &a, ipc::Reply r) {
        const int i = jint(a, "index");
        if (i < 0 || i >= int(m_order.size()))
            return r(false, "index out of range");
        if (i == m_cur)
            return r(false, "cannot remove the playing track");
        m_order.erase(m_order.begin() + i);
        if (i < m_cur)
            --m_cur;
        nextMayDiffer();
        ok(r);
    });
    // Rows by their id: a frontend's positions may be older than the queue.
    server.addCall("removeQueueRows", [this, ok](const Json &a, ipc::Reply r) {
        for (const auto &id : jstringList(jget(a, "ids"))) {
            const int i = orderOf(id);
            if (i < 0 || i == m_cur)
                continue;
            m_order.erase(m_order.begin() + i);
            if (i < m_cur)
                --m_cur;
        }
        nextMayDiffer();
        ok(r);
    });
    server.addCall("jumpToRow", [this, ok](const Json &a, ipc::Reply r) {
        const int i = orderOf(jstr(a, "id"));
        if (i < 0)
            return r(false, "that row is no longer in the queue");
        startAt(i, 0);
        ok(r);
    });
    server.addCall("moveQueueRows", [this, ok](const Json &a, ipc::Reply r) {
        moveInQueue(jstringList(jget(a, "ids")), jstr(a, "relativeTo"), jstr(a, "where") == "after");
        ok(r);
    });
    // ARC's "Clear upcoming": everything after the playing track goes, in one step (the frontend cannot do it row by
    // row from a snapshot: the playing track may change in between).
    server.addCall("clearUpcoming", [this, ok](const Json &, ipc::Reply r) {
        if (m_cur < 0 || m_cur + 1 >= int(m_order.size()))
            return ok(r);
        m_order.erase(m_order.begin() + m_cur + 1, m_order.end());
        nextMayDiffer();   // repeat (or Roon Radio) may still have a next track
        ok(r);
    });
    server.addCall("clearQueue", [this, ok](const Json &, ipc::Reply r) {
        stop();
        m_items.clear();
        m_order.clear();
        m_cur = -1;
        publishQueue();
        publish();
        ok(r);
    });
    server.addCall("setShuffle", [this, ok](const Json &a, ipc::Reply r) { setShuffle(jbool(a, "on")); ok(r); });
    server.addCall("setRepeat", [this, ok](const Json &a, ipc::Reply r) {
        const std::string m = jstr(a, "mode");
        if (m != "off" && m != "all" && m != "one")
            return r(false, "mode is off, all or one");
        setRepeat(m);
        ok(r);
    });
    auto validQ = [](const std::string &q) { return q == "original" || q == "cd" || q == "lossyHigh" || q == "lossy"; };
    server.addCall("setQuality", [this, ok, validQ](const Json &a, ipc::Reply r) {
        // One quality for every network (Automatically pick best quality off).
        const std::string q = jstr(a, "quality");
        if (!validQ(q))
            return r(false, "quality is original, cd, lossyHigh or lossy");
        m_qualityAuto = false;
        m_wifiQuality = m_cellularQuality = q;
        saveSettings();
        publish();
        ok(r);
    });
    server.addCall("setStreamingQuality", [this, ok, validQ](const Json &a, ipc::Reply r) {
        if (a.contains("auto") && !jget(a, "auto").is_boolean())
            return r(false, "auto is a boolean");
        for (const char *k : {"wifi", "cellular"})
            if (a.contains(k) && !validQ(jstr(a, k)))
                return r(false, std::string(k) + " is original, cd, lossyHigh or lossy");
        if (a.contains("auto"))
            m_qualityAuto = jbool(a, "auto");
        if (a.contains("wifi"))
            m_wifiQuality = jstr(a, "wifi");
        if (a.contains("cellular"))
            m_cellularQuality = jstr(a, "cellular");
        saveSettings();
        publish();
        ok(r);
    });
    server.addCall("setReplayGain", [this, ok](const Json &a, ipc::Reply r) {
        // Settings' Volume leveling: ARC's device preference (TransportPreferences.volumeLevelType, default auto),
        // kept here; a change also sets MUSE's Volume leveling block of the current preset (docs/arc-ux.md 33).
        const std::string m = jstr(a, "mode");
        if (m != "off" && m != "track" && m != "album" && m != "auto")
            return r(false, "mode is off, auto, track or album");
        if (!m_muse)
            return r(false, "no MUSE");
        m_volumeLeveling = m;
        saveSettings();
        m_muse->setLeveling(m);
        publish();
        ok(r);
    });
    server.addCall("continueListening", [this](const Json &, ipc::Reply r) { selectContinueListening(r); });
    server.addCall("continueFrom", [this](const Json &, ipc::Reply r) { continueFrom(r); });
    server.addCall("dismissContinueListening", [this](const Json &, ipc::Reply r) { dismissContinueListening(r); });
    server.addCall("playFolder", [this](const Json &a, ipc::Reply r) { playFolder(a, r); });
    server.addCall("playStation", [this](const Json &a, ipc::Reply r) { playStation(a, r); });
    server.addCall("setStationStream", [this](const Json &a, ipc::Reply r) {
        if (jstr(a, "stationId").empty() || jstr(a, "streamId").empty())
            return r(false, "stationId and streamId required");
        Json chosen = jget(m_store.data(), "stationStreams").is_object() ? jget(m_store.data(), "stationStreams") : Json::object();
        chosen[jstr(a, "stationId")] = jget(a, "streamId");
        m_store["stationStreams"] = chosen;
        m_store.save();
        m_props.set("stationStreams", chosen);
        r(true, Json::object());
    });
    m_props.set("stationStreams", jget(m_store.data(), "stationStreams").is_object() ? jget(m_store.data(), "stationStreams") : Json::object());
    // Roon Radio. The session's zone is always arcd's own ARC zone; no argument can change it.
    server.addCall("startRadio", [this](const Json &a, ipc::Reply r) { startRadio(jstr(a, "type"), jstr(a, "objectId"), r); });
    server.addCall("endRadio", [this, ok](const Json &, ipc::Reply r) {
        endRadio();
        nextMayDiffer();
        ok(r);
    });
    // What the listener thinks of the session's picks: op thumbsup {value}, thumbsdown, feedback {feedbackType}, pickanother.
    server.addCall("radioFeedback", [this, ok](const Json &a, ipc::Reply r) {
        const std::string op = jstr(a, "op");
        if (op != "thumbsup" && op != "thumbsdown" && op != "feedback" && op != "pickanother")
            return r(false, "op is thumbsup, thumbsdown, feedback or pickanother");
        if (m_radio.sessionId.empty())
            return r(false, "Roon Radio is not running");
        const auto ids = jstringList(jget(a, "trackIds"));
        Json body = {{"trackIds", ids}};
        if (op == "thumbsup")
            body["value"] = jbool(a, "value");
        if (op == "feedback")
            body["feedbackType"] = jstr(a, "feedbackType");
        radioOp(m_radio.sessionId, op, body);
        if (op == "pickanother") {
            const bool held = prefetchedIsRadio() && !dropPrefetched();
            std::erase_if(m_radio.buffer, [&](const Json &t) { return std::find(ids.begin(), ids.end(), jstr(t, "trackId")) != ids.end(); });
            if (held)
                seek(position());   // it was already being decoded behind the playing track
            publishRadio();
            radioRequestMore();
            if (!m_prefetched && current() && current()->started)
                prefetchNext();
        }
        ok(r);
    });
    server.addCall("radioTake", [this](const Json &a, ipc::Reply r) { radioTake(jstr(a, "trackId"), r); });
    server.addCall("setRoonRadio", [this, ok](const Json &a, ipc::Reply r) {
        for (const char *k : {"on", "limitToLibrary", "filterExplicitContent"})
            if (a.contains(k) && !jget(a, k).is_boolean())
                return r(false, std::string(k) + " is a boolean");
        if (a.contains("limitToLibrary"))
            m_radio.limitToLibrary = jbool(a, "limitToLibrary");
        if (a.contains("filterExplicitContent"))
            m_radio.filterExplicit = jbool(a, "filterExplicitContent");
        if (a.contains("on") && jbool(a, "on") != m_radio.autoOn) {
            m_radio.autoOn = jbool(a, "on");
            m_radio.failedFor = 0;
            if (!m_radio.autoOn && m_radio.autoSession) {
                // Off: the radio that started by itself stops after the current track.
                const bool radioNext = prefetchedIsRadio();
                endRadio();
                if (dropPrefetched()) {
                    if (m_state == "playing" || m_state == "paused")
                        prefetchNext();
                } else if (radioNext) {
                    seek(position());
                }
            } else if (m_radio.autoOn && !m_prefetched && current() && current()->started) {
                prefetchNext();   // on while the last track plays: radio follows it
            }
        }
        saveRadioSettings();
        publishRadio();
        publish();
        ok(r);
    });
}

std::string Player::quality() const
{
    const bool cellular = m_env && m_env->cellular();
    // [impl] auto: the best the network allows (Wi-Fi Original Format, cellular Balanced).
    if (m_qualityAuto)
        return cellular ? "lossyHigh" : "original";
    return cellular ? m_cellularQuality : m_wifiQuality;
}

void Player::attach(Muse *muse, Downloads *downloads, Environment *env, Outputs *outputs)
{
    m_outputs = outputs;
    m_sink->setTarget(m_outputs->target());
    m_sink->onOpen = [this](bool open) { m_outputs->setInUse(open); };
    m_outputs->deviceChanged.connect(m_life, [this] { publish(); });
    m_outputs->targetChanged.connect(m_life, [this] {
        const bool playing = m_state == "playing" || m_state == "buffering";
        m_sink->setTarget(m_outputs->target());
        // From where it is, decoded the way the new output takes it.
        if (Playing *p = current(); p && p->resolved && !p->job.live && m_state != "stopped") {
            planJob(*p);
            seek(position());
        } else if (playing) {
            startSink();
        }
        publish();
    });
    m_outputs->volumeChanged.connect(m_life, [this] {
        const OutputTarget t = m_outputs->target();
        m_sink->setVolume(t.volume, t.muted);
        changed.emit();
    });
    m_outputs->lost.connect(m_life, [this] { outputLost({}); });
    m_outputs->dsdChanged.connect(m_life, [this] {
        replan();
        if (current() && dropPrefetched())
            prefetchNext();
    });
    m_muse = muse;
    m_downloads = downloads;
    m_env = env;
    if (m_muse)
        m_muse->settingsChanged.connect(m_life, [this] { replan(); });
    if (m_env)
        m_env->changed.connect(m_life, [this] { publish(); });
    publish();
}

// How the job is decoded: MUSE's plan, or on a bit-perfect output none. False when that is how it was.
bool Player::planJob(Playing &p)
{
    const bool albumContext = jstr(m_context, "type") == "album" && !m_shuffle;
    const OutputTarget out = m_outputs ? m_outputs->target() : OutputTarget {};
    player::DspPlan plan;
    if (m_muse && !out.bitPerfect)
        plan = m_muse->plan(p.job.live ? Json::object() : p.playbackInfo, albumContext && !p.job.live);
    plan.bitPerfect = out.bitPerfect;
    plan.rates = out.rates;
    plan.maxChannels = out.channels;
    // DSD as it is: to a sink that says it takes it, unless PCM was asked for; over PCM only when that was asked for, since
    // no device tells whether it understands it.
    const std::string dsd = m_muse ? m_muse->dsdStrategy() : std::string();
    const int dsdRate = dsd != "convert_to_pcm" ? out.dsdRate : 0;
    const bool dop = dsdRate > 0 || (out.integer && dsd == "dop");
    const player::DspPlan &old = p.job.dsp;
    if (dumpJson(plan.settings) == dumpJson(old.settings) && plan.levelingDb == old.levelingDb && plan.maxRate == old.maxRate
        && plan.active == old.active && plan.bitPerfect == old.bitPerfect && plan.rates == old.rates && plan.maxChannels == old.maxChannels
        && p.job.integer == out.integer && p.job.dop == dop && p.job.dsdRate == dsdRate)
        return false;
    p.job.dsp = plan;
    p.job.integer = out.integer;
    p.job.dop = dop;
    p.job.dsdRate = dsdRate;
    return true;
}

void Player::replan()
{
    publish();
    Playing *p = current();
    if (!p || !p->resolved || !m_muse || !planJob(*p))
        return;
    // The new chain from where it plays now (ARC plans per track; a change applies at once).
    if (m_state == "playing" || m_state == "paused" || m_state == "buffering")
        seek(position());
}

// The Core's own conversions before it encodes (its TranscodeStream), in the words of MUSE's steps.
static std::string conversionTitle(const std::string &type, const std::string &given)
{
    if (!given.empty())
        return given;
    static const std::map<std::string, std::string> titles = {
        {"upgrade_bit_depth", "Bit depth conversion"}, {"truncate", "Bit depth conversion"}, {"dither", "Bit depth conversion"},
        {"pcm_sample_rate_conversion", "Sample rate conversion"}, {"dsd_to_pcm", "DSD to PCM conversion"},
        {"channel_mixing", "Channel mixing"}, {"channel_mapping", "Channel mapping"}};
    const auto it = titles.find(type);
    return it == titles.end() ? type : it->second;
}

static std::string conversionDetail(const Json &e)
{
    if (const std::string d = jstr(e, "description"); !d.empty())
        return d;
    const auto depth = [](int bits) { return std::to_string(bits) + (bits == 64 ? "bit Float" : "bit"); };
    const auto rate = [](int hz) { return formatDoubleG(hz / 1000.0, 5) + "kHz"; };
    if (const int from = jint(e, "from_bits_per_sample"), to = jint(e, "to_bits_per_sample"); from && to)
        return depth(from) + " to " + depth(to);
    if (const int from = jint(e, "from_sample_rate"), to = jint(e, "to_sample_rate"); from && to)
        return rate(from) + " to " + rate(to);
    return {};
}

// The whole signal path (19.7): the Core's source (or the download's), the stream, MUSE's steps, the output.
Json Player::pipeline(const Playing &p) const
{
    Json out = Json::array();
    const Json &info = p.playbackInfo;
    const Json &dl = jget(info, "downloadMeta");
    const bool downloaded = jbool(info, "downloaded");
    // The file on disk has its own path, with what the Core did to the original (an Opus download of a FLAC is lossy).
    Json src = downloaded && jget(dl, "signal_path").is_array() ? jget(dl, "signal_path") : jget(info, "sourceSignalPath");
    if (!src.is_array() || src.empty()) {
        if (const Json &sp = jget(dl, "signal_path"); sp.is_array())
            src = sp;
        else if (const Json &tf = jget(dl, "track_format"); tf.is_object()) {
            Json el = tf;
            el["type"] = "source";
            src = Json::array({el});
        }
    }
    if (!src.is_array())
        src = Json::array();
    bool encoded = false;   // its row already is the stream's
    for (const auto &e : src) {
        const std::string type = jstrOr(e, "type", "source");
        Json row = {{"type", type}, {"quality", jstrOr(e, "quality", "lossless")}};
        if (type == "source") {
            std::string fmt = jstr(e, "format");
            const int rate = jint(e, "sample_rate"), bits = jint(e, "bits_per_sample"), ch = jint(e, "channels");
            std::string d = toUpperAscii(fmt);
            if (rate)
                d += " " + formatDoubleG(rate / 1000.0, 4) + " kHz";
            if (bits)
                d += " " + std::to_string(bits) + "bit";
            if (ch)
                d += " " + std::to_string(ch) + "ch";
            row["title"] = "Source";
            row["detail"] = d;
        } else if (type == "encoding") {
            row["title"] = downloaded ? "Converted for download" : "Streaming to ARC";
            row["detail"] = jstr(e, "description");
        } else {
            row["title"] = conversionTitle(type, jstr(e, "title"));
            row["detail"] = conversionDetail(e);
        }
        out.push_back(row);
        encoded = encoded || type == "encoding";
    }
    if (downloaded) {
        const std::string q = toLowerAscii(jstr(dl, "quality"));
        out.push_back({{"type", "downloaded"}, {"title", "Downloaded"},
                       {"detail", q == "lossyhigh" ? "Balanced" : q == "lossy" ? "Bandwidth Optimized" : q == "cd" ? "CD Quality" : "Original Format"},
                       {"quality", jstrOr(jget(dl, "track_format"), "quality", "lossless")}});
    }
    else if (!p.job.request.url.empty() && !encoded)
        out.push_back({{"type", "stream"}, {"title", "Streaming to ARC"}, {"detail", "MUSE Precision Audio Control"},
                       {"quality", quality() == "original" || quality() == "cd" ? "lossless" : "low"}});
    for (const auto &st : jget(p.info, "dsp"))
        out.push_back(st);
    out.push_back(outputStage(p));
    return out;
}

// The output as the device runs, from what it reports. It is called bit-perfect only when nothing on the way there
// changes a sample; asked for and not reached, it says why.
Json Player::outputStage(const Playing &p) const
{
    const std::string name = jstrOr(jget(m_props.get("muse"), "output"), "name", "Output");
    Json row = {{"type", "output"}, {"title", "Output"}, {"detail", name}, {"quality", "lossless"}};
    const DeviceState d = m_outputs ? m_outputs->device() : DeviceState {};
    if (d.rate <= 0)
        return row;
    const Json &dsp = jget(p.info, "dspOut");
    const int rate = dsp.is_object() ? jint(dsp, "rate") : jint(p.info, "rate");
    const int channels = jint(p.info, "channels"), bits = jint(p.info, "bits");
    const auto khz = [](int hz) { return formatDoubleG(hz / 1000.0, 5) + " kHz"; };
    const bool dop = jbool(p.info, "dop");
    std::string detail = name + ", " + khz(d.rate) + (d.bits > 0 ? " " + std::to_string(d.bits) + "bit" : "");
    const bool native = d.format == "DSD";
    if (dop)
        detail = name + ", DSD" + std::to_string(rate * 16 / 44100) + (native ? "" : " over PCM (DoP, " + khz(d.rate) + ")");
    const bool sameRate = rate <= 0 || d.rate == (native ? rate * 16 : rate);
    if (!sameRate) {
        row["quality"] = "high";
        detail += ", resampled from " + khz(rate);
    }
    if (m_outputs->target().bitPerfect) {
        const bool pipewire = m_outputs->target().kind == "pipewire";
        const int holds = pipewire ? std::min(d.bits, 24) : d.bits;   // its graph is 32-bit float
        std::string why;
        if (!losslessCodec(jstr(p.info, "codec")))
            why = "the source is lossy";
        else if (!dop && jstr(p.info, "codec").starts_with("dsd"))
            why = "DSD is converted to PCM";
        else if (dsp.is_object())
            why = "the device doesn't take the track as it is";
        else if (!d.card)
            why = "the output isn't a sound card";
        else if (!sameRate)
            why = "the device doesn't run at the track's rate";
        else if (m_outputs->streamTurnedDown())
            why = "a mixer turned Loom down";
        else if (d.softVolume)
            why = "the output's own volume is set in software";
        else if (channels > 0 && (pipewire ? d.channels != channels : d.channels < channels))
            why = "the device has another number of channels";
        else if (bits > holds)
            why = "the output holds " + std::to_string(holds) + " bits";
        else if (bits <= 0)
            why = "the source's bit depth isn't known";
        row["bitPerfect"] = why.empty();
        if (!why.empty())
            row["why"] = why;
        detail += why.empty() ? ", bit-perfect" : ", not bit-perfect: " + why;
    }
    row["detail"] = detail;
    return row;
}

// The pill's quality: the worst stage (19.7 [inf]): lossless > enhanced > high > low.
static Json overallQuality(const Json &pipeline)
{
    static const char *order[] = {"lossless", "enhanced", "high", "low"};
    int worst = 0;
    for (const auto &st : pipeline)
        for (int i = 0; i < 4; ++i)
            if (jstr(st, "quality") == order[i])
                worst = std::max(worst, i);
    static const char *labels[] = {"Lossless", "Enhanced", "High Quality", "Lossy"};
    return {{"tier", order[worst]}, {"label", labels[worst]}};
}

void Player::saveSettings()
{
    m_store["settings"] = {{"qualityAuto", m_qualityAuto}, {"wifiQuality", m_wifiQuality}, {"cellularQuality", m_cellularQuality},
                           {"shuffle", m_shuffle}, {"repeat", m_repeat}, {"volumeLeveling", m_volumeLeveling},
                           {"autoRadio", m_radio.autoOn}, {"radioLimitToLibrary", m_radio.limitToLibrary},
                           {"radioFilterExplicitContent", m_radio.filterExplicit}};
    m_store.save();
}

void Player::saveRadioSettings() { saveSettings(); }

// ---- queue ---------------------------------------------------------------------------------------

std::vector<Player::Item> Player::itemsFrom(const Json &tracks) const
{
    std::vector<Item> out;
    for (const auto &t : tracks) {
        Item it;
        if (t.is_string()) {
            it.trackId = t.get<std::string>();
            it.meta = m_library.cachedObject(it.trackId);
        } else if (t.is_object()) {
            it.trackId = jstr(t, "trackId");
            it.meta = t.size() > 1 ? t : m_library.cachedObject(it.trackId);
        }
        if (!it.meta.is_object())
            it.meta = Json::object();
        if (safeRouteId(it.trackId) || isStation(it.meta))
            out.push_back(std::move(it));
    }
    return out;
}

const Player::Item *Player::itemByUid(uint64_t uid) const
{
    for (const auto &i : m_items)
        if (i.uid == uid)
            return &i;
    return nullptr;
}

int Player::itemIndex(uint64_t uid) const
{
    for (size_t i = 0; i < m_items.size(); ++i)
        if (m_items[i].uid == uid)
            return int(i);
    return -1;
}

// Reorders what is in the queue (m_order), never more: m_items also holds entries that left the queue (removed,
// cleared) and a radio track decoded ahead that has not joined it yet.
void Player::rebuildOrder(int keepItem)
{
    std::sort(m_order.begin(), m_order.end());   // unshuffled: the order the tracks came in
    if (m_shuffle && !m_order.empty()) {
        std::mt19937 rng(randomUInt32());
        std::shuffle(m_order.begin(), m_order.end(), rng);
        if (auto it = std::find(m_order.begin(), m_order.end(), keepItem); keepItem >= 0 && it != m_order.end())
            std::rotate(m_order.begin(), it, it + 1);   // the kept item goes first
    }
    m_cur = -1;
    for (size_t i = 0; i < m_order.size(); ++i)
        if (m_order[i] == keepItem)
            m_cur = int(i);
}

int Player::orderOf(const std::string &uid) const
{
    for (size_t i = 0; i < m_order.size(); ++i)
        if (std::to_string(m_items[size_t(m_order[i])].uid) == uid)
            return int(i);
    return -1;
}

// Without shuffle the item list follows the queue's order, so that shuffle on and off again keeps rows that were
// moved or added in the middle where they are. Entries outside the queue (a radio track decoded ahead) stay last.
void Player::settleOrder()
{
    if (m_shuffle)
        return;
    std::vector<Item> items;
    std::vector<bool> used(m_items.size());
    for (int &i : m_order) {
        if (used[size_t(i)])
            return;
        used[size_t(i)] = true;
        items.push_back(m_items[size_t(i)]);
        i = int(items.size()) - 1;
    }
    for (size_t i = 0; i < m_items.size(); ++i)
        if (!used[i])
            items.push_back(m_items[i]);
    m_items = std::move(items);
}

// The rows after the playing one changed: what was prepared to follow it is prepared again.
void Player::nextMayDiffer()
{
    if (Playing *p = current(); p && p->orderPos >= 0)
        p->orderPos = m_cur;
    if (dropPrefetched()) {
        if (m_state == "playing" || m_state == "paused")
            prefetchNext();
    } else if (m_prefetched || (m_prefetchedEnd && nextOrderPos())) {
        seek(position());
    } else if (current() && current()->started) {
        prefetchNext();
    }
    publishQueue();
    publish();
}

// Moves rows, in the given order, before or after another one ("" = to the end). The playing row stays.
void Player::moveInQueue(const std::vector<std::string> &ids, const std::string &relativeTo, bool after)
{
    const int playing = m_cur >= 0 && m_cur < int(m_order.size()) ? m_order[size_t(m_cur)] : -1;
    std::vector<int> moved;
    for (const auto &id : ids)
        if (const int at = orderOf(id); at >= 0 && id != relativeTo && m_order[size_t(at)] != playing
            && std::find(moved.begin(), moved.end(), m_order[size_t(at)]) == moved.end())
            moved.push_back(m_order[size_t(at)]);
    const int anchorAt = orderOf(relativeTo);
    if (moved.empty() || (!relativeTo.empty() && anchorAt < 0))
        return;
    const int anchor = anchorAt >= 0 ? m_order[size_t(anchorAt)] : -1;
    std::erase_if(m_order, [&](int i) { return std::find(moved.begin(), moved.end(), i) != moved.end(); });
    auto to = anchor < 0 ? m_order.end() : std::find(m_order.begin(), m_order.end(), anchor) + (after ? 1 : 0);
    m_order.insert(to, moved.begin(), moved.end());
    if (playing >= 0)
        m_cur = int(std::find(m_order.begin(), m_order.end(), playing) - m_order.begin());
    settleOrder();
    nextMayDiffer();
}

void Player::addTracks(const Json &tracks, const std::string &mode)
{
    auto items = itemsFrom(tracks);
    if (items.empty())
        return;
    // Queue rows need a title, artists, cover and length whatever the tracks came with.
    struct FillLater {
        Player *p;
        ~FillLater() { p->fillQueueMeta(); }
    } fill {this};
    // ARC ends a radio session when other tracks join the queue (RoonRadio._onPlayQueueChange).
    if (m_radio.state != "off")
        endRadio();
    const bool wasEmpty = m_order.empty();
    std::vector<int> idx;
    for (auto &i : items) {
        i.uid = ++m_nextUid;
        idx.push_back(int(m_items.size()));
        m_items.push_back(std::move(i));
    }
    if (mode == "next" && m_cur >= 0)
        m_order.insert(m_order.begin() + m_cur + 1, idx.begin(), idx.end());
    else
        m_order.insert(m_order.end(), idx.begin(), idx.end());
    settleOrder();
    if (wasEmpty) {
        m_cur = 0;
        startAt(0, 0);
        return;
    }
    // The track after the current one may differ now.
    if (dropPrefetched()) {
        if (m_state == "playing" || m_state == "paused")
            prefetchNext();
    } else if (m_prefetched && (mode == "next" || m_prefetchedEnd || prefetchedIsRadio())) {
        seek(position());   // already decoding past the boundary: rebuild from here
    } else if (!m_prefetched && current() && current()->started) {
        prefetchNext();     // the queue was waiting for Roon Radio, which these tracks ended: they are next
    }
    publishQueue();
    publish();
}

void Player::publishQueue()
{
    Json rows = Json::array();
    for (size_t i = 0; i < m_order.size(); ++i) {
        const Item &it = m_items[size_t(m_order[i])];
        const Json &album = jget(it.meta, "album");
        rows.push_back({{"id", std::to_string(it.uid)}, {"index", i}, {"trackId", it.trackId}, {"title", jstr(it.meta, "title")},
                        {"artist", artistsOf(it.meta)}, {"album", jstr(album, "title")}, {"imageUri", jget(album, "imageUri")},
                        {"lengthSeconds", jget(it.meta, "lengthSeconds")}, {"current", int(i) == m_cur},
                        {"artists", artistRefs(it.meta)}, {"fromRadio", it.fromRadio},
                        {"hasLyrics", jbool(it.meta, "hasLyrics") || jbool(it.meta, "hasLRC")}});
    }
    m_models.rows("queue", {})->setRows(rows);
    saveQueueSoon();
}

// ---- the queue across restarts -------------------------------------------------------------------

// ARC keeps its queue between launches (RoonQueue.toJSON: history, current, upcoming, upcomingShuffled, shuffleActive);
// arcd keeps the tracks in the order they came, the order they play in (shuffled or not), the current one, its position
// and the context, for the Core it was made on. A save waits for the end of the loop turn, so a burst of changes writes once.
void Player::saveQueueSoon()
{
    if (m_queueSaveQueued)
        return;
    m_queueSaveQueued = true;
    Loop::instance().invokeLater([this] {
        m_queueSaveQueued = false;
        saveQueue();
    }, m_life.guard());
}

void Player::saveQueue()
{
    std::vector<int> used(m_order.begin(), m_order.end());
    std::sort(used.begin(), used.end());
    used.erase(std::unique(used.begin(), used.end()), used.end());
    std::map<int, int> remap;
    Json items = Json::array(), order = Json::array();
    for (int i : used) {
        if (i < 0 || i >= int(m_items.size()))
            continue;
        const Item &it = m_items[size_t(i)];
        Json meta = it.meta.is_object() ? it.meta : Json::object();
        meta.erase("credits");   // large; Now Playing fetches them again for the playing track
        remap[i] = int(items.size());
        items.push_back({{"trackId", it.trackId}, {"meta", meta}});
    }
    for (int i : m_order)
        if (remap.contains(i))
            order.push_back(remap[i]);
    if (order.empty()) {
        if (!m_store.data().contains("queue"))
            return;
        m_store.data().erase("queue");
    } else {
        const double pos = m_restoredPos >= 0 ? m_restoredPos : position();
        m_store["queue"] = {{"coreId", jstr(m_store.data(), "coreId")}, {"items", items}, {"order", order},
                            {"current", m_cur}, {"position", pos}, {"context", m_context}};
    }
    m_store.save();
}

void Player::restoreQueue()
{
    const Json &q = jget(m_store.data(), "queue");
    if (!q.is_object() || jstr(q, "coreId") != jstr(m_store.data(), "coreId"))
        return;
    std::vector<Item> items;
    for (const auto &x : jget(q, "items")) {
        Item it;
        it.trackId = jstr(x, "trackId");
        it.meta = jget(x, "meta").is_object() ? jget(x, "meta") : Json::object();
        if (!safeRouteId(it.trackId) && !isStation(it.meta))
            return;   // not ours: start empty
        it.uid = ++m_nextUid;
        items.push_back(std::move(it));
    }
    std::vector<int> order;
    for (const auto &i : jget(q, "order")) {
        if (!i.is_number_integer() || i.get<int>() < 0 || i.get<int>() >= int(items.size()))
            return;
        order.push_back(i.get<int>());
    }
    if (order.empty())
        return;
    m_items = std::move(items);
    m_order = std::move(order);
    m_cur = std::clamp(jint(q, "current"), 0, int(m_order.size()) - 1);
    m_context = jget(q, "context").is_object() ? jget(q, "context") : Json::object();
    m_restoredPos = std::max(0.0, jdouble(q, "position"));
    m_pausedPos = m_restoredPos;
}

// ---- transport -----------------------------------------------------------------------------------

void Player::play(const Json &tracks, int index, double start, const Json &context)
{
    play(tracks, index, start, context, false);
}

void Player::playList(const std::string &kind, const std::vector<std::string> &view, bool shuffle, ipc::Reply reply)
{
    auto rng = std::mt19937(std::random_device {}());
    if (kind == "tracks") {
        const auto ids = view.empty() ? m_library.browserIds("tracks") : view;
        if (ids.empty())
            return reply(false, "no tracks");
        Json tracks = Json::array();
        for (const auto &id : ids)
            tracks.push_back(Json {{"trackId", id}});
        play(tracks, shuffle ? int(rng() % ids.size()) : 0, 0, Json());
        setShuffle(shuffle);
        return reply(true, Json {{"count", ids.size()}});
    }
    auto albums = std::make_shared<std::vector<std::string>>();
    if (kind == "albums") {
        *albums = view.empty() ? m_library.browserIds("albums") : view;
    } else if (kind == "downloads" && m_downloads) {
        // Every downloaded album and playlist, played from the files.
        Json tracks = Json::array();
        for (const auto &[type, id] : m_downloads->completedItems())
            for (const auto &t : m_downloads->itemTracks(type, id))
                tracks.push_back(t);
        if (tracks.empty())
            return reply(false, "You haven't downloaded anything yet");
        play(tracks, shuffle ? int(rng() % tracks.size()) : 0, 0, Json());
        setShuffle(shuffle);
        return reply(true, Json {{"count", tracks.size()}});
    } else {
        return reply(false, "kind is albums, tracks or downloads");
    }
    if (albums->empty())
        return reply(false, "no albums");
    if (shuffle)
        std::shuffle(albums->begin(), albums->end(), rng);
    auto first = [this, albums, shuffle, reply](Json tracks) {
        if (!tracks.is_array() || tracks.empty())
            return reply(false, "no tracks");
        play(tracks, 0, 0, Json {{"type", "album"}, {"id", albums->front()}});
        setShuffle(shuffle);
        const uint64_t job = ++m_listJob;
        appendAlbums(albums, 1, job);
        reply(true, Json {{"albums", albums->size()}});
    };
    if (m_session.offline() && m_downloads)
        return first(m_downloads->itemTracks("album", albums->front()));
    m_session.coreCall("/albums/" + albums->front() + "/tracks", {{"browseSettings", m_library.browseSettings()}},
                       [this, first, reply](CoreReply &rep) {
        if (!rep.ok())
            return reply(false, rep.error.empty() ? "HTTP " + std::to_string(rep.status) : rep.error);
        Json tracks = jget(rep.value, "tracks");
        m_session.core().expandAll(tracks);
        first(tracks);
    });
}

void Player::appendAlbums(std::shared_ptr<std::vector<std::string>> albums, size_t next, uint64_t job)
{
    // One album at a time, each appended when it arrives; a queue replaced in between ends the job.
    if (next >= albums->size() || job != m_listJob)
        return;
    const std::string id = (*albums)[next];
    if (m_session.offline() && m_downloads) {
        Json tracks = m_downloads->itemTracks("album", id);
        if (!tracks.empty())
            addTracks(tracks, "end");
        return Loop::instance().invokeLater([this, albums, next, job] { appendAlbums(albums, next + 1, job); }, m_life.guard());
    }
    m_session.coreCall("/albums/" + id + "/tracks", {{"browseSettings", m_library.browseSettings()}},
                       [this, albums, next, job](CoreReply &rep) {
        if (job != m_listJob)
            return;
        if (rep.ok()) {
            Json tracks = jget(rep.value, "tracks");
            m_session.core().expandAll(tracks);
            if (tracks.is_array() && !tracks.empty())
                addTracks(tracks, "end");
        }
        appendAlbums(albums, next + 1, job);
    });
}

void Player::play(const Json &tracks, int index, double start, const Json &context, bool keepRadio)
{
    ++m_listJob;   // a header Play now still appending albums stops here
    auto items = itemsFrom(tracks);
    if (items.empty())
        return;
    if (!keepRadio)
        endRadio();   // replaced: the session ends
    returnRadioPrefetch();
    if (Playing *p = current(); p && p->started)
        finishHistory(p->serial, position());
    m_items.clear();
    for (auto &i : items) {
        i.uid = ++m_nextUid;
        m_items.push_back(std::move(i));
    }
    m_context = context.is_object() ? context : Json::object();
    index = std::clamp(index, 0, int(m_items.size()) - 1);
    m_order.resize(m_items.size());   // a new queue: all of it
    std::iota(m_order.begin(), m_order.end(), 0);
    rebuildOrder(index);
    // Recent Activity (docs/arc-ux.md 37): ARC sends a "recent" for the album, playlist, artist or composition a play
    // starts from (capture L238: type play, the album), and for a radio session its seed (type radio); the Core files
    // these as the recents Recent Activity lists (playHistory makes none). A lone track, a mix or a folder record
    // nothing, like ARC (its Track tile play left no recent on a real Core).
    const std::string ctxType = jstr(m_context, "type"), ctxId = jstr(m_context, "id");
    const bool recorded = keepRadio ? (ctxType == "track" || ctxType == "album" || ctxType == "artist")
                                    : (ctxType == "album" || ctxType == "playlist" || ctxType == "artist" || ctxType == "composition" || ctxType == "station");
    if (recorded && !ctxId.empty() && !m_session.profileId().empty())
        m_sync.addMutation({{"mutationType", "recent"}, {"profileId", m_session.profileId()}, {"type", keepRadio ? "radio" : "play"},
                            {"objectType", ctxType}, {"objectId", ctxId}, {"text", nullptr}});
    startAt(m_cur, start);
    publishQueue();
    fillQueueMeta();
}

Player::Playing *Player::current()
{
    auto it = m_playing.find(m_current);
    return it == m_playing.end() ? nullptr : &it->second;
}

void Player::startAt(int orderPos, double start, bool paused)
{
    if (orderPos < 0 || orderPos >= int(m_order.size()))
        return;
    m_restoredPos = -1;   // playing: the saved position has done its job
    if (Playing *p = current(); p && p->started)
        finishHistory(p->serial, position());
    returnRadioPrefetch();
    m_decoder->reset();
    m_sink->flush();
    m_prefetched = 0;
    m_prefetchedEnd = false;
    const Item &item = m_items[size_t(m_order[size_t(orderPos)])];
    const uint64_t serial = ++m_serial;
    Playing p;
    p.serial = serial;
    p.uid = item.uid;
    p.orderPos = orderPos;
    p.length = jdouble(item.meta, "lengthSeconds");
    m_playing.clear();   // the decoder dropped everything queued
    m_playing[serial] = std::move(p);
    m_current = serial;
    m_cur = orderPos;
    m_pausedPos = start;
    setState(paused ? "paused" : "buffering");
    publish();
    publishQueue();
    resolve(item, serial, start, [this, serial](bool ok, const std::string &err, bool unplayable) {
        if (serial != m_current)
            return;
        if (!ok)
            return onDecodeError(serial, err, unplayable);
        m_decoder->enqueue(m_playing[serial].job);
        m_sink->setPaused(m_state == "paused");   // also ends an earlier pause: play started a track over
        startSink();
    });
}

void Player::resolve(const Item &item, uint64_t serial, double start, std::function<void(bool, const std::string &, bool)> done)
{
    const std::string q = quality();
    const std::string trackId = item.trackId;
    // A downloaded track plays from its file with the playback info stored with it (docs/arc-protocol.md 16.6).
    if (const Json local = m_downloads ? m_downloads->localTrack(trackId) : Json(); local.is_object()) {
        Loop::instance().invokeLater([this, serial, start, done, local] {
            auto it = m_playing.find(serial);
            if (it == m_playing.end())
                return;
            Playing &p = it->second;
            TrackJob job;
            job.serial = serial;
            job.start = start;
            job.request.url = "file://" + jstr(local, "path");
            p.playbackInfo = jget(local, "playbackInfo").is_object() ? jget(local, "playbackInfo") : Json::object();
            p.playbackInfo["downloaded"] = true;
            p.playbackInfo["downloadMeta"] = jget(local, "meta");
            p.job = job;
            planJob(p);
            p.resolved = true;
            done(true, {}, false);
        }, m_life.guard());
        return;
    }
    if (m_session.offline()) {
        Loop::instance().invokeLater([done] { done(false, "not downloaded (offline)", true); }, m_life.guard());
        return;
    }
    if (isStation(item.meta)) {
        Loop::instance().invokeLater([this, serial, done, url = jstr(item.meta, "stream")] {
            const auto it = m_playing.find(serial);
            if (it == m_playing.end())
                return;
            TrackJob job;
            job.serial = serial;
            job.live = true;
            job.request.url = url;
            it->second.job = job;
            planJob(it->second);
            it->second.resolved = true;
            done(true, {}, false);
        }, m_life.guard());
        return;
    }
    std::string playbackId = jstr(item.meta, "playbackTrackId");
    if (playbackId.empty())
        playbackId = trackId;
    fetchStream(trackId, playbackId, q, [this, serial, start, done, trackId, playbackId, q](Stream st) {
        auto it = m_playing.find(serial);
        if (it == m_playing.end())
            return;   // superseded
        if (!st.error.empty())
            return done(false, st.error, st.unplayable);
        Playing &p = it->second;
        TrackJob job;
        job.serial = serial;
        job.start = start;
        if (m_session.core().isCoreUrl(st.media)) {
            job.request = m_session.core().coreRequest(st.media);
        } else {
            job.request.url = st.media;
            m_session.cloud().applyCloudTls(job.request);
            job.request.followRedirects = true;
        }
        job.request.connectTimeoutMs = 10000;
        job.hls = st.playlist.valid();
        std::vector<std::string> uris = st.uris();
        job.playlist = std::move(st.playlist);
        job.lease = std::make_shared<StreamLease>(std::move(uris), [this, trackId, playbackId, q, g = m_life.guard()](StreamLease::Renewed renewed) {
            if (!g)
                return renewed({});
            fetchStream(trackId, playbackId, q, [trackId, q, renewed](Stream st) {
                if (st.error.empty())
                    logDebug("arcd: new stream URLs for {} ({})", trackId, q);
                else
                    logWarning("arcd: new stream URLs for {} failed: {}", trackId, st.error);
                renewed(st.error.empty() ? st.uris() : std::vector<std::string>());
            });
        }, m_renewAfterMs);
        p.job = job;
        p.resolved = true;
        p.playbackInfo = st.info;
        planJob(p);   // volume leveling and the rest of MUSE run in the decoder's DSP chain (64-bit float)
        done(true, {}, false);
    });
}

std::vector<std::string> Player::Stream::uris() const
{
    if (!playlist.valid())
        return {media};
    std::vector<std::string> out;
    for (const auto &seg : playlist.segments)
        out.push_back(seg.uri);
    return out;
}

void Player::fetchStream(const std::string &trackId, const std::string &playbackId, const std::string &quality, std::function<void(Stream)> done)
{
    struct Pending {
        int left = 2;
        Stream st;
        Json uris;
    };
    auto pend = std::make_shared<Pending>();
    auto finish = [this, pend, done, g = m_life.guard()] {
        if (!g || --pend->left > 0)
            return;
        Stream &st = pend->st;
        auto unplayable = [&](const std::string &why) {
            st.error = why;
            st.unplayable = true;
        };
        if (st.error.empty() && jstr(pend->uris, "status") != "Success")
            unplayable("playbackuri: " + jstr(pend->uris, "status"));
        if (!st.error.empty())
            return done(std::move(st));
        std::vector<std::string> uris;
        for (const auto &u : jget(pend->uris, "playbackUris"))
            if (u.is_string())
                uris.push_back(m_session.core().expandApiUri(u.get<std::string>()));
        const std::string ep = m_session.core().endpoint();
        for (const auto &u : uris)
            if (st.media.empty() && !ep.empty() && u.starts_with(ep + "/"))
                st.media = u;
        for (const auto &u : uris)
            if (st.media.empty() && m_session.core().isCoreUrl(u))
                st.media = u;
        if (st.media.empty() && !uris.empty())
            st.media = uris.front();
        if (st.media.empty()) {
            unplayable("playbackuri: no URI");
        } else if (const Json &pl = jget(st.info, "hlsPlaylist"); pl.is_string()) {
            st.playlist = parseHls(pl.get<std::string>(), st.media);
            if (!st.playlist.valid())
                unplayable("empty HLS playlist");
        }
        done(std::move(st));
    };
    m_session.coreCall("/playback/info/" + trackId + "?quality=" + quality, Json(), [pend, finish](CoreReply &r) {
        if (!r.ok()) {
            pend->st.unplayable = r.status == 404;
            pend->st.error = r.status == 404 ? "track not playable" : "playback/info: " + (r.error.empty() ? "HTTP " + std::to_string(r.status) : r.error);
        } else {
            pend->st.info = r.value;
        }
        finish();
    });
    m_session.cloud().playbackUri(m_session.core().coreId(), playbackId, quality, [pend, finish](bool ok, const Json &r) {
        if (ok)
            pend->uris = r;
        else if (pend->st.error.empty())
            pend->st.error = jstr(r);
        finish();
    });
}

std::optional<int> Player::nextOrderPos() const
{
    if (m_order.empty() || m_cur < 0)
        return std::nullopt;
    if (m_repeat == "one")
        return m_cur;
    if (m_cur + 1 < int(m_order.size()))
        return m_cur + 1;
    if (m_repeat == "all")
        return 0;
    return std::nullopt;
}

bool Player::canNext() const
{
    return m_cur >= 0 && (m_cur + 1 < int(m_order.size()) || m_repeat == "all" || !m_radio.buffer.empty() || prefetchedIsRadio());
}

void Player::prefetchNext()
{
    if (m_prefetched || m_prefetchedEnd)
        return;
    const auto nextPos = nextOrderPos();
    if (!nextPos && radioCanContinue()) {
        if (m_radio.state == "off")
            return startAutoRadio();   // prefetchNext again once it answered
        if (m_radio.buffer.empty())
            return radioRequestMore();  // the same, once more tracks came (or the session ended)
        // The next radio track: decoded after the current one like any other, it joins the queue when it starts.
        Item it;
        it.uid = ++m_nextUid;
        it.meta = m_radio.buffer.front();
        it.trackId = jstr(it.meta, "trackId");
        it.fromRadio = true;
        it.radioGen = m_radio.gen;
        m_radio.buffer.pop_front();
        m_items.push_back(it);
        const uint64_t serial = ++m_serial;
        m_prefetched = serial;
        Playing p;
        p.serial = serial;
        p.uid = it.uid;
        p.orderPos = -1;
        p.length = jdouble(it.meta, "lengthSeconds");
        m_playing[serial] = std::move(p);
        publishRadio();
        radioRequestMore();
        resolve(m_items.back(), serial, 0, [this, serial](bool ok, const std::string &err, bool unplayable) {
            if (serial != m_prefetched)
                return;
            if (!ok)
                return onDecodeError(serial, err, unplayable);
            m_decoder->enqueue(m_playing[serial].job);
        });
        return;
    }
    const uint64_t serial = ++m_serial;
    m_prefetched = serial;
    if (!nextPos) {
        m_prefetchedEnd = true;
        TrackJob end;
        end.serial = serial;
        end.endOfStream = true;
        m_decoder->enqueue(end);
        return;
    }
    const Item &item = m_items[size_t(m_order[size_t(*nextPos)])];
    Playing p;
    p.serial = serial;
    p.uid = item.uid;
    p.orderPos = *nextPos;
    p.length = jdouble(item.meta, "lengthSeconds");
    m_playing[serial] = std::move(p);
    resolve(item, serial, 0, [this, serial](bool ok, const std::string &err, bool unplayable) {
        if (serial != m_prefetched)
            return;
        if (!ok)
            return onDecodeError(serial, err, unplayable);
        m_decoder->enqueue(m_playing[serial].job);
    });
}

void Player::next()
{
    int n = m_cur + 1 < int(m_order.size()) ? m_cur + 1 : (m_repeat == "all" ? 0 : -1);
    if (n < 0)
        n = takeRadioIntoQueue();   // past the end: the next radio track, if a session has one
    if (n < 0) {
        stop();
        return;
    }
    startAt(n, 0, m_state == "paused");
}

void Player::previous()
{
    if (m_order.empty())
        return;
    if (position() > 3.0 || m_cur <= 0) {
        if (m_cur < 0)
            return;
        if (m_state == "stopped")
            startAt(m_cur, 0);
        else
            seek(0);
        return;
    }
    startAt(m_cur - 1, 0, m_state == "paused");
}

void Player::pause()
{
    if (m_state != "playing" && m_state != "buffering")
        return;
    m_pausedPos = position();
    if (Playing *p = current(); p && p->job.live && !p->failed) {
        p->failed = true;   // live: play joins the station where it is then
        m_decoder->reset();
        m_sink->flush();
    }
    m_sink->setPaused(true);
    if (Playing *p = current(); p && p->started)
        p->ranges.playedTo(m_pausedPos);
    setState("paused");
    m_tick.stop();
    m_server.position(m_pausedPos, false);
    reportSession();    saveQueueSoon();
}

void Player::resume()
{
    if (Playing *p = current(); m_state == "paused" && p && p->failed) {
        // The stream had failed: a new one, from here.
        if (!p->resolved || p->job.live)
            return startAt(m_cur, m_pausedPos);
        seek(m_pausedPos);
    }
    if (m_state == "paused") {
        if (!startSink())
            return;
        m_sink->setPaused(false);
        if (Playing *p = current(); p && p->started)
            p->ranges.jumpTo(m_pausedPos);
        setState(current() && current()->started ? "playing" : "buffering");
        m_tick.start();
        reportSession();
        return;
    }
    if (m_state == "stopped" && !m_order.empty()) {
        const double at = std::max(0.0, m_restoredPos);   // a restored queue goes on where it was
        startAt(std::max(0, m_cur), at);
    }
}

// The output is gone, or didn't let us in: pause where it was. Nothing moves to another output by itself.
void Player::outputLost(const std::string &why)
{
    const OutputTarget out = m_outputs ? m_outputs->target() : OutputTarget {};
    if (m_state == "playing" || m_state == "buffering") {
        pause();
        std::string text = why.empty() ? std::string("The audio output is gone.") : "The audio output can't be opened: " + why;
        if (m_outputs && !out.name.empty() && !m_outputs->available())
            text = out.name + " was disconnected.";
        else if (out.kind == "alsa" && !why.empty())
            text = why;   // in words already
        else if (const auto others = m_outputs ? m_outputs->othersPlaying() : std::vector<std::string>(); !others.empty() && !why.empty()) {
            std::string apps;
            for (size_t i = 0; i < others.size(); ++i)
                apps += (i == 0 ? "" : i + 1 == others.size() ? " and " : ", ") + others[i];
            text = apps + (others.size() == 1 ? " is" : " are") + " using " + (out.name.empty() ? "the output" : out.name)
                   + (out.exclusive ? ". Bit-perfect playback needs it alone." : " exclusively.");
        }
        m_server.message(text);
    }
    m_sink->stop();
}

bool Player::startSink()
{
    if (m_outputs && !m_outputs->available()) {
        if (m_state == "playing" || m_state == "buffering")
            pause();
        m_server.message(m_outputs->target().name + " isn't connected.");
        return false;
    }
    m_sink->start();
    return true;
}

void Player::playPause()
{
    if (m_state == "playing" || m_state == "buffering")
        pause();
    else
        resume();
}

void Player::stop()
{
    endRadio();   // stopped: the session ends
    if (m_state != "stopped")
        m_pausedPos = position();   // kept with the queue
    if (Playing *p = current(); p && p->started)
        finishHistory(p->serial, position());
    m_decoder->reset();
    m_sink->stop();
    m_prefetched = 0;
    m_prefetchedEnd = false;
    m_tick.stop();
    if (m_state != "stopped") {
        setState("stopped");
        reportSession();
    }
    saveQueueSoon();
}

void Player::seek(double seconds)
{
    Playing *p = current();
    if (!p || !p->resolved || p->job.live)
        return;
    seconds = std::max(0.0, seconds);
    if (p->length > 0)
        seconds = std::min(seconds, std::max(0.0, p->length - 0.05));
    if (p->started)
        p->ranges.playedTo(position());
    const bool paused = m_state == "paused";
    returnRadioPrefetch();
    m_decoder->reset();
    m_sink->flush();
    if (m_prefetched)
        m_playing.erase(m_prefetched);
    m_prefetched = 0;
    m_prefetchedEnd = false;
    p->failed = false;   // tried again from there
    TrackJob job = p->job;
    job.start = seconds;
    m_decoder->enqueue(job);
    m_pausedPos = seconds;
    if (!paused && startSink()) {
        setState(p->started ? "playing" : "buffering");
    }
    m_server.position(seconds, !paused, true);
    seeked.emit(seconds);    if (paused)
        saveQueueSoon();
}

void Player::setShuffle(bool on)
{
    if (on == m_shuffle)
        return;
    m_shuffle = on;
    saveSettings();
    const int item = m_cur >= 0 && m_cur < int(m_order.size()) ? m_order[size_t(m_cur)] : -1;
    rebuildOrder(item);
    if (dropPrefetched()) {
        if (m_state == "playing" || m_state == "paused")
            prefetchNext();
    } else if (m_prefetched) {
        seek(position());
    }
    publishQueue();
    publish();
    reportSession();
}

void Player::setRepeat(const std::string &mode)
{
    if (mode == m_repeat)
        return;
    m_repeat = mode;
    saveSettings();
    if (dropPrefetched()) {
        if (m_state == "playing" || m_state == "paused")
            prefetchNext();
    } else if (m_prefetched) {
        seek(position());
    }
    publish();
    reportSession();
}

double Player::position() const
{
    if (m_state == "paused" || m_state == "buffering" || m_state == "stopped")
        return m_pausedPos;
    if (m_queue.playingSerial() == m_current)
        return m_queue.playingPos();
    return m_pausedPos;
}

// ---- events from the sink ------------------------------------------------------------------------

void Player::onTrackStarted(uint64_t serial, double pos)
{
    auto it = m_playing.find(serial);
    if (it == m_playing.end())
        return;
    Playing &p = it->second;
    if (serial != m_current) {
        // Gapless: the next track took over.
        if (Playing *prev = current())
            finishHistory(prev->serial, prev->length > 0 ? prev->length : position());
        m_playing.erase(m_current);
        m_current = serial;
        if (p.orderPos == -1) {
            // A radio track: it joins the queue now, after what played.
            m_order.push_back(itemIndex(p.uid));
            p.orderPos = int(m_order.size()) - 1;
        }
        m_cur = p.orderPos;
        m_prefetched = 0;
        m_prefetchedEnd = false;
        publishQueue();
    }
    if (const Item *item = itemByUid(p.uid); item && item->fromRadio && !p.started && !m_radio.sessionId.empty()) {
        // ARC tells the session which of its tracks played (RoonRadio pendingFeedbackPicked -> notifypicked).
        radioOp(m_radio.sessionId, "notifypicked", {{"trackIds", Json::array({item->trackId})}});
        radioRequestMore();
        publishRadio();
    }
    if (!p.started) {
        p.started = true;
        p.startedAt = isoNow();
    }
    p.ranges.jumpTo(pos);
    m_pausedPos = pos;
    if (m_state == "buffering")
        setState("playing");
    if (m_state == "playing")
        m_tick.start();
    publish();
    reportSession();
    prefetchNext();
}

void Player::onTrackFinished(uint64_t serial)
{
    auto it = m_playing.find(serial);
    if (it == m_playing.end())
        return;
    finishHistory(serial, 0);   // the end position came with the event (ranges already extended)
    // The next track could not be fetched while this one played: try now.
    if (serial == m_current && !m_prefetched && !m_prefetchedEnd && !it->second.failed)
        if (const auto n = nextOrderPos())
            startAt(*n, 0);
}

void Player::onStreamFinished()
{
    endRadio();
    m_sink->stop();
    m_tick.stop();
    m_prefetched = 0;
    m_prefetchedEnd = false;
    if (Playing *p = current())
        m_pausedPos = p->length;
    setState("stopped");
    reportSession();
    m_server.position(m_pausedPos, false);
}

void Player::onDecodeError(uint64_t serial, const std::string &err, bool unplayable)
{
    logWarning("arcd: track {} failed: {}", serial, err);
    m_server.message("Playback failed: " + err);
    auto it = m_playing.find(serial);
    if (it == m_playing.end())
        return;
    const int pos = it->second.orderPos;
    const bool started = it->second.started;
    if (serial == m_current && !unplayable) {
        // The network or a server failed: stop here, and play goes on from this place.
        const double at = position();
        it->second.failed = true;
        if (m_state == "playing" || m_state == "buffering")
            pause();
        m_pausedPos = at;
        m_decoder->reset();
        m_sink->flush();
        if (m_prefetched)
            m_playing.erase(m_prefetched);
        m_prefetched = 0;
        m_prefetchedEnd = false;
        return;
    }
    if (serial == m_current && !started) {
        // Skip it.
        m_playing.erase(serial);
        if (pos + 1 < int(m_order.size()))
            startAt(pos + 1, 0);
        else {
            m_current = 0;
            m_sink->stop();
            setState("stopped");
        }
        return;
    }
    if (serial == m_prefetched) {
        // Prefetch the one after it, so the current track still leads somewhere.
        m_playing.erase(serial);
        m_prefetched = 0;
        if (!unplayable)
            return;   // it is asked for again when the current track ends
        if (pos < 0) {
            prefetchNext();   // a radio track: the session's next one
            return;
        }
        const int saved = m_cur;
        m_cur = pos;
        prefetchNext();
        m_cur = saved;
    }
}

void Player::finishHistory(uint64_t serial, double endPos)
{
    auto it = m_playing.find(serial);
    if (it == m_playing.end()) {
        logDebug("arcd: play history: track {} is no longer tracked", serial);
        return;
    }
    if (it->second.reported || !it->second.started) {
        logDebug("arcd: play history: track {} {}", serial, it->second.reported ? "already reported" : "never started");
        return;
    }
    Playing &p = it->second;
    p.reported = true;
    if (endPos > 0)
        p.ranges.playedTo(endPos);
    const double played = p.ranges.playedSeconds();
    const Item *item = itemByUid(p.uid);
    if (!item) {
        logDebug("arcd: play history: track {} has no queue item", serial);
        return;
    }
    if (isStation(item->meta))
        return;
    double length = jdouble(item->meta, "lengthSeconds");
    if (length <= 0)
        length = p.length;
    if (!countsAsPlay(played, length) || m_session.profileId().empty()) {
        logDebug("arcd: play history: {} not sent ({:.1f}/{:.1f} s{})", item->trackId, played, length,
                 m_session.profileId().empty() ? ", no profile" : "");
        return;
    }
    std::string format;
    if (const Json &sp = jget(p.playbackInfo, "sourceSignalPath"); sp.is_array() && !sp.empty())
        format = jstr(sp[0], "quality");
    if (format.empty() && !jstr(p.info, "codec").empty())
        format = losslessCodec(jstr(p.info, "codec")) ? "lossless" : "lossy";
    Json m = {{"mutationType", "playHistory"},
              {"timestamp", isoNow()},
              {"profileId", m_session.profileId()},
              {"trackId", item->trackId},
              {"playedSeconds", int64_t(std::llround(played))},
              {"lengthSeconds", length > 0 ? Json(int64_t(std::llround(length))) : Json()},
              {"contextType", jstrOr(m_context, "type", "track")},
              {"contextId", m_context.contains("id") ? m_context["id"] : Json()},
              {"playedHow", item->fromRadio ? "radio" : "manual"},
              {"format", format.empty() ? Json() : Json(format)},
              {"startedAt", p.startedAt.empty() ? Json() : Json(p.startedAt)},
              {"endedAt", isoNow()},
              {"ranges", p.ranges.toJson()}};
    logInfo("arcd: play history {} {:.1f}/{:.1f} s", item->trackId, played, length);
    m_sync.addMutation(std::move(m));
}

void Player::setState(const std::string &s)
{
    if (m_state == s)
        return;
    m_state = s;
    publish();
}

void Player::tick()
{
    if (m_state != "playing") {
        m_tick.stop();
        return;
    }
    const double pos = position();
    if (Playing *p = current(); p && p->started && m_queue.playingSerial() == m_current)
        p->ranges.playedTo(pos);
    m_server.position(pos, true);
}

void Player::publish()
{
    Json now = Json::object();
    const Playing *p = nullptr;
    if (auto it = m_playing.find(m_current); it != m_playing.end())
        p = &it->second;
    const Item *item = p ? itemByUid(p->uid) : nullptr;
    if (item) {
        const Json &album = jget(item->meta, "album");
        Json loudness = Json::object();   // as the Core has it (19.3.5)
        for (const char *k : {"trackGainDb", "trackPeakDb", "albumGainDb", "albumPeakDb"})
            if (const Json &v = jget(p->playbackInfo, k); v.is_number())
                loudness[k] = v;
        now = {{"trackId", item->trackId},
               {"title", jstr(item->meta, "title")},
               {"artist", artistsOf(item->meta)},
               {"album", jstr(album, "title")},
               {"albumId", jget(album, "albumId")},
               {"imageUri", jget(album, "imageUri")},
               {"lengthSeconds", p->length > 0 ? Json(p->length) : jget(item->meta, "lengthSeconds")},
               {"info", p->info},
               {"signalPath", jget(p->playbackInfo, "sourceSignalPath")},
               {"loudness", loudness},
               {"pipeline", pipeline(*p)},
               {"quality", overallQuality(pipeline(*p))},
               {"downloaded", jbool(p->playbackInfo, "downloaded")},
               {"hls", p->job.hls},
               {"gain", p->job.dsp.leveling ? p->job.dsp.levelingDb : 0.0},
               {"artPath", m_artPath},
               // What Now Playing needs without asking for the track again: lyrics, credits, artist links.
               {"hasLyrics", jbool(item->meta, "hasLyrics")},
               {"hasLRC", jbool(item->meta, "hasLRC")},
               {"credits", jget(item->meta, "credits").is_array() ? jget(item->meta, "credits") : Json::array()},
               {"artists", artistRefs(item->meta)},
               {"composition", jget(item->meta, "composition")},
               {"fromRadio", item->fromRadio}};
        if (isStation(item->meta)) {
            now["stationId"] = jget(item->meta, "stationId");
            now["liveTitle"] = jstr(p->info, "liveTitle");
        }
        ensureMeta(*item);
        const std::string uri = jstr(album, "imageUri");
        if (!uri.empty() && jstr(m_now, "imageUri") != uri) {
            m_artPath.clear();
            now["artPath"] = "";
            m_images.get(uri, "500sq", [this, uri, g = m_life.guard()](bool ok, const std::string &path) {
                if (!g || !ok || jstr(m_now, "imageUri") != uri)
                    return;
                m_artPath = path;
                m_now["artPath"] = path;
                m_props.set("nowPlaying", m_now);
                changed.emit();
            });
        } else if (!uri.empty()) {
            now["artPath"] = m_artPath;
        }
    }
    if (!item && m_restoredPos >= 0 && m_cur >= 0 && m_cur < int(m_order.size())) {
        // A queue restored at start, not played yet: Now Playing and the mini player show its track, paused where it was.
        const Item &it = m_items[size_t(m_order[size_t(m_cur)])];
        const Json &album = jget(it.meta, "album");
        now = {{"trackId", it.trackId},
               {"title", jstr(it.meta, "title")},
               {"artist", artistsOf(it.meta)},
               {"album", jstr(album, "title")},
               {"albumId", jget(album, "albumId")},
               {"imageUri", jget(album, "imageUri")},
               {"lengthSeconds", jget(it.meta, "lengthSeconds")},
               {"position", m_restoredPos},
               {"artPath", jstr(m_now, "imageUri") == jstr(album, "imageUri") ? Json(m_artPath) : Json("")},
               {"hasLyrics", jbool(it.meta, "hasLyrics")},
               {"hasLRC", jbool(it.meta, "hasLRC")},
               {"credits", Json::array()},
               {"artists", artistRefs(it.meta)},
               {"composition", jget(it.meta, "composition")},
               {"fromRadio", false}};
        if (isStation(it.meta))
            now["stationId"] = jget(it.meta, "stationId");
        const std::string uri = jstr(album, "imageUri");
        if (!uri.empty() && jstr(m_now, "imageUri") != uri) {
            m_artPath.clear();
            m_images.get(uri, "500sq", [this, uri, g = m_life.guard()](bool ok, const std::string &path) {
                if (!g || !ok || jstr(m_now, "imageUri") != uri)
                    return;
                m_artPath = path;
                m_now["artPath"] = path;
                m_props.set("nowPlaying", m_now);
                changed.emit();
            });
        }
    }
    m_now = now;
    m_props.set("nowPlaying", m_now);
    m_props.set("player", {{"state", m_state},
                           {"index", m_cur},
                           {"count", m_order.size()},
                           {"shuffle", m_shuffle},
                           {"repeat", m_repeat},
                           {"quality", quality()},
                           {"qualityAuto", m_qualityAuto},
                           {"wifiQuality", m_wifiQuality},
                           {"cellularQuality", m_cellularQuality},
                           {"replayGain", m_muse ? m_muse->leveling() : "off"},
                           {"volumeLeveling", m_volumeLeveling},
                           {"sink", m_sink ? m_sink->name() : ""},
                           {"canNext", canNext()},
                           {"canPrevious", canPrevious()}});
    changed.emit();
}

// ---- Continue Listening --------------------------------------------------------------------------

void Player::reportSession()
{
    if (!m_session.ready() || m_order.empty() || m_cur < 0)
        return;
    Json trackIds = Json::array();
    for (int i : m_order)
        trackIds.push_back(m_items[size_t(i)].trackId);
    const Item &cur = m_items[size_t(m_order[size_t(m_cur)])];
    if (isStation(cur.meta))
        return;   // no tracks another device could go on with
    const Json &album = jget(cur.meta, "album");
    Json artists = Json::array(), lineArtists = Json::array();
    for (const auto &a : jget(album, "mainArtists")) {
        artists.push_back({{"name", jstr(a, "name")}, {"imageKey", jget(a, "avatarUri")}});
        lineArtists.push_back(jstr(a, "name"));
    }
    const std::string state = m_state == "playing" || m_state == "buffering" ? "playing" : (m_state == "paused" ? "paused" : "stopped");
    const bool radio = cur.fromRadio && m_radio.state == "active" && m_radio.seed.is_object();
    Json session = {{"zoneId", m_session.arcZone()},
                    {"zoneName", "Loom ARC"},   // what Roon shows as the source
                    {"state", state},
                    {"kind", radio ? "radio" : "tracks"},
                    {"trackIds", trackIds},
                    {"index", m_cur},
                    {"seekSeconds", int64_t(position())},
                    {"title", jstr(album, "title")},
                    {"subtitle", jstr(album, "albumArtist")},
                    {"imageKeys", Json::array()},
                    {"radioSeed", radio ? m_radio.seed : Json()},
                    {"albumId", jget(album, "albumId")},
                    {"artists", artists},
                    {"lineArtists", lineArtists},
                    {"radioArtist", nullptr},
                    {"line", nullptr},
                    {"playedCount", 0},
                    {"shuffle", m_shuffle},
                    {"loop", m_repeat == "all" ? "loop" : (m_repeat == "one" ? "loopOne" : "off")},
                    {"standsFor", "queue"},
                    {"updatedAt", isoNow()},
                    {"startedAt", nullptr}};
    // The Core wants api: keys back, not our expanded URLs.
    const std::string ep = m_session.core().endpoint();
    std::function<void(Json &)> unexpand = [&](Json &j) {
        if (j.is_string()) {
            const auto &s = j.get_ref<const std::string &>();
            if (!ep.empty() && s.starts_with(ep + "/"))
                j = "api:" + s.substr(ep.size() + 1);
        } else if (j.is_structured()) {
            for (auto &v : j)
                unexpand(v);
        }
    };
    unexpand(session);
    m_session.coreCall("/continue_listening/report",
                       {{"profileId", m_session.profileId()}, {"session", session}, {"sentAt", isoNow()}}, [](CoreReply &r) {
        if (!r.ok())
            logWarning("arcd: continue_listening/report: {} {}", r.status, r.error);
    });
}

void Player::selectContinueListening(ipc::Reply reply)
{
    m_session.coreCall("/continue_listening/select",
                       {{"profileId", m_session.profileId()}, {"zoneId", m_session.arcZone()}, {"offersOwn", true}},
                       [this, reply](CoreReply &r) {
        if (!r.ok())
            return reply(false, r.error.empty() ? "HTTP " + std::to_string(r.status) : r.error);
        Json s = jget(r.value, "session");
        m_session.core().expandAll(s);
        const auto publish = [this, reply](Json session, const Json &uri) {
            if (session.is_object())
                session["image"] = loomapi::imageKey(uri);
            m_props.set("continueListening", session);
            reply(true, Json {{"session", session}});
        };
        // A queue from an album names no cover of its own, only the album.
        const std::string album = jstr(s, "albumId");
        if (const Json &keys = jget(s, "imageKeys"); !s.is_object() || (keys.is_array() && !keys.empty()) || album.empty())
            return publish(s, s.is_object() ? jat(jget(s, "imageKeys"), 0) : Json());
        m_library.fetchObjects({album}, [s, album, publish](bool ok, const Json &objects) {
            publish(s, ok ? jget(jget(objects, album), "imageUri") : Json());
        });
    });
}

void Player::continueFrom(ipc::Reply reply)
{
    const Json s = m_props.get("continueListening");
    const Json ids = jget(s, "trackIds");
    if (!ids.is_array() || ids.empty())
        return reply(false, "no session to continue (call continueListening first)");
    const int index = jint(s, "index");
    const double seek = jdouble(s, "seekSeconds");
    const std::string loop = jstr(s, "loop");
    std::vector<std::string> list = jstringList(ids);
    m_library.fetchTracks(list, [this, ids, index, seek, loop, s, reply](bool ok, const Json &tracks) {
        Json use = ok && tracks.is_array() && tracks.size() == ids.size() ? tracks : ids;
        m_repeat = loop == "loop" ? "all" : (loop == "loopOne" ? "one" : "off");
        m_shuffle = false;   // the copied queue is already in play order
        Json ctx = Json::object();
        if (!jstr(s, "albumId").empty())
            ctx = {{"type", "album"}, {"id", jstr(s, "albumId")}};
        play(use, index, seek, ctx);
        reply(true, Json {{"count", use.size()}});
    });
}

void Player::dismissContinueListening(ipc::Reply reply)
{
    // ARC's tile "Dismiss": the offered session is named by its own zone and start time
    // (continue_listening_client.dart dismiss; the Core's DismissContinueListening matches that bundle). It plays
    // nothing anywhere.
    const Json s = m_props.get("continueListening");
    if (!s.is_object())
        return reply(false, "no Continue Listening session to dismiss");
    Json body = {{"profileId", m_session.profileId()}, {"zoneId", jget(s, "zoneId")}, {"startedAt", jget(s, "startedAt")}};
    m_session.coreCall("/continue_listening/dismiss", body, [this, reply](CoreReply &r) {
        if (!r.ok())
            return reply(false, r.error.empty() ? "HTTP " + std::to_string(r.status) : r.error);
        m_props.set("continueListening", Json());
        reply(true, Json::object());
    });
}

void Player::playStation(const Json &args, ipc::Reply reply)
{
    const std::string id = jstr(args, "stationId"), want = jstr(args, "streamId");
    if (!safeRouteId(id))
        return reply(false, "stationId required");
    m_session.coreCall("/stations/" + id, Json(), [this, id, want, reply](CoreReply &r) {
        if (!r.ok())
            return reply(false, r.status == 404 ? std::string("Station no longer exists") : r.error.empty() ? "HTTP " + std::to_string(r.status) : r.error);
        Json info = r.value;
        m_session.core().expandAll(info);
        // The stream asked for, else the one chosen here before, the station's default, or any that is available.
        const std::string chosen = jstr(jget(m_store.data(), "stationStreams"), id);
        std::string url;
        int best = 0;
        for (const Json &s : jget(info, "streams")) {
            const std::string uri = jstr(s, "uri"), sid = jstr(s, "streamId");
            if (!uri.starts_with("http://") && !uri.starts_with("https://"))
                continue;
            const int rank = !want.empty() ? (sid == want ? 4 : 0) : !jbool(s, "isAvailable") ? 0 : sid == chosen ? 3 : jbool(s, "isDefault") ? 2 : 1;
            if (rank > best) {
                best = rank;
                url = uri;
            }
        }
        if (url.empty())
            return reply(false, "No streams available for this station");
        const Json &station = jget(info, "station");
        play(Json::array({{{"stationId", id}, {"title", jstr(station, "name")}, {"stream", url}, {"album", {{"imageUri", jget(station, "imageUri")}}}}}), 0, 0,
             {{"type", "station"}, {"id", id}});
        reply(true, Json::object());
    });
}

void Player::playFolder(const Json &args, ipc::Reply reply)
{
    const Json &loc = jget(args, "contentLocation");
    if (!loc.is_object() || jstr(loc, "locationId").empty() || !jget(loc, "relativePath").is_string())
        return reply(false, "contentLocation {locationId, relativePath} required");
    const std::string sortBy = jstrOr(args, "sortBy", "name"), order = jstrOr(args, "order", "asc");
    if (!kFolderSorts.count(sortBy))
        return reply(false, "unknown sortBy " + sortBy);
    if (order != "asc" && order != "desc")
        return reply(false, "order is asc or desc");
    const bool shuffle = jbool(args, "shuffle");
    const std::string mode = jstr(args, "mode");
    if (!mode.empty() && mode != "next" && mode != "end")
        return reply(false, "mode is next or end");
    Json body = {{"profileId", m_session.profileId()}, {"contentLocation", {{"locationId", jstr(loc, "locationId")},
                                                                            {"relativePath", jstr(loc, "relativePath")}}},
                 {"sortBy", sortBy}, {"order", order}, {"shuffle", shuffle}, {"browseSettings", m_library.browseSettings()}};
    const int index = jint(args, "index");
    m_session.coreCall("/folder/tracks", body, [this, reply, index, shuffle, mode](CoreReply &r) {
        if (!r.ok())
            return reply(false, r.status == 404 ? std::string("This folder is no longer available")
                                                : r.error.empty() ? "HTTP " + std::to_string(r.status) : r.error);
        Json tracks = jget(r.value, "tracks");
        m_session.core().expandAll(tracks);
        if (!tracks.is_array() || tracks.empty())
            return reply(false, "no tracks");
        if (!mode.empty()) {
            addTracks(tracks, mode);
            return reply(true, Json {{"count", tracks.size()}});
        }
        if (shuffle && m_shuffle) {
            m_shuffle = false;   // the Core shuffled them already
            saveSettings();
        }
        play(tracks, index, 0, {{"type", "folder"}});
        reply(true, Json {{"count", tracks.size()}});
    });
}

// Now Playing shows lyrics and credits from the track itself: a queue item that came as a bare id gets its TrackLite
// (POST /tracks) once.
void Player::ensureMeta(const Item &item)
{
    if (item.trackId.empty() || jhas(item.meta, "credits") || !m_metaAsked.insert(item.trackId).second)
        return;
    const std::string id = item.trackId;
    m_library.fetchTracks({id}, [this, id, g = m_life.guard()](bool ok, const Json &tracks) {
        if (!g || !ok || !tracks.is_array() || tracks.empty() || !tracks[0].is_object())
            return;
        for (auto &it : m_items)
            if (it.trackId == id && !jhas(it.meta, "credits"))
                it.meta = tracks[0];
        publishQueue();
        publish();
    });
}

// A queue item that came as a bare id with nothing known about it gets its TrackLite (POST /tracks), batched, so its
// queue row has a title, artists, cover and length (a library "Play all tracks" queues ids only).
void Player::fillQueueMeta()
{
    std::vector<std::string> ids;
    for (const auto &it : m_items)
        if (!jhas(it.meta, "title") && m_metaAsked.insert(it.trackId).second)
            ids.push_back(it.trackId);
    constexpr size_t kBatch = 100;
    for (size_t at = 0; at < ids.size(); at += kBatch) {
        std::vector<std::string> part(ids.begin() + at, ids.begin() + std::min(ids.size(), at + kBatch));
        m_library.fetchTracks(part, [this, g = m_life.guard()](bool ok, const Json &tracks) {
            if (!g || !ok || !tracks.is_array())
                return;
            bool changed = false;
            for (const auto &t : tracks) {
                const std::string id = jstr(t, "trackId");
                for (auto &it : m_items)
                    if (!id.empty() && it.trackId == id && !jhas(it.meta, "title")) {
                        it.meta = t;
                        changed = true;
                    }
            }
            if (changed) {
                publishQueue();
                publish();
            }
        });
    }
}

// The queue's titles and names in the languages picked now.
void Player::refreshQueueMeta()
{
    std::set<std::string> ids;
    for (const auto &it : m_items)
        if (!it.trackId.empty() && !isStation(it.meta))
            ids.insert(it.trackId);
    std::vector<std::string> part;
    const auto ask = [this, &part] {
        m_library.fetchTracks(std::exchange(part, {}), [this, g = m_life.guard()](bool ok, const Json &tracks) {
            if (!g || !ok || !tracks.is_array())
                return;
            std::map<std::string, const Json *> byId;
            for (const auto &t : tracks)
                if (t.is_object())
                    byId[jstr(t, "trackId")] = &t;
            for (auto &it : m_items)
                if (const auto at = byId.find(it.trackId); !it.trackId.empty() && at != byId.end())
                    it.meta.update(*at->second);   // what only the queue knows of it stays
            publishQueue();
            publish();
        });
    };
    for (const std::string &id : ids) {
        part.push_back(id);
        if (part.size() == 100)
            ask();
    }
    if (!part.empty())
        ask();
}

// ---- Roon Radio ----------------------------------------------------------------------------------

// The only place a radio session is created. Its zone is always arcd's own ARC zone (arc:<uuid>, the id Continue
// Listening reports carry): the Core creates the session on the Roon zone with that id (core-mobile-api.md 2.8), so
// any other id would drive one of the user's real zones. No caller can pass a zone in.
void Player::radioNew(const std::string &type, const std::string &objectId, bool preplay,
                      std::function<void(bool, const Json &, const std::string &)> done)
{
    const std::string zone = m_session.arcZone();
    if (!isArcZone(zone)) {
        logWarning("arcd: no valid ARC zone id ({}), Roon Radio not started", zone);
        return done(false, Json(), "Roon Radio needs arcd's own ARC zone");
    }
    if (m_session.profileId().empty())
        return done(false, Json(), "no profile");
    logInfo("arcd: Roon Radio {} {} on zone {}", type, objectId, zone);
    const Json body = {{"zoneId", zone},
                       {"profileId", m_session.profileId()},
                       {"type", type},
                       {"objectId", objectId},
                       {"preplayTrackFromSeed", preplay},
                       {"limitToLibrary", m_radio.limitToLibrary},
                       {"filterExplicitContent", m_radio.filterExplicit},
                       {"browseSettings", m_library.browseSettings()}};
    m_session.coreCall("/radio/session/new", body, [this, done, g = m_life.guard()](CoreReply &r) {
        if (!g)
            return;
        if (!r.ok())
            return done(false, Json(), r.status == 404 ? std::string("Roon Radio is not available.")
                                                       : "Couldn't Start Roon Radio (" + (r.error.empty() ? "HTTP " + std::to_string(r.status) : r.error) + ")");
        Json v = r.value;
        m_session.core().expandAll(v);
        const std::string status = jstr(v, "status");
        if (jstr(v, "sessionId").empty() || !status.starts_with("started"))
            return done(false, v, status == "failedSeedNotFound" ? std::string("Roon Radio: Nothing similar to play!")
                                                                 : "Couldn't Start Roon Radio" + (status.empty() ? "" : " (" + status + ")"));
        done(true, v, {});
    });
}

void Player::radioOp(const std::string &sessionId, const std::string &op, const Json &body)
{
    if (!safeRouteId(sessionId))
        return;
    m_session.coreCall("/radio/session/" + sessionId + "/" + op, body, [sessionId, op](CoreReply &r) {
        if (!r.ok() && !(op == "end" && r.status == 404))
            logWarning("arcd: radio {} {}: {} {}", sessionId, op, r.status, r.error);
    });
}

Json Player::radioTracks(const Json &reply) const
{
    Json out = Json::array();
    for (const auto &item : jget(reply, "items"))
        for (const auto &t : jget(item, "tracks"))
            if (t.is_object() && safeRouteId(jstr(t, "trackId")) && !(jhas(t, "isAvailableForPlayback") && !jbool(t, "isAvailableForPlayback")))
                out.push_back(t);
    return out;
}

void Player::startRadio(const std::string &type, const std::string &objectId, ipc::Reply reply)
{
    const auto t = kRadioTypes.find(type);
    if (t == kRadioTypes.end())
        return reply(false, "type is trackRadio, albumRadio, artistRadio, genreRadio or playArtist");
    if (objectId.empty() || (type != "genreRadio" && !safeRouteId(objectId)))
        return reply(false, "objectId required");
    endRadio();
    const uint64_t gen = ++m_radio.gen;
    m_radio.state = "starting";
    m_radio.autoSession = false;
    m_radio.seed = {{"type", t->second}, {"objectId", objectId}};
    m_radio.error.clear();
    publishRadio();
    const std::string seedType = t->second;
    // An explicit start plays now: preplayTrackFromSeed (docs/arc-protocol.md 13.1); auto radio sends false.
    radioNew(type, objectId, true, [this, gen, reply, seedType, objectId](bool ok, const Json &r, const std::string &err) {
        if (gen != m_radio.gen) {
            if (ok)
                radioOp(jstr(r, "sessionId"), "end", Json::object());
            return reply(false, "cancelled");
        }
        Json tracks = ok ? radioTracks(r) : Json::array();
        if (ok && tracks.empty()) {
            radioOp(jstr(r, "sessionId"), "end", Json::object());
            ok = false;
        }
        if (!ok) {
            const std::string e = err.empty() ? "Roon Radio: Nothing similar to play!" : err;
            m_radio.state = "off";
            m_radio.seed = Json();
            m_radio.error = e;
            publishRadio();
            // A queue that was waiting for (auto) radio goes on without it.
            if (!m_prefetched && current() && current()->started)
                prefetchNext();
            return reply(false, e);
        }
        m_radio.sessionId = jstr(r, "sessionId");
        m_radio.description = jget(r, "description");
        m_radio.feedback = jbool(r, "supportsFeedback");
        m_radio.state = "active";
        m_radio.ended = false;
        m_radio.buffer.assign(tracks.begin() + 1, tracks.end());
        play(Json::array({tracks[0]}), 0, 0, {{"type", seedType}, {"id", objectId}}, true);
        if (!m_items.empty()) {
            m_items[0].fromRadio = true;
            m_items[0].radioGen = gen;
        }
        publishRadio();
        radioRequestMore();
        reply(true, Json {{"sessionId", m_radio.sessionId}, {"status", jstr(r, "status")}});
    });
}

// The queue ran out with Roon Radio on: a session seeded from the last track ("auto" trackRadio, RoonRadio
// _configureAutoRadioSession / _startNewSession). Its tracks follow gaplessly, one at a time.
void Player::startAutoRadio()
{
    if (m_cur < 0 || m_cur >= int(m_order.size()))
        return;
    const Item &last = m_items[size_t(m_order[size_t(m_cur)])];
    const uint64_t uid = last.uid;
    const std::string trackId = last.trackId;
    const uint64_t gen = ++m_radio.gen;
    m_radio.state = "starting";
    m_radio.autoSession = true;
    m_radio.seed = {{"type", "track"}, {"objectId", trackId}};
    m_radio.error.clear();
    m_radio.ended = false;
    m_radio.buffer.clear();
    publishRadio();
    radioNew("trackRadio", trackId, false, [this, gen, uid](bool ok, const Json &r, const std::string &err) {
        if (gen != m_radio.gen) {
            if (ok)
                radioOp(jstr(r, "sessionId"), "end", Json::object());
            return;
        }
        if (ok) {
            m_radio.sessionId = jstr(r, "sessionId");
            m_radio.description = jget(r, "description");
            m_radio.feedback = jbool(r, "supportsFeedback");
            m_radio.state = "active";
            for (auto &t : radioTracks(r))
                m_radio.buffer.push_back(std::move(t));
            if (m_radio.buffer.empty())
                m_radio.ended = true;
        } else {
            logInfo("arcd: Roon Radio did not start: {}", err);
            m_radio.state = "off";
            m_radio.autoSession = false;
            m_radio.seed = Json();
            m_radio.error = err;
            m_radio.failedFor = uid;   // not again for this track; the queue ends as usual
        }
        publishRadio();
        radioRequestMore();
        if (!m_prefetched && current() && current()->started)
            prefetchNext();
    });
}

void Player::radioRequestMore()
{
    if (m_radio.state != "active" || m_radio.requesting || m_radio.ended || m_radio.buffer.size() > kRadioRefillAt)
        return;
    const size_t count = std::min(kRadioBatch, kRadioBufferMax - m_radio.buffer.size());
    if (!count)
        return;
    m_radio.requesting = true;
    const uint64_t gen = m_radio.gen;
    m_session.coreCall("/radio/session/" + m_radio.sessionId + "/next",
                       {{"itemCount", count}, {"flushTrackIds", Json::array()}, {"browseSettings", m_library.browseSettings()}},
                       [this, gen, g = m_life.guard()](CoreReply &r) {
        if (!g || gen != m_radio.gen)
            return;
        m_radio.requesting = false;
        if (!r.ok()) {
            // 404: the Core dropped the session (failedSessionExpired, or 120 min idle). Any failure ends this
            // session's supply; what is buffered still plays.
            logInfo("arcd: radio next: {} {}", r.status, r.error);
            m_radio.ended = true;
            if (r.status == 404)
                m_radio.sessionId.clear();
        } else {
            Json v = r.value;
            m_session.core().expandAll(v);
            const Json tracks = radioTracks(v);
            if (tracks.empty())
                m_radio.ended = true;   // "received empty item list; session has ended"
            for (const auto &t : tracks)
                m_radio.buffer.push_back(t);
        }
        publishRadio();
        if (!m_prefetched && current() && current()->started)
            prefetchNext();
        radioRequestMore();
    });
}

// A pick of the session the listener wants in the queue now. It leaves the buffer; the session goes on.
void Player::radioTake(const std::string &trackId, ipc::Reply reply)
{
    const bool held = prefetchedIsRadio() && !dropPrefetched();
    if (held)
        returnRadioPrefetch();
    const auto it = std::find_if(m_radio.buffer.begin(), m_radio.buffer.end(), [&](const Json &t) { return jstr(t, "trackId") == trackId; });
    const bool found = it != m_radio.buffer.end();
    if (found) {
        Item item;
        item.uid = ++m_nextUid;
        item.trackId = trackId;
        item.meta = *it;
        item.fromRadio = true;
        item.radioGen = m_radio.gen;
        m_radio.buffer.erase(it);
        m_items.push_back(std::move(item));
        m_order.push_back(int(m_items.size()) - 1);
        radioOp(m_radio.sessionId, "notifypicked", {{"trackIds", Json::array({trackId})}});
    }
    if (held)
        seek(position());
    else if (current() && current()->started)
        prefetchNext();
    publishQueue();
    publish();
    publishRadio();
    radioRequestMore();
    reply(found, found ? Json::object() : Json("that pick is gone"));
}

void Player::endRadio()
{
    if (m_radio.state == "off" && m_radio.sessionId.empty() && m_radio.buffer.empty())
        return;
    if (!m_radio.sessionId.empty() && m_session.ready())
        radioOp(m_radio.sessionId, "end", Json::object());
    m_radio.sessionId.clear();
    m_radio.state = "off";
    m_radio.autoSession = false;
    m_radio.buffer.clear();
    m_radio.requesting = false;
    m_radio.ended = false;
    m_radio.description = Json();
    m_radio.seed = Json();
    ++m_radio.gen;
    publishRadio();
}

bool Player::radioCanContinue() const
{
    if (m_repeat != "off" || m_cur < 0 || m_cur >= int(m_order.size()) || isStation(m_items[size_t(m_order[size_t(m_cur)])].meta))
        return false;
    if (m_radio.state == "starting")
        return true;
    if (m_radio.state == "active")
        return !m_radio.buffer.empty() || !m_radio.ended;
    if (!m_radio.autoOn || !m_session.ready())
        return false;
    return m_radio.failedFor != m_items[size_t(m_order[size_t(m_cur)])].uid;
}

bool Player::prefetchedIsRadio() const
{
    auto it = m_playing.find(m_prefetched);
    return m_prefetched && it != m_playing.end() && it->second.orderPos == -1;
}

// A radio track decoded ahead that will not play next after all: back to the session's buffer (when that session
// still runs), and out of the item list when nothing refers to it.
void Player::returnRadioPrefetch()
{
    if (!prefetchedIsRadio())
        return;
    const uint64_t uid = m_playing.at(m_prefetched).uid;
    const int idx = itemIndex(uid);
    if (idx < 0 || std::find(m_order.begin(), m_order.end(), idx) != m_order.end())
        return;
    const Item &item = m_items[size_t(idx)];
    if (m_radio.state == "active" && item.radioGen == m_radio.gen)
        m_radio.buffer.push_front(item.meta);
    m_playing.at(m_prefetched).orderPos = -2;   // handled
    if (size_t(idx) + 1 == m_items.size())
        m_items.pop_back();
    publishRadio();
}

bool Player::dropPrefetched()
{
    if (!m_prefetched || !m_decoder->dropQueued(m_prefetched))
        return false;
    returnRadioPrefetch();
    m_playing.erase(m_prefetched);
    m_prefetched = 0;
    m_prefetchedEnd = false;
    return true;
}

// next() past the end of the queue: the radio track decoded ahead, else the session's next one, joins the queue.
int Player::takeRadioIntoQueue()
{
    if (prefetchedIsRadio()) {
        const int idx = itemIndex(m_playing.at(m_prefetched).uid);
        if (idx >= 0) {
            m_order.push_back(idx);
            return int(m_order.size()) - 1;
        }
    }
    if (m_radio.state != "active" || m_radio.buffer.empty())
        return -1;
    Item it;
    it.uid = ++m_nextUid;
    it.meta = m_radio.buffer.front();
    it.trackId = jstr(it.meta, "trackId");
    it.fromRadio = true;
    it.radioGen = m_radio.gen;
    m_radio.buffer.pop_front();
    m_items.push_back(std::move(it));
    m_order.push_back(int(m_items.size()) - 1);
    publishRadio();
    radioRequestMore();
    return int(m_order.size()) - 1;
}

void Player::publishRadio()
{
    // The next picks; the first may already be decoded ahead.
    std::vector<const Json *> metas;
    if (prefetchedIsRadio())
        if (const Item *i = itemByUid(m_playing.at(m_prefetched).uid))
            metas.push_back(&i->meta);
    for (const Json &t : m_radio.buffer)
        if (metas.size() < 2)
            metas.push_back(&t);
    Json upcoming = Json::array();
    for (const Json *m : metas)
        upcoming.push_back(*m);
    Json next;
    if (const Json *meta = metas.empty() ? nullptr : metas.front())
        next = {{"trackId", jstr(*meta, "trackId")}, {"title", jstr(*meta, "title")}, {"artist", artistsOf(*meta)},
                {"album", jstr(jget(*meta, "album"), "title")}, {"imageUri", jget(jget(*meta, "album"), "imageUri")},
                {"lengthSeconds", jget(*meta, "lengthSeconds")}};
    m_props.set("radio", {{"autoRadio", m_radio.autoOn},
                          {"limitToLibrary", m_radio.limitToLibrary},
                          {"filterExplicitContent", m_radio.filterExplicit},
                          {"state", m_radio.state},
                          {"auto", m_radio.autoSession},
                          {"sessionId", m_radio.sessionId.empty() ? Json() : Json(m_radio.sessionId)},
                          {"seed", m_radio.seed},
                          {"description", m_radio.description},
                          {"buffered", m_radio.buffer.size()},
                          {"next", next},
                          {"upcoming", upcoming},
                          {"requesting", m_radio.requesting || m_radio.state == "starting"},
                          {"supportsFeedback", m_radio.feedback},
                          {"error", m_radio.error.empty() ? Json() : Json(m_radio.error)}});
}

bool losslessCodec(const std::string &codec)
{
    for (const char *c : {"flac", "alac", "pcm", "wav", "wavpack", "ape", "tta", "dsd"})
        if (codec.find(c) != std::string::npos)
            return true;
    return false;
}

} // namespace arc::player
