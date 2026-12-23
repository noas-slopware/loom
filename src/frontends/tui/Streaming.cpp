// Streaming services (TIDAL, Qobuz, KKBOX, nugs: Roon's tabs of shelves) and Live Radio.
#include "App.h"

#include "base/Strings.h"

#include <algorithm>
#include <set>
#include <tuple>

namespace loom::tui {

using base::jbool;
using base::jget;
using base::jint;
using base::jstr;
using client2::sanitize;

namespace {

std::string s(const Json &j, const char *k) { return sanitize(jstr(j, k)); }

struct Shelf {
    const char *title, *method, *kind;
    bool hideEmpty = false, grid = false, filtered = false;
    const char *empty = "";
};
struct Tab {
    const char *id, *title;
    std::vector<Shelf> shelves;
};

const std::vector<Tab> *tabsFor(const std::string &svc)
{
    static const std::vector<Tab> tidal = {
        {"new", "WHAT'S NEW", {{"Mixes for you", "GetDailyMixes", "mix"}, {"Recommended new tracks", "GetNewTracks", "track"}, {"Suggested new albums", "GetNewAlbums", "album"},
                                {"Popular playlists on TIDAL", "GetPopularPlaylists", "playlist"}, {"Your listening history", "GetHistoryMixes", "mix", true}, {"Just updated", "GetRecentlyUpdatedPlaylists", "playlist", true}}},
        {"explore", "EXPLORE", {{"Genres", "GetGenres", "genre"}, {"HiRes: Headphone Classics", "GetHiResHeadphoneClassicsPlaylists", "playlist", true}, {"Staff Picks: Albums", "GetRecommendedAlbums", "album"},
                                 {"Staff Picks: Playlists", "GetRecommendedPlaylists", "playlist"}, {"Staff Picks: Tracks", "GetRecommendedTracks", "track"}, {"Moods", "GetMoods", "mood"},
                                 {"Top albums", "GetTopAlbums", "album"}, {"Top tracks", "GetTopTracks", "track"}, {"TIDAL rising", "GetRisingAlbums", "album"}, {"Rising tracks", "GetRisingTracks", "track"}}},
        {"playlists", "PLAYLISTS", {{"New playlists", "GetNewPlaylists", "playlist"}, {"Staff picks", "GetRecommendedPlaylists", "playlist"}, {"Popular playlists on TIDAL", "GetPopularPlaylists", "playlist"},
                                     {"Essentials to explore", "GetEssentialPlaylists", "playlist", true}}},
        {"collection", "MY TIDAL COLLECTION", {{"Favorite Artists", "GetFavoriteArtists", "artist", false, true, false, "You don't have any favorited artists."},
                                                {"Favorite Albums", "GetFavoriteAlbums", "album", false, true, false, "You don't have any favorited albums"},
                                                {"Favorite Tracks", "GetFavoriteTracks", "track", false, false, false, "You don't have any favorited tracks."}}},
    };
    static const std::vector<Tab> qobuz = {
        {"new", "New releases", {{"Qobuz Grand Selection", "GetNewAlbums", "album", true, false, true}, {"Qobuz still trending", "GetStillTrendingAlbums", "album", true, false, true},
                                  {"Qobuz press awards", "GetPressAwardsAlbums", "album", true, false, true}, {"Qobuz Top albums", "GetTopAlbums", "album", true, false, true}}},
        {"playlists", "Playlists", {{"Qobuz new releases", "GetNewPlaylists", "playlist", true, false, true}, {"Qobuz focus", "GetFocusPlaylists", "playlist", true, false, true},
                                     {"Qobuz listening with", "GetListeningWithPlaylists", "playlist", true, false, true}, {"Qobuz label stories", "GetLabelStoriesPlaylists", "playlist", true, false, true},
                                     {"Qobuz moods", "GetMoodPlaylists", "playlist", true, false, true}, {"Qobuz artists", "GetArtistPlaylists", "playlist", true, false, true},
                                     {"Qobuz events and media", "GetEventPlaylists", "playlist", true, false, true}, {"Qobuz Hi-Fi audio partners", "GetHiFiAudioPartnerPlaylists", "playlist", true, false, true}}},
        {"taste", "Taste of Qobuz", {{"Qobuz ideal discography", "GetIdealDiscographyAlbums", "album", true, false, true}, {"Qobuzissimes", "GetQobuzissimesAlbums", "album", true, false, true}}},
        {"my", "My Qobuz", {{"My Qobuz playlists", "GetMyPlaylists", "playlist", false, false, false, "You don't have any favorited playlists"},
                             {"Qobuz favorite artists", "GetFavoriteArtists", "artist", false, true, false, "You don't have any favorited artists"},
                             {"Qobuz favorite albums", "GetFavoriteAlbums", "album", false, true, false, "You don't have any favorite albums"},
                             {"Qobuz favorite tracks", "GetFavoriteTracks", "track", false, false, false, "You don't have any Favorite tracks"}}},
    };
    static const std::vector<Tab> kkbox = {
        {"foryou", "FOR YOU", {{"Because you listened to", "GetRecommendedSeeds", "playlist", true}, {"Daily picks for you", "GetRadioCategories", "playlist", true}}},
        {"playlists", "PLAYLISTS", {{"New hits playlists", "GetNewHitsPlaylists", "playlist", true}, {"Session playlists", "GetSessionPlaylists", "playlist", true}, {"Featured playlists", "GetFeaturedPlaylists", "playlist", true},
                                     {"Genre playlists", "GetGenres", "playlist", true}, {"Mood playlists", "GetMoods", "playlist", true}}},
        {"library", "MY LIBRARY", {{"Favorite playlists", "GetCollectedPlaylists", "playlist", false, true, false, "You don't have any favorited playlists."},
                                    {"Favorite albums", "GetFavoriteAlbums", "album", false, true, false, "You don't have any favorited albums."},
                                    {"Favorite tracks", "GetFavoriteTracks", "track", false, false, false, "You don't have any favorited tracks."}}},
    };
    static const std::vector<Tab> nugs = {
        {"new", "What's New", {{"Followed Artists", "GetFavoriteArtists", "artist", true}, {"Recently Added Releases", "GetRecentReleases", "album", false, false, false, "No recently added releases available"},
                                {"Most Popular Releases", "GetPopularReleases", "album", false, false, false, "No popular releases available"}, {"Artists You Might Like", "GetRecommendedArtists", "artist", false, false, false, "No recommended artists available"},
                                {"Recommended Releases", "GetRecommendedReleases", "album", false, false, false, "No recommended releases available"}, {"Featured Artists", "GetFeaturedArtists", "artist", false, false, false, "No recommended artists available"}}},
        {"browse", "Browse", {{"Browse all nugs Artists", "GetAllArtists", "artist", false, false, false, "No artists available"}, {"Years", "GetAllPerformanceYears", "year", false, true, false, "No years available"}}},
        {"my", "My nugs", {{"Followed Artists", "GetFavoriteArtists", "artist", false, true, false, "No followed artists available"}, {"Shows", "GetFavoriteReleases", "album", false, true, false, "No favorite shows available"}}},
    };
    return svc == "tidal" ? &tidal : svc == "qobuz" ? &qobuz : svc == "kkbox" ? &kkbox : svc == "nugs" ? &nugs : nullptr;
}

std::string shelfKey(const std::string &svc, const std::string &method, const std::string &path)
{
    return svc + "/" + method + (path.empty() ? "" : "/" + path);
}
} // namespace

void App::loadShelf(const std::string &svc, const std::string &method, const std::string &kind, const std::string &name, const std::string &path, bool more, int count)
{
    Json c = Json{{"service", svc}, {"method", method}, {"key", shelfKey(svc, method, path)}};
    if (!kind.empty()) {
        c["kind"] = kind;
        c["name"] = name;
        c["path"] = path;
    } else if (!path.empty()) {
        c["path"] = path;
    }
    if (more)
        c["more"] = true;
    if (count)
        c["count"] = count;
    m_ipc.call("shelf", c);
}

// Open one shelf row: albums, artists, playlists, mixes, tracks, genres, moods, years.
void App::openShelfRow(const std::string &svc, const Json &row, const std::string &kind)
{
    const std::string k = jstr(row, "kind").empty() ? kind : jstr(row, "kind");
    if (k == "album" || k == "show") {
        closePanels();
        openAlbum(jstr(row, "key"));
    } else if (k == "artist") {
        closePanels();
        openArtist(jstr(row, "key"));
    } else if (k == "track") {
        playItem(row, "track", "now");
    } else if (k == "playlist") {
        closePanels();
        m_browseTab = 5;
        go(View::Browse);
        m_drillModel = "list:playlist";
        m_drillKind = "playlist";
        m_drillKey = jstr(row, "oid");
        m_drillTitle = sanitize(jstr(row, "title"));
        m_browse = {};
        m_ipc.call("openPlaylist", Json{{"oid", m_drillKey}});
    } else if (k == "mix") {
        playItem(row, "mix", "now");
    } else if (k == "genre" || k == "mood") {
        const std::string name = jstr(row, "name").empty() ? jstr(row, "title") : jstr(row, "name"), path = jstr(row, "path");
        std::vector<MenuItem> items;
        const bool mood = k == "mood";
        const char *methods[][2] = {{"GetGenrePlaylists", "New playlists"}, {"GetGenreAlbums", "New albums"}, {"GetGenreTracks", "New tracks"}};
        if (mood)
            items.push_back({"New playlists", 0, [this, svc, name, path] { openShelfList(svc, "GetMoodPlaylists", "New playlists", "playlist", "mood", name, path); }});
        else
            for (const auto &m : methods) {
                const std::string method = m[0], title = m[1];
                const std::string kk = method == "GetGenrePlaylists" ? "playlist" : method == "GetGenreAlbums" ? "album" : "track";
                items.push_back({title, 0, [this, svc, method, title, kk, name, path] { openShelfList(svc, method, title, kk, "genre", name, path); }});
            }
        openMenu(sanitize(name), std::move(items));
    } else if (k == "year" || k == "decade") {
        openNugsYear(jstr(row, "name").empty() ? jstr(row, "title") : jstr(row, "name"));
    } else {
        m_ipc.call("activateRow", row);
    }
}

// SV-43: the artists of one performance year (`GetArtistsByYear {year}`), each with its show count.
void App::openNugsYear(const std::string &year)
{
    const std::string key = "nugs/GetArtistsByYear/" + year;
    m_ipc.call("shelf", Json{{"service", "nugs"}, {"method", "GetArtistsByYear"}, {"key", key}, {"year", base::parseInt32(year).value_or(0)}});
    pushPanel(sanitize(year), [this, key](std::vector<PRow> &rows) {
        const client2::Model *m = m_store.findModel("shelf:" + key);
        if (!m || !m->known) {
            rows.push_back(pText("Loading…", true));
            return;
        }
        if (!m->count()) {
            rows.push_back(pText("No artists available", true));
            return;
        }
        m_store.ensureRows("shelf:" + key, 0, std::min(m->count(), 200));
        for (int i = 0; i < m->count(); ++i) {
            if (!m->hasRow(i))
                continue;
            const Json row = m->row(i);
            const std::string shows = s(row, "showsText").empty() ? (jint(row, "shows") ? "(" + std::to_string(jint(row, "shows")) + ")" : std::string()) : s(row, "showsText");
            rows.push_back(pItem(s(row, "title").empty() ? s(row, "name") : s(row, "title"), shows, [this, row] {
                closePanels();
                openArtist(jstr(row, "key"));
            }));
        }
    }, "Enter: open the artist   Esc: back");
}

void App::openShelfList(const std::string &svc, const std::string &method, const std::string &title, const std::string &kind, const std::string &argKind, const std::string &name, const std::string &path)
{
    loadShelf(svc, method, argKind, name, path, false, 0);
    const std::string model = "shelf:" + shelfKey(svc, method, path);
    auto ps = std::make_shared<PSel>();
    ps->surface = kind == "album" ? "albums" : kind == "artist" ? "artists" : kind == "playlist" ? "playlists" : kind == "track" ? "tracks" : "";
    ps->kind = kind;
    ps->context = kind == "track" ? "tracks" : "grid";
    ps->selectAll = true;
    pushPanel(sanitize(title) + (name.empty() ? "" : ": " + sanitize(name)), [this, svc, method, kind, model, argKind, name, path, ps](std::vector<PRow> &rows) {
        if (!ps->surface.empty())
            panelSelBar(rows, ps);
        const client2::Model *m = m_store.findModel(model);
        const Json &st = jget(jget(m_store.prop("modelStatus"), model), "text");
        if (!m || !m->known) {
            rows.push_back(pText(st.is_string() ? sanitize(st.get<std::string>()) : "Loading…", true));
            return;
        }
        if (!m->count()) {
            rows.push_back(pText(jbool(jget(m_store.prop("modelStatus"), model), "failed") ? "Error loading content" : "Nothing here.", true));
            return;
        }
        m_store.ensureRows(model, 0, std::min(m->count(), 300));
        for (int i = 0; i < m->count(); ++i) {
            if (!m->hasRow(i))
                continue;
            const Json row = m->row(i);
            std::string sub = !s(row, "artist").empty() ? s(row, "artist") : s(row, "subtitle");
            if (!s(row, "album").empty() && kind == "track")
                sub += " · " + s(row, "album");
            panelSelRow(rows, ps, pItem(s(row, "title").empty() ? s(row, "name") : s(row, "title"), sub, [this, svc, row, kind] { openShelfRow(svc, row, kind); },
                                        [this, row, kind] { openRowMenu(row, kind == "mood" || kind == "genre" ? "" : kind, "search"); }),
                        ps->surface.empty() ? std::string() : jstr(row, "oid"));
        }
        if (m->total > m->count() || jbool(jget(m_store.prop("modelStatus"), model), "more"))
            rows.push_back(pItem("More", "", [this, svc, method, argKind, name, path] { loadShelf(svc, method, argKind, name, path, true, 0); }));
    }, "Enter: open   M: menu   v: select  ^A all   Esc: back", [this, ps] {
        if (!ps->marked.empty())
            m_ipc.call("selectionBarClear");
    }, [this, ps](const InputEvent &e, Panel &p) { return !ps->surface.empty() && panelSelKey(e, p, ps); });
}

void App::openService(const std::string &svc, const std::string &label)
{
    const std::vector<Tab> *tabs = tabsFor(svc);
    if (!tabs) {
        showMessage(label + " has no page here.");
        return;
    }
    auto tab = std::make_shared<int>(0);
    auto loaded = std::make_shared<std::set<std::string>>();
    auto genre = std::make_shared<std::string>();   // Qobuz: the genre filter (comma separated ids)
    if (svc == "qobuz")
        loadShelf("qobuz", "GetGenres", "", "", "", false, 0);
    pushPanel(label, [this, svc, tabs, tab, loaded, genre, label](std::vector<PRow> &rows) {
        const Tab &t = (*tabs)[size_t(*tab)];
        std::string bar;
        for (size_t i = 0; i < tabs->size(); ++i)
            bar += (int(i) == *tab ? "[ " : "  ") + std::string((*tabs)[i].title) + (int(i) == *tab ? " ]" : "  ");
        rows.push_back(pHead(bar));
        rows.push_back(pText("Left / Right: other tab", true));
        bool anyFailed = false, anyContent = false, allKnown = true;
        for (const Shelf &sh0 : t.shelves) {
            const std::string model0 = "shelf:" + shelfKey(svc, sh0.method, sh0.filtered ? *genre : std::string());
            const client2::Model *m0 = m_store.findModel(model0);
            anyFailed = anyFailed || jbool(jget(m_store.prop("modelStatus"), model0), "failed");
            if (!m0 || !m0->known)
                allKnown = false;
            else if (m0->count() > 0)
                anyContent = true;
        }
        if (anyFailed) {   // SV-12: the alert bar of a page that did not load
            rows.push_back(pItem("Error loading page: Reload page", "", [loaded] { loaded->clear(); }));
            rows.back().err = true;
        }
        if (svc == "qobuz") {
            rows.push_back(pItem("Genres: " + (genre->empty() ? std::string("All genres") : sanitize(*genre)), "", [this, genre, loaded] {
                std::vector<MenuItem> items;
                items.push_back({"All genres", 0, [genre, loaded] { genre->clear(); loaded->clear(); }});
                if (const client2::Model *m = m_store.findModel("shelf:qobuz/GetGenres"))
                    for (int i = 0; i < m->count(); ++i)
                        if (m->hasRow(i)) {
                            const std::string id = jstr(m->row(i), "key");
                            items.push_back({sanitize(jstr(m->row(i), "title")), 0, [genre, loaded, id] { *genre = id; loaded->clear(); }});
                        }
                openMenu("Genres", std::move(items));
            }));
        }
        for (const Shelf &sh : t.shelves) {
            const std::string path = sh.filtered ? *genre : std::string();
            const std::string model = "shelf:" + shelfKey(svc, sh.method, path);
            if (!loaded->count(model)) {
                loaded->insert(model);
                loadShelf(svc, sh.method, "", "", path, false, sh.grid ? 0 : 12);
            }
            const client2::Model *m = m_store.findModel(model);
            const bool failed = jbool(jget(m_store.prop("modelStatus"), model), "failed");
            const int n = m && m->known ? m->count() : 0;
            if (m && m->known && n == 0 && sh.hideEmpty)
                continue;
            rows.push_back(pHead(sh.title));
            if (failed) {
                rows.push_back(pText(std::string(sh.method) == "GetFavoriteArtists" && svc == "tidal" ? "Failed to load aritists" : "Error loading content"));
                rows.back().err = true;
                continue;
            }
            if (!m || !m->known) {
                rows.push_back(pText("Loading…", true));
                continue;
            }
            if (n == 0) {
                rows.push_back(pText(sh.empty[0] ? sh.empty : "Nothing here.", true));
                continue;
            }
            m_store.ensureRows(model, 0, std::min(n, sh.grid ? 100 : 12));
            const int show = sh.grid ? std::min(n, 100) : std::min(n, 6);
            for (int i = 0; i < show; ++i) {
                if (!m->hasRow(i))
                    continue;
                const Json row = m->row(i);
                const std::string kind = sh.kind;
                std::string sub = !s(row, "artist").empty() ? s(row, "artist") : s(row, "subtitle");
                if (kind == "track" && !s(row, "album").empty())
                    sub += " · " + s(row, "album");
                rows.push_back(pItem(s(row, "title").empty() ? s(row, "name") : s(row, "title"), sub, [this, svc, row, kind] { openShelfRow(svc, row, kind); },
                                     [this, row, kind] { openRowMenu(row, kind == "mood" || kind == "genre" || kind == "year" ? "" : kind, "search"); }));
            }
            if (!sh.grid && (m->total > show))
                rows.push_back(pItem("More", std::to_string(m->total) + " in all", [this, svc, sh, path] { openShelfList(svc, sh.method, sh.title, sh.kind, "", "", path); }));
        }
        if (allKnown && !anyContent && !anyFailed)   // SV-29
            rows.push_back(pText("No results", true));
    }, "Enter: open   M: menu   Left / Right: tab   Esc: back", nullptr, [tab, loaded, tabs](const InputEvent &e, Panel &p) {
        if (e.key == KeyRight || e.key == 'l') {
            *tab = (*tab + 1) % int(tabs->size());
            p.st = {};
            return true;
        }
        if (e.key == KeyLeft || e.key == 'h') {
            *tab = (*tab + int(tabs->size()) - 1) % int(tabs->size());
            p.st = {};
            return true;
        }
        return false;
    });
}

// --- the Browse launcher ---------------------------------------------------------------------------------------------------

void App::openBrowseMenu()
{
    pushPanel("Browse", [this](std::vector<PRow> &rows) {
        auto tab = [this](int t) {
            return [this, t] {
                closePanels();
                m_browseTab = t;
                go(View::Browse);
                browseLoad();
            };
        };
        rows.push_back(pItem("Home", "", tab(0)));
        rows.push_back(pItem("Genres", "", tab(3)));
        for (const auto &sv : m_store.prop("services")) {
            const std::string id = jstr(sv, "id"), name = jstr(sv, "name");
            rows.push_back(pItem(sanitize(name), "", [this, id, name] { openService(id, name); }));
        }
        rows.push_back(pItem("Live Radio", "", [this] { openLiveRadio(); }));
        rows.push_back(pItem("Listen Later", "", tab(2)));
        rows.push_back(pItem("Tags", "", tab(4)));
        if (feature("history"))
            rows.push_back(pItem("History", "", tab(1)));
        if (arcMode())
            rows.push_back(pItem("Downloads", "F5", [this] { openDownloads(); }));
        rows.push_back(pHead("My Library"));
        for (int i = 0; i < 5; ++i) {
            static const char *names[] = {"Albums", "Artists", "Tracks", "Composers", "Compositions"};
            rows.push_back(pItem(names[i], "", [this, i] {
                closePanels();
                m_libTab = i;
                go(View::Library);
            }));
        }
        rows.push_back(pItem("Playlists", "", tab(5)));
    }, "Enter: go   Esc: close");
}

// --- Live Radio ---------------------------------------------------------------------------------------------------------------

void App::openLiveRadio()
{
    // The browser's state: radius, the languages picked, the two sorts (kept for the session) and the filter.
    struct RS {
        int radius = 50;
        std::set<std::string> langs;
        std::string popSort = "popularity", locSort = "popularity", filter;
        bool popFlip = false, locFlip = false, loaded = false;
    };
    auto rs = std::make_shared<RS>();
    pushPanel("Live Radio", [this, rs](std::vector<PRow> &rows) {
        auto languagesArg = [rs] {
            Json a = Json::array();
            for (const auto &l : rs->langs)
                a.push_back(l);
            return a;
        };
        if (!rs->loaded) {
            rs->loaded = true;
            const Json langs = languagesArg();
            m_ipc.call("loadList", Json{{"name", "recentradio"}});
            m_ipc.call("loadList", Json{{"name", "localradio"}, {"radius", rs->radius}, {"languages", langs}});
            m_ipc.call("loadList", Json{{"name", "radiocategories"}, {"languages", langs}});
            m_ipc.call("loadList", Json{{"name", "liveradio"}, {"ordering", "popular"}, {"languages", langs}});
            m_ipc.call("loadList", Json{{"name", "myliveradio"}});
            m_ipc.call("liveRadioLanguages", Json{{"radius", rs->radius}});
        }
        // SV-56: the language picker: the picked languages joined ", ", a menu of the Core's languages with Reset.
        std::string picked;
        for (const auto &l : rs->langs)
            picked += (picked.empty() ? "" : ", ") + sanitize(l);
        rows.push_back(pField("Languages", picked.empty() ? "All" : picked, [this, rs] {
            const Json &arr = jget(m_store.prop("liveRadio"), "languages");
            std::vector<MenuItem> items;
            items.push_back({"Languages", 0, nullptr, true, true});
            items.push_back({"Reset", 'r', [rs] {
                rs->langs.clear();
                rs->loaded = false;
            }});
            if (arr.is_array())
                for (const auto &l : arr) {
                    const std::string lang = l.is_string() ? l.get<std::string>() : jstr(l, "name");
                    items.push_back({std::string(rs->langs.count(lang) ? "[x] " : "[ ] ") + sanitize(lang), 0, [rs, lang] {
                        if (!rs->langs.erase(lang))
                            rs->langs.insert(lang);
                        rs->loaded = false;
                    }});
                }
            openMenu("Languages", std::move(items));
        }));
        // SV-58: Filter (/) over every list below, client-side.
        rows.push_back(pField("Filter", sanitize(rs->filter), [this, rs] { openPrompt("Filter stations", rs->filter, [rs](const std::string &t) { rs->filter = base::trimmed(t); }); }));
        const std::string q = base::toLowerAscii(rs->filter);
        bool anyRows = false, anyLoaded = false;
        auto sortRows = [](std::vector<Json> &v, const std::string &key, bool flip) {
            auto freq = [](const Json &r) { return std::atof((!jstr(r, "frequency").empty() ? jstr(r, "frequency") : jstr(r, "detail")).c_str()); };
            if (key == "name")
                std::stable_sort(v.begin(), v.end(), [](const Json &x, const Json &y) { return base::toLowerAscii(jstr(x, "title")) < base::toLowerAscii(jstr(y, "title")); });
            else if (key == "frequency")
                std::stable_sort(v.begin(), v.end(), [&](const Json &x, const Json &y) { return freq(x) < freq(y); });
            if (flip)
                std::reverse(v.begin(), v.end());
        };
        auto section = [&](const std::string &title, const std::string &model, bool category, std::string *sortKey = nullptr, bool *flip = nullptr, bool withFreq = false) {
            rows.push_back(pHead(title));
            if (sortKey) {   // SV-55: Sort by Popularity / Name (/ Frequency) and the direction
                rows.push_back(pField("Sort by", std::string(*sortKey == "name" ? "Name" : *sortKey == "frequency" ? "Frequency" : "Popularity") + (*flip ? "  ▲" : "  ▼"), [this, sortKey, flip, withFreq] {
                    std::vector<MenuItem> items = {{"Popularity", 0, [sortKey] { *sortKey = "popularity"; }}, {"Name", 0, [sortKey] { *sortKey = "name"; }}};
                    if (withFreq)
                        items.push_back({"Frequency", 0, [sortKey] { *sortKey = "frequency"; }});
                    items.push_back({"Reverse the order", 'r', [flip] { *flip = !*flip; }});
                    openMenu("Sort by", std::move(items));
                }));
            }
            const client2::Model *m = m_store.findModel(model);
            if (!m || !m->known) {
                rows.push_back(pText("Loading…", true));
                return;
            }
            anyLoaded = true;
            if (jbool(jget(jget(m_store.prop("modelStatus"), model), "network"))) {
                rows.push_back(pText("Network error: please check your internet connection.", false));
                rows.back().err = true;
                return;
            }
            if (!m->count()) {
                rows.push_back(pText("Nothing here.", true));
                return;
            }
            m_store.ensureRows(model, 0, std::min(m->count(), 60));
            std::vector<Json> list;
            for (int i = 0; i < std::min(m->count(), 60); ++i)
                if (m->hasRow(i)) {
                    const Json row = m->row(i);
                    if (!q.empty() && base::toLowerAscii(jstr(row, "title") + " " + jstr(row, "subtitle")).find(q) == std::string::npos)
                        continue;
                    list.push_back(row);
                }
            if (sortKey)
                sortRows(list, *sortKey, *flip);
            if (list.empty()) {
                rows.push_back(pText(q.empty() ? "Nothing here." : "No stations match \"" + sanitize(rs->filter) + "\".", true));
                return;
            }
            anyRows = true;
            int shown = 0;
            for (const auto &row : list) {
                if (++shown > 12)
                    break;
                rows.push_back(pItem(s(row, "title"), s(row, "subtitle"), [this, row, category] {
                    if (category) {
                        openRadioCategory(jstr(row, "key"));
                    } else {
                        m_ipc.call("activateRow", row);
                        showMessage("Started live radio: " + sanitize(jstr(row, "title")), 3000);
                    }
                }, [this, row, category] {
                    if (!category)
                        openStationMenu(row);
                }));
            }
        };
        section("Recently played", "list:recentradio", false);
        rows.push_back(pField("Local stations radius", std::to_string(rs->radius) + " mile radius", [this, rs] {
            std::vector<MenuItem> items;
            for (int r : {25, 50, 100, 250, 500})
                items.push_back({std::to_string(r) + " mile radius", 0, [rs, r] { rs->radius = r; rs->loaded = false; }});
            openMenu("Local stations radius", std::move(items));
        }));
        section("Local stations", "list:localradio", false, &rs->locSort, &rs->locFlip, true);
        section("Categories", "list:radiocategories", true);
        section("Popular stations", "list:liveradio", false, &rs->popSort, &rs->popFlip);
        // SV-64: the library's own list; empty it says so.
        const client2::Model *mine = m_store.findModel("list:myliveradio");
        if (mine && mine->known && !mine->count() && q.empty()) {
            rows.push_back(pHead("My Live Radio"));
            rows.push_back(pText("You have no radio stations", true));
            rows.push_back(pItem("Browse Live Radio", "", [rs] { rs->filter.clear(); }));
        } else {
            section("My Live Radio", "list:myliveradio", false);
        }
        if (anyLoaded && !anyRows && !rs->langs.empty()) {   // SV-59: a language pick that leaves nothing
            rows.push_back(pText("No stations match the current focus", true));
            rows.back().err = true;
        }
        if (feature("liveRadioEdit"))
            rows.push_back(pItem("Add station…", "", [this] { openAddStation(); }));
        const Json &ae = jget(m_store.prop("liveRadio"), "addError");
        if (ae.is_object() && !jstr(ae, "text").empty()) {
            rows.push_back(pText(s(ae, "text")));
            rows.back().err = true;
        }
    }, "Enter: play   M: station menu   /: filter   Esc: back", [this] {
        if (feature("liveRadioEdit"))
            m_ipc.call("liveRadioAddErrorClear");
    }, [this, rs](const InputEvent &e, Panel &) {
        if (e.key == '/') {
            openPrompt("Filter stations", rs->filter, [rs](const std::string &t) { rs->filter = base::trimmed(t); });
            return true;
        }
        return false;
    });
}

void App::openStationMenu(const Json &row)
{
    const std::string key = jstr(row, "key");
    std::vector<MenuItem> items;
    items.push_back({"Play", 0, [this, row] { m_ipc.call("activateRow", row); }});
    items.push_back({"Station page", 0, [this, key] { openRadioStation(key); }});
    if (!feature("liveRadioEdit")) {
        openMenu(s(row, "title"), std::move(items));
        return;
    }
    items.push_back({"Add to library", 0, [this, oid = jstr(row, "oid")] { m_ipc.call("stationLibrary", Json{{"oid", oid}, {"add", true}}); }});
    items.push_back({"Edit station", 0, [this, key] { openStationEditor(key); }});
    openMenu(s(row, "title"), std::move(items));
}

void App::openRadioCategory(const std::string &key)
{
    m_ipc.call("radioCategoryOpen", Json{{"key", key}});
    m_ipc.call("loadList", Json{{"name", "radiocategorystations"}, {"category", key}});
    m_ipc.call("loadList", Json{{"name", "radiocategorychildren"}, {"category", key}});
    m_ipc.call("loadList", Json{{"name", "radiocategorylocal"}, {"category", key}, {"ordering", "location"}});
    pushPanel("Category", [this](std::vector<PRow> &rows) {
        const Json &c = m_store.prop("radioCategory");
        if (jbool(c, "loading") || !c.is_object()) {
            rows.push_back(pText("Loading…", true));
            return;
        }
        if (jbool(c, "failed")) {
            rows.push_back(pText("Network error: please check your internet connection."));
            rows.back().err = true;
            return;
        }
        rows.push_back(pHead(s(c, "name")));
        if (!s(c, "description").empty())
            addWrapped(rows, jstr(c, "description"), true);
        for (const auto &[model, title, cat] : {std::tuple<const char *, const char *, bool>{"list:radiocategorylocal", "Local stations", false}, {"list:radiocategorychildren", "Categories", true}, {"list:radiocategorystations", "Stations", false}}) {
            const client2::Model *m = m_store.findModel(model);
            if (!m || !m->known || !m->count())
                continue;
            rows.push_back(pHead(title));
            m_store.ensureRows(model, 0, std::min(m->count(), 60));
            for (int i = 0; i < std::min(m->count(), 30); ++i) {
                if (!m->hasRow(i))
                    continue;
                const Json row = m->row(i);
                rows.push_back(pItem(s(row, "title"), s(row, "subtitle"), [this, row, cat] {
                    if (cat)
                        openRadioCategory(jstr(row, "key"));
                    else
                        m_ipc.call("activateRow", row);
                }, [this, row, cat] {
                    if (!cat)
                        openStationMenu(row);
                }));
            }
        }
    }, "Enter: open or play   M: station menu   Esc: back", [this] { m_ipc.call("radioCategoryClose"); });
}

void App::openRadioStation(const std::string &key)
{
    m_ipc.call("radioStationOpen", Json{{"key", key}});
    pushPanel("Station", [this](std::vector<PRow> &rows) {
        const Json &r = m_store.prop("radioStation");
        if (jbool(r, "failed")) {
            const Json &e = jget(r, "error");
            rows.push_back(pText(s(e, "title")));
            rows.back().err = true;
            rows.push_back(pText(s(e, "text"), true));
            return;
        }
        if (jbool(r, "loading") || !r.is_object()) {
            rows.push_back(pText("Loading…", true));
            return;
        }
        rows.push_back(pHead(s(r, "name") + (jbool(r, "explicit") ? "   Explicit" : "") + (jbool(r, "adFree") ? "   Ad-free" : "")));
        if (!s(r, "location").empty() || !s(r, "frequency").empty())
            rows.push_back(pText(s(r, "location") + (s(r, "frequency").empty() ? "" : "  " + s(r, "frequency") + " " + s(r, "band")), true));
        for (const auto &c : jget(r, "categories")) {
            const std::string k = jstr(c, "key");
            rows.push_back(pItem("Category: " + s(c, "title"), "", [this, k] { openRadioCategory(k); }));
        }
        if (!s(r, "website").empty())
            rows.push_back(pField("Website", s(r, "website"), nullptr));
        std::string kw;
        for (const auto &k : jget(r, "keywords"))
            kw += (kw.empty() ? "" : ", ") + sanitize(k.is_string() ? k.get<std::string>() : std::string());
        if (!kw.empty())
            rows.push_back(pField("Keywords", kw, nullptr));
        if (!s(r, "description").empty()) {
            rows.push_back(pHead("Description"));
            addWrapped(rows, jstr(r, "description"));
        }
        if (feature("liveRadioEdit"))
            rows.push_back(pItem(jbool(r, "inLibrary") ? "Remove from library" : "Add to library", "", [this, oid = jstr(r, "oid"), on = jbool(r, "inLibrary")] { m_ipc.call("stationLibrary", Json{{"oid", oid}, {"add", !on}}); }));
        rows.push_back(pHead("Streams"));
        for (const auto &st : jget(r, "streams")) {
            const std::string oid = jstr(st, "oid");
            rows.push_back(pItem(s(st, "format") + "  " + s(st, "url"), jbool(st, "available") ? (jbool(st, "default") ? "Default stream" : "Make default") : "This stream is unavailable in your country",
                                 [this, oid, avail = jbool(st, "available")] {
                                     if (avail)
                                         m_ipc.call("radioStreamPlay", Json{{"oid", oid}});
                                 }, [this, oid, def = jbool(st, "default")] {
                                     if (!def)
                                         m_ipc.call("radioStreamDefault", Json{{"oid", oid}});
                                 }));
        }
    }, "Enter: play this stream   M: make default   Esc: back", [this] { m_ipc.call("radioStationClose"); });
}

void App::openAddStation()
{
    openPrompt("Station URL (Roon looks for a radio station at this address)", "", [this](const std::string &u) {
        m_ipc.call("liveRadioStationAdd", Json{{"url", base::trimmed(u)}});
        openStationEditorPanel();
    });
}

void App::openStationEditor(const std::string &key)
{
    m_ipc.call("liveRadioStationEdit", Json{{"key", key}});
    openStationEditorPanel();
}

void App::openStationEditorPanel()
{
    auto received = std::make_shared<Json>(Json::object());
    pushPanel("Edit station", [this, received](std::vector<PRow> &rows) {
        const Json &ed = jget(m_store.prop("liveRadio"), "stationEdit");
        if (!ed.is_object() || ed.empty()) {
            const Json &ae = jget(m_store.prop("liveRadio"), "addError");
            rows.push_back(pText(ae.is_object() && !jstr(ae, "text").empty() ? s(ae, "text") : "Looking for the station…", !(ae.is_object() && !jstr(ae, "text").empty())));
            if (ae.is_object() && !jstr(ae, "text").empty())
                rows.back().err = true;
            return;
        }
        const std::string key = jstr(ed, "key");
        if (jstr(*received, "key") != key)   // SV-76: what came in is what each field's reset goes back to
            *received = ed;
        auto field = [&](const char *label, const char *k) {
            const bool changed = jstr(*received, k) != jstr(ed, k);
            rows.push_back(pField(label, s(ed, k) + (changed ? "   (M resets)" : ""), [this, key, label, k, ed] {
                openPrompt(label, jstr(ed, k), [this, key, k](const std::string &v) { m_ipc.call("liveRadioStationSave", Json{{"key", key}, {k, base::trimmed(v)}}); });
            }));
            rows.back().alt = [this, key, k, received, changed] {
                if (changed)
                    m_ipc.call("liveRadioStationSave", Json{{"key", key}, {k, jstr(*received, k)}});
            };
        };
        rows.push_back(pHead(s(ed, "title")));
        field("Name", "name");
        field("Description", "description");
        field("Website", "website");
        field("Location", "location");
        field("Frequency", "frequency");
        field("Band", "band");
        std::string urls;
        for (const auto &u : jget(ed, "urls"))
            urls += (urls.empty() ? "" : ", ") + sanitize(u.is_string() ? u.get<std::string>() : std::string());
        rows.push_back(pField("Stream URLs", urls, [this, key, ed] {
            openPrompt("Stream URLs (comma separated)", "", [this, key](const std::string &v) {
                Json a = Json::array();
                for (const auto &u : base::split(v, ','))
                    if (!base::trimmed(u).empty())
                        a.push_back(base::trimmed(u));
                m_ipc.call("liveRadioStationSave", Json{{"key", key}, {"urls", a}});
            });
        }));
        rows.push_back(pItem("Image…", "", [this, key] {
            openPrompt("Image file (PNG or JPEG)", "", [this, key](const std::string &p) { m_ipc.call("liveRadioStationSave", Json{{"key", key}, {"image", base::trimmed(p)}}); });
        }));
        rows.push_back(pItem("Remove image", "", [this, key] { m_ipc.call("liveRadioStationSave", Json{{"key", key}, {"removeImage", true}}); }));
        const Json &err = jget(ed, "error");
        if (err.is_object() && !jstr(err, "text").empty()) {
            rows.push_back(pText(s(err, "text")));
            rows.back().err = true;
        }
        rows.push_back(pItem(s(ed, "saveLabel").empty() ? "Save" : s(ed, "saveLabel"), "", [this, key] {
            m_ipc.call("liveRadioStationSave", Json{{"key", key}});
            popPanel();
        }));
    }, "Enter: change   M: reset the field   Esc: close", [this] { m_ipc.call("liveRadioStationClose"); });
}

} // namespace loom::tui
