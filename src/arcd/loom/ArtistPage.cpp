#include "ArtistPage.h"

#include "AlbumPage.h"
#include "Rows.h"

#include "base/IniSettings.h"
#include "base/Locale.h"
#include "base/Unicode.h"
#include "base/Strings.h"
#include "base/System.h"

#include <algorithm>
#include <array>
#include <format>
#include <map>
#include <set>

namespace arc::loomapi {

using namespace loom::base;

namespace {
constexpr size_t kWorks = 40, kRecordings = 24, kShows = 30;   // what a tab shows first, and more of at a time

std::string pascal(std::string s)
{
    if (!s.empty() && s[0] >= 'a' && s[0] <= 'z')
        s[0] = char(s[0] - 32);
    return s;
}

// Roon's headings of a discography's groups (the overview's own list has shorter ones).
std::string groupTitle(const std::string &type, bool overview)
{
    static const std::map<std::string, std::string> t = {
        {"MainAlbums", "Main albums"}, {"OtherAlbums", "Singles and EPs"}, {"ComposerAlbums", "Composed by"}, {"ProductionAlbums", "Production"},
        {"AppearanceAlbums", "Appearances"}, {"Compilations", "Compilations"}, {"DeemphasizedMainAlbums", "More from"}, {"Bootlegs", "Bootlegs"}};
    if (overview && type == "OtherAlbums")
        return "Singles & EPs";
    const auto at = t.find(type);
    return at == t.end() ? type : at->second;
}

// AlbumsGroupTitle: "With Cream" and "More from The Beatles" (withCollaborator, moreFromArtist).
std::string pageTitle(const std::string &type, const std::string &with, const std::string &artist)
{
    if (type == "WithCollaboratorAlbums" && !with.empty())
        return "With " + with;
    if (type == "DeemphasizedMainAlbums" && !artist.empty())
        return "More from " + artist;
    return groupTitle(type, false);
}

std::string viewAllTitle(const std::string &type, const std::string &with)
{
    if (type == "MainAlbums")
        return "All Main albums";
    if (type == "OtherAlbums")
        return "All singles and EPs";
    if (type == "ProductionAlbums")
        return "All production";
    return with.empty() ? "All appearances" : "All with " + with;
}

int ageAt(const std::string &born, const std::string &day)
{
    const auto part = [](const std::string &s, size_t at, size_t n) { return s.size() >= at + n ? parseInt32(s.substr(at, n)).value_or(0) : 0; };
    const int by = part(born, 0, 4), y = part(day, 0, 4), bm = part(born, 4, 2), m = part(day, 4, 2), bd = part(born, 6, 2), d = part(day, 6, 2);
    if (!by || y < by)
        return -1;
    return y - by - (bm && m && (m < bm || (m == bm && d && bd && d < bd)) ? 1 : 0);
}

} // namespace

ArtistPage::ArtistPage(LoomApi &api, Library &library, Markers &markers)
    : m_api(api), m_markers(markers), m_discography(api, library, markers, "album", 0), m_recordings(api, library, markers, "track", kRecordings),
      m_works(api, library, markers, "composition", kWorks), m_shows(api, library, markers, "album", kShows)
{
    api.on("openArtist", [this](const Json &a, Reply reply) { open(textOr(a, "key", jstr(a, "oid")), std::move(reply)); });
    // The view is kept with the page; picking a sort sets its direction, as in Roon: Popularity descending, the others ascending.
    const auto view = [this](BrowseTab &tab, const Json &v, void (ArtistPage::*load)()) {
        if (tab.setView(v))
            (this->*load)();
    };
    api.on("artistDiscographyView", [this, view](const Json &a, Reply reply) {
        view(m_discography, jget(a, "view"), &ArtistPage::loadDiscography);
        reply(true, Json::object());
    });
    api.on("artistRecordingsView", [this, view](const Json &a, Reply reply) {
        view(m_recordings, jget(a, "view"), &ArtistPage::loadRecordings);
        reply(true, Json::object());
    });
    api.on("artistWorksView", [this, view](const Json &a, Reply reply) {
        view(m_works, a, &ArtistPage::loadWorks);
        reply(true, Json::object());
    });
    api.on("artistDiscographyMore", [](const Json &, Reply reply) { reply(true, Json::object()); });   // every album is on the page already
    api.on("artistRecordingsMore", [this](const Json &, Reply reply) {
        m_recordings.more();
        reply(true, Json::object());
    });
    api.on("artistWorksMore", [this](const Json &, Reply reply) {
        m_works.more();
        reply(true, Json::object());
    });
    api.on("artistShowsMore", [this](const Json &, Reply reply) {
        m_shows.more();
        reply(true, Json::object());
    });
    // "Albums in my library": the order is kept, as Roon's client setting.
    api.on("artistLibrarySort", [this](const Json &a, Reply reply) {
        const std::string sort = jstr(a, "sort");
        if (sort != "Popularity" && sort != "ReleaseDate" && sort != "Title")
            return reply(false, "unknown sort " + sort);
        {
            IniSettings st(m_api.state().settingsFile());
            st.setValue("artist/librarySort", sort);
            st.setValue("artist/librarySortFlip", std::string(!jhas(a, "ascending") ? "" : jbool(a, "ascending") ? "Ascending" : "Descending"));
        }
        publishLibrarySort();
        render();
        reply(true, Json::object());
    });
    publishLibrarySort();
    for (BrowseTab *t : {&m_discography, &m_recordings, &m_works, &m_shows})
        t->changed.connect(m_life, [this] { render(); });
    api.follow({"page:artist"}, [this] { render(); });
    markers.changed.connect(m_life, [this] { render(); });
}

void ArtistPage::open(const std::string &id, Reply reply)
{
    if (id.empty())
        return reply(false, "no artist");
    m_id = id;
    for (BrowseTab *t : {&m_discography, &m_recordings, &m_works, &m_shows})
        t->clear();
    m_api.native("openPage", {{"page", "artist"}, {"artistId", id}}, [reply](bool ok, const Json &r) { reply(ok, ok ? Json::object() : r); });
    loadDiscography();
    loadWorks();
}

void ArtistPage::loadDiscography()
{
    const std::string sort = textOr(m_discography.view(), "sort", "Popularity");
    m_discography.load("artist/albums", {{"artistId", m_id}, {"ordering", sort == "Popularity" ? "popularity" : sort == "Title" ? "title" : "originalReleaseDate"},
                                            {"ascending", jboolOr(m_discography.view(), "ascending", sort != "Popularity")}, {"discographyVersion", 2}});
}

void ArtistPage::loadRecordings()
{
    const std::string sort = textOr(m_recordings.view(), "sort", "Popularity");
    m_recordings.load("artist/recordings",
           {{"artistId", m_id}, {"ordering", sort == "Popularity" ? "popularity" : sort == "Title" ? "title" : sort == "Date" ? "date" : "originalReleaseDate"},
            {"ascending", jboolOr(m_recordings.view(), "ascending", sort != "Popularity")},
            {"requireIsComplete", jboolOr(m_recordings.view(), "complete", jbool(m_api.state().props.get("prefs"), "onlyCompletePerformances"))}});
}

void ArtistPage::loadWorks()
{
    const std::string sort = textOr(m_works.view(), "ordering", "Popularity");
    m_works.load("artist/compositions", {{"artistId", m_id}, {"ordering", sort == "Title" ? "title" : sort == "Popularity" ? "popularity" : sort == "CatalogNumber" ? "catalogNumber" : "compositionDate"},
                                            {"ascending", jboolOr(m_works.view(), "ascending", sort != "Popularity")}});
}

void ArtistPage::render()
{
    const Json &page = m_api.arc("page:artist");
    if (m_id.empty() || jstr(jget(page, "request"), "artistId") != m_id || jbool(page, "cancelled"))
        return;
    // The Shows tab: only for an artist nugs has (the Core sends these two parts while nugs is signed in).
    const Json &frags = jget(page, "fragments");
    if (!m_shows.loading() && !m_shows.loaded() && m_shows.error().empty()
        && (!jget(jget(frags, "page.artist.latest_live_shows"), "shows").empty() || !jget(jget(frags, "page.artist.popular_live_shows"), "shows").empty()))
        return m_shows.load("artist/shows", {{"artistId", m_id}});   // renders again
    Json a = overview(page, m_id);
    addStatus(a, "artist", page);
    addDiscography(a);
    addRecordings(a);
    addWorks(a);
    addShows(a, page);
    m_api.controller().setArtist(a);
}

Json ArtistPage::overview(const Json &page, const std::string &id) const
{
    const Json &frags = jget(page, "fragments"), &objects = jget(page, "objects"), &prefs = m_api.state().props.get("prefs");
    const Json &o = jget(objects, id), &info = jget(frags, "page.artist.info");
    if (!o.is_object())
        return {{"key", id}, {"oid", id}};
    const auto rows = [&](const Json &list) { return rowsOf(list, objects, m_markers, prefs); };
    const auto in = [&](const char *type, const char *list) { return rows(jget(jget(frags, type), list)); };

    const std::string name = jstr(o, "name"), native = jstr(o, "nativeName"), avatar = imageKey(jget(o, "avatarUri")), photo = imageKey(jget(o, "photoUri"));
    Json a = {{"key", id}, {"oid", id}, {"name", name}, {"nativeName", native == name ? std::string() : native}, {"image", photo.empty() ? avatar : photo},
              {"banner", photo}, {"avatar", avatar}, {"country", ""}, {"composerTags", Json::array()}, {"essentialsHidden", false}};
    m_markers.mark(a, "artist", id);

    const std::string born = jstr(info, "birthDate"), died = jstr(info, "deathDate"), type = toLowerAscii(jstr(info, "type"));
    const Json members = in("page.artist.key_members_of", "artists");
    const bool group = type == "group" || !members.empty();
    const Date now = Date::currentDate();
    const int age = group ? -1 : ageAt(born, died.empty() ? std::format("{:04}{:02}{:02}", now.year, now.month, now.day) : died);
    const std::string aged = age >= 0 ? std::format(" (aged {})", age) : std::string();
    a["born"] = dateWords(born);
    a["from"] = jstr(info, "birthPlace");
    a["died"] = died.empty() ? std::string() : dateWords(died) + aged;
    a["diedPlace"] = jstr(info, "deathPlace");
    a["age"] = age;
    a["agedText"] = aged;
    a["isGroup"] = group;
    a["roonPerformerId"] = jstr(info, "roonArtistId");
    a["genres"] = Json::array();
    for (const Json &g : jget(info, "genres"))
        if (std::find(a["genres"].begin(), a["genres"].end(), g) == a["genres"].end())
            a["genres"].push_back(g);
    a["tags"] = Json::array();
    for (const Json &t : jget(info, "tags"))
        a["tags"].push_back({{"key", jget(t, "tagId")}, {"oid", jget(t, "tagId")}, {"name", jget(t, "name")}});
    const Json works = rows(jget(jget(frags, "page.artist.library_compositions"), "items"));
    const bool classicalOnly = jbool(info, "isClassicalComposerOnly");
    a["isComposer"] = jbool(info, "isClassical") || classicalOnly;
    a["classicalPerformer"] = jbool(info, "isClassical") && !classicalOnly;
    a["classicalComposerOnly"] = classicalOnly;
    a["discographyViews"] = classicalOnly ? Json::array({"albums"}) : Json::array({"albums", "recordings"});

    std::vector<std::string> aka;
    for (const Json &p : in("page.artist.also_known_as", "artists"))
        aka.push_back(jstr(p, "name"));
    a["aka"] = join(aka, ", ");
    a["links"] = Json::array();
    for (const Json &r : jget(jget(frags, "page.artist.around_the_web"), "refs"))
        if (jstr(r, "url").starts_with("http"))
            a["links"].push_back(r["url"]);
    a["bioSources"] = editorialTexts(frags, "page.artist.biography", m_api.controller().editorialList());
    a["bio"] = a["bioSources"].empty() ? Json::object() : a["bioSources"][0];

    // The people around an artist, by the Core's relationship types and under Roon's headings.
    std::map<std::string, Json> related;
    for (const Json &r : jget(jget(frags, "page.artist.relationships"), "relationships"))
        related[jstr(r, "type")].push_back({{"artistId", jget(r, "artistId")}});
    related["Members"] = jget(jget(frags, "page.artist.key_members_of"), "artists");
    if (!related.contains("MemberOf"))
        related["MemberOf"] = jget(jget(frags, "page.artist.member_of"), "artists");
    using Headings = std::vector<std::array<std::string, 3>>;   // the Core's type, loomd's field, the heading
    const auto sections = [&](const Headings &headings) {
        Json out = Json::array();
        for (const auto &[key, field, heading] : headings)
            if (const auto at = related.find(key); at != related.end())
                if (const Json people = rows(at->second); !people.empty())
                    out.push_back({{"field", field}, {"heading", heading}, {"people", people}});
        return out;
    };
    a["relatives"] = sections({{"MarriedTo", "MarriedTo", "Married to"}, {"GrandchildOf", "GrandchildOf", "Grandchild of"}, {"GrandparentOf", "GrandparentOf", "Grandparent of"},
                               {"ParentOf", "ParentOf", "Parent of"}, {"ChildOf", "ChildOf", "Child of"}, {"SiblingOf", "SiblingOf", "Sibling of"},
                               {"RelativeOf", "RelativeOf", "Relative of"}, {"StudiedWith", "StudiedWith", "Studied with"}, {"MemberOf", "MemberOf", "Member of"},
                               {"Members", "Members", "Members of " + name}});
    a["related"] = sections({{"Followed", "Followed", "Influences"}, {"Influenced", "Influenced", "Followers"}, {"CollaboratorWith", "CollaboratorWith", "Collaborated with " + name},
                             {"IsAssociatedWith", "IsAssociatedWith", "Associated with " + name}, {"StudiedWith", "StudiedWith", "Studied with " + name},
                             {"Conducted", "Conducted", name + " conducted"}, {"Founder", "Founders", name + " founders"}});
    a["memberOf"] = rows(related["MemberOf"]);
    a["members"] = members;

    a["libraryGroups"] = Json::array();
    for (const Json &g : jget(jget(frags, "page.artist.library_albums"), "groups")) {
        const std::string t = pascal(jstr(g, "type"));
        if (const Json albums = rows(inLibrarySort(jget(g, "items"))); !albums.empty())
            a["libraryGroups"].push_back({{"type", t}, {"title", groupTitle(t, true)}, {"albums", albums}});
    }
    a["popularTracks"] = in("page.artist.popular_tracks", "tracks");
    a["libraryTracks"] = in("page.artist.popular_tracks_in_library", "tracks");
    const Json &recommended = jget(frags, "page.artist.recommended_albums");
    a["recommended"] = rows(jget(recommended, "recommendedAlbumIds"));
    a["latest"] = rows(jget(recommended, "latestAlbumIds"));
    a["appearsOn"] = rows(jget(recommended, "appearsOnAlbumIds"));
    a["newReleases"] = in("page.artist.new_releases_for_fans_of", "albums");
    a["similar"] = in("page.artist.similar_artists", "artists");
    a["similarComposers"] = in("page.artist.similar_composers", "artists");
    a["topConductors"] = in("page.artist.top_conductors_of", "artists");
    a["topPerformers"] = in("page.artist.top_performers", "artists");
    a["libraryWorks"] = works;
    a["worksByForm"] = Json::array();
    for (const Json &f : jget(jget(frags, "page.artist.notable_compositions"), "forms"))
        if (const Json of = rows(jget(f, "compositions")); !of.empty())
            a["worksByForm"].push_back({{"form", jget(f, "form")}, {"works", of}});

    if (const Json &h = jget(frags, "page.artist.in_their_prime"); h.is_object())
        if (const Json albums = rows(jget(h, "albums")); !albums.empty()) {
            const int from = jint(h, "startYear"), to = jint(h, "endYear");
            a["heyday"] = {{"title", "In their prime"}, {"startYear", from}, {"endYear", to}, {"subtitle", from > 0 ? std::format("{} - {}", from, to) : std::string()}, {"albums", albums}};
        }
    if (const Json &b = jget(frags, "page.artist.artists_born_in"); b.is_object())
        if (const Json people = rows(jget(b, "artists")); !people.empty()) {
            const bool groups = jbool(b, "isGroupsOnly");
            a["alsoFrom"] = {{"location", jget(b, "location")}, {"groupsOnly", groups}, {"title", (groups ? "Groups formed in " : "Artists born in ") + jstr(b, "location")}, {"people", people}};
        }
    if (const Json &c = jget(frags, "page.artist.collaborators"); c.is_object())
        a["featuredCollaboration"] = {{"people", rows(jget(c, "artists"))}, {"tracks", rows(jget(c, "tracks"))}};
    if (const Json &c = jget(frags, "page.artist.performing_the_music_of"); c.is_object())
        if (const Json who = rows(Json::array({jget(c, "artist")})); !who.empty())
            a["coveredPerformer"] = {{"title", "Performing the music of " + jstr(who[0], "name")}, {"performer", who[0]}, {"tracks", rows(jget(c, "tracks"))}};
    return a;
}

void ArtistPage::publishLibrarySort()
{
    const IniSettings st(m_api.state().settingsFile());
    std::string sort = st.stringValue("artist/librarySort");
    if (sort != "ReleaseDate" && sort != "Title")
        sort = "Popularity";
    const std::string flip = st.stringValue("artist/librarySortFlip");
    m_api.state().props.set("artistLibrarySort", {{"sort", sort}, {"ascending", flip.empty() ? sort != "Popularity" : flip == "Ascending"}});
}

// The page's own keys (AlbumBrowserPage.cs): "5816\nartist\ttitle", the first line being what is sorted by: the popularity
// times 10000, the date or the title. The page comes most popular first, so equal ones keep that order there.
std::vector<Json> ArtistPage::inLibrarySort(const Json &items) const
{
    const Json &by = m_api.state().props.get("artistLibrarySort");
    const std::string sort = jstr(by, "sort"), field = sort == "Title" ? "albumTitle" : sort == "ReleaseDate" ? "date" : "popularity";
    const bool ascending = jbool(by, "ascending");
    struct Keyed {
        Json item;
        double number;
        std::string first, rest;
    };
    std::vector<Keyed> keyed;
    for (const Json &i : items) {
        const std::string key = toLowerUnicode(jstr(jget(i, "sortKeys"), field));
        const size_t cut = std::min(key.find('\n'), key.size());
        keyed.push_back({i, sort == "Title" ? 0 : double(parseInt64(key.substr(0, cut)).value_or(0)), sort == "Title" ? key.substr(0, cut) : std::string(), key.substr(cut)});
    }
    std::stable_sort(keyed.begin(), keyed.end(), [ascending, popular = sort == "Popularity"](const Keyed &x, const Keyed &y) {
        if (x.number != y.number)
            return (x.number < y.number) == ascending;
        if (x.first != y.first)
            return (x.first < y.first) == ascending;
        return !popular && x.rest < y.rest;
    });
    std::vector<Json> out;
    for (Keyed &k : keyed)
        out.push_back(std::move(k.item));
    return out;
}

// nugs: the strip "Shows" (Latest, Popular) and the tab, a run of rows with the Core's years as its headers.
void ArtistPage::addShows(Json &a, const Json &page) const
{
    const Json &prefs = m_api.state().props.get("prefs");
    const auto card = [&](Json row, const Json &o) {
        const std::string date = textOr(jget(o, "showData"), "performanceDate", jstr(o, "releaseDate"));
        row["year"] = yearOf(date) ? std::to_string(yearOf(date)) : std::string();
        row["showDate"] = dateWords(date);
        row["isShow"] = true;
        return row;
    };
    const auto strip = [&](const char *part) {
        Json out = Json::array();
        for (const Json &row : rowsOf(jget(jget(jget(page, "fragments"), part), "shows"), jget(page, "objects"), m_markers, prefs))
            out.push_back(card(row, jget(jget(page, "objects"), jstr(row, "key"))));
        return out;
    };
    const Json latest = strip("page.artist.latest_live_shows"), popular = strip("page.artist.popular_live_shows");
    if (latest.empty() && popular.empty())
        return;
    a["nugsRecent"] = {{"title", "Shows"}, {"tabs", {"Latest", "Popular"}}, {"latest", latest}, {"popular", popular}};

    Json rows = Json::array(), sections = Json::array();
    size_t total = 0;
    for (const Json &g : m_shows.shown()) {
        const int year = jint(g, "year"), before = int(rows.size());
        for (const Json &i : jget(g, "items")) {
            const std::string id = BrowseTab::idOf(i);
            if (total++ >= m_shows.limit())
                continue;
            const Json o = m_shows.object(id);
            if (!o.is_object())
                continue;
            Json row = card(albumRow(o, prefs), o);
            m_markers.mark(row, "album", id);
            if (year > 0)
                row["year"] = std::to_string(year);
            rows.push_back(std::move(row));
        }
        if (const int n = int(rows.size()) - before; n > 0 && year > 0)
            sections.push_back({{"label", std::to_string(year)}, {"count", n}});
    }
    a["shows"] = {{"loading", m_shows.loading()}, {"loadingText", "Loading shows..."}, {"empty", "No nugs releases found"}, {"rows", rows}, {"sections", sections},
                  {"total", total}, {"more", total > m_shows.limit()}, {"status", !m_shows.error().empty() ? "NetworkError" : m_shows.loaded() ? "Loaded" : "InProgress"}};
}

void ArtistPage::addDiscography(Json &a) const
{
    const BrowseTab &tab = m_discography;
    const Json &prefs = m_api.state().props.get("prefs");
    Json groups = Json::array();
    int total = 0;
    for (const Json &g : tab.shown()) {
        const std::string type = pascal(jstr(g, "type")), with = jstr(g, "collaboratorName");
        Json albums = Json::array();
        for (const Json &i : jget(g, "items")) {
            const std::string id = BrowseTab::idOf(i);
            const Json o = tab.object(id);
            if (!o.is_object())
                continue;
            Json row = albumRow(o, prefs);
            m_markers.mark(row, "album", id);
            row["inLibrary"] = jbool(i, "isInLibrary");
            const Json &original = jget(o, "originalReleaseDate"), &release = jget(o, "releaseDate");
            const int year = yearOf(original) ? yearOf(original) : yearOf(release);
            row["year"] = year ? std::to_string(year) : std::string();
            row["releaseDate"] = dateWords(yearOf(release) ? release : original);
            row["originalReleaseDate"] = dateWords(original);
            row["version"] = jstr(o, "version");
            row["mediaCount"] = jint(o, "mediaCount");
            row["isLive"] = jbool(o, "isLive");
            row["isBootleg"] = jbool(o, "isBootleg");
            row["isCompilation"] = jbool(o, "isCompilation");
            row["showType"] = type == "DeemphasizedMainAlbums";
            albums.push_back(std::move(row));
        }
        if (albums.empty())
            continue;
        total += int(albums.size());
        groups.push_back({{"type", type}, {"title", pageTitle(type, with, jstr(a, "name"))}, {"viewAllTitle", viewAllTitle(type, with)},
                          {"collaborator", with}, {"albums", albums}});
    }
    const bool failed = !tab.error().empty();
    a["discography"] = groups;
    a["discographyCount"] = total;
    a["discographyLoading"] = tab.loading();
    a["discographyStatus"] = failed ? "NetworkError" : tab.loaded() ? "Loaded" : "InProgress";
    a["discographyStatusText"] = failed ? "Discography unavailable" : "";
    a["discographyStatusDetail"] = failed ? "Make sure your storage device is connected or check your internet connection and streaming services settings." : "";
    if (!tab.view().empty())
        a["discographyView"] = tab.view();
}

void ArtistPage::addRecordings(Json &a) const
{
    const BrowseTab &tab = m_recordings;
    if (!tab.loading() && !tab.loaded() && tab.error().empty())
        return;   // the tab wasn't opened
    const std::vector<Json> groups = tab.shown();
    const std::string sort = textOr(tab.view(), "sort", "Popularity");
    Json rows = Json::array();
    for (size_t i = 0; i < std::min(groups.size(), tab.limit()); ++i) {
        Json row = tab.recordingRow(groups[i], sort);
        if (row.empty())
            break;   // still loading: Roon's order, up to the first missing one
        row["index"] = i;
        rows.push_back(std::move(row));
    }
    const bool failed = !tab.error().empty();
    a["recordings"] = rows;
    a["recordingsTotal"] = tab.loaded() || failed ? Json(groups.size()) : Json(-1);
    a["recordingsMore"] = groups.size() > tab.limit();
    a["recordingsLoading"] = tab.loading();
    a["recordingsStatus"] = failed ? "NetworkError" : tab.loaded() ? "Loaded" : "InProgress";
    a["recordingsStatusText"] = failed ? "Recordings unavailable" : "";
    a["recordingsView"] = tab.view();
}

void ArtistPage::addWorks(Json &a) const
{
    const BrowseTab &tab = m_works;
    Json rows = Json::array();
    size_t total = 0;
    bool complete = true;
    for (const Json &g : tab.shown())
        for (const Json &i : jget(g, "items")) {
            if (total++ >= tab.limit() || !complete)
                continue;
            const std::string id = BrowseTab::idOf(i);
            const Json o = tab.object(id);
            complete = o.is_object() || tab.asked(id);
            if (!o.is_object())
                continue;
            Json row = workRow(o);
            m_markers.mark(row, "composition", id);
            rows.push_back(std::move(row));
        }
    a["works"] = rows;
    a["worksTotal"] = total;
    a["worksMore"] = total > tab.limit();
    a["worksLoading"] = tab.loading();
    a["hasWorks"] = std::any_of(tab.groups().begin(), tab.groups().end(), [](const Json &g) { return !jget(g, "items").empty(); });
    a["catalogSystems"] = Json::array();   // the route can't order by one catalog
    a["worksView"] = tab.view();
}

} // namespace arc::loomapi
