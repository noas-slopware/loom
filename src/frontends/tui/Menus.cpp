// Roon's item menu (right click / the three dots) drawn from loomd's `trackMenu.menu`, and the dialogs its
// entries open: tag and playlist pickers, file info / lyrics / credits sheets, share link, export, delete.
#include "App.h"

#include "base/Strings.h"

#include <algorithm>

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
                             } else {
                                 m_ipc.call("itemAction", Json{{"kind", kind}, {"oid", oid}, {"action", how}, {"args", Json::object()}});
                             }
                         }});
    }
    // The quick-action tiles.
    for (const auto &q : jget(menu, "quick")) {
        const std::string id = jstr(q, "id");
        const bool on = jbool(q, "enabled");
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
    if (id == "addTag") {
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
    } else if (id == "improveImage") {
        showMessage("Roon's Art Director page: " + jstr(open, "url"), 9000);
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
        showMessage("Drops: share the part that hits. Make Drops in the Roon app (go.roonlabs.com/Roon/gotdrops).", 9000);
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
    auto action = [this, kind, oid](const std::string &act, Json args) {
        Json a = Json{{"kind", kind}, {"action", act}, {"args", args}};
        if (!oid.empty())
            a["oid"] = oid;
        else if (kind == "queueAll")
            a["scope"] = m_queueScope;
        else if (!m_marked.empty()) {
            std::vector<std::string> v(m_marked.begin(), m_marked.end());
            a["oids"] = oidArray(v);
        }
        m_ipc.call("itemAction", a);
        popPanel();
    };
    pushPanel("Add to playlist", [this, action, kind](std::vector<PRow> &rows) {
        if (kind != "artist" && kind != "playlist")
            rows.push_back(pItem("New playlist…", "", [this, action] {
                openPrompt("New playlist", "", [action](const std::string &n) {
                    if (!base::trimmed(n).empty())
                        action("newPlaylist", Json{{"name", base::trimmed(n)}});
                });
            }));
        const Json &pl = m_store.prop("playlistRows");
        for (const auto &p : pl) {
            if (!jbool(p, "editable") && jstr(p, "service").size())
                continue;
            const std::string poid = jstr(p, "oid");
            rows.push_back(pItem(s(p, "title"), s(p, "subtitle"), [action, poid] { action("playlist", Json{{"playlist", poid}}); }));
        }
    }, "Enter: add here   Esc: cancel");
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

void App::openShareLink(const std::string &kind, const std::string &oid)
{
    m_ipc.call("shareLink", Json{{"kind", kind}, {"oid", oid}});
    pushPanel("Share link", [this](std::vector<PRow> &rows) {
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
