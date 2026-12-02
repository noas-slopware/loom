// The pages of the streaming services (TIDAL, Qobuz, KKBOX, nugs) as Roon lays them out: the tabs, the shelves of each tab with
// Roon's titles, their "More" lists, and the genre and mood lists. `loom shelf show SERVICE METHOD` (pass 1) loads one shelf by the Core's
// method name; this knows which methods make a tab.
#include "Ext.h"

#include "base/Strings.h"

#include "client2/Text.h"

#include <algorithm>

namespace loom::cli {

using base::jbool;
using base::jget;
using base::jint;
using base::jstr;
using client2::fitCols;
using client2::sanitize;

namespace {

std::string lower(const std::string &s) { return base::toLowerAscii(s); }

struct Shelf {
    const char *title, *method;
};
struct Tab {
    const char *service, *tab;
    std::vector<Shelf> shelves;
};

const std::vector<Tab> &tabs()
{
    static const std::vector<Tab> t = {
        {"tidal", "WHAT'S NEW", {{"Mixes for you", "GetDailyMixes"}, {"Recommended new tracks", "GetNewTracks"}, {"Suggested new albums", "GetNewAlbums"}, {"Popular playlists on TIDAL", "GetPopularPlaylists"}, {"Your listening history", "GetHistoryMixes"}, {"Just updated", "GetRecentlyUpdatedPlaylists"}}},
        {"tidal", "EXPLORE", {{"Genres", "GetGenres"}, {"HiRes: Headphone Classics", "GetHiResHeadphoneClassicsPlaylists"}, {"Staff Picks: Albums", "GetRecommendedAlbums"}, {"Staff Picks: Playlists", "GetRecommendedPlaylists"}, {"Staff Picks: Tracks", "GetRecommendedTracks"}, {"Moods", "GetMoods"}, {"Top albums", "GetTopAlbums"}, {"Top tracks", "GetTopTracks"}, {"TIDAL rising", "GetRisingAlbums"}, {"Rising tracks", "GetRisingTracks"}}},
        {"tidal", "PLAYLISTS", {{"New playlists", "GetNewPlaylists"}, {"Staff picks", "GetRecommendedPlaylists"}, {"Popular playlists on TIDAL", "GetPopularPlaylists"}, {"Essentials to explore", "GetEssentialPlaylists"}}},
        {"tidal", "MY TIDAL COLLECTION", {{"Favorite artists", "GetFavoriteArtists"}, {"Favorite albums", "GetFavoriteAlbums"}, {"Favorite tracks", "GetFavoriteTracks"}}},
        {"qobuz", "New releases", {{"Qobuz Grand Selection", "GetNewAlbums"}, {"Qobuz still trending", "GetStillTrendingAlbums"}, {"Qobuz press awards", "GetPressAwardsAlbums"}, {"Qobuz Top albums", "GetTopAlbums"}}},
        {"qobuz", "Playlists", {{"Qobuz new releases", "GetNewPlaylists"}, {"Qobuz focus", "GetFocusPlaylists"}, {"Qobuz listening with", "GetListeningWithPlaylists"}, {"Qobuz label stories", "GetLabelStoriesPlaylists"}, {"Qobuz moods", "GetMoodPlaylists"}, {"Qobuz artists", "GetArtistPlaylists"}, {"Qobuz events and media", "GetEventPlaylists"}, {"Qobuz Hi-Fi audio partners", "GetHiFiAudioPartnerPlaylists"}}},
        {"qobuz", "Taste of Qobuz", {{"Qobuz ideal discography", "GetIdealDiscographyAlbums"}, {"Qobuzissimes", "GetQobuzissimesAlbums"}}},
        {"qobuz", "My Qobuz", {{"My Qobuz playlists", "GetMyPlaylists"}, {"Qobuz favorite artists", "GetFavoriteArtists"}, {"Qobuz favorite albums", "GetFavoriteAlbums"}, {"Qobuz favorite tracks", "GetFavoriteTracks"}}},
        {"kkbox", "FOR YOU", {{"Because you listened to", "GetRecommendedSeeds"}, {"Daily picks for you", "GetRadioCategories"}}},
        {"kkbox", "PLAYLISTS", {{"New hits playlists", "GetNewHitsPlaylists"}, {"Session playlists", "GetSessionPlaylists"}, {"Featured playlists", "GetFeaturedPlaylists"}, {"Genre playlists", "GetGenres"}, {"Mood playlists", "GetMoods"}}},
        {"kkbox", "MY LIBRARY", {{"Favorite playlists", "GetCollectedPlaylists"}, {"Favorite albums", "GetFavoriteAlbums"}, {"Favorite tracks", "GetFavoriteTracks"}}},
        {"nugs", "What's New", {{"Followed Artists", "GetFavoriteArtists"}, {"Recently Added Releases", "GetRecentReleases"}, {"Most Popular Releases", "GetPopularReleases"}, {"Artists You Might Like", "GetRecommendedArtists"}, {"Recommended Releases", "GetRecommendedReleases"}, {"Featured Artists", "GetFeaturedArtists"}}},
        {"nugs", "Browse", {{"Browse all nugs Artists", "GetAllArtists"}, {"Years", "GetAllPerformanceYears"}}},
        {"nugs", "My nugs", {{"Followed Artists", "GetFavoriteArtists"}, {"Shows", "GetFavoriteReleases"}}},
    };
    return t;
}

void shelfPages(ExtCtx &c)
{
    App &a = c.a;
    const std::string only = c.pos.empty() ? "" : lower(c.pos[0]);
    Json out = Json::array();
    for (const Tab &t : tabs())
        if (only.empty() || only == t.service) {
            Json shelves = Json::array();
            for (const Shelf &s : t.shelves)
                shelves.push_back(Json{{"title", s.title}, {"method", s.method}});
            out.push_back(Json{{"service", t.service}, {"tab", t.tab}, {"shelves", shelves}});
        }
    if (a.o.json) {
        a.printJson(out);
        a.done(Ok);
        return;
    }
    if (out.empty()) {
        a.fail(Usage, "SERVICE is tidal, qobuz, kkbox or nugs");
        return;
    }
    // Which services are signed in (Roon lists a service only then).
    std::string signedIn;
    for (const auto &s : a.store.prop("services"))
        signedIn += (signedIn.empty() ? "" : ", ") + jstr(s, "name");
    for (const auto &t : out) {
        a.out(a.bold(jstr(t, "service") + "  " + jstr(t, "tab")));
        for (const auto &s : t["shelves"])
            a.out("  " + fitCols(sanitize(jstr(s, "title")), 32) + a.dim(jstr(s, "method")));
    }
    a.out(a.dim("Signed in: " + (signedIn.empty() ? std::string("none") : signedIn) + ".  loom shelf tab SERVICE TAB prints a tab; loom shelf show SERVICE METHOD one shelf."));
    a.done(Ok);
}

const Tab *findTab(const std::string &service, const std::string &tab)
{
    const std::string s = lower(service), t = lower(tab);
    const Tab *prefix = nullptr;
    for (const Tab &x : tabs()) {
        if (s != x.service)
            continue;
        if (lower(x.tab) == t)
            return &x;
        if (lower(x.tab).starts_with(t))
            prefix = &x;
    }
    return prefix;
}

void printShelfRows(App &a, const std::string &title, const std::string &key, int limit, bool *any)
{
    const client2::Model *m = a.store.findModel("shelf:" + key);
    const Json &failed = jget(a.store.prop("modelStatus"), "shelf:" + key);
    if (jbool(failed, "failed")) {
        a.out(a.bold(sanitize(title)));
        a.out("  " + sanitize(jstr(failed, "text").empty() ? "Error loading content" : jstr(failed, "text")));
        *any = true;
        return;
    }
    if (!m || m->total == 0)
        return;   // an empty shelf is hidden
    *any = true;
    a.out(a.bold(sanitize(title)) + a.dim("  " + std::to_string(m->total) + (m->total == 1 ? " item" : " items") + "  More: loom shelf show " + base::replaceAll(key, "/", " ")));
    for (int i = 0; i < m->count() && i < limit; ++i) {
        const Json &r = m->row(i);
        a.out("  " + fitCols(jstr(r, "oid").empty() ? jstr(r, "key") : jstr(r, "oid"), 12) + sanitize(jstr(r, "title").empty() ? jstr(r, "name") : jstr(r, "title"))
              + (jstr(r, "subtitle").empty() ? "" : a.dim(" - " + sanitize(jstr(r, "subtitle")))));
    }
}

void shelfTab(ExtCtx &c)
{
    App &a = c.a;
    const Tab *t = findTab(c.pos[0], c.pos[1]);
    if (!t) {
        a.fail(Usage, "no such tab (loom shelf pages lists them)");
        return;
    }
    bool signedIn = false;
    for (const auto &s : a.store.prop("services"))
        if (lower(jstr(s, "id")) == t->service)
            signedIn = true;
    if (!signedIn) {
        a.fail(Failed, std::string("You aren't currently signed into ") + t->service + ".");
        return;
    }
    const int limit = a.o.values.count("limit") ? base::parseInt32(a.o.value("limit")).value_or(5) : 5;
    auto idx = std::make_shared<size_t>(0);
    auto any = std::make_shared<bool>(false);
    auto step = std::make_shared<std::function<void()>>();
    *step = [&a, t, limit, idx, any, step] {
        if (*idx >= t->shelves.size()) {
            if (!*any && !a.o.json)
                a.out("No results");
            a.done(Ok);
            return;
        }
        const Shelf s = t->shelves[(*idx)++];
        // Qobuz's album and playlist shelves take the Genres filter (--select GENRE_IDS, the ids of `shelf genres qobuz`); it is part of the key.
        const std::string path = std::string(t->service) == "qobuz" ? a.o.value("select") : std::string();
        const std::string key = std::string(t->service) + "/" + s.method + (path.empty() ? "" : "/" + path);
        Json call = Json{{"service", t->service}, {"method", s.method}, {"key", key}, {"count", limit}};
        if (!path.empty())
            call["path"] = path;
        a.ipc.call("shelf", call);
        waitModel(a, "shelf:" + key, 6000, [&a, s, key, limit, any, step](bool) {
            if (!a.o.json)
                printShelfRows(a, s.title, key, limit, any.get());
            (*step)();
        });
    };
    (*step)();
}

// loom shelf genres SERVICE: the genre and mood lists (buttons of Explore)
void shelfGenres(ExtCtx &c)
{
    App &a = c.a;
    const std::string service = lower(c.pos[0]);
    const std::string which = c.pos.size() > 1 ? lower(c.pos[1]) : "genres";
    const std::string method = which == "moods" ? "GetMoods" : "GetGenres";
    const std::string key = service + "/" + method;
    a.ipc.call("shelf", Json{{"service", service}, {"method", method}, {"key", key}});
    waitModel(a, "shelf:" + key, 8000, [&a, key](bool ok) {
        const client2::Model *m = a.store.findModel("shelf:" + key);
        if (!ok || !m) {
            a.fail(Failed, jbool(jget(a.store.prop("modelStatus"), "shelf:" + key), "failed") ? "Error loading content" : "Roon didn't answer in time.");
            return;
        }
        Json rows = Json::array();
        for (int i = 0; i < m->count(); ++i)
            rows.push_back(m->row(i));
        if (a.o.json) {
            a.printJson(rows);
            a.done(Ok);
            return;
        }
        for (const auto &r : rows)
            a.out(fitCols(jstr(r, "kind"), 8) + sanitize(jstr(r, "name").empty() ? jstr(r, "title") : jstr(r, "name")) + a.dim("  " + jstr(r, "path")));
        a.done(Ok);
    });
}

// loom shelf genre-page SERVICE NAME [--select moods]: the page of a genre (New playlists, New albums, New tracks) or a mood (New playlists)
void shelfGenrePage(ExtCtx &c)
{
    App &a = c.a;
    const std::string service = lower(c.pos[0]), name = c.pos[1];
    const bool mood = lower(a.o.value("select")) == "moods";
    const std::string listMethod = mood ? "GetMoods" : "GetGenres", listKey = service + "/" + listMethod;
    a.ipc.call("shelf", Json{{"service", service}, {"method", listMethod}, {"key", listKey}});
    waitModel(a, "shelf:" + listKey, 8000, [&a, service, name, mood, listKey](bool ok) {
        const client2::Model *m = a.store.findModel("shelf:" + listKey);
        std::string path;
        for (int i = 0; ok && m && i < m->count(); ++i)
            if (lower(jstr(m->row(i), "name")) == lower(name) || lower(jstr(m->row(i), "title")) == lower(name))
                path = jstr(m->row(i), "path");
        if (path.empty()) {
            a.fail(Failed, std::string("no ") + (mood ? "mood" : "genre") + " '" + name + "' (loom shelf genres " + service + (mood ? " moods" : "") + ")");
            return;
        }
        struct S {
            const char *title, *method;
        };
        const std::vector<S> shelves = mood ? std::vector<S>{{"New playlists", "GetMoodPlaylists"}}
                                            : std::vector<S>{{"New playlists", "GetGenrePlaylists"}, {"New albums", "GetGenreAlbums"}, {"New tracks", "GetGenreTracks"}};
        a.out(a.bold(sanitize(name)));
        auto idx = std::make_shared<size_t>(0);
        auto any = std::make_shared<bool>(false);
        auto step = std::make_shared<std::function<void()>>();
        const int limit = a.o.values.count("limit") ? base::parseInt32(a.o.value("limit")).value_or(5) : 5;
        *step = [&a, service, path, shelves, idx, any, step, limit] {
            if (*idx >= shelves.size()) {
                a.done(Ok);
                return;
            }
            const S s = shelves[(*idx)++];
            const std::string key = service + "/" + s.method + "/" + path;
            a.ipc.call("shelf", Json{{"service", service}, {"method", s.method}, {"key", key}, {"path", path}, {"count", limit}});
            waitModel(a, "shelf:" + key, 6000, [&a, s, key, limit, any, step](bool) {
                printShelfRows(a, s.title, key, limit, any.get());
                (*step)();
            });
        };
        (*step)();
    });
}

// loom shelf nugs year YEAR | song TITLE | venue ID: the nugs pages that take an argument of their own
void shelfNugs(ExtCtx &c)
{
    App &a = c.a;
    const std::string which = lower(c.pos[0]), value = c.pos[1];
    Json call = Json{{"service", "nugs"}};
    std::string title;
    if (which == "year") {
        call["method"] = "GetArtistsByYear";
        call["year"] = base::parseInt32(value).value_or(0);
        title = "Artists of " + value;
    } else if (which == "song") {
        call["method"] = "GetSongReleases";
        call["song"] = value;
        title = "Song  " + value;
    } else if (which == "venue") {
        call["method"] = "GetReleasesByVenues";
        call["venues"] = Json::array({base::parseInt32(value).value_or(0)});
        title = "Location  " + value;
    } else {
        a.fail(Usage, "WHICH is year, song or venue");
        return;
    }
    const std::string key = "nugs/" + jstr(call, "method") + "/" + which + "=" + value;
    call["key"] = key;
    a.ipc.call("shelf", call);
    waitModel(a, "shelf:" + key, 8000, [&a, key, title](bool) {
        const client2::Model *m = a.store.findModel("shelf:" + key);
        if (a.o.json) {
            Json rows = Json::array();
            for (int i = 0; m && i < m->count(); ++i)
                rows.push_back(m->row(i));
            a.printJson(rows);
            a.done(Ok);
            return;
        }
        a.out(a.bold(sanitize(title)) + (m ? a.dim("  " + std::to_string(m->total) + (m->total == 1 ? " show" : " shows")) : std::string()));
        if (!m || m->total == 0)
            a.out(a.dim("No releases found"));
        for (int i = 0; m && i < m->count(); ++i)
            a.out("  " + fitCols(jstr(m->row(i), "oid"), 10) + sanitize(jstr(m->row(i), "title")) + a.dim("  " + sanitize(jstr(m->row(i), "subtitle"))));
        a.done(Ok);
    });
}

} // namespace

void extShelf(std::vector<ExtVerb> &out)
{
    static const ExtVerb table[] = {
        {"shelf", "pages", "[SERVICE]", "The tabs of the streaming pages and the shelves of each tab with the method names `shelf show` takes.", "SV-01 SV-22 SV-32 SV-38 SV-09", 0, shelfPages},
        {"shelf", "tab", "SERVICE TAB [--limit N]", "Print a tab as Roon draws it: every shelf with its title and first rows; empty shelves are left out, \"No results\" when all are, \"Error loading content\" for a shelf that failed.", "SV-01 SV-02 SV-11 SV-10 SV-22 SV-29 SV-32 SV-38", 2, shelfTab},
        {"shelf", "genre-page", "SERVICE NAME [--select moods] [--limit N]", "The page of a TIDAL genre (New playlists, New albums, New tracks) or mood (New playlists).", "SV-19 SV-20 SV-21", 2, shelfGenrePage},
        {"shelf", "nugs", "year YEAR | song TITLE | venue ID", "The nugs pages with an argument: artists of a performance year, the shows of a song, the shows at a venue.", "SV-43 SV-45 SV-46", 2, shelfNugs},
        {"shelf", "genres", "SERVICE [genres|moods]", "The genre or mood buttons of Explore (TIDAL, KKBOX).", "SV-03 SV-04", 1, shelfGenres},
    };
    for (const ExtVerb &v : table)
        out.push_back(v);
}

} // namespace loom::cli
