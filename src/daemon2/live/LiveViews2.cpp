// LiveSource2: the library browsers other than My Albums (Tracks, Artists, Composers, Compositions, History, Genres): the text
// filter, the heart (favourites) filter, the Focus values, and "play everything in view". One criteria builder per page
// (browserCriteria) feeds the query itself, Transport::Play<Kind>Query and Library::Get<Kind>QueryInfo, so a restart site
// never drops the view. Port of src/daemon/LiveViews.cpp. See docs/ipc-protocol.md "Browser views".
#include "LiveSource2.h"
#include "LiveRows2.h"

#include "daemon2/Ipc.h"

#include "roon2/intern/AlbumFocus.h"
#include "roon2/intern/Args.h"
#include "roon2/intern/BrowserFocus.h"
#include "roon2/intern/MoreCalls.h"
#include "roon2/intern/ProfileData.h"
#include "roon2/intern/Session.h"

#include "base/Locale.h"
#include "base/Strings.h"
#include "base/System.h"

#include <format>
#include <set>
#include <utility>

namespace loom::daemon2 {

using namespace loom::intern2;
using namespace loom::daemon2::live;
using loom::base::Bytes;
using loom::base::Json;
using loom::base::jbool;
using loom::base::jget;
using loom::base::jstr;

namespace {

// Per-column search boxes of the Tracks and Compositions tables (TrackFocus / WorkFocus.ToQueryCriteria).
const std::vector<std::pair<const char *, const char *>> kTrackColumnFilters = {
    {"title", "TrackTitleTextFilter"}, {"album", "AlbumTitleTextFilter"}, {"albumArtist", "AlbumPerformedByTextFilter"},
    {"artist", "TrackMainPerformerTextFilter"}, {"composer", "TrackComposerTextFilter"}, {"path", "PathTextFilter"}};
const std::vector<std::pair<const char *, const char *>> kWorkColumnFilters = {
    {"title", "WorkTitleTextFilter"}, {"composer", "WorkComposerTextFilter"}, {"period", "WorkPeriodTextFilter"},
    {"form", "WorkFormTextFilter"}, {"instrumentation", "WorkInstrumentationTextFilter"}};

Fields dedupe(const Fields &in)
{
    Fields out;
    std::set<std::string> seen;
    for (const auto &m : in)
        if (!seen.contains(m.first)) {
            seen.insert(m.first);
            out.push_back(m);
        }
    return out;
}

// "Play" and "Get...QueryInfo" kind of a page.
std::string kindOf(const std::string &page)
{
    return page == "tracks" ? "Track" : page == "artists" ? "Performer"
         : page == "composers" ? "Composer" : page == "works" ? "Work"
         : page == "history" ? "History" : "Album";
}

// Qt's QList::prepend({"UiLanguage", "en"}).
void prependUiLanguage(Fields &c)
{
    c.insert(c.begin(), std::pair<std::string, Value>("UiLanguage", Value(std::string("en"))));
}
} // namespace

namespace live {

Json liveTrackColumns(const ObjectGraph &g, const RoonObject &t, const Bytes &profileId, bool showHidden)
{
    // Credits that haven't arrived yet leave the column short instead of marking the row incomplete: a page re-maps on every
    // flush while any row is incomplete, and a track may simply have no composer.
    Json composers = Json::array();
    std::set<uint64_t> seen;
    auto add = [&](const RoonObject *p) {
        if (!p || p->str("Name").empty() || seen.contains(p->oid))
            return;
        seen.insert(p->oid);
        const Json a = liveArtistRow(g, *p);
        composers.push_back(Json{{"key", jget(a, "key")}, {"oid", jget(a, "oid")}, {"name", jget(a, "name")}});
    };
    if (const RoonObject *perf = g.object(t.ref("Performance")))
        if (const RoonObject *w = g.object(perf->ref("Work")))
            for (const RoonObject *p : g.resolveItems(g.object(w->ref("Composers"))))
                add(p);
    if (const RoonObject *credits = g.object(t.ref("Credits")))
        for (const Value &c : credits->items) {
            if (c.get("Type").toInt() == 1)   // CreditType.Composer
                add(g.object(c.get("Performer").refOid()));
        }
    std::vector<std::string> names;
    for (const Json &c : composers)
        names.push_back(jstr(c, "name"));
    auto ms = [](const Value &v) -> int64_t {
        if (!v.isValid() || v.isNull())
            return 0;
        const int64_t ticks = int64_t(v.toULongLong() & 0x3FFFFFFFFFFFFFFFull);
        return ticks > 621355968000000000LL ? (ticks - 621355968000000000LL) / 10000 : 0;
    };
    auto dateText = [](int64_t msec) {
        return msec > 0 ? loom::base::localeDateShort(loom::base::DateTime::fromMSecsSinceEpoch(msec).date) : std::string();
    };
    const int64_t added = ms(t.field("ImportDate"));
    const Bytes play = t.field(showHidden ? "PlayInfo" : "PlayInfoAggregated").toByteArray();
    const int64_t last = ms(Value(uint64_t(lastPlayedFor(play, profileId))));
    const Value &dr = t.field("LoudnessRange");
    // qRound(double)
    auto qRound = [](double d) { return d >= 0.0 ? int(d + 0.5) : int(d - 0.5); };
    return Json{{"composer", loom::base::join(names, ", ")}, {"composers", composers},
                {"dateAdded", dateText(added)}, {"dateAddedMs", added},
                {"dynamicRange", dr.isValid() && dr.toDouble() > 0 ? std::to_string(qRound(dr.toDouble())) : std::string()},
                {"dynamicRangeValue", dr.isValid() ? dr.toDouble() : 0.0},
                {"plays", playCountFor(play, profileId)},
                {"lastPlayed", dateText(last)}, {"lastPlayedMs", last},
                {"path", t.str("PathName")},
                // The location link (TrackLite is a FolderItem: ContentLocation {LocationId, RelativePath}; Roon's link shows
                // relative_path and opens popup_skipped_path_location): `location` is the storage location's id as `storage`
                // rows and folderInfo carry it (hex), `relativePath` the path inside it.
                {"location", locationHex(t)},
                {"relativePath", t.field("ContentLocation").get("RelativePath").toString()},
                // The row's marks and heart (track_browser row: "Unavailable", "Corrupt", " Live", LRC / lyrics / listen later
                // icons, the source icon, favourite or ban). docs "Library browsers".
                {"available", t.fields.contains("IsAvailable") ? t.field("IsAvailable").toBool() : true},
                {"corrupt", t.field("IsCorrupt").toBool()}, {"isLive", t.field("IsLive").toBool()},
                {"hasLyrics", t.field("HasLyrics").toBool()}, {"hasLrc", t.field("HasLRC").toBool()},
                {"favorite", profileFlag(t.field("IsFavorite"), profileId)}, {"banned", profileFlag(t.field("IsBanned"), profileId)},
                {"listenLater", profileFlag(t.field("IsListenLater"), profileId)},
                {"service", serviceOf((t.fields.contains("ContentSource") ? t.field("ContentSource") : t.field("Source")).toInt())}};
}

} // namespace live

PagedQuery2 *LiveSource2::browserQuery(const std::string &page) const
{
    return page == "tracks" ? m_tracks.get() : page == "artists" ? m_artists.get()
         : page == "composers" ? m_composers.get() : page == "works" ? m_works.get()
         : page == "history" ? m_history.get() : page == "albums" ? m_albums.get() : nullptr;
}

// The criteria a page's query, its Play<Kind>Query and its QueryInfo share: the page's base members, the text filter, the
// heart, the Focus values with their match modes, the sort and the Settings prefs.
Fields LiveSource2::browserCriteria(const std::string &page) const
{
    if (page == "albums")
        return albumsCriteria();
    const Json v = m_roon.browserView(page);
    const std::string filter = loom::base::trimmed(jstr(v, "filter"));
    const bool favorites = jbool(v, "favorites");
    const Json focus = asArray(jget(v, "focus"));
    const Json modes = asObject(jget(v, "modes"));
    const Json columns = asObject(jget(v, "columns"));
    Fields c;
    auto textFilter = [&] {
        if (!filter.empty())
            c.emplace_back("TextFilter", Value(filter));
    };
    auto columnFilters = [&](const std::vector<std::pair<const char *, const char *>> &table) {
        for (const auto &[key, member] : table)
            if (const std::string t = loom::base::trimmed(jstr(columns, key)); !t.empty())
                c.emplace_back(member, Value(t));
    };
    auto heart = [&] {
        if (favorites)
            c.emplace_back("RequireIsFavorite", Value(true));
    };
    auto append = [&](const Fields &more) { c.insert(c.end(), more.begin(), more.end()); };
    if (page == "history") {
        // HistoryFocus.ToQueryCriteria: the text filter (the Core matches track, album and artist names).
        textFilter();
        return c;
    }
    if (page == "tracks") {
        textFilter();
        columnFilters(kTrackColumnFilters);
        heart();
        append(trackFocusCriteria(focus, modes));
        return dedupe(withPrefs("Track", c));
    }
    if (page == "artists") {
        c.emplace_back("RequireIsMainPerformer", Value(true));
        textFilter();
        heart();
        append(performerFocusCriteria(false, focus, modes));
        return dedupe(withPrefs("Performer", c));
    }
    if (page == "composers") {
        c = composersCriteria();
        textFilter();
        heart();
        append(performerFocusCriteria(true, focus, modes));
        return dedupe(withPrefs("Composer", c));
    }
    // works: "My Classical Compositions" when the view's `classical` is on (workbrowser_classical_toggle, $focus.classical).
    if (jbool(v, "classical"))
        c.emplace_back("RequireHasClassicalComposer", Value(true));
    textFilter();
    columnFilters(kWorkColumnFilters);
    heart();
    append(workFocusCriteria(focus, modes));
    return dedupe(withPrefs("Work", c));
}

void LiveSource2::startBrowser(const std::string &page)
{
    if (!m_session || m_session->state() != Session::State::Ready)
        return;
    if (PagedQuery2 *q = browserQuery(page))
        q->start(m_session.get(), browserCriteria(page));
}

bool LiveSource2::handleViewCommand(const std::string &command, const Json &args)
{
    if (command == "browserView") {
        const std::string page = jstr(args, "page");
        const Json view = asObject(jget(args, "view"));
        if (!m_session || m_session->state() != Session::State::Ready)
            return true;   // restartLibrary() runs the query with the view once the link is up
        if (page == "genres") {
            loadList("genres", Json::object());   // the filter is Roon's own client-side one (GenreBrowser._TransformList)
            return true;
        }
        if (!browserQuery(page) || page == "albums")
            return true;
        // Hold what the applied values point at (performers, tags, storage locations) while they're in use.
        const std::vector<uint64_t> held = browserFocusFilterOids(asArray(jget(view, "focus")));
        for (uint64_t o : held)
            m_session->retain(o);
        std::vector<uint64_t> old;
        if (const auto it = m_viewHeld.find(page); it != m_viewHeld.end()) {
            old = std::move(it->second);
            m_viewHeld.erase(it);
        }
        for (uint64_t o : old)
            m_session->release(o);
        m_viewHeld[page] = held;
        startBrowser(page);
        if (m_focusWatched && m_focusPage == page)
            queryFocus();
        return true;
    }
    if (command == "playBrowserView") {
        if (m_session && m_session->state() == Session::State::Ready)
            playBrowserView(jstr(args, "page"), jstr(args, "how"));
        return true;
    }
    return false;
}

// "Play now / Shuffle / Add next / Queue" on Tracks, Artists, Composers and Compositions: Transport::Play<Kind>Query with the
// view's criteria (RoonPlayActions: method_play_browser). "radio" is Start radio seeded with the view (inferred, see MoreCalls.h).
// History has no play call in the client (method_play_browser has no HistoryBrowser branch).
void LiveSource2::playBrowserView(const std::string &page, const std::string &how)
{
    const std::string kind = kindOf(page);
    static const std::set<std::string> playable{"tracks", "artists", "composers", "works"};
    if (!playable.contains(page)) {
        m_roon.notify("Roon can't play everything in that view.");
        return;
    }
    const RoonObject *zone = internalZone();
    const std::string what = page == "tracks" ? "your tracks" : page == "artists" ? "your artists"
                           : page == "composers" ? "your composers" : "your compositions";
    if (!zone) {
        m_roon.notify(kNoZoneText);
        return;
    }
    Fields c = browserCriteria(page);
    prependUiLanguage(c);
    const std::string critType = (kind == "Composer" ? std::string("Performer") : kind) + "QueryCriteria";
    const Bytes crit = buildStruct(m_session->remoting(), "Sooloos.Broker.Api." + critType, c);
    Call call;
    if (how == "radio") {
        const RoonObject *broker = m_session->graph().object(m_session->serviceOid("Broker"));
        call = calls::playViewRadio(m_session->remoting(), kind, zone->oid, m_session->profileId(),
                                    broker ? broker->field("BrokerId").toByteArray() : Bytes(), crit, showHidden());
    } else {
        call = calls::playQuery(m_session->remoting(), kind, zone->oid, m_session->profileId(), how, crit);
    }
    const auto alive = m_life.guard();
    m_session->call(m_session->serviceOid("Transport"), call.service, call.method, call.types, call.args,
                    [this, alive, what](const CallResult &r) {
        if (alive && !r.success)
            m_roon.notify(std::format("Roon couldn't play {} ({}).", what, r.status));
    }, 15000);
}

} // namespace loom::daemon2
