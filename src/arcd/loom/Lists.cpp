#include "Lists.h"

#include "AlbumPage.h"
#include "Rows.h"

#include "arc/Cloud.h"

#include "base/Locale.h"
#include "base/Strings.h"
#include "base/System.h"
#include "base/Unicode.h"

#include <algorithm>
#include <array>
#include <format>
#include <set>

namespace arc::loomapi {

using namespace loom::base;

namespace {
int64_t ticksOf(const Json &iso) { return std::max<int64_t>(0, parseIsoTime(jstr(iso))) * 10000000 + kDotnetEpochTicks; }

std::string idText(const Json &id) { return id.is_number_integer() ? std::to_string(id.get<int64_t>()) : jstr(id); }

std::string relativeDay(int64_t seconds)
{
    const DateTime at = DateTime::fromMSecsSinceEpoch(seconds * 1000);
    const int64_t days = at.daysTo(DateTime::currentDateTime());
    return days <= 0 ? std::string("Today") : days == 1 ? std::string("Yesterday") : days < 30 ? std::format("{} days ago", days) : localeDateShort(at.date);
}

// PlaylistType as loomd's clients know it: Roon's own 5, iTunes 1, TIDAL 10, Qobuz 12, Roon's curated 13, KKBOX 14, smart 15.
int playlistType(const std::string &type)
{
    static const std::map<std::string, int> t = {{"itunes", 1}, {"tidal", 10}, {"qobuz", 12}, {"roonEditorial", 13}, {"kkbox", 14}, {"smart", 15}};
    const auto at = t.find(type);
    return at == t.end() ? 5 : at->second;
}

int folderType(const std::string &type)
{
    static const std::vector<std::string> t = {"custom", "profile", "shared", "imported", "itunes", "tidal", "qobuz", "kkbox"};
    const auto at = std::find(t.begin(), t.end(), toLowerAscii(type));
    return at == t.end() ? 0 : int(at - t.begin());
}

std::string counted(int n, const char *one, const char *many) { return std::format("{} {}", n, n == 1 ? one : many); }
} // namespace

Lists::Lists(LoomApi &api, Library &library, Markers &markers) : m_api(api), m_markers(markers), m_objects(library)
{
    api.on("loadList", [this](const Json &a, Reply reply) {
        const auto at = m_lists.find(jstr(a, "name"));
        if (at == m_lists.end())
            return m_api.notInArc("loadList " + jstr(a, "name"), reply);
        at->second(a);
        reply(true, Json::object());
    });
    add("tags", [this](const Json &) { publishTags(); });
    add("listenlater", [this](const Json &) { publishListenLater(); });
    add("genres", [this](const Json &) { page({{"page", "genrebrowser"}}, {}); });

    api.on("openPlaylist", [this](const Json &a, Reply reply) { openPlaylist(a, std::move(reply)); });
    api.on("playlistExtras", [this](const Json &a, Reply reply) {
        m_extras = textOr(a, "oid", m_playlist);
        playlistExtras();
        reply(true, Json::object());
    });
    api.on("openTag", [this](const Json &a, Reply reply) { openTag(jstr(a, "id"), std::move(reply)); });
    api.on("openMix", [this](const Json &a, Reply reply) { openMix(jstr(a, "oid"), std::move(reply)); });
    api.on("mixClear", [this](const Json &, Reply reply) {
        m_mix.clear();
        m_api.controller().listModel("mixItems")->setRows(Json::array());
        m_api.state().props.set("mix", Json::object());
        reply(true, Json::object());
    });
    api.on("openGenre", [this](const Json &a, Reply reply) { openGenre(textOr(a, "name", jstr(a, "oid")), std::move(reply)); });

    api.followModel("playlists", [this] { publishPlaylists(); });
    api.followModel("playlistFolders", [this] { publishPlaylists(); });
    api.followModel("tags", [this] {
        publishTags();
        renderTag(true);
    });
    api.followModel("listenLater", [this] { publishListenLater(); });
    library.outdated.connect(m_life, [this] {
        renderTag(true);
        publishListenLater();
    });
    api.follow({"profileId"}, [this] {
        publishPlaylists();
        publishTags();
    });
    api.follow({"page:playlist"}, [this] {
        renderPlaylist();
        playlistExtras();
    });
    api.follow({"page:mix"}, [this] { renderMix(); });
    api.follow({"page:genre"}, [this] { renderGenre(); });
    api.follow({"page:genrebrowser"}, [this] { renderGenres(); });
    api.state().props.changed.connect(m_life, [this](const std::string &name) {
        if (name == "sorts" || name == "browserViews")
            renderGenres();
    });
    markers.changed.connect(m_life, [this] {
        renderPlaylist();
        renderMix();
        renderGenre();
        renderTag(false);
        publishListenLater();
    });
}

void Lists::page(const Json &args, Reply reply)
{
    m_api.native("openPage", args, [reply](bool ok, const Json &r) {
        if (reply)
            reply(ok, ok ? Json::object() : r);
    });
}

// ---- playlists ----------------------------------------------------------------------------------------------------

Json Lists::syncedPlaylist(const std::string &id) const
{
    for (const Json &p : m_api.arcRows("playlists"))
        if (jstr(p, "playlistId") == id)
            return p;
    return {};
}

void Lists::publishPlaylists()
{
    const std::vector<Json> &synced = m_api.arcRows("playlistFolders"), &playlists = m_api.arcRows("playlists");
    std::map<std::string, const Json *> byId;
    std::map<std::string, std::vector<std::string>> children;
    std::map<std::string, int> inFolder;
    std::string root;   // "root" without a parent: what it holds is at the top
    for (const Json &f : synced) {
        const std::string id = jstr(f, "playlistFolderId"), parent = jstr(f, "parentId");
        byId[id] = &f;
        if (parent.empty() && jstr(f, "name") == "root")
            root = id;
        children[parent].push_back(id);
    }
    for (const Json &p : playlists)
        ++inFolder[jstr(p, "parentId")];

    Json folders = Json::array();
    for (const Json &f : synced) {
        const std::string id = jstr(f, "playlistFolderId"), parent = jstr(f, "parentId");
        if (id == root || !jboolOr(f, "isVisible", true))
            continue;
        const int type = folderType(jstr(f, "folderType"));
        int below = 0;   // folders under it, and the playlists of the whole tree
        int lists = 0;
        std::vector<std::string> queue = {id};
        std::set<std::string> seen = {id};
        for (size_t i = 0; i < queue.size(); ++i) {
            below += i > 0;
            lists += inFolder[queue[i]];
            for (const std::string &c : children[queue[i]])
                if (seen.insert(c).second)
                    queue.push_back(c);
        }
        // Custom, profile, shared and TIDAL folders always show, the other services' when they hold something.
        if (type != 0 && type != 1 && type != 2 && type != 5 && lists <= 0)
            continue;
        folders.push_back({{"id", id}, {"name", trimmed(jstr(f, "name"))}, {"folderType", type}, {"count", lists}, {"parentId", parent == root ? std::string() : parent},
                           {"custom", type == 0}, {"tidal", type == 5}, {"isRoonFolder", type <= 2}, {"subPlaylists", lists}, {"subFolders", below}});
    }

    Json rows = Json::array();
    for (const Json &p : playlists) {
        const std::string id = jstr(p, "playlistId"), name = trimmed(jstr(p, "name")), owner = jstr(p, "profileId"), parent = jstr(p, "parentId");
        if (name.empty())
            continue;
        const int type = playlistType(jstr(p, "type")), tracks = jint(p, "itemCount"), length = jint(p, "lengthSeconds");
        Json images = Json::array();
        for (const Json &uri : jget(p, "imageUris"))
            if (const std::string key = imageKey(uri); !key.empty() && images.size() < 4)
                images.push_back(key);
        const std::string cover = imageKey(jget(p, "coverImageUri"));
        rows.push_back({{"key", id}, {"oid", id}, {"title", name}, {"sortKey", toLowerUnicode(name)}, {"subtitle", loom::daemon2::playlistSubtitle(tracks, length)},
                        {"smart", type == 15}, {"image", images.empty() ? std::string() : jstr(images[0])}, {"tracks", tracks}, {"length", length},
                        {"modified", ticksOf(jget(p, "modificationTime"))}, {"deletable", jbool(p, "canDelete")}, {"editable", jbool(p, "canEdit") && (type == 5 || type == 15)},
                        {"folderId", parent == root ? std::string() : parent}, {"owner", owner}, {"images", images}, {"coverImage", cover}, {"hasCustomCover", !cover.empty()},
                        {"collage", cover.empty() && jget(p, "imageUris").size() != 1}, {"shared", owner.empty()}, {"playlistType", type},
                        {"service", type == 10 ? "TIDAL" : type == 12 ? "Qobuz" : type == 14 ? "KKBOX" : ""}});
    }
    m_api.controller().setPlaylistFolders(folders);
    m_api.controller().setPlaylistRows(rows);
    if (!m_playlist.empty())
        renderPlaylist();
    playlistExtras();
}

void Lists::openPlaylist(const Json &a, Reply reply)
{
    const std::string id = jstr(a, "oid");
    if (id.empty())
        return reply(false, "no playlist");
    m_onlyDuplicates = a.contains("onlyDuplicates") ? jbool(a, "onlyDuplicates") : m_playlist == id && m_onlyDuplicates;
    if (m_playlist != id)
        m_api.controller().listModel("playlist")->setRows(Json::array());
    m_playlist = id;
    page({{"page", "playlist"}, {"playlistId", id}}, std::move(reply));
}

void Lists::renderPlaylist()
{
    const Json &page = m_api.arc("page:playlist");
    if (m_playlist.empty() || jstr(jget(page, "request"), "playlistId") != m_playlist || jbool(page, "cancelled"))
        return;
    const Json &frags = jget(page, "fragments"), &objects = jget(page, "objects");
    const Json synced = syncedPlaylist(m_playlist);
    Json p = jget(jget(frags, "page.playlist.info"), "playlist");
    if (!p.is_object())
        p = synced.is_object() ? synced : Json::object();
    const int type = playlistType(jstr(p, "type")), tracks = jint(p, "itemCount"), length = jint(p, "lengthSeconds");
    const std::string status = jbool(page, "loading") ? "InProgress" : jbool(page, "notFound") ? "Deleted" : jbool(page, "complete") ? "Loaded" : "Error";
    m_api.controller().setPlaylistInfo(
        {{"oid", m_playlist}, {"title", trimmed(jstr(p, "name"))}, {"tracks", tracks}, {"length", length}, {"subtitle", loom::daemon2::playlistSubtitle(tracks, length)},
         {"editable", jbool(synced, "canEdit") && type == 5}, {"smart", type == 15}, {"onlyDuplicates", m_onlyDuplicates}, {"downloadable", jbool(p, "isDownloadSupported")}, {"status", status},
         {"statusText", status == "Deleted" ? "This playlist has been deleted. Please select another."
                        : status == "Error" ? std::format("There was an error loading your playlist ({}).", textOr(page, "error", "NetworkError")) : std::string()}});
    if (status == "InProgress" && jget(frags, "page.playlist.items").is_null())
        return;   // the rows of the same playlist stay while it loads again
    const Json &items = jget(jget(frags, "page.playlist.items"), "items");
    std::map<std::string, int> times;
    if (m_onlyDuplicates)
        for (const Json &i : items)
            ++times[jstr(i, "trackId")];
    std::set<std::string> unavailable;
    for (const Json &u : jget(page, "unavailable"))
        unavailable.insert(jstr(u));
    Json rows = Json::array();
    int n = 0;
    for (const Json &i : items) {
        const std::string track = jstr(i, "trackId");
        const Json &o = jget(objects, track);
        if (!o.is_object() || (m_onlyDuplicates && times[track] < 2))
            continue;
        Json row = trackRow(o);
        m_markers.mark(row, "track", track);
        row["key"] = idText(jget(i, "playlistItemId"));   // the item: "play from here"
        row["albumArtist"] = row["subtitle"];
        row["album"] = row["detail"];
        row["subtitle"] = std::format("{}. {}", ++n, jstr(row, "albumArtist"));
        row["available"] = jbool(row, "available") && !unavailable.contains(track);
        rows.push_back(std::move(row));
    }
    m_api.controller().listModel("playlist")->setRows(rows);
}

void Lists::playlistExtras()
{
    if (m_extras.empty())
        return;
    const Json synced = syncedPlaylist(m_extras);
    const Json &page = m_api.arc("page:playlist"), &info = jget(jget(page, "fragments"), "page.playlist.info");
    const bool open = jstr(jget(page, "request"), "playlistId") == m_extras;
    const Json &shown = open ? jget(info, "playlist") : jget(info, "none");
    const Json &p = synced.is_object() ? synced : shown;
    if (!p.is_object())
        return;
    const int type = playlistType(jstr(p, "type"));
    const std::string cover = imageKey(jget(p, "coverImageUri"));
    const bool readOnly = !jbool(synced, "canEdit");
    std::string why;
    if (readOnly)
        why = type == 1 ? "You can't make changes to iTunes playlists." : type == 10 ? "You can't make changes to TIDAL playlists."
            : type == 12 ? "You can't make changes to Qobuz playlists." : "You can't make changes to this playlist because it comes from an external source.";
    Json folder;
    for (const Json &f : m_api.state().props.get("playlistFolders"))
        if (jstr(f, "id") == jstr(p, "parentId"))
            folder = {{"id", jget(f, "id")}, {"oid", jget(f, "id")}, {"name", jget(f, "name")}, {"roonFolder", jget(f, "isRoonFolder")}};
    m_api.state().props.set("playlistExtras",
        {{"oid", m_extras}, {"hasCustomCover", !cover.empty()}, {"cover", cover}, {"supportsCover", false}, {"supportsImprover", false}, {"supportsSmart", false},
         {"readOnly", readOnly}, {"readOnlyNote", why.empty() ? why : why + " To edit this playlist, you can make a copy of it first."}, {"type", type}, {"folder", folder},
         {"editorial", type == 13}, {"description", open ? jstr(info, "description") : ""}, {"externalLink", open ? jstr(info, "externalLink") : ""},
         {"curatedBy", textOr(p, "curatedBy", jstr(shown, "curatedBy"))}, {"genres", open && jget(info, "genres").is_array() ? info["genres"] : Json::array()}});
}

// ---- tags ---------------------------------------------------------------------------------------------------------

void Lists::publishTags()
{
    const Json view = m_api.controller().tagsView();
    const std::string sort = jstr(view, "sort"), text = caseFolded(trimmed(jstr(view, "filter"))), me = jstr(m_api.arc("profileId"));
    const std::string profile = textOr(view, "profile", me);
    std::vector<Json> tags;
    const Json target = tagTarget();
    Json all = Json::array();   // prop `tags`: the picker's, without the view
    for (const Json &t : m_api.arcRows("tags")) {
        const std::string id = jstr(t, "tagId"), name = jstr(t, "name"), owner = jstr(t, "profileId");
        if (name.empty() || (!owner.empty() && owner != profile && owner != me))
            continue;
        const int count = jint(t, "itemCount");
        const int64_t created = ticksOf(jget(t, "creationTime")), modified = ticksOf(jget(t, "modificationTime"));
        size_t has = 0;
        for (const Json &i : jget(t, "items"))
            has += std::any_of(target.begin(), target.end(), [&i](const Json &x) { return jstr(x, "objectId") == jstr(i, "objectId") && jstr(x, "objectType") == jstr(i, "objectType"); });
        if (owner.empty() || owner == me)
            all.push_back({{"id", id}, {"oid", id}, {"smart", false}, {"shared", owner.empty()}, {"mine", owner == me}, {"name", name}, {"count", count},
                           {"created", created}, {"modified", modified}, {"editable", true}, {"checked", has > 0 && has >= target.size()}, {"partial", has > 0 && has < target.size()}});
        if ((owner.empty() ? !jbool(view, "shared") : owner != profile) || (!text.empty() && caseFolded(name).find(text) == std::string::npos))
            continue;
        tags.push_back({{"key", id}, {"oid", id}, {"kind", "tag"}, {"title", name}, {"subtitle", owner.empty() ? "Shared" : ""}, {"trailing", counted(count, "item", "items")},
                        {"at", sort == "created" ? created : modified}});
    }
    std::stable_sort(tags.begin(), tags.end(), [&sort](const Json &a, const Json &b) {
        if (sort != "created" && sort != "modified")
            return localeAwareCompare(jstr(a, "title"), jstr(b, "title")) < 0;
        return jint64(a, "at") > jint64(b, "at");
    });
    std::sort(all.begin(), all.end(), [](const Json &a, const Json &b) { return localeAwareCompare(jstr(a, "name"), jstr(b, "name")) < 0; });
    Json rows = Json::array();
    for (Json &t : tags) {
        t.erase("at");
        rows.push_back(std::move(t));
    }
    m_api.controller().listModel("tags")->setRows(rows);
    m_api.controller().setTags(all);
    m_api.controller().setTagsReady(true);
}

void Lists::setTagTarget(Json items)
{
    m_tagTarget = std::move(items);
    publishTags();
}

Json Lists::tagTarget() const
{
    if (!m_tagTarget.empty())
        return m_tagTarget;
    const std::string album = jstr(m_api.state().props.get("album"), "key");
    return album.empty() ? Json::array() : Json::array({Json {{"objectType", "album"}, {"objectId", album}}});
}

void Lists::openTag(const std::string &id, Reply reply)
{
    if (id.empty())
        return reply(false, "no tag");
    if (m_tag != id)
        m_api.controller().listModel("tagItems")->setRows(Json::array());
    m_tag = id;
    renderTag(true);
    reply(true, Json::object());
}

void Lists::renderTag(bool ask)
{
    if (m_tag.empty())
        return;
    const std::vector<Json> &tags = m_api.arcRows("tags");
    const auto at = std::find_if(tags.begin(), tags.end(), [this](const Json &t) { return jstr(t, "tagId") == m_tag; });
    if (at == tags.end())
        return m_api.controller().setTagInfo({{"id", m_tag}, {"state", "notfound"}, {"status", "NotFound"}});
    std::vector<std::string> ids;
    for (const Json &i : jget(*at, "items"))
        if (const std::string t = jstr(i, "objectType"); t == "album" || t == "artist" || t == "track" || t == "composer" || t == "composition")
            ids.push_back(jstr(i, "objectId"));
    if (ask && !m_objects.have(ids, [this, tag = m_tag] { if (tag == m_tag) renderTag(false); }))
        ask = false;

    const Json &prefs = m_api.state().props.get("prefs");
    Json rows = Json::array(), counts = Json::object(), samples = Json::array();
    for (const Json &i : jget(*at, "items")) {
        const std::string type = jstr(i, "objectType"), id = jstr(i, "objectId"), name = jstr(i, "localizedName");
        const Json &o = m_objects.get(id);
        const std::string kind = type == "composition" ? "work" : type;
        counts[kind] = jint(counts, kind) + 1;
        Json row;
        if (o.is_object() && type != "playlist" && type != "genre" && type != "tag") {
            row = type == "album" ? albumRow(o, prefs) : type == "track" ? trackRow(o) : type == "composition" ? workRow(o) : artistRow(o);
            if (type == "album") {
                row["subtitle"] = row["artist"];
                row["detail"] = row["format"];
            }
            if (type == "artist" || type == "composer")
                row["title"] = row["name"];
            m_markers.mark(row, type == "composer" ? "artist" : type, id);
        } else {
            row = {{"key", id}, {"oid", id}, {"title", name}, {"image", imageKey(jget(i, "imageUri"))}};
            if (name.empty())
                continue;
        }
        row["kind"] = kind;
        rows.push_back(std::move(row));
    }
    for (const Json &uri : jget(*at, "imageUris"))
        if (const std::string key = imageKey(uri); !key.empty() && samples.size() < 4)
            samples.push_back(key);
    std::vector<std::string> parts;
    for (const auto &[kind, one, many] : std::vector<std::array<const char *, 3>> {{"album", "album", "albums"}, {"artist", "artist", "artists"}, {"composer", "composer", "composers"},
             {"track", "track", "tracks"}, {"work", "composition", "compositions"}, {"genre", "genre", "genres"}, {"tag", "tag", "tags"}, {"playlist", "playlist", "playlists"}})
        if (const int n = jint(counts, kind); n > 0)
            parts.push_back(counted(n, one, many));
    m_api.controller().listModel("tagItems")->setRows(rows);
    m_api.controller().setTagInfo({{"id", m_tag}, {"oid", m_tag}, {"name", jstr(*at, "name")}, {"smart", false}, {"shared", jstr(*at, "profileId").empty()},
                                   {"count", jget(*at, "items").size()}, {"counts", counts}, {"sampleImages", samples}, {"countsText", join(parts, ", ")}, {"state", "ready"}});
}

// ---- Listen Later --------------------------------------------------------------------------------------------------

void Lists::publishListenLater()
{
    std::vector<std::string> ids;
    for (const Json &i : m_api.arcRows("listenLater"))
        ids.push_back(jstr(i, "objectId"));
    m_objects.have(ids, [this] { publishListenLater(); });
    const Json &prefs = m_api.state().props.get("prefs");
    std::vector<Json> waiting, played;
    for (const Json &i : m_api.arcRows("listenLater")) {
        const std::string type = jstr(i, "objectType"), id = jstr(i, "objectId");
        const Json &o = m_objects.get(id);
        if (!o.is_object())
            continue;
        Json row = type == "album" ? albumRow(o, prefs) : type == "track" ? trackRow(o) : type == "composition" ? workRow(o) : artistRow(o);
        if (type == "album")
            row["subtitle"] = row["artist"];
        if (type == "artist")
            row["title"] = row["name"];
        row["kind"] = type == "composition" ? "work" : type;
        row["detail"] = type == "album" ? "Album" : type == "track" ? "Track" : type == "composition" ? "Composition" : "Artist";
        m_markers.mark(row, type, id);
        row["listenLaterOid"] = id;
        row["trailing"] = "Added " + relativeDay(parseIsoTime(jstr(i, "timestamp")));
        const bool done = jstr(i, "status") == "played";
        row["played"] = done;
        (done ? played : waiting).push_back(std::move(row));
    }
    Json rows = Json::array();
    for (Json &r : waiting) {
        r["section"] = "";
        rows.push_back(std::move(r));
    }
    for (Json &r : played) {
        r["section"] = counted(int(played.size()), "played item", "played items");
        rows.push_back(std::move(r));
    }
    m_api.controller().listModel("listenlater")->setRows(rows);
}

// ---- a Daily Mix -----------------------------------------------------------------------------------------------------

void Lists::openMix(const std::string &id, Reply reply)
{
    if (id.empty())
        return reply(false, "no mix");
    if (m_mix != id)
        m_api.controller().listModel("mixItems")->setRows(Json::array());
    m_mix = id;
    page({{"page", "mix"}, {"mixId", id}}, std::move(reply));
}

void Lists::renderMix()
{
    const Json &page = m_api.arc("page:mix");
    if (m_mix.empty() || jstr(jget(page, "request"), "mixId") != m_mix || jbool(page, "cancelled"))
        return;
    const Json &frags = jget(page, "fragments"), &objects = jget(page, "objects");
    const Json &mix = jget(jget(frags, "page.mix.info"), "mix");
    const bool loading = jbool(page, "loading");
    if (!mix.is_object()) {
        Json m = {{"oid", m_mix}, {"loading", loading}, {"status", loading ? "InProgress" : jbool(page, "notFound") ? "NotFound" : "NetworkError"}};
        if (!loading)
            m["error"] = "There was an error loading your mix.";
        m_api.state().props.set("mix", m);
        return;
    }
    const bool genre = jget(mix, "genreMixDescription").is_object();
    const Json &about = jget(mix, genre ? "genreMixDescription" : "artistMixDescription");
    const std::string subject = jstr(about, genre ? "genreName" : "artistName");
    Json images = Json::array(), rows = Json::array();
    for (const char *k : {"photoUri", "avatarUri"})
        if (const std::string key = imageKey(jget(about, k)); !key.empty())
            images.push_back(key);
    for (const Json &uri : jget(about, "imageUris"))
        if (const std::string key = imageKey(uri); !key.empty())
            images.push_back(key);
    int seconds = 0, index = 0;
    for (const Json &item : jget(jget(frags, "page.mix.items"), "items")) {
        const Json &tracks = jget(item, "tracks");
        const std::string first = jstr(jat(tracks, 0), "trackId");
        const Json &o = jget(objects, first);
        if (!o.is_object())
            continue;
        int length = 0;
        for (const Json &t : tracks)
            length += jint(jget(objects, jstr(t, "trackId")), "lengthSeconds");
        Json row = trackRow(o);
        m_markers.mark(row, "track", first);
        row["mixItemOid"] = std::to_string(index);   // play from here
        row["index"] = index++;
        row["length"] = length;
        row["parts"] = tracks.size();
        if (tracks.size() > 1)
            row["trailing"] = std::format("{} parts", tracks.size());
        seconds += length;
        rows.push_back(std::move(row));
    }
    m_api.controller().listModel("mixItems")->setRows(rows);
    m_api.state().props.set("mix", {{"oid", m_mix}, {"loading", loading}, {"status", "Loaded"}, {"kind", genre ? "genre" : "performer"}, {"subject", subject}, {"label", "Daily Mix"},
                                    {"title", subject + " Mix"}, {"saveName", "Daily Mix: " + subject}, {"touchstones", jstringList(jget(about, "touchstones"))}, {"images", images},
                                    {"image", images.empty() ? std::string() : jstr(images[0])}, {"trackCount", rows.size()}, {"lengthSeconds", seconds},
                                    {"counts", counted(int(rows.size()), "track", "tracks")}});
}

// ---- genres ----------------------------------------------------------------------------------------------------------

void Lists::openGenre(const std::string &name, Reply reply)
{
    if (name.empty())
        return reply(false, "no genre");
    if (name == m_genre && !jbool(m_api.controller().genre(), "missing"))
        return reply(true, Json::object());   // back to the page there is
    m_genre = name;
    page({{"page", "genre"}, {"genre", name}}, std::move(reply));
}

void Lists::renderGenre()
{
    const Json &page = m_api.arc("page:genre");
    if (m_genre.empty() || jstr(jget(page, "request"), "genre") != m_genre || jbool(page, "cancelled"))
        return;
    const Json &frags = jget(page, "fragments"), &objects = jget(page, "objects"), &prefs = m_api.state().props.get("prefs");
    const Json &info = jget(frags, "page.genre.info");
    if (!info.is_object()) {
        const bool loading = jbool(page, "loading");
        Json g = {{"name", m_genre}, {"loading", loading}};
        if (!loading)
            g["missing"] = true;
        return m_api.controller().setGenre(g);
    }
    const auto in = [&](const char *type, const char *list) { return rowsOf(jget(jget(frags, type), list), objects, m_markers, prefs); };
    // Album counts are the genre browser's; the page itself has none.
    std::map<std::string, int> albums;
    for (const Json &i : jget(jget(jget(m_api.arc("page:genrebrowser"), "fragments"), "page.genrebrowser.items"), "items"))
        albums[jstr(jget(i, "genre"), "name")] = jint(jget(i, "sortKeys"), "albumCount");
    Json subs = Json::array();
    for (const Json &s : jget(info, "subGenres")) {
        const std::string name = jstr(s, "name");
        const auto n = albums.find(name);
        subs.push_back({{"name", name}, {"oid", name}, {"image", imageKey(jget(s, "imageUri"))}, {"albums", n == albums.end() ? 0 : n->second}});
    }
    Json works = Json::array();
    for (const Json &f : jget(jget(frags, "page.genre.notable_compositions"), "forms"))
        if (const Json of = rowsOf(jget(f, "compositions"), objects, m_markers, prefs); !of.empty())
            works.push_back({{"form", jget(f, "form")}, {"title", textOr(f, "form", "Notable compositions")}, {"works", of}});
    const Json mine = in("page.genre.your_albums", "albums"), artists = in("page.genre.your_artists", "artists");
    const auto n = albums.find(m_genre);
    m_api.controller().setGenre(
        {{"name", m_genre}, {"oid", m_genre}, {"loading", jbool(page, "loading")}, {"description", withoutLinks(jstr(info, "description"))}, {"image", imageKey(jget(info, "imageUri"))},
         {"albumCount", n == albums.end() ? int(mine.size()) : n->second}, {"artistCount", artists.size()}, {"parent", jstr(info, "parent")}, {"subgenres", subs},
         {"newReleases", in("page.genre.new_releases_for_fans_of", "albums")}, {"recommended", in("page.genre.recommended_albums", "albums")},
         {"recommendedArtists", in("page.genre.recommended_artists", "artists")}, {"topComposers", in("page.genre.top_composers", "artists")}, {"worksByForm", works}});
}

void Lists::renderGenres()
{
    const Json &page = m_api.arc("page:genrebrowser"), &items = jget(jget(page, "fragments"), "page.genrebrowser.items");
    if (!items.is_object())
        return;
    // Every word of the page's text filter has to be in the name.
    const std::vector<std::string> words = split(caseFolded(trimmed(jstr(m_api.controller().browserView("genres"), "filter"))), ' ', true);
    std::vector<Json> rows;
    for (const Json &i : jget(items, "items")) {
        const Json &g = jget(i, "genre");
        const std::string name = jstr(g, "name"), shown = textOr(g, "localizedName", name), folded = caseFolded(shown);
        const int albums = jint(jget(i, "sortKeys"), "albumCount");
        if (!name.empty() && std::all_of(words.begin(), words.end(), [&folded](const std::string &w) { return folded.find(w) != std::string::npos; }))
            rows.push_back({{"key", name}, {"oid", name}, {"albums", albums}, {"kind", "genre"}, {"title", shown}, {"image", imageKey(jget(g, "imageUri"))},
                            {"trailing", counted(albums, "album", "albums")}});
    }
    const Json sort = m_api.controller().sortFor("genres");
    const bool byAlbums = jstr(sort, "key") == "albums", ascending = jboolOr(sort, "asc", true);
    std::stable_sort(rows.begin(), rows.end(), [byAlbums, ascending](const Json &a, const Json &b) {
        const int name = localeAwareCompare(jstr(a, "title"), jstr(b, "title"));
        const int c = byAlbums ? jint(a, "albums") - jint(b, "albums") : name;
        return c == 0 ? name < 0 : ascending ? c < 0 : c > 0;
    });
    m_api.controller().listModel("genres")->setRows(Json(rows));
}

} // namespace arc::loomapi
