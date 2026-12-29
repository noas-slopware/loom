// LiveSource2: Home, genres (page and editor), My playlists, following the zone, the streaming
// services, shelves, and the link dropping. Port of src/daemon/LiveSource.cpp lines 3451-4729
// (fromTicks / firstImage / personRow / albumCard, homeAnswer, loadHomeStats, loadGenreEdit,
// saveGenreEdit, openGenre, loadHome, buildHome, publishPlaylists, followZone, updateServices,
// loadShelf, onClosed, scheduleRetry).
#include "LiveSource2.h"
#include "LiveRows2.h"
#include "HomeTexts2.h"
#include "LiveNpEssentials2.h"
#include "RowExtras2.h"

#include "daemon2/Controller.h"

#include "roon2/intern/GapCalls.h"
#include "roon2/intern/PageCalls.h"
#include "roon2/intern/ProfileData.h"
#include "roon2/intern/Session.h"

#include "base/Locale.h"
#include "base/Log.h"
#include "base/JsonWriter.h"
#include "base/Paths.h"
#include "base/Strings.h"
#include "base/System.h"
#include "base/Unicode.h"

#include <unistd.h>

#include <algorithm>
#include <format>
#include <iterator>
#include <optional>
#include <set>
#include <utility>

namespace loom::daemon2 {

using namespace loom::intern2;
using namespace loom::daemon2::live;
using loom::base::Json;

namespace {

const Value &mv(const ValueMap &m, const std::string &key)
{
    static const Value none;
    const auto it = m.find(key);
    return it == m.end() ? none : it->second;
}

bool imageKeyFromUrl(const std::string &url, std::string &key)
{
    static const std::string prefix = "broker:///image/";
    if (!url.starts_with(prefix))
        return false;
    const size_t dot = url.find('.', prefix.size());
    if (dot == std::string::npos || dot == prefix.size())
        return false;
    key = url.substr(prefix.size(), dot - prefix.size());
    return true;
}

// Qt's heap-allocated QMetaObject::Connection + tries counter: run fill() now and, while it says
// "not complete", on every FLUSH of the graph. maxTries <= 0: until fill() completes; else also
// stop after more than maxTries flushes that did not complete it.
void fillUntilFlushed(ObjectGraph &graph, loom::base::Guard life, std::function<bool()> fill, int maxTries)
{
    if (fill())
        return;
    auto conn = std::make_shared<loom::base::ScopedConnection>();
    auto tries = std::make_shared<int>(0);
    *conn = graph.flushed.scoped([life, fill = std::move(fill), conn, tries, maxTries] {
        if (!life)
            return;
        if (fill() || (maxTries > 0 && ++*tries > maxTries))
            conn->disconnect();
    });
}

std::string hexOf(const Value &v)
{
    return loom::base::toHex(v.toByteArray());
}
} // namespace

// ---- the helpers LiveRows2.h declares for this range (Qt: an anonymous namespace) ---------------

namespace live {

// .NET DateTime ticks (with kind bits) -> local time.
loom::base::DateTime fromTicks(int64_t raw)
{
    return loom::base::fromDotnetTicks(raw);
}

std::string firstImage(const ObjectGraph &g, const RoonObject &o, const std::string &field)
{
    for (const RoonObject *im : g.resolveItems(g.object(o.ref(field)))) {
        const std::string url = im->str("Url");
        std::string key;
        if (imageKeyFromUrl(url, key))
            return key;
        if (url.starts_with("http"))
            return url;
    }
    return {};
}

Json personRow(const ObjectGraph &g, const RoonObject &p)
{
    const std::string image = imageKeyOf(g, p, "Avatar");
    Json r = Json::object();
    r["key"] = std::to_string(p.field("PerformerId").toULongLong());
    r["oid"] = std::to_string(p.oid);   // item menus act on this person
    r["kind"] = "artist";
    r["title"] = performerName(p);
    r["image"] = image;
    r["banner"] = imageKeyOf(g, p, "Photo");
    return r;
}

Json albumCard(const ObjectGraph &g, const RoonObject &a)
{
    Json r = albumRow(g, a);
    if (!r.is_object())
        r = Json::object();
    r["kind"] = "album";
    r["type"] = a.field("Type").toInt();   // 0 main, 1 single, 5 EP ...
    // Roon's source badge on release cards: MediaSource flags (Local 1, Tidal 0x80, Qobuz 0x100),
    // AlbumLite.ContentSource, else AlbumBase.Source.
    const int src = (a.fields.contains("ContentSource") ? a.field("ContentSource") : a.field("Source")).toInt();
    r["source"] = (src & 0x80) ? "tidal" : (src & 0x100) ? "qobuz" : (src & 1) ? "library" : "";
    // Dates are flexInt(y<<16 | m<<8 | d) blobs (deep-roon dateParts).
    Bytes rd = a.field("ReleaseDate").toByteArray();
    if (rd.empty())
        rd = a.field("OriginalReleaseDate").toByteArray();
    std::string date;
    if (!rd.empty()) {
        BinaryReader dr(rd);
        const uint32_t n = dr.flexInt();
        const loom::base::Date d{int(n >> 16), int((n >> 8) & 255), int(n & 255)};
        if (d.isValid())
            date = loom::base::localeDateFormat(d, "d MMMM yyyy");   // Roon: "25 September 2026"
        else
            date = (n >> 16) > 1000 ? std::to_string(n >> 16) : std::string();
    }
    r["date"] = date;
    return r;
}

} // namespace live


void LiveSource2::resetHome()
{
    ++m_homeGen;
    ++m_statsSeq;
    m_homeConn.disconnect();
    m_homeBuild.stop();
    m_homeWatching = false;
    m_homeTries = 0;
    if (m_session) {
        for (const auto &[section, oid] : m_homeRoots)
            if (oid)
                m_session->release(oid);
        for (const auto &[section, v] : m_homeInline)
            for (const auto &[key, val] : v.toMap())
                if (val.isRef())
                    m_session->release(val.refOid());
    }
    m_homeRoots.clear();
    m_homeInline.clear();
    m_homeParts.clear();
    resetHomeMore();
    m_roon.setHome(Json::object());
}

// One Home section's answer: hold the returned object (or the objects an inline struct points
// at) and rebuild once everything has landed.
void LiveSource2::homeAnswer(const std::string &section, const CallResult &r)
{
    if (!r.success)
        return;
    const auto life = m_life.guard();
    const Value v = m_session->graph().decodeReturnValue(r.payload);
    if (v.isRef()) {
        const uint64_t oid = v.refOid();
        m_session->retain(oid);
        const auto old = m_homeRoots.find(section);
        if (old != m_homeRoots.end() && old->second)
            m_session->release(old->second);
        m_homeRoots[section] = oid;
    } else {
        // Inline struct (featured cards): hold the objects it points at, or the
        // sweep collects them before they're shown.
        const ValueMap m = v.toMap();
        for (const auto &[key, val] : m)
            if (val.isRef())
                m_session->retain(val.refOid());
        m_homeInline[section] = v;
        m_homeParts.erase("featured");   // the part made from them
    }
    homeChanged();
}

// Something Home shows has come: build it, and again as its objects land, until everything is there.
void LiveSource2::homeChanged()
{
    m_homeTries = 0;
    if (!m_homeBuild.isActive())
        m_homeBuild.start();
}

void LiveSource2::homeDue()
{
    if (!m_session || m_session->state() != Session::State::Ready)
        return;
    const bool whole = buildHome();
    if (m_homeUnfinished)
        return;   // the rest is on its way
    if (whole || ++m_homeTries > 30) {
        m_homeConn.disconnect();
        m_homeWatching = false;
    } else if (!m_homeWatching) {
        m_homeWatching = true;
        m_homeConn = m_session->graph().flushed.scoped([this] {
            if (!m_homeBuild.isActive())
                m_homeBuild.start();
        });
    }
}

// What you've been listening to: Library::GetProfileStats(Profile, period). The Core knows
// "week" | "month" | "year" | "alltime" (ProfileStats.cs; Roon's labels Last week / Last month /
// Last year / All time) and answers with the period it actually used (it moves on to the next
// one when a period has no plays) plus ValidPeriods. Only the newest request may land.
void LiveSource2::loadHomeStats()
{
    if (!m_session || m_session->state() != Session::State::Ready)
        return;
    const int seq = ++m_statsSeq;
    const auto life = m_life.guard();
    m_session->call(m_session->serviceOid("Library"), "Library", "GetProfileStats",
                    {"Profile", "string", "ResultCallback<ProfileStats>"},
                    Args().ref(profileObjectOid()).str(m_roon.homeStatsPeriod()).data(), [this, life, seq](const CallResult &r) {
        if (!life || seq != m_statsSeq)
            return;
        if (!r.success) {
            // Keep the last answer and say so; rebuilding Home puts the switch back on its period.
            m_roon.notify(std::format("Roon couldn't load your listening stats ({}).", r.status));
            buildHome();
            return;
        }
        homeAnswer("stats7", r);
    }, 20000);
}

// Genre page (Roon's genre_browser, verified live with tools/callprobe on Electronic, House, Pop/Rock):
// Library::GetGenre(GetGenreParameters, string) -> Genre {Description, Image (16by7), AlbumCount,
// MainPerformerCount, Subgenres: BrowserGenre, Parent} (its SamplePerformers aren't all in the library,
// so the page's library rows come from the genreAlbums / genreArtists queries, which match the counts),
// then the OneBoxes (string genre, Sooid profile): GetOneBoxGenreNewReleases ("New releases for fans
// of"), GetOneBoxGenreRecommendedAlbums / RecommendedPerformers. GetOneBoxGenreTop* are streaming
// picks, not the library, so the library sections come from the Genre itself.
// Roon's Genres editor (Roon.Client.Models.GenreEdit): GetGenreEditInfo(string) -> GenreEditInfo
// {Genre, Parent: EditOptionalRefInfo<GenreLite>, Description: EditOptionalRefInfo<string>} (probed
// read-only on Electronic: Description has a metadata layer, Parent none). A unit starts on its custom
// value when it has an edit (EditValue, or ClearBaseValue for an optional ref), else on metadata
// (EditRefUnit.Init). Parent choices: the top-level genres (GetToplevelGenres).
void LiveSource2::loadGenreEdit(const std::string &name)
{
    if (!m_session || m_session->state() != Session::State::Ready || name.empty())
        return;
    m_roon.setGenreEdit(Json{{"name", name}, {"loading", true}});
    const auto life = m_life.guard();
    const uint64_t library = m_session->serviceOid("Library");
    m_session->call(library, "Library", "GetGenreEditInfo", {"string", "ResultCallback<GenreEditInfo>"}, Args().str(name).data(),
                    [this, life, name](const CallResult &r) {
        if (!life || loom::base::jstr(m_roon.genreEdit(), "name") != name)
            return;
        const ValueMap info = r.success ? m_session->graph().decodeReturnValue(r.payload).toMap() : ValueMap();
        if (info.empty()) {
            m_roon.setGenreEdit(Json{{"name", name}, {"failed", true}});
            m_roon.notify(std::format("Roon didn't send the editor for {} ({}).", name, r.status));
            return;
        }
        const uint64_t genreOid = mv(info, "Genre").refOid();
        if (m_genreEditOid)
            m_session->release(m_genreEditOid);
        m_genreEditOid = genreOid;
        if (genreOid)
            m_session->retain(genreOid);
        const ValueMap parent = mv(info, "Parent").toMap();
        const ValueMap desc = mv(info, "Description").toMap();
        auto genreName = [this](const Value &ref) {
            const RoonObject *o = m_session->graph().object(ref.refOid());
            return o ? o->str("Name") : std::string();
        };
        Json e = m_roon.genreEdit();
        if (!e.is_object())
            e = Json::object();
        e["loading"] = false;
        e["parentMeta"] = genreName(mv(parent, "MetadataValue"));
        e["parentEdit"] = genreName(mv(parent, "EditValue"));
        e["parentEditOid"] = std::to_string(mv(parent, "EditValue").refOid());
        e["parentCustom"] = mv(parent, "EditValue").refOid() != 0 || mv(parent, "ClearBaseValue").toBool();
        e["descriptionMeta"] = plainCredits(mv(desc, "MetadataValue").toString());
        e["descriptionEdit"] = mv(desc, "EditValue").toString();
        e["descriptionCustom"] = mv(desc, "EditValue").isValid() || mv(desc, "ClearBaseValue").toBool();
        m_roon.setGenreEdit(e);
    }, 15000);
    // Parent choices: the top-level genres (not the genre itself).
    const Bytes params = buildStruct(m_session->remoting(), "Sooloos.Broker.Api.GetGenreParameters",
                                     {{"IncludeHidden", Value(showHidden())}});
    m_session->call(library, "Library", "GetToplevelGenres", {"GetGenreParameters", "ResultCallback<ToplevelGenres>"}, params,
                    [this, life, name](const CallResult &r) {
        if (!life || !r.success)
            return;
        const Value v = m_session->graph().decodeReturnValue(r.payload);
        if (!v.isRef())
            return;
        const uint64_t top = v.refOid();
        m_session->retain(top);
        const auto old = m_listRoots.find("genreEditChoices");
        if (old != m_listRoots.end() && old->second)
            m_session->release(old->second);
        m_listRoots["genreEditChoices"] = top;
        auto fill = [this, life, name, top] {
            if (!life || loom::base::jstr(m_roon.genreEdit(), "name") != name)
                return true;
            const ObjectGraph &g = m_session->graph();
            const RoonObject *t = g.object(top);
            std::vector<Json> choices;
            bool complete = t && t->ref("Genres");
            for (const RoonObject *gen : g.resolveItems(t ? g.object(t->ref("Genres")) : nullptr)) {
                if (gen->str("Name").empty()) {
                    complete = false;
                    continue;
                }
                if (gen->str("Name") != name)
                    choices.push_back(Json{{"name", gen->str("Name")}, {"oid", std::to_string(gen->oid)}});
            }
            std::sort(choices.begin(), choices.end(), [](const Json &a, const Json &b) {
                return loom::base::localeAwareCompare(loom::base::jstr(a, "name"), loom::base::jstr(b, "name")) < 0;
            });
            Json list = Json::array();
            for (Json &c : choices)
                list.push_back(std::move(c));
            Json e = m_roon.genreEdit();
            if (!e.is_object())
                e = Json::object();
            e["choices"] = list;
            m_roon.setGenreEdit(e);
            return complete;
        };
        fillUntilFlushed(m_session->graph(), life, fill, 20);
    }, 15000);
}

void LiveSource2::saveGenreEdit(const Json &args)
{
    const Json before = m_roon.genreEdit();
    const std::string name = loom::base::jstr(before, "name");
    if (!m_session || m_session->state() != Session::State::Ready || name.empty() || loom::base::jbool(before, "loading"))
        return;
    // A unit is saved only when it changed (EditRefUnit.property_changed): another choice, or another custom value.
    OptionalRefSave parent, description;
    parent.custom = loom::base::jbool(args, "parentCustom");
    parent.value = Value(loom::base::parseUInt64(loom::base::jstr(args, "parentOid")).value_or(0));   // 0 = no parent
    parent.changed = parent.custom != loom::base::jbool(before, "parentCustom")
                     || (parent.custom
                         && parent.value.toULongLong() != loom::base::parseUInt64(loom::base::jstr(before, "parentEditOid")).value_or(0));
    description.custom = loom::base::jbool(args, "descriptionCustom");
    const std::string text = loom::base::jstr(args, "description");
    description.value = text.empty() ? Value() : Value(text);   // empty = no value
    description.changed = description.custom != loom::base::jbool(before, "descriptionCustom")
                          || (description.custom && text != loom::base::jstr(before, "descriptionEdit"));
    if (!parent.changed && !description.changed)
        return;
    const Bytes edit = libraryGenreEdit(m_session->remoting(), name, parent, description);
    const auto life = m_life.guard();
    m_session->call(m_session->serviceOid("Library"), "Library", "Edit", {"LibraryEdit", "ResultCallback"}, edit,
                    [this, life, name](const CallResult &r) {
        if (!life)
            return;
        m_roon.notify(r.success ? std::format("Saved {}.", name) : std::format("Roon refused the edit to {} ({}).", name, r.status));
        if (r.success && m_genreName == name) {
            m_genreName.clear();   // read the genre back
            openGenre(name);
        }
    }, 15000);
}

void LiveSource2::openGenre(const std::string &name)
{
    if (!m_session || m_session->state() != Session::State::Ready || name.empty())
        return;
    if (name == m_genreName && !loom::base::jbool(m_roon.genre(), "missing"))
        return;   // already asked (or back to the page we have)
    if (m_genreOid)
        m_session->release(m_genreOid);
    m_genreOid = 0;
    m_genreName = name;
    m_roon.setGenre(Json{{"name", name}, {"loading", true}});
    const auto life = m_life.guard();
    std::function<void(const Json &)> merge = [this, life, name](const Json &add) {
        if (!life || m_genreName != name)
            return;
        m_roon.props().merge("genre", add);
    };
    const Bytes params = buildStruct(m_session->remoting(), "Sooloos.Broker.Api.GetGenreParameters",
                                     {{"IncludeHidden", Value(showHidden())}});
    m_session->call(m_session->serviceOid("Library"), "Library", "GetGenre",
                    {"GetGenreParameters", "string", "ResultCallback<Genre>"},
                    params + Args().str(name).data(), [this, life, name, merge](const CallResult &r) {
        if (!life || m_genreName != name)
            return;
        const Value v = r.success ? m_session->graph().decodeReturnValue(r.payload) : Value();
        if (!v.isRef()) {
            merge(Json{{"loading", false}, {"missing", true}});   // Roon: 'The genre "x" was not found in your library.'
            return;
        }
        const uint64_t oid = v.refOid();
        m_genreOid = oid;
        m_session->retain(oid);
        auto fill = [this, life, name, oid, merge] {
            if (!life || m_genreName != name)
                return true;
            const ObjectGraph &g = m_session->graph();
            const RoonObject *o = g.object(oid);
            if (!o || o->str("Name").empty())
                return false;
            bool complete = true;
            std::vector<Json> subgenres;
            // Subgenres the library has albums in, biggest first (Roon's subgenre tiles sort by number of albums).
            for (const RoonObject *sg : g.resolveItems(g.object(o->ref("Subgenres")))) {
                if (sg->str("Name").empty()) {
                    complete = false;
                    continue;
                }
                const int n = sg->field("AlbumCount").toInt();
                if (n > 0)
                    subgenres.push_back(Json{{"name", sg->str("Name")}, {"oid", std::to_string(sg->oid)},
                                             {"image", imageKeyOf(g, *sg)}, {"albums", n}});
            }
            std::stable_sort(subgenres.begin(), subgenres.end(), [](const Json &a, const Json &b) {
                return loom::base::jint(a, "albums") > loom::base::jint(b, "albums");
            });
            Json subgenreList = Json::array();
            for (Json &s : subgenres)
                subgenreList.push_back(std::move(s));
            const RoonObject *parent = g.object(o->ref("Parent"));
            Json add = Json::object();
            add["loading"] = false;
            add["oid"] = std::to_string(oid);   // loomd2: the genre's object (itemMenu / loadTagsFor {kind: genre, oid})
            add["description"] = plainCredits(o->str("Description"));
            add["image"] = imageKeyOf(g, *o);
            add["albumCount"] = o->field("AlbumCount").toInt();
            add["artistCount"] = o->field("MainPerformerCount").toInt();
            add["parent"] = parent ? parent->str("Name") : std::string();
            add["subgenres"] = subgenreList;
            merge(add);
            return complete;
        };
        fillUntilFlushed(m_session->graph(), life, fill, 20);
    }, 20000);

    const Bytes boxArgs = Args().str(name).sooid(m_session->profileId()).data();
    // AlbumWithExtras {Album, Review}: inline items with an Album ref.
    auto releases = [](const std::string &key) -> OneBoxRead {
        return [key](const ObjectGraph &g, const Value &v, bool *complete) -> Json {
            Json rows = Json::array();
            const RoonObject *list = g.object(v.refOid());
            if (list) {
                for (const Value &x : list->items) {
                    const RoonObject *a = g.object(x["Album"].refOid());
                    if (!a || a->str("Title").empty()) {
                        *complete = false;
                        continue;
                    }
                    Json row = albumCard(g, *a);
                    row["review"] = loom::base::simplified(plainCredits(x["Review"]["Text"].toString()));
                    rows.push_back(row);
                    if (rows.size() >= 30)
                        break;
                }
            }
            Json out = Json::object();
            out[key] = rows;
            return out;
        };
    };
    oneBoxCall("GetOneBoxGenreNewReleases", {"string", "Sooid", "ResultCallback<DataList<AlbumWithExtras>>"},
               boxArgs, releases("newReleases"), merge);
    oneBoxCall("GetOneBoxGenreRecommendedAlbums", {"string", "Sooid", "ResultCallback<DataList<AlbumWithExtras>>"},
               boxArgs, releases("recommended"), merge);
    // PerformerWithExtras {Performer, Touchstones}: Roon's "If you like A, B, and C" under each.
    oneBoxCall("GetOneBoxGenreRecommendedPerformers", {"string", "Sooid", "ResultCallback<DataList<PerformerWithExtras>>"},
               boxArgs, [](const ObjectGraph &g, const Value &v, bool *complete) -> Json {
        Json rows = Json::array();
        const RoonObject *list = g.object(v.refOid());
        if (list) {
            for (const Value &w : list->items) {
                const RoonObject *p = g.object(w["Performer"].refOid());
                if (!p || p->str("Name").empty()) {
                    *complete = false;
                    continue;
                }
                Json row = personRow(g, *p);
                std::vector<std::string> like;
                // Touchstones: DataList<string> of performer names (seen live: 3 per artist).
                const uint64_t touchOid = w["Touchstones"].refOid();
                const RoonObject *touch = g.object(touchOid);
                if (!touch && touchOid)
                    *complete = false;
                if (touch)
                    for (const Value &t : touch->items)
                        if (!t.toString().empty() && like.size() < 3)
                            like.push_back(t.toString());
                if (!like.empty()) {
                    std::string line;
                    if (like.size() == 1) {
                        line = like.front();
                    } else if (like.size() == 2) {
                        line = like.front() + " and " + like.back();
                    } else {
                        line = loom::base::join(std::vector<std::string>(like.begin(), like.end() - 1), ", ") + ", and " + like.back();
                    }
                    row["subtitle"] = "If you like " + line;
                }
                rows.push_back(row);
                if (rows.size() >= 30)
                    break;
            }
        }
        Json out = Json::object();
        out["recommendedArtists"] = rows;
        return out;
    }, merge);
    // Popular stations for this genre: Radio::BrowseChannels(Sooid, RadioBrowseCriteria{Genre}, int? count) -> DataList<Channel>.
    if (const uint64_t radio = m_session->serviceOid("Radio")) {
        const Bytes crit = buildStruct(m_session->remoting(), "Sooloos.Broker.Api.RadioBrowseCriteria", {{"Genre", Value(name)}});
        m_session->call(radio, "Radio", "BrowseChannels",
                        {"Sooid", "RadioBrowseCriteria", "int?", "ResultCallback<DataList<Channel>>"},
                        Args().sooid(m_session->profileId()).data() + crit + Args().boolean(true).integer(12).data(),
                        [this, life, name, merge](const CallResult &r) {
            if (!life || !r.success || m_genreName != name)
                return;
            const Value v = m_session->graph().decodeReturnValue(r.payload);
            const uint64_t list = v.isRef() ? v.refOid() : 0;
            if (!list)
                return;
            m_session->retain(list);
            auto read = [this, life, name, list, merge] {
                if (!life || m_genreName != name) {
                    if (life)
                        m_session->release(list);
                    return true;
                }
                const ObjectGraph &g = m_session->graph();
                const RoonObject *l = g.object(list);
                if (!l)
                    return false;
                bool complete = true;
                Json rows = Json::array();
                for (const RoonObject *c : g.resolveItems(l)) {
                    if (c->str("Name").empty()) {
                        complete = false;
                        continue;
                    }
                    rows.push_back(stationRow(g, *c));
                }
                Json add = Json::object();
                add["stations"] = rows;
                merge(add);
                if (complete)
                    m_session->release(list);
                return complete;
            };
            untilDone(read, 20);
        }, 20000);
    }
}

// Home: every section's Core call (all verified live with tools/callprobe, 2026-11-25).
void LiveSource2::loadHome()
{
    if (!m_session || m_session->state() != Session::State::Ready)
        return;
    const uint64_t library = m_session->serviceOid("Library");
    const uint64_t profile = profileObjectOid();
    const loom::base::DateTime now = loom::base::DateTime::currentDateTime();
    const std::string localTime = std::format("{:04}-{:02}-{:02}T{:02}:{:02}:{:02}", now.date.year, now.date.month, now.date.day,
                                              now.hour, now.minute, now.second);
    const auto life = m_life.guard();
    auto keep = [this, life, gen = m_homeGen](const std::string &section) {
        return [this, life, gen, section](const CallResult &r) {
            if (life && gen == m_homeGen)
                homeAnswer(section, r);
        };
    };
    auto call = [this, library](const std::string &method, const std::vector<std::string> &types, const Bytes &args,
                                std::function<void(const CallResult &)> cb) {
        m_session->call(library, "Library", method, types, args, std::move(cb), 20000);
    };
    const Bytes sooid = Args().sooid(m_session->profileId()).data();
    // Roon's method_get_recents / method_get_new_releases_for_you: GetRecentsv2 (name languages) and
    // GetNewReleasesForYouLocalized (the editorial sources) where the Core supports them (docs "Home").
    const RoonObject *libObj = m_session->graph().first("Library");
    const bool recentsV2 = libObj && libObj->field("SupportsGetRecentsv2").toBool();
    const bool nrfyLocalized = libObj && libObj->field("SupportsGetNewReleasesForYouLocalized").toBool();
    std::vector<std::string> nameLanguages = m_roon.enabledNameLanguages();
    nameLanguages.push_back(">en");
    for (const char *mode : {"played", "added"}) {
        const std::string section = std::string(mode) == "played" ? "recentPlayed" : "recentAdded";
        if (recentsV2) {
            const Call c = calls::getRecentsV2(profile, mode, nameLanguages);
            call(c.method, c.types, c.args, keep(section));
        } else {
            call("GetRecents", {"Profile", "string", "ResultCallback<DataList<RecentItem>>"}, Args().ref(profile).str(mode).data(),
                 keep(section));
        }
    }
    call("GetDailyPicks", {"Sooid", "DailyPicksParameters", "ResultCallback<DataList<DailyPicksBox>>"},
         sooid + buildStruct(m_session->remoting(), "Sooloos.Broker.Api.DailyPicksParameters",
                             {{"LocalTime", Value(localTime)}, {"OverrideCache", Value(false)}}),
         keep("dailyPicks"));
    if (nrfyLocalized) {
        const Call c = calls::getNewReleasesForYouLocalized(m_session->profileId(), loom::base::join(m_roon.editorialSources(), ","));
        call(c.method, c.types, c.args, keep("newReleases"));
    } else {
        call("GetNewReleasesForYou", {"Sooid", "ResultCallback<DataList<AlbumWithExtras>>"}, sooid, keep("newReleases"));
    }
    // Daily Mixes: the Core asks Roon's servers with the client's name languages and hands back
    // PerformerName already localized (湊あくあ for her en,ko,ja; "Minato Aqua" without them).
    // Same call as the official client (brooexposure_BROKERLibrary.method_get_mixes):
    // GetMixes(Sooid, string localtime, cb, IList<string> LanguagePreferences), the list being the
    // enabled name languages then ">" + UI language (MetadataLocalization.UpdateLanguagePreferences).
    std::vector<Bytes> languages;
    for (const std::string &l : m_roon.enabledNameLanguages())
        languages.push_back(Args().str(l).data());
    languages.push_back(Args().str(">en").data());   // DuxRoon's UI is English
    call("GetMixes", {"Sooid", "string", "ResultCallback<DataList<Mix>>", "IList<string>"},
         Args().sooid(m_session->profileId()).str(localTime).collection(languages).data(), keep("mixes"));
    call("GetRoonEditorialPlaylists", {"Sooid", "ResultCallback<DataList<Playlist>>"}, sooid, keep("roonPlaylists"));
    // GetProfileListening(Profile, DateTime now): the local wall clock (the Core keeps now - UtcNow).
    const int64_t wallMs = now.msecsSinceEpoch + int64_t(now.offsetSeconds) * 1000;
    call("GetProfileListening", {"Profile", "DateTime", "ResultCallback<ProfileListening>"},
         Args().ref(profile).int64(uint64_t(wallMs * 10000 + 621355968000000000LL)).data(), keep("listening"));
    loadHomeStats();
    call("GetOneBoxTopPerformers", {"Sooid", "ResultCallback<DataList<PerformerLite>>"}, sooid, keep("recentArtists"));
    call("GetOneBoxFeaturedCoveredPerformer", {"Sooid", "ResultCallback<OneBox_FeaturedCoveredPerformer>"}, sooid, keep("covered"));
    call("GetOneBoxFeaturedCollaboration", {"Sooid", "ResultCallback<OneBox_FeaturedCollaboration>"}, sooid, keep("collaboration"));
    // Popular local stations: Radio::BrowseChannels{MaxDistance 100 km}, a handful.
    const Bytes crit = buildStruct(m_session->remoting(), "Sooloos.Broker.Api.RadioBrowseCriteria", {{"MaxDistance", Value(100)}});
    m_session->call(m_session->serviceOid("Radio"), "Radio", "BrowseChannels",
                    {"Sooid", "RadioBrowseCriteria", "int?", "ResultCallback<DataList<Channel>>"},
                    sooid + crit + Args().boolean(true).integer(6).data(), keep("stations"), 20000);
    loadHomeMore();   // Genres for you, Recommended artists, the Daily Picks day rollover (LiveHomeMore2.cpp)
    if (!m_homeBuild.isActive())
        m_homeBuild.start();
}

// Returns true once every answered section has its objects.
uint64_t LiveSource2::homeKey() const
{
    uint64_t key = uint64_t(loom::base::DateTime::fromMSecsSinceEpoch(0).daysTo(loom::base::DateTime::currentDateTime()));   // "2 days ago"
    const auto add = [&](std::string_view text) { key = key * 31 + std::hash<std::string_view>{}(text) + 1; };
    for (const std::string &language : g_nameLanguages)
        add(language);
    add(g_profileId);
    for (const bool on : {g_albumShowFormat, g_albumShowLoudness, g_librarySupportsListenLater, g_librarySupportsGlobalBans})
        key = key * 2 + on;
    return key;
}

void LiveSource2::homePart(const std::string &name, uint64_t key, bool *complete, const std::function<void(bool &complete)> &build, bool now)
{
    HomePart &part = m_homeParts[name];
    const ObjectGraph &g = m_session->graph();
    if (!part.builds || part.key != key || !g.current(part.reads)) {
        const uint64_t time = loom::base::Loop::nowUsec();
        if (m_homeUntil == 0) {   // at least one part a turn
            m_homeUntil = time + 15000;
        } else if (!now && time >= m_homeUntil) {
            m_homeUnfinished = true;
            *complete = false;
            return;
        }
        part.key = key;
        part.complete = true;
        ++part.builds;
        const ObjectGraph::ReadLog log(g, &part.reads);
        build(part.complete);
    }
    if (!part.complete)
        *complete = false;
}

bool LiveSource2::buildHome()
{
    const ObjectGraph &g = m_session->graph();
    bool whole = true;
    m_homeUnfinished = false;
    m_homeUntil = 0;
    Json h = Json::object();   // the keys that were made again
    const uint64_t common = homeKey();
    auto rootOf = [&](const std::string &section) -> uint64_t {
        const auto it = m_homeRoots.find(section);
        return it == m_homeRoots.end() ? 0 : it->second;
    };
    // With the root's revision: some parts look their root up before they start, where homePart() doesn't see it.
    auto keyOf = [&](const std::string &section) { return (common * 31 + rootOf(section)) * 31 + g.revision(rootOf(section)); };
    auto list = [&](const std::string &section) { return g.resolveItems(g.object(rootOf(section))); };
    auto items = [&](const std::string &section) -> const ValueList & {
        static const ValueList none;
        const RoonObject *o = g.object(rootOf(section));
        return o ? o->items : none;
    };

    // Greeting and library tiles (Library service fields; the Composers tile is the classical count).
    if (const RoonObject *p = g.object(profileObjectOid())) {
        const std::string full = p->str("Name");
        h["greeting"] = std::format("Hi, {}", full.substr(0, full.find(' ')));
    }
    if (const RoonObject *lib = g.first("Library")) {
        Json stats = Json::object();
        stats["artists"] = lib->field("MainPerformerCount").toJson();
        stats["albums"] = lib->field("AlbumCount").toJson();
        stats["tracks"] = lib->field("TrackCount").toJson();
        stats["composers"] = lib->field("ClassicalComposerCount").toJson();
        h["stats"] = std::move(stats);
    }

    // Recent activity: RecentItem {Type play|radio|add_to_library, Time, Album|Track|...}.
    for (const std::string section : {"recentPlayed", "recentAdded"}) {
        if (!m_homeRoots.contains(section))
            continue;
        homePart(section, keyOf(section), &whole, [&](bool &complete) {
        Json rows = Json::array();
        for (const Value &it : items(section)) {
            const loom::base::DateTime at = fromTicks(it["Time"].toLongLong());
            const int64_t days = at.daysTo(loom::base::DateTime::currentDateTime());
            const std::string when = days <= 0 ? "today" : days == 1 ? "yesterday" : std::format("{} days ago", days);
            Json row = Json::object();
            if (const RoonObject *a = g.object(it["Album"].refOid())) {
                if (a->str("Title").empty()) {
                    complete = false;
                    continue;
                }
                row = albumCard(g, *a);
            } else if (const RoonObject *t = g.object(it["Track"].refOid())) {
                if (t->str("Title").empty()) {
                    complete = false;
                    continue;
                }
                row = trackRow(g, *t);
                if (row.is_object() && row.contains("_incomplete")) {
                    const bool incomplete = loom::base::jbool(row, "_incomplete");
                    row.erase("_incomplete");
                    if (incomplete)
                        complete = false;
                }
            } else {
                continue;   // stations, searches... aren't shown in Recent activity cards
            }
            if (!row.is_object())
                row = Json::object();
            row["when"] = (section == "recentAdded" ? std::string("Added ") : std::string("Played ")) + when;
            rows.push_back(std::move(row));
            if (rows.size() >= 20)
                break;
        }
        h[section] = std::move(rows);
        });
    }

    // Daily Picks: DailyPicksBox {Reason, SeedAlbum|SeedPerformer, DisplayAlbums, GeneratedForDate}.
    if (m_homeRoots.contains("dailyPicks")) {
        homePart("dailyPicks", keyOf("dailyPicks"), &whole, [&](bool &complete) {
        Json boxes = Json::array();
        for (const Value &b : items("dailyPicks")) {
            Json seed = Json::object();
            if (const RoonObject *sa = g.object(b["SeedAlbum"].refOid())) {
                if (sa->str("Title").empty()) {
                    complete = false;
                    continue;
                }
                seed = albumCard(g, *sa);
            } else if (const RoonObject *sp = g.object(b["SeedPerformer"].refOid())) {
                seed = personRow(g, *sp);
            }
            Json albums = Json::array();
            for (const RoonObject *a : g.resolveItems(g.object(b["DisplayAlbums"].refOid()))) {
                if (a->str("Title").empty()) {
                    complete = false;
                    continue;
                }
                albums.push_back(albumCard(g, *a));
            }
            Json box = Json::object();
            box["reason"] = b["Reason"].toJson();
            box["date"] = b["GeneratedForDate"].toJson();
            box["seed"] = std::move(seed);
            box["albums"] = std::move(albums);
            boxes.push_back(std::move(box));
        }
        h["dailyPicks"] = std::move(boxes);
        });
    }

    // New releases for you: AlbumWithExtras {Album, Review{Text, Author}}; Albums vs Singles by Album.Type.
    if (m_homeRoots.contains("newReleases")) {
        homePart("newReleases", keyOf("newReleases"), &whole, [&](bool &complete) {
        Json albums = Json::array(), singles = Json::array();
        for (const Value &x : items("newReleases")) {
            const RoonObject *a = g.object(x["Album"].refOid());
            if (!a || a->str("Title").empty()) {
                complete = false;
                continue;
            }
            Json row = albumCard(g, *a);
            row["review"] = loom::base::simplified(plainCredits(x["Review"]["Text"].toString()));
            const int type = loom::base::jint(row, "type");
            (type == 1 || type == 5 ? singles : albums).push_back(std::move(row));
        }
        Json newAlbums = Json::array(), newSingles = Json::array();
        for (size_t i = 0; i < albums.size() && i < 30; ++i)
            newAlbums.push_back(std::move(albums[i]));
        for (size_t i = 0; i < singles.size() && i < 30; ++i)
            newSingles.push_back(std::move(singles[i]));
        h["newAlbums"] = std::move(newAlbums);
        h["newSingles"] = std::move(newSingles);
        });
    }

    // Daily Mixes: Mix {PerformerMixDescription{PerformerName, Photo, Avatar, Touchstones} | GenreMixDescription}.
    if (m_homeRoots.contains("mixes")) {
        homePart("mixes", keyOf("mixes"), &whole, [&](bool &complete) {
        Json mixes = Json::array();
        for (const RoonObject *m : list("mixes")) {
            ValueMap d = m->field("PerformerMixDescription").toMap();
            const bool genre = d.empty();
            if (genre)
                d = m->field("GenreMixDescription").toMap();
            if (d.empty()) {
                complete = false;
                continue;
            }
            const std::string name = genre ? mv(d, "GenreName").toString() : mv(d, "PerformerName").toString();
            std::vector<std::string> touch;
            if (const RoonObject *tl = g.object(mv(d, "Touchstones").refOid()))
                for (const Value &t : tl->items)
                    touch.push_back(t.toString());
            std::string image;
            for (const char *f : {"Photo", "Avatar"}) {
                if (const RoonObject *im = g.object(mv(d, f).refOid())) {
                    std::string key;
                    if (imageKeyFromUrl(im->str("Url"), key)) {
                        image = key;
                        break;
                    }
                }
            }
            if (image.empty() && genre)
                if (const RoonObject *ims = g.object(mv(d, "Images").refOid()))
                    for (const RoonObject *im : g.resolveItems(ims)) {
                        std::string key;
                        if (imageKeyFromUrl(im->str("Url"), key)) {
                            image = key;
                            break;
                        }
                    }
            std::string subtitle;
            if (!touch.empty()) {
                const std::vector<std::string> first(touch.begin(), touch.begin() + std::min<size_t>(3, touch.size()));
                subtitle = std::format("Featuring {} and more", loom::base::join(first, ", "));
            }
            Json mix = Json::object();
            mix["oid"] = std::to_string(m->oid);
            mix["kind"] = "mix";
            mix["title"] = name + " Mix";
            mix["subtitle"] = subtitle;
            mix["image"] = image;
            mixes.push_back(mix);
        }
        h["mixes"] = std::move(mixes);
        });
    }

    // Playlists by Roon: Playlist {Name, CuratedBy, Images}.
    if (m_homeRoots.contains("roonPlaylists")) {
        homePart("roonPlaylists", keyOf("roonPlaylists"), &whole, [&](bool &complete) {
        Json rows = Json::array();
        for (const RoonObject *p : list("roonPlaylists")) {
            if (p->str("Name").empty()) {
                complete = false;
                continue;
            }
            Json row = Json::object();
            row["oid"] = std::to_string(p->oid);
            row["kind"] = "playlist";
            row["title"] = p->str("Name");
            row["subtitle"] = "by " + p->str("CuratedBy");
            row["image"] = firstImage(g, *p);
            rows.push_back(std::move(row));
            if (rows.size() >= 20)
                break;
        }
        h["roonPlaylists"] = std::move(rows);
        });
    }

    // Recent listening: ProfileListening {DailyPlayTimeMinutes, Dates, WeeklyPlayTimeMinutes, TotalPlayTimeMinutes}.
    if (const RoonObject *pl = g.object(rootOf("listening"))) {
        homePart("listening", keyOf("listening"), &whole, [&](bool &complete) {
        const RoonObject *daily = g.object(pl->ref("DailyPlayTimeMinutes"));
        const RoonObject *weekly = g.object(pl->ref("WeeklyPlayTimeMinutes"));
        if (!daily || !weekly) {
            complete = false;
        } else {
            Json weeks = Json::array();
            for (int w = 0; w < int(weekly->items.size()); ++w) {
                Json days = Json::array();
                for (int d = w * 7; d < std::min(int(daily->items.size()), w * 7 + 7); ++d)
                    days.push_back(daily->items.at(d).toInt());
                Json week = Json::object();
                week["minutes"] = weekly->items.at(w).toInt();
                week["days"] = std::move(days);
                weeks.push_back(std::move(week));
            }
            Json listening = Json::object();
            listening["total"] = pl->field("TotalPlayTimeMinutes").toInt();
            listening["maxWeek"] = pl->field("MaxWeeklyPlayTimeMinutes").toInt();
            listening["maxDay"] = pl->field("MaxDailyPlayTimeMinutes").toInt();
            listening["weeks"] = std::move(weeks);
            h["listening"] = std::move(listening);
        }
        });
    }

    // What you've been listening to: ProfileStats {Genres, TopPerformers, TopAlbums: HistogramItem{Value, Count minutes}}.
    if (const RoonObject *st = g.object(rootOf("stats7"))) {
        homePart("stats7", keyOf("stats7"), &whole, [&](bool &complete) {
        auto hist = [&](const std::string &field, int max) {
            Json rows = Json::array();
            const RoonObject *l = g.object(st->ref(field));
            if (!l) {
                complete = false;
                return rows;
            }
            for (const Value &hi : l->items) {
                const RoonObject *o = g.object(hi["Value"].refOid());
                if (!o || (o->str("Name").empty() && o->str("Title").empty())) {
                    complete = false;
                    continue;
                }
                Json row = Json::object();
                if (field == "TopAlbums") {
                    row = albumCard(g, *o);
                } else if (field == "TopPerformers") {
                    row = personRow(g, *o);
                } else {
                    row["title"] = o->str("Name");
                    row["key"] = o->str("Name");
                    row["oid"] = std::to_string(o->oid);
                    row["image"] = imageKeyOf(g, *o);
                }
                row["minutes"] = hi["Count"].toInt();
                rows.push_back(std::move(row));
                if (int(rows.size()) >= max)
                    break;
            }
            return rows;
        };
        Json periods = Json::array();
        if (const RoonObject *vp = g.object(st->ref("ValidPeriods")))
            for (const Value &p : vp->items)
                periods.push_back(p.toString());
        Json stats7 = Json::object();
        stats7["period"] = st->str("Period");
        stats7["periods"] = std::move(periods);
        stats7["genres"] = hist("Genres", 6);
        stats7["artists"] = hist("TopPerformers", 4);
        stats7["albums"] = hist("TopAlbums", 4);
        stats7["maxArtist"] = st->field("MaxPerformerPlayTimeMinutes").toInt();
        stats7["maxAlbum"] = st->field("MaxAlbumPlayTimeMinutes").toInt();
        h["stats7"] = std::move(stats7);
        });
    }

    // Popular local stations.
    if (m_homeRoots.contains("stations")) {
        homePart("stations", keyOf("stations"), &whole, [&](bool &complete) {
        Json rows = Json::array();
        for (const RoonObject *c : list("stations")) {
            if (c->str("Name").empty()) {
                complete = false;
                continue;
            }
            rows.push_back(stationRow(g, *c));
        }
        h["stations"] = std::move(rows);
        });
    }

    // Your recent artists.
    if (m_homeRoots.contains("recentArtists")) {
        homePart("recentArtists", keyOf("recentArtists"), &whole, [&](bool &complete) {
        Json rows = Json::array();
        for (const RoonObject *p : list("recentArtists")) {
            if (p->str("Name").empty()) {
                complete = false;
                continue;
            }
            rows.push_back(personRow(g, *p));
            if (rows.size() >= 20)
                break;
        }
        h["recentArtists"] = std::move(rows);
        });
    }

    // Genres for you: the featured cards (Performing the music of / Collaborators) with their tracks.
    homePart("featured", common, &whole, [&](bool &) {
    Json featured = Json::array();
    Json featuredRows;   // the last tracksOf's track rows: the card's "view all tracks" page (featured_*_view_all_tracks)
    auto tracksOf = [&](const ValueMap &card, Json *people) {
        std::vector<std::string> oids;
        featuredRows = Json::array();
        for (const RoonObject *t : g.resolveItems(g.object(mv(card, "Tracks").refOid()))) {
            oids.push_back(std::to_string(t->oid));
            Json row = trackRow(g, *t);
            row.erase("_incomplete");
            featuredRows.push_back(std::move(row));
            if (people && people->size() < 3) {
                const RoonObject *al = g.object(t->ref("Album"));
                const Json perf = [&] {
                    bool c = true;
                    const Json credits = creditsOf(g, *t, &c);
                    return Json(loom::base::jget(credits, "performedBy"));
                }();
                if (perf.is_array() && !perf.empty()) {
                    Json who = perf[0].is_object() ? perf[0] : Json::object();
                    who["subtitle"] = t->str("Title");
                    who["image"] = al ? imageKeyOf(g, *al) : std::string();
                    people->push_back(std::move(who));
                }
            }
        }
        return oids;
    };
    if (m_homeInline.contains("covered")) {
        const ValueMap c = m_homeInline.at("covered").toMap();
        if (const RoonObject *p = g.object(mv(c, "Performer").refOid())) {
            Json people = Json::array();
            const std::vector<std::string> tracks = tracksOf(c, &people);
            Json card = personRow(g, *p);
            card["kind"] = "covered";
            card["label"] = "Performing the music of";
            card["tracks"] = tracks;
            card["trackRows"] = std::move(featuredRows);
            card["people"] = std::move(people);
            featured.push_back(std::move(card));
        }
    }
    if (m_homeInline.contains("collaboration")) {
        const ValueMap c = m_homeInline.at("collaboration").toMap();
        std::vector<std::string> names;
        Json who = Json::array();
        for (const RoonObject *p : g.resolveItems(g.object(mv(c, "Performers").refOid()))) {
            names.push_back(performerName(*p));
            who.push_back(personRow(g, *p));
        }
        if (!names.empty()) {
            // The card's all-caps header "Collaborators" (componentlibrary.broo:34389-34391, home's copy verified) over Roon's
            // translate_more_from_x of every performer (LiveHomeMore2.cpp).
            Json card = Json::object();
            card["kind"] = "collaboration";
            card["label"] = "Collaborators";
            card["title"] = moreFromNames(names);
            card["people"] = std::move(who);
            card["tracks"] = tracksOf(c, nullptr);
            card["trackRows"] = std::move(featuredRows);
            featured.push_back(std::move(card));
        }
    }
    h["featured"] = std::move(featured);
    });
    buildHomeMore(h, &whole);   // recents of every kind, Daily Picks boxes, donut, genres for you ... (LiveHomeMore2.cpp)
    m_roon.props().merge("home", std::move(h));
    if (m_homeUnfinished && !m_homeBuild.isActive())
        m_homeBuild.start();
    return whole;
}

// My playlists: the Playlists service's AllPlaylists and AllPlaylistFolders.
void LiveSource2::publishPlaylists()
{
    const ObjectGraph &g = m_session->graph();
    const RoonObject *svc = g.first("Playlists");
    const RoonObject *rootFolder = svc ? g.object(svc->ref("RootFolder")) : nullptr;
    const std::string rootFolderHex = rootFolder ? hexOf(rootFolder->field("PlaylistFolderId")) : std::string();
    Json folders = Json::array();
    for (const RoonObject *f : g.resolveItems(svc ? g.object(svc->ref("AllPlaylistFolders")) : nullptr)) {
        if (f->field("IsDeleted").toBool())
            continue;
        const std::string fid = hexOf(f->field("PlaylistFolderId"));
        if (fid.empty() || fid == rootFolderHex)
            continue;
        const int ftype = f->field("FolderType").toInt();
        const int count = f->field("TotalPlaylistCount").toInt();
        // Custom(0), Profile(1), Shared(2), Tidal(5) always shown when present; Imported(3)/ITunes(4)/Qobuz(6)/KKBox(7) when non-empty.
        if (ftype != 0 && ftype != 1 && ftype != 2 && ftype != 5 && count <= 0)
            continue;
        const RoonObject *parentObj = g.object(f->ref("Parent"));
        std::string parentHex = parentObj ? hexOf(parentObj->field("PlaylistFolderId")) : std::string();
        if (parentHex == rootFolderHex)
            parentHex.clear();
        Json folder = Json::object();
        folder["id"] = fid;
        folder["name"] = loom::base::trimmed(f->str("Name"));
        folder["folderType"] = ftype;
        folder["count"] = count;
        folder["parentId"] = parentHex;
        folder["custom"] = ftype == 0;
        folder["tidal"] = ftype == 5;
        // PlaylistFolder.is_roon_folder (Custom, Profile or Shared), and dialog_delete_folder's "This folder contains N
        // playlists and M subfolders.": get_all_sub_playlists / get_all_sub_folders (brooexposure_BROKERPlaylistFolder,
        // breadth-first over Children; the playlists of the folder itself count, the folder itself does not).
        folder["isRoonFolder"] = ftype == 0 || ftype == 1 || ftype == 2;
        {
            int subPlaylists = 0, subFolders = 0;
            std::vector<const RoonObject *> queue{f};
            std::set<uint64_t> seen{f->oid};
            for (size_t i = 0; i < queue.size(); ++i) {
                if (i > 0)
                    ++subFolders;
                const RoonObject *pls = g.object(queue[i]->ref("Playlists"));
                subPlaylists += pls ? int(pls->items.size()) : 0;
                for (const RoonObject *c : g.resolveItems(g.object(queue[i]->ref("Children"))))
                    if (seen.insert(c->oid).second)
                        queue.push_back(c);
            }
            folder["subPlaylists"] = subPlaylists;
            folder["subFolders"] = subFolders;
        }
        folders.push_back(folder);
    }
    // Playlists.SupportsPlaylistCoverImages: Roon only shows a playlist's own CoverImage when the Core supports them
    // (brooexposure_BROKERPlaylist.property_get_cover_image).
    const bool coverImages = svc && svc->field("SupportsPlaylistCoverImages").toBool();
    Json rows = Json::array();
    for (const RoonObject *p : g.resolveItems(svc ? g.object(svc->ref("AllPlaylists")) : nullptr)) {
        if (p->str("Name").empty())
            continue;
        std::string image;
        for (const RoonObject *im : g.resolveItems(g.object(p->ref("Images")))) {
            std::string key;
            if (imageKeyFromUrl(im->str("Url"), key)) {
                image = key;
                break;
            }
        }
        const int tracks = p->field("TrackCount").toInt() > 0 ? p->field("TrackCount").toInt() : p->field("ItemCount").toInt();
        const int64_t length = p->field("LengthSeconds").toLongLong();
        // PlaylistType (catalog): Sooloos 5 and Smart 15 are Roon's own and editable; TIDAL,
        // Qobuz, iTunes... are not ("You can't make changes to TIDAL playlists.").
        const int type = p->field("Type").toInt();
        const std::string name = loom::base::trimmed(p->str("Name"));
        std::string folderHex = hexOf(p->field("PlaylistFolderId"));
        if (folderHex == rootFolderHex)
            folderHex.clear();
        const uint64_t ownerOid = p->ref("Profile");
        Json row = Json::object();
        row["key"] = hexOf(p->field("PlaylistId"));
        row["oid"] = std::to_string(p->oid);
        row["title"] = name;
        row["sortKey"] = p->str("SortKey").empty() ? loom::base::toLowerUnicode(name) : p->str("SortKey");
        row["subtitle"] = playlistSubtitle(tracks, length);
        row["smart"] = type == 15;
        row["image"] = image;
        row["tracks"] = tracks;
        row["length"] = length;
        // .NET DateTime.ToBinary: the top two bits are the Kind, the rest ticks.
        row["modified"] = int64_t(p->field("ModificationTime").toULongLong() & 0x3fffffffffffffffULL);
        row["deletable"] = p->field("IsDeletable").toBool();
        row["editable"] = !p->field("IsReadOnly").toBool() && (type == 5 || type == 15);
        row["folderId"] = folderHex;
        row["owner"] = ownerOid ? std::to_string(ownerOid) : std::string();
        // The playlist cell (componentlibrary.broo:35121-35174): the custom cover when there is one; else one image when
        // `images` has exactly one, else the four-quarter collage of images[0..3] (generic_album for the missing ones).
        {
            Json images = Json::array();
            size_t count = 0;
            for (const RoonObject *im : g.resolveItems(g.object(p->ref("Images")))) {
                ++count;
                std::string key;
                if (images.size() < 4 && imageKeyFromUrl(im->str("Url"), key))
                    images.push_back(key);
            }
            std::string cover;
            if (coverImages)
                if (const RoonObject *ci = g.object(p->ref("CoverImage")))
                    imageKeyFromUrl(ci->str("Url"), cover);
            row["images"] = images;
            row["coverImage"] = cover;
            row["hasCustomCover"] = !cover.empty();
            row["collage"] = cover.empty() && count != 1;
        }
        // The shared mark (matter_global_icon: no owning profile) and the streaming type icon (streaming_service_name).
        row["shared"] = !ownerOid;
        row["playlistType"] = type;
        row["service"] = type == 10 ? std::string("TIDAL") : type == 12 ? std::string("Qobuz") : type == 14 ? std::string("KKBOX") : std::string();
        rows.push_back(row);
    }
    m_roon.setPlaylistFolders(folders);
    m_roon.setPlaylistRows(rows);
    // PlaylistBrowser.ErrorLoading MissingLibrary (no RootDirectory): Roon's playlist browser then says "An error has
    // occurred." (componentlibrary.broo:35104). FolderDeleted is the frontend's (the open folder id is gone from
    // playlistFolders); the streaming sign-in states are account (excluded).
    m_roon.props().set("playlistsError", Json(svc && rootFolder ? std::string() : std::string("MissingLibrary")));
    reopenPlaylist();
}

void LiveSource2::followZone()
{
    if (!m_session || m_session->state() != Session::State::Ready)
        return;
    const ObjectGraph &g = m_session->graph();
    const std::string wanted = m_roon.currentZoneId();
    const RoonObject *zone = nullptr;
    for (const RoonObject *z : liveZones())
        if (hexOf(z->field("ZoneId")) == wanted) {
            zone = z;
            break;
        }
    // While a live radio channel or an audio input plays, the Zone still names the queue's track: it isn't what plays.
    uint64_t track = 0;
    if (zone && zone->field("Mode").toInt() == 0) {   // ZoneMode Track
        const RoonObject *np = g.object(zone->ref("NowPlaying"));
        for (const RoonObject *tt : g.resolveItems(np ? g.object(np->ref("Tracks")) : nullptr))
            if (tt->field("IsCurrent").toBool() || !track)
                track = tt->ref("Track");
    }
    // Zone settings mirror (name, crossfade, volume leveling, sleep timer) from the internal Zone.
    if (zone) {
        Json zs = Json::object();
        zs["name"] = zone->str("Name");
        zs["crossfade"] = zone->field("CrossFade").toInt();
        zs["leveling"] = zone->field("VolumeLeveling").toInt();
        zs["sleepOn"] = zone->field("IsSleepTimerEnabled").toBool();
        zs["sleepMinutes"] = zone->field("SleepTimerDurationMinutes").toInt();
        const int64_t exp = zone->field("SleepTimerExpiration").toLongLong();
        if (exp)
            zs["sleepUntil"] = loom::base::dateTimeToJsonString(loom::base::fromDotnetTicks(exp));
        // dialog_zone_timer / dialog_zone_settings (loomd2): the timer pending at the track's end, volume leveling's target
        // and unknown-loudness rows, and whether the Crossfade row shows (broker.settings.analysis_supported).
        zs["sleepPendingAtTrackEnd"] = zone->field("SleepTimerPendingAtTrackEnd").toBool();
        zs["supportsLevelingTarget"] = zone->field("SupportsVolumeLevelingTargetLevel").toBool();
        zs["levelingTarget"] = zone->field("VolumeLevelingTargetLevel").toDouble();
        zs["supportsLevelingDefault"] = zone->field("SupportsVolumeLevelingDefaultAdjustment").toBool();
        zs["levelingDefault"] = zone->field("VolumeLevelingDefaultAdjustment").toDouble();
        const RoonObject *brokerObj = g.object(m_session->serviceOid("Broker"));
        const RoonObject *settingsObj = brokerObj ? g.object(brokerObj->ref("Settings")) : nullptr;
        zs["analysisSupported"] = settingsObj && settingsObj->field("AnalysisSupported").toBool();
        m_roon.setZoneSettings(zs);
    }
    // Links and credits for the player bar and Now Playing; re-published as people load.
    if (const RoonObject *t = track ? g.object(track) : nullptr) {
        bool complete = true;
        Json info = creditsOf(g, *t, &complete);
        if (!info.is_object())
            info = Json::object();
        const RoonObject *album = g.object(t->ref("Album"));
        info["oid"] = std::to_string(track);
        info["trackKey"] = std::to_string(t->field("TrackId").toULongLong());
        info["albumKey"] = album ? std::to_string(album->field("AlbumId").toULongLong()) : std::string();
        info["albumTitle"] = album ? albumTitle(*album) : std::string();
        info["format"] = t->str("Format");
        info["favorite"] = profileFlag(t->field("IsFavorite"), m_session->profileId());
        info["banned"] = profileFlag(t->field("IsBanned"), m_session->profileId());   // the heart's ban state
        // Now Playing's other pages: the artist (Roon's MainPerformer credit, else the first
        // performer), the album review and the composition text. Loaded once per track/artist
        // while the page is open; followZone runs every second, so the answers are kept in
        // m_npExtra and put back into each rebuilt info.
        if (m_npDetails) {
            const Json mainPerformers = loom::base::jget(info, "mainPerformers");
            const bool mainEmpty = !mainPerformers.is_array() || mainPerformers.empty();
            const Json performers = mainEmpty ? loom::base::jget(info, "performedBy") : mainPerformers;
            // The Bio page's performer: np.bioperformers[np.bioindex] once known (LiveNpEssentials2.cpp).
            loadNowPlayingDetails(track, NpEssentialsImpl::bioArtistKey(*this, track, loom::base::jstr(loom::base::jat(performers, 0), "key")));
        }
        if (m_npDetailsTrack == track)
            for (auto it = m_npExtra.begin(); it != m_npExtra.end(); ++it)
                info[it.key()] = it.value();
        m_roon.setNowPlayingInfo(info);
        m_npIncomplete = !complete;
    } else {
        if (m_npDetailsTrack)
            loadNowPlayingDetails(0, NpEssentialsImpl::bioArtistKey(*this, 0, {}));
        m_roon.setNowPlayingInfo(Json::object());
        m_npIncomplete = false;
    }
    if (track == m_lyricsTrack)
        return;
    if (m_lyricsTrack)
        m_session->release(m_lyricsTrack);
    m_lyricsTrack = track;
    if (!track) {
        m_roon.clearLyricsData();
        return;
    }
    m_session->retain(track);
    const RoonObject *t = g.object(track);
    const RoonObject *album = t ? g.object(t->ref("Album")) : nullptr;
    Controller::LyricsQuery q;
    q.title = t ? t->str("Title") : std::string();
    q.artist = album ? plainCredits(album->str("PerformedBy")) : std::string();
    q.album = album ? album->str("Title") : std::string();
    q.durationSeconds = t ? t->field("LengthSeconds").toInt() : 0;
    const auto life = m_life.guard();
    m_roon.requestLyrics(q, [this, life, track] {
        if (!life || !m_session || m_lyricsTrack != track)
            return;
        m_session->call(m_session->serviceOid("Library"), "Library", "GetLyrics", {"TrackBase", "ResultCallback<Lyrics>"},
                        Args().ref(track).data(), [this, life, track](const CallResult &r) {
            if (!life || m_lyricsTrack != track)
                return;
            if (!r.success) {   // NotFound: Roon has no lyrics for this track either
                m_roon.clearLyricsData();
                return;
            }
            const ValueMap m = m_session->graph().decodeReturnValue(r.payload).toMap();
            const std::string lrc = mv(m, "LRC").toString();
            m_roon.setLyricsData(lrc, mv(m, "Text").toString(), "Roon");
            // win_lyrics: " - <author> (<publisher>)" under the text (loomd2: prop lyricsCredit).
            m_roon.props().set("lyricsCredit", Json{{"trackOid", std::to_string(track)}, {"author", mv(m, "Author").toString()},
                                                    {"publisher", mv(m, "Publisher").toString()}});
            // Handoff Roon's internal LRC to DMS's lyrics-provider.js so DMS doesn't need
            // a separate display_zone extension when DuxRoon is running.
            if (!loom::base::trimmed(lrc).empty()) {
                const Json np = m_roon.nowPlaying();
                const std::string dir = loom::base::paths::cacheHome() + "/DankMaterialShell/plugins/roon/lyrics";
                loom::base::mkpath(dir);
                Json obj = Json::object();
                obj["pid"] = int64_t(getpid());
                obj["title"] = loom::base::jstr(np, "title");
                obj["artist"] = loom::base::jstr(np, "artist");
                obj["length"] = loom::base::jdouble(np, "length");
                obj["lrc"] = lrc;
                loom::base::writeFileAtomic(dir + "/loom-state.json", loom::base::dumpJsonQtCompact(obj));
            }
        });
    });
}

void LiveSource2::updateServices()
{
    // Sooloos.Broker.Api.LoginStatus: 4 = LoginSucceeded.
    Json services = Json::array();
    const ObjectGraph &g = m_session->graph();
    const std::vector<std::pair<std::string, std::string>> known = {{"Tidal", "TIDAL"}, {"Qobuz", "Qobuz"}, {"KKBox", "KKBOX"}, {"Nugs", "nugs"}};
    for (const auto &[type, name] : known) {
        const RoonObject *o = g.first(type);
        // nugs also needs an account that can stream (IsStreamingCapable / HasValidSubscription).
        if (type == "Nugs" && o && !o->field("IsStreamingCapable").toBool() && !o->field("HasValidSubscription").toBool())
            continue;
        if (o && o->field("LoginStatus").toInt() == 4) {
            Json s = Json::object();
            s["id"] = loom::base::toLowerAscii(type);
            s["name"] = name;
            services.push_back(s);
        }
    }
    if (services != m_roon.services())
        m_roon.setServices(services);
    // Shelves a page asked for before the service was signed in and loaded.
    const std::map<std::string, Json> pending = std::exchange(m_pendingShelves, {});
    for (const auto &[key, a] : pending)
        loadShelf(a);   // parks itself again if its service still isn't there
}

// A streaming shelf: <Service>::<method>(int offset, int count, cb<PartialList<T>>), the
// TIDAL genre/mood ones with the TidalGenre/TidalMood struct first, GetGenres/GetMoods
// (cb<IList<TidalGenre|TidalMood>>). Sections and methods follow Roon's desktoptidal.broo;
// every call verified read-only with tools/callprobe (2026-11-26). args: service, method,
// key, kind ("genre"|"mood") + name + path for the genre/mood shelves, more (next page).
void LiveSource2::loadShelf(const Json &a)
{
    const std::string service = loom::base::jstr(a, "service");
    const std::string method = loom::base::jstr(a, "method");
    const std::string key = loom::base::jstr(a, "key");
    const std::string type = service == "tidal" ? "Tidal" : service == "kkbox" ? "KKBox" : service == "nugs" ? "Nugs" : "Qobuz";
    if (key.empty())
        return;
    const bool ready = m_session && m_session->state() == Session::State::Ready;
    const RoonObject *svcObj = ready ? m_session->graph().first(type) : nullptr;
    if (!svcObj || svcObj->field("LoginStatus").toInt() != 4) {
        // A page asked before the link (or the service) was up: answer it once it is
        // (updateServices replays these).
        if (!loom::base::jbool(a, "more")) {
            m_pendingShelves[key] = a;
            m_roon.shelfModel(key)->setLoading(true);
        }
        return;
    }
    const uint64_t svc = svcObj->oid;
    if (loadCatalogShelf(a))   // the nugs pages that aren't (int offset, int count) shelves (LiveCatalog2.cpp)
        return;
    const bool more = loom::base::jbool(a, "more");
    auto retainedSize = [this](const std::string &k) -> int64_t {
        const auto it = m_shelfRetained.find(k);
        return it == m_shelfRetained.end() ? 0 : int64_t(it->second.size());
    };
    auto shelfTotal = [this](const std::string &k) -> int {
        const auto it = m_shelfTotal.find(k);
        return it == m_shelfTotal.end() ? 0 : it->second;
    };
    auto shelfGen = [this](const std::string &k) -> int {
        const auto it = m_shelfGen.find(k);
        return it == m_shelfGen.end() ? 0 : it->second;
    };
    if (more && (m_shelfLoading.contains(key) || retainedSize(key) >= shelfTotal(key)))
        return;
    const int offset = more ? int(retainedSize(key)) : 0;
    const int gen = more ? shelfGen(key) : ++m_shelfGen[key];
    // Roon's services answer up to 100 per call. `count` (1..100) sets the first page's size: Roon's Home asks Qobuz's
    // GetAllEditorPickPlaylists and TIDAL's GetRecommendedPlaylists for 30 (home.broo:2270, 2290).
    const int kPage = !more && loom::base::jint(a, "count") > 0 ? std::min(loom::base::jint(a, "count"), 100) : 50;
    // Qobuz / KKBOX / nugs / TIDAL: the shelf table (intern/GapCalls.h) names each method's element type and, for Qobuz, the
    // genre filter (a comma separated list of Qobuz genre ids in `path`; none = "All genres").
    const bool tidal = type == "Tidal";
    const std::string by = loom::base::jstr(a, "kind");   // genre / mood shelves
    // TIDAL's (int, int) shelves are in the table too (the element type from TypeDirectory, the same call bytes); its
    // genre / mood shelves and GetGenres / GetMoods are built below.
    const auto spec = tidal && (by == "genre" || by == "mood") ? std::optional<calls::ShelfSpec>() : calls::shelfSpec(type, method);
    const bool qobuzGenres = type == "Qobuz" && method == "GetGenres";
    if (!tidal && !spec && !qobuzGenres)
        return;
    const bool lists = tidal ? (method == "GetGenres" || method == "GetMoods") : qobuzGenres;
    std::string of = "AlbumLite";
    if (loom::base::contains(method, "Playlists") || loom::base::contains(method, "Mixes"))
        of = "Playlist";
    else if (loom::base::contains(method, "Artists"))
        of = "PerformerLite";
    else if (loom::base::contains(method, "Tracks"))
        of = "TrackLite";
    if (spec)
        of = spec->element;
    std::vector<std::string> params;
    Bytes args;
    if (qobuzGenres) {
        const Call c = calls::qobuzGenres(loom::base::jstr(a, "parent"));
        params = c.types;
        args = c.args;
    } else if (spec) {
        const std::vector<std::string> genres = loom::base::split(loom::base::jstr(a, "path"), ',', true);
        const Call c = calls::shelfCall(*spec, offset, kPage, genres);
        params = c.types;
        args = c.args;
    } else if (lists) {
        params.push_back(std::format("ResultCallback<IList<{}{}>>", type, method == "GetGenres" ? "Genre" : "Mood"));
    } else {
        if (by == "genre" || by == "mood") {
            const std::string structType = type + (by == "genre" ? "Genre" : "Mood");
            params.push_back(structType);
            args += buildStruct(m_session->remoting(), "Sooloos.Broker.Api." + structType,
                                {{"Name", Value(loom::base::jstr(a, "name"))}, {"Path", Value(loom::base::jstr(a, "path"))}});
        }
        params.push_back("int");
        params.push_back("int");
        params.push_back(std::format("ResultCallback<PartialList<{}>>", of));
        args += Args().integer(offset).integer(kPage).data();
    }
    m_shelfLoading.insert(key);
    m_roon.shelfModel(key)->setLoading(true);
    const std::string rowKind = method == "GetMoods" ? "mood" : "genre";
    const auto life = m_life.guard();
    m_session->call(svc, type, method, params, args, [this, life, key, of, lists, gen, offset, rowKind, type, method, kPage](const CallResult &r) {
        if (!life || !m_session)
            return;
        {
            const auto cur = m_shelfGen.find(key);
            if ((cur == m_shelfGen.end() ? 0 : cur->second) != gen)
                return;   // a reload superseded this answer
        }
        m_shelfLoading.erase(key);
        RowModel *model = m_roon.shelfModel(key);
        model->setLoading(false);
        if (!r.success) {
            loom::base::logWarning("loomd: {}: {}", key, r.status);
            if (offset == 0)
                model->setTotal(model->count());
            // Roon: "Error loading content" in the shelf's place; TIDAL's favourite artists "Failed to load aritists" (sic),
            // Qobuz's "Failed to load artists" (desktopqobuz.broo:694).
            setModelStatus("shelf:" + key, r.status, type == "Tidal" && method == "GetFavoriteArtists" ? "Failed to load aritists"
                                                     : type == "Qobuz" && method == "GetFavoriteArtists" ? "Failed to load artists"
                                                                                                         : "Error loading content");
            return;
        }
        clearModelStatus("shelf:" + key);
        ObjectGraph &g = m_session->graph();
        if (lists) {
            Json rows = decodeNamedList(g, r.payload);
            if (!rows.is_array())
                rows = Json::array();
            for (Json &row : rows) {
                if (!row.is_object())
                    row = Json::object();
                row["kind"] = rowKind;
            }
            model->setRows(rows);
            model->setTotal(int(rows.size()));
            return;
        }
        const Value v = g.decodeReturnValue(r.payload);
        ValueMap root;
        if (v.isRef()) {
            if (const RoonObject *o = g.object(v.refOid()))
                for (const auto &[field, value] : o->fields)
                    root[field] = value;
        } else {
            root = v.toMap();
        }
        std::vector<uint64_t> refs;
        const Value items = mv(root, "Items");
        if (items.isRef()) {
            if (const RoonObject *list = g.object(items.refOid()))
                for (const RoonObject *o : g.resolveItems(list))
                    refs.push_back(o->oid);
        } else if (items.isBytes() && of == "NugsArtist") {
            // PartialList<NugsArtist>: inline {ArtistId, NumShows, NumAlbums, ArtistName, Artist} structs; the shelf shows the PerformerLite.
            for (const Value &entry : g.decodeInlineList(items.toByteArray())) {
                const Value &ar = entry["Artist"];
                if (ar.isRef() && ar.refOid()) {
                    refs.push_back(ar.refOid());
                    m_nugsShows[ar.refOid()] = {entry["NumShows"].toInt(), entry["NumAlbums"].toInt()};   // "N shows" (LiveCatalog2.cpp)
                }
            }
        } else if (items.isBytes()) {
            const Bytes blob = items.toByteArray();
            BinaryReader rd(blob);
            const uint32_t n = rd.flexInt();
            for (uint32_t i = 0; i < n && rd.ok(); ++i)
                refs.push_back(rd.flexLong());
        }
        for (uint64_t oid : refs)
            m_session->retain(oid);
        std::vector<uint64_t> &kept = m_shelfRetained[key];
        if (offset == 0) {
            for (uint64_t oid : kept)
                m_session->release(oid);
            kept = refs;
        } else {
            kept.insert(kept.end(), refs.begin(), refs.end());
        }
        // TotalCount is absent on an empty shelf; a short page also means the end.
        const Value tc = mv(root, "TotalCount");
        int total = tc.isValid() ? tc.toInt() : int(kept.size());
        if (int(refs.size()) < kPage)
            total = std::min(total, int(kept.size()));
        m_shelfTotal[key] = total;
        const std::string rowOf = of == "NugsArtist" ? std::string("PerformerLite") : of;
        auto fill = [this, life, key, rowOf, gen] {
            const std::string &of = rowOf;
            if (!life || !m_session)
                return true;
            {
                const auto cur = m_shelfGen.find(key);
                if ((cur == m_shelfGen.end() ? 0 : cur->second) != gen)
                    return true;
            }
            const ObjectGraph &g = m_session->graph();
            Json rows = Json::array();
            bool complete = true;
            const auto keptIt = m_shelfRetained.find(key);
            static const std::vector<uint64_t> noOids;
            for (uint64_t oid : keptIt == m_shelfRetained.end() ? noOids : keptIt->second) {
                const RoonObject *o = g.object(oid);
                if (!o || !o->loaded || !hasName(*o)) {
                    complete = false;
                    continue;
                }
                const int source = o->field("ContentSource").toInt();   // MediaSource flags
                if (of == "AlbumLite") {
                    Json row = albumCard(g, *o);
                    row["explicit"] = o->field("ContainsExplicitContent").toBool();
                    row["tidal"] = bool(source & 0x80);
                    row["inLibrary"] = bool(source & 0x01) || o->field("LibraryAlbumId").toULongLong() != 0;
                    rows.push_back(row);
                } else if (of == "PerformerLite") {
                    Json row = artistRow(g, *o);
                    row["kind"] = "artist";
                    const Json nameValue = loom::base::jget(row, "name");
                    row["title"] = nameValue;
                    if (const auto it = m_nugsShows.find(oid); it != m_nugsShows.end()) {   // nugs artists: NumShows, NumAlbums
                        row["shows"] = it->second.first;
                        row["albums"] = it->second.second;
                        row["showsText"] = it->second.first == 1 ? std::string("1 show") : std::format("{} shows", it->second.first);
                    }
                    rows.push_back(row);
                } else if (of == "TrackLite") {
                    const Json t = trackRow(g, *o);
                    if (t.is_object() && t.contains("_incomplete"))
                        complete = false;
                    std::string artistKey;
                    if (const RoonObject *album = g.object(o->ref("Album")))
                        for (const RoonObject *p : g.resolveItems(g.object(album->ref("MainPerformers"))))
                            if (p->field("PerformerId").toULongLong()) {
                                artistKey = std::to_string(p->field("PerformerId").toULongLong());
                                break;
                            }
                    Json row = Json::object();
                    row["kind"] = "track";
                    row["key"] = loom::base::jget(t, "key");
                    row["oid"] = loom::base::jget(t, "oid");
                    row["title"] = loom::base::jget(t, "title");
                    row["artist"] = loom::base::jget(t, "subtitle");
                    row["artistKey"] = artistKey;
                    row["album"] = loom::base::jget(t, "detail");
                    row["albumKey"] = loom::base::jget(t, "albumKey");
                    row["length"] = loom::base::jget(t, "trailing");
                    row["image"] = loom::base::jget(t, "image");
                    row["explicit"] = o->field("ContainsExplicitContent").toBool();
                    row["tidal"] = bool(source & 0x80);
                    row["inLibrary"] = bool(source & 0x01) || o->field("LibraryTrackId").toULongLong() != 0;
                    rows.push_back(row);
                } else if (of == "Playlist") {
                    // Library images are broker:///image/<key> on the Core; streaming
                    // playlists point at the service's own http(s) image URLs.
                    const RoonObject *images = g.object(o->ref("Images"));
                    std::string image;
                    for (const RoonObject *im : g.resolveItems(images)) {
                        const std::string url = im->str("Url");
                        std::string imageKey;
                        if (imageKeyFromUrl(url, imageKey)) {
                            image = imageKey;
                            break;
                        }
                        if (url.starts_with("http://") || url.starts_with("https://")) {
                            image = "https://" + url.substr(url.find("://") + 3);
                            break;
                        }
                    }
                    if (image.empty() && images && images->count > 0)
                        complete = false;   // image objects can land a batch later; refill then
                    // Mix cards: "A, B, C, and more" from SampleArtistNames (Roon's tidal_mix_card).
                    std::vector<std::string> sample;
                    if (const RoonObject *names = g.object(o->ref("SampleArtistNames")))
                        for (const Value &n : names->items)
                            if (n.isString() && !n.toString().empty())
                                sample.push_back(n.toString());
                    const std::vector<std::string> firstThree(sample.begin(), sample.begin() + std::min<size_t>(3, sample.size()));
                    std::string sampleLine = loom::base::join(firstThree, ", ");
                    if (sample.size() > 3)
                        sampleLine += ", and more";
                    const int tracks = o->field("ItemCount").toInt();
                    Json row = Json::object();
                    row["kind"] = "playlist";
                    row["oid"] = std::to_string(o->oid);
                    row["key"] = hexOf(o->field("PlaylistId"));
                    row["title"] = loom::base::trimmed(o->str("Name"));
                    row["artist"] = tracks ? std::format("{} tracks", tracks) : std::string();
                    row["subtitle"] = sampleLine;
                    row["image"] = image;
                    row["tidal"] = bool(source & 0x80) || (o->field("Source").toInt() & 0x80) != 0;
                    rows.push_back(row);
                }
            }
            RowModel *m = m_roon.shelfModel(key);
            m->setRows(rows);
            const auto totalIt = m_shelfTotal.find(key);
            m->setTotal(std::max(int(rows.size()), totalIt == m_shelfTotal.end() ? 0 : totalIt->second));
            return complete;
        };
        // Item objects stream in after the answer; refill on the next batches.
        fillUntilFlushed(m_session->graph(), life, fill, 0);
    }, 30000);
}

void LiveSource2::onClosed(const std::string &reason)
{
    loom::base::logWarning("loomd: internal link closed: {}", reason);
    m_roon.setInternalLink("offline");
    dropSession();
    publishCorePrefs();
    resetAccountState();
    m_coreSettingsTimer.start();
    scheduleRetry();
}

// The connection goes and every object with it. The Core numbers its objects anew on the next one: a number kept from this one would
// be released, read or played there as whatever has it by then. The pages that are open are asked for again (loadPages).
void LiveSource2::dropSession()
{
    if (!m_session)
        return;
    // A playlist is opened by its object: the next session finds it by its own id.
    if (const RoonObject *p = m_playlistOid ? m_session->graph().object(m_playlistOid) : nullptr)
        m_playlistId = loom::base::toHex(p->field("PlaylistId").toByteArray());
    for (uint64_t *o : {&m_playlistOid, &m_albumOid, &m_albumImagesHeld, &m_artistOid, &m_artistFull, &m_artistWorksBrowser, &m_artistLibraryWorks,
                        &m_workOid, &m_workFull, &m_workBrowser, &m_genreOid, &m_genreEditOid, &m_tagOid, &m_folderOid, &m_searchRoot, &m_recentsRoot,
                        &m_radioStationOid, &m_radioCategoryOid, &m_shareCardOid, &m_dspConfigOid, &m_dspEndpointOid})
        *o = 0;
    for (std::vector<uint64_t> *held : {&m_selectionHeld, &m_mergeHeld, &m_storageHeld})
        held->clear();
    m_albumConn.disconnect();
    m_playlistWait.stop();
    // Shelf items were this session's objects: every shelf asks again on its next showing.
    m_shelfRetained.clear();
    m_shelfTotal.clear();
    m_shelfLoading.clear();
    m_roon.refreshShelves();
    m_searchWatch.clear();
    m_searchParts.clear();
    m_recentsLoading = false;
    m_recentsWatch.clear();
    m_recentItems.clear();
    m_genreName.clear();   // the next session asks for the genre again
    m_listRoots.clear();
    // Home stays on the screen until the next session's answers are there.
    ++m_homeGen;
    m_homeConn.disconnect();
    m_homeWatching = false;
    m_homeRoots.clear();
    m_homeInline.clear();
    m_homeParts.clear();
    resetGapState();
    dropFocus();
    dropDiscography();   // LiveDiscography2.cpp
    m_sessionConns.clear();
    m_loop.deleteLater(std::move(m_session));
    dropZones();
}

void LiveSource2::scheduleRetry()
{
    const int n = int(std::size(kRetryMs));
    m_retry.start(kRetryMs[std::min(m_attempt, n - 1)]);
    ++m_attempt;
}

} // namespace loom::daemon2
