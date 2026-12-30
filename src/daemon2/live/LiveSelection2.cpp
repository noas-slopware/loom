// LiveSource2: Roon's selection bar (selectionbar_unified, selectionbars.broo in the client's ui.broox, client 2.75 build
// 1728) and everything it reaches with several items at once: the bar's own buttons per surface, the play button's menu
// (play_button_logic / pawmasher_menu), the ⋯ (add_menu with lists or a browser selection), Merge (dialog_merge_performers /
// dialog_merge_works), Remove (playlist items), Delete (playlists, tags), the multi editor (MultiTrackEdit / MultiAlbumEdit +
// ManyTrackEdit / ManyAlbumEdit), the delete preview for N items, and "Select all" on a paged browser (VirtualQuery
// SelectAll / GetSelected). docs/ipc-protocol.md "Selection bar" is the contract.
#include "LiveSource2.h"
#include "LiveEditors2.h"
#include "LiveRows2.h"
#include "RowExtras2.h"
#include "ItemMenu2.h"
#include "PagedQuery2.h"

#include "daemon2/Ipc.h"

#include "roon2/intern/Args.h"
#include "roon2/intern/Calls.h"
#include "roon2/intern/EditCalls.h"
#include "roon2/intern/GapCalls.h"
#include "roon2/intern/MoreCalls.h"
#include "roon2/intern/PageCalls.h"
#include "roon2/intern/PlaylistCalls.h"
#include "roon2/intern/ProfileData.h"
#include "roon2/intern/SelectionCalls.h"
#include "roon2/intern/Session.h"
#include "roon2/intern/Wire.h"

#include "base/Json.h"
#include "base/Loop.h"
#include "base/Strings.h"

#include <algorithm>
#include <format>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace loom::daemon2 {

using namespace loom::intern2;
using namespace loom::daemon2::live;
using loom::base::Bytes;
using loom::base::Json;
using loom::base::jbool;
using loom::base::jget;
using loom::base::jhas;
using loom::base::jint;
using loom::base::jstr;

namespace {

// "oids": ["123", 456, ...] (strings, as every row carries them, or numbers).
std::vector<uint64_t> oidList(const Json &args, const char *key = "oids")
{
    std::vector<uint64_t> out;
    for (const Json &v : asArray(jget(args, key))) {
        uint64_t o = 0;
        if (v.is_string())
            o = loom::base::parseUInt64(v.get<std::string>()).value_or(0);
        else if (v.is_number_unsigned() || v.is_number_integer())
            o = v.get<uint64_t>();
        if (o)
            out.push_back(o);
    }
    return out;
}

size_t countDistinct(std::vector<uint64_t> v)
{
    std::sort(v.begin(), v.end());
    return size_t(std::unique(v.begin(), v.end()) - v.begin());
}

Json oidsJson(const std::vector<uint64_t> &oids)
{
    Json a = Json::array();
    for (uint64_t o : oids)
        a.push_back(std::to_string(o));
    return a;
}

std::string baseTypeOf(const std::string &kind)
{
    if (kind == "album")
        return "AlbumBase";
    if (kind == "artist" || kind == "composer")
        return "PerformerBase";
    if (kind == "work")
        return "WorkBase";
    return "TrackBase";
}

// The id a row and the Core's own selection agree on (GetSelected may answer other object ids than the page rows'):
// AlbumId, TrackId, PerformerId, WorkId, or the HistoryPlay's HistoryPlayId.
std::string stableKey(const RoonObject *o)
{
    if (!o)
        return {};
    for (const char *f : {"AlbumId", "TrackId", "PerformerId", "WorkId", "HistoryPlayId"})
        if (o->fields.contains(f))
            return std::string(f) + ":" + o->field(f).toString();
    return {};
}

int sourceOf(const RoonObject &o) { return o.field("Source").toInt(); }

std::string serviceOfContent(int content)
{
    return content & 128 ? "tidal" : content & 256 ? "qobuz" : content & 2048 ? "kkbox" : content & 4096 ? "nugs" : "";
}

// merge_text / dialog title per kind. The bar says "Merge composers" for composers; the dialog behind it is Roon's
// dialog_merge_performers, titled "Merge artists".
std::string mergeLabel(const std::string &kind)
{
    return kind == "composer" ? "Merge composers" : kind == "work" ? "Merge compositions" : "Merge artists";
}

// dialog_merge_performers' album line (n = MainPerformerAlbumCountIncludingHidden, h = n - MainPerformerAlbumCount).
std::string mergeAlbumsText(int n, int h)
{
    if (n <= 0)
        return {};
    if (n == h)
        return n == 1 ? "1 hidden album" : std::format("{} hidden albums", n);
    if (n == 1)
        return "1 album";
    if (h == 1)
        return std::format("{} albums (including 1 hidden album)", n);
    if (h == 0)
        return std::format("{} albums", n);
    return std::format("{} albums (including {} hidden albums)", n, h);
}

} // namespace

// ---- the selection ----------------------------------------------------------------------------------------------------

// The objects a selection names: `oids` (rows' oids, in view order), duplicates and unknown objects dropped.
std::vector<uint64_t> LiveSource2::selectionObjects(const std::string &kind, const Json &args) const
{
    std::vector<uint64_t> out;
    if (!m_session)
        return out;
    const ObjectGraph &g = m_session->graph();
    std::vector<uint64_t> asked = oidList(args);
    for (uint64_t &o : asked)
        o = menuTarget(kind, o);
    // A set of thousands of ids costs more than sorting them once to see that none comes twice.
    std::set<uint64_t> seen;
    const bool twice = countDistinct(asked) != asked.size();
    out.reserve(asked.size());
    for (uint64_t t : asked)
        if (t && g.object(t) && (!twice || seen.insert(t).second))
            out.push_back(t);
    return out;
}

bool LiveSource2::handleSelectionCommand(const std::string &command, const Json &args)
{
    static const std::set<std::string> mine{"playSelection", "selectionBar", "selectionBarClear", "mergeLoad", "mergeCommit",
                                            "mergeClear", "deletePlaylists", "deleteTags", "playlistRemoveItems"};
    // Commands that take a selection: `oids`, or Roon's "Select all" of a paged browser ({page, all: true, except?}).
    static const std::set<std::string> takesSelection{"itemMenu", "itemAction", "previewDelete", "editLoad", "itemExport",
                                                      "loadTagsFor", "playSelection", "mergeLoad", "libHide", "libReScan",
                                                      "libReIdentify", "libReAnalyze", "historyDelete", "historyMove"};
    const bool all = jbool(args, "all") && !jstr(args, "page").empty();
    const bool hasList = jget(args, "oids").is_array();
    const bool multiSave = command == "editSave" && !m_multiEditOids.empty() && (hasList || !jhas(args, "oid"));
    if (!mine.contains(command) && !(takesSelection.contains(command) && (all || hasList)) && !multiSave)
        return false;
    if (!m_session || m_session->state() != Session::State::Ready)
        return true;

    if (all && takesSelection.contains(command)) {
        // VirtualQuery::SelectAll + GetSelected on the page's query, minus the rows deselected afterwards (`except`), then
        // the command with the list. History plays go in `plays` (historyDelete / historyMove's own key).
        const std::string page = jstr(args, "page");
        PagedQuery2 *q = browserQuery(page);
        if (!q) {
            m_roon.notify("That list has no Select all.");
            return true;
        }
        const auto life = m_life.guard();
        q->selectAll([this, life, command, args](std::vector<uint64_t> oids) {
            if (!life || !m_session)
                return;
            if (oids.empty()) {
                m_roon.notify("Roon didn't select anything.");
                return;
            }
            const ObjectGraph &g = m_session->graph();
            std::set<uint64_t> exceptOids;
            std::set<std::string> exceptKeys;
            for (uint64_t o : oidList(args, "except")) {
                exceptOids.insert(o);
                if (const std::string k = stableKey(g.object(o)); !k.empty())
                    exceptKeys.insert(k);
            }
            if (!exceptOids.empty())
                std::erase_if(oids, [&](uint64_t o) { return exceptOids.contains(o) || exceptKeys.contains(stableKey(g.object(o))); });
            // Nothing else holds what GetSelected sent: keep it while the menu, editor or dialog that follows names it (until
            // the next Select all or selectionBarClear).
            for (uint64_t o : std::exchange(m_selectionHeld, std::vector<uint64_t>{}))
                m_session->release(o);
            for (uint64_t o : oids)
                m_session->retain(o);
            m_selectionHeld = oids;
            Json a = args;
            a.erase("all");
            a.erase("page");
            a.erase("except");
            a[command == "historyDelete" || command == "historyMove" ? "plays" : "oids"] = oidsJson(oids);
            handleCommand(command, a);
        });
        return true;
    }

    // The folder browser (GMS.type 'folderbrowser', ED-054): a selection with folders in it stands for the tracks under them.
    // Roon selects the rows on the Core's VirtualFolderItemQuery and reads GetSelectedTracksRecursive (⋯:
    // folderbrowserselection -> get_selected_tracks_recursive; the bar: SelectedTrackCountRecursive + " tracks selected").
    // loomd does the same on its folder query, then runs the command (or draws the bar) as a track selection.
    if (hasList && m_folderItems && (command == "selectionBar" || takesSelection.contains(command))) {
        const ObjectGraph &g = m_session->graph();
        const std::vector<uint64_t> asked = oidList(args);
        const bool hasFolder = std::any_of(asked.begin(), asked.end(), [&](uint64_t o) {
            const RoonObject *ob = g.object(o);
            return ob && ob->typeName.ends_with(".Folder");
        });
        if (hasFolder) {
            const auto life = m_life.guard();
            m_folderItems->selectRecursiveTracks(asked, [this, life, command, args](std::vector<uint64_t> tracks) {
                if (!life || !m_session)
                    return;
                if (command == "selectionBar") {
                    Json h = asObject(jget(args, "hint"));
                    h["count"] = int(tracks.size());
                    selectionBar(jstr(args, "surface"), "track", tracks, h);
                    return;
                }
                if (tracks.empty()) {
                    m_roon.notify("Some of the selected items aren't loaded any more; select them again.");
                    return;
                }
                // Nothing else holds what GetSelectedTracksRecursive sent: keep it while the menu, editor or dialog that
                // follows names it (until the next selection or selectionBarClear).
                for (uint64_t o : std::exchange(m_selectionHeld, std::vector<uint64_t>{}))
                    m_session->release(o);
                for (uint64_t o : tracks)
                    m_session->retain(o);
                m_selectionHeld = tracks;
                Json a = args;
                a["kind"] = "track";
                a["oids"] = oidsJson(tracks);
                handleCommand(command, a);
            });
            return true;
        }
    }

    const std::string kind = jstr(args, "kind");
    // Every named item must still be there: a selection is never acted on in part.
    auto resolved = [&](const std::string &k, std::vector<uint64_t> &out) {
        out = selectionObjects(k, args);
        const size_t distinct = countDistinct(oidList(args));
        if (out.empty() || out.size() < distinct) {
            m_roon.notify("Some of the selected items aren't loaded any more; select them again.");
            return false;
        }
        return true;
    };
    std::vector<uint64_t> oids;
    if (command == "itemMenu") {
        if (!resolved(kind, oids))
            return true;
        if (oids.size() == 1)
            itemMenu(kind, oids.front(), asObject(jget(args, "hint")));
        else
            selectionMenu(kind, oids, asObject(jget(args, "hint")));
        return true;
    }
    if (command == "itemAction") {
        if (!resolved(kind, oids))
            return true;
        if (oids.size() == 1)
            itemAction(kind, oids.front(), jstr(args, "action"), asObject(jget(args, "args")));
        else if (!oids.empty())
            selectionAction(kind, oids, jstr(args, "action"), asObject(jget(args, "args")));
        return true;
    }
    if (command == "previewDelete") {
        if (resolved(kind, oids))
            previewDeleteMany(kind, oids);
        return true;
    }
    if (command == "editLoad") {
        if (!resolved(kind, oids))
            return true;
        if (oids.size() == 1)
            loadEditInfo(kind, oids.front());
        else if (!oids.empty())
            loadMultiEdit(kind, oids);
        return true;
    }
    if (command == "editSave") {
        saveMultiEdit(args);
        return true;
    }
    if (command == "itemExport") {
        if (!resolved(kind, oids))
            return true;
        if (oids.size() == 1)
            exportItem(kind, oids.front());
        else if (!oids.empty())
            exportItems(kind, oids);
        return true;
    }
    if (command == "loadTagsFor") {
        // Add to tag for a selection: every item goes into the kind's EditExplicitTagParameters list (tagTarget).
        static const std::set<std::string> kinds = {"album", "track", "artist", "composer", "work", "playlist", "tag", "genre"};
        if (!kinds.contains(kind)) {
            m_roon.notify("Roon can't tag that.");
            return true;
        }
        if (!resolved(kind, oids))
            return true;
        m_tagTargetKind = kind;
        m_tagTargets = oids;
        m_tagTarget = 0;
        loadTags();
        return true;
    }
    if (command == "libHide" || command == "libReScan" || command == "libReIdentify" || command == "libReAnalyze"
        || command == "historyDelete" || command == "historyMove" || command == "mergeLoad" || command == "playSelection") {
        // Lists already (or a resolved Select all): the commands' own handlers below / in LiveEdit2.
        if (command == "playSelection") {
            if (resolved(kind, oids))
                playSelection(kind, oids, jstr(args, "how"));
            return true;
        }
        if (command == "mergeLoad") {
            if (resolved(kind, oids))
                loadMerge(kind, oids);
            return true;
        }
        return false;
    }
    if (command == "selectionBar") {
        const std::string surface = jstr(args, "surface");
        const Json hint = asObject(jget(args, "hint"));
        if (jbool(args, "all") && browserQuery(jstr(args, "page"))) {
            // Select all on a paged browser: the count is the query's; nothing is resolved until a button is pressed.
            std::vector<uint64_t> none;
            Json h = hint;
            const std::vector<uint64_t> except = oidList(args, "except");
            h["count"] = std::max(0, browserQuery(jstr(args, "page"))->total() - int(std::set<uint64_t>(except.begin(), except.end()).size()));
            selectionBar(surface, kind, none, h);
        } else {
            // The bar counts what the frontend selected, even while a row's object is being reloaded.
            Json h = hint;
            if (!jhas(h, "count")) {
                const std::vector<uint64_t> asked = oidList(args);
                h["count"] = int(std::set<uint64_t>(asked.begin(), asked.end()).size());
            }
            selectionBar(surface, kind, selectionObjects(kind, args), h);
        }
        return true;
    }
    if (command == "selectionBarClear") {
        for (uint64_t o : std::exchange(m_selectionHeld, std::vector<uint64_t>{}))
            m_session->release(o);
        m_roon.setSelectionBar(Json::object());
        return true;
    }
    if (command == "mergeCommit") {
        commitMerge(loom::base::parseUInt64(jstr(args, "primary")).value_or(0));
        return true;
    }
    if (command == "mergeClear") {
        ++m_mergeSeq;
        for (uint64_t o : std::exchange(m_mergeHeld, std::vector<uint64_t>{}))
            m_session->release(o);
        m_mergeItems.clear();
        m_mergeKind.clear();
        m_roon.setMergeInfo(Json::object());
        return true;
    }
    if (command == "deletePlaylists") {
        // confirm_and_delete_playlists -> _deleteplaylists: one Playlists delete per playlist, as the single Delete does.
        if (!resolved("playlist", oids))
            return true;
        for (uint64_t o : oids)
            handleCommand("deletePlaylist", Json::object({{"oid", std::to_string(o)}}));
        return true;
    }
    if (command == "deleteTags") {
        // confirm_and_delete_tags -> Library.method_delete_tags: one Library::DeleteTags with every tag.
        std::vector<uint64_t> tags;
        if (!resolved("tag", tags))
            return true;
        const auto life = m_life.guard();
        const size_t n = tags.size();
        sendCall(m_session->serviceOid("Library"), calls::deleteTags(tags), n == 1 ? std::string("Deleted tag.") : std::format("Deleted {} tags.", n),
                 "Roon didn't delete the tags (%1).", [this, life] {
            if (life)
                loadList("tags", Json::object());
        });
        return true;
    }
    if (command == "playlistRemoveItems") {
        // remove_click on a playlist page: Playlists::RemoveItems(Playlist, IEnumerable<PlaylistItem>) with every selected
        // item (after Roon's confirm, docs "Selection bar"), then the page reads its items back.
        const std::vector<uint64_t> items = oidList(args, "items");
        if (!m_playlistOid || items.empty())
            return true;
        const uint64_t pl = m_playlistOid;
        const auto life = m_life.guard();
        sendCall(m_session->serviceOid("Playlists"), calls::playlistRemoveItems(pl, items),
                 items.size() == 1 ? std::string("Removed 1 item from the playlist.") : std::format("Removed {} items from the playlist.", items.size()),
                 "Roon didn't remove them (%1).", [this, life, pl] {
            if (life)
                loom::base::Timer::singleShot(400, [this, life, pl] {
                    if (life)
                        handleCommand("openPlaylist", Json::object({{"oid", std::to_string(pl)}}));
                }, life, m_loop);
        });
        return true;
    }
    return true;
}

// ---- the bar ------------------------------------------------------------------------------------------------------------

// selectionBar {surface, kind, count, countText, selectAll, play, more, edit?, merge?, remove?, delete?}: the bar's buttons as
// Roon's selectionbar_unified draws them for that GMS type (selectionbars.broo:46-590).
void LiveSource2::selectionBar(const std::string &surface, const std::string &kind, const std::vector<uint64_t> &oids, const Json &hint)
{
    const ObjectGraph &g = m_session->graph();
    const bool smallscreen = jbool(hint, "smallscreen");
    const int count = jhas(hint, "count") ? jint(hint, "count") : int(oids.size());
    static const std::set<std::string> browsers = {"albums", "tracks", "artists", "composers", "works", "history", "tags",
                                                   "playlists", "playlist", "liveRadio"};
    Json bar = Json::object();
    bar["surface"] = surface;
    bar["kind"] = kind;
    bar["oids"] = oidsJson(oids);
    bar["count"] = count;
    // selectionbar_customcount: "N selected" (the folder browser counts tracks: "N tracks selected").
    bar["countText"] = surface == "folder" ? std::format("{} tracks selected", count) : std::format("{} selected", count);
    // The ▾ menu (menu_selection): "Select all" / "Select none"; has_select_all is the page's own method (the browsers).
    // Listen Later (surface listenLater, component_view_all_listen_later): the row covers toggle one kind at a time (the
    // selection's type: album / showalbum, track / showtrack, performer), the page registers no ^A, so no ▾; count, play
    // and ⋯ (itemMenu with hint.context listenLater) as for any list of that kind.
    bar["selectAll"] = browsers.contains(surface);
    bar["selectMenu"] = Json::array({Json{{"id", "selectAll"}, {"label", "Select all"}}, Json{{"id", "selectNone"}, {"label", "Select none"}}});
    const bool browserSelection = surface == "albums" || surface == "tracks" || surface == "artists" || surface == "composers"
                                  || surface == "works" || surface == "history" || surface == "folder";
    // The play button: shown when the count is above 0 and play_button_logic leaves a button.
    const RoonObject *first = oids.empty() ? nullptr : g.object(oids.front());
    bar["play"] = count > 0 ? selectionPlayActions(kind == "playlistItem" ? std::string("track") : kind, count, browserSelection,
                                                   m_roon.playActionLists(), first && first->field("IsShow").toBool())
                            : Json::array();
    // ⋯: menu_button_visible (every selection type but 'label').
    bar["more"] = count > 0 && kind != "label";
    // Edit: edit_visible is the history browser only (dialog_edit_history: historyDelete / historyMove).
    if (surface == "history")
        bar["edit"] = Json{{"label", "Edit"}};
    // Merge: merge_visible / merge_text / merge_click.
    auto allLocal = [&] {
        for (uint64_t o : oids) {
            const RoonObject *x = g.object(o);
            if (!x || sourceOf(*x) != 1)
                return false;
        }
        return !oids.empty();
    };
    bool merge = false;
    std::string mergeKind = kind;
    if (!smallscreen) {
        if (surface == "artists" || surface == "composers" || surface == "works")
            merge = count > 1 && count < 31;
        else if (surface == "composer")   // composerdetails: its works, every one a library work
            merge = kind == "work" && count > 1 && count < 31 && allLocal();
        else if (kind == "artist" || kind == "composer" || kind == "work")
            merge = count > 1 && allLocal();
        if (surface == "composers")
            mergeKind = "composer";
        else if (surface == "works" || surface == "composer")
            mergeKind = "work";
    }
    if (merge)
        bar["merge"] = Json{{"label", mergeLabel(mergeKind)}, {"kind", mergeKind}};
    // Remove: a playlist page (not read-only, not a phone layout); remove_click asks first.
    if (surface == "playlist" && !smallscreen) {
        const RoonObject *pl = g.object(m_playlistOid);
        if (pl && !pl->field("IsReadOnly").toBool()) {
            const std::string name = loom::base::trimmed(pl->str("Name"));
            bar["remove"] = Json{{"label", "Remove"},
                                 {"confirmTitle", "Delete playlist items"},
                                 {"confirmText", count == 1 ? std::format("Are you sure you want to remove 1 item from the playlist {}?", name)
                                                            : std::format("Are you sure you want to remove {} items from the playlist {}?", count, name)},
                                 {"buttons", "YESNO"}};
        }
    }
    // Delete: the playlist and tag browsers, every selected item IsDeletable (not a phone layout).
    if ((surface == "playlists" || surface == "tags") && !smallscreen) {
        bool deletable = !oids.empty();
        std::vector<std::string> names;
        for (uint64_t o : oids) {
            const RoonObject *x = g.object(o);
            if (!x || !x->field("IsDeletable").toBool())
                deletable = false;
            if (x)
                names.push_back(loom::base::trimmed(x->str("Name")));
        }
        if (deletable) {
            const bool tags = surface == "tags";
            const int n = int(oids.size());
            Json d{{"label", "Delete"}, {"enabled", true}};
            // confirm_and_delete_playlists / confirm_and_delete_tags
            d["confirmTitle"] = n == 1 ? std::string(tags ? "Delete 1 tag" : "Delete 1 playlist")
                                       : std::format("Delete {} {}", n, tags ? "tags" : "playlists");
            if (tags)
                d["confirmText"] = n == 1 ? std::format("Are you sure you want to delete the tag \"{}\"?", names.front())
                                          : std::format("Are you sure you want to delete {} tags?", n);
            else
                d["confirmText"] = (n == 1 ? std::format("Are you sure you want to delete the playlist \"{}\"?", names.front())
                                           : std::format("Are you sure you want to delete {} playlists?", n))
                                   + "\n\nDeleting playlists cannot be undone.";
            d["buttons"] = tags ? "YESNO" : "DELETECANCEL";
            d["call"] = Json{{"method", tags ? "deleteTags" : "deletePlaylists"}, {"args", Json{{"oids", oidsJson(oids)}}}};
            bar["delete"] = d;
        }
    }
    m_roon.setSelectionBar(bar);
}

// ---- the ⋯ for several items ----------------------------------------------------------------------------------------------

void LiveSource2::selectionMenu(const std::string &kind, const std::vector<uint64_t> &oids, const Json &hint)
{
    const ObjectGraph &g = m_session->graph();
    const Bytes profile = m_session->profileId();
    SelectionFacts f;
    f.kind = kind;
    for (uint64_t o : oids)
        f.oids.push_back(std::to_string(o));
    f.context = jstr(hint, "context");
    f.smallscreen = jbool(hint, "smallscreen");
    f.tagOid = jstr(hint, "tagOid");
    f.browserSelection = jbool(hint, "browser") || f.context == "tracks" || f.context == "grid";
    std::set<std::string> services;
    bool first = true;
    for (uint64_t o : oids) {
        const RoonObject *x = g.object(o);
        if (!x)
            continue;
        const Value source = x->field("Source");
        const bool library = source.isValid() && source.toInt() == 1;
        if (library)
            ++f.libraryObjects;
        if (profileFlag(x->field("IsFavorite"), profile))
            ++f.favorites;
        if (profileFlag(x->field("IsBanned"), profile))
            ++f.banned;
        if (profileFlag(x->field("IsListenLater"), profile))
            ++f.listenLater;
        const bool show = x->field("IsShow").toBool();
        if (show)
            ++f.shows;
        if (first)
            f.firstIsShow = show;
        first = false;
        const int content = x->field("ContentSource").toInt();
        if (content & 1)
            ++f.localContent;
        services.insert(serviceOfContent(content));
        const bool copy = x->field("LibraryTrackId").toULongLong() != 0 || x->field("LibraryAlbumId").toULongLong() != 0;
        if (!library && (copy || show))
            ++f.blockedForAdd;
        if (x->field("IsDeletable").toBool())
            ++f.deletable;
    }
    if (services.size() == 1)
        f.commonService = *services.begin();
    // The Core's switches, as the single menu reads them.
    auto svcFlag = [&](const char *service, const char *field) {
        const RoonObject *s = g.object(m_session->serviceOid(service));
        const Value v = s ? s->field(field) : Value();
        return !v.isValid() || v.toBool();
    };
    f.supportsGlobalBans = svcFlag("Library", "SupportsGlobalBans");
    f.hasStreamingService = !asArray(m_roon.services()).empty();
    f.playLists = m_roon.playActionLists();
    // Export of several playlists isn't built in loomd (Roon exports them one after another): left out, like every entry
    // loomd can't serve.
    Json menu = buildSelectionMenu(f);
    if (kind == "playlist") {
        Json kept = Json::array();
        for (const Json &e : asArray(jget(menu, "entries")))
            if (jstr(e, "id") != "export")
                kept.push_back(e);
        menu["entries"] = std::move(kept);
    }
    Json m = Json::object();
    m["kind"] = kind;
    m["oids"] = oidsJson(oids);
    m["count"] = int(oids.size());
    m["selection"] = true;
    m["title"] = jstr(jget(menu, "header"), "title");
    m["menu"] = std::move(menu);
    if (jhas(hint, "req"))
        m["req"] = jget(hint, "req");   // whose answer this is, as in the menu of one item
    m_roon.setTrackMenu(std::move(m));
    m_roon.props().resend("trackMenu");   // answers every itemMenu, also one equal to the last (issue #18)
}

// The ⋯ entries' actions on several items, each as one Core call per client batch (brooexposure_BROKERLibrary.method_*).
void LiveSource2::selectionAction(const std::string &kind, const std::vector<uint64_t> &oids, const std::string &action, const Json &args)
{
    const ObjectGraph &g = m_session->graph();
    const Bytes profile = m_session->profileId();
    const uint64_t library = m_session->serviceOid("Library");
    const uint64_t playlists = m_session->serviceOid("Playlists");
    const std::string k = kind == "composer" ? "artist" : kind;
    const std::string base = baseTypeOf(kind);
    const size_t batch = calls::selectionBatch(kind);
    const std::string what = selectionCountText(kind, int(oids.size()), false);
    auto batches = [&](auto &&make) {
        std::vector<Call> out;
        for (size_t i = 0; i < oids.size(); i += batch)
            out.push_back(make(std::vector<uint64_t>(oids.begin() + long(i), oids.begin() + long(std::min(oids.size(), i + batch)))));
        return out;
    };
    if (action == "favorite" || action == "unfavorite" || action == "ban" || action == "unban") {
        if (k != "track" && k != "album" && k != "artist" && k != "work")
            return;
        const FavBan state = action == "favorite" ? FavBan::Favorite : action == "ban" ? FavBan::Ban : FavBan::None;
        std::vector<Call> cs = batches([&](const std::vector<uint64_t> &part) {
            std::vector<Bytes> links;
            for (uint64_t o : part)
                if (const RoonObject *x = g.object(o))
                    links.push_back(linkFor(*x, k));
            return calls::favoriteOrBan(profile, base, links, state);
        });
        sendLibraryCalls(cs, "Roon didn't change them (%1).", {},
                         action == "favorite" ? std::format("Added {} to favourites.", what)
                         : action == "unfavorite" ? std::format("Removed {} from favourites.", what)
                         : action == "ban" ? std::format("Banned {}.", what) : std::format("Unbanned {}.", what));
        return;
    }
    if (action == "listenLater" || action == "removeListenLater") {
        if (k != "track" && k != "album" && k != "artist")
            return;
        const int state = action == "listenLater" ? 1 : 0;   // ListenLaterState Pending / None
        sendLibraryCalls(batches([&](const std::vector<uint64_t> &part) { return calls::setListenLaterList(profile, base, part, state); }),
                         "Roon didn't change Listen Later (%1).", {},
                         state ? std::format("Added {} to Listen Later.", what) : std::format("Removed {} from Listen Later.", what));
        return;
    }
    if (action == "addLibrary") {
        // RootBase.method_add_many_to_library: the tracks (albums) not in the library yet, one AddToLibrary.
        if (k != "track" && k != "album")
            return;
        std::vector<uint64_t> add;
        for (uint64_t o : oids)
            if (const RoonObject *x = g.object(o); x && x->field(k == "track" ? "LibraryTrackId" : "LibraryAlbumId").toULongLong() == 0)
                add.push_back(o);
        if (add.empty())
            return;
        sendCall(library, calls::addToLibraryList(profileObjectOid(), base, add),
                 std::format("Adding {} to your library.", selectionCountText(kind, int(add.size()), false)), std::string());
        return;
    }
    if (action == "playlist" || action == "newPlaylist") {
        const std::string name = loom::base::trimmed(jstr(args, "name"));
        const bool skipDuplicates = jbool(args, "excludeDuplicates");
        auto addTo = [this, k, oids, playlists, what, skipDuplicates](uint64_t pl, const std::string &plName) {
            const ObjectGraph &gr = m_session->graph();
            const std::string ok = std::format("Added {} to {}.", what, plName);
            const std::string failed = "Roon didn't add them to the playlist (%1).";
            // "Skip duplicates" / "Add only new tracks" (dialog_playlist_duplicate_warning): method_add_* with
            // exclude_duplicates = InsertMediaUnified when the Core has SupportsPlaylistInsertionParameters.
            const RoonObject *svcObj = gr.object(playlists);
            if (skipDuplicates && svcObj && svcObj->field("SupportsPlaylistInsertionParameters").toBool()) {
                std::string kindArg = k == "artist" ? "performers" : k == "composer" ? "composers" : k == "performance" ? "performances"
                                    : k == "playlist" ? "playlists" : "media";
                std::vector<uint64_t> items;
                for (uint64_t o : oids) {
                    const RoonObject *x = gr.object(o);
                    if (kindArg != "media")
                        items.push_back(o);
                    else if (x && k == "album" && x->field("AlbumId").isValid())
                        items.push_back(x->field("AlbumId").toULongLong());
                    else if (x && x->field("TrackId").isValid())
                        items.push_back(x->field("TrackId").toULongLong());
                }
                if (!items.empty())
                    sendCall(playlists, calls::playlistInsertUnified(m_session->remoting(), pl, profileObjectOid(), true, kindArg, items), ok, failed);
                return;
            }
            if (k == "album") {
                sendCall(playlists, calls::playlistAddAlbums(pl, oids), ok, failed);
            } else if (k == "artist") {
                sendCall(playlists, calls::playlistAddPerformers(pl, oids), ok, failed);
            } else if (k == "playlist") {
                sendCall(playlists, calls::playlistAddPlaylists(profileObjectOid(), pl, oids), ok, failed);
            } else {
                std::vector<uint64_t> ids;
                for (uint64_t o : oids)
                    if (const RoonObject *t = gr.object(o); t && t->field("TrackId").isValid())
                        ids.push_back(t->field("TrackId").toULongLong());
                if (!ids.empty())
                    sendCall(playlists, calls::playlistAddMedia(pl, ids), ok, failed);
            }
        };
        if (action == "playlist") {
            const uint64_t pl = loom::base::parseUInt64(jstr(args, "playlist")).value_or(0);
            const RoonObject *plo = g.object(pl);
            if (pl)
                addTo(pl, plo ? loom::base::trimmed(plo->str("Name")) : std::string("the playlist"));
            return;
        }
        if (name.empty())
            return;
        // dialog_playlist_picker_v2's "New playlist" in the open folder (`folder`: a playlistFolders id): Roon's
        // Playlists.CreatePlaylist(profile, name, overwrite, folderid) = CreatePlaylistFromParameters(PlaylistParameters
        // {Profile, Name, PlaylistFolderId}), then the items go in (add_media / add_albums / ...).
        if (const std::string folderHex = jstr(args, "folder"); !folderHex.empty()) {
            const PlaylistCall c = createPlaylistCall(m_session->remoting(), profileObjectOid(), name, loom::base::fromHex(folderHex));
            const auto life = m_life.guard();
            m_session->call(playlists, "Playlists", c.method, c.paramTypes, c.args, [this, life, name, addTo](const CallResult &r) {
                if (!life)
                    return;
                if (!r.success) {
                    m_roon.notify(r.status == "Duplicate" ? std::string("Playlist already exists")
                                                          : std::format("Roon didn't make the playlist ({}).", r.status));
                    return;
                }
                m_roon.notify(std::format("Made the playlist {}.", name));
                const Value v = m_session->graph().decodeReturnValue(r.payload);
                if (v.isRef() && v.refOid())
                    addTo(v.refOid(), name);
            }, 15000);
            return;
        }
        // New playlist: Playlists::Create with the tracks; other kinds go in after it exists.
        std::vector<uint64_t> ids;
        if (k == "track")
            for (uint64_t o : oids)
                if (const RoonObject *t = g.object(o); t && t->field("TrackId").isValid())
                    ids.push_back(t->field("TrackId").toULongLong());
        const Call c = calls::playlistCreate(profileObjectOid(), name, ids);
        const auto life = m_life.guard();
        m_session->call(playlists, c.service, c.method, c.types, c.args, [this, life, k, name, addTo](const CallResult &r) {
            if (!life)
                return;
            if (!r.success) {
                m_roon.notify(std::format("Roon didn't make the playlist ({}).", r.status));
                return;
            }
            m_roon.notify(std::format("Made the playlist {}.", name));
            const Value v = m_session->graph().decodeReturnValue(r.payload);
            if (k != "track" && v.isRef() && v.refOid())
                addTo(v.refOid(), name);
        }, 15000);
        return;
    }
    if (action == "fileInfo" && kind == "track") {
        showFileInfoMany(oids);
        return;
    }
    m_roon.notify("Roon has no such action for several items.");
}

// "View file info..." for several tracks: one Library::GetExtendedTrackInfo with all of them (Roon's dialog lists each);
// trackSheet {kind: "info", heading, title: "N tracks", items: [{title, rows, url}]} plus the first track's rows at the top.
void LiveSource2::showFileInfoMany(const std::vector<uint64_t> &tracks)
{
    const Call c = calls::extendedTrackInfo(tracks);
    const auto life = m_life.guard();
    m_session->call(m_session->serviceOid("Library"), c.service, c.method, c.types, c.args, [this, life, tracks](const CallResult &r) {
        if (!life)
            return;
        if (!r.success) {
            m_roon.notify(std::format("Roon has no file info for those tracks ({}).", r.status));
            return;
        }
        std::vector<uint64_t> infos;
        for (const Value &v : m_session->graph().decodeListReturn(r.payload))
            if (v.isRef())
                infos.push_back(v.refOid());
        auto fill = [this, life, infos, tracks] {
            if (!life)
                return true;
            const ObjectGraph &g = m_session->graph();
            Json items = Json::array();
            for (size_t i = 0; i < infos.size(); ++i) {
                const RoonObject *x = g.object(infos[i]);
                if (!x)
                    return false;
                const RoonObject *t = g.object(x->ref("Track"));
                if (!t && i < tracks.size())
                    t = g.object(tracks[i]);
                Json rows = Json::array();
                auto row = [&rows](const std::string &label, const std::string &value) {
                    if (!value.empty())
                        rows.push_back(Json{{"label", label}, {"value", value}});
                };
                row("File path", x->field("PathInfo").get("UserVisiblePath").toString());
                if (t)
                    row("Format", t->str("Format"));
                if (const int sr = x->field("SampleRate").toInt())
                    row("Sample rate", std::format("{} kHz", loom::base::cLocaleDoubleG(sr / 1000.0, 4)));
                if (const int bits = x->field("BitsPerSample").toInt())
                    row("Bits per sample", std::to_string(bits));
                if (const int ch = x->field("Channels").toInt())
                    row("Channels", std::to_string(ch));
                items.push_back(Json{{"title", t ? t->str("Title") : std::string()}, {"rows", rows}, {"url", x->str("ViewOnServiceUrl")}});
            }
            Json sheet = Json::object();
            sheet["kind"] = "info";
            sheet["heading"] = "File info";
            sheet["title"] = selectionCountText("track", int(tracks.size()), false);
            sheet["items"] = items;
            sheet["rows"] = items.empty() ? Json::array() : jget(items[0], "rows");
            m_roon.setTrackSheet(sheet);
            return true;
        };
        if (!fill())
            untilComplete(fill);
    }, 15000);
}

// ---- play -----------------------------------------------------------------------------------------------------------------

// The selection's play button (Zone.method_play_* in brooexposure_BROKERZone): every item in one Core call, in the order
// given. how: now | next | queue | shuffle | radio.
void LiveSource2::playSelection(const std::string &kind, const std::vector<uint64_t> &oids, const std::string &how)
{
    if (oids.empty())
        return;
    // play_button_logic: a press with no action left is Roon's alert (playback.no_play_action).
    if (playLabelOf(how).empty()) {
        m_roon.notify(kNoPlayActionText);
        return;
    }
    // play_button_logic's track branch (pawmashers.broo:251-257): tracks whose objects haven't arrived are "Null Tracks".
    if (kind == "track") {
        int missing = 0;
        for (uint64_t o : oids) {
            const RoonObject *t = m_session->graph().object(o);
            if (!t || !t->loaded)
                ++missing;
        }
        if (missing) {
            m_roon.notify(std::format("Null Tracks: {} out of {} tracks are still loading, please try again.", missing, oids.size()));
            return;
        }
    }
    const std::string what = selectionCountText(kind, int(oids.size()), false);
    const RoonObject *broker = m_session->graph().object(m_session->serviceOid("Broker"));
    const Bytes brokerId = broker ? broker->field("BrokerId").toByteArray() : Bytes();
    // Zone.method_play_swim_* / play_performers / play_composers: Transport::PlaySwim with the list as the seed.
    auto swim = [&](const std::string &member, const std::string &h) {
        const RoonObject *zone = internalZone();
        if (!zone) {
            m_roon.notify(kNoZoneText);
            return;
        }
        BinaryWriter refs;
        refs.flexInt(int64_t(oids.size()));
        for (uint64_t o : oids)
            refs.flexLong(o);
        const Bytes seed = BinaryWriter().integer(int64_t(refs.size())).raw(refs.data()).data();
        const Bytes p = swimParameters(m_session->remoting(), member, seed, brokerId, h, showHidden());
        const auto life = m_life.guard();
        // play_performers / play_composers pass the name of one performer as the toast's description.
        const RoonObject *one = oids.size() == 1 && (kind == "artist" || kind == "composer") ? m_session->graph().object(oids.front()) : nullptr;
        const std::string description = one ? one->str("Name") : std::string();
        m_session->call(m_session->serviceOid("Transport"), "Transport", "PlaySwim",
                        {"Zone", "Sooid", "SwimParameters", "ResultCallback<PlayFeedback>"},
                        Args().ref(zone->oid).sooid(m_session->profileId()).data() + p, [this, life, what, how, description](const CallResult &r) {
            if (life && !r.success)
                m_roon.notify(std::format("Roon couldn't play {} ({}).", what, r.status));
            else if (life)
                showPlayFeedback(how, r, description);
        }, 15000);
    };
    if (kind == "artist" || kind == "composer") {
        // Always PlaySwim: LimitToSeed unless radio, LimitToLibrary for shuffle (play_performers / play_composers).
        swim(kind == "artist" ? "Performers" : "Composers", how == "radio" ? "radio" : how == "shuffle" ? "shuffle" : "now");
        return;
    }
    if (kind == "tag") {
        swim("Tags", how);
        return;
    }
    if (how == "radio") {
        // play_swim_tracks / albums / works: SwimParameters{<list>, Priority Now, PreplayTrackFromSeed, IncludeHidden}.
        if (kind == "track" || kind == "album" || kind == "work")
            swim(kind == "track" ? "Tracks" : kind == "album" ? "Albums" : "Works", "radio");
        return;
    }
    if (kind == "track") {
        play("PlayTracks", {"IEnumerable<TrackBase>"}, Args().refCollection(oids).data(), how, what);
    } else if (kind == "album") {
        // PlayAlbums(..., albums, favoritesonly: false, includehidden: Show hidden)
        play("PlayAlbums", {"IEnumerable<AlbumBase>", "bool", "bool"},
             Args().refCollection(oids).boolean(false).boolean(showHidden()).data(), how, what);
    } else if (kind == "work") {
        // PlayWorks(..., works, includehidden: Show hidden, includeallperformances: true)
        play("PlayWorks", {"IEnumerable<WorkBase>", "bool", "bool"},
             Args().refCollection(oids).boolean(showHidden()).boolean(true).data(), how, what);
    } else if (kind == "playlist") {
        play("PlayPlaylists", {"IEnumerable<Playlist>"}, Args().refCollection(oids).data(), how, what);
    } else {
        m_roon.notify("Roon can't play that selection.");
    }
}

// ---- delete ---------------------------------------------------------------------------------------------------------------

// Delete / Remove from library for N items (the editor's "Delete tracks" / "Delete albums" and the library tile): Roon's
// delete_media(mediaids) sends Library::PreviewDelete with each track's TrackId and each album's AlbumId (the Core expands
// albums), all in one call (edit_albums / edit_tracks delete handlers).
void LiveSource2::previewDeleteMany(const std::string &kind, const std::vector<uint64_t> &oids)
{
    const ObjectGraph &g = m_session->graph();
    std::vector<uint64_t> ids;
    for (uint64_t o : oids) {
        const RoonObject *x = g.object(o);
        const char *field = kind == "album" ? "AlbumId" : "TrackId";
        if (x && x->field(field).isValid() && x->field(field).toULongLong())
            ids.push_back(x->field(field).toULongLong());
    }
    if (ids.empty()) {
        m_roon.notify("Nothing to remove.");
        return;
    }
    const std::string title = selectionCountText(kind, int(oids.size()), false);
    showPreviewDelete(kind, oids.size() == 1 ? std::to_string(oids.front()) : std::string(), title, ids);
}

void LiveSource2::showPreviewDelete(const std::string &kind, const std::string &oid, const std::string &title, const std::vector<uint64_t> &mediaIds)
{
    const uint64_t lib = m_session->serviceOid("Library");
    if (!lib)
        return;
    m_pendingDeletes = Json::array();
    const int seq = ++m_deleteSeq;
    const Call c = calls::previewDelete(mediaIds);
    const auto life = m_life.guard();
    m_session->call(lib, c.service, c.method, c.types, c.args, [this, life, seq, kind, oid, title](const CallResult &r) {
        if (!life || seq != m_deleteSeq)
            return;
        if (!r.success) {
            m_roon.notify(std::format("Unknown error while attempting to delete ({}).", r.status));
            return;
        }
        const ObjectGraph &g = m_session->graph();
        m_pendingDeletes = Json::array();
        Json rows = Json::array();
        int local = 0, tidal = 0, qobuz = 0, kkbox = 0, blocked = 0;
        for (const Value &v : g.decodeListReturn(r.payload)) {
            const int action = v["Action"].toInt();
            const uint64_t tOid = v["Track"].refOid();
            const uint64_t aOid = v["Album"].refOid();
            const RoonObject *t = g.object(tOid);
            const RoonObject *al = g.object(aOid);
            const bool can = action == 0 || action >= 3;
            if (action == 0) ++local; else if (action == 3) ++tidal; else if (action == 4) ++qobuz; else if (action == 5) ++kkbox; else ++blocked;
            const int index = int(m_pendingDeletes.size());
            m_pendingDeletes.push_back(Json{{"action", action}, {"trackOid", tOid}, {"albumOid", aOid}, {"selected", can}});
            rows.push_back(Json{{"index", index}, {"action", action}, {"selectable", can}, {"selected", can},
                                {"title", t ? t->str("Title") : std::string()}, {"album", al ? al->str("Title") : std::string()},
                                {"reason", action == 1 ? std::string("In iTunes: delete it from iTunes")
                                           : action == 2 ? std::string("File not found") : std::string()}});
            rows.back().update(deleteViewItem(g, t, al));   // ED-057: kind, artist, source, kindLabel
        }
        if (rows.empty()) {
            m_roon.notify("Nothing here can be deleted.");
            return;
        }
        Json dp{{"open", true}, {"kind", kind}, {"oid", oid}, {"title", title}, {"items", rows},
                {"counts", Json{{"local", local}, {"tidal", tidal}, {"qobuz", qobuz}, {"kkbox", kkbox}, {"blocked", blocked}}},
                {"count", local + tidal + qobuz + kkbox}, {"summary", deleteSummary(local, tidal, qobuz, kkbox)}};
        m_roon.setDeletePreview(dp);
    }, 30000);
}

// ---- export ---------------------------------------------------------------------------------------------------------------

void LiveSource2::exportItems(const std::string &kind, const std::vector<uint64_t> &oids)
{
    static const std::map<std::string, std::string> typed = {{"track", "Tracks"}, {"album", "Albums"}, {"artist", "Performers"},
                                                             {"composer", "Composers"}, {"work", "Works"}};
    const auto it = typed.find(kind);
    if (it == typed.end()) {
        m_roon.notify("Roon has no export for that selection.");
        return;
    }
    startExport(kind, selectionCountText(kind, int(oids.size()), false), calls::getTrackExportInfoFor(it->second, oids));
}

// ---- merge ----------------------------------------------------------------------------------------------------------------

// mergeLoad {kind: artist | composer | work, oids, surface?}: merge_click. A browser selection (surfaces artists / composers /
// works) is first read back as Lites (Library::GetPerformerLites / GetWorkLites), the other surfaces pass their objects.
// mergeInfo {kind, title, prompt, text, loading, items: [{oid, name|title, image, albums?, compositions?, recordings?, period?,
// dates?, form?, instrumentation?}]}; mergeCommit {primary} merges the others into it.
void LiveSource2::loadMerge(const std::string &kind, const std::vector<uint64_t> &oids)
{
    if (kind != "artist" && kind != "composer" && kind != "work") {
        m_roon.notify("Roon merges artists, composers and compositions only.");
        return;
    }
    if (oids.size() < 2) {
        m_roon.notify("Select two or more to merge.");
        return;
    }
    const bool works = kind == "work";
    for (uint64_t o : std::exchange(m_mergeHeld, std::vector<uint64_t>{}))
        m_session->release(o);
    const int seq = ++m_mergeSeq;
    m_mergeKind = kind;
    m_mergeItems.clear();
    Json info{{"kind", kind},
              {"title", works ? "Merge compositions" : "Merge artists"},
              {"prompt", works ? "Select a primary composition" : "Select a primary artist"},
              {"text", works ? "Once the merge is completed, all performances below will be redirected to the primary composition. "
                               "The merge can be reversed at any time in library settings."
                             : "Once the merge is completed, all content associated with the Artists below will be redirected to the "
                               "primary artist. The merge can be reversed at any time in library settings."},
              {"loading", true},
              {"items", Json::array()}};
    m_roon.setMergeInfo(info);
    const Call c = works ? calls::getWorkLites(oids) : calls::getPerformerLites(oids);
    const auto life = m_life.guard();
    m_session->call(m_session->serviceOid("Library"), c.service, c.method, c.types, c.args, [this, life, seq, works, info, oids](const CallResult &r) {
        if (!life || seq != m_mergeSeq)
            return;
        std::vector<uint64_t> lites;
        if (r.success)
            for (const Value &v : m_session->graph().decodeListReturn(r.payload))
                if (v.isRef() && v.refOid())
                    lites.push_back(v.refOid());
        if (lites.empty())
            lites = oids;   // the Core answered nothing: the objects the selection has
        for (uint64_t o : lites) {
            m_session->retain(o);
            m_mergeHeld.push_back(o);
        }
        m_mergeItems = lites;
        auto fill = [this, life, seq, works, info, lites] {
            if (!life || seq != m_mergeSeq)
                return true;
            const ObjectGraph &g = m_session->graph();
            Json items = Json::array();
            for (uint64_t o : lites) {
                const RoonObject *x = g.object(o);
                if (!x)
                    return false;
                Json row{{"oid", std::to_string(o)}};
                if (works) {
                    row["title"] = x->str("Title");
                    row["image"] = workImage(g, *x);
                    const int n = showHidden() ? x->field("PerformanceCountIncludingHidden").toInt() : x->field("PerformanceCount").toInt();
                    row["recordings"] = n == 1 ? std::string("1 recording") : std::format("{} recordings", n);
                    for (const auto &[field, key] : std::vector<std::pair<const char *, const char *>>{
                             {"Period", "period"}, {"CompositionDates", "dates"}, {"Form", "form"}, {"Instrumentation", "instrumentation"}})
                        if (!x->str(field).empty())
                            row[key] = x->str(field);
                } else {
                    row["name"] = performerName(*x);
                    row["image"] = imageKeyOf(g, *x, "Avatar");
                    const int all = x->field("MainPerformerAlbumCountIncludingHidden").toInt();
                    const int shown = x->field("MainPerformerAlbumCount").toInt();
                    if (all > 0)
                        row["albums"] = mergeAlbumsText(all, all - shown);
                    if (const int w = x->field("WorkCount").toInt(); w > 0)
                        row["compositions"] = w == 1 ? std::string("1 composition") : std::format("{} compositions", w);
                }
                items.push_back(row);
            }
            Json out = info;
            out["loading"] = false;
            out["items"] = items;
            m_roon.setMergeInfo(out);
            return true;
        };
        if (!fill())
            untilComplete(fill);
    }, 20000);
}

void LiveSource2::commitMerge(uint64_t primary)
{
    if (m_mergeKind.empty() || m_mergeItems.size() < 2
        || std::find(m_mergeItems.begin(), m_mergeItems.end(), primary) == m_mergeItems.end()) {
        m_roon.notify("Pick the primary from the list.");
        return;
    }
    const bool works = m_mergeKind == "work";
    const Call c = works ? calls::mergeWorks(m_session->remoting(), m_mergeItems, primary)
                         : calls::mergePerformers(m_session->remoting(), m_mergeItems, primary);
    const auto life = m_life.guard();
    Json info = m_roon.mergeInfo();
    info["saving"] = true;   // Roon's spinner ("Saving")
    m_roon.setMergeInfo(info);
    m_session->call(m_session->serviceOid("Library"), c.service, c.method, c.types, c.args, [this, life](const CallResult &r) {
        if (!life)
            return;
        if (!r.success)
            m_roon.notify(std::format("Roon couldn't merge them ({}).", r.status));
        handleCommand("mergeClear", Json::object());
        Json done = Json::object({{"merged", r.success}});
        m_roon.setMergeInfo(done);
    }, 30000);
}

// ---- the multi editor -----------------------------------------------------------------------------------------------------

namespace {

// NullDate blob -> "YYYY[-MM[-DD]]".
std::string nullDateText(const Value &v)
{
    const Bytes b = v.toByteArray();
    if (b.empty())
        return {};
    BinaryReader r(b);
    const uint32_t n = r.flexInt();
    const int y = int(n >> 16), m = int((n >> 8) & 0xff), d = int(n & 0xff);
    if (!r.ok() || y <= 0)
        return {};
    std::string s = std::format("{:0>4}", y);
    if (m)
        s += std::format("-{:02}", m);
    if (m && d)
        s += std::format("-{:02}", d);
    return s;
}

const Value &member(const ValueMap &m, const char *key)
{
    static const Value none;
    const auto it = m.find(key);
    return it == m.end() ? none : it->second;
}

// One Multi*EditUnit: {mixed, value} over every item's unit Value (MultiTrackEdit / MultiAlbumEdit.ev_load: all the same ->
// that value, else mixed).
Json multiUnit(const std::vector<ValueMap> &infos, const char *key, int type /*0 bool, 1 int, 2 string, 3 date*/)
{
    Json first;
    bool mixed = false;
    for (size_t i = 0; i < infos.size(); ++i) {
        const ValueMap unit = member(infos[i], key).toMap();
        const Value v = member(unit, "Value");
        Json j = type == 3 ? Json(nullDateText(v)) : type == 0 ? Json(v.isValid() ? Json(v.toBool()) : Json()) : type == 1 ? Json(v.toInt()) : Json(v.toString());
        if (type == 0 && !v.isValid())
            mixed = true;   // a bool? without a value counts as mixed (is_live.HasValue)
        if (i == 0)
            first = j;
        else if (j != first)
            mixed = true;
    }
    return Json{{"mixed", mixed}, {"value", mixed ? Json() : first}};
}

} // namespace

// editLoad {kind: track | album, oids: [2..]}: Roon's dialog_edit_tracks / dialog_edit_albums for a selection. 2 to 999 items:
// the multi editor (Library::GetTrackEditInfo(IEnumerable<TrackBase>) / GetMultiAlbumEditInfo), 1000 or more: only the
// metadata preferences and the Options tab (Roon opens that tab directly).
void LiveSource2::loadMultiEdit(const std::string &kind, const std::vector<uint64_t> &oids)
{
    const ObjectGraph &g = m_session->graph();
    const bool tracks = kind == "track";
    if (kind == "work") {
        loadMultiWorkEdit(oids);
        return;
    }
    if (!tracks && kind != "album")
        return;
    clearEditInfo();
    for (uint64_t o : oids) {
        const RoonObject *x = g.object(o);
        const uint64_t id = x ? x->field(tracks ? "TrackId" : "AlbumId").toULongLong() : 0;
        if (!id)
            continue;
        m_multiEditOids.push_back(o);
        m_multiEditIds.push_back(id);
    }
    if (m_multiEditOids.empty())
        return;
    m_editKind = kind;
    const int n = int(m_multiEditOids.size());
    m_multiEditMode = n < 1000 ? "multi" : "many";
    Json base{{"kind", kind}, {"oids", oidsJson(m_multiEditOids)}, {"count", n}, {"multi", true}, {"mode", m_multiEditMode},
              {"title", tracks ? "Edit tracks" : "Edit albums"},
              {"header", Json{{"title", selectionCountText(kind, n, false)}}}};
    if (m_multiEditMode == "many") {
        base["loading"] = false;
        base["page"] = "Options";
        m_roon.setEditInfo(base);
        return;
    }
    base["loading"] = true;
    m_roon.setEditInfo(base);
    const int seq = m_editSeq;
    const RoonObject *lib = g.object(m_session->serviceOid("Library"));
    const bool v2 = lib && lib->field("SupportsGetAlbumEditInfoV2").toBool();
    const Call c = tracks ? calls::getTrackEditInfoList(m_multiEditOids)
                   : v2 ? calls::getMultiAlbumEditInfo(m_session->remoting(), m_multiEditOids, g_nameLanguages)
                        : calls::getAlbumEditInfoList(m_multiEditOids);
    const auto life = m_life.guard();
    m_session->call(m_session->serviceOid("Library"), c.service, c.method, c.types, c.args, [this, life, seq, tracks, base](const CallResult &r) {
        if (!life || seq != m_editSeq)
            return;
        std::vector<ValueMap> infos;
        if (r.success)
            for (const Value &v : m_session->graph().decodeListReturn(r.payload))
                infos.push_back(v.toMap());
        Json out = base;
        out["loading"] = false;
        if (infos.empty()) {
            out["failed"] = true;
            m_roon.setEditInfo(out);
            m_roon.notify(std::format("Roon didn't send the editor ({}).", r.status));
            return;
        }
        Json fields = Json::object();
        if (tracks) {
            fields["mediaNumber"] = multiUnit(infos, "MediaNumber", 1);
            fields["live"] = multiUnit(infos, "IsLive", 0);
            fields["pick"] = multiUnit(infos, "IsPick", 0);
            fields["explicit"] = multiUnit(infos, "ContainsExplicitContent", 0);
            fields["hidden"] = multiUnit(infos, "IsUserHidden", 0);
            fields["performanceLocation"] = multiUnit(infos, "PerformanceLocation", 2);
            fields["performanceStartDate"] = multiUnit(infos, "PerformanceStartDate", 3);
            fields["performanceEndDate"] = multiUnit(infos, "PerformanceEndDate", 3);
            bool creation = false, modification = false;
            for (const ValueMap &i : infos) {
                creation = creation || member(i, "FileCreationTime").isValid();
                modification = modification || member(i, "FileModificationTime").isValid();
            }
            out["importDate"] = Json{{"fromCreation", creation}, {"fromModification", modification}};
            // MultiTrackEdit's import date as a typed value (the six parts of DateTimeEditUnit): {mixed, value: local
            // "YYYY-MM-DDTHH:MM:SS"}; saved through fields.importDate.
            {
                Json first;
                bool mixed = false;
                for (size_t i = 0; i < infos.size(); ++i) {
                    const Json t = editors::dotnetLocalText(member(member(infos[i], "ImportDate").toMap(), "Value"));
                    if (i == 0)
                        first = t;
                    else if (t != first)
                        mixed = true;
                }
                fields["importDate"] = Json{{"mixed", mixed}, {"value", mixed ? Json() : first}};
            }
        } else {
            for (const auto &[key, name] : std::vector<std::pair<const char *, const char *>>{
                     {"version", "Version"}, {"performedBy", "PerformedBy"}, {"country", "Country"}})
                fields[key] = multiUnit(infos, name, 2);
            for (const auto &[key, name] : std::vector<std::pair<const char *, const char *>>{
                     {"originalReleaseDate", "OriginalReleaseDate"}, {"releaseDate", "ReleaseDate"},
                     {"recordingStartDate", "RecordingStartDate"}, {"recordingEndDate", "RecordingEndDate"}})
                fields[key] = multiUnit(infos, name, 3);
            for (const auto &[key, name] : std::vector<std::pair<const char *, const char *>>{
                     {"compilation", "IsCompilation"}, {"live", "IsLive"}, {"bootleg", "IsBootleg"}, {"pick", "IsPick"},
                     {"explicit", "ContainsExplicitContent"}, {"hidden", "IsUserHidden"}})
                fields[key] = multiUnit(infos, name, 0);
            // MultiAlbumEdit's album type (the single editor's names: Main, Single, ..., edit.broo:3761).
            {
                Json t = multiUnit(infos, "Type", 1);
                if (!jbool(t, "mixed") && t["value"].is_number()) {
                    static const char *names[] = {"Main", "Single", "Compilation", "Other", "Unknown", "ExtendedPlay", "Soundtrack", "Show"};
                    const int n = t["value"].get<int>();
                    t["value"] = n >= 0 && n < 8 ? Json(names[n]) : Json(n);
                }
                fields["type"] = t;
            }
            // Genres and labels: MultiStringsEditUnit starts empty (adds / dels only); the union is shown for reference.
            for (const auto &[key, name] : std::vector<std::pair<const char *, const char *>>{{"genres", "Genres"}, {"labels", "Labels"}}) {
                std::vector<std::string> all;
                for (const ValueMap &i : infos)
                    for (const Value &s : m_session->graph().decodeInlineList(member(member(i, name).toMap(), "Values").toByteArray(), PropType::String))
                        if (!s.toString().empty() && std::find(all.begin(), all.end(), s.toString()) == all.end())
                            all.push_back(s.toString());
                Json a = Json::array();
                for (const std::string &s : all)
                    a.push_back(s);
                fields[key] = Json{{"values", a}, {"adds", Json::array()}, {"removes", Json::array()}};
            }
        }
        EditorsImpl::multiLists(*this, infos, tracks, fields);   // credits, primary artist links (LiveEditors2.cpp)
        out["fields"] = fields;
        m_multiEditLoaded = fields;
        m_roon.setEditInfo(out);
    }, 30000);
}

// editSave {kind, oids, fields: {<key>: value | {adds, removes}}, prefs: {<key>: "meta" | "file"}, importDate: "creation" |
// "modification"}: Multi*Edit.method_save (a field goes out when it changed and isn't mixed: optional units ClearEdits +
// ClearBaseValue + EditValue, required units EditValue; genres / labels AddValues / RemoveValues) and Many*Edit.method_save
// (PreferLocalValue per field), Library::Edit per 100 tracks / 10 albums.
// editLoad {kind: "work", oids: [2..]}: MultiWorkEdit (create_multi_work_edit, dialog_edit_works "Composition editor"):
// Library::GetWorkEditInfo(IEnumerable<WorkBase>) -> fields type, period, form ({mixed, value}), compositionStartDate /
// compositionEndDate ({mixed, value: "YYYY[-MM[-DD]]"}) and composers {values: [{key, oid, name}], adds: [], removes: []}
// (the union of every work's composers, MultiPerformersEditUnit).
void LiveSource2::loadMultiWorkEdit(const std::vector<uint64_t> &oids)
{
    const ObjectGraph &g = m_session->graph();
    clearEditInfo();
    for (uint64_t o : oids) {
        const RoonObject *x = g.object(o);
        const uint64_t id = x ? x->field("WorkId").toULongLong() : 0;
        if (!id)
            continue;
        m_multiEditOids.push_back(o);
        m_multiEditIds.push_back(id);
    }
    if (m_multiEditOids.empty())
        return;
    m_editKind = "work";
    m_multiEditMode = "multi";
    const int n = int(m_multiEditOids.size());
    Json base{{"kind", "work"}, {"oids", oidsJson(m_multiEditOids)}, {"count", n}, {"multi", true}, {"mode", "multi"},
              {"title", "Composition editor"}, {"header", Json{{"title", selectionCountText("work", n, false)}}}, {"loading", true}};
    m_roon.setEditInfo(base);
    const int seq = m_editSeq;
    const Call c{"Library", "GetWorkEditInfo", {"IEnumerable<WorkBase>", "ResultCallback<IList<WorkEditInfo>>"},
                 Args().refCollection(m_multiEditOids).data()};
    const auto life = m_life.guard();
    m_session->call(m_session->serviceOid("Library"), c.service, c.method, c.types, c.args, [this, life, seq, base](const CallResult &r) {
        if (!life || seq != m_editSeq)
            return;
        const ObjectGraph &gr = m_session->graph();
        std::vector<ValueMap> infos;
        if (r.success)
            for (const Value &v : gr.decodeListReturn(r.payload))
                infos.push_back(v.toMap());
        Json out = base;
        out["loading"] = false;
        if (infos.empty()) {
            out["failed"] = true;
            m_roon.setEditInfo(out);
            m_roon.notify(std::format("Roon didn't send the editor ({}).", r.status));
            return;
        }
        Json fields = Json::object();
        for (const auto &[key, name] : std::vector<std::pair<const char *, const char *>>{{"type", "Type"}, {"period", "Period"}, {"form", "Form"}})
            fields[key] = multiUnit(infos, name, 2);
        fields["compositionStartDate"] = multiUnit(infos, "CompositionStartDate", 3);
        fields["compositionEndDate"] = multiUnit(infos, "CompositionEndDate", 3);
        Json composers = Json::array();
        std::set<uint64_t> seen;
        for (const ValueMap &i : infos)
            for (const Value &v : gr.decodeInlineList(member(member(i, "Composers").toMap(), "Values").toByteArray(), PropType::Object)) {
                const RoonObject *p = v.isRef() ? gr.object(v.refOid()) : nullptr;
                if (!p || !seen.insert(p->oid).second)
                    continue;
                composers.push_back(Json{{"key", std::to_string(p->field("PerformerId").toULongLong())}, {"oid", std::to_string(p->oid)},
                                         {"name", performerName(*p)}});
            }
        fields["composers"] = Json{{"values", composers}, {"adds", Json::array()}, {"removes", Json::array()}};
        out["fields"] = fields;
        m_multiEditLoaded = fields;
        m_roon.setEditInfo(out);
    }, 30000);
}

// editSave {kind: "work", oids, fields}: MultiWorkEdit.method_save: one WorkEdit per work (50 to a Library::Edit) with the
// changed, unmixed units: type / period / form / dates as EditOptionalRef (ClearEdits + ClearBaseValue + EditValue), composers
// as EditList<long> AddValues / RemoveValues (PerformerIds; `adds` / `removes` take performer keys).
void LiveSource2::saveMultiWorkEdit(const Json &args)
{
    Remoting &rem = m_session->remoting();
    const Json fields = asObject(jget(args, "fields"));
    std::vector<calls::EditMember> members;
    auto changed = [&](const std::string &key, const Json &v) {
        const Json was = jget(m_multiEditLoaded, key);
        return !jbool(was, "mixed") ? jget(was, "value") != v : true;
    };
    for (const auto &[key, name] : std::vector<std::pair<const char *, const char *>>{{"type", "Type"}, {"period", "Period"}, {"form", "Form"}}) {
        if (!jhas(fields, key) || !changed(key, jget(fields, key)))
            continue;
        const std::string v = loom::base::trimmed(jstr(fields, key));
        members.push_back({name, calls::editOptionalRefUnit(rem, "string", calls::customEdit(v.empty() ? Value() : Value(v)))});
    }
    for (const auto &[key, name] : std::vector<std::pair<const char *, const char *>>{{"compositionStartDate", "CompositionStartDate"},
                                                                                     {"compositionEndDate", "CompositionEndDate"}}) {
        if (!jhas(fields, key) || !changed(key, jget(fields, key)))
            continue;
        bool ok = true;
        const Bytes blob = editors::nullDateBlob(loom::base::trimmed(jstr(fields, key)), &ok);
        if (!ok) {
            m_roon.notify("Roon needs a date like 1999-12-31 (month and day are optional).");
            return;
        }
        members.push_back({name, calls::editOptionalRefUnit(rem, "Sooloos.NullDate", calls::customEdit(blob.empty() ? Value() : Value(blob)))});
    }
    {
        const Json comp = asObject(jget(fields, "composers"));
        auto ids = [&](const char *k) {
            std::vector<int64_t> out;
            for (const Json &v : asArray(jget(comp, k)))
                if (const uint64_t id = loom::base::parseUInt64(v.is_object() ? jstr(v, "key") : jstr(v)).value_or(0))
                    out.push_back(int64_t(id));
            return out;
        };
        const std::vector<int64_t> adds = ids("adds"), removes = ids("removes");
        if (!adds.empty() || !removes.empty()) {
            auto longs = [](const std::vector<int64_t> &xs) {   // IList<long> member, as the single editor's composers
                std::vector<Bytes> els;
                for (int64_t x : xs)
                    els.push_back(calls::longElement(uint64_t(x)));
                return calls::listMember(els);
            };
            Fields lf;
            if (!adds.empty())
                lf.push_back({"AddValues", Value(longs(adds))});
            if (!removes.empty())
                lf.push_back({"RemoveValues", Value(longs(removes))});
            members.push_back({"Composers", buildStruct(rem, "Sooloos.Broker.Api.EditList<long>", lf)});
        }
    }
    if (members.empty())
        return;
    std::vector<Call> cs;
    for (size_t i = 0; i < m_multiEditIds.size(); i += 50) {
        calls::LibraryEditParts parts;
        for (size_t j = i; j < std::min(i + 50, m_multiEditIds.size()); ++j) {
            Fields f{{"WorkId", Value(m_multiEditIds[j])}};
            for (const auto &[name, bytes] : members)
                f.push_back({name, Value(bytes)});
            parts.works.push_back(buildStruct(rem, "Sooloos.Broker.Api.WorkEdit", f));
        }
        cs.push_back(calls::libraryEditParts(rem, parts));
    }
    const auto life = m_life.guard();
    const std::vector<uint64_t> oids = m_multiEditOids;
    sendLibraryCalls(cs, "Roon couldn't save the edits (%1).", [this, life, oids] {
        if (life && m_multiEditOids == oids)
            loadMultiWorkEdit(oids);   // what the editor shows now
    });
}

void LiveSource2::saveMultiEdit(const Json &args)
{
    if (m_multiEditOids.empty() || m_editKind.empty())
        return;
    if (m_editKind == "work") {
        saveMultiWorkEdit(args);
        return;
    }
    const bool tracks = m_editKind == "track";
    Remoting &rem = m_session->remoting();
    const Json fields = asObject(jget(args, "fields"));
    const Json prefs = asObject(jget(args, "prefs"));
    const std::string importDate = jstr(args, "importDate");
    bool bad = false;
    std::vector<calls::EditMember> members;   // the same for every item
    auto changed = [&](const std::string &key, const Json &v) {
        const Json was = jget(m_multiEditLoaded, key);
        return !jbool(was, "mixed") ? jget(was, "value") != v : true;
    };
    auto optionalBool = [&](const char *key, const char *memberName) {
        if (!jhas(fields, key) || !jget(fields, key).is_boolean() || !changed(key, jget(fields, key)))
            return;
        members.push_back({memberName, calls::editOptionalValUnit(rem, "bool", calls::customEdit(jbool(fields, key)))});
    };
    auto optionalString = [&](const char *key, const char *memberName) {
        if (!jhas(fields, key) || !changed(key, jget(fields, key)))
            return;
        const std::string v = loom::base::trimmed(jstr(fields, key));   // MultiStringEditUnit._Process: trimmed, blank = null
        members.push_back({memberName, calls::editOptionalRefUnit(rem, "string", calls::customEdit(v.empty() ? Value() : Value(v)))});
    };
    auto optionalDate = [&](const char *key, const char *memberName) {
        if (!jhas(fields, key) || !changed(key, jget(fields, key)))
            return;
        const std::string text = loom::base::trimmed(jstr(fields, key));
        Bytes blob;
        if (!text.empty()) {
            int y = 0, mo = 0, d = 0;
            const std::vector<std::string> parts = loom::base::split(text, '-');
            y = parts.size() > 0 ? loom::base::parseInt32(parts[0]).value_or(0) : 0;
            mo = parts.size() > 1 ? loom::base::parseInt32(parts[1]).value_or(-1) : 0;
            d = parts.size() > 2 ? loom::base::parseInt32(parts[2]).value_or(-1) : 0;
            if (y <= 0 || mo < 0 || mo > 12 || d < 0 || d > 31 || (d && !mo) || parts.size() > 3) {
                m_roon.notify("Roon needs a date like 1999-12-31 (month and day are optional).");
                bad = true;
                return;
            }
            blob = calls::nullDateValue(y, mo, d);
        }
        members.push_back({memberName, calls::editOptionalRefUnit(rem, "Sooloos.NullDate", calls::customEdit(blob.empty() ? Value() : Value(blob)))});
    };
    if (tracks) {
        if (jhas(fields, "mediaNumber") && changed("mediaNumber", jget(fields, "mediaNumber")))
            members.push_back({"MediaNumber", buildStruct(rem, "Sooloos.Broker.Api.EditRequiredVal<int>",
                                                          {{"EditValue", Value(jint(fields, "mediaNumber"))}})});
        optionalBool("live", "IsLive");
        optionalBool("pick", "IsPick");
        optionalBool("explicit", "ContainsExplicitContent");
        optionalBool("hidden", "IsUserHidden");
        optionalString("performanceLocation", "PerformanceLocation");
        optionalDate("performanceStartDate", "PerformanceStartDate");
        optionalDate("performanceEndDate", "PerformanceEndDate");
        // A typed import date (EditRequiredVal<System.DateTime>, local "YYYY-MM-DDTHH:MM[:SS]"), kept in Local kind.
        if (jhas(fields, "importDate") && jget(fields, "importDate").is_string() && changed("importDate", jget(fields, "importDate"))) {
            const int64_t localKind = int64_t(uint64_t(2) << 62);   // DateTimeKind.Local in ToBinary's top bits
            const int64_t raw = editors::dotnetFromLocalText(loom::base::trimmed(jstr(fields, "importDate")), localKind);
            if (!raw) {
                m_roon.notify("Roon needs a date and time like 1999-12-31 23:59:59.");
                return;
            }
            members.push_back({"ImportDate", buildStruct(rem, "Sooloos.Broker.Api.EditRequiredVal<System.DateTime>",
                                                         {{"EditValue", Value(uint64_t(raw))}})});
        }
    } else {
        optionalString("version", "Version");
        if (jhas(fields, "performedBy") && changed("performedBy", jget(fields, "performedBy"))) {
            const std::string v = loom::base::trimmed(jstr(fields, "performedBy"));
            members.push_back({"PerformedBy", calls::editRequiredRefUnit(rem, calls::quickEdit(v.empty() ? Value() : Value(v)))});
        }
        optionalString("country", "Country");
        optionalDate("originalReleaseDate", "OriginalReleaseDate");
        optionalDate("releaseDate", "ReleaseDate");
        optionalDate("recordingStartDate", "RecordingStartDate");
        optionalDate("recordingEndDate", "RecordingEndDate");
        optionalBool("compilation", "IsCompilation");
        optionalBool("live", "IsLive");
        optionalBool("bootleg", "IsBootleg");
        optionalBool("pick", "IsPick");
        optionalBool("explicit", "ContainsExplicitContent");
        optionalBool("hidden", "IsUserHidden");
        // Album type (EditOptionalVal<AlbumType>, as the single editor's): a name ("Main", "Single", ...) or the number.
        if (jhas(fields, "type") && !jget(fields, "type").is_null() && changed("type", jget(fields, "type"))) {
            static const std::vector<std::string> names{"Main", "Single", "Compilation", "Other", "Unknown", "ExtendedPlay", "Soundtrack", "Show"};
            const Json &tv = jget(fields, "type");
            int n = tv.is_number() ? jint(tv) : -1;
            for (size_t i = 0; n < 0 && i < names.size(); ++i)
                if (names[i] == jstr(tv))
                    n = int(i);
            if (n >= 0)
                members.push_back({"Type", calls::editOptionalValUnit(rem, "Sooloos.Broker.Api.AlbumType", calls::customEdit(Value(n)))});
        }
        for (const auto &[key, name] : std::vector<std::pair<const char *, const char *>>{{"genres", "Genres"}, {"labels", "Labels"}}) {
            const Json f = asObject(jget(fields, key));
            const std::vector<std::string> adds = loom::base::jstringList(jget(f, "adds"));
            const std::vector<std::string> removes = loom::base::jstringList(jget(f, "removes"));
            if (adds.empty() && removes.empty())
                continue;
            // MultiStringsEditUnit.Save: AddValues / RemoveValues only (no ClearEdits, unlike the single editor).
            Fields lf;
            if (!adds.empty())
                lf.push_back({"AddValues", Value(stringListMember(adds))});
            if (!removes.empty())
                lf.push_back({"RemoveValues", Value(stringListMember(removes))});
            members.push_back({name, buildStruct(rem, "Sooloos.Broker.Api.EditList<string>", lf)});
        }
    }
    if (bad)
        return;
    const std::vector<Bytes> createdArtists = EditorsImpl::multiListMembers(*this, fields, tracks, members);
    // Many*Edit: "meta" -> PreferLocalValue false, "file" -> true, on that member alone.
    std::vector<calls::EditMember> prefMembers;
    static const std::map<std::string, std::pair<std::string, std::string>> trackPrefs = {
        {"title", {"Title", "EditRequiredRef<string>"}}, {"mediaNumber", {"MediaNumber", "EditRequiredVal<int>"}},
        {"trackNumber", {"TrackNumber", "EditRequiredVal<int>"}}, {"live", {"IsLive", "EditOptionalVal<bool>"}},
        {"performanceLocation", {"PerformanceLocation", "EditOptionalRef<string>"}},
        {"performanceStartDate", {"PerformanceStartDate", "EditOptionalRef<Sooloos.NullDate>"}},
        {"performanceEndDate", {"PerformanceEndDate", "EditOptionalRef<Sooloos.NullDate>"}}};
    static const std::map<std::string, std::pair<std::string, std::string>> albumPrefs = {
        {"title", {"Title", "EditRequiredRef<string>"}}, {"performedBy", {"PerformedBy", "EditRequiredRef<string>"}},
        {"originalReleaseDate", {"OriginalReleaseDate", "EditOptionalRef<Sooloos.NullDate>"}},
        {"releaseDate", {"ReleaseDate", "EditOptionalRef<Sooloos.NullDate>"}}, {"compilation", {"IsCompilation", "EditOptionalVal<bool>"}},
        {"labels", {"Labels", "EditList<string>"}}, {"country", {"Country", "EditOptionalRef<string>"}},
        {"productCode", {"ProductCode", "EditOptionalRef<string>"}}, {"catalogNumber", {"CatalogNumber", "EditOptionalRef<string>"}}};
    const auto &prefTable = tracks ? trackPrefs : albumPrefs;
    for (auto it = prefs.begin(); it != prefs.end(); ++it) {
        const auto p = prefTable.find(it.key());
        const std::string v = it.value().is_string() ? it.value().get<std::string>() : std::string();
        if (p == prefTable.end() || (v != "meta" && v != "file"))
            continue;
        prefMembers.push_back({p->second.first, buildStruct(rem, "Sooloos.Broker.Api." + p->second.second, {{"PreferLocalValue", Value(v == "file")}})});
    }
    // TrackEdit.SetImportDateToFileCreationTime / ...ModificationTime: plain bools on the TrackEdit (MultiTrackEdit.method_save).
    const std::string importFlag = !tracks ? std::string()
                                   : importDate == "creation" ? std::string("SetImportDateToFileCreationTime")
                                   : importDate == "modification" ? std::string("SetImportDateToFileModificationTime") : std::string();
    // The rest of Many*Edit's preferences (artwork, grouping, the tracks of the albums, import date): LiveEditors2.cpp.
    const std::vector<Call> extraPrefs = EditorsImpl::manyPrefCalls(*this, tracks, prefs, m_multiEditIds);
    if (members.empty() && prefMembers.empty() && importFlag.empty() && extraPrefs.empty())
        return;
    const size_t batch = tracks ? 100 : 10;
    std::vector<Call> cs;
    for (const std::vector<calls::EditMember> *ms : {&members, &prefMembers}) {
        const bool withFlag = ms == &members && !importFlag.empty();
        if (ms->empty() && !withFlag)
            continue;
        for (size_t i = 0; i < m_multiEditIds.size(); i += batch) {
            std::vector<Bytes> edits;
            for (size_t j = i; j < std::min(i + batch, m_multiEditIds.size()); ++j) {
                if (withFlag) {
                    Fields f{{"TrackId", Value(m_multiEditIds[j])}};
                    for (const auto &[name, bytes] : *ms)
                        f.push_back({name, Value(bytes)});
                    f.push_back({importFlag, Value(true)});
                    edits.push_back(buildStruct(rem, "Sooloos.Broker.Api.TrackEdit", f));
                    continue;
                }
                edits.push_back(tracks ? calls::trackEditStruct(rem, m_multiEditIds[j], *ms) : calls::albumEditStruct(rem, m_multiEditIds[j], *ms));
            }
            if (cs.empty() && !createdArtists.empty()) {
                // The artists made in the editor go in the first Library::Edit with the items (MultiAlbumEdit.method_save).
                calls::LibraryEditParts parts;
                parts.performers = createdArtists;
                (tracks ? parts.tracks : parts.albums) = edits;
                cs.push_back(calls::libraryEditParts(rem, parts));
                continue;
            }
            cs.push_back(tracks ? calls::libraryEdit(rem, {}, edits) : calls::libraryEdit(rem, edits, {}));
        }
    }
    cs.insert(cs.end(), extraPrefs.begin(), extraPrefs.end());
    const auto life = m_life.guard();
    const std::string kind = m_editKind;
    const std::vector<uint64_t> oids = m_multiEditOids;
    sendLibraryCalls(cs, "Roon couldn't save the edits (%1).", [this, life, kind, oids] {
        if (life && m_multiEditOids == oids)
            loadMultiEdit(kind, oids);   // what the editor shows now
    });
}

} // namespace loom::daemon2
