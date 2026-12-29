// Home's cards beyond the shelves: library counts, Listen Later, Daily Picks, the listening statistics with their
// period and "more" lists, the calendar details, Discover and the streaming playlist rows.
#include "App.h"

#include "base/Strings.h"

#include <algorithm>

namespace loom::tui {

using base::jbool;
using base::jdouble;
using base::jget;
using base::jint;
using base::jstr;
using client2::sanitize;

namespace {
std::string s(const Json &j, const char *k) { return sanitize(jstr(j, k)); }

Json action(const std::string &title, const std::string &sub, const std::string &act, Json extra = Json::object())
{
    Json r = Json{{"kind", "action"}, {"title", title}, {"subtitle", sub}, {"action", act}};
    for (auto &[k, v] : extra.items())
        r[k] = v;
    return r;
}

std::string minutes(int m) { return m >= 60 ? std::to_string(m / 60) + " h " + std::to_string(m % 60) + " min" : std::to_string(m) + " min"; }

const char *periodName(const std::string &p) { return p == "week" ? "Last week" : p == "month" ? "Last month" : p == "year" ? "Last year" : "All time"; }
} // namespace

void App::homeExtras(std::vector<Json> &out)
{
    const Json &h = m_store.prop("home");
    // The streaming playlist rows (Roon's Home boxes), while the service is signed in.
    for (const auto &sv : m_store.prop("services")) {
        const std::string id = jstr(sv, "id");
        if (id != "qobuz" && id != "tidal")
            continue;
        const std::string method = id == "qobuz" ? "GetAllEditorPickPlaylists" : "GetRecommendedPlaylists";
        const std::string model = "shelf:" + id + "/" + method;
        if (!m_homeShelves.count(model)) {
            m_homeShelves.insert(model);
            loadShelf(id, method, "", "", "", false, 30);
        }
        if (const client2::Model *m = m_store.findModel(model); m && m->known && m->count()) {
            out.push_back(Json{{"_header", (id == "qobuz" ? "Qobuz" : "TIDAL") + std::string(" Playlists")}});
            m_store.ensureRows(model, 0, 12);
            for (int i = 0; i < std::min(m->count(), 8); ++i)
                if (m->hasRow(i)) {
                    Json r = m->row(i);
                    r["kind"] = "playlist";
                    out.push_back(r);
                }
        }
    }
    out.push_back(Json{{"_header", "Library"}});
    const Json &st = jget(h, "stats");
    out.push_back(action(std::to_string(jint(st, "albums")) + " albums, " + std::to_string(jint(st, "artists")) + " artists, " + std::to_string(jint(st, "composers")) + " composers, " + std::to_string(jint(st, "tracks")) + " tracks", "Enter: open My Albums", "library"));
    if (const client2::Model *ll = m_store.findModel("list:listenlater"); ll && ll->known && ll->count())
        out.push_back(action("Listen Later", std::to_string(ll->count()) + (ll->count() == 1 ? " item" : " items"), "listenlater"));
    // Daily Picks.
    const Json &boxes = jget(h, "dailyPicksBoxes");
    if (boxes.is_array() && !boxes.empty()) {
        out.push_back(Json{{"_header", "Your Daily Picks (" + std::to_string(boxes.size()) + ")"}});
        for (size_t i = 0; i < boxes.size(); ++i) {
            const Json &b = boxes[i];
            std::string seed = !s(jget(b, "seedAlbum"), "title").empty() ? s(jget(b, "seedAlbum"), "title") : s(jget(b, "seedPerformer"), "name");
            out.push_back(action(s(b, "reason").empty() ? s(b, "viewAllTitle") : s(b, "reason") + (seed.empty() ? "" : ": " + seed), s(b, "releaseLine") + (jget(b, "albums").is_array() ? "  " + std::to_string(jget(b, "albums").size()) + " albums" : std::string()), "daily", Json{{"index", int(i)}}));
        }
    }
    // The listening statistics.
    const Json &s7 = jget(h, "stats7");
    if (s7.is_object() && !jbool(s7, "isProfileEmpty")) {
        const std::string period = m_store.propStr("homeStatsPeriod").empty() ? std::string("week") : m_store.propStr("homeStatsPeriod");
        out.push_back(Json{{"_header", "What you've been listening to"}});
        out.push_back(action(std::string("Period: ") + periodName(period), "Enter: change", "period", Json{{"period", period}}));
        const Json &lt = jget(h, "listening");
        if (lt.is_object() && jint(lt, "total"))
            out.push_back(action("Recent listening: " + minutes(jint(lt, "total")), "Enter: the calendar" + std::string(feature("listeningDetails") ? " and its details" : ""), "calendar"));
        out.push_back(Json{{"_header", "Genres"}});
        for (const auto &g : jget(s7, "genresDonut"))
            out.push_back(action(s(g, "title"), minutes(jint(g, "minutes")), "genre", Json{{"name", jstr(g, "title")}}));
        out.push_back(action("MORE: top genres", "", "more", Json{{"what", "genres"}}));
        out.push_back(Json{{"_header", "Your top artists"}});
        for (const auto &a : jget(s7, "artists")) {
            Json r = a;
            r["kind"] = "artist";
            r["subtitle"] = minutes(jint(a, "minutes"));
            out.push_back(r);
        }
        out.push_back(action("MORE: top artists", "", "more", Json{{"what", "artists"}}));
        out.push_back(Json{{"_header", "Your top releases"}});
        for (const auto &a : jget(s7, "albums")) {
            Json r = a;
            r["kind"] = "album";
            r["subtitle"] = sanitize(jstr(a, "artist")) + "  " + minutes(jint(a, "minutes"));
            out.push_back(r);
        }
        out.push_back(action("MORE: top releases", "", "more", Json{{"what", "albums"}}));
    }
    // Featured collaboration and covered performer.
    for (const auto &f : jget(h, "featured")) {
        out.push_back(Json{{"_header", s(f, "label").empty() ? std::string("Featured") : s(f, "label")}});
        out.push_back(action(s(f, "title"), "Play tracks", "featured", Json{{"tracks", jget(f, "tracks")}}));
    }
    if (feature("discover")) {
        out.push_back(Json{{"_header", "Discover"}});
        out.push_back(action("Discover", "Featured artists, hot tracks, labels, styles, decades", "discover"));
    }
}

void App::homeAction(const std::string &act, const Json &row)
{
    if (act == "continue") {
        arcCall("continueFrom");
        showMessage("Playing " + jstr(row, "title"), 3000);
    } else if (act == "continueDismiss") {
        arcCall("dismissContinueListening");
    } else if (act == "library") {
        m_libTab = 0;
        go(View::Library);
    } else if (act == "listenlater") {
        m_browseTab = 2;
        browseLoad();
    } else if (act == "daily") {
        openDailyPicks();
    } else if (act == "period") {
        static const char *order[] = {"week", "month", "year", "alltime"};
        std::string cur = jstr(row, "period");
        int i = 0;
        for (int j = 0; j < 4; ++j)
            if (cur == order[j])
                i = j;
        m_ipc.call("setSetting", Json{{"key", "homeStatsPeriod"}, {"value", order[(i + 1) % 4]}});
    } else if (act == "calendar") {
        openListeningDetails();
    } else if (act == "more") {
        openStatsMore(jstr(row, "what"));
    } else if (act == "genre") {
        openGenreByName(jstr(row, "name"));
    } else if (act == "featured") {
        Json oids = Json::array();
        for (const auto &t : jget(row, "tracks"))
            oids.push_back(jstr(t, "oid"));
        m_ipc.call("playSelection", Json{{"kind", "track"}, {"oids", oids}, {"how", "now"}});
        showMessage("Playing the tracks", 2500);
    } else if (act == "discover") {
        openDiscover();
    }
}

void App::openDailyPicks()
{
    pushPanel("Your Daily Picks", [this](std::vector<PRow> &rows) {
        const Json &boxes = jget(m_store.prop("home"), "dailyPicksBoxes");
        for (const auto &b : boxes) {
            rows.push_back(pHead(s(b, "reason") + (s(b, "releaseLine").empty() ? "" : "  " + s(b, "releaseLine"))));
            if (jget(b, "seedAlbum").is_object() && !jget(b, "seedAlbum").empty())
                rows.push_back(pText("Based on " + s(jget(b, "seedAlbum"), "title") + " by " + s(jget(b, "seedAlbum"), "artist"), true));
            if (jget(b, "seedPerformer").is_object() && !jget(b, "seedPerformer").empty())
                rows.push_back(pText("Based on " + s(jget(b, "seedPerformer"), "name"), true));
            addStrip(rows, "", jget(b, "displayAlbums").is_array() && !jget(b, "displayAlbums").empty() ? jget(b, "displayAlbums") : jget(b, "albums"), "album", "home");
            addStrip(rows, "", jget(b, "performers"), "artist", "home");
        }
    }, "Enter: open   M: menu   Esc: back");
}

void App::openListeningDetails()
{
    pushPanel("Listening", [this](std::vector<PRow> &rows) {
        const Json &lt = jget(m_store.prop("home"), "listening");
        int idx = 0;
        for (const auto &w : jget(lt, "weeks")) {
            const int first = idx;
            std::string line;
            int total = 0;
            for (const auto &d : jget(w, "days")) {
                total += d.is_number() ? d.get<int>() : jint(d, "minutes");
                ++idx;
            }
            const int last = idx - 1;
            rows.push_back(pItem(s(w, "label").empty() ? "Week " + std::to_string(first / 7 + 1) : s(w, "label"), minutes(total), [this, first, last] {
                if (!feature("listeningDetails"))
                    return;
                m_ipc.call("listeningDetails", Json{{"first", first}, {"last", last}});
                pushPanel("Listening details", [this](std::vector<PRow> &rs) {
                    const Json &ld = m_store.prop("listeningDetails");
                    if (jbool(ld, "loading") || !ld.is_object()) {
                        rs.push_back(pText("Loading…", true));
                        return;
                    }
                    rs.push_back(pHead(s(ld, "header")));
                    rs.push_back(pText(s(ld, "range"), true));
                    for (const auto &g : jget(ld, "genres"))
                        rs.push_back(pField(s(g, "title"), minutes(jint(g, "minutes")), nullptr));
                    addStrip(rs, "Performers", jget(ld, "performers"), "artist", "home");
                    addStrip(rs, "Albums", jget(ld, "albums"), "album", "home");
                }, "Esc: back", [this] { m_ipc.call("listeningDetailsClear"); });
            }));
        }
        if (!idx)
            rows.push_back(pText("No listening yet.", true));
    }, feature("listeningDetails") ? "Enter: the details of that week   Esc: back" : "Esc: back");
}

void App::openStatsMore(const std::string &kind)
{
    auto period = std::make_shared<std::string>(m_store.propStr("homeStatsPeriod").empty() ? std::string("week") : m_store.propStr("homeStatsPeriod"));
    m_ipc.call("homeStatsMore", Json{{"kind", kind}, {"period", *period}});
    pushPanel(kind == "genres" ? "Your top genres" : kind == "artists" ? "Your top artists" : "Your top releases", [this, kind, period](std::vector<PRow> &rows) {
        rows.push_back(pField("Period", periodName(*period), [this, kind, period] {
            std::vector<MenuItem> items;
            for (const char *p : {"week", "month", "year", "alltime"}) {
                const std::string pp = p;
                items.push_back({periodName(pp), 0, [this, kind, period, pp] {
                                     *period = pp;
                                     m_ipc.call("homeStatsMore", Json{{"kind", kind}, {"period", pp}});
                                 }});
            }
            openMenu("Period", std::move(items));
        }));
        const Json &hm = m_store.prop("homeStatsMore");
        if (jbool(hm, "loading")) {
            rows.push_back(pText("Loading…", true));
            return;
        }
        for (const auto &r : jget(hm, "rows")) {
            const Json row = r;
            const std::string k = kind == "genres" ? "genre" : kind == "artists" ? "artist" : "album";
            rows.push_back(pItem(s(r, "title").empty() ? s(r, "name") : s(r, "title"), minutes(jint(r, "minutes")), [this, row, k] {
                if (k == "genre") {
                    closePanels();
                    openGenreByName(jstr(row, "key").empty() ? jstr(row, "title") : jstr(row, "key"));
                } else if (k == "artist") {
                    closePanels();
                    openArtist(jstr(row, "key"));
                } else {
                    closePanels();
                    openAlbum(jstr(row, "key"));
                }
            }));
        }
    }, "Enter: open   Esc: back", [this] { m_ipc.call("homeStatsMoreClear"); });
}

void App::openDiscover()
{
    m_ipc.call("discoverLoad", Json{{"birthYear", 0}, {"maxCount", 0}});
    pushPanel("Discover", [this](std::vector<PRow> &rows) {
        const Json &d = m_store.prop("discover");
        if (jbool(d, "loading") || !d.is_object()) {
            rows.push_back(pText("Loading…", true));
            return;
        }
        if (jbool(d, "failed")) {
            rows.push_back(pText("Discover isn't available right now."));
            rows.back().err = true;
            return;
        }
        static const std::pair<const char *, const char *> order[] = {
            {"mainPerformers", "Featured Artist"}, {"collaborators", "Featured Performer"}, {"works", "Featured Composition"}, {"fromMuchPlayedStyle", "You've been listening to a lot of this style"},
            {"blastFromPast", "Blast from your past"}, {"releasedInThePast", "Released this week or month in the past"}, {"recentlyImported", "Recently added"}, {"recentlyReleased", "Recently released"},
            {"decades", "Decades"}, {"hotTracks", "Hot Track"}, {"trackCollaborations", "Featured Collaboration"}, {"labels", "Labels"}, {"styles", "Genre"}};
        for (const auto &[key, title] : order) {
            const Json &list = jget(jget(d, "shelves"), key);
            if (!list.is_array() || list.empty())
                continue;
            rows.push_back(pHead(title));
            for (const auto &r : list) {
                Json row = r;
                const std::string cap = s(r, "caption");
                std::string kind = jstr(r, "kind");
                if (kind.empty())
                    kind = std::string(key) == "works" ? "work" : std::string(key) == "mainPerformers" || std::string(key) == "collaborators" ? "artist" : std::string(key) == "hotTracks" ? "track" : "album";
                rows.push_back(pItem(s(r, "title").empty() ? s(r, "name") : s(r, "title"), cap, [this, row, kind] {
                    if (kind == "album" || kind == "show") {
                        closePanels();
                        openAlbum(jstr(row, "key"));
                    } else if (kind == "artist") {
                        closePanels();
                        openArtist(jstr(row, "key"));
                    } else if (kind == "work") {
                        openWork(jstr(row, "key"));
                    } else if (kind == "track") {
                        playItem(row, "track", "now");
                    } else {
                        m_ipc.call("activateRow", row);
                    }
                }, [this, row, kind] { openRowMenu(row, kind == "label" || kind == "decade" || kind == "genre" ? "" : kind, "home"); }));
            }
        }
    }, "Enter: open   M: menu   R: reload   Esc: back", [this] { m_ipc.call("clearDiscover"); }, [this](const InputEvent &e, Panel &) {
        if (e.key == 'R') {
            m_ipc.call("discoverLoad", Json{{"birthYear", 0}, {"maxCount", 0}});
            return true;
        }
        return false;
    });
}

} // namespace loom::tui
