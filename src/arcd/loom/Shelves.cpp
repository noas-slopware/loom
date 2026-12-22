#include "Shelves.h"

#include "AlbumPage.h"
#include "Rows.h"

#include "base/Strings.h"

#include <algorithm>
#include <format>

namespace arc::loomapi {

using namespace loom::base;

namespace {
// Where a method's list is: a "view all" list (POST /<service>/<list>/<category>), or a part of the landing page.
struct Source {
    const char *list;
    const char *category;   // "" for a part of the landing page
    const char *part = "";
};

const std::map<std::string, Source> &sources()
{
    static const std::map<std::string, Source> t = {
        {"tidal/GetNewPlaylists", {"playlists", "new"}}, {"tidal/GetRecommendedPlaylists", {"playlists", "staffPicks"}}, {"tidal/GetPopularPlaylists", {"playlists", "popular"}},
        {"tidal/GetEssentialPlaylists", {"playlists", "essentials"}}, {"tidal/GetRecentlyUpdatedPlaylists", {"playlists", "justUpdated"}},
        {"tidal/GetHiResHeadphoneClassicsPlaylists", {"playlists", "hiresHeadphone"}}, {"tidal/GetDailyMixes", {"mixes", "mixesForYou"}}, {"tidal/GetHistoryMixes", {"mixes", "historyMixes"}},
        {"tidal/GetNewAlbums", {"albums", "suggestedNewAlbums"}}, {"tidal/GetRecommendedAlbums", {"albums", "staffPicksAlbums"}}, {"tidal/GetRisingAlbums", {"albums", "risingAlbums"}},
        {"tidal/GetTopAlbums", {"albums", "topAlbums"}}, {"tidal/GetFavoriteAlbums", {"albums", "favoriteAlbums"}}, {"tidal/GetNewTracks", {"tracks", "recommendedNewTracks"}},
        {"tidal/GetRecommendedTracks", {"tracks", "staffPicksTracks"}}, {"tidal/GetRisingTracks", {"tracks", "risingTracks"}}, {"tidal/GetTopTracks", {"tracks", "topTracks"}},
        {"tidal/GetFavoriteTracks", {"tracks", "favoriteTracks"}}, {"tidal/GetFavoriteArtists", {"artists", "", "collection_favorite_artists"}},
        {"tidal/GetGenres", {"genres", "", "explore_genres"}}, {"tidal/GetMoods", {"moods", "", "explore_moods"}},

        {"qobuz/GetNewAlbums", {"albums", "grandSelection"}}, {"qobuz/GetStillTrendingAlbums", {"albums", "stillTrending"}}, {"qobuz/GetPressAwardsAlbums", {"albums", "pressAwards"}},
        {"qobuz/GetTopAlbums", {"albums", "topAlbums"}}, {"qobuz/GetIdealDiscographyAlbums", {"albums", "idealDiscography"}}, {"qobuz/GetQobuzissimesAlbums", {"albums", "qobuzissimes"}},
        {"qobuz/GetFavoriteAlbums", {"albums", "favoriteAlbums"}}, {"qobuz/GetNewPlaylists", {"playlists", "newReleases"}}, {"qobuz/GetFocusPlaylists", {"playlists", "focus"}},
        {"qobuz/GetListeningWithPlaylists", {"playlists", "listeningWith"}}, {"qobuz/GetLabelStoriesPlaylists", {"playlists", "labelStories"}}, {"qobuz/GetMoodPlaylists", {"playlists", "moods"}},
        {"qobuz/GetArtistPlaylists", {"playlists", "qobuzArtists"}}, {"qobuz/GetEventPlaylists", {"playlists", "eventsAndMedia"}}, {"qobuz/GetHiFiAudioPartnerPlaylists", {"playlists", "hifiPartners"}},
        {"qobuz/GetMyPlaylists", {"playlists", "myPlaylists"}}, {"qobuz/GetFavoriteArtists", {"artists", "favoriteArtists"}}, {"qobuz/GetFavoriteTracks", {"tracks", "favoriteTracks"}},
        {"qobuz/GetGenres", {"genres", "", "genres"}},

        {"kkbox/GetFavoriteTracks", {"tracks", "favoriteTracks"}}, {"kkbox/GetFavoriteAlbums", {"albums", "favoriteAlbums"}}, {"kkbox/GetCollectedPlaylists", {"playlists", "favoritePlaylists"}},
        {"kkbox/GetNewHitsPlaylists", {"playlists", "newHits"}}, {"kkbox/GetFeaturedPlaylists", {"playlists", "featured"}}, {"kkbox/GetSessionPlaylists", {"playlists", "sessions"}},
        {"kkbox/GetRecommendedSeeds", {"playlists", "becauseYouListened"}}, {"kkbox/GetGenres", {"playlists", "genre"}}, {"kkbox/GetMoods", {"playlists", "mood"}},
        {"kkbox/GetRadioCategories", {"playlists", "dailyPicks"}},

        {"nugs/GetFavoriteArtists", {"artists", "", "followed_artists"}}, {"nugs/GetRecommendedArtists", {"artists", "", "artists_you_might_like"}}, {"nugs/GetFeaturedArtists", {"artists", "", "featured_artists"}},
        {"nugs/GetAllArtists", {"artists", "", "browse_artists"}}, {"nugs/GetRecentReleases", {"shows", "", "recently_added_shows"}}, {"nugs/GetPopularReleases", {"shows", "", "most_popular_releases"}},
        {"nugs/GetRecommendedReleases", {"shows", "", "recommended_shows"}}, {"nugs/GetFavoriteReleases", {"shows", "", "my_shows"}}, {"nugs/GetAllPerformanceYears", {"decades", "", "browse_years"}}};
    return t;
}
} // namespace

Shelves::Shelves(LoomApi &api, Library &library, Markers &markers) : m_api(api), m_library(library), m_markers(markers)
{
    api.on("shelf", [this](const Json &a, Reply reply) { load(a, std::move(reply)); });
    api.follow({"connection", "profileId", "offline"}, [this] { loadServices(); });
    api.follow({"page:home"}, [this] { homePlaylists(); });
}

void Shelves::loadServices()
{
    const bool up = jstr(m_api.arc("connection"), "state") == "connected" && !jbool(m_api.arc("offline"), "active");
    const std::string who = up ? jstr(m_api.arc("profileId")) : std::string();
    if (who == m_servicesFor)
        return;
    m_servicesFor = who;
    if (who.empty())
        return;
    m_library.readPage("searchlanding", Json::object(), [this, g = m_life.guard(), who](bool ok, const Json &page) {
        if (!g || who != m_servicesFor)
            return;
        if (!ok) {
            m_servicesFor.clear();   // asked again with the next connection
            return;
        }
        const std::vector<std::string> on = jstringList(jget(jget(jget(page, "fragments"), "page.searchlanding.services"), "services"));
        Json services = Json::array();
        for (const auto &[id, name] : {std::pair("tidal", "TIDAL"), std::pair("qobuz", "Qobuz"), std::pair("kkbox", "KKBOX"), std::pair("nugs", "nugs")})
            if (std::find(on.begin(), on.end(), id) != on.end())
                services.push_back({{"id", id}, {"name", name}});
        m_api.controller().setServices(services);
    });
}

void Shelves::page(const std::string &name, const Json &args, Done done)
{
    std::vector<Done> &waiting = m_pages[name + args.dump()];
    waiting.push_back(std::move(done));
    if (waiting.size() > 1)
        return;
    m_library.readPage("landing-page/" + name, args, [this, g = m_life.guard(), id = name + args.dump()](bool ok, const Json &r) {
        if (!g)
            return;
        const std::vector<Done> all = std::exchange(m_pages[id], {});
        for (const Done &d : all)
            d(ok, r);
    });
}

void Shelves::load(const Json &a, Reply reply)
{
    const std::string service = jstr(a, "service"), method = jstr(a, "method"), key = jstr(a, "key"), kind = jstr(a, "kind");
    if (key.empty())
        return reply(false, "no shelf");
    reply(true, Json::object());
    if (jbool(a, "more"))
        return;   // the Core sends a list whole: its first hundred
    if (service == "qobuz" && method == "GetAllEditorPickPlaylists") {
        m_homeShelf = key;
        return homePlaylists();
    }
    const uint64_t asked = m_asked[key] = ++m_seq;
    const auto current = [this, g = m_life.guard(), key, asked] { return g && m_asked[key] == asked; };
    loom::daemon2::RowModel *model = m_api.controller().shelfModel(key);
    model->setLoading(true);

    const bool genre = service == "tidal" && kind == "genre", mood = service == "tidal" && kind == "mood";
    const auto at = sources().find(service + "/" + method);
    if (mood || (!genre && at != sources().end() && !*at->second.category)) {
        const Source from = mood ? Source {"playlists", "", "mood.playlists"} : at->second;
        const Json args = mood ? Json {{"moodPath", jget(a, "path")}, {"moodName", jget(a, "name")}} : Json::object();
        return page(mood ? "tidal/mood" : service, args, [this, current, key, a, from, service](bool ok, const Json &r) {
            if (!current())
                return;
            // A part is null when the service has nothing for it or doesn't answer; only a page that fails is an error.
            if (!ok)
                return fail(key, a, "NetworkError");
            const Json &part = jget(jget(r, "fragments"), "page." + service + "landing." + from.part);
            fill(key, from.list, jstr(a, "parent").empty() ? jget(part, from.list) : Json::array(), jget(r, "objects"));
        });
    }
    if (service == "nugs" && (method == "GetSongReleases" || method == "GetReleasesByVenues" || method == "GetArtistsByYear")) {
        const std::string venue = !jget(a, "venues").empty() ? jat(jget(a, "venues"), 0).is_number() ? std::to_string(jat(jget(a, "venues"), 0).get<int>()) : jstr(jat(jget(a, "venues"), 0)) : std::to_string(jint(a, "venue"));
        const bool year = method == "GetArtistsByYear", song = method == "GetSongReleases";
        const Json args = year ? Json {{"year", jint(a, "year")}} : song ? Json {{"song", jstr(a, "song")}} : Json {{"venue", int(parseInt64(venue).value_or(0))}};
        return m_api.native("nugsList", args, [this, current, key, a, list = std::string(year ? "artists" : "shows")](bool ok, const Json &r) {
            if (!current())
                return;
            if (!ok)
                return fail(key, a, "NetworkError");
            fill(key, list, jget(r, list), jget(r, "objects"));
        });
    }
    if (!genre && at == sources().end())
        return Loop::instance().invokeLater([this, current, key, a] {
            if (current())
                fail(key, a, "NotSupported");
        }, m_life.guard());
    const std::string list = genre ? toLowerAscii(method.substr(std::string("GetGenre").size())) : at->second.list;
    Json args = {{"service", service}, {"list", list}};
    if (genre)
        args["genrePath"] = jget(a, "path");
    else
        args["category"] = at->second.category;
    if (const std::vector<std::string> ids = split(jstr(a, "path"), ',', true); service == "qobuz" && !ids.empty())
        args["filterGenreIds"] = ids;
    m_api.native("tidalList", args, [this, current, key, a, list](bool ok, const Json &r) {
        if (!current())
            return;
        if (!ok)
            return fail(key, a, "NetworkError");
        fill(key, list, jget(r, list), jget(r, "objects"));
    });
}

void Shelves::fail(const std::string &key, const Json &a, const std::string &status)
{
    loom::daemon2::RowModel *model = m_api.controller().shelfModel(key);
    model->setLoading(false);
    model->setTotal(model->count());
    const bool artists = jstr(a, "method") == "GetFavoriteArtists";
    m_api.setModelStatus("shelf:" + key, status, artists && jstr(a, "service") == "tidal" ? "Failed to load aritists" : artists && jstr(a, "service") == "qobuz" ? "Failed to load artists" : "Error loading content");
}

void Shelves::fill(const std::string &key, const std::string &member, const Json &items, const Json &objects)
{
    Json rows = Json::array();
    for (const Json &i : items) {
        if (member == "playlists") {
            m_api.keepPlaylist(i);
            const int tracks = jint(i, "itemCount");
            rows.push_back({{"kind", "playlist"}, {"key", jget(i, "playlistId")}, {"oid", jget(i, "playlistId")}, {"title", trimmed(jstr(i, "name"))}, {"artist", tracks ? std::format("{} tracks", tracks) : std::string()},
                            {"subtitle", ""}, {"image", imageKey(jat(jget(i, "imageUris"), 0))}, {"tidal", jstr(i, "type") == "tidal"}});
        } else if (member == "mixes") {
            Json row = mixRow(i);
            row["title"] = jstr(jget(i, "artistMixDescription"), "artistName");   // TIDAL's own name: "My Mix 1"
            const std::vector<std::string> names = jstringList(jget(jget(i, "artistMixDescription"), "touchstones"));
            row["subtitle"] = join(std::vector<std::string>(names.begin(), names.begin() + std::min<size_t>(3, names.size())), ", ") + (names.size() > 3 ? ", and more" : "");
            row["artist"] = "";
            row["tidal"] = true;
            rows.push_back(std::move(row));
        } else if (member == "genres" || member == "moods") {
            const std::string name = jstr(i, "name"), path = textOr(i, "path", jget(i, "id").is_number() ? std::to_string(jint(i, "id")) : jstr(i, "id"));
            if (!name.empty())
                rows.push_back({{"kind", member == "moods" ? "mood" : "genre"}, {"key", path.empty() ? name : path}, {"title", name}, {"name", name}, {"path", path}, {"image", imageKey(jget(i, "image"))}});
        } else if (member == "decades") {
            rows.push_back({{"kind", "decade"}, {"key", jget(i, "decadeText")}, {"title", jget(i, "decadeText")}, {"years", jget(i, "years")}});
        } else {
            Json one = rowsOf(Json::array({i}), objects, m_markers, m_api.state().props.get("prefs"));
            // nugs' "all artists" come with the pictures of the first twenty only.
            Json row = !one.empty() ? one[0] : member == "artists" && !jstr(i, "artistName").empty()
                ? Json {{"key", jget(i, "artistId")}, {"oid", jget(i, "artistId")}, {"kind", "artist"}, {"name", jget(i, "artistName")}, {"title", jget(i, "artistName")}, {"image", ""}} : Json();
            if (row.is_null())
                continue;
            row["tidal"] = jstr(row, "source") == "tidal";
            if (member == "tracks") {   // a shelf's track cells
                const Json t = row;
                row["artist"] = jget(t, "subtitle");
                row["album"] = jget(t, "detail");
                row["length"] = jget(t, "trailing");
            } else if (i.contains("numShows")) {
                const int shows = jint(i, "numShows");
                row["shows"] = shows;
                row["albums"] = jint(i, "numAlbums");
                row["showsText"] = shows == 1 ? std::string("1 show") : std::format("{} shows", shows);
            }
            rows.push_back(std::move(row));
        }
    }
    loom::daemon2::RowModel *model = m_api.controller().shelfModel(key);
    model->setLoading(false);
    model->setRows(rows);
    model->setTotal(int(rows.size()));
    m_api.setModelStatus("shelf:" + key, {});
}

// "Qobuz Playlists" on Home comes with the Core's Home page.
void Shelves::homePlaylists()
{
    if (m_homeShelf.empty())
        return;
    const Json &page = m_api.arc("page:home"), &frags = jget(page, "fragments");
    if (frags.contains("page.home.qobuz_playlists") || jbool(page, "complete"))
        fill(m_homeShelf, "playlists", jget(jget(frags, "page.home.qobuz_playlists"), "playlists"), Json::object());
    else
        m_api.controller().shelfModel(m_homeShelf)->setLoading(true);
}

} // namespace arc::loomapi
