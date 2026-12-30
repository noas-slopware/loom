// LiveSource.cpp lines 6228-7070 without Qt: unified search, recent searches, the album page.
#include "LiveSource2.h"
#include "LiveRows2.h"

#include "daemon2/Ipc.h"

#include "roon2/intern/ProfileData.h"

#include "base/Strings.h"
#include "base/System.h"

#include <unordered_map>
#include <algorithm>
#include <format>
#include <iterator>

namespace loom::daemon2 {
using namespace loom::intern2;
using namespace loom::daemon2::live;
using loom::base::Bytes;
using loom::base::Json;
using loom::base::jbool;
using loom::base::jget;
using loom::base::jhas;
using loom::base::jint;
using loom::base::jstr;
using loom::base::juint64;

namespace live {

// MediaSource flags (Roon.Broker.Api.MediaSource): Local = 1 is "in the library".
bool inLibrary(const RoonObject &o)
{
    return (o.field("Source").toInt() & 1) != 0;
}

std::string sourceName(const RoonObject &o)
{
    const int s = o.field("Source").toInt();
    if (s & 1) return "library";
    if (s & 0x80) return "tidal";
    if (s & 0x100) return "qobuz";
    if (s & 0x800) return "kkbox";
    if (s & 0x1000) return "nugs";
    return {};
}

} // namespace live

namespace {
// Qt compared QVariant(map.value("key")) with the album key QString: an absent key never equals.
bool albumKeyIs(const Json &album, const std::string &key)
{
    return jhas(album, "key") && jstr(album, "key") == key;
}
} // namespace

// Rows for search results and recent searches. `watch` collects every oid the rows read, so a
// change to any of them (or the arrival of one still missing) rebuilds the page.
struct LiveSource2::ResultRows {
    const ObjectGraph &g;
    std::set<uint64_t> &watch;

    const RoonObject *get(uint64_t oid) const
    {
        if (!oid)
            return nullptr;
        watch.insert(oid);
        const RoonObject *o = g.object(oid);
        return o && (o->loaded || o->isCollection) ? o : nullptr;
    }
    std::vector<const RoonObject *> items(uint64_t list) const
    {
        std::vector<const RoonObject *> out;
        if (const RoonObject *l = get(list))
            for (const Value &v : l->items)
                if (const RoonObject *o = get(v.refOid()))
                    out.push_back(o);
        return out;
    }
    // The objects a row reads besides its own fields: album, art, format, composers.
    void refs(const RoonObject &o) const
    {
        for (const char *f : {"Album", "Image", "Avatar", "Photo", "AlbumFormat", "CoverImage"})
            if (const RoonObject *x = get(o.ref(f)))
                refs(*x);
        for (const char *f : {"Composers", "Images"})
            items(o.ref(f));
    }
    Json person(const RoonObject &p, const std::string &kind) const
    {
        refs(p);
        Json r = artistRow(g, p);
        r["kind"] = kind;
        const Json name = jget(r, "name");
        r["title"] = name;
        r["lib"] = inLibrary(p);
        return r;
    }
    Json album(const RoonObject &a) const
    {
        refs(a);
        Json r = albumRow(g, a);
        r["kind"] = "album";
        const Json artist = jget(r, "artist");
        r["subtitle"] = artist;
        r["lib"] = inLibrary(a);
        return r;
    }
    Json track(const RoonObject &t) const
    {
        refs(t);
        Json r = trackRow(g, t);
        r.erase("_incomplete");
        r["lib"] = inLibrary(t);
        return r;
    }
    Json work(const RoonObject &w) const
    {
        refs(w);
        Json r = workRow(g, w);
        // "Composed by <name>" links the first composer (Roon's composition card).
        for (const RoonObject *c : items(w.ref("Composers")))
            if (!c->str("Name").empty()) {
                r["composerKey"] = std::to_string(c->field("PerformerId").toULongLong());
                break;
            }
        r["lib"] = inLibrary(w);
        return r;
    }
    Json playlist(const RoonObject &p) const
    {
        refs(p);
        std::string image = firstImage(g, p);
        if (image.empty())
            image = imageKeyOf(g, p, "CoverImage");
        const int tracks = p.field("TrackCount").toInt() > 0 ? p.field("TrackCount").toInt() : p.field("ItemCount").toInt();
        Json r = Json::object();
        r["kind"] = "playlist";
        r["oid"] = std::to_string(p.oid);
        r["key"] = loom::base::toHex(p.field("PlaylistId").toByteArray());
        r["title"] = loom::base::trimmed(p.str("Name"));
        r["subtitle"] = tracks == 1 ? std::string("1 track") : std::format("{} tracks", tracks);
        r["image"] = image;
        r["lib"] = inLibrary(p);
        Json sources = Json::array();
        sources.push_back(sourceName(p));
        r["sources"] = sources;
        return r;
    }
    Json station(const RoonObject &c) const
    {
        refs(c);
        Json r = stationRow(g, c);
        r["lib"] = false;
        return r;
    }
    // AlbumLiteVersions / TrackLiteVersions: the Core's preferred copy first. Library only
    // shows the library copy, so that one rides along as libRow when it isn't the first.
    Json versions(const RoonObject &v, bool tracks) const
    {
        const RoonObject *first = nullptr, *lib = nullptr;
        std::vector<std::string> sources;
        for (const RoonObject *x : items(v.ref(tracks ? "Tracks" : "Albums"))) {
            if (!hasName(*x))
                continue;
            if (!first)
                first = x;
            if (!lib && inLibrary(*x))
                lib = x;
            const std::string s = sourceName(*x);
            if (!s.empty() && std::find(sources.begin(), sources.end(), s) == sources.end())
                sources.push_back(s);
        }
        if (!first)
            return Json::object();
        Json r = tracks ? track(*first) : album(*first);
        r["sources"] = sources;
        r["lib"] = lib != nullptr;
        if (lib && lib != first) {
            Json l = tracks ? track(*lib) : album(*lib);
            l["sources"] = sources;
            r["libRow"] = l;
        }
        return r;
    }
};

void LiveSource2::search(const std::string &terms)
{
    // Every call is a new generation, the empty field included: an answer still on its way
    // for older terms is dropped instead of filling the page again.
    const int seq = ++m_searchSeq;
    if (m_searchRoot && m_session)
        m_session->release(m_searchRoot);
    m_searchRoot = 0;
    m_searchConn.disconnect();
    m_searchObjConn.disconnect();
    m_searchWatch.clear();
    m_searchParts.clear();
    m_pendingSearch.clear();
    if (loom::base::trimmed(terms).empty()) {
        m_roon.setSearchView(Json::object());
        return;
    }
    m_roon.setSearchView(Json{{"terms", terms}, {"state", "searching"}});
    if (!m_session || m_session->state() != Session::State::Ready) {
        m_pendingSearch = terms;   // runs once the Core is there (onReady)
        return;
    }
    const Bytes params = buildStruct(m_session->remoting(), "Sooloos.Broker.Api.SearchParameters", {
        {"ProfileId", Value(m_session->profileId())},
        {"Terms", Value(terms)},
        {"MaxCount", Value(50)},
        {"MaxTopResultCount", Value(20)},
    });
    const auto life = m_life.guard();
    m_session->call(m_session->serviceOid("Library"), "Library", "UnifiedSearch",
                    {"SearchParameters", "ResultCallback<UnifiedSearchResults>"}, params,
                    [this, life, seq, terms](const CallResult &r) {
        if (!life || seq != m_searchSeq)
            return;
        const Value res = r.success ? m_session->graph().decodeReturnValue(r.payload) : Value();
        if (!res.isRef()) {
            m_roon.setSearchView(Json{{"terms", terms}, {"state", "error"}});
            return;
        }
        m_searchRoot = res.refOid();
        m_session->retain(m_searchRoot);
        m_searchTerms = terms;
        ObjectGraph &graph = m_session->graph();
        m_searchObjConn = graph.objectChanged.scoped([this](uint64_t oid, const std::string &, bool) {
            if (m_searchWatch.contains(oid))
                m_searchDirty = true;
        });
        m_searchConn = graph.flushed.scoped([this] {
            if (m_searchDirty)
                evaluateSearchSoon();   // batches end several at a time: made once for all of them
        });
        evaluateSearch();
    }, 30000);
}

void LiveSource2::evaluateSearchSoon()
{
    if (!std::exchange(m_searchQueued, true))
        m_loop.invokeLater([this] {
            m_searchQueued = false;
            if (m_session)
                evaluateSearch();
        }, m_life.guard());
}

void LiveSource2::evaluateSearch()
{
    m_searchDirty = false;
    const ObjectGraph &g = m_session->graph();
    const RoonObject *root = g.object(m_searchRoot);
    if (!root)
        return;
    m_searchWatch.insert(m_searchRoot);
    const ResultRows rows{g, m_searchWatch};
    auto list = [&](const char *field, auto make) {
        Json out = Json::array();
        for (const RoonObject *o : rows.items(root->ref(field))) {
            Json r = make(*o);
            if (!r.empty() && !jstr(r, "title").empty())
                out.push_back(std::move(r));
        }
        return out;
    };
    auto named = [](const RoonObject &o) { return hasName(o); };
    // The one top result the Core picked (UnifiedSearchResults.SetTopResult), and the library one.
    auto top = [&](bool library) -> Json {
        const std::string p = library ? "TopLibrary" : "Top";
        Json r = Json::object();
        if (const RoonObject *o = rows.get(root->ref(p + "Performer")); o && named(*o)) {
            r = rows.person(*o, "artist");
            r["label"] = "Artist";
        } else if (const RoonObject *c = rows.get(root->ref(p + "Composer")); c && named(*c)) {
            r = rows.person(*c, "composer");
            r["label"] = "Composer";
        } else if (const RoonObject *a = rows.get(root->ref(p + "Album"))) {
            r = rows.versions(*a, false);
            if (library && r.contains("libRow")) {
                const Json lr = asObject(jget(r, "libRow"));
                r = lr;
            }
            r["label"] = "Album";
        } else if (const RoonObject *t = rows.get(root->ref(p + "Track"))) {
            r = rows.versions(*t, true);
            if (library && r.contains("libRow")) {
                const Json lr = asObject(jget(r, "libRow"));
                r = lr;
            }
            r["label"] = "Track";
        } else if (const RoonObject *w = rows.get(root->ref(p + "Work")); w && named(*w)) {
            r = rows.work(*w);
            r["label"] = "Composition";
        }
        return jstr(r, "title").empty() ? Json::object() : r;
    };
    // SearchResultState: Complete 0 (the default, not sent), Timeout 1, Error 2, Cancelled 3.
    const int state = root->field("SearchResultState").toInt();
    Json view = Json::object();
    // A section that is still right is taken as it is; the others are made, for some 15 ms a turn, and the page is shown
    // when all of them are there.
    const uint64_t until = loom::base::Loop::nowUsec() + 15000;
    bool made = false, rest = false;
    auto part = [&](const std::string &name, auto make) {
        const auto [it, isNew] = m_searchParts.try_emplace(name);
        SearchPart &p = it->second;
        if (isNew || !g.current(p.reads)) {
            if (rest || (made && loom::base::Loop::nowUsec() >= until)) {
                if (isNew)
                    m_searchParts.erase(it);
                rest = true;
                return;
            }
            made = true;
            const ObjectGraph::ReadLog log(g, &p.reads);
            p.value = make();
        }
        if (!rest)
            view[name] = p.value;
    };
    view["terms"] = m_searchTerms;
    view["state"] = state == 1 ? "timeout" : state == 2 ? "error" : "done";
    part("top", [&] { return top(false); });
    part("libTop", [&] { return top(true); });
    part("artists", [&] { return list("Performers", [&](const RoonObject &o) { return named(o) ? rows.person(o, "artist") : Json::object(); }); });
    part("albums", [&] { return list("Albums", [&](const RoonObject &o) { return rows.versions(o, false); }); });
    part("tracks", [&] { return list("Tracks", [&](const RoonObject &o) { return rows.versions(o, true); }); });
    part("composers", [&] { return list("Composers", [&](const RoonObject &o) { return named(o) ? rows.person(o, "composer") : Json::object(); }); });
    part("works", [&] { return list("Works", [&](const RoonObject &o) { return named(o) ? rows.work(o) : Json::object(); }); });
    part("playlists", [&] { return list("Playlists", [&](const RoonObject &o) { return named(o) ? rows.playlist(o) : Json::object(); }); });
    part("tags", [&] { return list("Tags", [&](const RoonObject &o) {
        if (!named(o))
            return Json::object();
        Json t = Json::object();
        t["kind"] = "tag";
        t["oid"] = std::to_string(o.oid);
        t["key"] = loom::base::toHex(o.field("TagId").toByteArray());
        t["title"] = o.str("Name");
        t["lib"] = true;
        return t;
    }); });
    part("genres", [&] { return list("Genres", [&](const RoonObject &o) {
        rows.refs(o);
        if (!named(o))
            return Json::object();
        Json t = Json::object();
        t["kind"] = "genre";
        t["key"] = o.str("Name");
        t["oid"] = std::to_string(o.oid);
        t["title"] = o.str("Name");
        t["image"] = imageKeyOf(g, o);
        t["lib"] = true;
        return t;
    }); });
    part("stations", [&] { return list("Channels", [&](const RoonObject &o) { return named(o) ? rows.station(o) : Json::object(); }); });
    // Labels (DataList<LabelLite>, "All label search results for ..."), nugs songs and venues (DataLists of value structs:
    // NugsSong{Title}, NugsVenue{Id, Name}), and IsClassical (desktopsearch.broo: Composers and Compositions move up).
    part("labels", [&] { return list("Labels", [&](const RoonObject &o) {
        if (o.str("Name").empty())
            return Json::object();
        return Json{{"kind", "label"}, {"key", o.str("Name")}, {"oid", std::to_string(o.oid)}, {"title", o.str("Name")}, {"lib", true}};
    }); });
    auto values = [&](const char *field, auto make) {
        Json out = Json::array();
        if (const RoonObject *l = rows.get(root->ref(field)))
            for (const Value &v : l->items)
                if (!v.isRef())
                    if (Json r = make(v); !jstr(r, "title").empty())
                        out.push_back(r);
        return out;
    };
    view["nugsSongs"] = values("NugsSongs", [](const Value &v) {
        return Json{{"kind", "nugsSong"}, {"key", v.get("Title").toString()}, {"title", v.get("Title").toString()}};
    });
    view["nugsVenues"] = values("NugsVenues", [](const Value &v) {
        return Json{{"kind", "nugsVenue"}, {"key", std::to_string(v.get("Id").toInt())}, {"id", v.get("Id").toInt()},
                    {"title", v.get("Name").toString()}};
    });
    view["isClassical"] = root->field("IsClassical").toBool();
    if (rest) {
        evaluateSearchSoon();
        return;
    }
    m_roon.setSearchView(std::move(view));
}

// --- recent searches -------------------------------------------------------------------
// Roon keeps them on the Core per profile: Library::GetRecents(Profile, "searches") answers a
// live DataList<RecentItem> (LibraryApi.RecentsList, newest first, one entry per query/object),
// which the Core updates itself after AddRecentSearch / RemoveRecent.

void LiveSource2::loadRecentSearches()
{
    m_recentsWanted = true;   // (re)load on the next ready if the link isn't up
    if (!m_session || m_session->state() != Session::State::Ready)
        return;
    if (m_recentsRoot) {
        buildRecents();
        return;
    }
    if (m_recentsLoading)
        return;
    m_recentsLoading = true;
    const auto life = m_life.guard();
    SessionPtr session(m_session.get());
    m_session->call(m_session->serviceOid("Library"), "Library", "GetRecents",
                    {"Profile", "string", "ResultCallback<DataList<RecentItem>>"},
                    Args().ref(profileObjectOid()).str("searches").data(), [this, life, session](const CallResult &r) {
        if (!life || !session || session.get() != m_session.get())
            return;
        m_recentsLoading = false;
        const Value v = r.success ? m_session->graph().decodeReturnValue(r.payload) : Value();
        if (!v.isRef())
            return;
        m_recentsRoot = v.refOid();
        m_session->retain(m_recentsRoot);
        ObjectGraph &graph = m_session->graph();
        m_recentsObjConn = graph.objectChanged.scoped([this](uint64_t oid, const std::string &, bool) {
            if (m_recentsWatch.contains(oid))
                m_recentsDirty = true;
        });
        m_recentsConn = graph.flushed.scoped([this] {
            if (m_recentsDirty)
                buildRecents();
        });
        buildRecents();
    }, 20000);
}

void LiveSource2::resetRecents()
{
    if (m_recentsRoot && m_session)
        m_session->release(m_recentsRoot);
    m_recentsRoot = 0;
    m_recentsLoading = false;
    m_recentsConn.disconnect();
    m_recentsObjConn.disconnect();
    m_recentsWatch.clear();
    m_recentItems.clear();
    m_roon.setRecentSearches(Json::array());
    if (m_recentsWanted)
        loadRecentSearches();   // the new profile's list
}

void LiveSource2::buildRecents()
{
    m_recentsDirty = false;
    const ObjectGraph &g = m_session->graph();
    const RoonObject *list = g.object(m_recentsRoot);
    if (!list)
        return;
    std::set<uint64_t> watch{m_recentsRoot};
    const ResultRows rows{g, watch};
    Json out = Json::array();
    std::map<std::string, ValueMap> items;
    for (const Value &it : list->items) {
        const std::string id = std::to_string(it.get("RecentId").toULongLong());
        items[id] = it.toMap();
        auto ref = [&](const char *f) { return rows.get(it.get(f).refOid()); };
        Json row = Json::object();
        if (!it.get("Text").toString().empty()) {
            row = Json::object();
            row["kind"] = "query";
            row["title"] = it.get("Text").toJson();
        } else if (const RoonObject *a = ref("Album"); a && hasName(*a)) {
            row = rows.album(*a);
            row["label"] = "Album";
        } else if (const RoonObject *t = ref("Track"); t && hasName(*t)) {
            row = rows.track(*t);
            row["label"] = "Track";
        } else if (const RoonObject *p = ref("Performer"); p && hasName(*p)) {
            row = rows.person(*p, "artist");
            row["label"] = "Artist";
        } else if (const RoonObject *w = ref("Work"); w && hasName(*w)) {
            row = rows.work(*w);
            row["label"] = "Composition";
        } else if (const RoonObject *pl = ref("Playlist"); pl && hasName(*pl)) {
            row = rows.playlist(*pl);
            row["label"] = "Playlist";
        } else if (const RoonObject *tag = ref("Tag"); tag && hasName(*tag)) {
            row = Json::object();
            row["kind"] = "tag";
            row["oid"] = std::to_string(tag->oid);
            row["key"] = loom::base::toHex(tag->field("TagId").toByteArray());
            row["title"] = tag->str("Name");
            row["label"] = "Tag";
        } else if (const RoonObject *c = ref("Channel"); c && hasName(*c)) {
            row = rows.station(*c);
            row["label"] = "Live radio";
        } else {
            continue;   // its object hasn't arrived yet: it's watched, the next FLUSH shows it
        }
        row["id"] = id;
        out.push_back(row);
    }
    m_recentItems = items;
    m_recentsWatch = watch;
    m_roon.setRecentSearches(out);
}

void LiveSource2::addRecentSearch(const Json &item)
{
    if (!m_session || m_session->state() != Session::State::Ready)
        return;
    // Library::AddRecentSearch(Profile, <one of 9 overloads>), no callback (catalog: expectsResponse false).
    const std::string kind = jstr(item, "kind");
    std::string type;
    Args args;
    args.ref(profileObjectOid());
    if (kind == "query") {
        const std::string text = loom::base::trimmed(jstr(item, "title"));
        if (text.empty())
            return;
        type = "string";
        args.str(text);
    } else {
        static const std::map<std::string, std::string> types{
            {"album", "AlbumBase"}, {"track", "TrackBase"},
            {"artist", "PerformerBase"}, {"composer", "PerformerBase"},
            {"work", "WorkBase"}, {"tag", "TagBase"},
            {"playlist", "PlaylistBase"}, {"station", "Channel"},
            {"genre", "BrowserGenre"}};
        const auto found = types.find(kind);
        if (found != types.end())
            type = found->second;
        const uint64_t oid = loom::base::parseUInt64(jstr(item, "oid")).value_or(0);
        if (type.empty() || !oid || !m_session->graph().object(oid))
            return;
        args.ref(oid);
    }
    m_session->callNoReply(m_session->serviceOid("Library"), "Library", "AddRecentSearch", {"Profile", type}, args.data());
    loadRecentSearches();
}

void LiveSource2::removeRecentSearches(const std::vector<std::string> &ids)
{
    if (!m_session || m_session->state() != Session::State::Ready)
        return;
    const uint64_t library = m_session->serviceOid("Library");
    Json left = Json::array();
    const Json current = asArray(m_roon.recentSearches());
    for (const Json &v : current)
        if (std::find(ids.begin(), ids.end(), jstr(v, "id")) == ids.end())
            left.push_back(v);
    for (const std::string &id : ids) {
        const auto it = m_recentItems.find(id);
        if (it == m_recentItems.cend())
            continue;
        // Library::RemoveRecent(RecentItem), no callback: the RecentItem as the Core sent it. The Core
        // matches ProfileId + RecentId and drops every identical entry (LibraryApi.RemoveRecent).
        m_session->callNoReply(library, "Library", "RemoveRecent", {"RecentItem"},
                               rebuildStruct(m_session->remoting(), "Sooloos.Broker.Api.RecentItem", it->second));
    }
    m_roon.setRecentSearches(left);   // shown at once; the Core's update confirms it
}

// --- album page ----------------------------------------------------------------------

void LiveSource2::openAlbum(const std::string &key, const std::string &performer)
{
    // Find the AlbumLite we already show; otherwise ask the Library for it by id.
    const ObjectGraph &g = m_session->graph();
    for (const RoonObject *a : g.byType("AlbumLite")) {
        if (std::to_string(a->field("AlbumId").toULongLong()) == key) {
            showAlbum(a->oid, albumRow(g, *a), performer);
            return;
        }
    }
    const auto life = m_life.guard();
    m_session->call(m_session->serviceOid("Library"), "Library", "GetAlbumLite",
                    {"long", "ResultCallback<AlbumLite>"}, Args().int64(loom::base::parseUInt64(key).value_or(0)).data(),
                    [this, life, performer](const CallResult &r) {
        if (!life || !r.success)
            return;
        const Value v = m_session->graph().decodeReturnValue(r.payload);
        if (!v.isRef())
            return;
        const RoonObject *a = m_session->graph().object(v.refOid());
        if (a)
            showAlbum(a->oid, albumRow(m_session->graph(), *a), performer);
    });
}

// Roon's per-track recordings count (client AlbumDetail.MergeWorkCountsToTrackLines):
// Album::GetWorkCounts(GetWorkCountsMode.All, only_complete_performances) -> DataList<WorkCounts
// {Work, LibraryCount, TotalCount, LibraryCompleteCount, TotalCompleteCount}>. With "only complete
// performances" on and TotalCompleteCount > 0 the *Complete* pair is used, else the plain pair.
// Verified read-only on Kessoku Band (182319): 青春コンプレックス total 7 / library 3, as the lab shows.
void LiveSource2::loadWorkCounts(const std::string &albumKey)
{
    const bool onlyComplete = jbool(m_roon.prefs(), "onlyCompletePerformances");
    const auto life = m_life.guard();
    const uint64_t album = m_albumOid;
    m_session->call(album, "Album", "GetWorkCounts",
                    {"GetWorkCountsMode", "bool", "ResultCallback<DataList<WorkCounts>>"},
                    Args().enumValue(1).boolean(onlyComplete).data(), [this, life, albumKey, album, onlyComplete](const CallResult &r) {
        if (!life || !r.success || m_albumOid != album)
            return;
        const Value v = m_session->graph().decodeReturnValue(r.payload);
        if (!v.isRef())
            return;
        const uint64_t list = v.refOid();
        m_session->retain(list);
        // The Work refs may land a FLUSH after the answer: read until every one is here.
        auto read = [this, life, albumKey, album, list, onlyComplete] {
            if (!life)
                return true;
            if (m_albumOid != album) {
                m_session->release(list);
                return true;
            }
            const ObjectGraph &g = m_session->graph();
            const RoonObject *l = g.object(list);
            if (!l)
                return false;
            std::map<uint64_t, Json> counts;
            for (const Value &item : l->items) {
                const RoonObject *w = g.object(item.get("Work").refOid());
                if (!w || !w->fields.contains("WorkId"))
                    return false;
                const bool complete = onlyComplete && item.get("TotalCompleteCount").toInt() > 0;
                Json c = Json::object();
                c["recordings"] = item.get(complete ? "TotalCompleteCount" : "TotalCount").toInt();
                c["libraryRecordings"] = item.get(complete ? "LibraryCompleteCount" : "LibraryCount").toInt();
                counts[w->field("WorkId").toULongLong()] = c;
            }
            m_workCounts = counts;
            m_workCountsFor = albumKey;
            m_session->release(list);
            // Patch the rows already on the page; later refills read m_workCounts themselves.
            if (jstr(m_roon.album(), "key") == albumKey && jhas(m_roon.album(), "tracks")) {
                Json rows = asArray(jget(m_roon.album(), "tracks"));
                for (Json &row : rows)
                    addWorkCounts(row);
                Json add = Json::object();
                add["tracks"] = std::move(rows);
                m_roon.props().merge("album", std::move(add));
            }
            return true;
        };
        if (!read()) {
            auto conn = std::make_shared<ScopedConnection>();
            auto tries = std::make_shared<int>(0);
            *conn = m_session->graph().flushed.scoped([life, read, conn, tries] {
                if (!life)
                    return;
                if (read() || ++*tries > 20)
                    conn->disconnect();
            });
        }
    }, 20000);
}

void LiveSource2::addWorkCounts(Json &row) const
{
    if (!row.is_object())
        return;
    if (const auto found = m_workCounts.find(juint64(row, "workId")); found != m_workCounts.end())
        for (const auto &[k, val] : found->second.items())
            row[k] = val;
}

void LiveSource2::showAlbum(uint64_t albumLiteOid, const Json &base, const std::string &performer)
{
    if (m_albumOid)
        m_session->release(m_albumOid);
    m_albumOid = 0;
    m_albumConn.disconnect();
    // The album prop starts over without its review: ask for it again, also when the same album opens again.
    m_reviewFor.clear();
    m_roon.setAlbum(withLoadStatus("album", base, "InProgress", albumLiteOid));
    const auto life = m_life.guard();
    m_session->call(m_session->serviceOid("Library"), "Library", "GetAlbum",
                    {"AlbumBase", "ResultCallback<Album>"}, Args().ref(albumLiteOid).data(),
                    [this, life, base, albumLiteOid, performer](const CallResult &r) {
        if (!life)
            return;
        if (!r.success) {   // Roon's album_status texts (docs "Detail pages")
            if (albumKeyIs(m_roon.album(), jstr(base, "key")))
                m_roon.setAlbum(withLoadStatus("album", m_roon.album(), r.status, albumLiteOid));
            return;
        }
        const Value v = m_session->graph().decodeReturnValue(r.payload);
        if (!v.isRef())
            return;
        m_albumOid = v.refOid();
        m_session->retain(m_albumOid);
        loadWorkCounts(jstr(base, "key"));
        // Album page sections (Roon: Similar Albums, Recommended for you, More from <artist> in my library).
        {
            const std::string albumKey = jstr(base, "key");
            auto albumsIn = [](const ObjectGraph &g, uint64_t list, bool *complete) {
                Json rows = Json::array();
                for (const RoonObject *a : g.resolveItems(g.object(list))) {
                    if (a->str("Title").empty()) { *complete = false; continue; }
                    rows.push_back(albumRow(g, *a));
                }
                return rows;
            };
            auto apply = [this, life, albumKey](const Json &add) {
                if (!life || !albumKeyIs(m_roon.album(), albumKey))
                    return;
                m_roon.props().merge("album", add);
            };
            const std::string lite = "AlbumLite";
            oneBox("GetOneBoxSimilarAlbums", lite, m_albumOid, "ResultCallback<OneBox_SimilarAlbums>",
                   [albumsIn](const ObjectGraph &g, const Value &v, bool *c) {
                Json out = Json::object();
                out["similar"] = albumsIn(g, v.get("Albums").refOid(), c);
                return out;
            }, apply);
            oneBox("GetOneBoxAlbumRecommendedForYou", lite, m_albumOid, "ResultCallback<DataList<AlbumLite>>",
                   [albumsIn](const ObjectGraph &g, const Value &v, bool *c) {
                Json out = Json::object();
                out["recommended"] = albumsIn(g, v.refOid(), c);
                return out;
            }, apply);
            oneBox("GetOneBoxAlbumMoreFromArtist", lite, m_albumOid, "ResultCallback<AlbumMoreFromArtist>",
                   [albumsIn](const ObjectGraph &g, const Value &v, bool *c) {
                Json out = Json::object();
                out["moreFromArtist"] = albumsIn(g, v.get("InLibrary").refOid(), c);
                // album_more_from_artist's second tab (albumdetails.broo:5126): AlbumMoreFromArtist.Timeline.Albums, titled
                // "Popular releases" when Timeline.IsFallback, else "Selected discography".
                const Value tl = v.get("Timeline");
                const Value tlv = tl.isRef() ? Value() : tl;
                const RoonObject *tlo = tl.isRef() ? g.object(tl.refOid()) : nullptr;
                const Value albums = tlo ? tlo->field("Albums") : tlv.get("Albums");
                const bool fallback = tlo ? tlo->field("IsFallback").toBool() : tlv.get("IsFallback").toBool();
                out["moreFromArtistTimeline"] = albums.isRef() ? albumsIn(g, albums.refOid(), c) : Json::array();
                out["moreFromArtistTimelineTitle"] = fallback ? "Popular releases" : "Selected discography";
                return out;
            }, apply);
            loadAlbumMore(m_albumOid, apply);   // collaborators, similar performers (LiveDetail2.cpp)
        }
        // The track rows are made once each and in turns, the rest of the page when all of them are there. False: it needs
        // another turn.
        struct TrackRow {
            Json row;
            bool complete = false;
            std::vector<ObjectGraph::Read> reads;
        };
        struct Page {
            std::unordered_map<uint64_t, TrackRow> rows;
            std::vector<ObjectGraph::Read> reads;   // what the rest was made from
            size_t at = 0;                          // the next row to look at; a FLUSH starts over
            bool made = false;                      // a row since the page was last shown
            bool shown = false;
            std::string discAlbums;                 // askDiscAlbums()
        };
        const auto page = std::make_shared<Page>();
        auto fill = [this, life, base, page, performer, session = m_session.get()] {
            if (!life || !m_session || m_session.get() != session)   // the Core may have gone since the last turn
                return true;
            const ObjectGraph &g = m_session->graph();
            const RoonObject *al = g.object(m_albumOid);
            if (!al)
                return true;
            const RoonObject *list = g.object(al->ref("Tracks"));
            const auto tracks = g.resolveItems(list);
            if (!list || int(tracks.size()) != list->count)
                return true;   // not all here yet; the next FLUSH tries again
            std::set<int> discs;
            std::map<int, std::string> discTitles;
            // "Disc metadata: Hide": Roon's plain "Disc N" headers, whatever the files or Roon say about the discs.
            const bool plainDiscs = al->field("HidesDiscMetadata").toBool();
            if (const RoonObject *discList = plainDiscs ? nullptr : g.object(al->ref("Discs"))) {
                for (const Value &dm : discList->items) {
                    const int num = dm.get("MediaNumber").toInt();
                    const std::string dt = loom::base::trimmed(dm.get("Title").toString());
                    if (num > 0 && !dt.empty())
                        discTitles[num] = dt;
                }
            }
            std::map<int, int> discTrackCounts, discLengths;
            for (const RoonObject *t : tracks) {
                const int dn = std::max(1, t->field("MediaNumber").toInt());
                discs.insert(dn);
                discTrackCounts[dn] += 1;
                discLengths[dn] += t->field("LengthSeconds").toInt();
                if (!plainDiscs && !discTitles.contains(dn)) {
                    const std::string mt = loom::base::trimmed(t->str("MediaTitle"));
                    if (!mt.empty())
                        discTitles[dn] = mt;
                }
            }
            const bool multiDisc = discs.size() > 1 || !discTitles.empty();
            const uint64_t until = loom::base::Loop::nowUsec() + 30000;
            bool first = true;
            for (; page->at < tracks.size(); ++page->at) {
                const RoonObject *t = tracks[page->at];
                TrackRow &tr = page->rows[t->oid];
                if (tr.row.is_object() && g.current(tr.reads))   // an incomplete one too: what it lacks isn't here yet
                    continue;
                if (!std::exchange(first, false) && loom::base::Loop::nowUsec() >= until)
                    return false;
                page->made = true;
                const ObjectGraph::ReadLog log(g, &tr.reads);
                g.object(t->oid);
                tr.complete = true;
                Json row = creditsOf(g, *t, &tr.complete);
                row["oid"] = std::to_string(t->oid);
                row["favorite"] = profileFlag(t->field("IsFavorite"), m_session->profileId());
                row["hidden"] = t->field("IsHidden").toBool();
                row["isPick"] = t->field("IsPick").toBool();
                row["albumKey"] = jget(base, "key");
                row["key"] = std::to_string(t->field("TrackId").toULongLong());
                row["number"] = t->field("TrackNumber").toJson();
                const int dn = std::max(1, t->field("MediaNumber").toInt());
                row["disc"] = multiDisc ? Json(dn) : Json(nullptr);
                row["title"] = t->str("Title");
                row["artist"] = plainCredits(t->str("PerformedBy"));
                row["length"] = t->field("LengthSeconds").toJson();
                row["format"] = t->str("Format");
                trackDetailExtras(*t, row);
                // Roon's ▶24 (this profile's plays) and ◉5 (other recordings of the same performance).
                // "Playlists: …" / "Tags: …" lines (Track.Playlists DataList<Playlist>, Track.Tags DataList<TagLite>).
                {
                    Json pls = Json::array(), tags = Json::array();
                    for (const RoonObject *pl : g.resolveItems(g.object(t->ref("Playlists"))))
                        if (!pl->str("Name").empty()) {   // Playlist.Name (not Title)
                            Json e = Json::object();
                            e["key"] = std::to_string(pl->oid);
                            e["name"] = pl->str("Name");
                            pls.push_back(std::move(e));
                        }
                    for (const RoonObject *tg : g.resolveItems(g.object(t->ref("Tags"))))
                        if (!tg->str("Name").empty()) {
                            Json e = Json::object();
                            e["key"] = loom::base::toHex(tg->field("TagId").toByteArray());
                            e["oid"] = std::to_string(tg->oid);   // the TagLite (tagItem / remove from tag)
                            e["name"] = tg->str("Name");
                            tags.push_back(std::move(e));
                        }
                    row["playlists"] = std::move(pls);

                    row["tags"] = std::move(tags);
                }
                row["plays"] = playCountFor(t->field("PlayInfo").toByteArray(), m_session->profileId());
                {
                    // album_detail.track_actions: "Last played " + when, from the same PlayInfo (as the My Tracks column).
                    Json cols = liveTrackColumns(g, *t, m_session->profileId(), true);
                    row["lastPlayed"] = std::move(cols["lastPlayed"]);
                    row["lastPlayedMs"] = std::move(cols["lastPlayedMs"]);
                }
                // Roon's ◉N: recordings of this track's composition, from Album::GetWorkCounts (loadWorkCounts);
                // the page picks library-only or library + streaming by the libraryCounts pref.
                if (const RoonObject *perf = g.object(t->ref("Performance")))
                    if (const RoonObject *w = g.object(perf->ref("Work"))) {
                        row["workId"] = std::to_string(w->field("WorkId").toULongLong());   // its counts: addWorkCounts()
                    }
                tr.row = std::move(row);
            }
            if (!first && loom::base::Loop::nowUsec() >= until)
                return false;
            bool complete = true;
            for (const RoonObject *t : tracks)
                complete = complete && page->rows[t->oid].complete;
            if (page->shown && !page->made && g.current(page->reads))
                return true;   // what came was about something else
            const ObjectGraph::ReadLog log(g, &page->reads);
            g.object(m_albumOid);
            g.object(al->ref("Tracks"));
            Json rows = Json::array();
            for (const RoonObject *t : tracks) {
                rows.push_back(page->rows[t->oid].row);
                if (m_workCountsFor == jstr(base, "key"))
                    addWorkCounts(rows.back());
            }
            Json album = base;
            album["favorite"] = profileFlag(al->field("IsFavorite"), m_session->profileId());
            // Hide / pick / rating (docs "Library edits"): IsHidden is true for user-hidden and auto-flagged duplicates;
            // rating and profileRating are half stars 0..10, -1 when there is none.
            album["hidden"] = al->field("IsHidden").toBool();
            album["isDuplicate"] = al->field("IsDuplicate").toBool();
            album["isPick"] = al->field("IsPick").toBool();
            album["rating"] = al->field("Rating").isValid() ? al->field("Rating").toInt() : -1;
            album["profileRating"] = profileRatingFor(al->field("ProfileRating").toByteArray(), m_session->profileId());
            // Review: same call as the artist bio, kind "review", album-kind editorial sources in her order.
            const std::string albumKey = jstr(base, "key");
            if (m_reviewFor != albumKey && albumReview(*al, [this, life, albumKey](const Json &texts) {
                    if (!life || !albumKeyIs(m_roon.album(), albumKey))
                        return;
                    m_roon.props().merge("album", Json{{"reviews", texts}});
                }))
                m_reviewFor = albumKey;
            if (!albumKeyIs(m_roon.album(), albumKey) || !jhas(m_roon.album(), "reviews"))
                album["reviews"] = nullptr;
            // VERSIONS tab (deep-roon library.ts versions(): AlternateAlbumVersions groups, items {Album, TrackCount})
            // and Similar Albums (Album.SimilarAlbums), both on the full Album.
            {
                Json versions = Json::array();
                const std::string selfKey = jstr(base, "key");
                // The Core looks the streaming ones up by itself and says when it has them, which can be after the tracks.
                complete = complete && al->field("AlternateVersionsReady").toBool();
                // AlternateAlbumVersions may be an object or an inline struct.
                const Value avField = al->field("AlternateAlbumVersions");
                const RoonObject *avObj = avField.isRef() ? g.object(avField.refOid()) : nullptr;
                const ValueMap avMap = avField.toMap();
                if (avObj || !avMap.empty()) {
                    const std::pair<std::string, bool> groups[] = {{"LibraryGroupVersions", true},
                                                                   {"LibraryOtherVersions", true},
                                                                   {"StreamingVersions", false}};
                    for (const auto &[group, inLib] : groups) {
                        uint64_t listOid = 0;
                        if (avObj) {
                            listOid = avObj->ref(group);
                        } else {
                            const auto gi = avMap.find(group);
                            listOid = gi == avMap.end() ? 0 : gi->second.refOid();
                        }
                        const RoonObject *vlist = g.object(listOid);
                        static const ValueList noItems;
                        for (const Value &item : vlist ? vlist->items : noItems) {
                            const ValueMap x = item.isMap() ? item.toMap() : ValueMap{};
                            auto xv = [&x](const char *k) -> Value {
                                const auto xi = x.find(k);
                                return xi == x.end() ? Value() : xi->second;
                            };
                            const RoonObject *va = g.object(x.empty() ? item.refOid() : xv("Album").refOid());
                            if (!va || va->str("Title").empty()) {
                                complete = false;
                                continue;
                            }
                            Json row = albumRow(g, *va);
                            row["tracks"] = xv("TrackCount").toJson();
                            row["library"] = inLib;
                            row["grouped"] = group == "LibraryGroupVersions";   // already in this album's version group
                            row["current"] = jstr(row, "key") == selfKey;
                            // Roon's "Primary version" marker: the one album of a version group that is not a duplicate of another
                            // (the client's show_is_primary; AlbumLite.IsDuplicate, inferred: the script isn't readable).
                            row["isDuplicate"] = va->field("IsDuplicate").toBool();
                            row["primary"] = group == "LibraryGroupVersions" && !va->field("IsDuplicate").toBool();
                            versionFacts(g, x, *va, row);   // formats, marks, dynamic range, storage (LiveDiscography2.cpp)
                            versions.push_back(std::move(row));
                        }
                    }
                }
                album["versions"] = std::move(versions);

            }
            // Roon's facts box: "Mixed Formats" when tracks differ (AlbumFormat.IsMixed or >1 distinct
            // track format), otherwise the long track format ("FLAC 44.1kHz 16bit").
            {
                const RoonObject *alFmt = g.object(al->ref("AlbumFormat"));
                std::set<std::string> trackFormats;
                for (const RoonObject *t : tracks)
                    if (!t->str("Format").empty())
                        trackFormats.insert(t->str("Format"));
                const bool mixed = (alFmt && alFmt->field("IsMixed").toBool()) || trackFormats.size() > 1;
                album["mixedFormats"] = mixed;
                album["formatLong"] = mixed ? std::string("Mixed Formats")
                                            : (tracks.empty() ? std::string() : tracks.front()->str("Format"));
            }
            album["dynamicRange"] = al->field("LoudnessRange").toDouble() > 0
                                        ? std::format("∫ {}", int(al->field("LoudnessRange").toDouble() + 0.5)) : std::string();
            // Roon's meta line: length | type | format | Added <date>; genre chips; title localized.
            album["title"] = albumTitle(*al);
            {
                int secs = 0;
                for (const RoonObject *t : tracks)
                    secs += t->field("LengthSeconds").toInt();
                album["lengthSeconds"] = secs;
                static const std::vector<std::string> types = {"Album", "Single", "Compilation", "Other",
                                                               "", "EP", "Soundtrack", "Show"};
                const int type = al->field("Type").toInt();
                album["typeName"] = type >= 0 && type < int(types.size()) ? types[size_t(type)] : std::string();
                const int64_t imported = al->field("ImportDate").toLongLong();
                if (imported)
                    album["added"] = loom::base::localeDateFormat(fromTicks(imported).date, "d MMMM yyyy");   // Roon: "5 December 2022"
                std::vector<std::string> genres;
                for (const RoonObject *gObj : g.resolveItems(g.object(al->ref("GenreObjects"))))
                    if (!gObj->str("Name").empty())
                        genres.push_back(gObj->str("Name"));
                album["genres"] = genres;
                album["discs"] = int(discs.size());
                album["multiDisc"] = multiDisc;
                album["hidesDiscMetadata"] = plainDiscs;
                Json discHeaders = Json::object();
                for (int dn : discs) {
                    Json h = Json::object();
                    h["number"] = dn;
                    const auto dt = discTitles.find(dn);
                    h["title"] = dt == discTitles.end() ? std::string() : dt->second;
                    const auto dc = discTrackCounts.find(dn);
                    h["tracks"] = dc == discTrackCounts.end() ? 0 : dc->second;
                    const auto dl = discLengths.find(dn);
                    h["lengthSeconds"] = dl == discLengths.end() ? 0 : dl->second;
                    discHeaders[std::to_string(dn)] = h;
                }
                album["discHeaders"] = std::move(discHeaders);
                // CREDITS tab: everyone credited on the album, their roles and track count, ordered
                // main performers first (Roon's "Credited on <album>").
                struct Person {
                    Json row;
                    int rank = 9;
                    std::vector<std::string> roles;
                    Json tracks = Json::array();
                    uint64_t last = 0;   // the track added last: a track's credits come together
                };
                std::unordered_map<uint64_t, Person> people;
                std::vector<uint64_t> order;
                for (const RoonObject *t : tracks)
                    if (const RoonObject *clist = g.object(t->ref("Credits")))
                        for (const Value &c : clist->items) {
                            const uint64_t poid = c.get("Performer").refOid();
                            const RoonObject *p = g.object(poid);
                            if (!p || p->str("Name").empty())
                                continue;
                            const auto [it, isNew] = people.try_emplace(poid);
                            Person &e = it->second;
                            if (isNew) {
                                order.push_back(poid);
                                e.row = Json::object();
                                e.row["key"] = std::to_string(p->field("PerformerId").toULongLong());
                                e.row["oid"] = std::to_string(p->oid);
                                e.row["name"] = performerName(*p);
                                e.row["image"] = imageKeyOf(g, *p, "Avatar");
                            }
                            const std::string role = c.get("Role").toString();
                            if (!role.empty() && std::find(e.roles.begin(), e.roles.end(), role) == e.roles.end())
                                e.roles.push_back(role);
                            const int ctype = c.get("Type").toInt();
                            e.rank = std::min(e.rank, ctype == 3 ? 0 : ctype == 5 ? 1 : ctype == 1 ? 2 : 5);
                            if (std::exchange(e.last, t->oid) != t->oid)
                                e.tracks.push_back(std::to_string(t->oid));
                        }
                std::vector<Json> credited;
                for (uint64_t poid : order) {
                    Person &e = people[poid];
                    e.row["rank"] = e.rank;
                    e.row["trackCount"] = int(e.tracks.size());
                    e.row["tracks"] = std::move(e.tracks);
                    e.row["role"] = loom::base::join(e.roles, ", ");
                    e.row["roles"] = e.roles;
                    credited.push_back(std::move(e.row));
                }
                std::stable_sort(credited.begin(), credited.end(), [](const Json &a, const Json &b) {
                    return jint(a, "rank") < jint(b, "rank");
                });
                Json creditedArray = Json::array();
                for (Json &e : credited)
                    creditedArray.push_back(std::move(e));
                // Opened from the page of somebody who isn't one of its main performers ("With David Bowie", Appearances,
                // Compilations): Roon starts with a Focus on them.
                if (!performer.empty()) {
                    const RoonObject *main = g.object(al->ref("MainPerformers"));
                    const auto stars = g.resolveItems(main);
                    if (al->ref("MainPerformers") && (!main || stars.size() < main->items.size()))
                        complete = false;
                    else if (const auto theirs = std::find_if(creditedArray.begin(), creditedArray.end(), [&](const Json &c) { return jstr(c, "key") == performer; });
                             theirs != creditedArray.end()) {
                        if (std::none_of(stars.begin(), stars.end(), [&](const RoonObject *p) { return std::to_string(p->field("PerformerId").toULongLong()) == performer; }))
                            album["openFocus"] = Json{{"key", performer}, {"oid", jstr(*theirs, "oid")}, {"name", jstr(*theirs, "name")}};
                    }
                }
                album["credited"] = std::move(creditedArray);
            }
            // Header artists: Roon's own string with each linked name clickable, joiners kept.
            album["artists"] = albumArtistParts(&g, *al);
            album["tracks"] = std::move(rows);
            {
                // Roon's album header date, per "Album dates" (Original release date / Release date).
                const bool original = jstr(m_roon.prefs(), "albumDates") != "release";
                const Ymd orig = ymdOf(al->field("OriginalReleaseDate"));
                const Ymd rel = ymdOf(al->field("ReleaseDate"));
                const Ymd d = original ? (orig.y > 0 ? orig : rel) : (rel.y > 0 ? rel : orig);
                const loom::base::Date full{d.y, d.m, d.d};
                album["year"] = d.y > 0 ? std::to_string(d.y) : std::string();
                album["date"] = full.isValid() ? loom::base::localeDateFormat(full, "d MMMM yyyy")
                                : d.y > 0 ? std::to_string(d.y) : std::string();
            }
            albumDetailExtras(*al, tracks, album);
            album["status"] = "Loaded";
            album["statusText"] = "";
            // Into the page: the sections that have come by now stay.
            m_roon.props().merge("album", std::move(album));
            askDiscAlbums(*al, page->discAlbums);
            page->shown = true;
            page->made = false;
            if (complete)   // credits' people and other versions come in a batch later; refill then
                m_albumConn.disconnect();
            return true;
        };
        // In a turn of its own, since all of the above is work enough for one, and once for all the FLUSHes that came by then.
        struct Again {
            bool waiting = false;
            std::function<void()> soon;
        };
        const auto again = std::make_shared<Again>();
        again->soon = [this, life, fill, oid = m_albumOid, weak = std::weak_ptr(again)] {
            const auto again = weak.lock();
            if (!again || std::exchange(again->waiting, true))
                return;
            m_loop.invokeLater([this, fill, oid, again] {
                again->waiting = false;
                if (m_albumOid == oid && !fill())
                    again->soon();
            }, life);
        };
        m_albumConn = m_session->graph().flushed.scoped([again, page] {
            page->at = 0;
            again->soon();
        });
        again->soon();
    });
}

} // namespace loom::daemon2
