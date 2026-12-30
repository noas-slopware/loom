// LiveSource2: the artist and composition pages' own browsers as Roon's client drives them (parity round 2, agent F;
// docs/roon-parity.md DT-29, DT-32, DT-41, DT-67, DT-68, DT-69, DT-131, LB-113):
//   - the Discography tab's albums view (Library::BrowsePerformerAlbums with the sort, text filter, library / heart toggles
//     and Focus of artistdetails.broo reload_discography) and its recordings view (Library::BrowsePerformerTracks,
//     reload_recordings), with the Focus panels read from each browser's FilterInfo (roon2/intern/DetailBrowse.h);
//   - the Focus of the Compositions tab and of the composition page's list (their browsers live in LiveSource2Lists.cpp,
//     which asks detailFocusFields / detailFocusInto here);
//   - nugs: the Shows tab (Nugs::GetArtistReleases, 30 a page as VirtualNugsAlbumBrowserGeneric loads it) and the
//     "Latest" / "Popular" strips of the artist and album pages, nugs_fans_also_listened_to;
//   - the album page's more_from_genre boxes, the Versions tab's per-version facts and the disc versions dialog;
//   - the folder page's counts line (VirtualFolderItemQuery.FolderCount / FileCount).
// Everything here reads; nothing changes the library.
#include "LiveSource2.h"
#include "LiveRows2.h"

#include "daemon2/Ipc.h"

#include "roon2/intern/DetailBrowse.h"
#include "roon2/intern/ProfileData.h"
#include "roon2/intern/Session.h"
#include "roon2/intern/Wire.h"

#include "base/Strings.h"

#include <unordered_map>
#include <algorithm>
#include <format>
#include <map>
#include <set>

namespace loom::daemon2 {

using namespace loom::intern2;
using namespace loom::daemon2::live;
using loom::base::Json;
using loom::base::jbool;
using loom::base::jboolOr;
using loom::base::jget;
using loom::base::jhas;
using loom::base::jint;
using loom::base::jstr;
using loom::base::jstrOr;

namespace {

Json merged(Json base, const Json &add)
{
    if (!base.is_object())
        base = Json::object();
    if (add.is_object())
        for (auto it = add.begin(); it != add.end(); ++it)
            base[it.key()] = it.value();
    return base;
}

bool hasKey(const Json &obj, const std::string &key)
{
    const Json &v = jget(obj, "key");
    return !key.empty() && v.is_string() && v.get_ref<const std::string &>() == key;
}

// "5 December 2022", "December 2022" or "2022" (Roon's $date_as_words of a partial date).
std::string dateWords(const Ymd &d)
{
    if (d.y <= 0)
        return {};
    if (d.m > 0 && d.d > 0) {
        const loom::base::Date date{d.y, d.m, d.d};
        if (date.isValid())
            return loom::base::localeDateFormat(date, "d MMMM yyyy");
    }
    if (d.m > 0)
        return monthYear(d);
    return std::to_string(d.y);
}

// PerformerLite's classical tests (brooexposure_BROKERPerformerLite): is_classical_performer = Classicalness >= 0.65;
// is_classical_composer_only = IsClassicalComposer and every -ness below 0.2.
bool classicalPerformer(const RoonObject *p)
{
    return p && p->field("Classicalness").toDouble() >= 0.65;
}
bool classicalComposerOnly(const RoonObject *p)
{
    if (!p || !p->field("IsClassicalComposer").toBool())
        return false;
    double m = 0;
    for (const char *f : {"Ensembleness", "Conductorness", "Performerness", "AlbumArtistness"})
        m = std::max(m, p->field(f).toDouble());
    return m < 0.2;
}

// The filter rows' object values the Core must keep while a view applies them (performers, genres, works).
std::vector<uint64_t> filterOids(const Json &filters)
{
    static const std::set<std::string> refColumns = {"performers", "composers", "conductors", "ensembles", "producers",
                                                     "genre", "works"};
    std::vector<uint64_t> out;
    for (const Json &f : asArray(filters))
        if (refColumns.contains(jstr(f, "column")))
            if (const uint64_t o = loom::base::parseUInt64(jstr(f, "id")).value_or(0))
                out.push_back(o);
    return out;
}

// A discography cell (discography_album): the album row plus the badges and the date line Roon draws on it.
Json discographyAlbum(const ObjectGraph &g, const RoonObject &a, const Bytes &profile, const std::string &groupType)
{
    Json row = albumCard(g, a);
    row.erase("kind");   // the rows the discography always had: album rows (albumRow) plus the cell's facts
    const Ymd od = ymdOf(a.field("OriginalReleaseDate"));
    const Ymd rd = ymdOf(a.field("ReleaseDate"));
    row["year"] = od.y > 0 ? std::to_string(od.y) : rd.y > 0 ? std::to_string(rd.y) : std::string();
    row["releaseDate"] = dateWords(rd.y > 0 ? rd : od);
    row["originalReleaseDate"] = dateWords(od);
    row["version"] = a.str("Version");
    row["mediaCount"] = a.field("MediaCount").toInt();
    row["isLive"] = a.field("IsLive").toBool();
    row["isBootleg"] = a.field("IsBootleg").toBool();
    row["isCompilation"] = a.field("IsCompilation").toBool();
    row["favorite"] = profileFlag(a.field("IsFavorite"), profile);
    row["banned"] = profileFlag(a.field("IsBanned"), profile);
    row["inLibrary"] = inLibrary(a);
    row["service"] = serviceOf((a.fields.contains("ContentSource") ? a.field("ContentSource") : a.field("Source")).toInt());
    // show_album_type: the "More from" group (DeemphasizedMainAlbums) names each album's type.
    row["showType"] = groupType == "DeemphasizedMainAlbums";
    return row;
}

// The people of one credit type on a track (CreditType: Composer 1, Conductor 2, MainPerformer 3, Performer 4,
// Ensemble 5, Production 6).
Json creditPeople(const ObjectGraph &g, const RoonObject &t, std::initializer_list<int> types)
{
    Json out = Json::array();
    std::set<uint64_t> seen;
    if (const RoonObject *list = g.object(t.ref("Credits")))
        for (const Value &c : list->items) {
            const int type = c.get("Type").toInt();
            if (std::find(types.begin(), types.end(), type) == types.end())
                continue;
            const RoonObject *p = g.object(c.get("Performer").refOid());
            if (!p || p->str("Name").empty() || !seen.insert(p->oid).second)
                continue;
            out.push_back(Json{{"key", std::to_string(p->field("PerformerId").toULongLong())}, {"oid", std::to_string(p->oid)},
                               {"name", performerName(*p)}});
        }
    return out;
}

} // namespace

// ---- state ------------------------------------------------------------------------------------------------------------------

struct LiveSource2::DiscographyState {
    struct Panel {
        uint64_t browser = 0;           // the Core's browser, retained
        int seq = 0;                    // bumped by every reload: answers to an older one are dropped
        int loaded = 0;                 // groups asked to Load (recordings: a window at a time)
        std::string key;                // the artist the browser belongs to
        std::vector<uint64_t> held;     // the applied filter objects, retained while the view applies them
        int turn = 0;                   // the discography: bumped by every showDiscography()
        std::map<std::pair<std::string, std::string>, int> windows;   // ... by a group's type and collaborator: albums asked for
    };
    Panel disco, recordings, works, work;
    // nugs (Shows tab, strips)
    std::vector<uint64_t> shows;   // AlbumLite oids of the loaded pages, retained
    int showsTotal = 0;
    bool showsLoading = false;
    int showsSeq = 0;
    std::vector<uint64_t> strips;   // the strips' albums, retained
    // the album page's sections and the disc versions dialog
    int albumSeq = 0;
    std::vector<uint64_t> albumHeld;
    uint64_t discAlbum = 0;
    int discSeq = 0;
    std::map<uint64_t, std::string> discAlbums;   // a disc's metadata album: the key of the album to open for it
    int folderSeq = 0;
};

LiveSource2::DiscographyState &LiveSource2::discography()
{
    if (!m_discography)
        m_discography = std::make_shared<DiscographyState>();
    return *m_discography;
}

namespace {
void holdFilters(Session &s, std::vector<uint64_t> &held, const Json &filters)
{
    const std::vector<uint64_t> now = filterOids(filters);
    for (uint64_t o : now)
        s.retain(o);
    for (uint64_t o : std::exchange(held, now))
        s.release(o);
}
} // namespace

// ---- commands ------------------------------------------------------------------------------------------------------------

bool LiveSource2::handleDiscographyCommand(const std::string &command, const Json &args)
{
    static const std::set<std::string> mine = {"artistDiscographyView", "artistRecordingsView", "artistRecordingsMore", "artistDiscographyMore",
                                               "artistShowsMore", "discVersions", "discVersionsClear"};
    if (!mine.contains(command))
        return false;
    if (!m_session || m_session->state() != Session::State::Ready)
        return true;
    DiscographyState &d = discography();
    if (command == "artistDiscographyView" || command == "artistRecordingsView") {
        const bool disco = command == "artistDiscographyView";
        const Json view = asObject(jget(args, "view"));
        holdFilters(*m_session, (disco ? d.disco : d.recordings).held, jget(view, "focus"));
        m_roon.props().merge("artist", Json{{disco ? "discographyView" : "recordingsView", view}});
        if (disco)
            loadDiscography();
        else
            loadRecordings();
        return true;
    }
    if (command == "artistDiscographyMore") {   // {type, collaborator, count}: so many of the group in all
        int &window = d.disco.windows[std::pair(jstr(args, "type"), jstr(args, "collaborator"))];
        if (jint(args, "count") > window) {
            window = jint(args, "count");
            showDiscography();
        }
        return true;
    }
    if (command == "artistRecordingsMore") {
        moreRecordings();
        return true;
    }
    if (command == "artistShowsMore") {
        loadArtistShows(true);
        return true;
    }
    if (command == "discVersions") {
        loadDiscVersions(jint(args, "disc"), jstr(args, "key"));
        return true;
    }
    // discVersionsClear: the dialog closed.
    ++d.discSeq;
    if (d.discAlbum)
        m_session->release(std::exchange(d.discAlbum, 0));
    Json a = m_roon.album();
    if (a.is_object() && a.contains("discVersions")) {
        a.erase("discVersions");
        m_roon.setAlbum(a);
    }
    return true;
}

// The filter members of a panel's view (its `focus` rows and `modes`): LiveSource2Lists.cpp adds them to the Compositions
// tab's and the composition page's specs.
Fields LiveSource2::detailFocusFields(const std::string &panel, const Json &view)
{
    const auto f = detailFocusOf(panel);
    if (!f)
        return {};
    DiscographyState &d = discography();
    if (m_session) {
        if (panel == "compositions")
            holdFilters(*m_session, d.works.held, jget(view, "focus"));
        else if (panel == "workRecordings" || panel == "workAlbums")
            holdFilters(*m_session, d.work.held, jget(view, "focus"));
    }
    return detailFilterFields(*f, detailClassical(panel), jget(view, "focus"), jget(view, "modes"));
}

bool LiveSource2::detailClassical(const std::string &panel) const
{
    if (!m_session)
        return false;
    const ObjectGraph &g = m_session->graph();
    if (panel == "workRecordings" || panel == "workAlbums") {
        // is_classical_work: any composer IsClassicalComposer.
        const RoonObject *w = g.object(m_workOid);
        for (const RoonObject *p : g.resolveItems(w ? g.object(w->ref("Composers")) : nullptr))
            if (p->field("IsClassicalComposer").toBool())
                return true;
        return false;
    }
    const RoonObject *p = g.object(m_artistOid);
    if (panel == "discography")
        return classicalComposerOnly(p);
    if (panel == "recordings")
        return classicalPerformer(p);
    return p && p->field("IsClassicalComposer").toBool();   // compositions: .is_classical_composer
}

// A browser's FilterInfo -> its Focus panel: the histogram browsers (people, works) are asked to Load once, and each value is
// made once, in turns. apply(columns, counts) is called as they fill; still() says the page still wants it.
void LiveSource2::detailFocusInto(const std::string &panel, uint64_t browser, std::function<bool()> still,
                                  std::function<void(Json, Json)> apply)
{
    const auto f = detailFocusOf(panel);
    if (!f || !m_session || !browser)
        return;
    const bool classical = detailClassical(panel);
    const auto life = m_life.guard();
    auto filtersNow = [this, panel] {
        const Json &a = m_roon.artist();
        if (panel == "discography")
            return asObject(jget(a, "discographyView"));
        if (panel == "recordings")
            return asObject(jget(a, "recordingsView"));
        if (panel == "compositions")
            return asObject(jget(a, "worksView"));
        return asObject(jget(m_roon.work(), "view"));
    };
    struct State {
        std::set<uint64_t> asked;   // this browser's histogram browsers already asked to Load
        std::vector<DetailNeed> needs;
        bool none = false;          // a browser without a FilterInfo has no panel
    };
    const auto st = std::make_shared<State>();
    const auto infoOf = [this, browser]() -> const RoonObject * {
        const RoonObject *b = m_session->graph().object(browser);
        return b ? m_session->graph().object(b->ref("FilterInfo")) : nullptr;
    };
    RowFill fill;
    fill.wanted = [life, still, st] { return life && !st->none && still(); };
    fill.list = [this, f, classical, browser, infoOf, st](std::vector<uint64_t> &ids) {
        const ObjectGraph &g = m_session->graph();
        const RoonObject *info = infoOf();
        if (!info) {
            const RoonObject *b = g.object(browser);
            st->none = b && !b->ref("FilterInfo") && b->loaded;
            return false;
        }
        for (const auto &[member, type] : detailHistogramBrowsers(*f, classical)) {
            const uint64_t hb = info->ref(member);
            const RoonObject *h = g.object(hb);
            if (!hb || !h || !st->asked.insert(hb).second)
                continue;
            const RoonObject *items = g.object(h->ref("Items"));
            const Call c = calls::browserLoad(type, 0, items ? std::max<int>(int(items->items.size()), 1) : 200);
            m_session->call(hb, c.service, c.method, c.types, c.args, [](const CallResult &) {}, 20000);
        }
        st->needs = detailFocusNeeds(*f, classical, m_session->graph(), *info);
        for (const DetailNeed &n : st->needs)
            ids.push_back(n.oid);
        return true;
    };
    fill.row = [this, st](size_t at, uint64_t) { return detailFocusNeed(m_session->graph(), st->needs[at], &LiveSource2::displayName); };
    fill.show = [this, f, classical, infoOf, filtersNow, apply, st](std::vector<Json> rows, bool) {
        const RoonObject *info = infoOf();
        if (!info)
            return;
        std::unordered_map<uint64_t, Json> made;
        made.reserve(rows.size());
        for (size_t i = 0; i < rows.size(); ++i)
            if (rows[i].is_object())
                made.emplace(st->needs[i].oid, std::move(rows[i]));
        const Json view = filtersNow();
        apply(detailFocusColumns(*f, classical, m_session->graph(), *info, jget(view, "focus"), jget(view, "modes"), std::move(made)),
              detailFocusCounts(*info));
    };
    fillRows(std::move(fill));
}

// ---- Discography: albums view (DT-68) ------------------------------------------------------------------------------------

// reload_discography (artistdetails.broo:899-921): Ordering Popularity / Title / OriginalReleaseDate ("Date"),
// OrderingIsAscending = the flip is 'Ascending' (picking a sort sets it: Popularity descending, the others ascending), the
// text filter, RequireInLibrary, RequireIsFavorite and the Focus values; without a streaming service IncludeHidden follows
// Show hidden and DisableEquivalenceBasedDuplicateHandling is set (`!has_streaming_service`, line 909). The spec is
// FilterablePerformerAlbumsBrowser.BuildSpec's (DiscographyVersion 2, Grouping Auto, UiLanguage, LanguagePreferences).
void LiveSource2::loadDiscography()
{
    if (!m_session || !m_artistOid)
        return;
    DiscographyState &d = discography();
    DiscographyState::Panel &p = d.disco;
    if (p.browser)
        m_session->release(std::exchange(p.browser, 0));
    p.windows.clear();
    const int seq = ++p.seq;
    const Json &artistNow = m_roon.artist();
    const std::string key = jstr(artistNow, "key");
    const Json view = asObject(jget(artistNow, "discographyView"));
    const std::string sort = jstrOr(view, "sort", "Popularity");
    const bool ascending = jhas(view, "ascending") && !jget(view, "ascending").is_null() ? jbool(view, "ascending") : sort != "Popularity";
    const bool streaming = !asArray(m_roon.services()).empty();
    Remoting &rem = m_session->remoting();
    Fields filter;
    if (const std::string text = loom::base::trimmed(jstr(view, "text")); !text.empty())
        filter.emplace_back("TextFilter", Value(text));
    if (jbool(view, "library"))
        filter.emplace_back("RequireInLibrary", Value(true));
    if (jbool(view, "favorites"))
        filter.emplace_back("RequireIsFavorite", Value(true));
    for (auto &fv : detailFilterFields(DetailFocus::Discography, detailClassical("discography"), jget(view, "focus"), jget(view, "modes")))
        filter.push_back(std::move(fv));
    const Bytes spec = buildStruct(rem, "Sooloos.Broker.Api.AlbumBrowserSpec",
        {{"UiLanguage", Value(std::string("en"))}, {"DiscographyVersion", Value(2)},
         {"LanguagePreferences", Value(stringListMember(g_nameLanguages))},
         {"Grouping", Value(std::string("Auto"))}, {"Ordering", Value(discographyOrdering(sort))},
         {"OrderingIsAscending", Value(ascending)}, {"IncludeHidden", Value(!streaming && showHidden())},
         {"DisableEquivalenceBasedDuplicateHandling", Value(!streaming)},
         {"Filter", Value(buildStruct(rem, "Sooloos.Broker.Api.AlbumBrowserFilter", filter))}});
    const auto life = m_life.guard();
    auto wanted = [this, life, seq, key] { return life && seq == discography().disco.seq && hasKey(m_roon.artist(), key); };
    auto merge = [this, wanted](Json add) {
        if (wanted())
            m_roon.props().merge("artist", std::move(add));
    };
    // The page's views (the View menu: no Recordings for classical composers only, artistdetails.broo:4614-4629).
    {
        const RoonObject *perf = m_session->graph().object(m_artistOid);
        merge(Json{{"discographyLoading", true}, {"discographyStatus", "InProgress"},
                   {"discographyViews", classicalComposerOnly(perf) ? Json::array({"albums"}) : Json::array({"albums", "recordings"})},
                   {"classicalPerformer", classicalPerformer(perf)}, {"classicalComposerOnly", classicalComposerOnly(perf)}});
    }
    const Call c = calls::browsePerformerAlbums(profileObjectOid(), m_artistOid, spec);
    m_session->call(m_session->serviceOid("Library"), c.service, c.method, c.types, c.args, [this, wanted, merge, seq](const CallResult &r) {
        if (!wanted())
            return;
        const Value v = r.success ? m_session->graph().decodeReturnValue(r.payload) : Value();
        if (!v.isRef()) {
            // discography_failed: "Discography unavailable" + the advice line (artistdetails.broo:4838-4841).
            merge(Json{{"discographyLoading", false}, {"discographyStatus", r.success ? "Error" : r.status},
                       {"discographyStatusText", "Discography unavailable"},
                       {"discographyStatusDetail", "Make sure your storage device is connected or check your internet connection and "
                                                   "streaming services settings."},
                       {"discography", Json::array()}});
            return;
        }
        const uint64_t browser = v.refOid();
        m_session->retain(browser);
        discography().disco.browser = browser;
        showDiscography();
        detailFocusInto("discography", browser, wanted, [merge](Json cols, Json counts) {
            Json add = Json::object();
            add["discographyFocus"] = std::move(cols);
            add["discographyFocusCounts"] = std::move(counts);
            merge(std::move(add));
        });
    }, 20000);
}

// The groups of the discography with their albums: all of them, or as many of each group as `m_discographyWindow` says and
// artistDiscographyMore has asked for since.
void LiveSource2::showDiscography()
{
    DiscographyState::Panel &p = discography().disco;
    const uint64_t browser = p.browser;
    if (!m_session || !browser)
        return;
    const auto life = m_life.guard();
    const std::string key = jstr(m_roon.artist(), "key");
    const auto wanted = [this, life, seq = p.seq, turn = ++p.turn, key] {
        return life && seq == discography().disco.seq && turn == discography().disco.turn && hasKey(m_roon.artist(), key);
    };
    const auto merge = [this, wanted](Json add) {
        if (wanted())
            m_roon.props().merge("artist", std::move(add));
    };
    struct Group {
        std::string type, with;
        size_t rows = 0, total = 0;
    };
    struct Groups {
        std::vector<Group> list;
        std::set<uint64_t> asked;          // for the rest
        std::vector<size_t> of;            // by row: its place in `list`
    };
    const auto groups = std::make_shared<Groups>();
    RowFill fill;
    fill.wanted = wanted;
    fill.list = [this, browser, groups](std::vector<uint64_t> &ids) {
        const ObjectGraph &g = m_session->graph();
        const RoonObject *b = g.object(browser);
        if (!b || !g.object(b->ref("Groups")))
            return false;
        groups->list.clear();
        groups->of.clear();
        for (const RoonObject *grp : g.resolveItems(g.object(b->ref("Groups")))) {
            const RoonObject *il = g.object(grp->ref("Items"));
            const size_t total = il ? il->items.size() : 0;
            const size_t most = m_discographyWindow ? size_t(std::max(m_discographyWindow, discography().disco.windows[std::pair(grp->str("Type"), grp->str("CollaboratorName"))])) : SIZE_MAX;
            if (groups->asked.insert(grp->oid).second) {   // a group hands over its first items only (PerformerAlbumsGroup::Load)
                const Call load = calls::browserLoad("PerformerAlbumsGroup", 0, int(std::min(il ? std::max<size_t>(total, 1) : 100, most)));
                m_session->call(grp->oid, load.service, load.method, load.types, load.args,
                                [](const CallResult &) {}, 20000);
            }
            Group group{grp->str("Type"), grp->str("CollaboratorName"), 0, total};
            for (size_t i = 0; i < std::min(total, most); ++i) {
                if (!il->items[i].isRef())
                    continue;
                ids.push_back(il->items[i].refOid());
                groups->of.push_back(groups->list.size());
                ++group.rows;
            }
            groups->list.push_back(std::move(group));
        }
        return true;
    };
    fill.row = [this, groups](size_t at, uint64_t id) -> std::optional<Json> {
        const ObjectGraph &g = m_session->graph();
        const RoonObject *item = g.object(id);
        const uint64_t album = item ? item->ref("Album") : 0;
        const RoonObject *al = g.object(album);
        if (al && !al->str("Title").empty())
            return discographyAlbum(g, *al, m_session->profileId(), groups->list[groups->of[at]].type);
        return item && item->field("LoadState").toInt() == 3 ? std::optional<Json>(Json()) : std::nullopt;   // Failed: the Core has some without an album
    };
    fill.show = [this, wanted, merge, groups](std::vector<Json> rows, bool complete) {
        if (!wanted())
            return;
        const std::string artist = jstr(m_roon.artist(), "name"), artistKey = jstr(m_roon.artist(), "key");
        Json out = Json::array();
        int total = 0;
        size_t at = 0;
        for (const Group &group : groups->list) {
            Json albums = Json::array();
            for (const size_t end = at + group.rows; at < end; ++at)
                if (!rows[at].is_null())
                    albums.push_back(openedFrom(artistKey, group.type, std::move(rows[at])));
            if (albums.empty())
                continue;
            total += int(albums.size());
            const bool more = group.total > group.rows;
            if (more)
                total += int(group.total - group.rows);
            out.push_back(Json{{"type", group.type}, {"title", discographyGroupTitle(group.type, group.with, artist)}, {"viewAllTitle", discographyViewAllText(group.type, group.with)},
                               {"collaborator", group.with}, {"total", int(group.total - group.rows + albums.size())}, {"more", more}, {"albums", std::move(albums)}});
        }
        Json add{{"discographyCount", total}, {"discographyLoading", !complete}, {"discographyStatus", "Loaded"},
                 {"discographyStatusText", ""}, {"discographyStatusDetail", ""}};
        add["discography"] = std::move(out);
        merge(std::move(add));
    };
    fillRows(std::move(fill));
}

// ---- Discography: recordings view (DT-69) --------------------------------------------------------------------------------

// reload_recordings (artistdetails.broo:1056-1069): Ordering Popularity / Title / Date / OriginalReleaseDate ("ReleaseDate"),
// OrderingIsAscending = the flip, RequireIsCompletePerformance = "Only complete performances", Grouping Performance; the
// spec is FilterablePerformerTracksBrowser.BuildSpec's.
void LiveSource2::loadRecordings()
{
    if (!m_session || !m_artistOid)
        return;
    DiscographyState::Panel &p = discography().recordings;
    if (p.browser)
        m_session->release(std::exchange(p.browser, 0));
    p.loaded = 0;
    const int seq = ++p.seq;
    const Json &artistNow = m_roon.artist();
    const std::string key = jstr(artistNow, "key");
    p.key = key;
    const Json view = asObject(jget(artistNow, "recordingsView"));
    const std::string sort = jstrOr(view, "sort", "Popularity");
    // Picking a sort sets the flip: Popularity descending, the others ascending (artistdetails.broo:5240).
    const bool ascending = jhas(view, "ascending") && !jget(view, "ascending").is_null() ? jbool(view, "ascending") : sort != "Popularity";
    Remoting &rem = m_session->remoting();
    Fields filter;
    if (const std::string text = loom::base::trimmed(jstr(view, "text")); !text.empty())
        filter.emplace_back("TextFilter", Value(text));
    if (jbool(view, "library"))
        filter.emplace_back("RequireInLibrary", Value(true));
    if (jbool(view, "favorites"))
        filter.emplace_back("RequireIsFavorite", Value(true));
    if (jboolOr(view, "complete", jbool(m_roon.prefs(), "onlyCompletePerformances")))
        filter.emplace_back("RequireIsCompletePerformance", Value(true));
    for (auto &fv : detailFilterFields(DetailFocus::Recordings, detailClassical("recordings"), jget(view, "focus"), jget(view, "modes")))
        filter.push_back(std::move(fv));
    const Bytes spec = buildStruct(rem, "Sooloos.Broker.Api.TrackBrowserSpec",
        {{"UiLanguage", Value(std::string("en"))}, {"Grouping", Value(std::string("Performance"))},
         {"Ordering", Value(recordingsOrdering(sort))}, {"OrderingIsAscending", Value(ascending)},
         {"Filter", Value(buildStruct(rem, "Sooloos.Broker.Api.TrackBrowserFilter", filter))}, {"IncludeHidden", Value(false)},
         {"LanguagePreferences", Value(stringListMember(g_nameLanguages))}});
    const auto life = m_life.guard();
    auto wanted = [this, life, seq, key] { return life && seq == discography().recordings.seq && hasKey(m_roon.artist(), key); };
    auto merge = [this, wanted](Json add) {
        if (wanted())
            m_roon.props().merge("artist", std::move(add));
    };
    merge(Json{{"recordingsLoading", true}, {"recordingsStatus", "InProgress"}, {"recordings", Json::array()}, {"recordingsTotal", -1}});
    const Call c = calls::browsePerformerTracks(profileObjectOid(), m_artistOid, spec);
    m_session->call(m_session->serviceOid("Library"), c.service, c.method, c.types, c.args, [this, wanted, merge](const CallResult &r) {
        if (!wanted())
            return;
        const Value v = r.success ? m_session->graph().decodeReturnValue(r.payload) : Value();
        if (!v.isRef()) {
            merge(Json{{"recordingsLoading", false}, {"recordingsStatus", r.success ? "Error" : r.status},
                       {"recordingsStatusText", "Recordings unavailable"}, {"recordingsTotal", 0}});
            return;
        }
        const uint64_t browser = v.refOid();
        m_session->retain(browser);
        discography().recordings.browser = browser;
        untilComplete([this, wanted, merge, browser] {
            if (!wanted())
                return true;
            const ObjectGraph &g = m_session->graph();
            const RoonObject *b = g.object(browser);
            const RoonObject *groups = b ? g.object(b->ref("Groups")) : nullptr;
            if (!groups)
                return false;
            merge(Json{{"recordingsTotal", int(groups->items.size())}, {"recordingsStatus", "Loaded"}, {"recordingsStatusText", ""}});
            moreRecordings();
            return true;
        });
        detailFocusInto("recordings", browser, wanted, [merge](Json cols, Json counts) {
            Json add = Json::object();
            add["recordingsFocus"] = std::move(cols);
            add["recordingsFocusCounts"] = std::move(counts);
            merge(std::move(add));
        });
    }, 20000);
}

// The next window of recordings: PerformerTracksGroup::Load per group (the client loads each group's tracks the same way).
void LiveSource2::moreRecordings()
{
    if (!m_session)
        return;
    DiscographyState::Panel &p = discography().recordings;
    const uint64_t browser = p.browser;
    const ObjectGraph &g = m_session->graph();
    const RoonObject *b = g.object(browser);
    const RoonObject *list = b ? g.object(b->ref("Groups")) : nullptr;
    if (!list)
        return;
    const std::string key = jstr(m_roon.artist(), "key");
    if (key != p.key)
        return;   // the browser is another artist's (the page moved on): artistRecordingsView asks again
    const std::vector<const RoonObject *> groups = g.resolveItems(list);
    const int from = p.loaded, to = std::min(int(groups.size()), from + 24);
    const int seq = p.seq;
    const auto life = m_life.guard();
    auto wanted = [this, life, seq, key] { return life && seq == discography().recordings.seq && hasKey(m_roon.artist(), key); };
    p.loaded = to;
    for (int i = from; i < to; ++i) {
        const RoonObject *il = g.object(groups[size_t(i)]->ref("Items"));
        const Call c = calls::browserLoad("PerformerTracksGroup", 0, il ? std::max<int>(int(il->items.size()), 1) : 50);
        m_session->call(groups[size_t(i)]->oid, c.service, c.method, c.types, c.args, [](const CallResult &) {}, 20000);
    }
    const std::string sort = jstrOr(asObject(jget(m_roon.artist(), "recordingsView")), "sort", "Popularity");
    RowFill fill;
    fill.inOrder = true;   // Roon's order: rows up to the first one still loading
    fill.wanted = wanted;
    fill.list = [this, browser](std::vector<uint64_t> &ids) {
        const ObjectGraph &g = m_session->graph();
        const RoonObject *b = g.object(browser);
        const std::vector<const RoonObject *> groups = g.resolveItems(b ? g.object(b->ref("Groups")) : nullptr);
        for (int i = 0; i < discography().recordings.loaded && i < int(groups.size()); ++i)
            ids.push_back(groups[size_t(i)]->oid);
        return b != nullptr;
    };
    fill.row = [this, sort, browser](size_t at, uint64_t id) -> std::optional<Json> {
        const ObjectGraph &g = m_session->graph();
        const RoonObject *b = g.object(browser), *group = g.object(id);
        bool complete = b && group;
        Json row = complete ? artistRecordingRow(g, *b, *group, sort, &complete) : Json();
        if (!complete)
            return std::nullopt;
        row["index"] = int(at);
        return row;
    };
    fill.show = [this, key, total = int(groups.size())](std::vector<Json> rows, bool complete) {
        Json out = Json::array();
        for (Json &row : rows)
            if (!row.is_null())
                out.push_back(std::move(row));
        Json add{{"recordingsLoading", !complete}, {"recordingsMore", discography().recordings.loaded < total}};
        add["recordings"] = std::move(out);
        mergeArtist(key, std::move(add));
    };
    fillRows(std::move(fill));
}

// One `recording` row (artistdetails.broo:5368-5600): the work's title (or the track's), "Performed by", "Composed by",
// "Conducted by", "Featuring", "Performed at" / "Performed" (location and recording date; which of the two labels goes with
// what is inferred: the outline only shows `.date`), "Appears on" + the album, the date the sort uses (release date for
// "ReleaseDate", else the recording date) and the length. performertracksgroup selection: the group's tracks (`oids`).
Json LiveSource2::artistRecordingRow(const ObjectGraph &g, const RoonObject &browser, const RoonObject &group, const std::string &sort, bool *complete) const
{
    const RoonObject *t0 = nullptr;
    for (const RoonObject *item : g.resolveItems(g.object(group.ref("Items")))) {
        t0 = g.object(item->ref("Track"));
        break;
    }
    if (!t0 || t0->str("Title").empty()) {
        *complete = false;
        return Json::object();
    }
    std::string workTitle;
    Json composers = Json::array();
    if (const uint64_t perf = t0->ref("Performance")) {
        const RoonObject *pf = g.object(perf);
        const RoonObject *w = pf ? g.object(pf->ref("Work")) : nullptr;
        if (!pf || (pf->ref("Work") && (!w || w->str("Title").empty()))) {
            *complete = false;
            return Json::object();
        }
        if (w) {
            workTitle = w->str("Title");
            for (const RoonObject *c : g.resolveItems(g.object(w->ref("Composers"))))
                if (!c->str("Name").empty())
                    composers.push_back(Json{{"key", std::to_string(c->field("PerformerId").toULongLong())}, {"oid", std::to_string(c->oid)},
                                             {"name", performerName(*c)}});
        }
    }
    Json row = recordingRow(g, browser, group, workTitle.empty() ? t0->str("Title") : workTitle, complete);
    if (!*complete)
        return row;
    if (!workTitle.empty())
        row["title"] = workTitle;
    // The people of every track of the performance, each list distinct (artistdetails.broo:5386-5389 $ensembles,
    // $conductors, $composers, $mainpeformers). "Performed by" is the ensembles, else the main performers, else the album's
    // performed-by line (5456-5463); "Featuring" is the main performers next to ensembles (5504-5509).
    std::vector<const RoonObject *> tracks;
    for (const RoonObject *item : g.resolveItems(g.object(group.ref("Items"))))
        if (const RoonObject *t = g.object(item->ref("Track")))
            tracks.push_back(t);
    auto people = [&](int type) {
        Json out = Json::array();
        std::set<std::string> seen;
        for (const RoonObject *t : tracks)
            for (const Json &p : creditPeople(g, *t, {type}))
                if (seen.insert(jstr(p, "oid")).second)
                    out.push_back(p);
        return out;
    };
    if (composers.empty())
        composers = people(1);
    const Json ensembles = people(5), mainPerformers = people(3);
    const RoonObject *album = g.object(t0->ref("Album"));
    row["performedBy"] = album ? albumArtistText(*album) : plainCredits(t0->str("PerformedBy"));
    row["performedByPeople"] = !ensembles.empty() ? ensembles : mainPerformers;
    row["composedBy"] = composers;
    row["conductedBy"] = people(2);
    row["featuring"] = !ensembles.empty() ? mainPerformers : Json::array();
    row["ensembles"] = ensembles;
    row["mainPerformers"] = mainPerformers;
    const Ymd start = ymdOf(t0->field("PerformanceStartDate"));
    const Ymd end = ymdOf(t0->field("PerformanceEndDate"));
    const std::string location = t0->str("PerformanceLocation");
    std::string when = dateWords(start);
    if (const std::string e = dateWords(end); !e.empty() && e != when && !when.empty())
        when += " – " + e;
    row["performedLabel"] = location.empty() ? "Performed" : "Performed at";
    row["performedText"] = location.empty() ? when : when.empty() ? location : location + ", " + when;
    row["recordingDate"] = when;
    Ymd released = album ? ymdOf(album->field("OriginalReleaseDate")) : Ymd{};
    if (released.y <= 0 && album)
        released = ymdOf(album->field("ReleaseDate"));
    row["releaseDate"] = dateWords(released);
    row["dateText"] = sort == "ReleaseDate" ? dateWords(released) : when;
    row["appearsOn"] = album ? albumTitle(*album) : std::string();
    return row;
}

// ---- nugs: the Shows tab and the strips (DT-67, DT-32) -----------------------------------------------------------------------

// The Shows tab (artistdetails.broo:7044-7124, shows_nugs_releases): VirtualNugsAlbumBrowserGeneric ArtistReleases, pages of
// 30 from Nugs::GetArtistReleases, only while nugs can stream (else Status NotLoggedIn); "Loading shows...", "No nugs
// releases found"; the year labels come from each show's ShowPerformanceDate (method_get_sections). The tab shows when the
// browser has items (forceshowstab || .nugs_releases_browser.count). The nugs_recent_releases strip (heading "Shows", tabs
// "Latest" / "Popular") is GetArtistRecentReleases / GetPopularArtistReleases(performer, 0, 30) (artistdetails.broo:2620-2640).
void LiveSource2::loadArtistShows(bool more)
{
    if (!m_session || !m_artistOid)
        return;
    DiscographyState &d = discography();
    const RoonObject *nugs = m_session->graph().first("Nugs");
    const bool loggedIn = nugs && nugs->field("LoginStatus").toInt() == 4;   // LoginStatus.LoginSucceeded
    const std::string key = jstr(m_roon.artist(), "key");
    const auto life = m_life.guard();
    if (!more) {
        ++d.showsSeq;
        for (uint64_t o : std::exchange(d.shows, {}))
            m_session->release(o);
        for (uint64_t o : std::exchange(d.strips, {}))
            m_session->release(o);
        d.showsTotal = 0;
        d.showsLoading = false;
    }
    // Without a nugs session Roon makes neither the Shows browser nor the strip (artistdetails.broo:956, 2604). The grid's
    // pages also need an account that can stream (VirtualNugsAlbumBrowserGeneric.LoadPage: else Status NotLoggedIn, the
    // browser stays empty and there is no Shows tab); the strip only needs the session.
    if (!loggedIn || !nugs)
        return;
    const bool grid = nugs->field("IsStreamingCapable").toBool() && !d.showsLoading && !(more && int(d.shows.size()) >= d.showsTotal);
    if (more && !grid)
        return;
    const int seq = d.showsSeq;
    auto wanted = [this, life, seq, key] { return life && seq == discography().showsSeq && hasKey(m_roon.artist(), key); };
    // Rows of loaded AlbumLites, refilled until each has its title.
    auto publish = [this, wanted](const std::string &field, const std::vector<uint64_t> &oids, Json extra) {
        if (!wanted())
            return true;
        const ObjectGraph &g = m_session->graph();
        bool complete = true;
        Json rows = Json::array();
        // method_get_sections: one section per run of shows with the same performance year, in the order loaded.
        Json sections = Json::array();
        for (uint64_t oid : oids) {
            const RoonObject *a = g.object(oid);
            if (!a || a->str("Title").empty()) {
                complete = false;
                continue;
            }
            Json row = albumCard(g, *a);
            const Ymd sd = ymdOf(a->field("ShowPerformanceDate"));
            row["year"] = sd.y > 0 ? std::to_string(sd.y) : std::string();
            row["showDate"] = dateWords(sd);
            row["isShow"] = true;
            if (sd.y > 0) {
                const std::string y = std::to_string(sd.y);
                if (!sections.empty() && jstr(sections.back(), "label") == y)
                    sections.back()["count"] = jint(sections.back(), "count") + 1;
                else
                    sections.push_back(Json{{"label", y}, {"count", 1}});
            }
            rows.push_back(row);
        }
        Json obj = merged(asObject(jget(m_roon.artist(), field)), extra);
        obj["rows"] = rows;
        if (field == "shows")
            obj["sections"] = sections;
        m_roon.props().merge("artist", Json{{field, obj}});
        return complete;
    };
    // PartialList<AlbumLite> {Items, Offset, TotalCount} (inline or as an object) -> its album oids.
    auto partial = [this](const CallResult &r, int *total) {
        std::vector<uint64_t> refs;
        const ObjectGraph &g = m_session->graph();
        const Value v = g.decodeReturnValue(r.payload);
        ValueMap root = v.toMap();
        if (v.isRef())
            if (const RoonObject *o = g.object(v.refOid()))
                for (const auto &[f, fv] : o->fields)
                    root[f] = fv;
        const auto it = root.find("Items");
        const Value items = it == root.end() ? Value() : it->second;
        if (items.isRef()) {
            for (const RoonObject *o : g.resolveItems(g.object(items.refOid())))
                refs.push_back(o->oid);
        } else if (items.isBytes()) {
            BinaryReader rd(items.toByteArray());
            const uint32_t n = rd.flexInt();
            for (uint32_t i = 0; i < n && rd.ok(); ++i)
                refs.push_back(rd.flexLong());
        }
        const auto tc = root.find("TotalCount");
        *total = tc == root.end() ? int(refs.size()) : tc->second.toInt();
        return refs;
    };
    const int offset = more ? int(d.shows.size()) : 0;
    if (grid) {
        d.showsLoading = true;
        if (!more)
            m_roon.setArtist(merged(m_roon.artist(), Json{{"shows", Json{{"loading", true}, {"loadingText", "Loading shows..."}, {"rows", Json::array()},
                                                                         {"empty", "No nugs releases found"}, {"total", -1}}}}));
        const Call c = calls::nugsArtistAlbums("GetArtistReleases", m_artistOid, offset, 30);
        m_session->call(nugs->oid, c.service, c.method, c.types, c.args, [this, wanted, publish, partial](const CallResult &r) {
            if (!wanted())
                return;
            DiscographyState &d = discography();
            d.showsLoading = false;
            if (!r.success) {
                m_roon.setArtist(merged(m_roon.artist(), Json{{"shows", merged(asObject(jget(m_roon.artist(), "shows")),
                                                                               Json{{"loading", false}, {"status", r.status}})}}));
                return;
            }
            int total = 0;
            const std::vector<uint64_t> refs = partial(r, &total);
            for (uint64_t o : refs)
                m_session->retain(o);
            d.shows.insert(d.shows.end(), refs.begin(), refs.end());
            d.showsTotal = refs.size() < 30 ? int(d.shows.size()) : std::max(total, int(d.shows.size()));
            const std::vector<uint64_t> oids = d.shows;
            const Json extra{{"loading", false}, {"total", d.showsTotal}, {"more", int(oids.size()) < d.showsTotal}, {"status", "Loaded"}};
            untilComplete([publish, oids, extra] { return publish("shows", oids, extra); });
        }, 20000);
    }
    if (more)
        return;
    // The strip: both tabs, 30 each.
    auto strip = std::make_shared<std::map<std::string, std::vector<uint64_t>>>();
    for (const char *method : {"GetArtistRecentReleases", "GetPopularArtistReleases"}) {
        const std::string tab = std::string(method) == "GetArtistRecentReleases" ? "latest" : "popular";
        const Call s = calls::nugsArtistAlbums(method, m_artistOid, 0, 30);
        m_session->call(nugs->oid, s.service, s.method, s.types, s.args, [this, wanted, publish, partial, strip, tab](const CallResult &r) {
            if (!wanted() || !r.success)
                return;
            int total = 0;
            const std::vector<uint64_t> refs = partial(r, &total);
            for (uint64_t o : refs)
                m_session->retain(o);
            DiscographyState &d = discography();
            d.strips.insert(d.strips.end(), refs.begin(), refs.end());
            (*strip)[tab] = refs;
            untilComplete([this, wanted, strip] {
                if (!wanted())
                    return true;
                const ObjectGraph &g = m_session->graph();
                bool complete = true;
                Json box{{"title", "Shows"}, {"tabs", Json::array({"Latest", "Popular"})}};
                for (const auto &[t, oids] : *strip) {
                    Json rows = Json::array();
                    for (uint64_t oid : oids) {
                        const RoonObject *a = g.object(oid);
                        if (!a || a->str("Title").empty()) {
                            complete = false;
                            continue;
                        }
                        Json row = albumCard(g, *a);
                        row["showDate"] = dateWords(ymdOf(a->field("ShowPerformanceDate")));
                        rows.push_back(row);
                    }
                    box[t] = rows;
                }
                m_roon.props().merge("artist", Json{{"nugsRecent", box}});
                return complete;
            });
        }, 20000);
    }
}

// ---- the album page: more_from_genre and the nugs boxes (DT-32) -------------------------------------------------------------

// albumdetails.broo:2701-2722: GetOneBoxMoreFromGenre(album, profile) when the Core supports it (SupportsOneBoxMoreFromGenre;
// header "Explore" + the genre, subheader "<start>-<end>"), and while nugs is logged in nugs_artist_live_shows ("More shows
// from " + the album's performers; tabs "Latest" / "Popular": GetArtistRecentReleases / GetPopularArtistReleases of the album's
// first main performer, 0..100) and nugs_fans_also_listened_to (GetSimilarReleases(album, 0, 100)).
void LiveSource2::loadAlbumSections(uint64_t album, std::function<void(const Json &)> apply)
{
    if (!m_session || !album)
        return;
    DiscographyState &d = discography();
    const int seq = ++d.albumSeq;
    for (uint64_t o : std::exchange(d.albumHeld, {}))
        m_session->release(o);
    const auto life = m_life.guard();
    const RoonObject *lib = m_session->graph().object(m_session->serviceOid("Library"));
    if (lib && lib->field("SupportsOneBoxMoreFromGenre").toBool())   // $broker.library.supports_get_onebox_more_from_genre
        oneBox("GetOneBoxMoreFromGenre", "AlbumLite", album, "ResultCallback<DataList<OneBox_MoreFromGenre>>",
               [](const ObjectGraph &g, const Value &v, bool *complete) -> Json {
            Json boxes = Json::array();
            const RoonObject *list = g.object(v.refOid());
            if (!list && v.refOid())
                *complete = false;
            for (const Value &b : list ? list->items : ValueList{}) {
                Json albums = Json::array();
                for (const RoonObject *a : g.resolveItems(g.object(b.get("Albums").refOid()))) {
                    if (a->str("Title").empty()) {
                        *complete = false;
                        continue;
                    }
                    albums.push_back(albumCard(g, *a));
                }
                const Value sy = b.get("StartYear"), ey = b.get("EndYear");
                const std::string years = sy.isValid() && ey.isValid() && sy.toInt() > 0
                                              ? std::format("{}-{}", sy.toInt(), ey.toInt()) : std::string();
                boxes.push_back(Json{{"genre", b.get("Genre").toString()}, {"header", "Explore"}, {"title", b.get("Genre").toString()},
                                     {"startYear", sy.isValid() ? Json(sy.toInt()) : Json(nullptr)},
                                     {"endYear", ey.isValid() ? Json(ey.toInt()) : Json(nullptr)}, {"subheader", years},
                                     {"albums", albums}});
            }
            return Json{{"moreFromGenre", boxes}};
        }, apply);
    const RoonObject *nugs = m_session->graph().first("Nugs");
    if (!nugs || nugs->field("LoginStatus").toInt() != 4)
        return;
    const RoonObject *full = m_session->graph().object(album);
    uint64_t performer = 0;
    for (const RoonObject *p : m_session->graph().resolveItems(full ? m_session->graph().object(full->ref("MainPerformers")) : nullptr)) {
        performer = p->oid;
        break;
    }
    auto wanted = [this, life, seq] { return life && seq == discography().albumSeq; };
    auto boxes = std::make_shared<std::map<std::string, std::vector<uint64_t>>>();
    auto publish = [this, wanted, boxes, album, apply] {
        if (!wanted())
            return true;
        const ObjectGraph &g = m_session->graph();
        bool complete = true;
        auto rowsOf = [&](const std::string &k) {
            Json rows = Json::array();
            const auto it = boxes->find(k);
            for (uint64_t oid : it == boxes->end() ? std::vector<uint64_t>{} : it->second) {
                const RoonObject *a = g.object(oid);
                if (!a || a->str("Title").empty()) {
                    complete = false;
                    continue;
                }
                Json row = albumCard(g, *a);
                row["showDate"] = dateWords(ymdOf(a->field("ShowPerformanceDate")));
                rows.push_back(row);
            }
            return rows;
        };
        const RoonObject *al = g.object(album);
        const std::string by = al ? albumArtistText(*al) : std::string();
        Json add = Json::object();
        if (boxes->contains("latest") || boxes->contains("popular"))
            add["nugsLiveShows"] = Json{{"title", "More shows from " + by}, {"tabs", Json::array({"Latest", "Popular"})},
                                        {"latest", rowsOf("latest")}, {"popular", rowsOf("popular")}};
        if (boxes->contains("similar"))
            add["nugsFansAlsoListenedTo"] = Json{{"albums", rowsOf("similar")}};
        apply(add);
        return complete;
    };
    auto ask = [this, nugs, wanted, boxes, publish](const Call &c, const std::string &box) {
        m_session->call(nugs->oid, c.service, c.method, c.types, c.args, [this, wanted, boxes, publish, box](const CallResult &r) {
            if (!wanted() || !r.success)
                return;
            const ObjectGraph &g = m_session->graph();
            const Value v = g.decodeReturnValue(r.payload);
            ValueMap root = v.toMap();
            if (v.isRef())
                if (const RoonObject *o = g.object(v.refOid()))
                    for (const auto &[f, fv] : o->fields)
                        root[f] = fv;
            std::vector<uint64_t> refs;
            const auto it = root.find("Items");
            if (it != root.end() && it->second.isRef()) {
                for (const RoonObject *o : g.resolveItems(g.object(it->second.refOid())))
                    refs.push_back(o->oid);
            } else if (it != root.end() && it->second.isBytes()) {
                BinaryReader rd(it->second.toByteArray());
                const uint32_t n = rd.flexInt();
                for (uint32_t i = 0; i < n && rd.ok(); ++i)
                    refs.push_back(rd.flexLong());
            }
            for (uint64_t o : refs)
                m_session->retain(o);
            DiscographyState &d = discography();
            d.albumHeld.insert(d.albumHeld.end(), refs.begin(), refs.end());
            (*boxes)[box] = refs;
            untilComplete(publish);
        }, 20000);
    };
    if (performer) {
        ask(calls::nugsArtistAlbums("GetArtistRecentReleases", performer, 0, 100), "latest");
        ask(calls::nugsArtistAlbums("GetPopularArtistReleases", performer, 0, 100), "popular");
    }
    ask(calls::nugsSimilarReleases(album, 0, 100), "similar");
}

// ---- the Versions tab (DT-29) and the disc versions dialog (DT-41) ------------------------------------------------------------

// One AlternateAlbumVersion's facts as version_item draws them (albumdetails.broo:5930-6011): the version name, "N tracks",
// the formats ("Mixed track formats" when there are several), the TIDAL / Qobuz / KKBOX marks (on_tidal: the album's
// ContentSource or any of ContentSources), the dynamic range, the storage locations' relative paths, and whether the version
// can be added to the library (a streaming version: itemAction addLibrary with its oid).
void LiveSource2::versionFacts(const ObjectGraph &g, const ValueMap &v, const RoonObject &album, Json &row)
{
    auto at = [&v](const char *k) -> Value {
        const auto it = v.find(k);
        return it == v.end() ? Value() : it->second;
    };
    row["version"] = at("Version").toString().empty() ? album.str("Version") : at("Version").toString();
    const int tracks = at("TrackCount").toInt();
    row["tracksText"] = tracks == 1 ? std::string("1 track") : std::format("{} tracks", tracks);
    std::vector<std::string> formats;
    for (const Value &f : g.decodeInlineList(at("Formats").toByteArray(), PropType::String))
        if (!f.toString().empty())
            formats.push_back(f.toString());
    Json fj = Json::array();
    for (const std::string &f : formats)
        fj.push_back(f);
    row["formats"] = fj;
    row["formatText"] = formats.size() > 1 ? std::string("Mixed track formats") : formats.empty() ? std::string() : formats.front();
    int sources = (album.fields.contains("ContentSource") ? album.field("ContentSource") : album.field("Source")).toInt();
    for (const Value &s : g.decodeInlineList(at("ContentSources").toByteArray(), PropType::Int))
        sources |= s.toInt();
    row["onTidal"] = bool(sources & 0x80);
    row["onQobuz"] = bool(sources & 0x100);
    row["onKkbox"] = bool(sources & 0x800);
    row["isLocal"] = bool(sources & 1);
    const double lr = album.field("LoudnessRange").toDouble();
    row["dynamicRange"] = lr > 0 ? std::format("{}", int(lr + 0.5)) : std::string();
    Json paths = Json::array();
    for (const Value &loc : g.decodeInlineList(at("ContentLocations").toByteArray()))
        if (!loc.get("RelativePath").toString().empty())
            paths.push_back(loc.get("RelativePath").toString());
    row["storageLocations"] = paths;
    row["canAddToLibrary"] = !inLibrary(album) && (sources & (0x80 | 0x100 | 0x800)) != 0;
}

std::string LiveSource2::discAlbumKey(uint64_t metadataAlbum) const
{
    if (!m_discography || !metadataAlbum)
        return {};
    const auto it = m_discography->discAlbums.find(metadataAlbum);
    return it == m_discography->discAlbums.end() ? std::string() : it->second;
}

// method_disc_openable_albums: Disc.MemberAlbumId is a metadata album. Library::GetAlbum doesn't know those, so the Core is
// asked which album to open for each, and discs without one get no "Other versions".
void LiveSource2::askDiscAlbums(const RoonObject &album, std::string &asked)
{
    const RoonObject *discs = album.field("HidesDiscMetadata").toBool() ? nullptr : m_session->graph().object(album.ref("Discs"));
    std::vector<uint64_t> ids;
    std::vector<std::string> titles;
    std::string ask;
    for (const Value &d : discs ? discs->items : ValueList{})
        if (const uint64_t id = d.get("MemberAlbumId").toULongLong()) {
            ids.push_back(id);
            titles.push_back(d.get("Title").toString());
            ask += std::to_string(id) + "=" + titles.back() + "\n";
        }
    if (ids.empty() || std::exchange(asked, ask) == ask)
        return;
    const Call c = calls::openableAlbums(ids, titles);
    m_session->call(m_session->serviceOid("Library"), c.service, c.method, c.types, c.args,
                    [this, life = m_life.guard(), oid = album.oid, ids](const CallResult &r) {
        if (!life || !m_session || !r.success)
            return;
        const ObjectGraph &g = m_session->graph();
        std::map<uint64_t, std::string> &open = discography().discAlbums;
        for (uint64_t id : ids)
            open.erase(id);
        for (const Value &v : g.decodeListReturn(r.payload))
            if (const RoonObject *a = g.object(v.get("Album").refOid()); a && a->field("AlbumId").toULongLong())
                open[v.get("MetadataAlbumId").toULongLong()] = std::to_string(a->field("AlbumId").toULongLong());
        const RoonObject *al = g.object(oid);
        if (m_albumOid != oid || !al)
            return;
        Json headers = jget(m_roon.album(), "discHeaders");
        const RoonObject *discs = g.object(al->ref("Discs"));
        for (const Value &d : discs ? discs->items : ValueList{})
            if (const std::string n = std::to_string(d.get("MediaNumber").toInt()); headers.is_object() && headers.contains(n))
                headers[n]["memberAlbumKey"] = discAlbumKey(d.get("MemberAlbumId").toULongLong());
        m_roon.props().merge("album", Json{{"discHeaders", headers}});
    });
}

// dialog_disc_versions (albumdetails.broo:6226-6367): the disc's member album (askDiscAlbums() has found the one to open) ->
// create_album_detail -> load), then its alternate_album_versions.by_quality: library albums first, non-duplicates first,
// FLAC first, then by bit rate, MQA rate and explicit content (brooexposure_BROKERAlternateAlbumVersions). Rows: the version,
// "N tracks", "Mixed track formats" or the format, the library / TIDAL / Qobuz / KKBOX marks; "notfound" when the album does
// not load (library.album_disc_version_unavailable).
void LiveSource2::loadDiscVersions(int disc, const std::string &memberKey)
{
    DiscographyState &d = discography();
    const int seq = ++d.discSeq;
    if (d.discAlbum)
        m_session->release(std::exchange(d.discAlbum, 0));
    const Json &albumNow = m_roon.album();
    const std::string albumKey = jstr(albumNow, "key");
    std::string key = memberKey;
    if (key.empty())
        key = jstr(jget(asObject(jget(albumNow, "discHeaders")), std::to_string(disc)), "memberAlbumKey");
    auto set = [this, albumKey](const Json &dv) {
        if (jstr(m_roon.album(), "key") == albumKey)
            m_roon.props().merge("album", Json{{"discVersions", dv}});
    };
    Json base{{"disc", disc}, {"memberAlbumKey", key}, {"title", "Other versions"}, {"loading", true}, {"rows", Json::array()}};
    const uint64_t id = loom::base::parseUInt64(key).value_or(0);
    if (!id) {
        base["loading"] = false;
        base["status"] = "notfound";
        set(base);
        return;
    }
    set(base);
    const auto life = m_life.guard();
    const Call c = calls::getAlbumById(id);
    m_session->call(m_session->serviceOid("Library"), c.service, c.method, c.types, c.args, [this, life, seq, set, base](const CallResult &r) {
        if (!life || seq != discography().discSeq)
            return;
        const Value v = r.success ? m_session->graph().decodeReturnValue(r.payload) : Value();
        if (!v.isRef()) {
            Json out = base;
            out["loading"] = false;
            out["status"] = "notfound";
            set(out);
            return;
        }
        discography().discAlbum = v.refOid();
        m_session->retain(v.refOid());
        const uint64_t full = v.refOid();
        untilComplete([this, life, seq, set, base, full] {
            if (!life || seq != discography().discSeq)
                return true;
            const ObjectGraph &g = m_session->graph();
            const RoonObject *al = g.object(full);
            if (!al || !al->loaded)
                return false;
            const Value avField = al->field("AlternateAlbumVersions");
            const RoonObject *avObj = avField.isRef() ? g.object(avField.refOid()) : nullptr;
            const ValueMap avMap = avField.toMap();
            if (avField.isRef() && !avObj)
                return false;
            struct V {
                Json row;
                bool library, duplicate, flac, explicitContent;
                int64_t bitrate;
                int mqa;
            };
            std::vector<V> vs;
            bool complete = al->field("AlternateVersionsReady").toBool();   // the streaming ones are looked up by the Core after the rest
            for (const char *group : {"LibraryGroupVersions", "LibraryOtherVersions", "StreamingVersions"}) {
                uint64_t listOid = avObj ? avObj->ref(group) : 0;
                if (!avObj) {
                    const auto gi = avMap.find(group);
                    listOid = gi == avMap.end() ? 0 : gi->second.refOid();
                }
                const RoonObject *list = g.object(listOid);
                if (listOid && !list) {
                    complete = false;
                    continue;
                }
                for (const Value &item : list ? list->items : ValueList{}) {
                    const ValueMap x = item.isMap() ? item.toMap() : ValueMap{};
                    const auto ai = x.find("Album");
                    const RoonObject *va = g.object(x.empty() ? item.refOid() : ai == x.end() ? 0 : ai->second.refOid());
                    if (!va)
                        continue;   // by_quality drops versions without an album
                    if (va->str("Title").empty()) {
                        complete = false;
                        continue;
                    }
                    Json row = albumRow(g, *va);
                    versionFacts(g, x, *va, row);
                    const RoonObject *fmt = g.object(va->ref("AlbumFormat"));
                    const int mqa = fmt ? fmt->field("MQASampleRate").toInt() : 0;
                    const int64_t rate = !fmt ? 0 : mqa ? 1728000
                                         : fmt->field("SampleRate").toInt() && fmt->field("BitsPerSample").toInt()
                                             ? int64_t(fmt->field("SampleRate").toInt()) * fmt->field("BitsPerSample").toInt() : 705600;
                    vs.push_back({row, va->field("LibraryAlbumId").isValid() && va->field("LibraryAlbumId").toULongLong() != 0,
                                  va->field("IsDuplicate").toBool(), fmt && fmt->field("Format").toInt() == 1,
                                  va->field("ContainsExplicitContent").toBool(), rate, mqa});
                }
            }
            std::stable_sort(vs.begin(), vs.end(), [](const V &a, const V &b) {
                if (a.library != b.library)
                    return a.library;
                if (a.duplicate != b.duplicate)
                    return !a.duplicate;
                if (a.flac != b.flac)
                    return a.flac;
                if (a.bitrate != b.bitrate)
                    return a.bitrate > b.bitrate;
                if (a.mqa != b.mqa)
                    return a.mqa > b.mqa;
                return a.explicitContent && !b.explicitContent;
            });
            Json rows = Json::array();
            for (const V &x : vs)
                rows.push_back(x.row);
            Json out = base;
            out["loading"] = !complete;
            out["status"] = "loaded";
            out["rows"] = rows;
            set(out);
            return complete;
        }, 40);
    }, 20000);
}

// ---- the also-from view-all page (DT-74) -------------------------------------------------------------------------------------

// component_view_all_also_from's cell (init.broo:5560-5593): the name, "Formed " / "Born " + the birth date in words, the birth
// place, the favorite and banned marks. The rows of the artist page's alsoFrom box carry them, so the page needs no call.
Json LiveSource2::alsoFromPeople(const ObjectGraph &g, uint64_t list, bool groups, bool *complete)
{
    Json rows = peopleIn(g, list, complete);
    const RoonObject *l = g.object(list);
    size_t i = 0;
    for (const Value &item : l ? l->items : ValueList{}) {
        const uint64_t oid = item.isRef() ? item.refOid() : item.get("Performer").refOid();
        const RoonObject *p = g.object(oid);
        if (p && p->typeName.ends_with("PerformerWithExtras"))
            p = g.object(p->ref("Performer"));
        if (!p || p->str("Name").empty() || i >= rows.size())
            continue;   // peopleIn left it out too
        Json &row = rows[i++];
        const std::string date = dateWords(ymdOf(p->field("BirthDate")));
        row["birthDate"] = date;
        row["dateText"] = date.empty() ? std::string() : (groups ? "Formed " : "Born ") + date;
        row["birthPlace"] = p->str("BirthPlace");
        row["favorite"] = profileFlag(p->field("IsFavorite"), g_profileId);
        row["banned"] = profileFlag(p->field("IsBanned"), g_profileId);
    }
    return rows;
}

// ---- the session went away ---------------------------------------------------------------------------------------------------

// Every oid held here belonged to the closed session: forget them without releasing (the next session has its own), and bump
// the sequence numbers so nothing still in flight writes into a page.
void LiveSource2::dropDiscography()
{
    if (!m_discography)
        return;
    DiscographyState &d = *m_discography;
    for (DiscographyState::Panel *p : {&d.disco, &d.recordings, &d.works, &d.work}) {
        p->browser = 0;
        p->held.clear();
        p->key.clear();
        p->loaded = 0;
        ++p->seq;
    }
    d.shows.clear();
    d.strips.clear();
    d.showsTotal = 0;
    d.showsLoading = false;
    ++d.showsSeq;
    d.albumHeld.clear();
    ++d.albumSeq;
    d.discAlbum = 0;
    ++d.discSeq;
    d.discAlbums.clear();
    ++d.folderSeq;
}

// ---- the folder page's counts line (LB-113) -------------------------------------------------------------------------------

// component_phone_folder_browser's $count_string (folderbrowser.broo:1136-1145): "1 folder" / "N folders" and "1 file" /
// "N files" from the running VirtualFolderItemQuery (FolderCount, FileCount), joined by " · ", a part left out when zero.
// Read again whenever the folder query restarts (a filter changes both).
void LiveSource2::watchFolderCounts()
{
    if (!m_session || !m_folderItems)
        return;
    const int seq = ++discography().folderSeq;
    const uint64_t folder = m_folderOid;
    const auto life = m_life.guard();
    untilComplete([this, life, seq, folder] {
        if (!life || seq != discography().folderSeq || folder != m_folderOid)
            return true;
        const uint64_t q = m_folderItems->queryOid();   // PagedQuery2::start zeroed it: nonzero is the new query
        if (!q)
            return false;
        const RoonObject *o = m_session->graph().object(q);
        if (!o || !o->loaded)
            return false;
        const int folders = o->field("FolderCount").toInt(), files = o->field("FileCount").toInt();
        Json info = asObject(m_roon.folderInfo());
        info["folderCount"] = folders;
        info["fileCount"] = files;
        info["countText"] = folderCountText(folders, files);
        m_roon.setFolderInfo(info);
        return true;
    }, 40);
}

} // namespace loom::daemon2
