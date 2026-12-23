#include "Menus.h"

#include "Rows.h"

#include "daemon2/live/ItemMenu2.h"
#include "daemon2/live/PlayActions2.h"

#include "base/Strings.h"

#include <algorithm>
#include <format>
#include <map>
#include <set>

namespace arc::loomapi {

using namespace loom::base;
using namespace loom::daemon2;

namespace {
// What the calls behind an entry can do here. The rest of Roon's menu needs its own app: exports, the metadata editors,
// file info, Essentials.
bool served(const std::string &id, const std::string &kind, bool ownPlaylist)
{
    static const std::set<std::string> any = {"addTag", "removeFromTag", "removeFromPlaylist", "lyrics", "credits", "goAlbum", "goArtist", "goWork", "goFolder", "deleteTag",
                                              "move", "copy", "saveMix", "deletePlaylist", "removeQueue", "ban", "unban", "queuePlaylist", "queueTag",
                                              "radioExplicitFilter", "radioLibraryOnly"};
    if (id == "share")   // the Core makes links to albums and tracks only
        return kind == "album" || kind == "track";
    if (id == "edit")    // a rename
        return kind == "tag" || (kind == "playlist" && ownPlaylist);
    return any.contains(id);
}

void keepServed(Json &menu, const std::string &kind, bool ownPlaylist = false)
{
    Json kept = Json::array();
    for (const Json &e : jget(menu, "entries"))
        if (served(jstr(e, "id"), kind, ownPlaylist))
            kept.push_back(e);
    menu["entries"] = kept;
    for (Json &q : menu["quick"])   // an artist has no list of tracks to add
        if (jstr(q, "id") == "playlist" && (kind == "artist" || kind == "composer"))
            q["enabled"] = false;
}

// The play buttons ARC has: an artist or a genre plays as a radio session, Roon Radio starts from one album, track, artist or genre.
Json playable(const Json &buttons, const std::string &kind, size_t count)
{
    const bool session = kind == "artist" || kind == "composer" || kind == "genre";
    const bool seed = count == 1 && (session || kind == "album" || kind == "track");
    Json out = Json::array();
    for (const Json &b : buttons) {
        const std::string how = jstr(b, "how");
        if (how == "radio" ? seed : !session || (count == 1 && how == "now"))
            out.push_back(b);
    }
    return out;
}

bool isShow(const Json &o) { return jstr(o, "albumType") == "Show" || jget(o, "showData").is_object(); }

const std::map<std::string, std::pair<std::string, std::string>> &playlistTypes()   // {Roon's name, the service's}
{
    static const std::map<std::string, std::pair<std::string, std::string>> types = {
        {"roon", {"Sooloos", ""}}, {"smart", {"Smart", ""}}, {"tidal", {"Tidal", "TIDAL"}}, {"qobuz", {"Qobuz", "Qobuz"}}, {"kkbox", {"KKBox", "KKBOX"}},
        {"itunes", {"ITunes", ""}}, {"roonEditorial", {"RoonEditorial", ""}}};
    return types;
}
} // namespace

Menus::Menus(LoomApi &api, Items &items, Markers &markers) : m_api(api), m_items(items), m_markers(markers)
{
    api.on("itemMenu", [this](const Json &a, Reply reply) { open(a, m_api.told(reply)); });
    api.on("selectionBar", [this](const Json &a, Reply reply) { bar(a, std::move(reply)); });
    api.on("selectionBarClear", [this](const Json &, Reply reply) {
        m_api.controller().setSelectionBar(Json::object());
        reply(true, Json::object());
    });
}

bool Menus::streaming() const { return !m_api.state().props.get("services").empty(); }

void Menus::publish(const Json &menu, Reply reply)
{
    m_api.controller().setTrackMenu(menu);
    // The same menu opened again is equal to the prop: the frontend, which shows a placeholder until it comes, needs it all the same.
    m_api.state().props.resend("trackMenu");
    reply(true, Json::object());
}

void Menus::open(const Json &a, Reply reply)
{
    const uint64_t seq = ++m_seq;
    const Json hint = jget(a, "hint").is_object() ? a["hint"] : Json::object();
    if (jstr(a, "kind") == "queueAll")
        return publish(queue(hint), std::move(reply));
    m_items.read(a, reply, [this, seq, hint, reply, kind = jstr(a, "kind")](std::vector<Item> items) {
        if (seq != m_seq)
            return reply(true, Json::object());
        publish(items.size() == 1 ? one(items.front(), hint) : several(kind, items, hint), reply);
    });
}

// ARC's Download line, for what the Core lets an app download. A Smart Download can be kept, one asked for removed.
Json Menus::download(const Item &i) const
{
    if (i.type != "album" && i.type != "playlist")
        return {};
    std::string mode;
    for (const Json &r : m_api.arcRows("downloads"))
        if (jstr(r, "objectType") == i.type && jstr(r, "objectId") == i.id)
            mode = jstr(r, "mode");
    if (mode.empty() && !jbool(i.object, "isDownloadSupported"))
        return {};
    const bool remove = mode == "manual";
    return {{"id", remove ? "arcRemoveDownload" : "arcDownload"},
            {"label", remove ? "Remove from downloads" : mode.empty() ? "Download" : "Keep in downloads"},
            {"call", {{"method", remove ? "arc:removeDownload" : "arc:download"}, {"args", {{"objectType", i.type}, {"objectId", i.id}}}}}};
}

Json Menus::one(const Item &i, const Json &hint) const
{
    const Json &o = i.object;
    const std::string kind = i.row.empty() ? i.kind : "queue", from = Items::service(o);
    const bool media = i.type == "album" || i.type == "track" || i.type == "artist" || i.type == "composition";
    Json m = hint;
    m["kind"] = kind;
    m["oid"] = i.row.empty() ? i.id : i.row;

    MenuFacts f;
    f.kind = kind;
    f.oid = jstr(m, "oid");
    f.context = jstr(hint, "context");
    f.smallscreen = jbool(hint, "smallscreen");
    f.tagOid = jstr(hint, "tagOid");
    std::string title = i.title(), subtitle, image;
    if (media && kind != "performance") {
        f.favorite = m_markers.has("favorite", i.type, i.id);
        f.banned = m_markers.has("banned", i.type, i.id);
        f.listenLater = m_markers.has("listenLater", i.type, i.id);
        f.libraryObject = jstr(o, "source") == "Local" || m_markers.has("library", i.type, i.id);
        f.localFiles = from == "local";
        f.contentService = from == "local" ? "" : from;
        f.isShow = i.type == "album" && isShow(o);
        f.identified = i.type == "album" || i.type == "track";
        m["favorite"] = f.favorite;
        m["banned"] = f.banned;
        m["listenLater"] = f.listenLater;
        m["hidden"] = false;
        m["inLibrary"] = f.libraryObject;
        m["local"] = f.localFiles;
        m["service"] = f.contentService;
    }
    const auto people = [&f](const Json &list) {
        for (const Json &p : list)
            f.artists.push_back({jstr(p, "oid"), jstr(p, "name"), jstr(p, "key")});
    };
    if (i.type == "track") {
        const Json credits = creditsOf(o), &album = jget(o, "album");
        Json artists = jget(credits, "performedBy");
        if (kind != "performance")
            people(artists);
        for (const Json &c : jget(credits, "composedBy"))
            if (std::find(artists.begin(), artists.end(), c) == artists.end())
                artists.push_back(c);
        image = imageKey(jget(album, "imageUri"));
        if (image.empty())
            image = imageKey(jget(o, "discImageUri"));
        f.trackOid = i.id;
        f.albumKey = jstr(album, "albumId");
        f.albumIsShow = isShow(album);
        m["trackOid"] = i.id;
        m["albumKey"] = f.albumKey;
        if (kind == "performance") {
            title = textOr(jget(o, "composition"), "title", title);
            subtitle = jstr(album, "title");
            m["performanceOid"] = jstr(o, "performanceId");
        } else {
            subtitle = jstr(album, "albumArtist");
            f.workKey = jstr(jget(o, "composition"), "compositionId");
            f.hasLyrics = jbool(o, "hasLyrics") || jbool(o, "hasLRC");
            f.hasCredits = f.context == "albumTrack" && !artists.empty();
            m["artists"] = artists;
            m["albumTitle"] = jstr(album, "title");
            m["workKey"] = f.workKey;
            m["hasLyrics"] = f.hasLyrics;
        }
    } else if (i.type == "album") {
        subtitle = jstr(o, "albumArtist");
        image = imageKey(jget(o, "imageUri"));
        m["albumKey"] = i.id;
        for (const Json &a : jget(o, "mainArtists"))
            people(Json::array({person(a)}));
    } else if (i.type == "artist") {
        image = imageKey(jget(o, "avatarUri"));
        f.performerKey = i.id;
        m["round"] = true;
        if (kind == "artist") {
            m["artistOid"] = i.id;
            m["artistName"] = title;
        }
    } else if (i.type == "composition") {
        const Json row = workRow(o);
        subtitle = jstr(row, "date");
        image = jstr(row, "image");
        people(jget(row, "composers"));
    } else if (i.type == "playlist") {
        const auto at = playlistTypes().find(jstr(o, "type"));
        const int tracks = jint(o, "itemCount");
        subtitle = tracks == 1 ? std::string("1 track") : std::format("{} tracks", tracks);
        image = imageKey(jget(o, "coverImageUri"));
        if (image.empty())
            image = imageKey(jat(jget(o, "imageUris"), 0));
        f.playlistType = at == playlistTypes().end() ? std::string() : at->second.first;
        f.readOnly = !jbool(o, "canEdit");
        f.deletable = jbool(o, "canDelete");
        f.libraryObject = f.playlistType == "Sooloos" || f.playlistType == "Smart";   // a service's has no tags
        m["editable"] = !f.readOnly && f.playlistType == "Sooloos";
        m["deletable"] = f.deletable;
        m["smart"] = f.playlistType == "Smart";
        m["service"] = at == playlistTypes().end() ? std::string() : at->second.second;
        m["inLibrary"] = true;
        m["readOnly"] = f.readOnly;
        m["playlistType"] = f.playlistType;
    } else {   // a mix's or a station's row; tags and genres have their name only
        subtitle = jstr(o, "subtitle");
        image = jstr(o, "image");
    }
    if (!i.row.empty())
        for (const Json &r : m_api.arcRows("queue"))
            if (jstr(r, "id") == i.row) {
                m["current"] = jbool(r, "current");
                m["partCount"] = 0;
                m["viewParts"] = false;
            }
    if (hint.contains("playlistItem"))
        m["inEditablePlaylist"] = f.playlistRowEditable = jbool(m_api.state().props.get("playlistInfo"), "editable");
    if (const Json &credited = jget(hint, "credited"); credited.is_array() && !credited.empty()) {
        f.artists.clear();
        for (const Json &a : credited)
            f.artists.push_back({jstr(a, "oid"), jstr(a, "name"), textOr(a, "key", jstr(a, "oid"))});
        f.artistsFromOpener = true;
    }
    f.hasStreamingService = streaming();
    m["title"] = title;
    m["subtitle"] = subtitle;
    m["image"] = image;
    m["libraryObject"] = f.libraryObject;
    m["localFiles"] = f.localFiles;
    m["contentService"] = f.contentService;

    Json menu = buildItemMenu(f);
    keepServed(menu, i.kind, jbool(m, "editable"));
    if (kind == "station")   // ARC can't change My Live Radio
        for (Json &q : menu["quick"])
            q["enabled"] = false;
    if (const Json d = download(i); !d.is_null())
        menu["entries"].push_back(d);
    Json &header = menu["header"];
    header["title"] = title;
    header["subtitle"] = subtitle;
    header["image"] = image;
    header["round"] = jbool(m, "round");
    menu["play"] = Json::array();
    if (kind != "queue" && f.context != "queue" && f.context != "nowPlaying") {
        PlayFacts p;
        p.kind = kind;
        p.fromHere = kind == "track" && (f.context == "albumTrack" || f.context == "playlistItem");
        p.fromHereCategory = !p.fromHere ? "" : f.context == "albumTrack" ? "tracks_in_album" : "tracks_in_playlist";
        p.firstIsShow = f.isShow;
        menu["play"] = playable(playButtons(m_api.controller().playActionLists(), p), kind, 1);
    }
    m["menu"] = menu;
    return m;
}

Json Menus::several(const std::string &kind, const std::vector<Item> &items, const Json &hint) const
{
    SelectionFacts f;
    f.kind = kind;
    f.context = jstr(hint, "context");
    f.smallscreen = jbool(hint, "smallscreen");
    f.tagOid = jstr(hint, "tagOid");
    f.browserSelection = jbool(hint, "browser") || f.context == "tracks" || f.context == "grid";
    f.firstIsShow = isShow(items.front().object);
    Json oids = Json::array();
    for (const Item &i : items) {
        f.oids.push_back(i.row.empty() ? i.id : i.row);
        oids.push_back(f.oids.back());
        const bool library = (i.type == "playlist" && (jstr(i.object, "type") == "roon" || jstr(i.object, "type") == "smart")) || jstr(i.object, "source") == "Local" || m_markers.has("library", i.type, i.id);
        f.libraryObjects += library;
        f.favorites += m_markers.has("favorite", i.type, i.id);
        f.banned += m_markers.has("banned", i.type, i.id);
        f.listenLater += m_markers.has("listenLater", i.type, i.id);
        f.localContent += Items::local(i.object);
        f.shows += isShow(i.object);
        f.blockedForAdd += !library && isShow(i.object);
        f.deletable += jbool(i.object, "canDelete");
    }
    f.hasStreamingService = streaming();
    f.playLists = m_api.controller().playActionLists();
    Json menu = buildSelectionMenu(f);
    keepServed(menu, kind);
    menu["play"] = playable(jget(menu, "play"), kind, items.size());
    return {{"kind", kind}, {"oids", oids}, {"count", items.size()}, {"title", jget(jget(menu, "header"), "title")}, {"menu", menu}};
}

Json Menus::queue(const Json &hint) const
{
    int previous = 0, upcoming = 0;
    bool after = false;
    for (const Json &r : m_api.arcRows("queue")) {
        const bool current = jbool(r, "current");
        previous += !after && !current;
        upcoming += after;
        after = after || current;
    }
    const Json &radio = m_api.state().props.get("radioInfo");
    QueueMenuFacts f;
    f.smallscreen = jbool(hint, "smallscreen");
    f.anyLibraryTrack = previous + upcoming + after > 0;
    f.supportsExplicitFilter = jbool(radio, "supportsExplicitFilter");
    f.explicitFilter = jbool(radio, "explicitFilter");
    f.supportsLibraryOnly = jbool(radio, "supportsLibraryOnly");
    f.libraryOnly = jbool(radio, "libraryOnly");
    f.streamingSignedIn = streaming();
    Json menu = buildQueueMenu(f);
    keepServed(menu, "queueAll");
    Json m = hint;
    m.update({{"kind", "queueAll"}, {"oid", "0"}, {"title", "Queue"}, {"previous", previous}, {"upcoming", upcoming}, {"menu", menu}});
    return m;
}

// Drawn while the selection changes, so only from what is here: no request to the Core.
void Menus::bar(const Json &a, Reply reply)
{
    static const std::set<std::string> browsers = {"albums", "tracks", "artists", "composers", "works", "history", "tags", "playlists", "playlist", "liveRadio"};
    static const std::set<std::string> views = {"albums", "tracks", "artists", "composers", "works", "history", "folder"};
    const std::string surface = jstr(a, "surface"), kind = jstr(a, "kind");
    const Json &hint = jget(a, "hint");
    const std::vector<Item> items = m_items.of(a);
    const int count = jhas(hint, "count") ? jint(hint, "count") : int(items.size());
    Json oids = Json::array();
    if (!jbool(a, "all"))
        oids = jget(a, "oids").is_array() ? a["oids"] : Json::array();
    Json bar = {{"surface", surface}, {"kind", kind}, {"oids", oids}, {"count", count},
                {"countText", std::format("{} {}", count, surface == "folder" ? "tracks selected" : "selected")}, {"selectAll", browsers.contains(surface)},
                {"selectMenu", {{{"id", "selectAll"}, {"label", "Select all"}}, {{"id", "selectNone"}, {"label", "Select none"}}}},
                {"play", Json::array()}, {"more", count > 0 && kind != "label"}};
    if (count > 0) {
        const std::string what = kind == "playlistItem" ? "track" : kind;
        bar["play"] = playable(selectionPlayActions(what, count, views.contains(surface), m_api.controller().playActionLists()), what, size_t(count));
    }
    const bool wide = !jbool(hint, "smallscreen");
    if (const Json &open = m_api.state().props.get("playlistInfo"); surface == "playlist" && wide && jbool(open, "editable"))
        bar["remove"] = {{"label", "Remove"}, {"confirmTitle", "Delete playlist items"}, {"buttons", "YESNO"},
                         {"confirmText", std::format("Are you sure you want to remove {} from the playlist {}?", count == 1 ? std::string("1 item") : std::format("{} items", count), jstr(open, "title"))}};
    const bool tags = surface == "tags";
    if ((tags || surface == "playlists") && wide && !items.empty()
        && std::all_of(items.begin(), items.end(), [tags](const Item &i) { return i.object.is_object() && (tags || jbool(i.object, "canDelete")); })) {
        const std::string noun = tags ? "tag" : "playlist", all = items.size() == 1 ? std::format("the {} \"{}\"", noun, items.front().title()) : std::format("{} {}s", items.size(), noun);
        bar["delete"] = {{"label", "Delete"}, {"enabled", true}, {"confirmTitle", std::format("Delete {} {}{}", items.size(), noun, items.size() == 1 ? "" : "s")},
                         {"confirmText", std::format("Are you sure you want to delete {}?{}", all, tags ? "" : "\n\nDeleting playlists cannot be undone.")},
                         {"buttons", tags ? "YESNO" : "DELETECANCEL"}, {"call", {{"method", tags ? "deleteTags" : "deletePlaylists"}, {"args", {{"oids", oids}}}}}};
    }
    m_api.controller().setSelectionBar(bar);
    reply(true, Json::object());
}

} // namespace arc::loomapi
