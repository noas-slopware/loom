#include "Sync.h"

#include "Library.h"

#include "base/Log.h"
#include "base/Strings.h"
#include "base/System.h"

#include <algorithm>
#include <cctype>
#include <set>

namespace arc {

using namespace loom::base;

namespace {
// What the kept sync state holds (raise it whenever that changes): 1 = before playlist folders were kept by
// playlistFolderId, 2 = playlist folders, 3 = the token is kept only with the library it belongs to (a state an older
// build wrote may hold a token whose changes never landed, docs/arc-ux.md 40: dropped once).
constexpr int kSyncStateVersion = 4;   // 4: album ratings
// Section name -> the id field of its items.
const std::vector<std::pair<std::string, std::string>> kSections = {
    {"profiles", "profileId"}, {"playlists", "playlistId"}, {"playlistFolders", "playlistFolderId"}, {"tags", "tagId"},
    {"recents", "recentId"},   {"listenLaterItems", "objectId"}, {"locations", "locationId"}};

// ARC's ListenLaterItem.key(): "<objectType> :: <objectId> :: <profileId>" (one object can be on several profiles'
// lists, and an album and a track never share an entry). Removed items carry the same three fields.
std::string markerKey(const Json &m)
{
    return jstr(m, "marker") + "|" + jstr(m, "objectType") + "|" + jstr(m, "objectId") + "|" + jstr(m, "profileId");
}

std::string listenLaterKey(const Json &item)
{
    return jstr(item, "objectType") + " :: " + jstr(item, "objectId") + " :: " + jstr(item, "profileId");
}

std::string itemId(const Json &item, const std::string &idKey)
{
    if (idKey == "objectId" && item.is_object())
        return listenLaterKey(item);
    if (item.is_string())
        return item.get<std::string>();
    std::string id = jstr(item, idKey);
    if (id.empty())
        id = jstr(item, "id");
    if (id.empty() && item.contains("objectType"))
        id = jstr(item, "objectType") + ":" + jstr(item, "objectId");
    return id;
}
} // namespace

SyncManager::SyncManager(Session &session, Store &store, ipc::PropStore &props, ipc::ModelStore &models)
    : m_session(session), m_store(store), m_props(props), m_models(models)
{
    m_timer.setSingleShot(true);
    m_timer.setCallback([this] { run(); });
    m_session.readyChanged.connect(m_life, [this] {
        if (!m_session.ready())
            return;
        if (m_session.core().coreId() != m_coreId)
            loadState();
        run();
    });
    m_session.profileChanged.connect(m_life, [this] { publish(); });
    m_session.loggedOut.connect(m_life, [this] {
        m_timer.stop();
        m_state = Json::object();
        m_coreId.clear();
        m_store.data().erase("pendingByCore");
        m_store.save();
        publish();
    });
    for (const char *m : {"playlists", "playlistFolders", "tags", "recents", "searchRecents", "recentlyAdded", "listenLater"})
        m_models.rows(m, {"id"});
    m_props.set("sync", {{"state", "idle"}});
}

void SyncManager::registerCalls(ipc::Server &server)
{
    server.addCall("sync", [this](const Json &, ipc::Reply reply) {
        syncNow([reply](bool ok, const std::string &err) { reply(ok, ok ? Json::object() : Json(err)); });
    });
    server.addCall("addMutation", [this](const Json &args, ipc::Reply reply) {
        if (jstr(args, "mutationType").empty())
            return reply(false, "mutationType required");
        addMutation(args, 0);
        reply(true, Json::object());
    });
    // Many at once: one save, one /sync.
    server.addCall("addMutations", [this](const Json &args, ipc::Reply reply) {
        const Json &list = jget(args, "mutations");
        for (const Json &m : list)
            if (jstr(m, "mutationType").empty())
                return reply(false, "mutationType required");
        if (list.is_array() && !list.empty())
            addMutations(list, 0);
        reply(true, Json::object());
    });
    // Listen Later (docs/arc-protocol.md 7.2): add or remove one object for the current profile.
    server.addCall("setListenLater", [this](const Json &args, ipc::Reply reply) {
        const std::string type = jstr(args, "objectType"), id = jstr(args, "objectId");
        if (type.empty() || !safeRouteId(id))
            return reply(false, "objectType and objectId required");
        if (m_session.profileId().empty())
            return reply(false, "no profile");
        addMutation({{"mutationType", jbool(args, "on") ? "addListenLaterItem" : "removeListenLaterItem"},
                     {"objectType", type}, {"objectId", id}, {"profileId", m_session.profileId()}}, 0);
        reply(true, Json::object());
    });
    // Listen Later's bulk menu: "Mark all as unplayed" (the played items again as Listen Later [impl]: there is no
    // separate mutation) and "Clear all" (every item removed).
    server.addCall("listenLaterBulk", [this](const Json &args, ipc::Reply reply) {
        const std::string action = jstr(args, "action");
        if (action != "markAllUnplayed" && action != "clearAll")
            return reply(false, "action is markAllUnplayed or clearAll");
        if (m_session.profileId().empty())
            return reply(false, "no profile");
        int n = 0;
        if (auto *m = m_models.rows("listenLater"))
            for (const auto &row : std::vector<Json>(m->rows())) {
                if (action == "markAllUnplayed" && jstr(row, "status") != "played")
                    continue;
                addMutation({{"mutationType", action == "clearAll" ? "removeListenLaterItem" : "addListenLaterItem"},
                             {"objectType", jstr(row, "objectType")}, {"objectId", jstr(row, "objectId")},
                             {"profileId", m_session.profileId()}}, 0);
                ++n;
            }
        reply(true, Json {{"count", n}});
    });
    // A playlist with the edits still waiting on it, null when nobody knows it. Each edit sends the whole new list, so one
    // made from the synced list would undo an edit that hasn't reached the Core yet.
    const auto playlistOf = [this](const std::string &pid) {
        const Json &synced = jget(jget(jget(m_state, "sections"), "playlists"), pid);
        Json now = synced.is_object() ? synced : Json();
        for (const Json &m : pendingOf(m_session.core().coreId())) {
            if (jstr(m, "playlistId") != pid)
                continue;
            const std::string type = jstr(m, "mutationType");
            if (type == "createPlaylist")
                now = {{"playlistId", pid}, {"name", jget(m, "name")}, {"items", jget(m, "items")}, {"parentId", jget(m, "parentId")}};
            else if (type == "deletePlaylist")
                now = Json();
            if (type != "editPlaylist" || !now.is_object())
                continue;
            if (jget(m, "items").is_object())
                now["items"] = jget(jget(m, "items"), "newItems");
            if (jget(m, "name").is_object())
                now["name"] = jget(jget(m, "name"), "newName");
            if (jget(m, "parentId").is_object())
                now["parentId"] = jget(jget(m, "parentId"), "newParentId");
        }
        return now;
    };
    // Its items: /sync has them for some playlists, the page for the others.
    const auto withItems = [this, playlistOf](const std::string &pid, const Json &pl, std::function<void(const Json &items)> then, ipc::Reply reply) {
        if (jget(pl, "items").is_array())
            return then(jget(pl, "items"));
        auto items = std::make_shared<Json>(Json::array());
        CoreConnection::PageHandlers h;
        h.onFragment = [items](PageFragment &f) {
            if (f.type == "page.playlist.items")
                *items = jget(f.value, "items");
        };
        h.onDone = [playlistOf, pid, then, items, reply](bool ok, const std::string &err, long) {
            if (!ok)
                return reply(false, err);
            const Json now = playlistOf(pid);   // edited while its page was read
            then(jget(now, "items").is_array() ? jget(now, "items") : *items);
        };
        m_session.corePage("/pages/playlist", {{"playlistId", pid}, {"profileId", m_session.profileId()}}, h);
    };
    // Add to playlist... (docs/arc-protocol.md 13.6): a new playlist (createPlaylist with a client-made "40:1:<uuid>"),
    // or an edit of one with the full old and new item lists. Old items come from /sync, else from the playlist's
    // page. Tracks already in it are reported first ({duplicates}) unless addDuplicates / skipDuplicates says what to do.
    server.addCall("addToPlaylist", [this, playlistOf, withItems](const Json &args, ipc::Reply reply) {
        const auto trackIds = jstringList(jget(args, "trackIds"));
        if (trackIds.empty() || m_session.profileId().empty())
            return reply(false, "trackIds required");
        for (const auto &t : trackIds)
            if (!safeRouteId(t))
                return reply(false, "a valid track id is required");
        if (const std::string name = trimmed(jstr(args, "newName")); !name.empty()) {
            Json items = Json::array();
            for (const auto &t : trackIds)
                items.push_back({{"playlistItemId", nullptr}, {"trackId", t}});
            const std::string id = "40:1:" + uuidV4();
            addMutation({{"mutationType", "createPlaylist"}, {"playlistId", id}, {"name", name}, {"items", items},
                         {"profileId", m_session.profileId()}, {"parentId", nullptr}, {"focusFilterBlob", nullptr}}, 0);
            return reply(true, Json {{"playlistId", id}, {"name", name}, {"added", trackIds.size()}});
        }
        const std::string pid = jstr(args, "playlistId");
        const Json pl = playlistOf(pid);
        if (!pl.is_object())
            return reply(false, "unknown playlist");
        auto edit = [this, args, trackIds, pid, name = jstr(pl, "name"), reply](const Json &oldItems) {
            Json old = Json::array();
            std::set<std::string> have;
            for (const auto &i : oldItems) {
                old.push_back({{"playlistItemId", jget(i, "playlistItemId")}, {"trackId", jget(i, "trackId")}});
                have.insert(jstr(i, "trackId"));
            }
            int dup = 0;
            for (const auto &t : trackIds)
                dup += have.count(t) ? 1 : 0;
            if (dup && !jbool(args, "addDuplicates") && !jbool(args, "skipDuplicates"))
                return reply(true, Json {{"duplicates", dup}, {"total", trackIds.size()}, {"name", name}});
            Json neu = old;
            int added = 0;
            for (const auto &t : trackIds)
                if (!(jbool(args, "skipDuplicates") && have.count(t))) {
                    neu.push_back({{"playlistItemId", nullptr}, {"trackId", t}});
                    ++added;
                }
            if (added)
                addMutation({{"mutationType", "editPlaylist"}, {"modificationTime", isoNow()}, {"playlistId", pid},
                             {"name", nullptr}, {"profileId", nullptr}, {"parentId", nullptr},
                             {"items", {{"oldItems", old}, {"newItems", neu}}}}, 0);
            reply(true, Json {{"playlistId", pid}, {"name", name}, {"added", added}});
        };
        withItems(pid, pl, edit, reply);
    });
    // The playlist menu (docs/arc-protocol.md 13.6; CM 2.12 shapes): New playlist..., New folder..., Rename playlist...,
    // Move playlist..., Copy playlist, Delete playlist, Remove from playlist. Edits carry {old, new} pairs.
    server.addCall("createPlaylist", [this](const Json &args, ipc::Reply reply) {
        const std::string name = trimmed(jstr(args, "name"));
        if (name.empty() || m_session.profileId().empty())
            return reply(false, "name required");
        Json items = Json::array();
        for (const auto &t : jstringList(jget(args, "trackIds"))) {
            if (!safeRouteId(t))
                return reply(false, "a valid track id is required");
            items.push_back({{"playlistItemId", nullptr}, {"trackId", t}});
        }
        const std::string id = "40:1:" + uuidV4();
        const Json parent = jstr(args, "parentId").empty() ? Json() : Json(jstr(args, "parentId"));
        addMutation({{"mutationType", "createPlaylist"}, {"playlistId", id}, {"name", name}, {"items", items},
                     {"profileId", m_session.profileId()}, {"parentId", parent}, {"focusFilterBlob", nullptr}}, 0);
        reply(true, Json {{"playlistId", id}, {"name", name}});
    });
    server.addCall("createPlaylistFolder", [this](const Json &args, ipc::Reply reply) {
        const std::string name = trimmed(jstr(args, "name"));
        if (name.empty())
            return reply(false, "name required");
        const std::string id = "10:1:" + uuidV4();   // ARC's PlaylistFolderMutations.create
        const Json parent = jstr(args, "parentId").empty() ? Json() : Json(jstr(args, "parentId"));
        addMutation({{"mutationType", "createPlaylistFolder"}, {"playlistFolderId", id}, {"name", name}, {"parentId", parent}}, 0);
        reply(true, Json {{"playlistFolderId", id}, {"name", name}});
    });
    server.addCall("renamePlaylist", [this, playlistOf](const Json &args, ipc::Reply reply) {
        const std::string pid = jstr(args, "playlistId"), name = trimmed(jstr(args, "name"));
        const Json pl = playlistOf(pid);
        if (!pl.is_object() || name.empty())
            return reply(false, "playlistId and name required");
        addMutation({{"mutationType", "editPlaylist"}, {"modificationTime", isoNow()}, {"playlistId", pid},
                     {"name", {{"oldName", jget(pl, "name")}, {"newName", name}}}, {"profileId", nullptr},
                     {"items", nullptr}, {"parentId", nullptr}}, 0);
        reply(true, Json {{"playlistId", pid}, {"name", name}});
    });
    server.addCall("movePlaylist", [this, playlistOf](const Json &args, ipc::Reply reply) {
        const std::string pid = jstr(args, "playlistId");
        const Json pl = playlistOf(pid);
        if (!pl.is_object())
            return reply(false, "unknown playlist");
        const Json parent = jstr(args, "parentId").empty() ? Json() : Json(jstr(args, "parentId"));
        addMutation({{"mutationType", "editPlaylist"}, {"modificationTime", isoNow()}, {"playlistId", pid}, {"name", nullptr},
                     {"profileId", nullptr}, {"items", nullptr},
                     {"parentId", {{"oldParentId", jget(pl, "parentId")}, {"newParentId", parent}}}}, 0);
        reply(true, Json::object());
    });
    server.addCall("deletePlaylist", [this, playlistOf](const Json &args, ipc::Reply reply) {
        const std::string pid = jstr(args, "playlistId");
        if (!playlistOf(pid).is_object())
            return reply(false, "unknown playlist");
        addMutation({{"mutationType", "deletePlaylist"}, {"playlistId", pid}}, 0);
        reply(true, Json::object());
    });
    server.addCall("deletePlaylistFolder", [this](const Json &args, ipc::Reply reply) {
        const std::string fid = jstr(args, "playlistFolderId");
        if (!jget(jget(jget(m_state, "sections"), "playlistFolders"), fid).is_object())
            return reply(false, "unknown folder");
        addMutation({{"mutationType", "deletePlaylistFolder"}, {"playlistFolderId", fid}}, 0);
        reply(true, Json::object());
    });
    // Rename or move a folder (13.6.1): `parentId` "" is the top level.
    server.addCall("editPlaylistFolder", [this](const Json &args, ipc::Reply reply) {
        const std::string fid = jstr(args, "playlistFolderId"), name = trimmed(jstr(args, "name"));
        const Json &folder = jget(jget(jget(m_state, "sections"), "playlistFolders"), fid);
        if (!folder.is_object())
            return reply(false, "unknown folder");
        if (name.empty() && !args.contains("parentId"))
            return reply(false, "name or parentId required");
        const Json parent = jstr(args, "parentId").empty() ? Json() : Json(jstr(args, "parentId"));
        addMutation({{"mutationType", "editPlaylistFolder"}, {"modificationTime", isoNow()}, {"playlistFolderId", fid},
                     {"name", name.empty() ? Json() : Json {{"oldName", jget(folder, "name")}, {"newName", name}}},
                     {"parentId", args.contains("parentId") ? Json {{"oldParentId", jget(folder, "parentId")}, {"newParentId", parent}} : Json()}}, 0);
        reply(true, Json::object());
    });
    // Copy playlist: a new playlist "<name> Copy" (ARC's xCopy) with the same tracks, in the same folder.
    server.addCall("copyPlaylist", [this, playlistOf, withItems](const Json &args, ipc::Reply reply) {
        const std::string pid = jstr(args, "playlistId");
        const Json pl = playlistOf(pid);
        if (!safeRouteId(pid) || (!pl.is_object() && jstr(args, "name").empty()))   // one of a service isn't synced: its page has it
            return reply(false, "unknown playlist");
        const std::string name = jstrOr(args, "name", jstr(pl, "name") + " Copy");
        const Json parent = !args.contains("parentId") ? jget(pl, "parentId") : jstr(args, "parentId").empty() ? Json() : args["parentId"];
        withItems(pid, pl, [this, name, parent, reply](const Json &old) {
            Json items = Json::array();
            for (const auto &i : old)
                items.push_back({{"playlistItemId", nullptr}, {"trackId", jget(i, "trackId")}});
            const std::string id = "40:1:" + uuidV4();
            addMutation({{"mutationType", "createPlaylist"}, {"playlistId", id}, {"name", name}, {"items", items},
                         {"profileId", m_session.profileId()}, {"parentId", parent}, {"focusFilterBlob", nullptr}}, 0);
            reply(true, Json {{"playlistId", id}, {"name", name}});
        }, reply);
    });
    // A playlist's entry dropped on another: it takes that one's place, the others keep their ids and order.
    server.addCall("movePlaylistItem", [this, playlistOf, withItems](const Json &args, ipc::Reply reply) {
        const std::string pid = jstr(args, "playlistId"), item = jstr(args, "playlistItemId"), on = jstr(args, "onItemId");
        const Json pl = playlistOf(pid);
        if (!pl.is_object() || item.empty() || on.empty())
            return reply(false, "playlistId, playlistItemId and onItemId required");
        withItems(pid, pl, [this, pid, item, on, reply](const Json &items) {
            Json old = Json::array();
            int from = -1, to = -1;
            for (const Json &i : items) {
                const Json &id = jget(i, "playlistItemId");
                const std::string key = id.is_number() ? std::to_string(jint64(i, "playlistItemId")) : jstr(id);
                if (key == item)
                    from = int(old.size());
                if (key == on)
                    to = int(old.size());
                old.push_back({{"playlistItemId", id}, {"trackId", jget(i, "trackId")}});
            }
            if (from < 0 || to < 0)
                return reply(false, "unknown playlist item");
            Json neu = old;
            const Json moved = neu[size_t(from)];
            neu.erase(size_t(from));
            neu.insert(neu.begin() + to, moved);
            if (neu != old)
                addMutation({{"mutationType", "editPlaylist"}, {"modificationTime", isoNow()}, {"playlistId", pid}, {"name", nullptr},
                             {"profileId", nullptr}, {"parentId", nullptr}, {"items", {{"oldItems", old}, {"newItems", neu}}}}, 0);
            reply(true, Json::object());
        }, reply);
    });
    // Remove from playlist (a track's menu on a playlist page): the entries by playlistItemId, or every entry of trackId.
    server.addCall("removeFromPlaylist", [this, playlistOf, withItems](const Json &args, ipc::Reply reply) {
        const std::string pid = jstr(args, "playlistId");
        const Json pl = playlistOf(pid);
        if (!pl.is_object())
            return reply(false, "unknown playlist");
        const auto itemIds = jstringList(jget(args, "playlistItemIds"));
        const std::string trackId = jstr(args, "trackId");
        if (itemIds.empty() && trackId.empty())
            return reply(false, "playlistItemIds or trackId required");
        withItems(pid, pl, [this, pid, itemIds, trackId, reply](const Json &oldItems) {
            Json old = Json::array(), neu = Json::array();
            int removed = 0;
            for (const auto &i : oldItems) {
                const Json e = {{"playlistItemId", jget(i, "playlistItemId")}, {"trackId", jget(i, "trackId")}};
                old.push_back(e);
                const std::string iid = jstr(i, "playlistItemId").empty() && jget(i, "playlistItemId").is_number()
                                            ? std::to_string(jint64(i, "playlistItemId")) : jstr(i, "playlistItemId");
                const bool drop = itemIds.empty() ? jstr(i, "trackId") == trackId
                                                  : std::find(itemIds.begin(), itemIds.end(), iid) != itemIds.end();
                if (drop)
                    ++removed;
                else
                    neu.push_back(e);
            }
            if (removed)
                addMutation({{"mutationType", "editPlaylist"}, {"modificationTime", isoNow()}, {"playlistId", pid},
                             {"name", nullptr}, {"profileId", nullptr}, {"parentId", nullptr},
                             {"items", {{"oldItems", old}, {"newItems", neu}}}}, 0);
            reply(true, Json {{"removed", removed}});
        }, reply);
    });
    // Tags (13.6). The Core takes an edit's new items as the tag's whole contents, so every edit starts from the ones the
    // edits still waiting leave behind. It has no composers of its own there: they come as artists and go back as such.
    const auto itemsOf = [](const Json &items) {
        Json out = Json::array();
        for (const Json &i : items)
            if (!jstr(i, "objectType").empty() && !jstr(i, "objectId").empty())
                out.push_back({{"objectType", jget(i, "objectType")}, {"objectId", jget(i, "objectId")}});
        return out;
    };
    // {name, items}, or null for a tag nobody knows
    const auto tagNow = [this, itemsOf](const std::string &tid) {
        const Json &tag = jget(jget(jget(m_state, "sections"), "tags"), tid);
        Json now = tag.is_object() ? Json {{"name", jget(tag, "name")}, {"items", itemsOf(jget(tag, "items"))}} : Json();
        for (const Json &m : pendingOf(m_session.core().coreId())) {
            if (jstr(m, "tagId") != tid)
                continue;
            const std::string type = jstr(m, "mutationType");
            if (type == "createTag")
                now = {{"name", jget(m, "name")}, {"items", itemsOf(jget(m, "items"))}};
            else if (type == "deleteTag")
                now = Json();
            else if (now.is_object() && jget(m, "items").is_object())
                now["items"] = jget(jget(m, "items"), "newItems");
            if (now.is_object() && jget(m, "name").is_object())
                now["name"] = jget(jget(m, "name"), "newName");
        }
        return now;
    };
    const auto createTag = [this](const std::string &name, const Json &items, const ipc::Reply &reply) {
        const std::string id = "53:1:" + uuidV4();
        addMutation({{"mutationType", "createTag"}, {"tagId", id}, {"name", name}, {"items", items}, {"profileId", m_session.profileId()}}, 0);
        reply(true, Json {{"tagId", id}, {"name", name}});
    };
    const auto editTag = [this, tagNow](const std::string &tid, const std::string &name, const Json &add, const Json &remove, const ipc::Reply &reply) {
        const Json tag = tagNow(tid);
        if (!tag.is_object())
            return reply(false, "unknown tag");
        const Json &old = tag["items"];
        Json neu = Json::array();
        for (const Json &i : old)
            if (std::find(remove.begin(), remove.end(), i) == remove.end())
                neu.push_back(i);
        for (const Json &i : add)
            if (std::find(neu.begin(), neu.end(), i) == neu.end())
                neu.push_back(i);
        const bool renamed = !name.empty() && name != jstr(tag, "name");
        if (neu != old || renamed)
            addMutation({{"mutationType", "editTag"}, {"modificationTime", isoNow()}, {"tagId", tid}, {"profileId", nullptr},
                         {"name", renamed ? Json {{"oldName", tag["name"]}, {"newName", name}} : Json()},
                         {"items", neu != old ? Json {{"oldItems", old}, {"newItems", neu}} : Json()}}, 0);
        reply(true, Json {{"tagId", tid}, {"name", renamed ? Json(name) : tag["name"]}});
    };
    server.addCall("addToTag", [this, createTag, editTag](const Json &args, ipc::Reply reply) {
        const std::string type = jstr(args, "objectType"), oid = jstr(args, "objectId");
        if (type.empty() || !safeRouteId(oid) || m_session.profileId().empty())
            return reply(false, "objectType and objectId required");
        const Json item = Json::array({Json {{"objectType", type}, {"objectId", oid}}});
        if (const std::string name = trimmed(jstr(args, "newName")); !name.empty())
            return createTag(name, item, reply);
        editTag(jstr(args, "tagId"), {}, item, Json::array(), reply);
    });
    server.addCall("createTag", [this, itemsOf, createTag](const Json &args, ipc::Reply reply) {
        const std::string name = trimmed(jstr(args, "name"));
        if (name.empty() || m_session.profileId().empty())
            return reply(false, "name required");
        createTag(name, itemsOf(jget(args, "items")), reply);
    });
    server.addCall("editTag", [itemsOf, editTag](const Json &args, ipc::Reply reply) {
        editTag(jstr(args, "tagId"), trimmed(jstr(args, "name")), itemsOf(jget(args, "add")), itemsOf(jget(args, "remove")), reply);
    });
    server.addCall("deleteTag", [this, tagNow](const Json &args, ipc::Reply reply) {
        if (!tagNow(jstr(args, "tagId")).is_object())
            return reply(false, "unknown tag");
        addMutation({{"mutationType", "deleteTag"}, {"tagId", jstr(args, "tagId")}}, 0);
        reply(true, Json::object());
    });
    // Search history: a submitted search ({text}) or a tapped instant result ({objectType, objectId}).
    server.addCall("addSearchRecent", [this](const Json &args, ipc::Reply reply) {
        if (m_session.profileId().empty())
            return reply(false, "no profile");
        Json m = {{"mutationType", "recent"}, {"profileId", m_session.profileId()}, {"type", "search"}};
        if (const std::string text = jstr(args, "text"); !text.empty()) {
            m["objectType"] = "text";
            m["objectId"] = nullptr;
            m["text"] = text;
        } else if (!jstr(args, "objectType").empty() && safeRouteId(jstr(args, "objectId"))) {
            m["objectType"] = jstr(args, "objectType");
            m["objectId"] = jstr(args, "objectId");
            m["text"] = nullptr;
        } else {
            return reply(false, "text, or objectType and objectId, required");
        }
        addMutation(std::move(m), 0);
        reply(true, Json::object());
    });
    server.addCall("deleteRecent", [this](const Json &args, ipc::Reply reply) {
        const std::string id = jstr(args, "recentId");
        if (id.empty())
            return reply(false, "recentId required");
        deleteRecent(id);
        reply(true, Json::object());
    });
}

// A recent that is still a pending mutation has the id "pending:<timestamp>" until the Core gave it a real one.
void SyncManager::deleteRecent(const std::string &recentId)
{
    if (!recentId.starts_with("pending:")) {
        addMutation({{"mutationType", "deleteRecent"}, {"profileId", m_session.profileId()}, {"recentId", recentId}}, 0);
        return;
    }
    const std::string ts = recentId.substr(8);
    auto &pending = pendingFor(m_session.core().coreId());
    for (size_t i = 0; i < pending.size(); ++i) {
        const Json &m = pending[i];
        if (jstr(m, "mutationType") != "recent" || jstr(m, "timestamp") != ts)
            continue;
        if (m_running && i < m_sending) {
            // Already on its way to the Core: delete the recent it comes back as.
            m_dropSearches.push_back(searchKey(m));
        } else {
            pending.erase(pending.begin() + long(i));
            m_store.save();
        }
        break;
    }
    publish();
}

std::string SyncManager::searchKey(const Json &r)
{
    if (const std::string t = jstr(r, "text"); !t.empty())
        return "text:" + t;
    for (const char *k : {"album", "artist", "track", "composition", "playlist", "genre", "tag", "station"})
        if (const Json &o = jget(r, k); o.is_object())
            for (auto it = o.begin(); it != o.end(); ++it)
                if (it.key().ends_with("Id") || it.key() == "name")
                    return std::string(k) + ":" + jstr(it.value());
    return jstr(r, "objectType") + ":" + jstr(r, "objectId");
}

bool SyncManager::describeSearch(Json &row, std::vector<std::string> &want) const
{
    if (const std::string t = jstr(row, "text"); !t.empty()) {
        row["objectType"] = "text";
        row["title"] = t;
        row["subtitle"] = "";
        row["imageUri"] = "";
        return true;
    }
    for (const char *k : {"album", "artist", "track", "composition", "playlist", "genre"}) {
        const Json &ref = jget(row, k);
        if (!ref.is_object())
            continue;
        const std::string kind = k;
        row["objectType"] = kind;
        row["subtitle"] = "";
        row["imageUri"] = "";
        if (kind == "genre") {   // a genre is its name
            const std::string name = !jstr(ref, "localizedName").empty() ? jstr(ref, "localizedName") : jstr(ref, "name");
            row["objectId"] = jstr(ref, "name");
            row["title"] = name;
            return !name.empty();
        }
        const std::string id = jstr(ref, kind + "Id");
        if (id.empty())
            return false;
        row["objectId"] = id;
        if (kind == "playlist") {   // the synced playlist (name and art), else what the recent carries
            const Json &pl = jget(jget(jget(m_state, "sections"), "playlists"), id);
            const Json &src = pl.is_object() ? pl : ref;
            Json img = jget(src, "imageUris").is_array() && !jget(src, "imageUris").empty() ? jget(src, "imageUris")[0] : Json("");
            m_session.core().expandAll(img);
            row["title"] = jstr(src, "name");
            row["imageUri"] = img.is_string() ? img : Json("");
            return !jstr(src, "name").empty();
        }
        if (m_searchUnreadable.count(id))
            return false;
        auto it = m_searchObjects.find(id);
        if (it == m_searchObjects.end()) {
            want.push_back(id);
            row["title"] = "";
            return true;
        }
        const Json &o = it->second;
        if (kind == "artist") {
            row["title"] = jstr(o, "name");
            row["imageUri"] = !jstr(o, "photoUri").empty() ? jstr(o, "photoUri") : jstr(o, "avatarUri");
        } else if (kind == "album") {
            row["title"] = jstr(o, "title");
            std::string artist = jstr(o, "albumArtist");
            if (artist.empty())
                for (const auto &a : jget(o, "mainArtists"))
                    artist += (artist.empty() ? "" : ", ") + jstr(a, "name");
            row["subtitle"] = artist;
            row["imageUri"] = jstr(o, "imageUri");
        } else if (kind == "track") {
            row["title"] = jstr(o, "title");
            row["imageUri"] = jstr(jget(o, "album"), "imageUri");
        } else {
            row["title"] = jstr(o, "title");
            row["imageUri"] = jstr(o, "imageUri");
        }
        return true;
    }
    return false;
}

void SyncManager::loadState()
{
    m_coreId = m_session.core().coreId();
    m_searchObjects.clear();
    m_searchUnreadable.clear();
    m_state = m_store.loadFile("sync-" + m_coreId + ".json");
    // The kept state is versioned like ARC's CorePreferences.initialSyncVersion (core.dart: a stored version other than
    // the app's forces the initial sync). State from an older build may lack sections it did not keep (playlist
    // folders before version 2), and its token makes the Core send only changes, so it is dropped: the next /sync is a
    // full one. Pending mutations live in state.json and stay.
    if (m_state.is_object() && !m_state.empty() && jint(m_state, "stateVersion") != kSyncStateVersion) {
        logInfo("arcd: sync state version {} (not {}): full sync", jint(m_state, "stateVersion"), kSyncStateVersion);
        m_state = Json::object();
    }
    // Mutations queued before they were kept per Core (or before any Core was known) belong to this one.
    if (!m_coreId.empty()) {
        Json &mine = pendingFor(m_coreId);
        Json older = Json::array();
        for (const char *legacy : {"pendingMutations", ""}) {
            const Json &old = *legacy ? jget(m_store.data(), legacy) : pendingOf("");
            if (old.is_array())
                older.insert(older.end(), old.begin(), old.end());
        }
        if (!older.empty()) {
            mine.insert(mine.begin(), older.begin(), older.end());
            m_store.data().erase("pendingMutations");
            m_store.data()["pendingByCore"].erase("");
            m_store.save();
        }
    }
    // Listen Later items were once kept by objectId alone: key them like ARC does.
    if (Json &ll = m_state["sections"]["listenLaterItems"]; ll.is_object()) {
        Json rekeyed = Json::object();
        for (const auto &[k, item] : ll.items())
            rekeyed[listenLaterKey(item)] = item;
        ll = std::move(rekeyed);
    }
    publish();
}

// Mutations wait per Core: each goes only to the Core it was made for (its ids and its sync token are that Core's).
Json &SyncManager::pendingFor(const std::string &coreId)
{
    Json &all = m_store.data()["pendingByCore"];
    if (!all.is_object())
        all = Json::object();
    Json &p = all[coreId];
    if (!p.is_array())
        p = Json::array();
    return p;
}

const Json &SyncManager::pendingOf(const std::string &coreId) const
{
    static const Json empty = Json::array();
    const Json &all = jget(m_store.data(), "pendingByCore");
    if (!all.is_object() || !all.contains(coreId) || !all.at(coreId).is_array())
        return empty;
    return all.at(coreId);
}

bool SyncManager::saveState()
{
    if (m_coreId.empty())
        return true;
    m_state["stateVersion"] = kSyncStateVersion;
    return m_store.saveFile("sync-" + m_coreId + ".json", m_state);
}

void SyncManager::addMutation(Json m, int delayMs) { addMutations(Json::array({std::move(m)}), delayMs); }

void SyncManager::addMutations(Json list, int delayMs)
{
    Json &pending = pendingFor(m_session.core().coreId());
    for (Json &m : list) {
        if (!m.contains("timestamp"))
            m["timestamp"] = isoNow();
        pending.push_back(std::move(m));
    }
    m_store.save();
    publish();   // pending Listen Later and search changes show at once
    if (!m_timer.isActive() || m_timer.remainingTime() > delayMs)
        m_timer.start(delayMs);
}

bool SyncManager::hasPending(const std::string &type) const
{
    for (const auto &m : pendingOf(m_session.core().coreId()))
        if (jstr(m, "mutationType") == type)
            return true;
    return false;
}

void SyncManager::syncNow(std::function<void(bool, const std::string &)> done)
{
    if (done)
        m_waiters.push_back(std::move(done));
    m_timer.stop();
    run();
}

void SyncManager::run()
{
    if (m_running) {
        m_again = true;
        return;
    }
    if (!m_session.ready()) {
        m_session.whenReady([this] { run(); });
        return;
    }
    if (m_session.core().coreId() != m_coreId)
        loadState();
    m_running = true;
    m_again = false;
    const Json pending = pendingOf(m_coreId);
    const std::string core = m_coreId;
    const size_t sent = pending.size();
    m_sending = sent;
    const Json token = jget(m_state, "token");
    Json body = {{"syncApiVersion", 5},
                 {"token", token.is_string() ? token : Json()},
                 {"supportsLocations", true},
                 {"supportsSmartPlaylists", true},
                 {"supportsListenLater", true},
                 {"supportsShows", true},
                 {"clientRendersPlaylistCoverImages", true},
                 {"mutations", pending},
                 {"uiLanguage", jstrOr(jget(m_store.data(), "browseSettings"), "uiLanguage", "en")}};   // Settings, app language
    m_props.set("sync", {{"state", "syncing"}});
    m_session.coreCall("/sync", body, [this, sent, core](CoreReply &r) {
        m_running = false;
        if (!r.ok() || !jstr(r.value, "status").empty())
            m_sending = 0;
        auto finish = [this](bool ok, const std::string &err) {
            m_props.set("sync", {{"state", ok ? "idle" : "error"}, {"error", ok ? Json() : Json(err)},
                                 {"token", jget(m_state, "token")}, {"at", isoNow()}});
            auto w = std::move(m_waiters);
            m_waiters.clear();
            for (auto &fn : w)
                fn(ok, err);
        };
        if (!r.ok()) {
            const std::string err = r.error.empty() ? "HTTP " + std::to_string(r.status) : r.error;
            logWarning("arcd: /sync: {}", err);
            return finish(false, err);
        }
        if (const std::string status = jstr(r.value, "status"); !status.empty()) {
            logWarning("arcd: /sync status {}", status);
            return finish(false, status);
        }
        // The Core took the mutations we sent; anything queued meanwhile stays.
        auto &pending = pendingFor(core);
        if (sent > 0)
            pending.erase(pending.begin(), pending.begin() + long(std::min(sent, pending.size())));
        m_sending = 0;
        m_store.save();
        m_sawReset = m_sawReset || jbool(r.value, "reset");
        apply(r.value);
        // Searches deleted while they were on their way: delete what they came back as.
        if (!m_dropSearches.empty()) {
            auto drop = std::move(m_dropSearches);
            m_dropSearches.clear();
            for (const auto &[id, item] : jget(jget(m_state, "sections"), "recents").items())
                if (jstr(item, "type") == "search" && std::find(drop.begin(), drop.end(), searchKey(item)) != drop.end())
                    addMutation({{"mutationType", "deleteRecent"}, {"profileId", m_session.profileId()}, {"recentId", id}}, 0);
        }
        if (jbool(r.value, "isPartial") || m_again || (pending.is_array() && !pending.empty()))
            return run();
        finish(true, {});
        const bool reset = std::exchange(m_sawReset, false);
        synced.emit(reset);
    });
}

void SyncManager::apply(const Json &reply)
{
    // The reply is applied to a copy, and its token goes into the state only together with the library it belongs to
    // (docs/arc-ux.md 40): a token kept without its changes makes every later /sync answer "no changes" for them. On
    // disk both land in one atomic write; if that write fails, memory keeps the changes and the old token, so the next
    // /sync asks for them again.
    Json next = jbool(reply, "reset") ? Json::object() : m_state;
    auto &sections = next["sections"];
    if (!sections.is_object())
        sections = Json::object();
    for (const auto &[name, idKey] : kSections) {
        const Json &sec = jget(reply, name);
        if (!sec.is_object())
            continue;
        auto &dst = sections[name];
        if (!dst.is_object())
            dst = Json::object();
        for (const char *k : {"added", "updated"})
            for (const auto &item : jget(sec, k))
                if (const std::string id = itemId(item, idKey); !id.empty())
                    dst[id] = item;
        for (const auto &item : jget(sec, "removed"))
            dst.erase(itemId(item, idKey));
    }
    if (const Json &mk = jget(reply, "markers"); mk.is_object()) {
        auto &dst = next["markers"];
        if (!dst.is_object())
            dst = Json::object();
        for (const auto &m : jget(mk, "added"))
            dst[markerKey(m)] = m;
        for (const auto &m : jget(mk, "removed"))
            dst.erase(markerKey(m));
    }
    if (const Json &ratings = jget(reply, "albumRatings"); ratings.is_object()) {
        auto &dst = next["albumRatings"];   // "<album>|<profile>" -> half stars 0..10
        if (!dst.is_object())
            dst = Json::object();
        for (const auto &r : jget(ratings, "updated")) {
            const std::string key = jstr(r, "albumId") + "|" + jstr(r, "profileId");
            if (jget(r, "rating").is_number())
                dst[key] = r["rating"];
            else
                dst.erase(key);
        }
    }
    if (const Json &ps = jget(reply, "profileSettings"); ps.is_array())
        next["profileSettings"] = ps;
    if (const Json &mo = jget(reply, "metadataObjects"); mo.is_object())
        next["metadataUpdated"] = jget(mo, "updated");
    const Json oldToken = jget(m_state, "token");
    next["token"] = jget(reply, "token");
    m_state = std::move(next);
    if (!saveState())
        m_state["token"] = oldToken;
    publish();
}

void SyncManager::publish()
{
    const std::string pid = m_session.profileId();
    const Json &sections = jget(m_state, "sections");
    auto rowsOf = [&](const std::string &name, const std::string &idKey, bool perProfile) {
        Json rows = Json::array();
        for (const auto &[id, item] : jget(sections, name).items()) {
            if (perProfile && item.contains("profileId") && !jget(item, "profileId").is_null() && jstr(item, "profileId") != pid)
                continue;
            Json row = item;
            if (row.is_object()) {
                m_session.core().expandAll(row);
                row["id"] = id;
                rows.push_back(row);
            }
        }
        return rows;
    };
    // ISO times of different precision ("...:09Z" from the Core, "...:09.123456Z" from arcd) compare as numbers.
    auto timeKey = [](const std::string &iso) {
        std::string k = iso.substr(0, std::min<size_t>(19, iso.size()));
        std::string frac;
        if (iso.size() > 19 && iso[19] == '.')
            for (size_t i = 20; i < iso.size() && std::isdigit(static_cast<unsigned char>(iso[i])); ++i)
                frac += iso[i];
        frac.resize(9, '0');
        return k + "." + frac;
    };
    auto newestFirst = [timeKey](const std::string &key) {
        return [key, timeKey](const Json &a, const Json &b) { return timeKey(jstr(a, key)) > timeKey(jstr(b, key)); };
    };
    // Pending mutations show at once (ARC's RecentManager and ListenLaterManager do the same).
    const Json &pending = pendingOf(m_coreId);
    std::set<std::string> deletedRecents;
    for (const auto &m : pending)
        if (jstr(m, "mutationType") == "deleteRecent")
            deletedRecents.insert(jstr(m, "recentId"));

    // Recents, split like ARC's RecentManager (docs/arc-protocol.md 13.2): Recent Activity "Played" is types play
    // and radio with an album, track, playlist, artist or composition (getRecentlyPlayed); "Added" is the Core's
    // add_to_library album recents (the newest imported albums, getRecentlyAdded); the search history is type search
    // (getRecentSearches). Anything else goes nowhere.
    Json played = Json::array(), added = Json::array(), searches = Json::array();
    for (auto &row : rowsOf("recents", "recentId", true)) {
        if (deletedRecents.count(jstr(row, "id")))
            continue;
        const std::string type = jstr(row, "type");
        auto has = [&](const char *k) { return jget(row, k).is_object(); };
        if ((type == "play" || type == "radio")
            && (has("album") || has("track") || has("playlist") || has("artist") || has("composition")))
            played.push_back(std::move(row));
        else if (type == "add_to_library" && has("album"))
            added.push_back(std::move(row));
        else if (type == "search")
            searches.push_back(std::move(row));
    }
    for (const auto &m : pending) {
        if (jstr(m, "mutationType") != "recent" || jstr(m, "type") != "search" || jstr(m, "profileId") != pid)
            continue;
        Json row = {{"id", "pending:" + jstr(m, "timestamp")}, {"recentId", "pending:" + jstr(m, "timestamp")},
                    {"profileId", pid}, {"time", jstr(m, "timestamp")}, {"count", 1}, {"type", "search"}, {"pending", true}};
        if (jstr(m, "objectType") == "text")
            row["text"] = jstr(m, "text");
        else
            row[jstr(m, "objectType")] = {{jstr(m, "objectType") + "Id", jstr(m, "objectId")}};
        searches.push_back(std::move(row));
    }
    std::sort(played.begin(), played.end(), newestFirst("time"));
    {   // ARC's RecentManager.getRecentlyPlayed (Recent.dedupeKeys): a play of an album that names its track stands for
        // both, so a later recent of that album or that track is the same entry; 50 at most, on Home and on the MORE page
        // (what ARC shows on a real Core, 2026-12-12).
        std::set<std::string> seen;
        Json unique = Json::array();
        for (auto &r : played) {
            std::vector<std::string> keys;
            for (const char *k : {"album", "track", "playlist", "artist", "composition"}) {
                const Json &o = jget(r, k);
                if (!o.is_object())
                    continue;
                keys.push_back(std::string(k) + ":" + jstr(o, std::string(k) + "Id"));
                if (std::string(k) == "album" && jget(r, "track").is_object())
                    continue;   // album and track: both keys
                break;
            }
            if (keys.empty() || std::any_of(keys.begin(), keys.end(), [&](const std::string &k) { return seen.count(k); }))
                continue;
            seen.insert(keys.begin(), keys.end());
            unique.push_back(std::move(r));
            if (unique.size() == 50)
                break;
        }
        played = std::move(unique);
    }
    std::sort(added.begin(), added.end(), newestFirst("time"));
    std::sort(searches.begin(), searches.end(), newestFirst("time"));
    {   // ARC's RecentManager._getRecents(["search"], 10) (docs/arc-ux.md 35, 38, 42): newest first, tag recents left
        // out, each dedupe key (the text of a typed search, the tapped object) once, a recent whose object cannot be
        // read skipped, stopping at ten. Each row carries what it shows: the text, or the object's name, picture and
        // (an album) its artist. The Search tab shows the first three, the focused empty field all ten.
        std::set<std::string> seen;
        std::vector<std::string> want;
        Json unique = Json::array();
        for (auto &r : searches) {
            if (unique.size() == 10)
                break;
            if (jget(r, "tag").is_object() || !seen.insert(searchKey(r)).second || !describeSearch(r, want))
                continue;
            unique.push_back(std::move(r));
        }
        searches = std::move(unique);
        std::vector<std::string> ask;
        for (const auto &id : want)
            if (m_searchAsked.insert(id).second)
                ask.push_back(id);
        if (!ask.empty() && fetchObjects) {
            const std::string core = m_coreId;
            fetchObjects(ask, [this, ask, core](bool ok, const Json &objs) {
                for (const auto &id : ask)
                    m_searchAsked.erase(id);
                if (!ok || core != m_coreId)
                    return;
                for (const auto &id : ask) {
                    const Json &o = jget(objs, id);
                    if (o.is_object() && !o.empty())
                        m_searchObjects[id] = o;
                    else if (!m_session.offline())   // offline, "not known here" is not "gone"
                        m_searchUnreadable.insert(id);
                }
                publish();
            });
        }
    }
    m_models.rows("recents", {"id"})->setRows(played);
    m_models.rows("searchRecents", {"id"})->setRows(searches);
    m_models.rows("recentlyAdded", {"id"})->setRows(added);

    // Listen Later: the current profile's items, newest first, with the pending adds and removes applied.
    std::map<std::string, Json> ll;
    for (const auto &[key, item] : jget(sections, "listenLaterItems").items())
        if (item.is_object() && (jget(item, "profileId").is_null() || jstr(item, "profileId") == pid))
            ll[key] = item;
    for (const auto &m : pending) {
        const std::string t = jstr(m, "mutationType");
        if ((t != "addListenLaterItem" && t != "removeListenLaterItem") || jstr(m, "profileId") != pid)
            continue;
        const Json item = {{"objectId", jstr(m, "objectId")}, {"objectType", jstr(m, "objectType")}, {"profileId", pid},
                           {"timestamp", jstr(m, "timestamp")}, {"status", "listenLater"}};
        const std::string key = listenLaterKey(item);
        if (t == "removeListenLaterItem") {
            ll.erase(key);
            ll.erase(listenLaterKey(Json {{"objectType", jstr(m, "objectType")}, {"objectId", jstr(m, "objectId")}, {"profileId", nullptr}}));
        } else {
            ll[key] = item;
        }
    }
    Json later = Json::array();
    for (auto &[key, item] : ll) {
        Json row = item;
        m_session.core().expandAll(row);
        row["id"] = key;
        if (!row.contains("status") || row["status"].is_null())
            row["status"] = "listenLater";
        later.push_back(std::move(row));
    }
    std::sort(later.begin(), later.end(), newestFirst("timestamp"));
    m_models.rows("listenLater", {"id"})->setRows(later);
    m_models.rows("playlists", {"id"})->setRows(rowsOf("playlists", "playlistId", false));
    m_models.rows("tags", {"id"})->setRows(rowsOf("tags", "tagId", false));
    m_models.rows("playlistFolders", {"id"})->setRows(rowsOf("playlistFolders", "playlistFolderId", false));
    // The profile's album ratings and the markers, with what is not sent yet.
    Json ratings = Json::object();
    const std::string mine = "|" + m_session.profileId();
    for (const auto &[k, v] : jget(m_state, "albumRatings").items())
        if (k.ends_with(mine))
            ratings[k.substr(0, k.size() - mine.size())] = v;
    for (const auto &m : pending)
        if (jstr(m, "mutationType") == "albumRating" && jstr(m, "profileId") == m_session.profileId()) {
            if (jget(m, "rating").is_number())
                ratings[jstr(m, "albumId")] = m["rating"];
            else
                ratings.erase(jstr(m, "albumId"));
        }
    m_props.set("albumRatings", ratings);
    Json marks = jget(m_state, "markers").is_object() ? jget(m_state, "markers") : Json::object();
    for (const auto &m : pending) {
        const std::string t = jstr(m, "mutationType");
        if (t == "addMarker")
            marks[markerKey(m)] = {{"objectType", jget(m, "objectType")}, {"objectId", jget(m, "objectId")}, {"profileId", jget(m, "profileId")},
                                   {"marker", jget(m, "marker")}};
        else if (t == "removeMarker")
            marks.erase(markerKey(m));
    }
    Json markers = Json::array();
    for (const auto &[k, m] : marks.items())
        markers.push_back(m);
    m_props.set("markers", markers);
    m_props.set("profileSettings", jget(m_state, "profileSettings").is_array() ? jget(m_state, "profileSettings") : Json::array());
}

} // namespace arc
