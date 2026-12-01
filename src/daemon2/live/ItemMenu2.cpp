// Roon's item menu as data. Sources (client 2.75 build 1728, ui.broox): add_menu's item list (matter.broo:4133,
// addmenu.broo:1595-1641 ShowAction), add_menu_show__* / add_menu__can_add_to_library / add_menu__is_any_local_content
// (addmenu.broo:197-940) and the data maps the pages pass to nav.menu(add_menu, ...). docs/ipc-protocol.md "Item menus".
#include "ItemMenu2.h"

#include <algorithm>
#include <map>
#include <set>

namespace loom::daemon2 {

using loom::base::Json;

namespace {

bool isOneOf(const std::string &s, std::initializer_list<const char *> l)
{
    for (const char *x : l)
        if (s == x)
            return true;
    return false;
}

Json call(const std::string &method, Json args)
{
    return Json{{"method", method}, {"args", std::move(args)}};
}

} // namespace

// The Core's IRecommendationList keys (Roon.Broker.Music.LibraryApi: new RecommendationList<...>(..., key)).
std::string recommendationListKey(const std::string &name)
{
    static const char *const keys[] = {"NewReleasesForYou", "GenreNewReleases", "PerformerNewReleases", "AlbumNewReleases",
                                       "PerformerRecommendedAlbums", "PerformerLatestAlbums", "PerformerAppearsOnAlbums"};
    for (const char *k : keys)
        if (name == k)
            return name;
    return {};
}

Json buildItemMenu(const MenuFacts &f)
{
    // The kind as Roon's data map holds it: a queue row is its track; a composer is a performer for the calls.
    const std::string k = f.kind == "queue" ? "track" : f.kind;
    const std::string ctx = f.context;
    const bool grid = ctx == "grid";   // Roon's browser selections (album / artist / composer grids)

    // The opener's flags (the nav.menu(add_menu, ...) maps).
    const bool hidefav = ctx == "albumTrack" || ctx == "queue" ? !f.smallscreen
                         : isOneOf(ctx, {"tracks", "folder", "artistPage", "credits"});
    const bool hidealbum = isOneOf(ctx, {"albumPage", "albumTrack", "tracks", "folder", "credits"});
    const bool hideartist = isOneOf(ctx, {"albumPage", "albumTrack", "tracks", "folder", "workPage"});
    const bool hidegotofolder = ctx == "folder";
    const bool showcredits = ctx == "albumTrack" && f.hasCredits;
    const bool showworklink = ctx == "albumTrack" || ctx == "credits";
    const bool artistPage = ctx == "artistPage";
    const bool showremovequeue = ctx == "queue" || f.kind == "queue";
    const bool showremovetag = !f.tagOid.empty();
    const bool showremoveplaylist = ctx == "playlistItem" && f.playlistRowEditable;

    const bool favKinds = isOneOf(k, {"track", "album", "artist", "composer", "work"});
    // add_menu_show__favorite: not every item is a favourite and every item is a library object (browser selections:
    // only the favourite count). add_menu_show__unfavorite: any item is a favourite.
    const bool showfav = !hidefav && favKinds && !f.favorite && f.libraryObject;
    const bool showunfav = !hidefav && favKinds && f.favorite;

    // add_menu__can_add_to_library && (channels || (has_streaming_service && !isanylocalcontent)).
    bool canAdd = false;
    if (k == "station") {
        canAdd = true;
    } else if (k == "album" || k == "track") {
        const bool blocked = (!f.libraryObject && f.libraryCopy) || f.isShow;
        canAdd = !blocked && f.hasStreamingService && !f.localFiles;
    }
    // add_menu_show__in_library: every item a library object (stations: IsInLibrary); performers, composers, works and
    // genres count as not in the library.
    const bool inLibrary = k == "station" ? f.stationInLibrary : (k == "album" || k == "track") && f.libraryObject;
    const bool showaddtoplaylist = !isOneOf(k, {"genre", "tag", "work", "station"}) && !f.isShow;
    const bool llKinds = isOneOf(k, {"artist", "composer", "album", "track"});
    const bool addLL = llKinds && !f.listenLater;
    const bool removeLL = llKinds && f.listenLater;
    const bool showaddtotag = isOneOf(k, {"tag", "genre"}) || (isOneOf(k, {"playlist", "artist", "composer", "album", "track", "work"})
                                                             && f.libraryObject);

    Json header{{"heart", showfav ? "favorite" : showunfav ? "unfavorite" : ""}};
    Json quick = Json::array();
    quick.push_back(Json{{"id", "library"}, {"label", inLibrary && canAdd ? "Remove from library" : "Add to library"},
                         {"enabled", canAdd}, {"selected", inLibrary && canAdd}});
    quick.push_back(Json{{"id", "playlist"}, {"label", "Add to playlist"}, {"enabled", showaddtoplaylist}, {"selected", false}});
    if (f.listenLaterOn)
        quick.push_back(Json{{"id", "listenLater"}, {"label", removeLL ? "Remove from Listen Later" : "Add to Listen Later"},
                             {"enabled", addLL || removeLL}, {"selected", false}});
    else
        quick.push_back(Json{{"id", "tag"}, {"label", "Add to tag"}, {"enabled", showaddtotag}, {"selected", false}});

    Json entries = Json::array();
    auto add = [&](const std::string &id, const std::string &label, Json extra = Json::object()) {
        Json e{{"id", id}, {"label", label}};
        for (auto it = extra.begin(); it != extra.end(); ++it)
            e[it.key()] = it.value();
        entries.push_back(std::move(e));
    };
    const std::string callKind = k == "composer" ? "artist" : k;
    // The track calls (lyrics, credits, share, folder) take the queue row's Track, the row's own calls the queue item.
    const std::string subjectOid = f.kind == "queue" && !f.trackOid.empty() ? f.trackOid : f.oid;
    const Json target{{"kind", f.kind}, {"oid", f.oid}};

    // 1. Add to tag (Listen Later on, link sharing off)
    if (f.listenLaterOn && !f.linkSharing && showaddtotag)
        add("addTag", "Add to tag");
    // 2. Share... (the link-sharing variant)
    const bool showshare = isOneOf(k, {"track", "album", "artist"}) && f.identified;
    if (f.linkSharing && showshare)
        add("shareLink", "Share...", {{"call", call("shareLink", Json{{"kind", callKind}, {"oid", subjectOid}})}});
    // 3. Remove from tag, 4. Remove from playlist
    if (showremovetag)
        add("removeFromTag", "Remove from tag");
    if (showremoveplaylist)
        add("removeFromPlaylist", "Remove from playlist");
    // 5. View lyrics..., 6. View credits...
    if (k == "track" && f.hasLyrics)
        add("lyrics", "View lyrics...", {{"call", call("trackAction", Json{{"oid", subjectOid}, {"action", "lyrics"}})}});
    if (k == "track" && showcredits)
        add("credits", "View credits...", {{"call", call("trackAction", Json{{"oid", subjectOid}, {"action", "credits"}})}});
    // 7. Go to album / Go to show (one track, recording or playlist row)
    if (!hidealbum && (k == "track" || k == "performance") && !f.albumKey.empty())
        add("goAlbum", f.albumIsShow ? "Go to show" : "Go to album", {{"open", Json{{"page", "album"}, {"key", f.albumKey}}}});
    // 8. Go to <name>: one entry per performer (albums from grids have none: Roon's selection path)
    if (!hideartist && (k == "track" || (k == "album" && !grid) || k == "work")) {
        size_t n = 0;
        for (const MenuArtist &a : f.artists) {
            if (a.oid.empty() || a.name.empty())
                continue;
            if (!f.artistsFromOpener && n == 3)
                break;
            ++n;
            Json open{{"page", "artist"}, {"oid", a.oid}};
            if (!a.key.empty())
                open["key"] = a.key;   // the PerformerId openArtist takes (it also takes {oid})
            add("goArtist", "Go to " + a.name, {{"open", open}});
        }
    }
    // 11. Go to composition
    if (k == "track" && showworklink && !f.workKey.empty())
        add("goWork", "Go to composition", {{"open", Json{{"page", "work"}, {"key", f.workKey}}}});
    // 12. View file info... / View TIDAL info... (desktop, a library track)
    if (!f.smallscreen && k == "track" && f.libraryObject) {
        const std::string label = f.contentService == "tidal"   ? "View TIDAL info..."
                                  : f.contentService == "qobuz" ? "View Qobuz info..."
                                  : f.contentService == "kkbox" ? "View KKBOX info..."
                                                                : "View file info...";
        add("fileInfo", label, {{"call", call("itemAction", Json{{"kind", f.kind}, {"oid", f.oid}, {"action", "fileInfo"}})}});
    }
    // 13. Share... (dialog variant)
    if (!f.linkSharing && showshare)
        add("share", "Share...", {{"call", call("shareLink", Json{{"kind", callKind}, {"oid", subjectOid}})}});
    // 14. Contribute Essentials: not offered by Loom.
    // 15. Export...
    const bool exportable = isOneOf(k, {"artist", "composer", "album", "track", "work", "playlist", "mix"})
                            || (k == "performance" && f.exportSupported);
    if (!f.smallscreen && exportable)
        add("export", "Export...", {{"call", call("itemExport", target)}});
    // 16. Go to folder... (one track or album of local files)
    if (f.folderBrowserSupported && !hidegotofolder && (k == "track" || k == "album") && f.localFiles && f.contentService.empty())
        add("goFolder", "Go to folder...", {{"call", call("goToFolder", Json{{"kind", k}, {"oid", subjectOid}})}});
    // 17. 18. View tracks / albums in library (artist page)
    if (artistPage && k == "artist") {
        add("viewTracks", "View tracks in library", {{"open", Json{{"page", "tracks"}, {"performer", f.oid}}}});
        add("viewAlbums", "View albums in library", {{"open", Json{{"page", "albums"}, {"performer", f.oid}}}});
    }
    // 19. Edit... (artists, composers and works have no editor in loomd: left out)
    bool edit = false;
    if (k == "track" || k == "album")
        edit = !f.smallscreen && f.libraryObject;
    else if (k == "playlist")
        edit = !f.readOnly || f.playlistType == "Smart";
    else if (k == "tag" || k == "genre")
        edit = true;
    else if (k == "station")
        edit = f.stationEditable;
    if (edit)
        add("edit", "Edit...");
    // 20. Improve this artist image...
    if (artistPage && k == "artist" && !f.roonPerformerId.empty())
        add("improveImage", "Improve this artist image...",
            {{"open", Json{{"url", "https://go.roonlabs.com/Roon/artdirector-artist/" + f.roonPerformerId}}}});
    // 21. 22. Essentials
    if (artistPage && k == "artist" && f.essentialsAvailable) {
        if (f.essentialsPopulated && !f.essentialsHidden)
            add("hideEssentials", "Hide Essentials for this artist",
                {{"call", call("essentialsHide", Json{{"hidden", true}, {"performer", f.oid}})}});
        if (f.essentialsHidden)
            add("showEssentials", "Show Essentials for this artist",
                {{"call", call("essentialsHide", Json{{"hidden", false}, {"performer", f.oid}})}});
    }
    // 23. Delete tag
    if (k == "tag")
        add("deleteTag", "Delete tag");
    // 24. Report Junk Content (staff bit)
    if (f.reportJunkBit && k == "album")
        add("reportJunk", "Report Junk Content", {{"call", call("reportJunk", Json{{"oid", f.oid}})}});
    // 25.-27. playlist operations
    const bool ownPlaylist = f.playlistType == "Sooloos" || f.playlistType == "Smart";
    if (k == "playlist" && f.playlistParameters && ownPlaylist)
        add("move", "Move...");
    if (k == "playlist" && f.playlistParameters)
        add("copy", "Copy...");
    if (k == "playlist" && !f.playlistParameters && f.readOnly)
        add("saveLocal", "Save a local copy");
    // 28. Save daily mix
    if (k == "mix")
        add("saveMix", "Save daily mix", {{"call", call("saveDailyMix", Json{{"oid", f.oid}})}});
    // 29. Delete playlist
    if (k == "playlist" && f.deletable)
        add("deletePlaylist", "Delete playlist");
    // 30. Remove from queue
    if (showremovequeue && f.kind == "queue")
        add("removeQueue", "Remove from queue",
            {{"call", call("itemAction", Json{{"kind", "queue"}, {"oid", f.oid}, {"action", "remove"}})}});
    // 31. Dismiss from this list (albums only: the Core's DismissRecommendations takes AlbumLite objects).
    if (!f.dismissList.empty() && k == "album")
        add("dismiss", "Dismiss from this list",
            {{"call", call("dismissRecommendations", Json{{"list", f.dismissList}, {"oids", Json::array({f.oid})}})}});
    // 32. Ban / Unban
    if (f.supportsGlobalBans && favKinds) {
        const std::string noun = k == "album" && f.isShow ? "show" : k;
        add(f.banned ? "unban" : "ban", (f.banned ? "Unban this " : "Ban this ") + noun,
            {{"call", call("itemAction", Json{{"kind", f.kind == "queue" ? "queue" : callKind}, {"oid", f.oid},
                                              {"action", f.banned ? "unban" : "ban"}})}});
    }
    // 33. Add to tag at the bottom (Listen Later on, link sharing on)
    if (f.listenLaterOn && f.linkSharing && showaddtotag)
        add("addTag", "Add to tag");

    return Json{{"header", header}, {"quick", quick}, {"entries", entries}};
}

// queue_add_menu: "Add to a playlist..." (always), "Add to tag..." (showaddtotag), "Export..." (not smallscreen, not iOS /
// Android), then the Roon Radio entries, which this menu shows only on a phone layout (Gsmallscreen; on the desktop they are
// the radio panel's own ⋮, radio_add_menu). Each of the first three opens Roon's queue picker (dialog_queue_picker, addtype
// Playlist / Tag / Export) before the playlist picker, the tag picker or the export dialog.
Json buildQueueMenu(const QueueMenuFacts &f)
{
    Json entries = Json::array();
    entries.push_back(Json{{"id", "queuePlaylist"}, {"label", "Add to a playlist..."}, {"picker", "queueScope"}});
    if (f.anyLibraryTrack)
        entries.push_back(Json{{"id", "queueTag"}, {"label", "Add to tag..."}, {"picker", "queueScope"}});
    if (!f.smallscreen)
        entries.push_back(Json{{"id", "queueExport"}, {"label", "Export..."}, {"picker", "queueScope"},
                               {"copyToFolder", f.anyExportSupported}});
    if (f.smallscreen) {
        // Switches: visible on the phone layout, sensitive when the Swim session supports them, checked = the current value.
        entries.push_back(Json{{"id", "radioExplicitFilter"}, {"label", "Filter explicit content in Roon Radio"}, {"checkable", true},
                               {"checked", f.explicitFilter}, {"enabled", f.supportsExplicitFilter},
                               {"call", Json{{"method", "setRadioExplicitFilter"}, {"args", Json{{"on", !f.explicitFilter}}}}}});
        if (f.streamingSignedIn)
            entries.push_back(Json{{"id", "radioLibraryOnly"}, {"label", "Limit Roon Radio to library"}, {"checkable", true},
                                   {"checked", f.libraryOnly}, {"enabled", f.supportsLibraryOnly},
                                   {"call", Json{{"method", "setRadioLibraryOnly"}, {"args", Json{{"on", !f.libraryOnly}}}}}});
        if (!f.debugId.empty())
            entries.push_back(Json{{"id", "radioDebugId"}, {"label", "Copy Roon Radio Debug ID"}, {"copy", f.debugId}});
    }
    Json header{{"title", "Queue"}, {"subtitle", ""}, {"image", ""}, {"round", false}, {"heart", ""}};
    return Json{{"header", header}, {"quick", Json::array()}, {"entries", entries}};
}

// add_menu's header for several objects (header_objectcount + header_type): "1 album" / "N albums", shows, ...
std::string selectionCountText(const std::string &kind, int count, bool shows)
{
    static const std::map<std::string, std::pair<std::string, std::string>> nouns = {
        {"track", {"track", "tracks"}},         {"album", {"album", "albums"}},
        {"artist", {"artist", "artists"}},      {"composer", {"composer", "composers"}},
        {"work", {"composition", "compositions"}}, {"performance", {"recording", "recordings"}},
        {"playlist", {"playlist", "playlists"}}, {"mix", {"mix", "mixes"}},
        {"tag", {"tag", "tags"}},               {"genre", {"genre", "genres"}},
        {"station", {"live radio station", "live radio stations"}}};
    std::pair<std::string, std::string> n{"item", "items"};
    if (kind == "album" && shows)
        n = {"show", "shows"};
    else if (const auto it = nouns.find(kind); it != nouns.end())
        n = it->second;
    return count == 1 ? "1 " + n.first : std::to_string(count) + " " + n.second;
}

// Goverrides_validitems (Settings > Play actions): per category the buttons shown by default (`items`) and the ones the
// user may switch on (`validitems`); play_button_logic picks the category from the data map and then removes start_radio
// for every browser selection and for lists of more than one item (and play_now for anything but one live radio station).
Json selectionPlayActions(const std::string &kind, int count, bool browserSelection)
{
    using L = std::vector<const char *>;
    struct Category {
        L items, valid;
    };
    static const std::map<std::string, Category> categories = {
        {"track", {{"play_now", "add_next", "add_to_queue", "start_radio"}, {"play_now", "add_next", "add_to_queue", "start_radio"}}},
        {"album", {{"play_now", "add_next", "add_to_queue", "start_radio"},
                   {"shuffle_play", "play_now", "add_next", "add_to_queue", "start_radio"}}},
        {"artist", {{"play_now", "start_radio"}, {"shuffle_play", "play_now", "start_radio"}}},
        {"composer", {{"play_now", "start_radio"}, {"shuffle_play", "play_now", "start_radio"}}},
        {"work", {{"play_now", "add_next", "add_to_queue"}, {"shuffle_play", "play_now", "add_next", "add_to_queue"}}},
        {"playlist", {{"play_now", "shuffle_play", "add_next", "add_to_queue", "start_radio"},
                      {"shuffle_play", "play_now", "add_next", "add_to_queue"}}},
        {"tag", {{"shuffle_play"}, {"shuffle_play"}}},
    };
    static const std::map<std::string, std::pair<std::string, std::string>> buttons = {
        {"play_now", {"now", "Play now"}},  {"add_next", {"next", "Add next"}}, {"add_to_queue", {"queue", "Queue"}},
        {"shuffle_play", {"shuffle", "Shuffle"}}, {"start_radio", {"radio", "Start radio"}}};
    const auto it = categories.find(kind);
    Json out = Json::array();
    if (it == categories.end())
        return out;
    // play_button_logic drops start_radio for: (artist or composer browser selections of more than one), every other browser
    // selection (albums, tracks, works, history, folders, tags), a composers or works list, and any list of more than one.
    const bool noRadio = count > 1 || (kind == "artist" ? false : kind == "composer" ? !browserSelection : browserSelection);
    auto allowed = [&](const char *b) {
        if (noRadio && std::string(b) == "start_radio")
            return false;
        return std::find_if(it->second.valid.begin(), it->second.valid.end(), [b](const char *v) { return std::string(v) == b; })
               != it->second.valid.end();
    };
    std::set<std::string> seen;
    for (const char *b : it->second.items)
        if (allowed(b) && seen.insert(b).second)
            out.push_back(Json{{"how", buttons.at(b).first}, {"label", buttons.at(b).second}, {"default", true}});
    for (const char *b : it->second.valid)
        if (allowed(b) && seen.insert(b).second)
            out.push_back(Json{{"how", buttons.at(b).first}, {"label", buttons.at(b).second}, {"default", false}});
    return out;
}

Json buildSelectionMenu(const SelectionFacts &f)
{
    const std::string &k = f.kind;
    const int n = int(f.oids.size());
    Json oids = Json::array();
    for (const std::string &o : f.oids)
        oids.push_back(o);
    const Json target{{"kind", k}, {"oids", oids}};
    auto call = [](const std::string &method, Json args) { return Json{{"method", method}, {"args", std::move(args)}}; };

    const bool favKinds = isOneOf(k, {"track", "album", "artist", "composer", "work"});
    const bool allLibrary = f.libraryObjects == n;
    // add_menu_show__favorite: not every item a favourite and none outside the library; __unfavorite: any favourite.
    // Selections pass no hidefav (get_selection_data), so the heart shows on the desktop too.
    const bool showfav = favKinds && f.favorites != n && allLibrary;
    const bool showunfav = favKinds && f.favorites > 0;
    // can_add_to_library: no item blocked; && (has a streaming service && no local content). in_library: every item a
    // library object.
    const bool tracksOrAlbums = k == "track" || k == "album";
    const bool canAdd = tracksOrAlbums && f.blockedForAdd == 0 && f.hasStreamingService && f.localContent == 0;
    const bool inLibrary = tracksOrAlbums && allLibrary;
    const bool showaddtoplaylist = !isOneOf(k, {"genre", "tag", "work", "station"}) && f.shows == 0;
    const bool llKinds = isOneOf(k, {"artist", "composer", "album", "track"});
    const bool addLL = llKinds && f.listenLater != n;
    const bool removeLL = llKinds && f.listenLater == n;
    const bool showaddtotag = isOneOf(k, {"tag", "genre"}) || (isOneOf(k, {"playlist", "artist", "composer", "album", "track", "work"})
                                                             && f.libraryObjects > 0);

    Json header{{"title", selectionCountText(k, n, f.firstIsShow)}, {"subtitle", ""}, {"image", ""}, {"round", false},
                {"heart", showfav ? "favorite" : showunfav ? "unfavorite" : ""}, {"count", n}};
    Json quick = Json::array();
    quick.push_back(Json{{"id", "library"}, {"label", inLibrary && canAdd ? "Remove from library" : "Add to library"},
                         {"enabled", canAdd}, {"selected", inLibrary && canAdd},
                         {"call", inLibrary && canAdd ? call("previewDelete", target)
                                                      : call("itemAction", Json{{"kind", k}, {"oids", oids}, {"action", "addLibrary"}})}});
    quick.push_back(Json{{"id", "playlist"}, {"label", "Add to playlist"}, {"enabled", showaddtoplaylist}, {"selected", false}});
    if (f.listenLaterOn)
        quick.push_back(Json{{"id", "listenLater"}, {"label", removeLL ? "Remove from Listen Later" : "Add to Listen Later"},
                             {"enabled", addLL || removeLL}, {"selected", false},
                             {"call", call("itemAction", Json{{"kind", k}, {"oids", oids},
                                                              {"action", removeLL ? "removeListenLater" : "listenLater"}})}});
    else
        quick.push_back(Json{{"id", "tag"}, {"label", "Add to tag"}, {"enabled", showaddtotag}, {"selected", false}});

    Json entries = Json::array();
    auto add = [&](const std::string &id, const std::string &label, Json extra = Json::object()) {
        Json e{{"id", id}, {"label", label}};
        for (auto it = extra.begin(); it != extra.end(); ++it)
            e[it.key()] = it.value();
        entries.push_back(std::move(e));
    };
    // 1. Add to tag (Listen Later on, link sharing off): the picker is loadTagsFor {kind, oids}.
    if (f.listenLaterOn && !f.linkSharing && showaddtotag)
        add("addTag", "Add to tag", {{"tagTarget", target}});
    // 2. Share (link sharing) and 13. Share...: exactly one item; 5.-11. lyrics, credits, Go to ...: exactly one item.
    // 3. Remove from tag
    if (!f.tagOid.empty())
        add("removeFromTag", "Remove from tag", {{"tagTarget", target}});
    // 12. View file info... (not a phone layout; 80 tracks or fewer; any library track)
    if (!f.smallscreen && k == "track" && n <= 80 && f.libraryObjects > 0) {
        const std::string label = f.commonService == "tidal"   ? "View TIDAL info..."
                                  : f.commonService == "qobuz" ? "View Qobuz info..."
                                  : f.commonService == "kkbox" ? "View KKBOX info..."
                                                               : "View file info...";
        add("fileInfo", label, {{"call", call("itemAction", Json{{"kind", k}, {"oids", oids}, {"action", "fileInfo"}})}});
    }
    // 15. Export... (spreadsheet / Soundiiz / files): every list kind but tags and genres
    if (!f.smallscreen && isOneOf(k, {"artist", "composer", "album", "track", "work", "playlist"}))
        add("export", "Export...", {{"call", call("itemExport", target)}});
    // 19. Edit...: tracks and albums of the library (any number; Roon's multi editor), the rest only one at a time.
    if (tracksOrAlbums && !f.smallscreen && allLibrary)
        add("edit", "Edit...", {{"call", call("editLoad", target)}});
    // 23. Delete tag (every tag of the list)
    if (k == "tag")
        add("deleteTag", "Delete tag", {{"call", call("deleteTags", Json{{"oids", oids}})}, {"confirm", true}});
    // 29. Delete playlist: every playlist deletable
    if (k == "playlist" && f.deletable == n)
        add("deletePlaylist", "Delete playlist", {{"call", call("deletePlaylists", Json{{"oids", oids}})}, {"confirm", true}});
    // 32. Ban N <kind>s / Unban N <kind>s: Ban while not every item is banned, Unban when all are.
    if (f.supportsGlobalBans && favKinds) {
        const std::string noun = selectionCountText(k == "work" ? std::string("work") : k, n, f.firstIsShow);
        // Roon's ban texts say "works" (not "compositions") and "shows" for shows.
        std::string what = noun;
        if (k == "work")
            what = std::to_string(n) + " works";
        const bool unban = f.banned == n;
        add(unban ? "unban" : "ban", (unban ? "Unban " : "Ban ") + what,
            {{"call", call("itemAction", Json{{"kind", k == "composer" ? std::string("artist") : k}, {"oids", oids},
                                              {"action", unban ? "unban" : "ban"}})}});
    }
    // 33. Add to tag at the bottom (Listen Later on, link sharing on)
    if (f.listenLaterOn && f.linkSharing && showaddtotag)
        add("addTag", "Add to tag", {{"tagTarget", target}});

    return Json{{"header", header}, {"quick", quick}, {"entries", entries},
                {"play", selectionPlayActions(k, n, f.browserSelection)}};
}

} // namespace loom::daemon2
