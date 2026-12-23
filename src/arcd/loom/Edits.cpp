#include "Edits.h"

#include "Rows.h"

#include "daemon2/live/ItemMenu2.h"

#include "base/Strings.h"
#include "base/Unicode.h"

#include <algorithm>
#include <format>
#include <map>
#include <regex>
#include <set>

namespace arc::loomapi {

using namespace loom::base;

namespace {
Json refsOf(const std::vector<Item> &items)
{
    Json out = Json::array();
    for (const Item &i : items)
        out.push_back({{"objectType", i.type}, {"objectId", i.id}});
    return out;
}

std::vector<Play::Item> playItems(const std::vector<Item> &items)
{
    std::vector<Play::Item> out;
    for (const Item &i : items)
        if (i.tracks.empty())
            out.emplace_back(i.kind, i.id);
        else
            for (const std::string &t : i.tracks)
                out.emplace_back("track", t);
    return out;
}

Json trackIdsOf(const Json &tracks, bool once)
{
    std::set<std::string> seen;
    Json out = Json::array();
    for (const Json &t : tracks)
        if (const std::string id = jstr(t, "trackId"); !once || seen.insert(id).second)
            out.push_back(id);
    return out;
}

std::string counted(size_t n, const std::string &one, const std::string &many) { return n == 1 ? "1 " + one : std::format("{} {}", n, many); }
} // namespace

Edits::Edits(LoomApi &api, Items &items, Lists &lists, Markers &markers, Play &play)
    : m_api(api), m_items(items), m_lists(lists), m_markers(markers), m_play(play)
{
    itemCalls();
    tagCalls();
    playlistCalls();
    deleteCalls();
}

std::string Edits::what(const std::vector<Item> &items)
{
    if (items.size() == 1)
        return items.front().title();
    return items.empty() ? std::string() : loom::daemon2::selectionCountText(items.front().kind, int(items.size()), false);
}

void Edits::send(const Json &mutations, const std::string &said, Reply reply)
{
    m_api.native("addMutations", {{"mutations", mutations}}, [this, said, reply, g = m_life.guard()](bool ok, const Json &r) {
        if (g && ok && !said.empty())
            say(said);
        reply(ok, ok ? Json::object() : r);
    });
}

void Edits::reopen(const std::string &playlist)
{
    m_api.native("sync", Json::object(), [this, playlist, g = m_life.guard()](bool ok, const Json &) {
        if (g && ok && jstr(m_api.state().props.get("playlistInfo"), "oid") == playlist)
            m_api.dispatch("openPlaylist", {{"oid", playlist}}, [](bool, const Json &) {});
    });
}

// ---- one item, or a selection -------------------------------------------------------------------------------------

void Edits::itemCalls()
{
    const auto on = [this](const char *name, std::function<void(const Json &, Reply)> fn) {
        m_api.on(name, [this, fn](const Json &a, Reply reply) { fn(a, m_api.told(std::move(reply))); });
    };
    on("itemAction", [this](const Json &a, Reply reply) { action(a, std::move(reply)); });
    on("trackAction", [this](const Json &a, Reply reply) {
        if (jstr(a, "action") == "menu")
            return m_api.dispatch("itemMenu", {{"kind", "track"}, {"oid", jget(a, "oid")}}, reply);
        action({{"kind", "track"}, {"oid", jget(a, "oid")}, {"action", jget(a, "action")}}, std::move(reply));
    });
    on("albumAction", [this](const Json &a, Reply reply) {
        action({{"kind", "album"}, {"oid", jget(m_api.state().props.get("album"), "key")}, {"action", jget(a, "action")}}, std::move(reply));
    });
    on("playSelection", [this](const Json &a, Reply reply) {
        const std::vector<Item> items = m_items.of(a);
        if (items.empty() || items.front().id.empty())
            return reply(false, "Nothing selected.");
        play(items, textOr(a, "how", "now"), std::move(reply));
    });
    on("albumRating", [this](const Json &a, Reply reply) {   // half stars; none takes the profile's rating away
        Json args = a;
        args["kind"] = "album";
        const std::vector<Item> albums = m_items.of(args);
        if (albums.empty() || albums.front().id.empty())
            return reply(false, "The album is still loading.");
        const int stars = jbool(a, "clear") ? 0 : std::clamp(jint(a, "stars"), 0, 10);
        send(Json::array({Json {{"mutationType", "albumRating"}, {"albumId", albums.front().id}, {"profileId", m_api.arc("profileId")}, {"rating", stars ? Json(stars) : Json()}}}), {}, std::move(reply));
    });

    on("removeListenLater", [this](const Json &a, Reply reply) {
        std::string type = jstr(a, "kind"), id = textOr(a, "itemOid", jstr(a, "oid"));
        type = type == "work" ? "composition" : type == "composer" ? "artist" : type;
        for (const Json &l : m_api.arcRows("listenLater"))
            if (type.empty() && jstr(l, "objectId") == id)
                type = jstr(l, "objectType");
        if (type.empty() || id.empty())
            return reply(false, "That isn't in Listen Later any more.");
        const std::string title = jstr(a, "title");
        m_api.native("setListenLater", {{"objectType", type}, {"objectId", id}, {"on", false}}, [this, title, reply, g = m_life.guard()](bool ok, const Json &r) {
            if (g && ok)
                say(title.empty() ? "Removed from Listen Later." : std::format("Removed {} from Listen Later.", title));
            reply(ok, r);
        });
    });
    on("listenLaterMarkAllUnplayed", [this](const Json &, Reply reply) { m_api.native("listenLaterBulk", {{"action", "markAllUnplayed"}}, std::move(reply)); });
    const auto change = [this](const std::function<bool(const Json &)> &wanted, bool on, Reply reply) {
        Json out = Json::array();
        for (const Json &l : m_api.arcRows("listenLater"))
            if (wanted(l))
                out.push_back({{"mutationType", on ? "addListenLaterItem" : "removeListenLaterItem"}, {"objectType", jget(l, "objectType")}, {"objectId", jget(l, "objectId")},
                               {"profileId", m_api.arc("profileId")}});
        send(out, {}, std::move(reply));
    };
    on("listenLaterClearPlayed", [change](const Json &, Reply reply) { change([](const Json &l) { return jstr(l, "status") == "played"; }, false, std::move(reply)); });
    on("listenLaterSetState", [change](const Json &a, Reply reply) {
        const std::string state = jstr(a, "state");
        if (state == "played")
            return reply(false, "ARC can't mark an item as played.");
        const auto ids = jstringList(jget(a, "items"));
        change([&ids](const Json &l) { return std::find(ids.begin(), ids.end(), jstr(l, "objectId")) != ids.end(); }, state == "unplayed", std::move(reply));
    });

    on("shareLink", [this](const Json &a, Reply reply) {
        const std::vector<Item> items = m_items.of(a);
        const uint64_t seq = ++m_shareSeq;
        const std::string id = items.empty() ? std::string() : items.front().id;
        const auto show = [this, kind = jstr(a, "kind"), id](bool loading, const std::string &url) {
            m_api.state().props.set("shareLink", {{"kind", kind}, {"oid", id}, {"loading", loading}, {"url", url}, {"failed", !loading && url.empty()}});
        };
        if (id.empty() || (items.front().type != "album" && items.front().type != "track")) {
            show(false, {});
            return reply(false, "Roon ARC makes links to albums and tracks only.");
        }
        show(true, {});
        m_api.native("shareLink", {{"objectId", id}}, [this, seq, show, reply, g = m_life.guard()](bool ok, const Json &r) {
            if (g && seq == m_shareSeq)
                show(false, ok ? jstr(r, "url") : std::string());
            reply(ok, ok ? r : Json("Your Roon Server didn't make a link."));
        });
    });
}

void Edits::action(const Json &a, Reply reply)
{
    const std::string kind = jstr(a, "kind"), action = jstr(a, "action");
    const Json args = jget(a, "args").is_object() ? a["args"] : Json::object();
    if (kind == "queue" && (action == "playNow" || action == "playFromHere" || action == "remove"))
        return queueRow(jstr(a, "oid"), action, std::move(reply));
    Json named = a;
    if (kind == "queueAll")
        named["scope"] = jget(args, "scope");
    std::vector<Item> items = m_items.of(named);
    const std::string type = items.empty() ? std::string() : items.front().type;
    const bool media = type == "album" || type == "track" || type == "artist" || type == "composition";
    const auto then = [&](std::function<void(std::vector<Item>)> fn) {
        // More than one is only counted in what is said, so nothing has to be read for it.
        if (items.size() > 1 && action != "addLibrary")
            return fn(std::move(items));
        m_items.read(std::move(items), reply, std::move(fn));
    };
    if (items.empty())
        return reply(false, kind == "queue" ? "That queue item isn't loaded any more." : kind == "queueAll" ? "Nothing to add." : "That isn't loaded any more; open it again.");

    if (static const std::set<std::string> plays = {"now", "next", "queue", "shuffle", "radio"}; plays.contains(action))
        return play(items, action, std::move(reply));
    if (type == "track" && action.ends_with("FromHere")) {   // from the menu of a row: the rest of the album or playlist it's on
        const Json &menu = m_api.state().props.get("trackMenu"), &album = m_api.state().props.get("album");
        const std::string id = items.front().id;
        if (jstr(menu, "oid") == id && jstr(menu, "context") == "playlistItem" && !jstr(menu, "playlistItem").empty())
            return m_api.dispatch("playPlaylist", {{"from", jget(menu, "playlistItem")}, {"how", action}}, std::move(reply));
        const Json &tracks = jget(album, "tracks");
        for (int i = 0; i < int(tracks.size()); ++i)
            if (jstr(tracks[size_t(i)], "oid") == id)
                return m_api.dispatch("playAlbumTrack", {{"index", i}, {"how", action}}, std::move(reply));
        return play(items, action.substr(0, action.size() - 8), std::move(reply));   // the page is gone: only that track
    }
    if (media && (action == "favorite" || action == "unfavorite" || action == "ban" || action == "unban"))
        return then([this, action, reply](std::vector<Item> list) { mark(list, action, reply); });
    if (media && (action == "listenLater" || action == "removeListenLater"))
        return then([this, action, reply](std::vector<Item> list) { listenLater(list, action == "listenLater", reply); });
    if (action == "addLibrary" && (type == "album" || type == "track"))
        return then([this, reply](std::vector<Item> list) { library(std::move(list), reply); });
    if ((action == "lyrics" || action == "credits") && type == "track")
        return then([this, action, reply](std::vector<Item> list) { sheet(list.front(), action, reply); });
    if (action == "playlist" || action == "newPlaylist")
        return then([this, action, args, reply](std::vector<Item> list) { toPlaylist(list, args, action == "newPlaylist", reply); });
    if (action == "removeFromPlaylist")
        return then([this, args, reply](std::vector<Item> list) { removeFromOpen({jstr(args, "item")}, std::format("Removed {} from the playlist.", what(list)), reply); });
    if (type == "playlist") {
        const std::string name = trimmed(jstr(args, "name")), id = items.front().id;
        if (action == "rename")
            return m_api.dispatch("renamePlaylist", {{"oid", id}, {"name", name}}, std::move(reply));
        if (action == "delete")
            return m_api.dispatch("deletePlaylist", {{"oid", id}}, std::move(reply));
        if (action == "copy")
            return m_api.dispatch("copyPlaylistToFolder", {{"oid", id}, {"name", name}}, std::move(reply));
    }
    m_api.notInArc("itemAction " + type + " " + action, reply);
}

void Edits::play(const std::vector<Item> &items, const std::string &how, Reply reply)
{
    std::string kind = items.front().kind;
    std::vector<std::string> ids;
    for (const Item &i : items)
        if (i.tracks.empty() || how == "radio")
            ids.push_back(i.id);
        else   // a recording: all of its tracks
            ids.insert(ids.end(), i.tracks.begin(), i.tracks.end());
    if (!items.front().tracks.empty())
        kind = "track";
    m_play.play(kind, ids, how, std::move(reply));
}

// A heart takes a ban away and the other way round, as Roon's one state for both does.
void Edits::mark(const std::vector<Item> &items, const std::string &action, Reply reply)
{
    const std::string marker = action == "favorite" || action == "unfavorite" ? "favorite" : "banned", other = marker == "favorite" ? "banned" : "favorite";
    const bool on = action == "favorite" || action == "ban";
    Json out = Json::array();
    const auto add = [&](const Item &i, bool set, const std::string &m) {
        out.push_back({{"mutationType", set ? "addMarker" : "removeMarker"}, {"objectType", i.type}, {"objectId", i.id}, {"marker", m}, {"profileId", m_api.arc("profileId")}});
    };
    for (const Item &i : items) {
        if (on && m_markers.has(other, i.type, i.id))
            add(i, false, other);
        if (on != m_markers.has(marker, i.type, i.id))
            add(i, on, marker);
    }
    const std::string of = what(items);
    send(out, action == "favorite" ? std::format("Added {} to favourites.", of) : action == "unfavorite" ? std::format("Removed {} from favourites.", of)
              : on ? std::format("Banned {}.", of) : std::format("Unbanned {}.", of), std::move(reply));
}

void Edits::listenLater(const std::vector<Item> &items, bool on, Reply reply)
{
    Json out = Json::array();
    for (const Item &i : items)
        out.push_back({{"mutationType", on ? "addListenLaterItem" : "removeListenLaterItem"}, {"objectType", i.type}, {"objectId", i.id}, {"profileId", m_api.arc("profileId")}});
    send(out, on ? std::format("Added {} to Listen Later.", what(items)) : std::format("Removed {} from Listen Later.", what(items)), std::move(reply));
}

void Edits::library(std::vector<Item> items, Reply reply)
{
    std::erase_if(items, [this](const Item &i) { return jstr(i.object, "source") == "Local" || m_markers.has("library", i.type, i.id); });
    if (items.empty())
        return reply(true, Json::object());
    Json out = Json::array();
    for (const Item &i : items)
        out.push_back({{"mutationType", "addMarker"}, {"objectType", i.type}, {"objectId", i.id}, {"marker", "library"}, {"profileId", m_api.arc("profileId")}});
    send(out, std::format("Adding {} to your library.", what(items)), std::move(reply));
}

void Edits::queueRow(const std::string &id, const std::string &action, Reply reply)
{
    if (action == "remove")
        return m_api.native("removeQueueRows", {{"ids", {id}}}, std::move(reply));
    std::string current;
    for (const Json &r : m_api.arcRows("queue"))
        if (jbool(r, "current"))
            current = jstr(r, "id");
    // Play this now: only that row jumps the queue, what was next stays next.
    if (action == "playNow" && !current.empty() && current != id)
        return m_api.native("moveQueueRows", {{"ids", {id}}, {"relativeTo", current}, {"where", "after"}}, [this, id, reply, g = m_life.guard()](bool ok, const Json &r) {
            if (g && ok)
                return m_api.native("jumpToRow", {{"id", id}}, reply);
            reply(ok, r);
        });
    m_api.native("jumpToRow", {{"id", id}}, std::move(reply));
}

void Edits::sheet(const Item &track, const std::string &kind, Reply reply)
{
    const uint64_t seq = ++m_sheetSeq;
    const Json &o = track.object, &album = jget(o, "album");
    if (kind == "credits") {
        // The open album's own credits are the full ones; the object has the main people.
        const Json &page = m_api.arc("page:album"), &frags = jget(page, "fragments");
        Json credits = jget(o, "credits"), rows = Json::array(), release = Json::array();
        for (const Json &t : jget(jget(frags, "page.album.tracks"), "tracks"))
            if (jstr(t, "trackId") == track.id && !jget(t, "credits").empty())
                credits = t["credits"];
        for (const Json &c : credits) {
            Json row = person(jget(c, "artist"));
            if (jstr(row, "name").empty())
                continue;
            const bool production = jstr(c, "type") == "Production";
            row["role"] = textOr(jget(c, "localizedRole"), "name", jstr(c, "role"));
            row["type"] = jget(c, "type");
            row["section"] = production ? "Production" : "Composers and performers";
            rows.push_back(std::move(row));
        }
        if (const Json &open = m_api.state().props.get("album"); jstr(open, "key") == jstr(album, "albumId")) {
            for (const std::string &l : jstringList(jget(open, "labels")))
                release.push_back({{"role", "Label"}, {"name", l}, {"label", true}});
            for (const auto &[field, role] : std::vector<std::pair<const char *, const char *>> {{"productCode", "Product code"}, {"catalogNumber", "Catalog number"}})
                if (const std::string v = jstr(open, field); !v.empty())
                    release.push_back({{"role", role}, {"name", v}});
        }
        m_api.controller().setTrackSheet({{"kind", "credits"}, {"title", track.title()}, {"credits", rows}, {"albumKey", jget(album, "albumId")}, {"albumTitle", jget(album, "title")},
                                          {"releaseInformation", release}, {"mainPerformers", jget(creditsOf(o), "mainPerformers")}});
        return reply(true, Json::object());
    }
    // As ARC: the track says what it has; for one without lyrics the Core isn't asked (it may answer with an error).
    const bool plain = jbool(o, "hasLyrics");
    const auto none = [this, title = track.title(), reply] {
        say(std::format("Roon has no lyrics for {}.", title));
        reply(true, Json::object());
    };
    if (!plain && !jbool(o, "hasLRC"))
        return none();
    m_api.native("lyrics", {{"trackId", track.id}, {"lrc", !plain}}, [this, seq, plain, title = track.title(), reply, none, g = m_life.guard()](bool ok, const Json &r) {
        if (!g || seq != m_sheetSeq)
            return reply(true, Json::object());
        if (!ok)
            return reply(false, "There was a problem loading lyrics. Try again later.");
        static const std::regex stamp(R"(\[[0-9:.]+\])");
        const std::string text = plain ? jstr(r, "text") : trimmed(std::regex_replace(jstr(r, "lrcText"), stamp, ""));
        if (text.empty())
            return none();
        const std::string author = jstr(r, "author"), publisher = jstr(r, "publisher");
        m_api.controller().setTrackSheet({{"kind", "lyrics"}, {"title", title}, {"text", text}, {"footer", author}, {"author", author}, {"publisher", publisher},
                                          {"byline", author.empty() ? author : "-" + author + (publisher.empty() ? publisher : " (" + publisher + ")")},
                                          {"licensedBy", "Lyrics Licensed & Provided by LyricFind"}, {"licenseUrl", "http://www.lyricfind.com"}});
        reply(true, Json::object());
    });
}

// ---- tags ---------------------------------------------------------------------------------------------------------

void Edits::tagCalls()
{
    const auto on = [this](const char *name, std::function<void(const Json &, Reply)> fn) {
        m_api.on(name, [this, fn](const Json &a, Reply reply) { fn(a, m_api.told(std::move(reply))); });
    };
    m_api.on("loadTags", [this](const Json &, Reply reply) {
        m_lists.setTagTarget({});
        reply(true, Json::object());
    });
    on("loadTagsFor", [this](const Json &a, Reply reply) {
        std::vector<Item> items = m_items.of(a);
        if (jstr(a, "kind") == "queueAll" && items.empty())
            return reply(false, "Nothing to tag.");
        if (items.empty() || items.front().id.empty())
            return reply(false, "That isn't loaded any more; open it again.");
        if (items.front().type.empty() || items.front().kind == "performance")
            return reply(false, "Roon can't tag that.");
        m_lists.setTagTarget(refsOf(items));
        reply(true, Json::object());
    });
    const auto tag = [this](const Json &a, Reply reply) {
        const std::string id = jstr(a, "tag");
        Json targets = m_lists.tagTarget();
        for (size_t i = targets.size(); i-- > 0;)   // a tag never holds itself
            if (jstr(targets[i], "objectType") == "tag" && jstr(targets[i], "objectId") == id)
                targets.erase(i);
        if (id.empty() || targets.empty())
            return reply(true, Json::object());
        m_api.native("editTag", {{"tagId", id}, {jbool(a, "on") ? "add" : "remove", targets}}, std::move(reply));
    };
    for (const char *name : {"tagItem", "tagAlbum", "tagTarget"})
        on(name, tag);
    on("createTag", [this](const Json &a, Reply reply) {
        const std::string name = trimmed(jstr(a, "name"));
        if (name.empty())
            return reply(false, "Enter a valid name");
        for (const Json &t : m_api.controller().tags())
            if (caseFolded(jstr(t, "name")) == caseFolded(name))
                return reply(false, std::format("There is already a tag called “{}”.", jstr(t, "name")));
        const bool use = jbool(a, "forAlbum");
        m_api.native("createTag", {{"name", name}, {"items", use ? m_lists.tagTarget() : Json::array()}}, [this, name, use, reply, g = m_life.guard()](bool ok, const Json &r) {
            if (g && ok && !use)
                say(std::format("Created tag “{}”.", name));
            reply(ok, r);
        });
    });
    // {oid} or {key}, else the open tag page's. A named one that isn't there never falls back to the open one.
    const auto one = [this](const Json &a, const Reply &reply) {
        Json args = {{"kind", "tag"}, {"oid", textOr(a, "oid", jstr(a, "key"))}};
        const std::vector<Item> items = m_items.of(args);
        const bool there = items.size() == 1 && items.front().object.is_object();
        if (!there)
            reply(false, "That tag isn't loaded any more; open the tags again.");
        return there ? items.front().id : std::string();
    };
    on("renameTag", [this, one](const Json &a, Reply reply) {
        const std::string name = trimmed(jstr(a, "name")), id = one(a, reply);
        if (id.empty())
            return;
        if (name.empty())
            return reply(false, "Enter a valid name");
        m_api.native("editTag", {{"tagId", id}, {"name", name}}, [this, name, reply, g = m_life.guard()](bool ok, const Json &r) {
            if (g && ok)
                say(std::format("Renamed tag to \"{}\".", name));
            reply(ok, r);
        });
    });
    on("deleteTag", [this, one](const Json &a, Reply reply) {
        if (const std::string id = one(a, reply); !id.empty())
            send(Json::array({Json {{"mutationType", "deleteTag"}, {"tagId", id}}}), "Deleted tag.", std::move(reply));
    });
    on("deleteTags", [this](const Json &a, Reply reply) {
        Json args = a;
        args["kind"] = "tag";
        m_items.read(args, reply, [this, reply](std::vector<Item> tags) {
            Json out = Json::array();
            for (const Item &t : tags)
                out.push_back({{"mutationType", "deleteTag"}, {"tagId", t.id}});
            send(out, tags.size() == 1 ? "Deleted tag." : std::format("Deleted {} tags.", tags.size()), reply);
        });
    });
}

// ---- playlists and their folders ------------------------------------------------------------------------------------

void Edits::toPlaylist(const std::vector<Item> &items, const Json &a, bool fresh, Reply reply)
{
    const std::string name = trimmed(jstr(a, "name")), playlist = jstr(a, "playlist");
    if (fresh ? name.empty() : playlist.empty())
        return reply(false, fresh ? "Enter a valid name" : "Choose a playlist first.");
    const bool once = jbool(a, "excludeDuplicates");
    m_play.tracksOf(playItems(items), [this, a, name, playlist, fresh, once, one = items.size() == 1 && items.front().kind != "work" ? what(items) : std::string(), of = what(items), reply,
                                       g = m_life.guard()](bool ok, const Json &found) {
        if (!g)
            return;
        if (!ok)
            return reply(false, found);
        const Json ids = trackIdsOf(found, once);
        if (ids.empty())
            return reply(false, "Nothing to add.");
        if (fresh)
            return m_api.native("createPlaylist", {{"name", name}, {"trackIds", ids}, {"parentId", jstr(a, "folder")}}, [this, name, reply, g](bool made, const Json &r) {
                if (g && made)
                    say(std::format("Made the playlist {}.", name));
                reply(made, r);
            });
        m_api.native("addToPlaylist", {{"playlistId", playlist}, {"trackIds", ids}, {"addDuplicates", !once}, {"skipDuplicates", once}}, [this, playlist, of, reply, g](bool added, const Json &r) {
            if (g && added) {
                say(std::format("Added {} to {}.", of, jstr(r, "name")));
                reopen(playlist);
            }
            reply(added, r);
        });
    });
}

void Edits::removeFromOpen(const std::vector<std::string> &rows, const std::string &said, Reply reply)
{
    const std::string playlist = jstr(m_api.state().props.get("playlistInfo"), "oid");
    if (playlist.empty() || rows.empty() || rows.front().empty())
        return reply(false, "Open the playlist again.");
    m_api.native("removeFromPlaylist", {{"playlistId", playlist}, {"playlistItemIds", rows}}, [this, playlist, said, reply, g = m_life.guard()](bool ok, const Json &r) {
        if (g && ok) {
            say(said);
            reopen(playlist);
        }
        reply(ok, r);
    });
}

void Edits::saveMix(const std::string &id, const std::string &name, const std::string &folder, Reply reply)
{
    m_play.tracksOf({{"mix", id}}, [this, name, folder, reply, g = m_life.guard()](bool ok, const Json &tracks) {
        if (!g)
            return;
        if (!ok || tracks.empty())
            return reply(false, ok ? Json("The mix has no tracks.") : tracks);
        m_api.native("createPlaylist", {{"name", name}, {"trackIds", trackIdsOf(tracks, false)}, {"parentId", folder}}, reply);
    });
}

void Edits::duplicates(const Json &a, Reply reply)
{
    const uint64_t seq = ++m_duplicateSeq;
    const std::string playlist = jstr(a, "playlist"), what = textOr(a, "kind", "media");
    const bool fresh = jbool(a, "newPlaylist"), forNew = fresh && playlist.empty();
    std::string name = trimmed(jstr(a, "name"));
    if (const Json p = m_api.playlist(playlist); p.is_object())
        name = trimmed(jstr(p, "name"));
    // Every check is answered, `seq` makes each answer a change: with nothing to compare it says so and the add goes on.
    const auto answer = [this, seq, playlist, name](const std::string &status, Json more) {
        if (seq != m_duplicateSeq)
            return;
        Json out = {{"playlist", playlist}, {"name", name}, {"status", status}, {"total", 0}, {"duplicates", 0}, {"source", 0}, {"seq", seq}};
        out.update(more);
        m_api.state().props.set("playlistDuplicates", out);
    };
    std::vector<Play::Item> items;
    for (const std::string &id : jstringList(jget(a, "oids"))) {
        const std::string type = typeOfId(id), kind = what == "playlists" ? "playlist" : what == "performances" ? "performance" : type == "composition" ? "work" : type;
        for (Play::Item &i : playItems(m_items.of({{"kind", kind}, {"oid", id}})))
            items.push_back(std::move(i));
    }
    reply(true, Json::object());
    if (items.empty() || (playlist.empty() && !forNew))
        return answer("NotChecked", Json::object());
    m_play.tracksOf(items, [this, answer, playlist, fresh, name, g = m_life.guard()](bool ok, const Json &tracks) {
        if (!g)
            return;
        if (!ok)
            return answer("NotChecked", Json::object());
        const auto compare = [answer, fresh, name, tracks](const Json &there) {
            std::set<std::string> old, seen;
            for (const Json &t : there)
                old.insert(jstr(t, "trackId"));
            int dups = 0;
            bool inPlaylist = false, inSelection = false;
            for (const Json &t : tracks) {
                const std::string id = jstr(t, "trackId");
                const bool known = old.contains(id), again = !seen.insert(id).second;
                inPlaylist |= known;
                inSelection |= again;
                dups += known || again;
            }
            Json out = {{"total", tracks.size()}, {"duplicates", dups}, {"source", (inPlaylist ? 1 : 0) + (inSelection ? 2 : 0)}};
            if (dups > 0) {
                const bool all = dups == int(tracks.size()), single = all && dups == 1, selection = fresh || inSelection;
                const std::string q = "\"" + name + "\"";
                const auto button = [](const char *label, const char *action) { return Json {{"label", label}, {"action", action}}; };
                out["title"] = single ? "Duplicate track found" : "Duplicate tracks found";
                out["text"] = selection ? "Your selection includes tracks that would create duplicates in your " + q + " playlist."
                              : single  ? "This track is already in your " + q + " playlist."
                              : all     ? "These tracks are already in your " + q + " playlist."
                                        : "Some of these tracks are already in your " + q + " playlist.";
                out["detail"] = "including " + counted(size_t(dups), "duplicate", "duplicates");
                out["buttons"] = selection ? Json::array({button("Add anyway", "add"), button("Skip duplicates", "addNew")})
                                 : all     ? Json::array({button("Don't add", "cancel"), button("Add anyway", "add")})
                                           : Json::array({button("Add all tracks", "add"), button("Add only new tracks", "addNew")});
            }
            answer("ok", out);
        };
        if (playlist.empty())
            return compare(Json::array());
        m_play.tracksOf({{"playlist", playlist}}, [compare, answer, g](bool read, const Json &there) {
            if (g)
                read ? compare(there) : answer("NotChecked", Json::object());
        });
    });
}

void Edits::playlistCalls()
{
    const auto on = [this](const char *name, std::function<void(const Json &, Reply)> fn) {
        m_api.on(name, [this, fn](const Json &a, Reply reply) { fn(a, m_api.told(std::move(reply))); });
    };
    // What a call says when it worked.
    const auto then = [this](const std::string &said, const Reply &reply) -> Reply {
        return [this, said, reply, g = m_life.guard()](bool ok, const Json &r) {
            if (g && ok)
                say(said);
            reply(ok, r);
        };
    };
    const auto named = [this](const std::string &id) { return trimmed(jstr(m_api.playlist(id), "name")); };
    on("createPlaylist", [this, then](const Json &a, Reply reply) {
        const std::string name = trimmed(jstr(a, "name"));
        if (name.empty())
            return reply(false, "Enter a valid name");
        m_api.native("createPlaylist", {{"name", name}, {"parentId", jstr(a, "folder")}}, then(std::format("Created playlist \"{}\"", name), reply));
    });
    on("renamePlaylist", [this](const Json &a, Reply reply) {
        const std::string name = trimmed(jstr(a, "name")), id = jstr(a, "oid");
        if (name.empty())
            return reply(false, "Enter a valid name");
        m_api.native("renamePlaylist", {{"playlistId", id}, {"name", name}}, [this, id, reply, g = m_life.guard()](bool ok, const Json &r) {
            if (g && ok)
                reopen(id);
            reply(ok, r);
        });
    });
    const auto remove = [this, named](const std::vector<std::string> &ids, Reply reply) {
        Json out = Json::array();
        for (const std::string &id : ids) {
            if (named(id).empty())
                return reply(false, "Some of the selected items aren't loaded any more; select them again.");
            out.push_back({{"mutationType", "deletePlaylist"}, {"playlistId", id}});
        }
        if (ids.empty())
            return reply(false, "no playlist");
        send(out, ids.size() == 1 ? std::format("Deleted playlist \"{}\"", named(ids.front())) : std::format("Deleted {} playlists.", ids.size()),
             [this, ids, reply, g = m_life.guard()](bool ok, const Json &r) {
                 if (g && ok)
                     for (const std::string &id : ids)
                         m_api.controller().emitPlaylistDeleted(id);
                 reply(ok, r);
             });
    };
    on("deletePlaylist", [remove](const Json &a, Reply reply) { remove({jstr(a, "oid")}, std::move(reply)); });
    on("deletePlaylists", [remove](const Json &a, Reply reply) { remove(jstringList(jget(a, "oids")), std::move(reply)); });
    on("movePlaylist", [this, then](const Json &a, Reply reply) {
        m_api.native("movePlaylist", {{"playlistId", jget(a, "oid")}, {"parentId", jstr(a, "folderId")}}, then("Moved playlist.", reply));
    });
    on("copyPlaylistToFolder", [this, then, named](const Json &a, Reply reply) {
        const std::string id = jstr(a, "oid"), name = textOr(a, "name", named(id));
        m_api.native("copyPlaylist", {{"playlistId", id}, {"name", name}, {"parentId", jstr(a, "folder")}}, then(std::format("Copied to \"{}\".", name), reply));
    });
    on("clonePlaylistToLocal", [this, then, named](const Json &a, Reply reply) {
        const std::string id = jstr(a, "oid"), name = named(id);
        m_api.native("copyPlaylist", {{"playlistId", id}, {"name", name}, {"parentId", ""}}, then(std::format("Saved a local copy of {}.", name), reply));
    });

    // Its dialog stays open on a failure and shows prop `callResult`.
    const auto folder = [this, then](const std::string &call, const std::string &native, const Json &args, const std::string &said, const Reply &reply) {
        m_api.native(native, args, [this, call, done = then(said, reply), g = m_life.guard()](bool ok, const Json &r) {
            if (g)
                m_api.state().props.set("callResult", {{"call", call}, {"ok", ok}, {"status", ok ? Json("") : r}, {"text", ok ? Json("") : r}, {"seq", jint(m_api.state().props.get("callResult"), "seq") + 1}});
            done(ok, r);
        });
    };
    on("createPlaylistFolder", [folder](const Json &a, Reply reply) {
        const std::string name = trimmed(jstr(a, "name"));
        folder("createPlaylistFolder", "createPlaylistFolder", {{"name", name}, {"parentId", jstr(a, "parentId")}}, std::format("Created folder \"{}\".", name), reply);
    });
    on("renamePlaylistFolder", [folder](const Json &a, Reply reply) {
        const std::string name = trimmed(jstr(a, "name"));
        folder("renamePlaylistFolder", "editPlaylistFolder", {{"playlistFolderId", jget(a, "folderId")}, {"name", name}}, std::format("Renamed folder to \"{}\".", name), reply);
    });
    on("deletePlaylistFolder", [this, then](const Json &a, Reply reply) { m_api.native("deletePlaylistFolder", {{"playlistFolderId", jget(a, "folderId")}}, then("Deleted folder.", reply)); });
    on("playlistFolderMove", [this](const Json &a, Reply reply) {
        const std::string id = jstr(a, "folder"), to = jstr(a, "destination");
        std::map<std::string, std::string> parents;
        for (const Json &f : m_api.arcRows("playlistFolders"))
            parents[jstr(f, "playlistFolderId")] = jstr(f, "parentId");
        std::set<std::string> seen;
        for (std::string at = to; !at.empty() && seen.insert(at).second; at = parents[at])
            if (at == id)
                return reply(false, "You can't move a folder into itself.");
        m_api.native("editPlaylistFolder", {{"playlistFolderId", id}, {"parentId", to}}, std::move(reply));
    });

    on("playlistRemoveItems", [this](const Json &a, Reply reply) {
        const auto rows = jstringList(jget(a, "items"));
        removeFromOpen(rows, std::format("Removed {} from the playlist.", counted(rows.size(), "item", "items")), std::move(reply));
    });
    on("movePlaylistItem", [this](const Json &a, Reply reply) {
        const std::string playlist = jstr(m_api.state().props.get("playlistInfo"), "oid");
        m_api.native("movePlaylistItem", {{"playlistId", playlist}, {"playlistItemId", jstr(a, "item")}, {"onItemId", jstr(a, "on")}}, [this, playlist, reply, g = m_life.guard()](bool ok, const Json &r) {
            if (g && ok)
                reopen(playlist);
            reply(ok, r);
        });
    });
    on("checkPlaylistDuplicates", [this](const Json &a, Reply reply) { duplicates(a, std::move(reply)); });
    on("clearPlaylistDuplicates", [this](const Json &, Reply reply) {
        ++m_duplicateSeq;
        m_api.state().props.set("playlistDuplicates", Json::object());
        reply(true, Json::object());
    });

    m_api.on("saveMix", [this](const Json &a, Reply reply) {   // the dialog shows its own errors
        const std::string id = jstr(a, "oid"), name = trimmed(jstr(a, "name"));
        const auto show = [this, id](const std::string &error, const std::string &saved) {
            Json mix = m_api.state().props.get("mix");
            if (jstr(mix, "oid") != id)
                return;
            mix["saveError"] = error;
            if (!saved.empty())
                mix["saved"] = saved;
            m_api.state().props.set("mix", mix);
        };
        if (name.empty()) {
            show("Enter a valid name", {});
            return reply(false, "Enter a valid name");
        }
        saveMix(id, name, jstr(a, "folder"), [this, show, name, reply, g = m_life.guard()](bool ok, const Json &r) {
            if (g)
                show(ok ? std::string() : "There was an Unexpected error: " + jstr(r), ok ? name : std::string());
            reply(ok, r);
        });
    });
    on("saveDailyMix", [this, then](const Json &a, Reply reply) {
        m_items.read(Json {{"kind", "mix"}, {"oid", jget(a, "oid")}}, reply, [this, then, name = trimmed(jstr(a, "name")), reply](std::vector<Item> mix) {
            std::string title = mix.front().title(), as = name;
            if (title.ends_with(" Mix"))
                title.resize(title.size() - 4);   // named after its genre or artist
            if (as.empty())
                as = title.empty() ? "Daily Mix" : "Daily Mix: " + title;
            saveMix(mix.front().id, as, {}, then(std::format("Made the playlist {}.", as), reply));
        });
    });
}

// ---- remove from library ----------------------------------------------------------------------------------------------

// Only what a streaming service has can go: ARC never deletes a file, and the marker's removal would do that to one.
void Edits::deleteCalls()
{
    m_api.on("previewDelete", [this](const Json &a, Reply told) {
        const Reply reply = m_api.told(std::move(told));
        const uint64_t seq = ++m_deleteSeq;
        m_items.read(a, reply, [this, seq, reply](std::vector<Item> items) {
            if (seq != m_deleteSeq)
                return reply(true, Json::object());
            std::erase_if(items, [](const Item &i) { return i.type != "album" && i.type != "track"; });
            if (items.empty())
                return reply(false, "Nothing to remove.");
            m_deleting = std::move(items);
            m_ticked.clear();
            for (const Item &i : m_deleting)
                m_ticked.push_back(!Items::local(i.object));
            showDelete();
            reply(true, Json::object());
        });
    });
    m_api.on("setDeleteSelection", [this](const Json &a, Reply reply) {
        std::fill(m_ticked.begin(), m_ticked.end(), false);
        for (const Json &v : jget(a, "indexes"))
            if (const int n = v.is_number_integer() ? v.get<int>() : -1; n >= 0 && n < int(m_deleting.size()))
                m_ticked[size_t(n)] = !Items::local(m_deleting[size_t(n)].object);
        if (!m_deleting.empty())
            showDelete();
        reply(true, Json::object());
    });
    m_api.on("confirmDelete", [this](const Json &, Reply reply) {
        Json out = Json::array();
        for (size_t n = 0; n < m_deleting.size(); ++n)
            if (const Item &i = m_deleting[n]; m_ticked[n] && !Items::local(i.object))
                out.push_back({{"mutationType", "removeMarker"}, {"objectType", i.type}, {"objectId", i.id}, {"marker", "library"}, {"profileId", m_api.arc("profileId")}});
        m_deleting.clear();
        m_ticked.clear();
        m_api.controller().setDeletePreview(Json::object());
        if (out.empty())
            return reply(true, Json::object());
        const size_t n = out.size();
        send(out, std::format("Removed {} from your library.", counted(n, "item", "items")), [this, n, reply = m_api.told(std::move(reply)), g = m_life.guard()](bool ok, const Json &r) {
            if (g && ok)
                m_api.controller().setDeleteResult({{"ok", n}, {"failed", Json::array()}});
            reply(ok, r);
        });
    });
    // The dialog closed (loomd's shared code empties the prop): nothing may be removed later.
    m_api.state().props.changed.connect(m_life, [this](const std::string &name) {
        if (name == "deletePreview" && m_api.state().props.get("deletePreview").empty()) {
            m_deleting.clear();
            m_ticked.clear();
            ++m_deleteSeq;
        }
    });
}

void Edits::showDelete()
{
    static const std::map<std::string, std::string> names = {{"local", "Local"}, {"tidal", "TIDAL"}, {"qobuz", "Qobuz"}, {"kkbox", "KKBOX"}};
    Json rows = Json::array(), counts = {{"local", 0}, {"tidal", 0}, {"qobuz", 0}, {"kkbox", 0}, {"blocked", 0}};
    size_t albums = 0, tracks = 0;
    for (size_t n = 0; n < m_deleting.size(); ++n) {
        const Item &i = m_deleting[n];
        const std::string from = Items::service(i.object);
        const bool local = from == "local", album = i.type == "album";
        const auto name = names.find(from);
        Json artists = Json::array();
        for (const Json &a : album ? jget(i.object, "mainArtists") : jget(creditsOf(i.object), "performedBy"))
            artists.push_back(jget(a, "name"));
        rows.push_back({{"index", n}, {"action", local ? 2 : from == "qobuz" ? 4 : from == "kkbox" ? 5 : 3}, {"selectable", !local}, {"selected", bool(m_ticked[n])}, {"title", i.title()},
                        {"album", album ? i.title() : jstr(jget(i.object, "album"), "title")}, {"reason", local ? "ARC can't delete files" : ""}, {"kind", i.type},
                        {"kindLabel", album ? "(Album)" : "(Track)"}, {"artist", join(jstringList(artists), "/")}, {"source", name == names.end() ? "" : name->second},
                        {album ? "albumOid" : "trackOid", i.id}});
        if (local)
            counts["blocked"] = jint(counts, "blocked") + 1;
        else if (m_ticked[n]) {
            if (counts.contains(from))
                counts[from] = jint(counts, from) + 1;
            ++(album ? albums : tracks);
        }
    }
    std::vector<std::string> lines;
    for (const auto &[n, one, many] : {std::tuple {albums, "album", "albums"}, std::tuple {tracks, "track", "tracks"}})
        if (n)
            lines.push_back(counted(n, one, many) + " will be removed from your library");
    const Item &first = m_deleting.front();
    m_api.controller().setDeletePreview({{"open", true}, {"kind", first.kind}, {"oid", first.id}, {"title", what(m_deleting)}, {"items", rows}, {"counts", counts}, {"count", albums + tracks},
                                         {"summary", lines.empty() ? "No items selected. View items to view unselected items." : join(lines, "\n")}});
}

} // namespace arc::loomapi
