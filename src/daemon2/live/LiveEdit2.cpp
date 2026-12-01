// LiveSource2: library edits the way the official client sends them (Library::Edit, ReScan, SetProfileRating,
// DeleteHistory ...): hide, rescan / re-identify / re-analyze, album rating and pick, album versions, history
// delete / move, Listen Later bulk state, and the metadata editors (read side + title / version / date /
// genres). Every call is a builder from roon2/intern/GapCalls.h.
// Port of src/daemon/LiveEdit.cpp. See docs/ipc-protocol.md "Library edits".
#include "LiveSource2.h"
#include "LiveRows2.h"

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

// QVariantMap::value(key) on a decoded graph map: invalid when absent.
const Value &vat(const ValueMap &m, std::string_view key)
{
    static const Value none;
    const auto it = m.find(std::string(key));
    return it == m.end() ? none : it->second;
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

// NullDate blob: flexInt(year << 16 | month << 8 | day); "1999-12-31", "1999-12", "1999" or "".
std::string dateText(const Value &v)
{
    const Bytes b = v.toByteArray();
    if (b.empty())
        return {};
    BinaryReader r(b);
    const uint32_t n = r.flexInt();
    const int y = int(n >> 16), m = int((n >> 8) & 0xff), d = int(n & 0xff);
    if (!r.ok() || y <= 0)
        return {};
    std::string s = std::format("{:0>4}", y);
    if (m)
        s += std::format("-{:02}", m);
    if (m && d)
        s += std::format("-{:02}", d);
    return s;
}

// "1999-12-31" -> NullDate bytes; ok=false for text that is no date.
Bytes dateBlob(const std::string &text, bool *ok)
{
    static const std::regex re("^\\s*(\\d{4})(?:-(\\d{1,2}))?(?:-(\\d{1,2}))?\\s*$");
    *ok = true;
    if (loom::base::trimmed(text).empty())
        return {};
    std::smatch m;
    if (!std::regex_match(text, m, re) || (m[3].length() && !m[2].length())) {
        *ok = false;
        return {};
    }
    const int mo = loom::base::parseInt32(m[2].str()).value_or(0), d = loom::base::parseInt32(m[3].str()).value_or(0);
    if (mo > 12 || d > 31) {
        *ok = false;
        return {};
    }
    return calls::nullDateValue(loom::base::parseInt32(m[1].str()).value_or(0), mo, d);
}

std::string prefOf(const ValueMap &i, bool optional)
{
    const bool custom = vat(i, "EditValue").isValid() || (optional && vat(i, "ClearBaseValue").toBool());
    if (custom)
        return "edit";
    const Value &pl = vat(i, "PreferLocalValue");
    const bool preferLocal = pl.isValid() ? pl.toBool() : vat(i, "BasePreferLocalValue").toBool();
    return vat(i, "HasMetadataLayer").toBool() && !preferLocal ? "meta" : "file";
}

// One Edit*Info unit (string, bool, int or date) as the editor shows it: the final value, each layer, the
// layer the value comes from ("edit" | "meta" | "file").
Json unitOf(const ValueMap &i, bool optional, bool date = false)
{
    auto val = [&](const char *k) -> Json { return date ? Json(dateText(vat(i, k))) : vat(i, k).toJson(); };
    Json u = Json::object();
    u["value"] = val("Value");
    u["file"] = val("LocalValue");
    u["meta"] = val("MetadataValue");
    u["edit"] = val("EditValue");
    u["preference"] = prefOf(i, optional);
    u["hasFile"] = vat(i, "HasLocalLayer").toBool();
    u["hasMeta"] = vat(i, "HasMetadataLayer").toBool();
    u["hasEdit"] = vat(i, "HasEditLayer").toBool();
    return u;
}

std::vector<std::string> stringsIn(const ObjectGraph &g, const Value &blob)
{
    std::vector<std::string> out;
    for (const Value &s : g.decodeInlineList(blob.toByteArray(), PropType::String))
        if (!s.toString().empty())
            out.push_back(s.toString());
    return out;
}

Json stringArray(const std::vector<std::string> &l)
{
    Json a = Json::array();
    for (const std::string &s : l)
        a.push_back(s);
    return a;
}

Json listUnitOf(const ObjectGraph &g, const ValueMap &i)
{
    Json u = Json::object();
    u["values"] = stringArray(stringsIn(g, vat(i, "Values")));
    u["file"] = stringArray(stringsIn(g, vat(i, "LocalValues")));
    u["meta"] = stringArray(stringsIn(g, vat(i, "MetadataValues")));
    u["adds"] = stringArray(stringsIn(g, vat(i, "AddValues")));
    u["removes"] = stringArray(stringsIn(g, vat(i, "RemoveValues")));
    u["hasFile"] = vat(i, "HasLocalLayer").toBool();
    u["hasMeta"] = vat(i, "HasMetadataLayer").toBool();
    u["hasEdit"] = vat(i, "HasEditLayer").toBool();
    return u;
}

bool hasString(const std::vector<std::string> &l, const std::string &s) { return std::find(l.begin(), l.end(), s) != l.end(); }

} // namespace

void LiveSource2::sendLibraryCalls(const std::vector<Call> &list, const std::string &failed, std::function<void()> after)
{
    const uint64_t library = m_session->serviceOid("Library");
    if (!library || list.empty())
        return;
    const auto life = m_life.guard();
    auto left = std::make_shared<int>(0);
    for (const Call &c : list)
        *left += c.reply ? 1 : 0;
    for (const Call &c : list) {
        if (!c.reply) {
            m_session->callNoReply(library, c.service, c.method, c.types, c.args);
            continue;
        }
        m_session->call(library, c.service, c.method, c.types, c.args, [this, life, failed, left, after](const CallResult &r) {
            if (!life)
                return;
            if (!r.success)
                m_roon.notify(withStatus(failed, r.status));
            if (--*left == 0 && after)
                after();
        }, 30000);
    }
    if (*left == 0 && after)
        after();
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
            const Json album = m_roon.album();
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
                    sendLibraryCalls({calls::versionsMakePrimary(m_session->remoting(), all.front(), all)},
                                     "Warning: Grouping duplicate albums failed.");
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
        std::map<std::string, std::vector<uint64_t>> groups;
        for (const RoonObject *row : g.resolveItems(root)) {
            if ((from >= 0 && row->field("State").toInt() != from) || (!only.empty() && !only.contains(row->oid)))
                continue;
            for (const auto &[field, type] : {std::pair{"Album", "AlbumBase"}, std::pair{"Track", "TrackBase"}, std::pair{"Performer", "PerformerBase"}})
                if (const uint64_t t = row->ref(field)) {
                    groups[type].push_back(t);
                    break;
                }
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

// editInfo {kind, oid, albumId|trackId, loading, failed?, title, version?, originalReleaseDate?, releaseDate?, genres?,
//           performanceStartDate?, performanceEndDate?, hidden, pick, rating?, header{title, performedBy}}.
// Units: {value, file, meta, edit, preference: "edit"|"meta"|"file", hasFile, hasMeta, hasEdit}; genres: {values, file,
// meta, adds, removes, ...}.
void LiveSource2::loadEditInfo(const std::string &kind, uint64_t oid)
{
    if (!m_session || m_session->state() != Session::State::Ready)
        return;
    const ObjectGraph &g = m_session->graph();
    const bool tracks = kind == "track";
    const RoonObject *target = g.object(oid);
    if (!(tracks ? isTrack(target) : isAlbum(target)))
        return;
    clearEditInfo();
    m_editKind = tracks ? "track" : "album";
    m_editOid = oid;
    const int seq = m_editSeq;
    {
        Json loading = Json::object();
        loading["kind"] = m_editKind;
        loading["oid"] = std::to_string(oid);
        loading["loading"] = true;
        m_roon.setEditInfo(loading);
    }
    const Call c = tracks ? calls::getTrackEditInfo(oid) : calls::getAlbumEditInfo(oid);
    const auto life = m_life.guard();
    m_session->call(m_session->serviceOid("Library"), c.service, c.method, c.types, c.args, [this, life, seq, tracks, oid](const CallResult &r) {
        if (!life || seq != m_editSeq)
            return;
        const ObjectGraph &g = m_session->graph();
        const ValueMap info = r.success ? g.decodeReturnValue(r.payload).toMap() : ValueMap();
        auto failedInfo = [&] {
            Json f = Json::object();
            f["kind"] = m_editKind;
            f["oid"] = std::to_string(oid);
            f["failed"] = true;
            m_roon.setEditInfo(f);
        };
        if (info.empty()) {
            failedInfo();
            m_roon.notify(withStatus("Roon didn't send the editor (%1).", r.status));
            return;
        }
        m_editInfoRaw = info;
        const Value subject = vat(info, tracks ? "Track" : "Album");
        if (subject.isRef() && subject.refOid()) {
            m_session->retain(subject.refOid());
            m_editHeld.push_back(subject.refOid());
        }
        auto m = [&](const char *k) { return vat(info, k).toMap(); };
        const RoonObject *self_o = g.object(oid);
        if (!self_o) {
            failedInfo();
            return;
        }
        Json out = Json::object();
        out["kind"] = m_editKind;
        out["oid"] = std::to_string(oid);
        out["loading"] = false;
        Json layers = Json::object();
        auto layer = [&](const std::string &key, const ValueMap &u) {
            Json l = Json::object();
            l["file"] = vat(u, "HasLocalLayer").toBool();
            l["meta"] = vat(u, "HasMetadataLayer").toBool();
            layers[key] = l;
        };
        out["title"] = unitOf(m("Title"), false);
        layer("title", m("Title"));
        auto bools = [&](const char *infoKey, const char *key) {
            const ValueMap u = m(infoKey);
            Json b = unitOf(u, true);
            b["value"] = vat(u, "Value").toBool();
            out[key] = b;
            layer(key, u);
        };
        bools("IsUserHidden", "hidden");
        bools("IsPick", "pick");
        if (tracks) {
            out["trackId"] = self_o->field("TrackId").toString();
            for (const char *k : {"PerformanceStartDate", "PerformanceEndDate"}) {
                const std::string key = loom::base::lowerFirst(k);
                out[key] = unitOf(m(k), true, true);
                layer(key, m(k));
            }
        } else {
            out["albumId"] = self_o->field("AlbumId").toString();
            out["version"] = unitOf(m("Version"), true);
            layer("version", m("Version"));
            for (const char *k : {"OriginalReleaseDate", "ReleaseDate"}) {
                const std::string key = loom::base::lowerFirst(k);
                out[key] = unitOf(m(k), true, true);
                layer(key, m(k));
            }
            out["genres"] = listUnitOf(g, m("Genres"));
            layer("genres", m("Genres"));
            out["rating"] = unitOf(m("Rating"), true);
        }
        m_editLayers = layers;
        if (const RoonObject *t = g.object(subject.refOid())) {
            Json header = Json::object();
            header["title"] = t->str("Title");
            header["performedBy"] = t->str("PerformedBy");
            out["header"] = header;
        }
        m_roon.setEditInfo(out);
    }, 20000);
}

// editSave {kind, oid, fields: {title:{pref, value}, version, originalReleaseDate, releaseDate (albums);
// performanceStartDate, performanceEndDate (tracks); genres:{values:[..]} (albums); hidden: bool; pick:{pref, value}}}.
// pref "edit" sets value, "meta" / "file" go back to that layer (EditRefUnit / EditValUnit / EditListUnit .Save).
void LiveSource2::saveEditInfo(const Json &args)
{
    if (!m_session || m_session->state() != Session::State::Ready || m_editKind.empty() || m_editOid != juint64(args, "oid"))
        return;
    const ObjectGraph &g = m_session->graph();
    const bool tracks = m_editKind == "track";
    const RoonObject *o = g.object(m_editOid);
    const uint64_t id = o ? o->field(tracks ? "TrackId" : "AlbumId").toULongLong() : 0;
    if (!id)
        return;
    Remoting &rem = m_session->remoting();
    const Json fields = asObject(jget(args, "fields"));
    std::vector<calls::EditMember> members;
    bool bad = false;
    // EditValUnit.Save (bools, ints) sets PreferLocalValue only when the field has both a file and a metadata layer;
    // EditRefUnit.Save (strings, dates) sets it for every "file" / "meta" choice.
    auto preferLocalVal = [&](const std::string &key, const std::string &pref) -> Value {
        const Json l = asObject(jget(m_editLayers, key));
        return jbool(l, "file") && jbool(l, "meta") && pref != "edit" ? Value(pref == "file") : Value();
    };
    auto preferLocalRef = [](const std::string &pref) -> Value { return pref != "edit" ? Value(pref == "file") : Value(); };
    auto unit = [&](const std::string &, const Json &f, bool required, bool date) -> calls::EditUnit {
        const std::string pref = jstr(f, "pref");
        if (pref != "edit") {
            calls::EditUnit u = calls::revertEdit();
            u.preferLocal = preferLocalRef(pref);
            return u;
        }
        const Value v = Value::fromJson(jget(f, "value"));
        if (date) {
            bool ok = false;
            const Bytes b = dateBlob(v.toString(), &ok);
            if (!ok) {
                m_roon.notify("Roon needs a date like 1999-12-31 (month and day are optional).");
                bad = true;
            }
            return calls::customEdit(b.empty() ? Value() : Value(b));
        }
        if (required && loom::base::trimmed(v.toString()).empty()) {
            m_roon.notify("The title can't be empty.");
            bad = true;
        }
        return calls::customEdit(v.toString().empty() ? Value() : v);
    };
    if (jhas(fields, "title"))
        members.push_back({"Title", calls::editRequiredRefUnit(rem, unit("title", asObject(jget(fields, "title")), true, false))});
    if (jhas(fields, "hidden"))
        members.push_back({"IsUserHidden", calls::editOptionalValUnit(rem, "bool",
                           jbool(fields, "hidden") ? calls::quickEdit(true) : calls::clearEdits())});
    if (jhas(fields, "pick")) {
        const Json f = asObject(jget(fields, "pick"));
        calls::EditUnit u = jstr(f, "pref") == "edit" ? calls::customEdit(jbool(f, "value"))
                                                      : calls::revertEdit();
        if (u.kind == calls::EditUnit::Revert)
            u.preferLocal = preferLocalVal("pick", jstr(f, "pref"));
        members.push_back({"IsPick", calls::editOptionalValUnit(rem, "bool", u)});
    }
    const std::string dateType = "Sooloos.NullDate";
    if (tracks) {
        for (const char *k : {"performanceStartDate", "performanceEndDate"})
            if (jhas(fields, k)) {
                const std::string member = loom::base::upperFirst(k);
                members.push_back({member, calls::editOptionalRefUnit(rem, dateType, unit(k, asObject(jget(fields, k)), false, true))});
            }
    } else {
        if (jhas(fields, "version"))
            members.push_back({"Version", calls::editOptionalRefUnit(rem, "string",
                               unit("version", asObject(jget(fields, "version")), false, false))});
        for (const char *k : {"originalReleaseDate", "releaseDate"})
            if (jhas(fields, k)) {
                const std::string member = loom::base::upperFirst(k);
                members.push_back({member, calls::editOptionalRefUnit(rem, dateType, unit(k, asObject(jget(fields, k)), false, true))});
            }
        if (jhas(fields, "genres")) {
            // EditListUnit.Save (only add / remove): ClearEdits, AddValues = chosen ones the layers don't have,
            // RemoveValues = layer values that were unchosen.
            const ValueMap genres = vat(m_editInfoRaw, "Genres").toMap();
            std::vector<std::string> layersHave = stringsIn(g, vat(genres, "MetadataValues"));
            for (const std::string &s : stringsIn(g, vat(genres, "LocalValues")))
                if (!hasString(layersHave, s))
                    layersHave.push_back(s);
            const Json genreField = asObject(jget(fields, "genres"));
            const std::vector<std::string> want = jstringList(jget(genreField, "values"));
            std::vector<std::string> add, remove;
            for (const std::string &s : want)
                if (!hasString(layersHave, s) && !hasString(add, s))
                    add.push_back(s);
            for (const std::string &s : layersHave)
                if (!hasString(want, s))
                    remove.push_back(s);
            members.push_back({"Genres", calls::editStringListUnit(rem, add, remove)});
        }
    }
    if (bad || members.empty())
        return;
    const Bytes edit = tracks ? calls::trackEditStruct(rem, id, members) : calls::albumEditStruct(rem, id, members);
    const Call c = tracks ? calls::libraryEdit(rem, {}, {edit}) : calls::libraryEdit(rem, {edit}, {});
    const auto life = m_life.guard();
    const std::string kind = m_editKind;
    const uint64_t oid = m_editOid;
    sendLibraryCalls({c}, "Roon couldn't save the edits (%1).", [this, life, kind, oid] {
        if (life && m_editOid == oid)
            loadEditInfo(kind, oid);   // what the editor shows now
    });
}

} // namespace loom::daemon2
