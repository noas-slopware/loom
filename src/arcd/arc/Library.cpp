#include "Library.h"

#include "base/Log.h"
#include "base/Strings.h"
#include "base/System.h"
#include "Crypto.h"
#include "Http.h"

#include <algorithm>
#include <ctime>
#include <random>
#include <set>

namespace arc {

using namespace loom::base;

namespace {

const std::set<std::string> kPages = {"home",          "album",         "artist",       "composition", "playlist",
                                      "mix",           "genre",         "station",      "show",        "search",
                                      "instantsearch", "searchlanding", "liveradio",    "genrebrowser", "stationbrowser",
                                      "folderbrowser", "folderdetails", "tidallanding", "tidalgenre", "tidalmood"};
// Page kinds whose Core route is not /pages/<kind> (docs/arc-protocol.md 13.9).
const std::map<std::string, std::string> kPageRoutes = {{"tidallanding", "/pages/landing-page/tidal"},
                                                        {"tidalgenre", "/pages/landing-page/tidal/genre"},
                                                        {"tidalmood", "/pages/landing-page/tidal/mood"}};
const std::map<std::string, std::string> kBrowsers = {{"albums", "albumbrowser"},
                                                      {"artists", "artistbrowser"},
                                                      {"tracks", "trackbrowser"},
                                                      {"composers", "composerbrowser"},
                                                      {"compositions", "compositionbrowser"}};
// ARC's defaults (preferences_manager.dart: AlbumBrowserSort.artist, TrackBrowserSort.albumArtist, ...).
const std::map<std::string, std::string> kDefaultSort = {{"albums", "album_artist"},
                                                         {"artists", "name"},
                                                         {"tracks", "album_artist"},
                                                         {"composers", "name"},
                                                         {"compositions", "composer_name"}};   // ARC's CompositionBrowserPreferences default
// The keys a browseSettings preference may have; the first eight go on the wire (docs/arc-protocol.md 5.1).
// The app languages ARC offers (Settings header, set_lang); the tag goes out as browseSettings.uiLanguage.
const std::vector<std::string> kUiLanguages = {"en", "de", "fr", "nl", "pl", "sv", "no", "ru", "it", "hu",
                                               "zh-hans", "ja", "ko", "es", "zh-hant", "pt"};
const std::vector<std::string> kBoolSettings = {"orderArtistsByLastFirstName", "orderComposersByLastFirstName",
                                                "orderVariousArtistsAlbumsByAlbumTitle", "includeHiddenItems",
                                                "folderBrowserDisplaysCoverArt"};

} // namespace

Json defaultBrowseSettings()
{
    return {{"orderAlbumsByDate", "originalReleaseDate"},
            {"orderArtistsByLastFirstName", false},
            {"orderComposersByLastFirstName", true},
            {"orderVariousArtistsAlbumsByAlbumTitle", true},
            {"includeHiddenItems", false},
            {"localizationLanguages", {"en"}},
            {"localizationContentSources", {"rovi-albums:en", "wikipedia:en", "rovi-artists:en", "rovi-compositions:en"}},
            {"uiLanguage", "en"}};
}

const std::vector<std::string> &browseLanguages()
{
    // remote_config.dart enabledLocalizationLanguages() default
    static const std::vector<std::string> l = {"en", "da", "de", "es", "fr", "it", "hu", "nl", "no", "pl",
                                               "pt", "sv", "vi", "ru", "uk", "ja", "zh-hans", "zh-hant", "ko", "th"};
    return l;
}

const std::vector<std::string> &browseContentSources()
{
    // translation_helpers.dart enabledContentLanguages()
    static const std::vector<std::string> l = {
        "rovi-albums:en", "wikipedia:en",      "rovi-artists:en",   "rovi-compositions:en", "wikipedia:en-simple",
        "wikipedia:da",   "wikipedia:de",      "wikipedia:es",      "wikipedia:fr",         "wikipedia:it",
        "wikipedia:hu",   "wikipedia:nl",      "wikipedia:no",      "wikipedia:pl",         "wikipedia:pt",
        "wikipedia:sv",   "wikipedia:vi",      "wikipedia:ru",      "wikipedia:uk",         "wikipedia:ja",
        "wikipedia:zh-hans", "wikipedia:zh-hant", "wikipedia:ko",   "wikipedia:th"};
    return l;
}

Json defaultFocusCriteria()
{
    Json f = Json::object();
    for (const char *m : {"genres", "performers", "production", "composers", "labels"}) {
        std::string cap(m);
        cap[0] = char(std::toupper(cap[0]));
        f[std::string(m) + "Mode"] = 0;
        f["require" + cap] = Json::array();
        f["exclude" + cap] = Json::array();
    }
    for (const char *k : {"Ratings", "SampleRates", "BitsPerSample", "ChannelLayout", "Types", "Locations", "Formats",
                          "MainImageSizes"}) {
        f[std::string("require") + k] = Json::array();
        f[std::string("exclude") + k] = Json::array();
    }
    f["requireFavorite"] = false;
    f["requireTagIds"] = Json::array();
    f["requireDownloadedIds"] = Json::array();
    return f;
}

std::string localTimeIso()
{
    const std::time_t t = std::time(nullptr);
    std::tm tm {};
    localtime_r(&t, &tm);
    char buf[64];
    std::strftime(buf, sizeof buf, "%Y-%m-%dT%H:%M:%S%z", &tm);
    std::string s = buf;   // +0900 -> +09:00
    if (s.size() > 5)
        s.insert(s.size() - 2, ":");
    return s;
}

Library::Library(Session &session, Store &store, ipc::PropStore &props, ipc::ModelStore &models, ipc::Server &server)
    : m_session(session), m_store(store), m_props(props), m_models(models), m_server(server)
{
    // Pages still waiting for the Core when it turns out to be gone answer "offline" (docs/arc-protocol.md 18).
    m_session.offlineChanged.connect(m_life, [this] {
        if (!m_session.offline()) {
            if (m_refreshLater)
                refresh();
            return;
        }
        std::vector<std::string> waiting;
        for (auto &[k, r] : m_running)
            if (r.wentOffline) {
                *r.wentOffline = true;
                waiting.push_back(k);
            }
        for (const auto &k : waiting)
            cancelRunning(k);
    });
    m_session.loggedOut.connect(m_life, [this] {
        // Session::logout already ended its pages (each answered "cancelled"); anything left goes the same way.
        std::vector<std::string> keys;
        for (const auto &[key, r] : m_running)
            keys.push_back(key);
        for (const auto &k : keys)
            cancelRunning(k);
        m_running.clear();
    });
    publishBrowseSettings();
}

void Library::cancelRunning(const std::string &key)
{
    auto it = m_running.find(key);
    if (it == m_running.end())
        return;
    const uint64_t handle = it->second.handle;
    m_running.erase(it);
    m_session.cancelPage(handle);   // its onDone answers the caller with "cancelled"
}

Json Library::browseSettings() const
{
    Json b = defaultBrowseSettings();
    const Json &pref = jget(m_store.data(), "browseSettings");
    if (!pref.is_object())
        return b;
    if (const std::string d = jstr(pref, "orderAlbumsByDate"); d == "releaseDate" || d == "originalReleaseDate")
        b["orderAlbumsByDate"] = d;
    for (const auto &k : kBoolSettings)
        if (k != "folderBrowserDisplaysCoverArt" && jget(pref, k).is_boolean())
            b[k] = jget(pref, k);
    if (const Json &l = jget(pref, "localizationLanguages"); l.is_array() && !l.empty())
        b["localizationLanguages"] = l;
    if (const Json &l = jget(pref, "localizationContentSources"); l.is_array())
        b["localizationContentSources"] = l;
    if (const std::string u = jstr(pref, "uiLanguage"); std::find(kUiLanguages.begin(), kUiLanguages.end(), u) != kUiLanguages.end())
        b["uiLanguage"] = u;
    return b;
}

void Library::publishBrowseSettings()
{
    Json p = browseSettings();
    p["folderBrowserDisplaysCoverArt"] = jboolOr(jget(m_store.data(), "browseSettings"), "folderBrowserDisplaysCoverArt", true);
    p["availableLanguages"] = browseLanguages();
    p["availableContentSources"] = browseContentSources();
    p["availableUiLanguages"] = kUiLanguages;
    m_props.set("browseSettings", p);
}

void Library::setBrowseSettings(const Json &args, ipc::Reply reply)
{
    Json pref = jget(m_store.data(), "browseSettings");
    if (!pref.is_object())
        pref = Json::object();
    auto inList = [](const std::vector<std::string> &l, const std::string &v) { return std::find(l.begin(), l.end(), v) != l.end(); };
    for (auto it = args.begin(); it != args.end(); ++it) {
        const std::string &k = it.key();
        const Json &v = it.value();
        if (k == "orderAlbumsByDate") {
            if (v != "releaseDate" && v != "originalReleaseDate")
                return reply(false, "orderAlbumsByDate is releaseDate or originalReleaseDate");
        } else if (std::find(kBoolSettings.begin(), kBoolSettings.end(), k) != kBoolSettings.end()) {
            if (!v.is_boolean())
                return reply(false, k + " is a boolean");
        } else if (k == "uiLanguage") {
            if (!v.is_string() || !inList(kUiLanguages, jstr(v)))
                return reply(false, "unknown uiLanguage " + jstr(v));
        } else if (k == "localizationLanguages" || k == "localizationContentSources") {
            const bool langs = k == "localizationLanguages";
            if (!v.is_array() || (langs && v.empty()))
                return reply(false, k + (langs ? " is a non-empty list" : " is a list"));
            for (const auto &e : v) {
                const std::string s = jstr(e);
                // The Core answers 500 to a content source without ':' (docs/arc-protocol.md 5.1).
                if (!e.is_string() || !inList(langs ? browseLanguages() : browseContentSources(), s))
                    return reply(false, "unknown " + std::string(langs ? "language " : "content source ") + s);
            }
        } else {
            return reply(false, "unknown browse setting " + k);
        }
        pref[k] = v;
    }
    const Json before = browseSettings();
    m_store["browseSettings"] = pref;
    m_store.save();
    publishBrowseSettings();
    reply(true, m_props.get("browseSettings"));
    if (browseSettings() != before)
        refresh();
}

void Library::refresh()
{
    m_refreshLater = m_session.offline();
    if (m_refreshLater)
        return;
    m_objects.clear();
    outdated.emit();
    for (const auto &[kind, seq] : std::map(m_latestSeq)) {
        if (kind == "search" || kind == "instantsearch")
            continue;   // answers to a question: whoever asked it asks again
        Json args = jget(m_props.get("page:" + kind), "request");
        if (!args.is_object())
            continue;
        args.erase("localTime");
        openPage(kind, args, [](bool, const Json &) {});
    }
}

void Library::registerCalls(ipc::Server &server)
{
    server.addCall("openPage", [this](const Json &args, ipc::Reply reply) { openPage(jstr(args, "page"), args, reply); });
    server.addCall("openBrowser", [this](const Json &args, ipc::Reply reply) { openBrowser(args, reply); });
    server.addCall("setBrowseSettings", [this](const Json &args, ipc::Reply reply) { setBrowseSettings(args, reply); });
    // Go to folder (docs/arc-protocol.md 13.7): where a local track or album lives, {locationId, relativePath}.
    server.addCall("contentLocation", [this](const Json &args, ipc::Reply reply) {
        const std::string type = jstr(args, "objectType"), id = jstr(args, "objectId");
        if ((type != "track" && type != "album") || !safeRouteId(id))
            return reply(false, "objectType (track or album) and objectId required");
        m_session.coreCall("/contentlocation/" + type + "/" + id, Json(), [reply](CoreReply &r) {
            if (r.status == 404)
                return reply(true, Json());
            if (!r.ok())
                return reply(false, r.error.empty() ? "HTTP " + std::to_string(r.status) : r.error);
            reply(true, r.value);
        });
    });
    // Focus (docs/arc-protocol.md 5.5): the live histograms and the result count for a criteria, and the per-text lists.
    server.addCall("focus", [this](const Json &args, ipc::Reply reply) {
        static const std::set<std::string> kBrowsersF = {"albumbrowser", "trackbrowser", "artistbrowser", "composerbrowser", "compositionbrowser"};
        static const std::set<std::string> kSubs = {"albumbrowser/artists", "albumbrowser/labels", "trackbrowser/artists",
                                                    "artistbrowser/countries", "composerbrowser/countries", "composerbrowser/birthplaces",
                                                    "composerbrowser/deathplaces", "compositionbrowser/instrumentations",
                                                    "compositionbrowser/forms", "compositionbrowser/composers"};
        const std::string browser = jstr(args, "browser"), sub = jstr(args, "list");
        if (!kBrowsersF.count(browser))
            return reply(false, "unknown browser " + browser);
        if (!sub.empty() && !kSubs.count(browser + "/" + sub))
            return reply(false, "unknown focus list " + sub);
        Json focus = defaultFocusCriteria();
        if (const Json &f = jget(args, "focusCriteria"); f.is_object())
            for (auto it = f.begin(); it != f.end(); ++it)
                focus[it.key()] = it.value();
        Json body = {{"focusCriteria", focus}, {"profileId", m_session.profileId()}, {"browseSettings", browseSettings()}};
        if (!sub.empty()) {
            body["textFilter"] = jstr(args, "textFilter");
            if (args.contains("category"))
                body["category"] = jstr(args, "category");
        }
        m_session.coreCall("/focus/" + browser + (sub.empty() ? "" : "/" + sub), body, [reply](CoreReply &r) {
            if (!r.ok())
                return reply(false, r.error.empty() ? "HTTP " + std::to_string(r.status) : r.error);
            reply(true, r.value);
        });
    });
    // Sort (and, for composers and compositions, ARC's "Classical only" switch) of an open browser: no new request.
    // Remembered per browser like ARC's BrowserPreferences. Choosing "random" (albums) shuffles anew every time.
    server.addCall("setBrowserSort", [this](const Json &args, ipc::Reply reply) {
        const std::string kind = jstr(args, "kind");
        auto it = m_browsers.find(kind);
        if (it == m_browsers.end())
            return reply(false, "browser not open: " + kind);
        Json changes = Json::object();
        if (args.contains("sort")) {
            const std::string sort = jstr(args, "sort");
            if (sort != "random" && !jget(it->second.sorted, sort).is_object())
                return reply(false, "unknown sort " + sort);
            if (sort == "random" && kind != "albums")
                return reply(false, "random is an albums sort");
            changes["sort"] = sort;
            if (sort == "random")
                changes["randomSortSeed"] = Json(uint32_t(std::random_device {}()));
            it->second.sort = sort;
        }
        if (args.contains("descending")) {
            it->second.descending = jbool(args, "descending");
            changes["descending"] = it->second.descending;
        }
        if (args.contains("classicalOnly")) {
            if (kind != "composers" && kind != "compositions")
                return reply(false, "classicalOnly is a composers and compositions switch");
            changes["classicalOnly"] = jbool(args, "classicalOnly");
        }
        setBrowserPref(kind, changes);
        renderBrowser(kind);
        reply(true, Json::object());
    });
    // An object's own lists (docs/arc-protocol.md 13.8): POST /browse/<list> with the Core's orderings, then the
    // listed objects (POST /metadata) so a frontend can show the rows at once.
    server.addCall("browse", [this](const Json &args, ipc::Reply reply) {
        static const std::map<std::string, std::pair<std::string, std::set<std::string>>> kLists = {
            {"composition/recordings", {"compositionId", {"popularity", "date", "releaseDate", "originalReleaseDate", "albumTitle", "title"}}},
            {"composition/albums", {"compositionId", {"popularity", "releaseDate", "originalReleaseDate", "title"}}},
            {"artist/recordings", {"artistId", {"popularity", "date", "releaseDate", "originalReleaseDate", "albumTitle", "title"}}},
            {"artist/albums", {"artistId", {"popularity", "releaseDate", "originalReleaseDate", "title"}}},
            {"artist/compositions", {"artistId", {"popularity", "compositionDate", "title", "catalogNumber"}}},
            {"artist/shows", {"artistId", {"popularity"}}}};   // nugs: by year, newest first, no orders
        const std::string list = jstr(args, "list");
        auto it = kLists.find(list);
        if (it == kLists.end())
            return reply(false, "unknown list " + list);
        const std::string idKey = it->second.first, id = jstr(args, idKey);
        if (id.empty() || !safeRouteId(id))
            return reply(false, idKey + " required");
        const std::string ordering = jstrOr(args, "ordering", "popularity");
        if (!it->second.second.count(ordering))
            return reply(false, "unknown ordering " + ordering);
        if (m_session.offline())
            return reply(false, "offline");
        Json body = {{idKey, id}, {"profileId", m_session.profileId()}, {"browseSettings", browseSettings()},
                     {"ordering", ordering}, {"ascending", jbool(args, "ascending")}};
        if (list.ends_with("/recordings"))
            body["requireIsComplete"] = jbool(args, "requireIsComplete");
        if (list == "artist/albums" && jget(args, "discographyVersion").is_number())
            body["discographyVersion"] = args["discographyVersion"];
        const bool objects = jboolOr(args, "objects", true);
        m_session.coreCall("/browse/" + list, body, [this, reply, objects](CoreReply &r) {
            if (!r.ok())
                return reply(false, r.error.empty() ? "HTTP " + std::to_string(r.status) : r.error);
            if (!objects)
                return reply(true, r.value);
            auto result = std::make_shared<Json>(r.value);
            std::vector<std::string> ids;
            for (const auto &g : jget(*result, "groups"))
                for (const auto &i : jget(g, "items"))
                    for (const char *k : {"trackId", "albumId", "compositionId"})
                        if (const std::string x = jstr(i, k); !x.empty())
                            ids.push_back(x);
            if (ids.empty()) {
                (*result)["objects"] = Json::object();
                return reply(true, *result);
            }
            fetchObjects(ids, [result, reply](bool ok, const Json &objs) {
                (*result)["objects"] = ok ? objs : Json::object();
                reply(true, *result);
            });
        });
    });
    // The public link of an album or track: POST /link/<id>, a bare URL. (The Core never answers /link/resolve.)
    server.addCall("shareLink", [this](const Json &args, ipc::Reply reply) {
        const std::string id = jstr(args, "objectId");
        if (!safeRouteId(id))
            return reply(false, "objectId required");
        if (m_session.offline())
            return reply(false, "offline");
        m_session.coreCall("/link/" + id, Json::object(), [reply](CoreReply &r) {
            const std::string url = trimmed(r.text);
            if (!r.ok() || !url.starts_with("https://"))
                return reply(false, r.error.empty() ? r.ok() ? std::string("no link") : "HTTP " + std::to_string(r.status) : r.error);
            reply(true, Json {{"url", url}});
        });
    });
    // A streaming service's "view all" list (docs/arc-protocol.md 13.9): POST /<service>/<list>/<category>. The Core sends the
    // first hundred whatever `offset` and `count` say: {playlists|albums|tracks|mixes|artists}, plus their objects here.
    server.addCall("tidalList", [this](const Json &args, ipc::Reply reply) {
        static const std::map<std::string, std::set<std::string>> kCategories = {
            {"tidal/playlists", {"new", "staffPicks", "popular", "essentials", "justUpdated", "hiresHeadphone"}},
            {"tidal/albums", {"suggestedNewAlbums", "staffPicksAlbums", "risingAlbums", "topAlbums", "favoriteAlbums"}},
            {"tidal/tracks", {"recommendedNewTracks", "staffPicksTracks", "risingTracks", "topTracks", "favoriteTracks"}},
            {"tidal/mixes", {"mixesForYou", "historyMixes"}},
            {"qobuz/albums", {"grandSelection", "stillTrending", "pressAwards", "topAlbums", "idealDiscography", "qobuzissimes", "favoriteAlbums"}},
            {"qobuz/playlists", {"newReleases", "focus", "listeningWith", "labelStories", "moods", "qobuzArtists", "eventsAndMedia", "hifiPartners", "myPlaylists"}},
            {"qobuz/artists", {"favoriteArtists"}},
            {"qobuz/tracks", {"favoriteTracks"}},
            {"kkbox/playlists", {"becauseYouListened", "dailyPicks", "newHits", "sessions", "featured", "genre", "mood", "favoritePlaylists"}},
            {"kkbox/albums", {"favoriteAlbums"}},
            {"kkbox/tracks", {"favoriteTracks"}}};
        const std::string service = jstrOr(args, "service", "tidal"), list = jstr(args, "list"), category = jstr(args, "category"), genre = jstr(args, "genrePath");
        // A TIDAL genre's lists: /tidal/genre/{playlists,albums,tracks}/<genrePath> (13.9).
        const bool ofGenre = service == "tidal" && !genre.empty() && (list == "playlists" || list == "albums" || list == "tracks");
        if (const auto it = kCategories.find(service + "/" + list); !ofGenre && (it == kCategories.end() || !it->second.count(category)))
            return reply(false, "unknown " + std::string(service == "tidal" ? "TIDAL" : service) + " list " + list + "/" + category);
        if (m_session.offline())
            return reply(false, "offline");
        Json body = {{"profileId", m_session.profileId()}, {"browseSettings", browseSettings()}};
        if (args.contains("filterGenreIds"))
            body["filterGenreIds"] = args["filterGenreIds"];   // Qobuz
        const std::string route = ofGenre ? "/tidal/genre/" + list + "/" + http::urlEncode(genre) : "/" + service + "/" + list + "/" + category;
        m_session.coreCall(route, body, withObjects(list, reply));
    });
    // nugs: the shows of a venue or with a song, the artists that played in a year.
    server.addCall("nugsList", [this](const Json &args, ipc::Reply reply) {
        const int venue = jint(args, "venue"), year = jint(args, "year");
        const std::string song = jstr(args, "song");
        if (!venue && !year && song.empty())
            return reply(false, "venue, song or year required");
        if (m_session.offline())
            return reply(false, "offline");
        const std::string route = venue ? "/shows/venue/" + std::to_string(venue) : year ? "/shows/artists/by_year/" + std::to_string(year) : "/shows/song/" + http::urlEncode(song);
        m_session.coreCall(route, Json(), withObjects(year && !venue ? "artists" : "shows", reply));
    });
    server.addCall("fetchObjects", [this](const Json &args, ipc::Reply reply) {
        fetchObjects(jstringList(jget(args, "ids")), [reply](bool ok, const Json &objs) {
            reply(ok, ok ? Json {{"objects", objs}} : objs);
        });
    });
    server.addCall("fetchTracks", [this](const Json &args, ipc::Reply reply) {
        fetchTracks(jstringList(jget(args, "ids")), [reply](bool ok, const Json &t) { reply(ok, ok ? Json {{"tracks", t}} : t); });
    });
    server.addCall("lyrics", [this](const Json &args, ipc::Reply reply) {
        const std::string id = jstr(args, "trackId");
        if (!safeRouteId(id))
            return reply(false, "trackId required");
        const bool lrc = jbool(args, "lrc");
        m_session.coreCall("/tracks/" + id + (lrc ? "/lrc" : "/lyrics"), Json(), [reply](CoreReply &r) {
            if (r.status == 404)
                return reply(true, Json());
            reply(r.ok(), r.ok() ? r.value : Json(r.error.empty() ? "HTTP " + std::to_string(r.status) : r.error));
        });
    });
}

// The answer of a list route with the objects of its items: {<list>: [...], objects}.
std::function<void(CoreReply &)> Library::withObjects(const std::string &list, ipc::Reply reply)
{
    return [this, list, reply](CoreReply &r) {
        if (!r.ok())
            return reply(false, r.error.empty() ? "HTTP " + std::to_string(r.status) : r.error);
        auto result = std::make_shared<Json>(r.value);
        m_session.core().expandAll(*result);
        std::vector<std::string> ids;
        for (const auto &x : jget(*result, list))
            for (const char *k : {"albumId", "trackId", "artistId"})
                if (const std::string id = jstr(x, k); !id.empty())
                    ids.push_back(id);
        (*result)["objects"] = Json::object();
        if (ids.empty())
            return reply(true, *result);
        auto put = [result, reply](bool ok, const Json &objs) {
            if (ok && objs.is_object())
                (*result)["objects"] = objs;
            else if (ok && objs.is_array())
                for (const auto &t : objs)
                    (*result)["objects"][jstr(t, "trackId")] = t;
            reply(true, *result);
        };
        if (list == "tracks")
            fetchTracks(ids, put);
        else
            fetchObjects(ids, put);
    };
}

void Library::openPage(const std::string &kind, const Json &args, ipc::Reply reply)
{
    if (!kPages.count(kind))
        return reply(false, "unknown page " + kind);
    cancelRunning(kind);   // the one still streaming answers "cancelled"
    const uint64_t seq = ++m_seq;
    m_latestSeq[kind] = seq;
    Json body = {{"profileId", m_session.profileId()}, {"browseSettings", browseSettings()}};
    for (auto it = args.begin(); it != args.end(); ++it)
        if (it.key() != "page")
            body[it.key()] = it.value();
    if (kind == "home" || kind == "tidallanding") {
        if (!body.contains("localTime"))
            body["localTime"] = localTimeIso();
        if (kind == "home" && !body.contains("whatYouveBeenListeningToPeriod"))
            body["whatYouveBeenListeningToPeriod"] = "week";
    }
    if (kind == "instantsearch" && !body.contains("cancelKey"))
        body["cancelKey"] = "arcd";
    Json request = body;
    request.erase("browseSettings");
    request.erase("profileId");
    const std::string prop = "page:" + kind;
    struct Acc {
        Json page;
        Json frags = Json::array();   // as they came, for the page cache
    };
    auto acc = std::make_shared<Acc>();
    auto wentOffline = std::make_shared<bool>(false);
    acc->page = {{"seq", seq}, {"request", request}, {"loading", true}, {"complete", false}, {"fragments", Json::object()},
                 {"objects", Json::object()}, {"order", Json::array()}};
    m_props.set(prop, acc->page);
    CoreConnection::PageHandlers h;
    const bool caching = !pageCacheDir.empty() && !m_session.offline();
    h.onFragment = [this, kind, seq, acc, caching](PageFragment &f) {
        Json value = std::move(f.value);
        m_session.core().expandAll(value);
        if (caching)
            acc->frags.push_back({{"type", f.type}, {"id", f.id}, {"value", value}});
        if (f.type.starts_with("object.") && !f.id.empty()) {
            acc->page["objects"][f.id] = value;
            remember(f.id, value);
        } else {
            acc->page["fragments"][f.type] = value;
            if (!f.id.empty())
                acc->page["fragmentIds"][f.type] = f.id;
            acc->page["order"].push_back(f.type);
            if (f.type == "page.not_found")
                acc->page["notFound"] = true;
        }
        m_server.broadcastRaw({{"event", "pageFragment"}, {"page", kind}, {"seq", seq}, {"type", f.type},
                            {"id", f.id.empty() ? Json() : Json(f.id)}, {"value", value}});
    };
    auto finish = [this, kind, seq, acc, prop, reply, wentOffline](bool ok, const std::string &err0, long status) {
        const std::string err = *wentOffline ? std::string("offline") : err0;
        const bool cancelled = !ok && err == "cancelled";
        acc->page["loading"] = false;
        acc->page["complete"] = ok;
        if (!ok)
            acc->page["error"] = err;
        if (cancelled)
            acc->page["cancelled"] = true;
        m_props.set(prop, acc->page);
        if (ok && !acc->frags.empty() && !jbool(acc->page, "notFound")) {
            mkpath(pageCacheDir, 0700);
            writeFileAtomic(pageCachePath(kind, jget(acc->page, "request")), acc->frags.dump(), 0600);
        }
        Json done = {{"event", "pageDone"}, {"page", kind}, {"seq", seq}, {"ok", ok}};
        if (cancelled)
            done["cancelled"] = true;
        m_server.broadcastRaw(done);
        if (ok)
            reply(true, Json {{"seq", seq}, {"fragments", acc->page["order"].size()}, {"objects", acc->page["objects"].size()}});
        else
            reply(false, cancelled ? err : err + (status ? " (HTTP " + std::to_string(status) + ")" : ""));
    };
    h.onDone = [this, kind, seq, acc, finish, reply](bool ok, const std::string &err, long status) {
        auto it = m_running.find(kind);
        if (it != m_running.end() && it->second.seq == seq)
            m_running.erase(it);
        // The artist and album pages name objects they do not carry (a real Core: an artist's 56 library albums, the groups
        // of Member of, the album's Credited on people); ARC reads those with /metadata before it draws the sections
        // (docs/arc-ux.md 41, 43). They join the page's objects (and its cache) before it is complete.
        const std::vector<std::string> missing = ok && !jbool(acc->page, "cached") ? missingRefs(kind, acc->page) : std::vector<std::string>();
        if (missing.empty())
            return finish(ok, err, status);
        fetchObjects(missing, [this, kind, seq, acc, finish, reply, status](bool fetched, const Json &objs) {
            if (m_latestSeq[kind] != seq) {
                // A newer request of this kind took the prop over meanwhile: this one ends as cancelled, prop untouched.
                m_server.broadcastRaw({{"event", "pageDone"}, {"page", kind}, {"seq", seq}, {"ok", false}, {"cancelled", true}});
                return reply(false, "cancelled");
            }
            if (fetched)
                for (const auto &[id, o] : objs.items()) {
                    if (!o.is_object() || o.empty())
                        continue;
                    const std::string type = "object." + std::string(o.contains("trackId") ? "track" : o.contains("compositionId") ? "composition"
                                                                     : o.contains("albumId") ? "album" : "artist");
                    acc->page["objects"][id] = o;
                    acc->frags.push_back({{"type", type}, {"id", id}, {"value", o}});
                    m_server.broadcastRaw({{"event", "pageFragment"}, {"page", kind}, {"seq", seq}, {"type", type}, {"id", id}, {"value", o}});
                }
            finish(true, {}, status);
        });
    };
    if (m_session.offline()) {
        // Offline: a downloaded album or playlist shows from the page kept with it (docs/arc-protocol.md 18.2); the
        // rest needs the Core.
        auto frags = offlinePage ? offlinePage(kind, args) : std::nullopt;
        if (!frags && !pageCacheDir.empty()) {
            // A page loaded before (Home, a search, an artist ...): shown again, marked cached; tracks that only
            // stream are "unavailable" (ARC's Unavailable rows).
            if (auto data = readFile(pageCachePath(kind, request)); data) {
                Json cached = Json::parse(std::string(*data), nullptr, false);
                if (cached.is_array()) {
                    Json unavailable = Json::array();
                    for (const auto &f : cached)
                        if (jstr(f, "type") == "object.track" && !(trackDownloaded && trackDownloaded(jstr(f, "id"))))
                            unavailable.push_back(jstr(f, "id"));
                    acc->page["cached"] = true;
                    acc->page["unavailable"] = unavailable;
                    frags = cached;
                }
            }
        }
        if (!frags) {
            Loop::instance().invokeLater([h] { h.onDone(false, "offline", 0); }, m_life.guard());
            return;
        }
        {
            Loop::instance().invokeLater([h, frags] {
                for (const auto &f : *frags) {
                    PageFragment pf;
                    pf.type = jstr(f, "type");
                    pf.id = jstr(f, "id");
                    pf.value = jget(f, "value");
                    h.onFragment(pf);
                }
                h.onDone(true, {}, 200);
            }, m_life.guard());
            return;
        }
    }
    const auto route = kPageRoutes.find(kind);
    m_running[kind] = {m_session.corePage(route == kPageRoutes.end() ? "/pages/" + kind : route->second, body, h), seq, wentOffline};
}

std::vector<std::string> Library::missingRefs(const std::string &kind, const Json &page) const
{
    const Json &frags = jget(page, "fragments");
    const Json &objects = jget(page, "objects");
    std::vector<std::string> out;
    auto add = [&](const std::string &id) {
        if (!id.empty() && !objects.contains(id) && std::find(out.begin(), out.end(), id) == out.end())
            out.push_back(id);
    };
    auto artists = [&](const char *type) {
        for (const auto &a : jget(jget(frags, type), "artists"))
            add(jstr(a, "artistId"));
    };
    if (kind == "artist") {
        for (const auto &g : jget(jget(frags, "page.artist.library_albums"), "groups"))
            for (const auto &i : jget(g, "items"))
                add(jstr(i, "albumId"));
        const Json &rec = jget(frags, "page.artist.recommended_albums");
        for (const char *k : {"recommendedAlbumIds", "latestAlbumIds", "appearsOnAlbumIds"})
            for (const auto &id : jget(rec, k))
                add(jstr(id));
        for (const auto &a : jget(jget(frags, "page.artist.new_releases_for_fans_of"), "albums"))
            add(jstr(a, "albumId"));
        for (const char *t : {"page.artist.member_of", "page.artist.similar_artists", "page.artist.top_performers",
                              "page.artist.top_conductors_of", "page.artist.similar_composers", "page.artist.also_known_as",
                              "page.artist.key_members_of", "page.artist.artists_born_in", "page.artist.collaborators"})
            artists(t);
        for (const auto &r : jget(jget(frags, "page.artist.relationships"), "relationships"))
            add(jstr(r, "artistId"));
    } else if (kind == "composition") {
        for (const char *t : {"page.composition.top_performers", "page.composition.top_conductors", "page.composition.top_ensembles"})
            artists(t);
        for (const auto &w : jget(jget(frags, "page.composition.popular_form_by_composer"), "compositions"))
            add(jstr(w, "compositionId"));
    } else if (kind == "album") {
        artists("page.album.similar_artists");
        for (const auto &c : jget(jget(frags, "page.album.credits"), "creditedOn"))
            add(jstr(c, "artistId"));
        for (const auto &group : jget(frags, "page.album.versions"))
            for (const auto &v : group)
                add(jstr(v, "albumId"));
    }
    return out;
}

std::string Library::pageCachePath(const std::string &kind, const Json &request) const
{
    // The request without what changes on every call (Home's local time, the instant search cancel key).
    Json key = request;
    for (const char *k : {"localTime", "cancelKey", "page"})
        key.erase(k);
    const std::string id = kind + "\n" + m_session.core().coreId() + "\n" + m_session.profileId() + "\n" + browseSettings().dump() + "\n" + key.dump();
    return pageCacheDir + "/" + kind + "-" + toHex(crypto::sha1(id)).substr(0, 24) + ".json";
}

void Library::loadBrowser(const std::string &key, const std::string &kind, const Json &focus,
                          std::function<void(bool, const std::string &, std::shared_ptr<Browser>)> done)
{
    auto fresh = std::make_shared<Browser>();
    const auto route = kBrowsers.find(kind);
    if (route == kBrowsers.end())
        return done(false, "unknown browser " + kind, fresh);
    cancelRunning(key);
    if (m_session.offline()) {
        // Offline the browsers show what is downloaded (ARC's requireIsDownloadedWhenOffline), by title.
        const Json objs = offlineObjects ? offlineObjects(kind) : Json::array();
        std::vector<Json> v(objs.begin(), objs.end());
        auto title = [](const Json &o) { return jstrOr(o, "title", jstr(o, "name")); };
        std::stable_sort(v.begin(), v.end(), [&](const Json &a, const Json &c) { return localeAwareCompare(title(a), title(c)) < 0; });
        Json ids = Json::array();
        for (const auto &o : v) {
            const std::string id = jstrOr(o, "albumId", jstrOr(o, "artistId", jstr(o, "trackId")));
            ids.push_back(id);
            fresh->filter[id] = {title(o), jstr(o, "albumArtist")};
            remember(id, o);
        }
        fresh->sort = "album_title";
        fresh->sorted = {{"album_title", {{"primarySort", ids}, {"fallbackSort", Json::array()}}}};
        fresh->extra = {{"offline", true}};
        return done(true, {}, fresh);
    }
    Json criteria = defaultFocusCriteria();
    if (focus.is_object())
        for (auto it = focus.begin(); it != focus.end(); ++it)
            criteria[it.key()] = it.value();
    const Json body = {{"profileId", m_session.profileId()}, {"browseSettings", browseSettings()}, {"version", 3}, {"focusCriteria", criteria}};
    const uint64_t seq = ++m_seq;
    const std::string prefix = "page." + route->second + ".";
    CoreConnection::PageHandlers h;
    h.onFragment = [fresh, prefix](PageFragment &f) {
        if (!f.type.starts_with(prefix))
            return;
        const std::string rest = f.type.substr(prefix.size());
        if (rest.starts_with("items.sorted."))
            fresh->sorted[rest.substr(13)] = f.value;
        else if (rest == "items.filter")
            fresh->filter = f.value;
        else
            fresh->extra[rest] = f.value;
    };
    h.onDone = [this, key, seq, fresh, done](bool ok, const std::string &err, long) {
        auto it = m_running.find(key);
        if (it != m_running.end() && it->second.seq == seq)
            m_running.erase(it);
        done(ok, err, fresh);
    };
    m_running[key] = {m_session.corePage("/pages/" + route->second, body, h), seq};
}

void Library::openBrowser(const Json &args, ipc::Reply reply)
{
    const std::string kind = jstr(args, "kind"), key = "browser:" + kind;
    if (!kBrowsers.contains(kind))
        return reply(false, "unknown browser " + kind);
    const Json pref = browserPref(kind);
    const std::string sort = jstrOr(args, "sort", jstr(pref, "sort"));
    const bool descending = args.contains("descending") ? jbool(args, "descending") : jbool(pref, "descending");
    if (!m_session.offline()) {
        if (args.contains("sort") || args.contains("descending"))
            setBrowserPref(kind, {{"sort", sort}, {"descending", descending}});
        m_models.rows(key, {"id", "title", "subtitle"})->setLoading(true);
    }
    loadBrowser(key, kind, jget(args, "focus"), [this, kind, key, sort, descending, reply](bool ok, const std::string &err, std::shared_ptr<Browser> fresh) {
        if (!ok) {
            m_models.rows(key, {"id", "title", "subtitle"})->setLoading(false);
            return reply(false, err);
        }
        const bool offline = jbool(fresh->extra, "offline");
        if (!offline) {
            fresh->sort = sort;
            fresh->descending = descending;
            if (sort != "random" && !jget(fresh->sorted, sort).is_object() && !fresh->sorted.empty())
                fresh->sort = fresh->sorted.begin().key();   // a sort this Core did not send
        }
        m_browsers[kind] = *fresh;
        renderBrowser(kind);
        Json out = {{"count", m_models.rows(key, {})->count()}};
        if (offline)
            out["offline"] = true;
        reply(true, out);
    });
}

Json Library::browserPref(const std::string &kind) const
{
    Json p = {{"sort", kDefaultSort.count(kind) ? kDefaultSort.at(kind) : ""}, {"descending", false}};
    if (kind == "composers" || kind == "compositions")
        p["classicalOnly"] = true;   // ARC's requireIsClassical default
    if (kind == "albums")
        p["randomSortSeed"] = 1;
    const Json &saved = jget(jget(m_store.data(), "browserPrefs"), kind);
    if (saved.is_object())
        for (auto it = saved.begin(); it != saved.end(); ++it)
            p[it.key()] = it.value();
    return p;
}

void Library::setBrowserPref(const std::string &kind, const Json &changes)
{
    if (changes.empty())
        return;
    Json &all = m_store["browserPrefs"];
    if (!all.is_object())
        all = Json::object();
    for (auto it = changes.begin(); it != changes.end(); ++it)
        all[kind][it.key()] = it.value();
    m_store.save();
}

void Library::renderBrowser(const std::string &kind)
{
    Browser &b = m_browsers[kind];
    const Json pref = browserPref(kind);
    // Random (albums): the whole collection in a seeded shuffle, the same until it is chosen again (ARC's
    // randomSortSeed). The Core sends no such list; any of its lists holds every album.
    const bool random = b.sort == "random";
    const Json &sorted = jget(b.sorted, random ? (b.sorted.contains("album_title") ? std::string("album_title")
                                                  : b.sorted.empty() ? std::string() : b.sorted.begin().key()) : b.sort);
    Json ids = Json::array();
    for (const char *k : {"primarySort", "fallbackSort"})
        for (const auto &id : jget(sorted, k))
            ids.push_back(id);
    if (random) {
        std::mt19937 rng(uint32_t(jget(pref, "randomSortSeed").is_number() ? jget(pref, "randomSortSeed").get<uint64_t>() : 1));
        std::shuffle(ids.begin(), ids.end(), rng);
    }
    if (b.descending && !random)
        std::reverse(ids.begin(), ids.end());
    // Classical only (composers, compositions): the ids the Core marks classical; without that part, everything.
    const bool classical = (kind == "composers" || kind == "compositions") && jbool(pref, "classicalOnly");
    std::set<std::string> keep;
    const Json &cls = jget(b.extra, "items.is_classical");
    const bool filter = classical && cls.is_object();
    if (filter)
        for (const auto &id : jget(cls, kind == "compositions" ? "compositionIds" : "artistIds"))
            keep.insert(jstr(id));
    Json rows = Json::array();
    b.shown.clear();
    for (const auto &id : ids) {
        const std::string sid = jstr(id);
        if (filter && !keep.count(sid))
            continue;
        b.shown.push_back(sid);
        auto [title, sub] = rowText(kind, sid, jget(b.filter, sid));
        rows.push_back({{"id", sid}, {"title", title}, {"subtitle", sub}});
    }
    auto *m = m_models.rows("browser:" + kind, {"id", "title", "subtitle"});
    m->setRows(rows);
    m->setLoading(false);
    fillBrowserObjects(kind);
    Json sortKeys = Json::array();
    for (auto it = b.sorted.begin(); it != b.sorted.end(); ++it)
        sortKeys.push_back(it.key());
    if (kind == "albums" && !b.sorted.empty() && !jbool(b.extra, "offline"))
        sortKeys.push_back("random");
    Json prop = {{"sort", b.sort}, {"descending", b.descending}, {"sortKeys", sortKeys}, {"count", rows.size()},
                 {"index", random || filter ? Json() : b.descending ? jget(sorted, "descendingIndex") : jget(sorted, "ascendingIndex")},
                 {"extra", b.extra}};
    if (kind == "composers" || kind == "compositions")
        prop["classicalOnly"] = classical;
    if (kind == "albums")
        prop["downloadable"] = jget(jget(b.extra, "items.is_download_supported"), "albumIds").size();
    m_props.set("browser:" + kind, prop);
}

// A browser row's text. The Core's items.filter holds text filter keys, not display text (albums [title,
// artist|native], tracks [album title, album artist|native, track title], performers [name|native]); rows come from
// the objects (/metadata, /tracks) once known, the keys only stand in until then.
std::pair<std::string, std::string> Library::rowText(const std::string &kind, const std::string &id, const Json &keys) const
{
    auto bare = [](std::string t) {
        if (const size_t bar = t.find('|'); bar != std::string::npos)
            t.resize(bar);
        return t;
    };
    const Json o = cachedObject(id);
    if (o.is_object() && !o.empty()) {
        if (kind == "albums")
            return {jstr(o, "title"), jstr(o, "albumArtist")};
        if (kind == "tracks") {
            std::string artists;
            for (const auto &c : jget(o, "credits"))
                if (jstr(c, "type") == "MainPerformer") {
                    const std::string n = jstr(jget(c, "artist"), "name");
                    if (!n.empty() && artists.find(n) == std::string::npos)
                        artists += (artists.empty() ? "" : ", ") + n;
                }
            if (artists.empty())
                artists = jstr(jget(o, "album"), "albumArtist");
            const std::string album = jstr(jget(o, "album"), "title");
            return {jstr(o, "title"), artists + (album.empty() ? "" : (artists.empty() ? "" : " \u00b7 ") + album)};
        }
        if (kind == "compositions") {
            std::string comps;
            for (const auto &c : jget(o, "composers"))
                comps += (comps.empty() ? "" : ", ") + jstr(c, "name");
            return {jstr(o, "title"), comps};
        }
        return {jstr(o, "name"), ""};
    }
    if (kind == "tracks")
        return {jstr(jat(keys, 2)), bare(jstr(jat(keys, 1)))};
    if (kind == "albums" || kind == "compositions")
        return {jstr(jat(keys, 0)), bare(jstr(jat(keys, 1)))};
    return {bare(jstr(jat(keys, 0))), ""};
}

// Fetches the objects of a browser's rows that are not known yet, a batch at a time from the top, and renders the
// rows again as each batch arrives (tracks through /tracks, the rest through /metadata).
void Library::fillBrowserObjects(const std::string &kind)
{
    if (m_session.offline() || m_filling.count(kind))
        return;
    auto it = m_browsers.find(kind);
    if (it == m_browsers.end())
        return;
    std::vector<std::string> missing;
    for (const auto &id : it->second.shown)
        if (cachedObject(id).is_null()) {
            missing.push_back(id);
            if (missing.size() == 200)
                break;
        }
    if (missing.empty())
        return;
    m_filling.insert(kind);
    auto done = [this, kind, missing](bool ok, const Json &) {
        m_filling.erase(kind);
        if (!ok)
            return;
        for (const auto &id : missing)
            if (cachedObject(id).is_null())
                remember(id, Json::object());   // unknown to the Core: not asked again
        renderBrowser(kind);   // the next batch follows from there
    };
    if (kind == "tracks")
        fetchTracks(missing, done);
    else
        fetchObjects(missing, done);
}

std::vector<std::string> Library::browserIds(const std::string &kind) const
{
    auto it = m_browsers.find(kind);
    return it == m_browsers.end() ? std::vector<std::string>() : it->second.shown;
}

void Library::rememberObject(const std::string &id, const Json &obj) { remember(id, obj); }

void Library::remember(const std::string &id, const Json &obj)
{
    if (m_objects.size() > 20000)
        m_objects.clear();   // a crude bound; pages fill it again
    m_objects[id] = obj;
}

Json Library::cachedObject(const std::string &id) const
{
    auto it = m_objects.find(id);
    return it == m_objects.end() ? Json() : it->second;
}

void Library::readPage(const std::string &kind, const Json &args, std::function<void(bool, const Json &)> done)
{
    if (m_session.offline())
        return Loop::instance().invokeLater([done] { done(false, "offline"); }, m_life.guard());
    Json body = args;
    body["profileId"] = m_session.profileId();
    body["browseSettings"] = browseSettings();
    body["localTime"] = localTimeIso();
    auto page = std::make_shared<Json>(Json {{"fragments", Json::object()}, {"objects", Json::object()}});
    CoreConnection::PageHandlers h;
    h.onFragment = [this, page](PageFragment &f) {
        Json v = std::move(f.value);
        m_session.core().expandAll(v);
        if (f.type.starts_with("object."))
            (*page)["objects"][f.id] = std::move(v);
        else
            (*page)["fragments"][f.type] = std::move(v);
    };
    h.onDone = [page, done](bool ok, const std::string &err, long) { done(ok, ok ? *page : Json(err)); };
    m_session.corePage("/pages/" + kind, body, h);
}

void Library::fetchObjects(const std::vector<std::string> &ids, std::function<void(bool, const Json &)> done)
{
    if (ids.empty())
        return done(true, Json::object());
    if (m_session.offline()) {
        // Offline: what is known (downloads put their objects here), null for the rest.
        Json out = Json::object();
        for (const auto &id : ids)
            out[id] = cachedObject(id);
        return Loop::instance().invokeLater([done, out] { done(true, out); }, m_life.guard());
    }
    auto objs = std::make_shared<Json>(Json::object());
    CoreConnection::PageHandlers h;
    h.onFragment = [this, objs](PageFragment &f) {
        if (f.id.empty())
            return;
        Json v = std::move(f.value);
        m_session.core().expandAll(v);
        if (!v.is_null())
            remember(f.id, v);
        (*objs)[f.id] = v.is_null() ? Json() : v;
    };
    h.onDone = [objs, done](bool ok, const std::string &err, long) { ok ? done(true, *objs) : done(false, err); };
    m_session.corePage("/metadata", {{"objectIds", ids}, {"browseSettings", browseSettings()}}, h);
}

void Library::fetchTracks(const std::vector<std::string> &ids, std::function<void(bool, const Json &)> done)
{
    m_session.coreCall("/tracks", {{"trackIds", ids}, {"browseSettings", browseSettings()}}, [this, done](CoreReply &r) {
        if (!r.ok())
            return done(false, r.error.empty() ? "HTTP " + std::to_string(r.status) : r.error);
        Json t = jget(r.value, "tracks");
        m_session.core().expandAll(t);
        for (const auto &x : t)
            if (!jstr(x, "trackId").empty())
                remember(jstr(x, "trackId"), x);
        done(true, t.is_array() ? t : Json::array());
    });
}

} // namespace arc
