// LiveSource2: Year On Record, Roon's yearly recap (Core 2.76 build 1736 and later). The Core computes the document, YearOnRecord2
// turns it into pages; this file asks for it and does what Roon's own page can do with it: save the top tracks as a playlist,
// play them, add the "Start <year> with" album to Listen Later (BrokerYearInSoundCore, YearInSoundActions of the client).
#include "LiveBookmarks2.h"
#include "LiveRows2.h"
#include "LiveSource2.h"
#include "RowExtras2.h"
#include "YearOnRecord2.h"

#include "roon2/intern/Args.h"
#include "roon2/intern/Calls.h"
#include "roon2/intern/ProfileData.h"
#include "roon2/intern/Session.h"
#include "roon2/intern/Wire.h"

#include "base/Json.h"
#include "base/Log.h"
#include "base/Strings.h"

#include <algorithm>
#include <format>
#include <set>

#include <unistd.h>

namespace loom::daemon2 {

using namespace loom::intern2;
using live::g_librarySupportsListenLater;
using loom::base::jget;
using loom::base::jint;
using loom::base::Json;
using loom::base::jstr;

namespace {
Json message(const char *status, const std::string &title, const std::string &text)
{
    return Json{{"status", status}, {"title", title}, {"text", text}, {"canRetry", std::string(status) == "error"}};
}
const Value &mapValue(const ValueMap &m, const std::string &key)
{
    static const Value none;
    const auto it = m.find(key);
    return it == m.end() ? none : it->second;
}
Json failedPage()
{
    return message("error", "Your Year On Record couldn’t be shown", "Try again. If it keeps happening, close Year On Record and open it again.");
}
} // namespace

bool LiveSource2::handleYearOnRecordCommand(const std::string &command, const Json &args)
{
    if (command == "yearOnRecordClose") {
        closeYearOnRecord();
        return true;
    }
    if (command != "yearOnRecordOpen" && command != "yearOnRecordSavePlaylist" && command != "yearOnRecordPlay"
        && command != "yearOnRecordListenLater" && command != "yearOnRecordSoundtrack")
        return false;
    if (!m_session || m_session->state() != Session::State::Ready)
        return true;
    if (command == "yearOnRecordOpen") {
        m_yorOpen = true;
        m_yorRecap = Json();
        m_roon.setYearOnRecord(Json{{"status", "loading"}});
        loadYearOnRecord();
        return true;
    }
    if (!m_yorOpen || !m_yorRecap.is_object())
        return true;
    if (command == "yearOnRecordSoundtrack") {
        yearOnRecordSoundtrack(args);
        return true;
    }
    const uint64_t seq = m_yorSeq;
    const auto alive = m_life.guard();
    auto busy = [this](const char *field) { return jstr(jget(m_roon.yearOnRecord(), field), "state") == "busy"; };
    if (command == "yearOnRecordSavePlaylist") {
        const std::string name = yor::playlistName(yor::year(m_yorRecap));
        const std::string state = jstr(jget(m_roon.yearOnRecord(), "playlist"), "state");
        if (state == "busy" || state == "saved")
            return true;
        auto set = [this, name](const char *s, const std::string &text) {
            setYearOnRecordField("playlist", Json{{"state", s}, {"text", text}, {"name", name}});
        };
        set("busy", "Saving…");
        const size_t wanted = yor::playlistTrackIds(m_yorRecap).size();
        yearOnRecordTracks([this, alive, seq, set, name, wanted](std::vector<uint64_t>, std::vector<uint64_t> ids, const std::string &error) {
            if (!alive || seq != m_yorSeq)
                return;
            if (ids.empty()) {
                loom::base::logWarning("loom: Year On Record: no playlist, the tracks weren't found ({})", error);
                set("failed", "Save failed");
                return;
            }
            const Call c = calls::playlistCreate(profileObjectOid(), name, ids);
            m_session->call(m_session->serviceOid("Playlists"), c.service, c.method, c.types, c.args,
                            [this, alive, seq, set, wanted, sent = ids.size()](const CallResult &r) {
                if (!alive || seq != m_yorSeq)
                    return;
                if (!r.success) {
                    // Never overwritten: the playlist of that name is the one saved before.
                    if (r.status == "Duplicate")
                        set("saved", "Already saved");
                    else
                        set("failed", "Save failed");
                    return;
                }
                const Value v = m_session->graph().decodeReturnValue(r.payload);
                const RoonObject *pl = v.isRef() ? m_session->graph().object(v.refOid()) : nullptr;
                const size_t saved = pl && pl->loaded && pl->field("ItemCount").isValid() ? size_t(std::max(0, pl->field("ItemCount").toInt())) : sent;
                if (!saved && pl) {   // an empty playlist is no help to anyone: Roon's client deletes the one it just made
                    const Call del = calls::playlistDelete(pl->oid);
                    m_session->call(m_session->serviceOid("Playlists"), del.service, del.method, del.types, del.args, [](const CallResult &) {});
                    set("failed", "Save failed");
                    return;
                }
                set("saved", saved < wanted ? std::format("Saved {} of {}", saved, wanted) : std::string("Saved"));
            }, 30000);
        });
    } else if (command == "yearOnRecordPlay") {
        if (busy("play"))
            return true;
        setYearOnRecordField("play", Json{{"state", "busy"}, {"text", ""}});
        yearOnRecordTracks([this, alive, seq](std::vector<uint64_t> oids, std::vector<uint64_t>, const std::string &) {
            if (!alive || seq != m_yorSeq)
                return;
            setYearOnRecordField("play", Json{{"state", oids.empty() ? "failed" : ""}, {"text", oids.empty() ? "Roon couldn’t find these tracks." : ""}});
            if (!oids.empty())
                play("PlayTracks", {"IEnumerable<TrackBase>"}, Args().refCollection(oids).data(), "now", "your top tracks");
        });
    } else {
        const std::string state = jstr(jget(m_roon.yearOnRecord(), "listenLater"), "state");
        if (state == "busy" || state == "added")
            return true;
        auto set = [this](const char *s, const char *text) { setYearOnRecordField("listenLater", Json{{"state", s}, {"text", text}}); };
        set("busy", "Adding…");
        yearOnRecordAlbum([this, alive, seq, set](const RoonObject *album, const std::string &) {
            if (!alive || seq != m_yorSeq)
                return;
            if (!album) {
                set("failed", "Could not add. Try again");
                return;
            }
            m_session->call(m_session->serviceOid("Library"), "Library", "SetListenLaterState",
                            {"Sooid", "AlbumBase", "ListenLaterState", "ResultCallback"},
                            Args().sooid(m_session->profileId()).ref(album->oid).enumValue(1).data(), [this, alive, seq, set](const CallResult &r) {
                if (alive && seq == m_yorSeq)
                    r.success ? set("added", "Added to Listen Later") : set("failed", "Could not add. Try again");
            }, 15000);
        });
    }
    return true;
}

void LiveSource2::closeYearOnRecord()
{
    ++m_yorSeq;
    m_yorRetry.stop();
    m_yorSound.reset();
    m_yorFlushConn.disconnect();
    if (!std::exchange(m_yorOpen, false))
        return;
    if (m_yorVolumeSave.isActive()) {
        m_yorVolumeSave.stop();
        m_yorVolume->save(m_state.settingsFile());
    }
    m_roon.setYearOnRecordSound(Json::object());
    m_yorRecap = Json();
    m_roon.setYearOnRecord(Json::object());
}

// ---- the music (Soundtrack2) ----

std::vector<uint64_t> LiveSource2::zonesPlayingHere() const
{
    std::vector<uint64_t> out;
    if (!m_session || m_session->state() != Session::State::Ready)
        return out;
    const ObjectGraph &g = m_session->graph();
    const RoonObject *tr = g.first("Transport");
    char host[256] = {};
    ::gethostname(host, sizeof host - 1);
    const std::string here = loom::base::toLowerAscii(std::string(host));
    for (const RoonObject *srv : g.resolveItems(g.object(tr ? tr->ref("RaatServers") : 0))) {
        if (here.empty() || loom::base::toLowerAscii(srv->str("MachineName")) != here)
            continue;
        for (const RoonObject *d : g.resolveItems(g.object(srv->ref("Devices")))) {
            const RoonObject *ep = d->field("IsSystemOutput").toBool() ? g.object(d->ref("Endpoint")) : nullptr;
            const RoonObject *z = ep ? g.object(ep->ref("Zone")) : nullptr;
            if (z && z->field("State").isValid() && z->field("State").toInt() == 0 && std::ranges::find(out, z->oid) == out.end())
                out.push_back(z->oid);
        }
    }
    return out;
}

void LiveSource2::publishYearOnRecordSound()
{
    const std::string state = m_yorSound ? m_yorSound->state() : std::string();
    m_roon.setYearOnRecordSound(state.empty() ? Json::object()
                                              : Json{{"state", state}, {"volume", m_yorVolume->slider}, {"muted", m_yorVolume->slider <= 0}});
}

void LiveSource2::yearOnRecordSoundtrack(const Json &args)
{
    const std::string action = jstr(args, "action");
    if (action == "start" && !m_yorSound) {
        const uint64_t library = m_session->serviceOid("Library");
        const RoonObject *lib = m_session->graph().object(library);
        if (!lib || !lib->field("SupportsTrackAudio").toBool())
            return;
        if (!m_yorVolume)
            m_yorVolume.emplace().load(m_state.settingsFile());
        const auto alive = m_life.guard();
        auto ready = [this, alive] { return alive && m_session && m_session->state() == Session::State::Ready; };
        auto statusOf = [](const CallResult &r) { return r.success ? std::string() : r.status.empty() ? std::string("failed") : r.status; };
        Soundtrack::Source source;
        source.open = [this, ready, library, statusOf](int64_t from, std::function<void(const std::string &, const SoundClip &)> cb) {
            if (!ready())
                return cb("no session", {});
            m_session->call(library, "Library", "OpenYearInSoundSoundtrack", {"Profile", "long", "ResultCallback<TrackAudio>"},
                            Args().ref(profileObjectOid()).int64(uint64_t(from)).data(), [this, ready, statusOf, cb](const CallResult &r) {
                SoundClip c;
                if (!r.success || !ready())
                    return cb(r.success ? "no session" : statusOf(r), c);
                const ValueMap m = m_session->graph().decodeReturnValue(r.payload).toMap();
                auto ms = [&m](const char *k) { const Value v = mapValue(m, k); return v.isValid() ? std::optional<int>(v.toInt()) : std::nullopt; };
                c.handle = mapValue(m, "Handle").toString();
                c.rate = mapValue(m, "SampleRate").toInt();
                c.channels = mapValue(m, "Channels").toInt();
                c.frames = mapValue(m, "Frames").toLongLong();
                c.noiseStartMs = ms("NoiseStartMs");
                c.noiseEndMs = ms("NoiseEndMs");
                cb(c.handle.empty() ? "no handle" : "", c);
            }, 30000);
        };
        source.read = [this, ready, library, statusOf](const std::string &handle, int frames, int64_t heard,
                                                       std::function<void(const std::string &, const Bytes &)> cb) {
            if (!ready())
                return cb("no session", {});
            m_session->call(library, "Library", "ReadTrackAudio", {"string", "int", "long", "ResultCallback<byte[]>"},
                            Args().str(handle).integer(frames).int64(uint64_t(heard)).data(), [statusOf, cb](const CallResult &r) {
                if (!r.success)
                    return cb(statusOf(r), {});
                BinaryReader br(r.payload);   // the byte array itself
                cb("", br.byteArray().value_or(Bytes()));
            }, 30000);
        };
        source.close = [this, ready, library](const std::string &handle, int64_t heard) {
            if (ready())
                m_session->callNoReply(library, "Library", "CloseTrackAudio", {"string", "long"},
                                       Args().str(handle).int64(uint64_t(heard)).data());
        };
        m_yorSound = std::make_unique<Soundtrack>(std::move(source), [](int rate, int channels, int readFrames) {
            return SoundOutput::pipeWire(rate, channels, readFrames);
        }, m_yorVolume->slider);
        m_yorSound->onChanged = [this] { publishYearOnRecordSound(); };
        m_yorSound->onTakesOutput = [this] {
            for (uint64_t zone : zonesPlayingHere())
                m_session->callNoReply(zone, "Zone", "Pause", {}, {});
        };
        m_yorZoneHere = !zonesPlayingHere().empty();
        m_yorFlushConn = m_session->graph().flushed.scoped([this] {
            const bool here = !zonesPlayingHere().empty();
            if (here && !std::exchange(m_yorZoneHere, here) && m_yorSound)
                m_yorSound->roonStartedHere();
            m_yorZoneHere = here;
        });
        m_yorSound->start();
        return;
    }
    if (!m_yorSound)
        return;
    if (action == "pause")
        m_yorSound->pause();
    else if (action == "resume")
        m_yorSound->resume();
    if (jget(args, "sharing").is_boolean())
        m_yorSound->setSharing(jget(args, "sharing").get<bool>());
    const Json volume = jget(args, "volume"), muted = jget(args, "muted");
    if (volume.is_number())
        m_yorVolume->set(volume.get<double>());
    else if (muted.is_boolean())
        m_yorVolume->setMuted(muted.get<bool>());
    else
        return;
    m_yorSound->setVolume(m_yorVolume->slider);
    publishYearOnRecordSound();
    m_yorVolumeSave.setSingleShot(true);
    m_yorVolumeSave.setCallback([this] { m_yorVolume->save(m_state.settingsFile()); });
    m_yorVolumeSave.start(500);
}

void LiveSource2::setYearOnRecordField(const char *field, Json value)
{
    Json p = m_roon.yearOnRecord();
    if (jstr(p, "status") != "ok")
        return;
    p[field] = std::move(value);
    m_roon.setYearOnRecord(p);
}

void LiveSource2::loadYearOnRecord()
{
    const uint64_t seq = ++m_yorSeq;
    m_yorRetry.stop();
    const auto alive = m_life.guard();
    m_session->call(m_session->serviceOid("Library"), "Library", "GetYearInSoundRecap", {"Profile", "ResultCallback<YearInSoundRecap>"},
                    Args().ref(profileObjectOid()).data(), [this, alive, seq](const CallResult &r) {
        if (!alive || !m_yorOpen || seq != m_yorSeq)
            return;
        const ValueMap m = r.success ? m_session->graph().decodeReturnValue(r.payload).toMap() : ValueMap();
        const std::string status = mapValue(m, "Status").toString();
        const std::time_t now = std::time(nullptr);
        std::tm local{};
        localtime_r(&now, &local);
        const int thisYear = local.tm_year + 1900 - (local.tm_mon == 0 ? 1 : 0);   // January still shows the past year
        if (status == "ok") {
            bool parsed = false;
            m_yorRecap = loom::base::parseJson(mapValue(m, "Recap").toString(), &parsed);
            const Json pages = parsed ? yor::pages(m_yorRecap) : Json::array();
            if (pages.empty()) {
                loom::base::logWarning("loom: the Year On Record document can't be shown (version {})", jint(m_yorRecap, "recapVersion"));
                m_yorRecap = Json();
                m_roon.setYearOnRecord(failedPage());
                return;
            }
            const int year = yor::year(m_yorRecap);
            if (!yor::enoughListening(m_yorRecap)) {
                m_yorRecap = Json();
                m_roon.setYearOnRecord(message("none", "Not enough listening for a Year On Record",
                                               std::format("This profile has too little listening from {} to make one.", year)));
                return;
            }
            m_roon.setYearOnRecord(Json{{"status", "ok"}, {"year", year}, {"pages", pages},
                                        {"playlist", Json{{"state", ""}, {"text", "Save as a playlist"}, {"name", yor::playlistName(year)}}},
                                        {"play", Json{{"state", ""}, {"text", ""}}},
                                        {"listenLater", Json{{"state", ""}, {"text", "Add to Listen Later"}}}});
            readYearOnRecordDone();
        } else if (status == "pending") {
            const bool again = jstr(m_roon.yearOnRecord(), "status") == "pending";
            m_roon.setYearOnRecord(message("pending", "It’s almost time for your Year On Record…",
                                           again ? "Big year. This can take a few minutes. Feel free to keep listening."
                                                 : "Your server is still analyzing your year."));
            const int wait = mapValue(m, "RetryAfterSeconds").toInt();
            m_yorRetry.setSingleShot(true);
            m_yorRetry.setCallback([this] {
                if (m_yorOpen && m_session && m_session->state() == Session::State::Ready)
                    loadYearOnRecord();
            });
            m_yorRetry.start(std::clamp(wait, 5, 3600) * 1000);
        } else if (status == "none") {
            m_roon.setYearOnRecord(message("none", "No listening to look back on",
                                           std::format("This profile has no listening from {}.", thisYear)));
        } else {
            loom::base::logWarning("loom: Library.GetYearInSoundRecap: {} {}", r.success ? status : r.status, mapValue(m, "ErrorCode").toString());
            m_roon.setYearOnRecord(mapValue(m, "ErrorCode").toString() == "compute_failed"
                                       ? message("error", "Your Year On Record hit a snag", "Your server couldn’t finish your Year On Record. Try again later.")
                                       : failedPage());
        }
    }, 60000);
}

// What an earlier visit already did: the playlist of that name exists, the album is in Listen Later.
void LiveSource2::readYearOnRecordDone()
{
    const uint64_t seq = m_yorSeq;
    const auto alive = m_life.guard();
    const std::string name = yor::playlistName(yor::year(m_yorRecap));
    const uint64_t profile = profileObjectOid();
    for (const RoonObject *pl : m_session->graph().byType("Playlist"))
        if (pl->loaded && pl->str("Name") == name && pl->ref("Profile") == profile) {
            setYearOnRecordField("playlist", Json{{"state", "saved"}, {"text", "Already saved"}, {"name", name}});
            break;
        }
    if (!yor::nextAlbumId(m_yorRecap).empty() && g_librarySupportsListenLater)
        yearOnRecordAlbum([this, alive, seq](const RoonObject *album, const std::string &) {
            if (alive && seq == m_yorSeq && album && profileFlag(album->field("IsListenLater"), m_session->profileId()))
                setYearOnRecordField("listenLater", Json{{"state", "added"}, {"text", "Added to Listen Later"}});
        });
}

// Library::GetTrackLites(IEnumerable<Sooid>): the recap names tracks by their library or content id.
void LiveSource2::yearOnRecordTracks(std::function<void(std::vector<uint64_t>, std::vector<uint64_t>, const std::string &)> cb)
{
    std::vector<Bytes> ids;
    for (const std::string &s : yor::playlistTrackIds(m_yorRecap))
        if (const auto id = sooidFromText(s))
            ids.push_back(*id);
    if (ids.empty()) {
        cb({}, {}, "no ids");
        return;
    }
    BinaryWriter list;
    list.integer(int64_t(ids.size()));
    for (const Bytes &id : ids)
        list.sooid(id);
    const auto alive = m_life.guard();
    const Bytes args = BinaryWriter().integer(int64_t(list.size())).raw(list.data()).data();
    m_session->call(m_session->serviceOid("Library"), "Library", "GetTrackLites", {"IEnumerable<Sooid>", "ResultCallback<IList<TrackLite>>"}, args,
                    [this, alive, cb](const CallResult &r) {
        if (!alive)
            return;
        std::vector<uint64_t> oids, trackIds;
        if (r.success)
            for (const Value &v : m_session->graph().decodeListReturn(r.payload)) {
                const RoonObject *t = v.isRef() ? m_session->graph().object(v.refOid()) : nullptr;
                const uint64_t id = t ? t->field("TrackId").toULongLong() : 0;
                if (!id || std::ranges::find(trackIds, id) != trackIds.end())
                    continue;
                oids.push_back(t->oid);
                trackIds.push_back(id);
            }
        cb(std::move(oids), std::move(trackIds), r.status);
    }, 30000);
}

// Library::GetAlbumLite(PersistentAlbumId{LibraryAlbumId}).
void LiveSource2::yearOnRecordAlbum(std::function<void(const RoonObject *, const std::string &)> cb)
{
    const auto id = sooidFromText(yor::nextAlbumId(m_yorRecap));
    if (!id) {
        cb(nullptr, "no id");
        return;
    }
    const auto alive = m_life.guard();
    const Bytes arg = persistentStructArg(m_session->remoting(), Json{{"type", 2}, {"libraryId", loom::base::toHex(*id)}});
    m_session->call(m_session->serviceOid("Library"), "Library", "GetAlbumLite", {"PersistentAlbumId", "ResultCallback<AlbumLite>"}, arg,
                    [this, alive, cb](const CallResult &r) {
        if (!alive)
            return;
        const Value v = r.success ? m_session->graph().decodeReturnValue(r.payload) : Value();
        cb(v.isRef() ? m_session->graph().object(v.refOid()) : nullptr, r.status);
    }, 15000);
}

} // namespace loom::daemon2
