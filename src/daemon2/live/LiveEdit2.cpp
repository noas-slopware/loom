// LiveSource2: library edits the way the official client sends them (Library::Edit, ReScan, SetProfileRating,
// DeleteHistory ...): hide, rescan / re-identify / re-analyze, album rating and pick, album versions, history
// delete / move, Listen Later bulk state, and the metadata editors (read side + title / version / date /
// genres). Every call is a builder from roon2/intern/GapCalls.h.
// Port of src/daemon/LiveEdit.cpp. See docs/ipc-protocol.md "Library edits".
#include "LiveSource2.h"
#include "LiveEditors2.h"
#include "LiveRows2.h"
#include "RowExtras2.h"

#include "daemon2/Ipc.h"

#include "roon2/intern/Args.h"
#include "roon2/intern/GapCalls.h"
#include "roon2/intern/Session.h"
#include "roon2/intern/Wire.h"

#include "base/Json.h"
#include "base/Strings.h"
#include "base/Unicode.h"

#include <algorithm>
#include <format>
#include <memory>
#include <optional>
#include <regex>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace loom::daemon2 {

using namespace loom::intern2;
using namespace loom::daemon2::live;
using loom::base::Bytes;
using loom::base::Json;
using loom::base::jbool;
using loom::base::jboolOr;
using loom::base::jget;
using loom::base::jhas;
using loom::base::jint;
using loom::base::jstr;
using loom::base::juint64;
using loom::base::jstringList;

namespace {

// QString::arg(one) on a message with a single %1.
std::string withStatus(const std::string &message, const std::string &status)
{
    return loom::base::replaceAll(message, "%1", status);
}

std::vector<uint64_t> oidsOf(const Json &a, const char *list = "oids", const char *one = "oid")
{
    std::vector<uint64_t> out;
    for (const Json &v : asArray(jget(a, list)))
        if (const uint64_t o = juint64(v))
            out.push_back(o);
    if (out.empty())
        if (const uint64_t o = juint64(a, one))
            out.push_back(o);
    return out;
}

bool isAlbum(const RoonObject *o) { return o && (o->typeName.ends_with(".AlbumLite") || o->typeName.ends_with(".Album")); }
bool isTrack(const RoonObject *o) { return o && (o->typeName.ends_with(".TrackLite") || o->typeName.ends_with(".Track")); }

} // namespace

void LiveSource2::sendLibraryCalls(const std::vector<Call> &list, const std::string &failed, std::function<void()> after,
                                   const std::string &ok)
{
    const uint64_t library = m_session->serviceOid("Library");
    if (!library || list.empty())
        return;
    const auto life = m_life.guard();
    auto left = std::make_shared<int>(0);
    auto good = std::make_shared<bool>(true);
    for (const Call &c : list)
        *left += c.reply ? 1 : 0;
    const auto through = [this, good, after, ok] {
        if (*good && !ok.empty())
            m_roon.notify(ok);
        if (after)
            after();
    };
    for (const Call &c : list) {
        if (!c.reply) {
            m_session->callNoReply(library, c.service, c.method, c.types, c.args);
            continue;
        }
        m_session->call(library, c.service, c.method, c.types, c.args, [this, life, failed, left, good, through](const CallResult &r) {
            if (!life)
                return;
            if (!r.success) {
                *good = false;
                m_roon.notify(withStatus(failed, r.status));
            }
            if (--*left == 0)
                through();
        }, 30000);
    }
    if (*left == 0)
        through();
}

bool LiveSource2::handleEditCommand(const std::string &command, const Json &args)
{
    static const std::set<std::string> mine{
        "libHide", "libReScan", "libReIdentify", "libReAnalyze",
        "albumRating", "albumPick", "versionsMakePrimary", "versionsRemove",
        "versionsGroup", "historyDelete", "historyMove",
        "listenLaterMarkAllUnplayed", "listenLaterClearPlayed", "listenLaterSetState",
        "editLoad", "editSave", "editClear",
    };
    if (!mine.contains(command))
        return false;
    if (command == "editClear") {
        clearEditInfo();
        return true;
    }
    if (!m_session || m_session->state() != Session::State::Ready)
        return true;
    const ObjectGraph &g = m_session->graph();
    const std::string kind = jstr(args, "kind");
    const bool tracks = kind == "track";
    const std::string base = tracks ? "TrackBase" : "AlbumBase";
    const auto life = m_life.guard();

    // Albums / tracks named by object id; anything that isn't one is dropped.
    auto items = [&](const std::vector<uint64_t> &oids) {
        std::vector<uint64_t> out;
        for (uint64_t o : oids)
            if (tracks ? isTrack(g.object(o)) : isAlbum(g.object(o)))
                out.push_back(o);
        return out;
    };

    if (command == "libHide") {
        // Library::Edit(LibraryEdit{Albums|Tracks: [..{IsUserHidden}]}): AlbumLite.AlbumId / TrackLite.TrackId.
        std::vector<uint64_t> ids;
        for (uint64_t o : items(oidsOf(args)))
            if (const uint64_t id = g.object(o)->field(tracks ? "TrackId" : "AlbumId").toULongLong())
                ids.push_back(id);
        if (ids.empty())
            return true;
        const bool hide = jboolOr(args, "hide", true);
        sendLibraryCalls(tracks ? calls::hideTracks(m_session->remoting(), ids, hide) : calls::hideAlbums(m_session->remoting(), ids, hide),
                         hide ? "Roon couldn't hide that (%1)." : "Roon couldn't unhide that (%1).");
        return true;
    }
    if (command == "libReScan" || command == "libReIdentify" || command == "libReAnalyze") {
        const std::vector<uint64_t> oids = items(oidsOf(args));
        if (oids.empty())
            return true;
        const std::string method = command == "libReScan" ? "ReScan"
                                 : command == "libReIdentify" ? "ReIdentify" : "ReAnalyze";
        sendLibraryCalls({calls::libraryRefsCall(method, base, oids)}, "Roon couldn't do that (%1).");
        return true;
    }
    if (command == "albumRating") {
        // halfStars 1..10 (clamped, like the client); 0, a negative number or clear:true removes this profile's rating.
        const std::vector<uint64_t> oids = items(oidsOf(args));
        if (oids.empty())
            return true;
        std::optional<int> stars;
        if (!jbool(args, "clear") && jint(args, "stars") > 0)
            stars = std::min(10, jint(args, "stars"));
        sendLibraryCalls({calls::setProfileRating(m_session->profileId(), oids.front(), stars)},
                         "Roon couldn't set the rating (%1).");
        return true;
    }
    if (command == "albumPick") {
        const RoonObject *al = g.object(juint64(args, "oid"));
        const uint64_t id = isAlbum(al) ? al->field("AlbumId").toULongLong() : 0;
        if (!id)
            return true;
        std::optional<bool> on;   // null: back to what Roon's metadata says
        if (jhas(args, "on") && !jget(args, "on").is_null())
            on = jbool(args, "on");
        sendLibraryCalls({calls::albumPick(m_session->remoting(), id, on)}, "Roon couldn't change the pick (%1).");
        return true;
    }
    if (command == "versionsMakePrimary" || command == "versionsRemove") {
        auto ref = [&](uint64_t oid) -> calls::VersionAlbum {
            const RoonObject *o = g.object(oid);
            return isAlbum(o) ? calls::VersionAlbum{o->field("AlbumId").toULongLong(), oid} : calls::VersionAlbum{};
        };
        const calls::VersionAlbum primary = ref(juint64(args, "oid"));
        if (!primary.albumId)
            return true;
        if (command == "versionsRemove") {
            sendLibraryCalls({calls::versionsRemove(m_session->remoting(), primary.albumId)}, "Roon couldn't remove it from the group (%1).");
            return true;
        }
        std::vector<uint64_t> set = oidsOf(args, "set", "none");
        if (set.empty()) {   // the open album's version group (Versions tab rows with grouped: true), never its other library versions
            const Json &album = m_roon.album();
            for (const Json &v : asArray(jget(album, "versions")))
                if (jbool(v, "grouped"))
                    set.push_back(juint64(v, "oid"));
        }
        std::vector<calls::VersionAlbum> all;
        for (uint64_t o : set)
            if (const auto a = ref(o); a.albumId)
                all.push_back(a);
        sendLibraryCalls({calls::versionsMakePrimary(m_session->remoting(), primary, all)}, "Roon couldn't make it the primary version (%1).");
        return true;
    }
    if (command == "versionsGroup") {
        // GetAlternateAlbumVersions(albums) -> the version set; its first album becomes primary, the others point at it.
        const std::vector<uint64_t> oids = items(oidsOf(args));
        if (oids.size() < 2) {
            m_roon.notify("Warning: Grouping duplicate albums failed.");
            return true;
        }
        const Call c = calls::getAlternateAlbumVersions(oids);
        m_session->call(m_session->serviceOid("Library"), c.service, c.method, c.types, c.args, [this, life](const CallResult &r) {
            if (!life)
                return;
            if (!r.success) {
                m_roon.notify("Warning: Grouping duplicate albums failed.");
                return;
            }
            std::vector<uint64_t> albums;
            for (const Value &v : m_session->graph().decodeListReturn(r.payload)) {
                const Value &a = v["Album"];
                if (a.isRef() && a.refOid())
                    albums.push_back(a.refOid());
            }
            for (uint64_t o : albums)
                m_session->retain(o);
            untilComplete([this, albums] {
                const ObjectGraph &g = m_session->graph();
                std::vector<calls::VersionAlbum> all;
                for (uint64_t o : albums) {
                    const RoonObject *al = g.object(o);
                    if (!al || !al->field("AlbumId").toULongLong())
                        return false;
                    all.push_back(calls::VersionAlbum{al->field("AlbumId").toULongLong(), o});
                }
                if (all.size() < 2) {
                    m_roon.notify("Warning: Grouping duplicate albums failed.");
                } else {
                    // Roon then opens the grouped album's versions (group_duplicates): prop callResult {call: "versionsGroup",
                    // ok, albumKey, albumOid} names the primary album to open at its Versions.
                    const std::string key = std::to_string(all.front().albumId), oid = std::to_string(all.front().oid);
                    sendLibraryCalls({calls::versionsMakePrimary(m_session->remoting(), all.front(), all)},
                                     "Warning: Grouping duplicate albums failed.", [this, key, oid] {
                        Json prop;
                        publishCallResult(prop, "versionsGroup", true, std::string(), std::string());
                        prop["albumKey"] = key;
                        prop["albumOid"] = oid;
                        m_roon.props().set("callResult", prop);
                    });
                }
                for (uint64_t o : albums)
                    m_session->release(o);
                return true;
            }, 10);
        }, 20000);
        return true;
    }
    if (command == "historyDelete" || command == "historyMove") {
        // Only the IEnumerable<HistoryPlayBase> overloads: the Sooid / parameterless DeleteHistory wipe a whole profile.
        std::vector<uint64_t> plays;
        for (uint64_t o : oidsOf(args, "plays", "play"))
            if (const RoonObject *p = g.object(o); p && p->typeName.ends_with(".HistoryPlay"))
                plays.push_back(o);
        if (plays.empty())
            return true;
        auto refresh = [this, life] {
            Timer::singleShot(500, [this] {
                if (m_session && m_session->state() == Session::State::Ready)
                    startBrowser("history");
            }, life, m_loop);
        };
        const Call c = command == "historyDelete" ? calls::deleteHistory(plays)
                                                  : calls::moveHistory(plays, juint64(args, "profile"));
        if (command == "historyMove") {
            const RoonObject *p = g.object(juint64(args, "profile"));
            if (!p || !p->typeName.ends_with(".Profile"))
                return true;
        }
        sendLibraryCalls({c}, "Roon couldn't move those plays (%1).", refresh);
        return true;
    }
    if (command == "listenLaterMarkAllUnplayed" || command == "listenLaterClearPlayed"
        || command == "listenLaterSetState") {
        // The rows of the open Listen Later list: ListenLaterItem.State None 0, Pending 1, Played 2. The typed bulk
        // overloads take the Album / Track / Performer each item points at.
        const auto rootIt = m_listRoots.find("listenlater");
        const uint64_t list = rootIt == m_listRoots.end() ? 0 : rootIt->second;
        const RoonObject *root = list ? g.object(list) : nullptr;
        if (!root) {
            m_roon.notify("Open Listen Later first.");
            return true;
        }
        int from = -1, to = 0;   // from: only items in this state (-1 any)
        std::set<uint64_t> only;
        if (command == "listenLaterMarkAllUnplayed") {
            from = 2;
            to = 1;
        } else if (command == "listenLaterClearPlayed") {
            from = 2;
            to = 0;
        } else {
            const std::string st = jstr(args, "state");
            to = st == "played" ? 2 : st == "unplayed" ? 1 : 0;
            for (uint64_t o : oidsOf(args, "items", "item"))
                only.insert(o);
            if (only.empty())
                return true;
        }
        // Items are by value (listenLaterEntries); `items` are the rows' ids, the album / track / artist each points at.
        std::map<std::string, std::vector<uint64_t>> groups;
        for (const ListenLaterEntry &e : listenLaterEntries(g, root)) {
            if (!e.target || (from >= 0 && e.state != from) || (!only.empty() && !only.contains(e.target)))
                continue;
            groups[e.base].push_back(e.target);
        }
        std::vector<Call> cs;
        for (const auto &[type, oids] : groups)
            cs.push_back(calls::setListenLaterBulk(m_session->profileId(), type, oids, to));
        sendLibraryCalls(cs, "Roon couldn't change Listen Later (%1).",
                         [this, life] { if (life) loadList("listenlater", Json::object()); });
        return true;
    }
    if (command == "editLoad") {
        loadEditInfo(kind, juint64(args, "oid"));
        return true;
    }
    if (command == "editSave") {
        saveEditInfo(args);
        return true;
    }
    return true;
}

// ---- metadata editors ------------------------------------------------------------------------------------

void LiveSource2::clearEditInfo()
{
    for (uint64_t o : std::exchange(m_editHeld, std::vector<uint64_t>{}))
        if (m_session)
            m_session->release(o);
    m_editLayers = Json::object();
    m_editInfoRaw.clear();
    m_editOid = 0;
    m_editKind.clear();
    m_multiEditOids.clear();
    m_multiEditIds.clear();
    m_multiEditLoaded = Json::object();
    m_multiEditMode.clear();
    ++m_editSeq;
    m_roon.setEditInfo(Json::object());
}

// The single album / track editors live in LiveEditors2.cpp with the artist and composition editors (every field).
void LiveSource2::loadEditInfo(const std::string &kind, uint64_t oid)
{
    EditorsImpl::load(*this, kind, oid);
}

void LiveSource2::saveEditInfo(const Json &args)
{
    EditorsImpl::save(*this, args);
}

} // namespace loom::daemon2
