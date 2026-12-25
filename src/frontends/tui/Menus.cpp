// Roon's item menu (right click / the three dots) drawn from loomd's `trackMenu.menu`, and the dialogs its
// entries open: tag and playlist pickers, file info / lyrics / credits sheets, share link, export, delete.
#include "App.h"

#include "base/ShareTargets.h"
#include "base/Strings.h"
#include "base/System.h"

#include <algorithm>
#include <cstdlib>

namespace loom::tui {

using base::jbool;
using base::jget;
using base::jint;
using base::jstr;
using client2::sanitize;

namespace {

std::string callKind(const std::string &k) { return k == "composer" ? "artist" : k; }

std::string s(const Json &j, const char *k) { return sanitize(jstr(j, k)); }

Json oidArray(const std::vector<std::string> &v)
{
    Json a = Json::array();
    for (const auto &x : v)
        a.push_back(x);
    return a;
}

} // namespace

// --- opening ---------------------------------------------------------------------------------------------

void App::openItemMenu(const std::string &kind, const std::string &oid, Json hint)
{
    hint["smallscreen"] = false;
    hint["req"] = m_menuReq = std::to_string(++m_menuToken);   // loomd echoes it in trackMenu.req, so the prop always changes
    m_menuHint = hint;
    m_menuWait = true;
    m_menuOid = oid;
    m_ipc.call("itemMenu", Json{{"kind", kind}, {"oid", oid}, {"hint", hint}});
    showMessage("Opening the menu…", 1500);
}

void App::openRowMenu(const Json &row, std::string kind, const std::string &context, Json hint)
{
    if (kind.empty())
        kind = jstr(row, "kind");
    if (kind == "composer" && !row.contains("oid"))
        kind = "artist";
    if (kind == "station" && jstr(row, "oid").empty()) {
        showMessage("No menu for this row.");
        return;
    }
    std::string oid = jstr(row, "oid");
    if (kind == "queue")
        oid = jstr(row, "id");
    if (oid.empty() && kind != "queueAll") {
        showMessage("No menu for this row.");
        return;
    }
    hint["context"] = context;
    if (hint.contains("title") == false)
        hint["title"] = client2::firstStr(row, {"title", "name"});
    openItemMenu(kind, oid, hint);
}

void App::openItemMenuFor(const std::string &kind, std::vector<std::string> oids, Json hint)
{
    if (oids.empty())
        return;
    if (oids.size() == 1) {
        openItemMenu(kind, oids[0], std::move(hint));
        return;
    }
    hint["req"] = m_menuReq = std::to_string(++m_menuToken);
    m_menuHint = hint;
    m_menuWait = true;
    m_menuOid = oids[0];
    m_ipc.call("itemMenu", Json{{"kind", kind}, {"oids", oidArray(oids)}, {"hint", hint}});
}

void App::showItemMenu()
{
    Json tm = m_store.prop("trackMenu");   // a private copy: the prop may change under the menu
    tm["hint"] = m_menuHint;              // the hint we sent: Remove from tag, Remove from playlist, Go to ... read it
    const Json &menu = jget(tm, "menu");
    if (!menu.is_object())
        return;
    const std::string kind = jstr(tm, "kind"), oid = jstr(tm, "oid");
    std::vector<MenuItem> items;
    const Json &head = jget(menu, "header");
    std::string title = s(head, "title").empty() ? s(tm, "title") : s(head, "title");
    items.push_back({title, 0, nullptr, true, true});
    if (!s(head, "subtitle").empty())
        items.push_back({s(head, "subtitle"), 0, nullptr, true, true});
    const std::string heart = jstr(head, "heart");
    if (!heart.empty())
        items.push_back({heart == "favorite" ? "Favorite" : "Remove from favorites", 'f', [this, tm, kind, oid, heart] {
                             m_ipc.call("itemAction", Json{{"kind", callKind(kind)}, {"oid", oid}, {"action", heart}, {"args", Json::object()}});
                         }});
    // Play actions (the play button's menu in Roon): played for this item, never the open page.
    for (const auto &p : jget(menu, "play")) {
        const std::string how = jstr(p, "how");
        items.push_back({s(p, "label"), 0, [this, tm, kind, oid, how] {
                             if (kind == "album") {
                                 const std::string key = jstr(tm, "albumKey").empty() ? oid : jstr(tm, "albumKey");
                                 m_ipc.call("playAlbum", Json{{"key", key}, {"how", how}});
                             } else if (kind == "playlist") {
                                 m_ipc.call("playPlaylist", Json{{"how", how}, {"from", ""}, {"playlist", oid}});
                             } else if (kind == "work") {
                                 m_ipc.call("playWork", Json{{"how", how}, {"oid", oid}});
                             } else if (const Json &h = jget(tm, "hint"); how.ends_with("FromHere") && jstr(h, "context") == "albumTrack" && h.contains("trackIndex")) {
                                 // "... from here": this track and the rest of the open album or playlist
                                 m_ipc.call("playAlbumTrack", Json{{"index", jget(h, "trackIndex")}, {"how", how}});
                             } else if (how.ends_with("FromHere") && !jstr(h, "playlistItem").empty()) {
                                 m_ipc.call("playPlaylist", Json{{"how", how}, {"from", jstr(h, "playlistItem")}, {"playlist", ""}});
                             } else {
                                 m_ipc.call("itemAction", Json{{"kind", kind}, {"oid", oid}, {"action", how}, {"args", Json::object()}});
                             }
                         }});
    }
    // The quick-action tiles.
    for (const auto &q : jget(menu, "quick")) {
        const std::string id = jstr(q, "id");
        const bool on = jbool(q, "enabled");
        if (id == "library" && kind == "station" && !feature("liveRadioEdit"))
            continue;
        items.push_back({s(q, "label"), 0, [this, tm, id, kind, oid, q] {
                             const std::string ck = callKind(kind);
                             const bool selected = jbool(q, "selected");
                             if (id == "library") {
                                 if (kind == "station") {
                                     if (!selected)
                                         m_ipc.call("stationLibrary", Json{{"oid", oid}, {"add", true}});
                                     else
                                         confirm("Delete station: are you sure you want to remove 1 station from your library? (y/n)",
                                                 [this, oid] { m_ipc.call("stationLibrary", Json{{"oid", oid}, {"add", false}}); });
                                 } else if (selected) {
                                     m_ipc.call("previewDelete", Json{{"kind", ck}, {"oid", oid}});
                                 } else {
                                     m_ipc.call("itemAction", Json{{"kind", ck}, {"oid", oid}, {"action", "addLibrary"}, {"args", Json::object()}});
                                 }
                             } else if (id == "playlist") {
                                 openPlaylistPicker(ck, oid);
                             } else if (id == "listenLater") {
                                 if (jbool(tm, "listenLater") || selected)
                                     m_ipc.call("removeListenLater", Json{{"kind", kind == "queue" ? "track" : ck}, {"oid", kind == "queue" ? jstr(tm, "trackOid") : oid}, {"title", jstr(tm, "title")}});
                                 else
                                     m_ipc.call("itemAction", Json{{"kind", ck}, {"oid", oid}, {"action", "listenLater"}, {"args", Json::object()}});
                             } else {
                                 openTagPicker(kind == "queue" ? "queue" : ck, oid);
                             }
                         }, on});
    }
    for (const auto &e : jget(menu, "entries")) {
        Json entry = e;
        items.push_back({s(e, "label"), 0, [this, tm, entry] { runMenuEntry(tm, entry); }});
    }
    openMenu("Menu", std::move(items));
}

void App::runMenuEntry(const Json &tm, const Json &e)
{
    const std::string id = jstr(e, "id"), kind = jstr(tm, "kind"), ck = callKind(kind), oid = jstr(tm, "oid");
    const Json &call = jget(e, "call"), &open = jget(e, "open");
    const Json &hint = jget(tm, "hint");
    auto sendCall = [&] {
        if (call.is_object())
            m_ipc.call(jstr(call, "method"), jget(call, "args"));
    };
    if (jget(e, "picker").is_string() || id == "queuePlaylist" || id == "queueTag" || id == "queueExport") {
        // Queue ⋮: Roon's queue picker first (which part of the queue), then the playlist / tag / export step.
        openQueueScope(id == "queuePlaylist" ? "Add to a playlist" : id == "queueTag" ? "Add to tag" : "Export", [this, id](const std::string &scope) {
            m_queueScope = scope;
            if (id == "queuePlaylist") {
                openPlaylistPicker("queueAll", "");
            } else if (id == "queueTag") {
                openTagPicker("queueAll", "");
            } else {
                m_exportKind = "queue";
                m_exportOid.clear();
                m_ipc.call("queueExport", Json{{"scope", scope}});
                openExportPanel();
            }
        });
        return;
    }
    if (!jstr(e, "copy").empty()) {
        showMessage("Debug ID: " + jstr(e, "copy"), 8000);
        return;
    }
    if (id == "arcDownload" || id == "arcRemoveDownload") {
        const Json &a = jget(call, "args");
        id == "arcDownload" ? arcDownload(jstr(a, "objectType"), jstr(a, "objectId")) : arcRemoveDownload(jstr(a, "objectType"), jstr(a, "objectId"));
    } else if (id == "addTag") {
        openTagPicker(kind == "queue" ? "queue" : ck, oid);
    } else if (id == "removeFromTag") {
        m_ipc.call("loadTagsFor", Json{{"kind", ck}, {"oid", oid}});
        m_ipc.call("tagItem", Json{{"tag", jstr(hint, "tagOid")}, {"on", false}});
    } else if (id == "removeFromPlaylist") {
        m_ipc.call("itemAction", Json{{"kind", kind}, {"oid", oid}, {"action", "removeFromPlaylist"}, {"args", Json{{"item", jstr(hint, "playlistItem")}}}});
    } else if (id == "shareLink" || id == "share") {
        const Json &args = jget(call, "args");
        const std::string k = jstr(args, "kind");
        if (id == "share" && !jbool(m_store.prop("shareSupport"), "linkSharing")) {
            showMessage("This Core shares pictures (share cards), which a terminal can't show.");
            return;
        }
        openShareLink(k.empty() ? (ck == "album" || ck == "artist" ? ck : "track") : k, jstr(args, "oid").empty() ? oid : jstr(args, "oid"));
    } else if (id == "lyrics" || id == "credits" || id == "fileInfo") {
        if (id == "fileInfo") {
            m_ipc.call("itemAction", Json{{"kind", "track"}, {"oid", oid}, {"action", "fileInfo"}, {"args", Json::object()}});
        } else {
            sendCall();
        }
    } else if (id == "export") {
        const Json &args = jget(call, "args");
        m_exportKind = jstr(args, "kind").empty() ? kind : jstr(args, "kind");
        m_exportOid = jstr(args, "oid").empty() ? oid : jstr(args, "oid");
        m_ipc.call("itemExport", Json{{"kind", m_exportKind}, {"oid", m_exportOid}});
        openExportPanel();
    } else if (id == "goAlbum") {
        openAlbum(jstr(open, "key"));
    } else if (id == "goArtist" || id == "goComposer" || id == "goPerformer") {
        if (!jstr(open, "key").empty())
            openArtist(jstr(open, "key"));
        else if (!jstr(open, "oid").empty()) {
            m_artistKey.clear();
            m_artist = {};
            if (m_view != View::Artist)
                m_backStack.push_back(m_view);
            m_view = View::Artist;
            m_ipc.call("openArtist", Json{{"oid", jstr(open, "oid")}});
        }
    } else if (id == "goWork") {
        openWork(jstr(open, "key"));
    } else if (id == "viewAlbums") {
        const std::string performer = jstr(open, "performer");
        m_ipc.setProp("albumsView", Json{{"focus", Json::array({Json{{"column", "performers"}, {"id", performer}, {"text", jstr(tm, "title")}, {"exclude", false}}})}, {"favorites", false}, {"filter", ""}});
        closePanels();
        m_libTab = 0;
        go(View::Library);
    } else if (id == "viewTracks") {
        closePanels();
        m_libTab = 2;
        go(View::Library);
        m_filterText = jstr(tm, "title");
        applyFilter();
    } else if (id == "edit") {
        const Json &ea = jget(call, "args");
        if (jget(ea, "oids").is_array() && jget(ea, "oids").size() > 1) {
            std::vector<std::string> os;
            for (const auto &o : jget(ea, "oids"))
                os.push_back(o.get<std::string>());
            openMultiEditor(jstr(ea, "kind"), os);
        } else {
            openEditor(kind, oid);
        }
    } else if (id == "deleteTag") {
        confirm("Delete 1 tag: are you sure you want to delete the tag \"" + jstr(tm, "title") + "\"? (y/n)", [this, oid] {
            m_ipc.call("deleteTag", Json{{"oid", oid}});
            m_ipc.call("loadList", Json{{"name", "tags"}});
        });
    } else if (id == "deletePlaylist") {
        confirm("Delete playlist \"" + jstr(tm, "title") + "\"? (y/n)", [this, oid] { m_ipc.call("deletePlaylist", Json{{"oid", oid}}); });
    } else if (id == "move" || id == "copy") {
        // Roon's folder picker: the playlist folders the Core has.
        const bool copy = id == "copy";
        std::vector<MenuItem> items;
        items.push_back({"Top level", 0, [this, oid, copy, tm] {
                             if (copy)
                                 m_ipc.call("itemAction", Json{{"kind", "playlist"}, {"oid", oid}, {"action", "copy"}, {"args", Json{{"name", jstr(tm, "title") + " (copy)"}}}});
                             else
                                 m_ipc.call("movePlaylist", Json{{"oid", oid}, {"folderId", ""}});
                         }});
        for (const auto &f : m_store.prop("playlistFolders"))
            if (jbool(f, "custom") || jbool(f, "isRoonFolder")) {
                const std::string fid = jstr(f, "id");
                items.push_back({s(f, "name"), 0, [this, oid, copy, fid, tm] {
                                     if (copy)
                                         m_ipc.call("copyPlaylistToFolder", Json{{"oid", oid}, {"name", jstr(tm, "title") + " (copy)"}, {"folder", fid}});
                                     else
                                         m_ipc.call("movePlaylist", Json{{"oid", oid}, {"folderId", fid}});
                                 }});
            }
        openMenu(copy ? "Copy playlist to" : "Move playlist to", std::move(items));
    } else if (id == "contributeEssentials") {
        openDropsInfo();
    } else if (id == "goFolder") {
        sendCall();
        m_folderWait = true;
    } else if (call.is_object()) {
        sendCall();
    } else if (open.is_object()) {
        const std::string page = jstr(open, "page");
        if (page == "album")
            openAlbum(jstr(open, "key"));
        else if (page == "artist")
            openArtist(jstr(open, "key"));
        else if (page == "work")
            openWork(jstr(open, "key"));
    }
}

// Roon's queue picker (dialog_queue_picker): which part of the queue the next step is about.
void App::openQueueScope(const std::string &title, std::function<void(const std::string &)> next)
{
    openMenu(title + ": which tracks?", {{"Entire queue", 0, [next] { next("all"); }}, {"Upcoming tracks", 0, [next] { next("upcoming"); }}, {"Previous tracks", 0, [next] { next("previous"); }}});
}

// --- tag picker ---------------------------------------------------------------------------------------------

void App::openTagPicker(const std::string &kind, const std::string &oid)
{
    Json a = Json{{"kind", kind}};
    if (!oid.empty())
        a["oid"] = oid;
    else if (kind == "queueAll")
        a["scope"] = m_queueScope;
    m_ipc.call("loadTagsFor", a);
    pushPanel("Add to tag", [this](std::vector<PRow> &rows) {
        rows.push_back(pItem("New tag…", "", [this] {
            openPrompt("New tag", "", [this](const std::string &n) {
                if (!base::trimmed(n).empty())
                    m_ipc.call("createTag", Json{{"name", base::trimmed(n)}, {"forAlbum", true}});
            });
        }));
        const Json &tags = m_store.prop("tags");
        if (!tags.is_array() || tags.empty())
            rows.push_back(pText("No tags yet.", true));
        for (const auto &t : tags) {
            const std::string toid = jstr(t, "oid");
            const bool on = jbool(t, "checked"), part = jbool(t, "partial");
            std::string name = s(t, "name");
            PRow r = pToggle(name, on, [this, toid, on] { m_ipc.call("tagTarget", Json{{"tag", toid}, {"on", !on}}); });
            if (part && !on)
                r.right = "some";
            if (!jstr(t, "profileName").empty() && !jbool(t, "shared"))
                r.right = s(t, "profileName") + (part && !on ? ", some" : "");
            rows.push_back(r);
        }
    }, "Enter / Space: tag or untag   Esc: done");
}

// --- playlist picker ----------------------------------------------------------------------------------------

void App::openPlaylistPicker(const std::string &kind, const std::string &oid)
{
    // What is added: one item, the marked ones, or the queue (no ids to check for duplicates).
    std::vector<std::string> oids;
    if (!oid.empty())
        oids.push_back(oid);
    else if (kind != "queueAll")
        oids.assign(m_marked.begin(), m_marked.end());
    auto act = [this, kind, oid, oids](const std::string &what, Json args, bool skipDuplicates) {
        if (skipDuplicates)
            args["excludeDuplicates"] = true;
        Json a = Json{{"kind", kind}, {"action", what}, {"args", args}};
        if (!oid.empty())
            a["oid"] = oid;
        else if (kind == "queueAll")
            a["scope"] = m_queueScope;
        else if (!oids.empty())
            a["oids"] = oidArray(oids);
        m_ipc.call("itemAction", a);
    };
    // Roon checks for duplicates first (checkPlaylistDuplicates); with none the add goes straight out.
    const std::string dupKind = kind == "artist" ? "performers" : kind == "composer" ? "composers" : kind == "playlist" ? "playlists" : kind == "performance" ? "performances" : "media";
    auto checked = [this, act, oids, kind, dupKind](const std::string &playlist, const std::string &newName, Json args, bool isNew) {
        const std::string what = isNew ? "newPlaylist" : "playlist";
        if (oids.empty() || kind == "tag" || kind == "genre" || kind == "queueAll") {
            act(what, args, false);
            popPanel();
            return;
        }
        m_dup = DupWait{playlist, newName, isNew, true, [act, what, args] { act(what, args, false); }, [act, what, args] { act(what, args, true); }};
        Json c = isNew ? Json{{"newPlaylist", true}, {"name", newName}} : Json{{"playlist", playlist}};
        c["kind"] = dupKind;
        c["oids"] = oidArray(oids);
        m_ipc.call("checkPlaylistDuplicates", c);
        popPanel();
    };
    struct St {
        int tab = 0;               // 0 Recent, 1 All
        std::string folder, filter;
    };
    auto st = std::make_shared<St>();
    pushPanel("Add to playlist", [this, checked, st, kind](std::vector<PRow> &rows) {
        // Tabs: "Recent", "All" and the search ("Filter").
        rows.push_back(pItem(std::string(st->tab == 0 ? "[Recent]  All" : "Recent  [All]") + "   (Tab switches)", "", [st] { st->tab = 1 - st->tab; }));
        rows.push_back(pField("Filter", st->filter, [this, st] { openPrompt("Filter", st->filter, [st](const std::string &t) { st->filter = base::trimmed(t); }); }));
        if (kind != "artist" && kind != "playlist") {
            rows.push_back(pItem(st->tab == 1 && !st->folder.empty() ? "New playlist in this folder…" : "New playlist…", st->filter.empty() ? "" : "\"" + sanitize(st->filter) + "\"", [this, checked, st] {
                openPrompt("New playlist", st->filter, [checked, st](const std::string &n) {
                    if (base::trimmed(n).empty())
                        return;
                    Json a = Json{{"name", base::trimmed(n)}};
                    if (st->tab == 1 && !st->folder.empty())
                        a["folder"] = st->folder;
                    checked("", base::trimmed(n), a, true);
                });
            }));
        }
        const Json &pl = m_store.prop("playlistRows");
        const std::string q = base::toLowerAscii(st->filter);
        auto addable = [](const Json &p) { return (!p.contains("editable") || jbool(p, "editable")) && !jbool(p, "smart") && !(jstr(p, "service").size() && !jbool(p, "editable")); };
        auto row = [&](const Json &p) {
            const std::string poid = jstr(p, "oid");
            rows.push_back(pItem(s(p, "title"), s(p, "subtitle"), [checked, poid] { checked(poid, "", Json{{"playlist", poid}}, false); }));
        };
        if (!q.empty()) {   // the search looks through every playlist
            rows.push_back(pHead("Search"));
            for (const auto &p : pl)
                if (addable(p) && base::toLowerAscii(jstr(p, "title")).find(q) != std::string::npos)
                    row(p);
        } else if (st->tab == 0) {
            std::vector<const Json *> v;
            for (const auto &p : pl)
                if (addable(p))
                    v.push_back(&p);
            std::stable_sort(v.begin(), v.end(), [](const Json *x, const Json *y) { return jget(*x, "modified").get<int64_t>() > jget(*y, "modified").get<int64_t>(); });
            for (const Json *p : v)
                row(*p);
        } else {   // All: folders, then playlists by name, one folder at a time
            const Json &folders = m_store.prop("playlistFolders");
            if (!st->folder.empty()) {
                std::string parent;
                for (const auto &f : folders)
                    if (jstr(f, "id") == st->folder)
                        parent = jstr(f, "parentId");
                rows.push_back(pItem("Up", "", [st, parent] { st->folder = parent; }));
            }
            std::vector<const Json *> fs;
            for (const auto &f : folders)
                if (jstr(f, "parentId") == st->folder && !jbool(f, "tidal") && jint(f, "folderType") != 6 && jint(f, "folderType") != 5)
                    fs.push_back(&f);
            std::sort(fs.begin(), fs.end(), [](const Json *x, const Json *y) { return base::toLowerAscii(jstr(*x, "name")) < base::toLowerAscii(jstr(*y, "name")); });
            for (const Json *f : fs) {
                const std::string id = jstr(*f, "id");
                rows.push_back(pItem(s(*f, "name") + "/", jint(*f, "subPlaylists") ? std::to_string(jint(*f, "subPlaylists")) + " playlists" : "", [st, id] { st->folder = id; }));
            }
            std::vector<const Json *> ps;
            for (const auto &p : pl)
                if (addable(p) && jstr(p, "folderId") == st->folder)
                    ps.push_back(&p);
            std::sort(ps.begin(), ps.end(), [](const Json *x, const Json *y) { return jstr(*x, "sortKey") < jstr(*y, "sortKey"); });
            for (const Json *p : ps)
                row(*p);
        }
    }, "Enter: add here   Tab: Recent / All   Esc: cancel", nullptr, [st](const InputEvent &e, Panel &) {
        if (e.key == '\t' || e.key == KeyTab) {
            st->tab = 1 - st->tab;
            return true;
        }
        return false;
    });
}

// The answer to checkPlaylistDuplicates: no duplicates adds straight away, else Roon's warning
// (`dialog_playlist_duplicate_warning`): its title, text and buttons come from loomd.
void App::playlistDuplicatesAnswered()
{
    const Json &pd = m_store.prop("playlistDuplicates");
    if (!m_dup.pending || !pd.is_object() || jstr(pd, "playlist") != m_dup.playlist || (m_dup.isNew && jstr(pd, "name") != m_dup.newName))
        return;
    m_dup.pending = false;
    if (jint(pd, "duplicates") <= 0) {
        m_ipc.call("clearPlaylistDuplicates");
        if (m_dup.addAll)
            m_dup.addAll();
        return;
    }
    const std::string name = m_dup.isNew ? m_dup.newName : jstr(pd, "name");
    const int dups = jint(pd, "duplicates"), total = jint(pd, "total");
    const bool all = dups == total, singular = dups == 1 && all;
    const bool fromSelection = jstr(pd, "source") == "Selection" || jstr(pd, "source") == "Both" || jint(pd, "source") >= 2;
    std::string title = jstr(pd, "title"), text = jstr(pd, "text");
    if (title.empty())
        title = singular ? "Duplicate track found" : "Duplicate tracks found";
    if (text.empty())
        text = m_dup.isNew ? "Your selection includes tracks that would create duplicates in your \"" + name + "\" playlist."
               : fromSelection ? "Your selection includes tracks that would create duplicates in your \"" + name + "\" playlist."
               : singular ? "This track is already in your \"" + name + "\" playlist."
               : all ? "These tracks are already in your \"" + name + "\" playlist."
                     : "Some of these tracks are already in your \"" + name + "\" playlist.";
    auto addAll = m_dup.addAll, addNew = m_dup.addNew;
    std::vector<MenuItem> items;
    for (const std::string &l : wrap(text, m_screen.cols() - 12))
        items.push_back({l, 0, nullptr, true, true});
    if (!jstr(pd, "detail").empty())
        items.push_back({sanitize(jstr(pd, "detail")), 0, nullptr, true, true});
    auto clear = [this] { m_ipc.call("clearPlaylistDuplicates"); };
    if (jget(pd, "buttons").is_array() && !jget(pd, "buttons").empty()) {
        int n = 0;
        for (const auto &b : jget(pd, "buttons")) {
            const std::string a = jstr(b, "action");
            items.push_back({s(b, "label"), n++ == 0 ? 'a' : 0, [clear, a, addAll, addNew] {
                clear();
                if (a == "add" && addAll)
                    addAll();
                else if (a == "addNew" && addNew)
                    addNew();
            }});
        }
    } else {
        const bool two = m_dup.isNew || fromSelection;
        items.push_back({two ? "Add anyway" : singular || all ? "Don't add" : "Add all tracks", 'a', [clear, two, singular, all, addAll] {
            clear();
            if (two || !(singular || all))
                addAll();
        }});
        items.push_back({two ? "Skip duplicates" : singular || all ? "Add anyway" : "Add only new tracks", 'n', [clear, two, singular, all, addAll, addNew] {
            clear();
            if (!two && (singular || all))
                addAll();
            else
                addNew();
        }});
    }
    openMenu(sanitize(title), std::move(items));
}

// The Drops info dialog (Roon's texts, no store link).
void App::openDropsInfo()
{
    pushPanel("Drops", [this](std::vector<PRow> &rows) {
        addWrapped(rows, "Drops is a music discovery app built around short song clips. Each Drop is a 10-30 second clip of a song with visuals and a caption from the person who shared it, so you can hear exactly what they heard in it.");
        addWrapped(rows, "Make your own Drops, save finds to collections, and follow people whose taste you love.", true);
        rows.push_back(pHead("Share the part that hits."));
        rows.push_back(pItem("Close", "", [this] { popPanel(); }));
    }, "Enter: choose   Esc: close");
}

// --- sheets: file info, lyrics, credits ----------------------------------------------------------------------

void App::openTextSheet()
{
    const std::string kind = jstr(m_store.prop("trackSheet"), "kind");
    if (kind.empty())
        return;
    const std::string head = kind == "credits" ? "Credits" : kind == "info" ? (jstr(m_store.prop("trackSheet"), "heading").empty() ? "File info" : jstr(m_store.prop("trackSheet"), "heading")) : "Lyrics";
    pushPanel(sanitize(head + " · " + jstr(m_store.prop("trackSheet"), "title")), [this](std::vector<PRow> &rows) {
        const Json &sh = m_store.prop("trackSheet");
        const std::string kind = jstr(sh, "kind");
        if (kind == "lyrics") {
            addWrapped(rows, jstr(sh, "text"));
            if (!jstr(sh, "footer").empty())
                rows.push_back(pText("Lyrics by " + s(sh, "footer"), true));
        } else if (kind == "info") {
            auto emit = [&](const Json &rs) {
                for (const auto &r : rs)
                    rows.push_back(pField(s(r, "label"), s(r, "value"), nullptr));
            };
            if (jget(sh, "items").is_array() && jget(sh, "items").size() > 1) {
                for (const auto &it : jget(sh, "items")) {
                    rows.push_back(pHead(s(it, "title")));
                    emit(jget(it, "rows"));
                }
            } else {
                emit(jget(sh, "rows"));
            }
            if (!jstr(sh, "url").empty())
                rows.push_back(pText("View on " + (s(sh, "service").empty() ? std::string("the service") : s(sh, "service")) + ": " + s(sh, "url"), true));
        } else {
            for (const auto &c : jget(sh, "credits")) {
                const std::string key = jstr(c, "key");
                rows.push_back(pItem(s(c, "name"), s(c, "role"), [this, key] {
                    closePanels();
                    openArtist(key);
                }));
            }
        }
    }, "j/k scroll   Esc: close", [this] {
        m_sheetOpen = false;
        m_ipc.call("clearTrackSheet");
    });
}

// --- share link ------------------------------------------------------------------------------------------------

// The post is written on the service's own page. Without a desktop here (SSH) there is no browser to open: the page's address
// is copied to open elsewhere.
void App::openCompose(const char *service, const char *name, const std::string &text)
{
    const std::string page = share::composeUrl(service, text);
    const bool desktop = std::getenv("WAYLAND_DISPLAY") || std::getenv("DISPLAY");
    if (desktop && !std::getenv("LOOM_NO_EXTERNAL")
        && base::spawnDetached("/bin/sh", {"-c", "exec xdg-open \"$1\" >/dev/null 2>&1", "sh", page})) {
        showMessage(std::string("Opened ") + name + " in your browser.", 3000);
    } else {
        copyText(page);
        showMessage(std::string("Copied the link that opens the post on ") + name + ".", 4000);
    }
}

void App::openShareLink(const std::string &kind, const std::string &oid)
{
    // What a post says before the link: the header of the menu this was chosen from.
    const Json &tm = m_store.prop("trackMenu");
    const Json head = jget(jget(tm, "menu"), "header");
    std::string about = jstr(head, "title").empty() ? jstr(tm, "title") : jstr(head, "title");
    if (kind != "artist" && !about.empty() && !jstr(head, "subtitle").empty())
        about += " by " + jstr(head, "subtitle");
    m_ipc.call("shareLink", Json{{"kind", kind}, {"oid", oid}});
    pushPanel("Share link", [this, about](std::vector<PRow> &rows) {
        const Json &sl = m_store.prop("shareLink");
        if (jbool(sl, "failed"))
            rows.push_back(pText("Roon couldn't make a link for this.", false)), rows.back().err = true;
        else if (jstr(sl, "url").empty())
            rows.push_back(pText("Getting the link…", true));
        else {
            addWrapped(rows, jstr(sl, "url"));
            rows.push_back(pItem("Copy link to the clipboard", "", [this, url = jstr(sl, "url")] {
                copyText(url);
                showMessage("Link copied.", 3000);
            }));
            for (const auto &[service, name] : {std::pair{"mastodon", "Mastodon"}, std::pair{"bluesky", "Bluesky"}})
                rows.push_back(pItem(std::string("Share on ") + name, "", [this, service, name, text = (about.empty() ? "" : about + "\n") + jstr(sl, "url")] {
                    openCompose(service, name, text);
                }));
        }
    });
}

// --- export -------------------------------------------------------------------------------------------------------

void App::openExportPanel()
{
    pushPanel("Export", [this](std::vector<PRow> &rows) {
        const Json &ei = m_store.prop("exportInfo");
        const Json &ss = m_store.prop("shareSupport");
        if (jbool(ei, "loading") || !ei.is_object()) {
            rows.push_back(pText("Preparing the export…", true));
            return;
        }
        rows.push_back(pHead(s(ei, "title")));
        rows.push_back(pText(std::to_string(jint(ei, "count")) + " tracks" + (s(ei, "itemsText").empty() ? "" : " · " + s(ei, "itemsText")), true));
        const std::string scope = jstr(ei, "scope");
        rows.push_back(pHead("Folder"));
        rows.push_back(pText("Copy the files, named and tagged, to a folder on this computer.", true));
        rows.push_back(pItem("Export to a folder…", "", [this] {
            openPrompt("Folder to export to", "", [this](const std::string &d) {
                if (!base::trimmed(d).empty())
                    m_ipc.call("exportRun", Json{{"dest", base::trimmed(d)}});
            });
        }));
        const Json &run = m_store.prop("exportRun");
        if (jbool(run, "running") || jint(run, "completedTrackCount") || jint(run, "failedTrackCount"))
            rows.push_back(pText(s(run, "status") + "  " + std::to_string(jint(run, "completedTrackCount")) + " done, " + std::to_string(jint(run, "failedTrackCount")) + " failed", true));
        if (jbool(ss, "soundiiz") && scope != "work") {
            rows.push_back(pHead("Soundiiz"));
            rows.push_back(pItem("Generate a Soundiiz file", "", [this, scope] { m_ipc.call("spreadsheetExport", Json{{"format", "soundiiz"}, {"kind", m_exportKind.empty() ? scope : m_exportKind}, {"oid", m_exportOid}}); }));
        }
        if (jbool(ss, "excel")) {
            rows.push_back(pHead("Excel"));
            rows.push_back(pItem("Generate an Excel file", "", [this, scope] { m_ipc.call("spreadsheetExport", Json{{"format", "excel"}, {"kind", m_exportKind.empty() ? scope : m_exportKind}, {"oid", m_exportOid}}); }));
        }
        const Json &sx = m_store.prop("spreadsheetExport");
        if (sx.is_object() && !jstr(sx, "status").empty())
            rows.push_back(pText(s(sx, "status") + (jstr(sx, "path").empty() ? "" : ": " + s(sx, "path")), jstr(sx, "failed").empty()));
    }, "Enter: choose   Esc: close");
}

// --- delete -----------------------------------------------------------------------------------------------------

void App::openDeleteFlow()
{
    pushPanel("Delete", [this](std::vector<PRow> &rows) {
        const Json &dp = m_store.prop("deletePreview");
        const bool streamingOnly = jint(jget(dp, "counts"), "local") == 0;
        for (const std::string &line : base::split(jstr(dp, "summary"), '\n'))
            if (!line.empty()) {
                rows.push_back(pText(sanitize(line)));
                if (line.find("deleted") != std::string::npos)
                    rows.back().err = true;
            }
        rows.push_back(pItem("View items", "", [this] {
            pushPanel("Items", [this](std::vector<PRow> &rs) {
                const Json &d = m_store.prop("deletePreview");
                int selected = 0;
                for (const auto &it : jget(d, "items"))
                    selected += jbool(it, "selected") ? 1 : 0;
                rs.push_back(pHead(std::to_string(selected) + (selected == 1 ? " item selected" : " items selected")));
                auto send = [this](const std::set<int> &idx) {
                    Json a = Json::array();
                    for (int i : idx)
                        a.push_back(i);
                    m_ipc.call("setDeleteSelection", Json{{"indexes", a}});
                };
                std::set<int> all;
                for (const auto &it : jget(d, "items"))
                    if (jbool(it, "selectable"))
                        all.insert(int(jint(it, "index")));
                rs.push_back(pItem("Select all", "", [send, all] { send(all); }));
                rs.push_back(pItem("Deselect all", "", [send] { send({}); }));
                for (const auto &it : jget(d, "items")) {
                    const int index = int(jint(it, "index"));
                    const bool on = jbool(it, "selected");
                    std::set<int> now;
                    for (const auto &o : jget(d, "items"))
                        if (jbool(o, "selected"))
                            now.insert(int(jint(o, "index")));
                    if (on)
                        now.erase(index);
                    else
                        now.insert(index);
                    PRow r = pToggle(s(it, "title") + (s(it, "kindLabel").empty() ? "" : " " + s(it, "kindLabel")), on, [send, now] { send(now); });
                    r.right = s(it, "reason");
                    r.enabled = jbool(it, "selectable");
                    r.dim = !r.enabled;
                    rs.push_back(r);
                }
            }, "Enter / Space: tick   Esc: back");
        }));
        const bool any = jint(dp, "count") > 0;
        PRow del = pItem(streamingOnly ? "Remove from library" : "Permanently delete", "", [this] {
            auto sure = std::make_shared<bool>(false);
            pushPanel("Are you sure you want to delete these tracks?", [this, sure](std::vector<PRow> &rs) {
                rs.push_back(pToggle("This action cannot be undone.", *sure, [sure] { *sure = !*sure; }));
                rs.push_back(pItem("Yes", "", [this, sure] {
                    if (!*sure) {
                        showMessage("Please confirm that you understand this action.", 4000);
                        return;
                    }
                    m_ipc.call("confirmDelete");
                    popPanel();
                }));
                rs.push_back(pItem("No", "", [this] { popPanel(); }));
            });
        });
        del.enabled = any;
        rows.push_back(del);
        rows.push_back(pItem("Cancel", "", [this] { popPanel(); }));
    }, "Enter: choose   Esc: cancel", [this] {
        m_deleteOpen = false;
        m_ipc.call("clearDeletePreview");
    });
}

} // namespace loom::tui
