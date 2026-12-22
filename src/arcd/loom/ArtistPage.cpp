#include "ArtistPage.h"

#include "AlbumPage.h"
#include "Rows.h"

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
constexpr size_t kWorks = 40, kRecordings = 24;   // what a tab shows first, and more of at a time

std::string pascal(std::string s)
{
    if (!s.empty() && s[0] >= 'a' && s[0] <= 'z')
        s[0] = char(s[0] - 32);
    return s;
}

std::string idOf(const Json &item)
{
    for (const char *k : {"trackId", "albumId", "compositionId"})
        if (const std::string id = jstr(item, k); !id.empty())
            return id;
    return {};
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

std::string span(const std::string &from, const std::string &to) { return !from.empty() && !to.empty() && from != to ? from + " – " + to : from; }
} // namespace

ArtistPage::ArtistPage(LoomApi &api, Library &library, Markers &markers) : m_api(api), m_library(library), m_markers(markers)
{
    api.on("openArtist", [this](const Json &a, Reply reply) { open(jstr(a, "key"), std::move(reply)); });
    // The view is kept with the page; picking a sort sets its direction, as in Roon: Popularity descending, the others ascending.
    const auto view = [this](Tab &tab, const Json &v, void (ArtistPage::*load)()) {
        const auto asked = [](const Json &x) { return Json {jget(x, "sort"), jget(x, "ordering"), jget(x, "ascending"), jget(x, "complete")}; };
        const bool same = tab.loaded && asked(tab.view) == asked(v);
        tab.view = v.is_object() ? v : Json::object();
        tab.limit = &tab == &m_works ? kWorks : kRecordings;
        if (!same)
            (this->*load)();
        else
            fetchShown(tab);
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
    api.on("artistRecordingsMore", [this](const Json &, Reply reply) {
        m_recordings.limit += kRecordings;
        fetchShown(m_recordings);
        reply(true, Json::object());
    });
    api.on("artistWorksMore", [this](const Json &, Reply reply) {
        m_works.limit += kWorks;
        fetchShown(m_works);
        reply(true, Json::object());
    });
    api.follow({"page:artist"}, [this] { render(); });
    markers.changed.connect(m_life, [this] { render(); });
}

void ArtistPage::open(const std::string &id, Reply reply)
{
    if (id.empty())
        return reply(false, "no artist");
    m_id = id;
    for (Tab *t : {&m_discography, &m_recordings, &m_works}) {
        const uint64_t seq = t->seq + 1;   // answers for the last artist are dropped
        *t = Tab();
        t->seq = seq;
    }
    m_api.native("openPage", {{"page", "artist"}, {"artistId", id}}, [reply](bool ok, const Json &r) { reply(ok, ok ? Json::object() : r); });
    loadDiscography();
    loadWorks();
}

void ArtistPage::browse(Tab &tab, const std::string &list, const Json &more)
{
    Json args = {{"list", list}, {"artistId", m_id}, {"objects", false}};
    args.update(more);
    const uint64_t seq = ++tab.seq;
    tab.loading = true;
    tab.error.clear();
    render();
    m_api.native("browse", args, [this, guard = m_life.guard(), &tab, seq](bool ok, const Json &r) {
        if (!guard || seq != tab.seq)
            return;
        tab.loading = false;
        tab.loaded = ok;
        tab.error = ok ? std::string() : jstrOr(r, "error", "error");
        tab.groups = ok && jget(r, "groups").is_array() ? r["groups"] : Json::array();
        tab.info = jget(r, "filterInfo");
        fetchShown(tab);
    });
}

void ArtistPage::loadDiscography()
{
    const std::string sort = jstrOr(m_discography.view, "sort", "Popularity");
    browse(m_discography, "artist/albums", {{"ordering", sort == "Popularity" ? "popularity" : sort == "Title" ? "title" : "originalReleaseDate"},
                                            {"ascending", jboolOr(m_discography.view, "ascending", sort != "Popularity")}, {"discographyVersion", 2}});
}

void ArtistPage::loadRecordings()
{
    m_recordings.limit = kRecordings;
    const std::string sort = jstrOr(m_recordings.view, "sort", "Popularity");
    browse(m_recordings, "artist/recordings",
           {{"ordering", sort == "Popularity" ? "popularity" : sort == "Title" ? "title" : sort == "Date" ? "date" : "originalReleaseDate"},
            {"ascending", jboolOr(m_recordings.view, "ascending", sort != "Popularity")},
            {"requireIsComplete", jboolOr(m_recordings.view, "complete", jbool(m_api.state().props.get("prefs"), "onlyCompletePerformances"))}});
}

void ArtistPage::loadWorks()
{
    m_works.limit = kWorks;
    const std::string sort = jstrOr(m_works.view, "ordering", "Popularity");
    browse(m_works, "artist/compositions", {{"ordering", sort == "Title" ? "title" : sort == "Popularity" ? "popularity" : sort == "CatalogNumber" ? "catalogNumber" : "compositionDate"},
                                            {"ascending", jboolOr(m_works.view, "ascending", sort != "Popularity")}});
}

Json ArtistPage::object(const Tab &tab, const std::string &id) const
{
    const auto at = tab.objects.find(id);
    return at == tab.objects.end() ? Json() : at->second;
}

void ArtistPage::fetchShown(Tab &tab)
{
    // A text filter needs every title; without one the discography shows whole and the others their first rows.
    const bool all = &tab == &m_discography || !trimmed(jstr(tab.view, "text")).empty() || jbool(tab.view, "library") || jbool(tab.view, "favorites");
    std::vector<std::string> ids;
    size_t shown = 0;
    for (const Json &g : tab.groups) {
        for (const Json &i : jget(g, "items")) {
            if (&tab == &m_works && !all && shown++ >= tab.limit)
                break;
            ids.push_back(idOf(i));
        }
        if (&tab == &m_recordings && !all && ++shown >= tab.limit)
            break;
    }
    fetch(tab, ids);
}

void ArtistPage::fetch(Tab &tab, const std::vector<std::string> &ids)
{
    std::vector<std::string> missing;
    for (const std::string &id : ids)
        if (!id.empty() && !tab.objects.contains(id))
            missing.push_back(id);
    if (missing.empty())
        return render();
    const uint64_t seq = ++tab.seq;
    tab.loading = true;
    render();
    m_library.fetchObjects(missing, [this, guard = m_life.guard(), &tab, seq, missing](bool ok, const Json &objects) {
        if (!guard || seq != tab.seq)
            return;
        tab.loading = false;
        if (!ok && tab.objects.empty())
            tab.error = "error";
        if (ok)
            for (const std::string &id : missing)
                tab.objects[id] = jget(objects, id);   // null: the Core doesn't know it, don't ask again
        render();
    });
}

std::vector<Json> ArtistPage::filtered(const Tab &tab, const std::string &type) const
{
    const std::string text = caseFolded(trimmed(jstr(tab.view, "text")));
    const bool library = jbool(tab.view, "library"), favorites = jbool(tab.view, "favorites");
    const auto fits = [&](const Json &i) {
        const std::string id = idOf(i);
        if (library && !jbool(i, "isInLibrary"))
            return false;
        if (favorites && !m_markers.has("favorite", type, id))
            return false;
        if (text.empty())
            return true;
        const Json o = object(tab, id);
        for (const std::string &s : {jstr(o, "title"), jstr(o, "albumArtist"), jstr(jget(o, "album"), "title"), jstr(jget(o, "composition"), "title")})
            if (caseFolded(s).find(text) != std::string::npos)
                return true;
        return false;
    };
    std::vector<Json> out;
    for (const Json &g : tab.groups) {
        Json items = Json::array();
        const Json &all = jget(g, "items");
        if (type == "track") {   // a performance stays whole
            if (std::any_of(all.begin(), all.end(), fits))
                items = all;
        } else {
            std::copy_if(all.begin(), all.end(), std::back_inserter(items), fits);
        }
        if (items.empty())
            continue;
        Json group = g;
        group["items"] = std::move(items);
        out.push_back(std::move(group));
    }
    return out;
}

void ArtistPage::render()
{
    const Json &page = m_api.arc("page:artist");
    if (m_id.empty() || jstr(jget(page, "request"), "artistId") != m_id || jbool(page, "cancelled"))
        return;
    Json a = overview(page);
    addStatus(a, "artist", page);
    addDiscography(a);
    addRecordings(a);
    addWorks(a);
    m_api.controller().setArtist(a);
}

Json ArtistPage::overview(const Json &page) const
{
    const Json &frags = jget(page, "fragments"), &objects = jget(page, "objects"), &prefs = m_api.state().props.get("prefs");
    const Json &o = jget(objects, m_id), &info = jget(frags, "page.artist.info");
    if (!o.is_object())
        return {{"key", m_id}, {"oid", m_id}};
    const auto rows = [&](const Json &list) { return rowsOf(list, objects, m_markers, prefs); };
    const auto in = [&](const char *type, const char *list) { return rows(jget(jget(frags, type), list)); };

    const std::string name = jstr(o, "name"), native = jstr(o, "nativeName"), avatar = imageKey(jget(o, "avatarUri")), photo = imageKey(jget(o, "photoUri"));
    Json a = {{"key", m_id}, {"oid", m_id}, {"name", name}, {"nativeName", native == name ? std::string() : native}, {"image", photo.empty() ? avatar : photo},
              {"banner", photo}, {"avatar", avatar}, {"country", ""}, {"composerTags", Json::array()}, {"essentialsHidden", false}};
    m_markers.mark(a, "artist", m_id);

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
    a["related"] = sections({{"Influenced", "Influenced", "Influences"}, {"Followed", "Followed", "Followers"}, {"CollaboratorWith", "CollaboratorWith", "Collaborated with " + name},
                             {"IsAssociatedWith", "IsAssociatedWith", "Associated with " + name}, {"StudiedWith", "StudiedWith", "Studied with " + name},
                             {"Conducted", "Conducted", name + " conducted"}, {"Founder", "Founders", name + " founders"}});
    a["memberOf"] = rows(related["MemberOf"]);
    a["members"] = members;

    a["libraryGroups"] = Json::array();
    for (const Json &g : jget(jget(frags, "page.artist.library_albums"), "groups")) {
        const std::string t = pascal(jstr(g, "type"));
        if (const Json albums = rows(jget(g, "items")); !albums.empty())
            a["libraryGroups"].push_back({{"type", t}, {"title", groupTitle(t, true)}, {"albums", albums}});
    }
    a["popularTracks"] = in("page.artist.popular_tracks", "tracks");
    a["libraryTracks"] = in("page.artist.popular_tracks_in_library", "tracks");
    const Json &recommended = jget(frags, "page.artist.recommended_albums");
    a["recommended"] = rows(jget(recommended, "recommendedAlbumIds"));
    a["latest"] = rows(jget(recommended, "latestAlbumIds"));
    a["appearsOn"] = rows(jget(recommended, "appearsOnAlbumIds"));
    a["newReleases"] = in("page.artist.new_releases_for_fans_of", "albums");
    a["similar"] = Json::array();
    for (const Json &s : jget(jget(frags, "page.artist.similar_artists"), "artists")) {
        const Json row = rows(Json::array({s}));
        if (row.empty())
            continue;
        std::vector<std::string> like = jstringList(jget(s, "touchstones"));
        like.resize(std::min<size_t>(like.size(), 3));
        Json r = row[0];
        if (!like.empty())
            r["subtitle"] = "If you like " + (like.size() == 1 ? like[0] : like.size() == 2 ? like[0] + " and " + like[1] : like[0] + ", " + like[1] + ", and " + like[2]);
        a["similar"].push_back(std::move(r));
    }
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

void ArtistPage::addDiscography(Json &a) const
{
    const Tab &tab = m_discography;
    const Json &prefs = m_api.state().props.get("prefs");
    Json groups = Json::array();
    int total = 0;
    for (const Json &g : filtered(tab, "album")) {
        const std::string type = pascal(jstr(g, "type")), with = jstr(g, "collaboratorName");
        Json albums = Json::array();
        for (const Json &i : jget(g, "items")) {
            const std::string id = idOf(i);
            const Json o = object(tab, id);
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
        groups.push_back({{"type", type}, {"title", groupTitle(type, false) + (with.empty() ? "" : " with " + with)}, {"viewAllTitle", viewAllTitle(type, with)},
                          {"collaborator", with}, {"albums", albums}});
    }
    const bool failed = !tab.error.empty();
    a["discography"] = groups;
    a["discographyCount"] = total;
    a["discographyLoading"] = tab.loading;
    a["discographyStatus"] = failed ? "NetworkError" : tab.loaded ? "Loaded" : "InProgress";
    a["discographyStatusText"] = failed ? "Discography unavailable" : "";
    a["discographyStatusDetail"] = failed ? "Make sure your storage device is connected or check your internet connection and streaming services settings." : "";
    if (!tab.view.empty())
        a["discographyView"] = tab.view;
}

void ArtistPage::addRecordings(Json &a) const
{
    const Tab &tab = m_recordings;
    if (!tab.loading && !tab.loaded && tab.error.empty())
        return;   // the tab wasn't opened
    const std::vector<Json> groups = filtered(tab, "track");
    const std::string sort = jstrOr(tab.view, "sort", "Popularity");
    Json rows = Json::array();
    for (size_t i = 0; i < std::min(groups.size(), tab.limit); ++i) {
        Json row = recordingRow(groups[i], sort);
        if (row.empty())
            break;   // still loading: Roon's order, up to the first missing one
        row["index"] = i;
        rows.push_back(std::move(row));
    }
    const bool failed = !tab.error.empty();
    a["recordings"] = rows;
    a["recordingsTotal"] = tab.loaded || failed ? Json(groups.size()) : Json(-1);
    a["recordingsMore"] = groups.size() > tab.limit;
    a["recordingsLoading"] = tab.loading;
    a["recordingsStatus"] = failed ? "NetworkError" : tab.loaded ? "Loaded" : "InProgress";
    a["recordingsStatusText"] = failed ? "Recordings unavailable" : "";
    a["recordingsView"] = tab.view;
}

// One performance: "Performed by" is its ensembles, else its main performers, else the album's artist line; "Featuring" the main
// performers next to ensembles. The people are those of all its tracks.
Json ArtistPage::recordingRow(const Json &group, const std::string &sort) const
{
    Json oids = Json::array(), composers = Json::array(), conductors = Json::array(), ensembles = Json::array(), mains = Json::array();
    Json first;
    int length = 0;
    const auto add = [](Json &to, const Json &p) {
        const Json who = person(p);
        if (std::find(to.begin(), to.end(), who) == to.end())
            to.push_back(who);
    };
    for (const Json &i : jget(group, "items")) {
        const std::string id = idOf(i);
        const Json o = object(m_recordings, id);
        if (!o.is_object())
            continue;
        if (first.is_null())
            first = o;
        oids.push_back(id);
        length += jint(o, "lengthSeconds");
        for (const Json &c : jget(jget(o, "composition"), "composers"))
            add(composers, c);
        for (const Json &c : jget(o, "credits")) {
            const std::string type = jstr(c, "type");
            if (type == "Conductor" || type == "Ensemble" || type == "MainPerformer")
                add(type == "Conductor" ? conductors : type == "Ensemble" ? ensembles : mains, jget(c, "artist"));
        }
    }
    if (first.is_null())
        return Json::object();
    const Json &album = jget(first, "album"), &work = jget(first, "composition");
    const std::string location = jstr(first, "performanceLocation"), id = jstr(first, "trackId");
    const std::string when = span(dateWords(jget(first, "performanceStartDate")), dateWords(jget(first, "performanceEndDate")));
    const Json &original = jget(album, "originalReleaseDate");
    const std::string released = dateWords(yearOf(original) ? original : jget(album, "releaseDate"));
    const size_t tracks = jget(group, "items").size();
    return {{"oid", id}, {"oids", oids}, {"trackKey", id}, {"performanceOid", id}, {"title", jstrOr(work, "title", jstr(first, "title"))}, {"tracks", tracks},
            {"length", length}, {"complete", jboolOr(first, "isCompletePerformance", true)}, {"image", imageKey(jget(album, "imageUri"))}, {"album", jstr(album, "title")},
            {"albumKey", jstr(album, "albumId")}, {"performedBy", jstr(album, "albumArtist")}, {"performedByPeople", ensembles.empty() ? mains : ensembles},
            {"composedBy", composers}, {"conductedBy", conductors}, {"featuring", ensembles.empty() ? Json::array() : mains}, {"ensembles", ensembles}, {"mainPerformers", mains},
            {"performedLabel", location.empty() ? "Performed" : "Performed at"}, {"performedText", location.empty() ? when : when.empty() ? location : location + ", " + when},
            {"recordingDate", when}, {"releaseDate", released}, {"dateText", sort == "ReleaseDate" ? released : when}, {"appearsOn", jstr(album, "title")}};
}

void ArtistPage::addWorks(Json &a) const
{
    const Tab &tab = m_works;
    Json rows = Json::array();
    size_t total = 0;
    bool complete = true;
    for (const Json &g : filtered(tab, "composition"))
        for (const Json &i : jget(g, "items")) {
            if (total++ >= tab.limit || !complete)
                continue;
            const std::string id = idOf(i);
            const Json o = object(tab, id);
            complete = o.is_object() || tab.objects.contains(id);
            if (!o.is_object())
                continue;
            Json row = workRow(o);
            m_markers.mark(row, "composition", id);
            rows.push_back(std::move(row));
        }
    a["works"] = rows;
    a["worksTotal"] = total;
    a["worksMore"] = total > tab.limit;
    a["worksLoading"] = tab.loading;
    a["hasWorks"] = std::any_of(tab.groups.begin(), tab.groups.end(), [](const Json &g) { return !jget(g, "items").empty(); });
    a["catalogSystems"] = Json::array();   // the route can't order by one catalog
    a["worksView"] = tab.view;
}

} // namespace arc::loomapi
