// LiveSource2: what the Core gained up to 2.76 and Roon's client shows for it (docs/ipc-protocol.md "Newer Core features"):
// Continue Listening, copying an album's edits to another version, a track's play count, the lists behind "Clean up library"
// as a spreadsheet, and the first page of a document as its preview. Each needs a flag the Core sends; without it nothing is
// asked and nothing is offered (prop coreFeatures).
#include "DocumentPreview2.h"
#include "FeatureTexts2.h"
#include "LiveRows2.h"
#include "LiveSource2.h"
#include "RowExtras2.h"

#include "roon2/intern/Args.h"
#include "roon2/intern/GapCalls.h"
#include "roon2/intern/ProfileData.h"
#include "roon2/intern/Session.h"
#include "roon2/intern/Wire.h"

#include "daemon2/Ipc.h"

#include "base/Json.h"
#include "base/Strings.h"
#include "base/System.h"

#include <algorithm>
#include <filesystem>
#include <format>
#include <set>
#include <string>

namespace loom::daemon2 {

using namespace loom::intern2;
using namespace loom::daemon2::live;
using loom::base::jbool;
using loom::base::jget;
using loom::base::jhas;
using loom::base::jint;
using loom::base::Json;
using loom::base::jstr;
using loom::base::juint64;

namespace {

constexpr size_t kPortraits = 3;
constexpr size_t kPortraitTracks = 50;   // how many of the session's tracks the client looks through for its faces

struct Person {
    uint64_t id = 0;
    std::string name;
    std::string image;
    bool nameOnly = false;
};

Person personOf(const ObjectGraph &g, const RoonObject &p)
{
    std::string image = imageKeyOf(g, p, "Avatar");
    if (image.empty())
        image = imageKeyOf(g, p, "Photo");
    return {p.field("PerformerId").toULongLong(), performerName(p), image,
            p.field("IsNameOnly").toBool() || p.field("IsVariousArtists").toBool() || performerName(p).empty()};
}

Json portraitRows(const std::vector<Person> &people)
{
    Json out = Json::array();
    for (const Person &p : people)
        out.push_back(Json{{"name", p.name}, {"image", p.image}});
    return out;
}

} // namespace

// ---- what the Core can do ------------------------------------------------------------------------------------------------

// Called with every change of the Library object (publishCorePrefs) and of the Core's settings.
void LiveSource2::publishFeatures()
{
    const bool ready = m_session && m_session->state() == Session::State::Ready;
    const ObjectGraph *g = ready ? &m_session->graph() : nullptr;
    const RoonObject *lib = g ? g->object(m_session->serviceOid("Library")) : nullptr;
    const RoonObject *broker = g ? g->object(m_session->serviceOid("Broker")) : nullptr;
    const RoonObject *settings = broker ? g->object(broker->ref("Settings")) : nullptr;
    const auto has = [](const RoonObject *o, const char *flag) { return o && o->field(flag).toBool(); };
    const bool offered = has(settings, "ContinueListeningSupported");
    const bool on = offered && has(settings, "ContinueListeningEnabled");
    m_roon.props().set("coreFeatures", Json{{"continueListening", offered},
                                            {"copyAlbumEdits", has(lib, "SupportsCopyAlbumEdits")},
                                            {"displayDiscMetadata", has(lib, "SupportsDisplayDiscMetadata")},
                                            {"maintenanceExport", has(lib, "SupportsMaintenanceExport")},
                                            {"auxFilePreview", has(lib, "SupportsSetAuxFilePreview")},
                                            {"profilePlayCount", has(lib, "SupportsSetProfilePlayCount")}});
    if (!ready)
        dropContinueListening();
    if (offered != m_continueOffered || on != m_continueOn) {
        m_continueOffered = offered;
        m_continueOn = on;
        if (!on)
            dropContinueListening();
        publishContinueListening();
        if (on)
            m_continueTimer.start();
    } else if (!m_roon.props().contains("continueListening")) {
        publishContinueListening();
    }
}

// ---- Continue Listening --------------------------------------------------------------------------------------------------

void LiveSource2::publishContinueListening()
{
    m_roon.props().set("continueListening", Json{{"supported", m_continueOffered}, {"enabled", m_continueOn}, {"session", m_continueShown}});
}

void LiveSource2::dropContinueListening()
{
    ++m_continueSeq;   // answers under way are for a tile nobody will see
    m_continueTimer.stop();
    m_continueShown = Json();
    if (m_session)
        for (uint64_t o : m_continueHeld)
            m_session->release(o);
    m_continueHeld.clear();
}

void LiveSource2::watchContinueListening()
{
    m_sessionConns.push_back(m_session->graph().eventReceived.scoped([this](uint64_t, const std::string &name, const Bytes &) {
        if (name.ends_with("::ContinueListeningChanged") && m_continueOn)
            m_continueTimer.start();
    }));
}

// The Core answers for a profile and the zone that asks: a session of that same zone is only offered when the zone is done.
void LiveSource2::askContinueListening()
{
    if (!m_continueOn || !m_session || m_session->state() != Session::State::Ready)
        return;
    const auto alive = m_life.guard();
    const int seq = ++m_continueSeq;
    m_continueZone = m_roon.currentZoneId();
    const Call c = calls::getContinueListening(m_session->profileId(), m_continueZone);
    m_session->call(m_session->serviceOid("Transport"), c.service, c.method, c.types, c.args, [this, alive, seq](const CallResult &r) {
        if (!alive || seq != m_continueSeq)
            return;
        const Json session = r.success ? Json::parse(BinaryReader(r.payload).string().value_or(std::string()), nullptr, false) : Json();
        if (!session.is_object() || session.empty()) {
            if (!m_continueShown.is_null()) {
                m_continueShown = Json();
                publishContinueListening();
            }
            return;
        }
        showContinueListening(seq, session);
    }, 15000);
}

// The tile shows once its pictures are known, as in Roon's client: the artists the session names, found among the performers
// of its tracks; without one, the cover it started from.
void LiveSource2::showContinueListening(int seq, const Json &session)
{
    const auto alive = m_life.guard();
    const Json line = features::continueLine(session);
    const std::string zoneId = jstr(session, "zoneId");
    const Json shown{{"zoneId", zoneId}, {"zoneName", jstr(session, "zoneName")}, {"arc", zoneId.starts_with("arc:")},
                     {"startedAt", jstr(session, "startedAt")}, {"state", jstr(session, "state")}, {"kind", jstr(session, "kind")},
                     {"radio", features::continueIsRadio(session)}, {"title", jstr(session, "title")}, {"line", line},
                     {"text", features::plainLine(line)}, {"countText", features::continueCount(session)},
                     {"progress", features::continueProgress(session)}};
    const auto wanted = [this, alive, seq] { return alive && seq == m_continueSeq && m_session; };
    const auto show = [this, shown](const Json &portraits, const std::string &image) {
        m_continueShown = shown;
        m_continueShown["portraits"] = portraits;
        m_continueShown["image"] = image;
        publishContinueListening();
    };
    // One call that answers with an object or a list of them; they stay until the next session.
    const auto fetch = [this, wanted](const Call &c, bool list, std::function<void(std::vector<uint64_t>)> then) {
        m_session->call(m_session->serviceOid("Library"), c.service, c.method, c.types, c.args, [this, wanted, list, then](const CallResult &r) {
            if (!wanted())
                return;
            std::vector<uint64_t> oids;
            if (r.success) {
                const ObjectGraph &g = m_session->graph();
                for (const Value &v : list ? g.decodeListReturn(r.payload) : ValueList{g.decodeReturnValue(r.payload)})
                    oids.push_back(v.isRef() ? v.refOid() : 0);
            }
            for (uint64_t o : oids)
                if (o) {
                    m_session->retain(o);
                    m_continueHeld.push_back(o);
                }
            then(std::move(oids));
        }, 15000);
    };

    std::vector<uint64_t> trackIds;
    for (const Json &t : asArray(jget(session, "trackIds"))) {
        if (trackIds.size() == kPortraitTracks)
            break;
        if (const auto id = features::tinyId(jstr(t)))
            trackIds.push_back(*id);
    }
    std::vector<std::string> names;     // the ring's artists, in order
    std::vector<uint64_t> artistIds;    // theirs, when the Core sent the first ones' ids
    bool allIds = true;
    const bool named = jget(session, "artists").is_array();
    for (const Json &a : asArray(jget(session, "artists"))) {
        const std::string name = jstr(a, "name");
        if (name.empty())
            continue;
        if (names.size() < kPortraits) {
            const auto id = features::tinyId(jstr(a, "artistId"));
            allIds = allIds && id;
            artistIds.push_back(id.value_or(0));
        }
        names.push_back(name);
    }
    const Json seed = asObject(jget(session, "radioSeed"));
    const std::string seedType = jstr(seed, "type");
    const uint64_t seedId = features::tinyId(jstr(seed, "objectId")).value_or(0);

    const std::vector<uint64_t> held = std::exchange(m_continueHeld, {});
    for (uint64_t o : held)
        m_session->release(o);

    const auto coverOf = [this](const std::vector<uint64_t> &tracks) {
        const ObjectGraph &g = m_session->graph();
        for (uint64_t o : tracks)
            if (const RoonObject *t = g.object(o))
                if (const RoonObject *al = g.object(t->ref("Album")))
                    if (const std::string key = imageKeyOf(g, *al); !key.empty())
                        return key;
        return std::string();
    };
    // No faces: the album or track the radio started from, else the first cover of what plays.
    const auto withoutFaces = [this, fetch, show, coverOf, seedType, seedId](std::vector<uint64_t> tracks) {
        const bool album = seedType == "albumRadio";
        if (!seedId || (!album && seedType != "trackRadio")) {
            show(Json::array(), coverOf(tracks));
            return;
        }
        fetch(album ? calls::getAlbumLiteById(seedId) : calls::getTrackLitesById({seedId}), !album,
              [this, show, coverOf, album, tracks](std::vector<uint64_t> got) {
            const ObjectGraph &g = m_session->graph();
            const RoonObject *al = album && !got.empty() ? g.object(got.front()) : nullptr;
            std::string key = album ? (al ? imageKeyOf(g, *al) : std::string()) : coverOf(got);
            show(Json::array(), key.empty() ? coverOf(tracks) : key);
        });
    };
    fetch(calls::getTrackLitesById(trackIds), true, [this, wanted, fetch, show, coverOf, withoutFaces, names, named, artistIds, allIds, seedType,
                                               seedId](std::vector<uint64_t> tracks) {
        const auto match = [this, wanted, show, coverOf, withoutFaces, names, named, seedType, seedId, tracks] {
            // The album artists of each track, then its main performers; the objects arrive with the answer or just after it.
            untilComplete([this, wanted, show, coverOf, withoutFaces, names, named, seedType, seedId, tracks] {
                if (!wanted())
                    return true;
                const ObjectGraph &g = m_session->graph();
                std::vector<Person> ring, all, first;   // first: one artist for each track
                bool nameOnlyHit = false;
                for (uint64_t o : tracks) {
                    const RoonObject *t = g.object(o);
                    if (!t)
                        continue;
                    const RoonObject *al = g.object(t->ref("Album"));
                    if (!t->loaded || (t->ref("Album") && !(al && al->loaded)))
                        return false;
                    std::vector<Person> album, own;
                    for (const RoonObject *p : g.resolveItems(al ? g.object(al->ref("MainPerformers")) : nullptr)) {
                        if (!p->loaded)
                            return false;
                        album.push_back(personOf(g, *p));
                    }
                    if (const RoonObject *credits = g.object(t->ref("Credits")))
                        for (const Value &credit : credits->items) {
                            if (credit.get("Type").toInt() != 3)   // CreditType.MainPerformer
                                continue;
                            const RoonObject *p = g.object(credit.get("Performer").refOid());
                            if (!p || !p->loaded)
                                return false;
                            own.push_back(personOf(g, *p));
                        }
                    for (const std::vector<Person> *some : {&album, &own})
                        for (const Person &p : *some)
                            if (!p.nameOnly)
                                all.push_back(p);
                            else if (std::ranges::find(names, p.name) != names.end())
                                nameOnlyHit = true;
                    const size_t before = ring.size();
                    for (const Person &p : album)
                        if (!p.nameOnly)
                            ring.push_back(p);
                    if (ring.size() == before && !own.empty() && !own.front().nameOnly)
                        ring.push_back(own.front());
                    if (!album.empty() && !album.front().nameOnly)
                        first.push_back(album.front());
                    else if (!own.empty() && !own.front().nameOnly)
                        first.push_back(own.front());
                }
                const auto distinct = [](const std::vector<Person> &in) {
                    std::vector<Person> out;
                    for (const Person &p : in)
                        if (std::ranges::none_of(out, [&](const Person &q) { return q.id == p.id; }))
                            out.push_back(p);
                    return out;
                };
                std::vector<Person> faces;
                if (named) {
                    std::vector<Person> pool;
                    if (seedType == "playArtist")
                        std::ranges::copy_if(all, std::back_inserter(pool), [&](const Person &p) { return p.id == seedId; });
                    pool.insert(pool.end(), ring.begin(), ring.end());
                    pool.insert(pool.end(), all.begin(), all.end());
                    pool = distinct(pool);
                    for (const std::string &name : names) {
                        if (faces.size() == kPortraits)
                            break;
                        const auto it = std::ranges::find(pool, name, &Person::name);
                        if (it == pool.end())
                            continue;
                        faces.push_back(*it);
                        pool.erase(it);
                    }
                }
                if (!named || (faces.empty() && nameOnlyHit)) {
                    faces = distinct(first);
                    if (faces.size() > kPortraits)
                        faces.resize(kPortraits);
                }
                if (faces.empty())
                    withoutFaces(tracks);
                else
                    show(portraitRows(faces), coverOf(tracks));
                return true;
            });
        };
        if (artistIds.empty() || !allIds) {
            match();
            return;
        }
        fetch(calls::getPerformerLitesById(artistIds), true, [this, wanted, show, coverOf, match, tracks](std::vector<uint64_t> people) {
            if (people.empty() || std::ranges::find(people, uint64_t(0)) != people.end()) {
                match();
                return;
            }
            untilComplete([this, wanted, show, coverOf, tracks, people] {
                if (!wanted())
                    return true;
                const ObjectGraph &g = m_session->graph();
                std::vector<Person> faces;
                for (uint64_t o : people) {
                    const RoonObject *p = g.object(o);
                    if (!p || !p->loaded)
                        return false;
                    faces.push_back(personOf(g, *p));
                }
                show(portraitRows(faces), coverOf(tracks));
                return true;
            });
        });
    });
}

// ---- document previews ---------------------------------------------------------------------------------------------------

// The Core keeps one picture of a document's first page, made by whoever opens it first (Roon's viewer does, when it draws
// the page). The page is drawn with poppler's pdftoppm; without that program nothing is stored, and an existing picture shows
// all the same.
void LiveSource2::storeDocumentPreview(uint64_t oid)
{
    const ObjectGraph &g = m_session->graph();
    const RoonObject *lib = g.object(m_session->serviceOid("Library"));
    const RoonObject *file = g.object(oid);
    if (!lib || !lib->field("SupportsSetAuxFilePreview").toBool() || !file || !file->typeName.ends_with(".AuxFile")
        || file->str("Type") != "document" || !imageOfRef(g, file->field("PreviewImage")).empty())
        return;
    const uint64_t id = file->field("AuxFileId").toULongLong();
    const std::string pdftoppm = loom::base::findExecutable("pdftoppm");
    if (pdftoppm.empty() || !m_previewsAsked.insert(id).second)
        return;
    const std::string own = file->str("Url");
    const std::string url = own.empty() ? std::format("{}/auxfile/{}", m_roon.artBase(), id) : own;
    m_session->retain(oid);
    const auto alive = m_life.guard();
    const Session *asked = m_session.get();
    firstPageJpeg(m_loop, pdftoppm, url, [this, alive, asked, oid](const std::string &jpeg) {
        if (!alive || m_session.get() != asked)
            return;
        if (jpeg.empty()) {
            m_session->release(oid);
            return;
        }
        const Call c = calls::setAuxFilePreview(oid, jpeg);
        m_session->call(m_session->serviceOid("Library"), c.service, c.method, c.types, c.args, [this, alive, oid](const CallResult &r) {
            if (!alive)
                return;
            m_session->release(oid);
            if (r.success)   // the Core sends the document again, now with its picture
                untilComplete([this, oid] { return refreshDocumentPreview(oid); });
        }, 30000);
    });
}

// The open album's row of this document.
bool LiveSource2::refreshDocumentPreview(uint64_t oid)
{
    const ObjectGraph &g = m_session->graph();
    const RoonObject *file = g.object(oid);
    const std::string key = file ? imageOfRef(g, file->field("PreviewImage")) : std::string();
    if (file && key.empty())
        return false;
    Json docs = jget(m_roon.album(), "documents");
    bool changed = false;
    if (docs.is_array())
        for (Json &d : docs)
            if (jstr(d, "id") == std::to_string(oid) && jstr(d, "preview") != key) {
                d["preview"] = key;
                changed = true;
            }
    if (changed)
        m_roon.props().merge("album", Json{{"documents", docs}});
    return true;
}

// ---- commands ------------------------------------------------------------------------------------------------------------

bool LiveSource2::handleFeatureCommand(const std::string &command, const Json &args)
{
    static const std::set<std::string> mine{"continueListeningPlay", "continueListeningDismiss", "continueListeningSet",
                                            "albumCopyEdits", "trackPlayCount", "maintenanceExport", "documentOpened"};
    if (!mine.contains(command))
        return false;
    if (!m_session || m_session->state() != Session::State::Ready)
        return true;
    const ObjectGraph &g = m_session->graph();
    const uint64_t library = m_session->serviceOid("Library"), transport = m_session->serviceOid("Transport");
    const Json can = m_roon.props().get("coreFeatures");
    const auto alive = m_life.guard();
    const auto result = [this, command](bool ok, const std::string &status, const std::string &text) {
        Json prop;
        publishCallResult(prop, command, ok, status, text);
        m_roon.props().set("callResult", prop);
    };

    if (command == "continueListeningPlay" || command == "continueListeningDismiss") {
        if (!m_continueShown.is_object())
            return true;
        const std::string zoneId = jstr(m_continueShown, "zoneId");
        if (command == "continueListeningDismiss") {
            const auto started = features::dotnetBinaryOf(jstr(m_continueShown, "startedAt"));
            if (!started)
                return true;
            // Gone at once; a Core that keeps it says so with the next answer.
            dropContinueListening();
            publishContinueListening();
            const Call c = calls::dismissContinueListening(m_session->profileId(), zoneId, *started);
            m_session->call(transport, c.service, c.method, c.types, c.args, [this, alive](const CallResult &) {
                if (alive)
                    m_continueTimer.start();
            }, 15000);
            return true;
        }
        const RoonObject *zone = internalZone();
        if (!zone) {
            m_roon.notify(kNoZoneText);
            return true;
        }
        const Call c = calls::playContinueListening(zone->oid, m_session->profileId(), zoneId);
        m_session->call(transport, c.service, c.method, c.types, c.args, [this, alive](const CallResult &r) {
            if (!alive)
                return;
            if (!r.success)
                m_roon.notify("Continue Listening could not play these tracks.");
            m_continueTimer.start();
        }, 30000);
        return true;
    }
    if (command == "continueListeningSet") {
        const RoonObject *broker = g.object(m_session->serviceOid("Broker"));
        const uint64_t settings = broker ? broker->ref("Settings") : 0;
        if (settings && m_continueOffered) {
            const Call c = calls::settingsSetContinueListeningEnabled(jbool(args, "on"));
            m_session->callNoReply(settings, c.service, c.method, c.types, c.args);   // the Settings object comes back changed
        }
        return true;
    }
    if (command == "albumCopyEdits") {
        const uint64_t from = juint64(args, "from"), to = juint64(args, "to");
        const auto album = [&](uint64_t oid) {
            const RoonObject *o = g.object(oid);
            return o && (o->typeName.ends_with(".Album") || o->typeName.ends_with(".AlbumLite"));
        };
        if (!jbool(can, "copyAlbumEdits"))
            return true;
        if (from == to || !album(from) || !album(to)) {
            result(false, "InvalidArgument", "The edits could not be copied.");
            return true;
        }
        const Call c = calls::copyAlbumEdits(from, to);
        m_session->call(library, c.service, c.method, c.types, c.args, [this, alive, result](const CallResult &r) {
            if (!alive)
                return;
            std::vector<std::string> members;
            if (r.success)
                for (const Value &v : m_session->graph().decodeListReturn(r.payload, PropType::String))
                    members.push_back(v.toString());
            result(r.success, r.success ? std::string() : r.status,
                   r.success ? features::copiedEditsText(members) : std::string("The edits could not be copied."));
        }, 30000);
        return true;
    }
    if (command == "trackPlayCount") {
        const uint64_t track = menuTarget("track", juint64(args, "oid"));
        if (!jbool(can, "profilePlayCount") || !track)
            return true;
        std::optional<int> plays;   // none: the recorded plays again
        if (const Json &n = jget(args, "count"); !n.is_null()) {
            if (!n.is_number_integer() || n.get<int64_t>() < 0 || n.get<int64_t>() > 0x7fffffff) {
                result(false, "InvalidArgument", "Please enter a whole number of plays.");
                return true;
            }
            plays = int(n.get<int64_t>());
        }
        const Call c = calls::setProfilePlayCount(m_session->profileId(), track, plays);
        m_session->call(library, c.service, c.method, c.types, c.args, [this, alive, result](const CallResult &r) {
            if (!alive)
                return;
            result(r.success, r.success ? std::string() : r.status, r.success ? std::string() : "The play count could not be saved.");
            if (r.success)
                untilComplete([this] { return refreshAlbumPlays(); }, 3);   // the open album; browsers follow their tracks
        }, 15000);
        return true;
    }
    if (command == "maintenanceExport") {
        if (!jbool(can, "maintenanceExport") || jbool(jget(m_maintenance, "export"), "busy"))
            return true;
        exportMaintenance(jstr(args, "dir"));
        return true;
    }
    if (command == "documentOpened")
        storeDocumentPreview(juint64(args, "id"));
    return true;
}

// Track::PlayInfo of the open album's rows. False: asked again with the next change, the Core sends the tracks after its answer.
bool LiveSource2::refreshAlbumPlays()
{
    if (!m_session || !m_albumOid)
        return true;
    const ObjectGraph &g = m_session->graph();
    Json rows = jget(m_roon.album(), "tracks");
    bool changed = false;
    if (rows.is_array())
        for (Json &row : rows)
            if (const RoonObject *t = g.object(juint64(row, "oid"))) {
                const int plays = playCountFor(t->field("PlayInfo").toByteArray(), m_session->profileId());
                if (jint(row, "plays") != plays) {
                    row["plays"] = plays;
                    changed = true;
                }
            }
    if (changed)
        m_roon.props().merge("album", Json{{"tracks", rows}});
    return changed;
}

} // namespace loom::daemon2
