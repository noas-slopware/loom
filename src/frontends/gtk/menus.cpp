#include "menus.h"

#include "app.h"
#include "queue.h"
#include "widgets.h"

#include <adwaita.h>

#include <vector>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

struct Entry {
    std::string icon, text, action, image, tip;
    bool round = false;
    bool separator = false;
    J args;
};

// --- text prompts ---------------------------------------------------------------------------
// An AdwAlertDialog with one entry: onAccept(text) runs for the suggested response.
void prompt(const std::string &heading, const std::string &body, const std::string &initial, const std::string &acceptLabel,
            std::function<void(const std::string &)> onAccept)
{
    AdwDialog *d = adw_alert_dialog_new(heading.c_str(), body.empty() ? nullptr : body.c_str());
    GtkWidget *entry = gtk_entry_new();
    gtk_editable_set_text(GTK_EDITABLE(entry), initial.c_str());
    gtk_entry_set_activates_default(GTK_ENTRY(entry), TRUE);
    adw_alert_dialog_set_extra_child(ADW_ALERT_DIALOG(d), entry);
    adw_alert_dialog_add_responses(ADW_ALERT_DIALOG(d), "cancel", "Cancel", "ok", acceptLabel.c_str(), nullptr);
    adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(d), "ok", ADW_RESPONSE_SUGGESTED);
    adw_alert_dialog_set_default_response(ADW_ALERT_DIALOG(d), "ok");
    adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(d), "cancel");
    on(entry, "changed", [d, entry] {
        gchar *t = g_strstrip(g_strdup(gtk_editable_get_text(GTK_EDITABLE(entry))));
        adw_alert_dialog_set_response_enabled(ADW_ALERT_DIALOG(d), "ok", t[0] != 0);
        g_free(t);
    });
    {
        gchar *t = g_strstrip(g_strdup(initial.c_str()));
        adw_alert_dialog_set_response_enabled(ADW_ALERT_DIALOG(d), "ok", t[0] != 0);
        g_free(t);
    }
    auto *fn = new std::function<void(const std::string &)>(std::move(onAccept));
    g_object_set_data_full(G_OBJECT(d), "accept", fn, +[](gpointer p) { delete static_cast<std::function<void(const std::string &)> *>(p); });
    g_object_set_data(G_OBJECT(d), "entry", entry);
    g_signal_connect(d, "response", cb(+[](AdwAlertDialog *dlg, const char *resp, gpointer) {
        if (g_strcmp0(resp, "ok") != 0)
            return;
        auto *e = GTK_WIDGET(g_object_get_data(G_OBJECT(dlg), "entry"));
        gchar *t = g_strstrip(g_strdup(gtk_editable_get_text(GTK_EDITABLE(e))));
        const std::string text = t;
        g_free(t);
        if (!text.empty())
            (*static_cast<std::function<void(const std::string &)> *>(g_object_get_data(G_OBJECT(dlg), "accept")))(text);
    }), nullptr);
    app().present(d);
    gtk_widget_grab_focus(entry);
}

void confirm(const std::string &heading, const std::string &body, const std::string &acceptLabel, std::function<void()> onAccept,
             std::function<void()> onClosed = {})
{
    AdwDialog *d = adw_alert_dialog_new(heading.c_str(), body.c_str());
    adw_alert_dialog_add_responses(ADW_ALERT_DIALOG(d), "cancel", "Cancel", "ok", acceptLabel.c_str(), nullptr);
    adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(d), "ok", ADW_RESPONSE_DESTRUCTIVE);
    adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(d), "cancel");
    auto *fn = new std::function<void()>(std::move(onAccept));
    g_object_set_data_full(G_OBJECT(d), "accept", fn, +[](gpointer p) { delete static_cast<std::function<void()> *>(p); });
    g_signal_connect(d, "response", cb(+[](AdwAlertDialog *dlg, const char *resp, gpointer) {
        if (g_strcmp0(resp, "ok") == 0)
            (*static_cast<std::function<void()> *>(g_object_get_data(G_OBJECT(dlg), "accept")))();
    }), nullptr);
    if (onClosed)
        on(d, "closed", onClosed);
    app().present(d);
}

// --- the ⋯ menu ----------------------------------------------------------------------------
struct Menu {
    GtkWidget *pop, *anchor, *box;
    std::string kind, oid, albumKey;
    J hint;
};

// Where the next openItemMenu points (set by atPointer for a right-click or long-press).
struct Pending {
    GtkWidget *anchor = nullptr;
    double x = 0, y = 0;
} g_pending;

bool trackLike(const std::string &k) { return k == "track" || k == "queue"; }

std::vector<Entry> entriesFor(JsonObject *t, const std::string &kind)
{
    std::vector<Entry> e;
    auto sep = [&] {
        if (!e.empty() && !e.back().separator) {
            Entry s;
            s.separator = true;
            e.push_back(s);
        }
    };
    auto add = [&](const char *icon, const std::string &text, const std::string &action, J args = J()) {
        Entry x;
        x.icon = icon;
        x.text = text;
        x.action = action;
        x.args = args;
        e.push_back(x);
        return &e.back();
    };
    // A section title (Roon's "Visibility in Roon", "Your file") after a separator.
    auto head = [&](const char *title) {
        if (!e.empty() && e.back().separator && e.back().text.empty())
            e.pop_back();
        Entry h;
        h.separator = true;
        h.text = title;
        e.push_back(h);
    };
    const std::string context = jstr(t, "context");
    const bool streaming = !jstr(t, "service").empty() && !jbool(t, "inLibrary");
    if (kind == "queue") {
        if (!jbool(t, "current"))
            add("media-playback-start-symbolic", "Play this now", "playNow");
        add("media-playlist-consecutive-symbolic", "Play from here", "playFromHere");
        add("list-remove-symbolic", "Remove from queue", "remove");
        sep();
    }
    if (kind == "queueAll") {
        add("list-remove-symbolic", "Clear upcoming", "clearUpcoming");
        add("edit-clear-all-symbolic", "Clear all", "clearAll");
        return e;
    }
    if (trackLike(kind)) {
        if (!streaming)
            add("loom-tag-symbolic", "Add to tag…", "tag");
        if (context == "playlist" && jbool(t, "inEditablePlaylist") && !jstr(t, "playlistItem").empty())
            add("list-remove-symbolic", "Remove from playlist", "removeFromPlaylist", J{{"item", jstr(t, "playlistItem")}});
        if (!streaming && jbool(t, "hasLyrics"))
            add("loom-lyrics-symbolic", "View lyrics…", "lyrics");
        if (!streaming && context != "tracks")
            add("system-users-symbolic", "View credits…", "credits");
        if (!jstr(t, "workKey").empty() && context != "tracks")
            add("audio-x-generic-symbolic", "Go to composition", "go:work:" + jstr(t, "workKey"));
        if (context != "album") {
            if (!jstr(t, "albumKey").empty()) {
                Entry *x = add("media-optical-cd-audio-symbolic", "Go to album", "go:album:" + jstr(t, "albumKey"));
                x->image = jstr(t, "image");
            }
            JsonArray *artists = jarr(t, "artists");
            for (guint i = 0; i < jlen(artists); ++i) {
                Entry *x = add("avatar-default-symbolic", "Go to " + jstr(jat(artists, i), "name"), "go:artist:" + jstr(jat(artists, i), "key"));
                x->round = true;
                x->image = jstr(jat(artists, i), "image");
            }
        }
        if (!streaming)
            add("dialog-information-symbolic", "View file info…", "fileInfo");
        add("emblem-shared-symbolic", "Share…", "share");
        if (jbool(t, "inLibrary")) {
            Entry *x = add("document-edit-symbolic", "Edit track…", "edit");
            x->tip = "Ctrl+I";
        }
        if (jbool(t, "local")) {
            add("folder-open-symbolic", "Go to folder", "goFolder");
            add("user-trash-symbolic", "Delete…", "removeLibrary");
        }
        if (jbool(t, "inLibrary") && !jstr(t, "service").empty())
            add("user-trash-symbolic", "Remove from library…", "removeLibrary");
        add("action-unavailable-symbolic", jbool(t, "banned") ? "Unban this track" : "Ban this track", jbool(t, "banned") ? "unban" : "ban");
        if (jbool(t, "inLibrary")) {
            head("Visibility in Roon");
            if (jbool(t, "hidden"))
                add("view-reveal-symbolic", "Unhide track", "unhide")->tip = "Unhides tracks you've previously hidden in Roon. To see all hidden tracks, visit Settings.";
            else
                add("view-conceal-symbolic", "Hide track", "hide")->tip = "Sets these tracks as hidden. Hidden tracks are not shown in Roon by default, although this can be changed from Settings.";
        }
        if (jbool(t, "local")) {
            head("Your file");
            add("view-refresh-symbolic", "Rescan track", "rescan")->tip = "Checks for updated information in your file tags. This will also scan for updated cover art embedded in your files or saved in the same folder.";
            add("system-search-symbolic", "Re-identify track", "reidentify")->tip = "Tries to match these tracks to Roon's database, just like a new import. This will not affect any edits you've made previously.";
            add("emblem-system-symbolic", "Re-analyze track", "reanalyze")->tip = "Re-analyzes these files for corruption and queues them for a fresh round of audio analysis.";
        }
        if (kind == "queue")
            return e;
        sep();
        add("media-playback-start-symbolic", "Play now", "now");
        add("media-playlist-consecutive-symbolic", "Add next", "next");
        add("view-list-symbolic", "Queue", "queue");
        add("loom-radio-symbolic", "Start radio", "radio");
    } else if (kind == "album") {
        add("loom-tag-symbolic", "Add to tag…", "tag");
        add("emblem-shared-symbolic", "Share…", "share");
        if (jbool(t, "inLibrary")) {
            Entry *x = add("document-edit-symbolic", "Edit album…", "edit");
            x->tip = "Ctrl+I";
        }
        if (jbool(t, "local")) {
            add("folder-open-symbolic", "Go to folder", "goFolder");
            add("user-trash-symbolic", "Delete…", "removeLibrary");
        }
        if (jbool(t, "inLibrary") && !jstr(t, "service").empty())
            add("user-trash-symbolic", "Remove from library…", "removeLibrary");
        add("action-unavailable-symbolic", jbool(t, "banned") ? "Unban this album" : "Ban this album", jbool(t, "banned") ? "unban" : "ban");
        if (jbool(t, "inLibrary")) {
            head("Visibility in Roon");
            if (jbool(t, "hidden"))
                add("view-reveal-symbolic", "Unhide album", "unhide")->tip = "Unhides albums you've previously hidden in Roon. To see all hidden albums, visit Settings.";
            else
                add("view-conceal-symbolic", "Hide album", "hide")->tip = "Sets these albums as hidden. By default, hidden albums are not shown in Roon, although this can be changed from Settings.";
        }
        if (jbool(t, "local")) {
            head("Your file");
            add("view-refresh-symbolic", "Rescan album", "rescan")->tip = "Rescans the selected albums for changes to file tags and embedded artwork. This will also scan for cover art saved in the same folder as the album.";
            add("system-search-symbolic", "Re-identify album", "reidentify")->tip = "Tries to match these albums to Roon's database, just like a new import. This will not affect any edits you've made previously.";
            add("emblem-system-symbolic", "Re-analyze album", "reanalyze")->tip = "Re-analyzes the selected tracks for corruption and queues them for another round of audio analysis.";
        }
        sep();
        add("media-playlist-shuffle-symbolic", "Shuffle", "play:shuffle");
        add("media-playlist-consecutive-symbolic", "Add next", "play:next");
        add("view-list-symbolic", "Queue", "play:queue");
        add("loom-radio-symbolic", "Start radio", "play:radio");
        JsonArray *artists = jarr(t, "artists");
        if (jlen(artists))
            sep();
        for (guint i = 0; i < jlen(artists); ++i) {
            Entry *x = add("avatar-default-symbolic", "Go to " + jstr(jat(artists, i), "name"), "go:artist:" + jstr(jat(artists, i), "key"));
            x->round = true;
            x->image = jstr(jat(artists, i), "image");
        }
    } else if (kind == "artist") {
        add("loom-tag-symbolic", "Add to tag…", "tag");
        add("emblem-shared-symbolic", "Share…", "share");
        if (!jstr(t, "artistOid").empty())
            add("media-optical-cd-audio-symbolic", "View albums in library", "artistAlbums");
        if (!jstr(t, "artistName").empty())
            add("audio-x-generic-symbolic", "View tracks in library", "artistTracks");
        add("action-unavailable-symbolic", jbool(t, "banned") ? "Unban this artist" : "Ban this artist", jbool(t, "banned") ? "unban" : "ban");
    } else if (kind == "work") {
        add("loom-tag-symbolic", "Add to tag…", "tag");
        add("action-unavailable-symbolic", jbool(t, "banned") ? "Unban this composition" : "Ban this composition", jbool(t, "banned") ? "unban" : "ban");
        sep();
        add("media-playback-start-symbolic", "Play now", "play:now");
        add("media-playlist-consecutive-symbolic", "Add next", "play:next");
        add("view-list-symbolic", "Queue", "play:queue");
    } else if (kind == "playlist") {
        if (jstr(t, "service").empty())
            add("loom-tag-symbolic", "Add to tag…", "tag");
        if (jbool(t, "editable")) {
            add("document-edit-symbolic", "Edit…", "editPlaylist");
            add("folder-symbolic", "Move to folder…", "movePlaylist");
        }
        add("edit-copy-symbolic", "Copy…", "copy");
        if (jbool(t, "deletable"))
            add("user-trash-symbolic", "Delete playlist", "delete");
        sep();
        add("media-playback-start-symbolic", "Play now", "play:now");
        add("media-playlist-shuffle-symbolic", "Shuffle", "play:shuffle");
        add("media-playlist-consecutive-symbolic", "Add next", "play:next");
        add("view-list-symbolic", "Queue", "play:queue");
    }
    return e;
}

void act(Menu *m, const std::string &action, const J &args = J())
{
    const std::string kind = m->kind, oid = m->oid;
    gtk_popover_popdown(GTK_POPOVER(m->pop));
    S().call("itemAction", J{{"kind", kind}, {"oid", oid}, {"action", action}, {"args", args}});
}

// The object id the library edits of this menu act on: the row's own, a queue item's track, or the open album
// when the menu came from the album page's header (which has no oid of its own).
std::string menuTargetOid(Menu *m)
{
    if (m->kind == "queue")
        return jstr(S().propObj("trackMenu"), "trackOid");
    if (!m->oid.empty())
        return m->oid;
    return m->kind == "album" ? jstr(S().propObj("album"), "oid") : std::string();
}

void trigger(Menu *m, const Entry &e)
{
    App &a = app();
    const std::string &x = e.action;
    const std::string kind = m->kind, oid = m->oid;
    JsonObject *t = S().propObj("trackMenu");
    GtkWidget *anchor = m->anchor;
    auto close = [m] { gtk_popover_popdown(GTK_POPOVER(m->pop)); };
    if (hasPrefix(x, "go:album:")) { close(); a.openAlbum(x.substr(9)); return; }
    if (hasPrefix(x, "go:artist:")) { close(); a.openArtist(x.substr(10)); return; }
    if (hasPrefix(x, "go:work:")) { close(); a.openWork(x.substr(8)); return; }
    if (x == "tag") { close(); openTagPicker(anchor, kind, oid); return; }
    if (x == "goFolder") {
        close();
        S().call("goToFolder", J{{"kind", kind == "album" ? "album" : "track"}, {"oid", kind == "queue" ? jstr(t, "trackOid") : oid}});
        return;
    }
    if (x == "removeLibrary") { close(); S().call("previewDelete", J{{"kind", kind}, {"oid", oid}}); return; }
    if (x == "hide" || x == "unhide" || x == "rescan" || x == "reidentify" || x == "reanalyze" || x == "edit") {
        close();
        const std::string target = menuTargetOid(m);
        const std::string what = kind == "album" ? "album" : "track";
        if (target.empty())
            return;
        if (x == "edit")
            openMetadataEditor(what, target);
        else if (x == "hide" || x == "unhide")
            S().call("libHide", J{{"kind", what}, {"oids", Jv::strings({target})}, {"hide", x == "hide"}});
        else
            S().call(x == "rescan" ? "libReScan" : x == "reidentify" ? "libReIdentify" : "libReAnalyze", J{{"kind", what}, {"oids", Jv::strings({target})}});
        return;
    }
    if (x == "artistAlbums") {
        close();
        const std::string aoid = jstr(t, "artistOid"), name = jstr(t, "artistName");
        S().setProp("albumsView", J{{"focus", Jv::array({J{{"column", "performers"}, {"id", aoid}, {"text", name}, {"exclude", false}}})}, {"favorites", false}, {"filter", ""}});
        a.go("albums");
        return;
    }
    if (x == "artistTracks") {
        close();
        const std::string name = jstr(t, "artistName");
        a.go("tracks");
        S().call("loadList", J{{"name", "tracks"}, {"filter", name}});
        return;
    }
    if (x == "editPlaylist") { close(); editPlaylist(oid); return; }
    if (x == "movePlaylist") { close(); movePlaylist(oid); return; }
    if (x == "share") {
        close();
        std::string target = kind == "queue" ? jstr(t, "trackOid") : oid;
        openShareDialog(kind == "album" ? "album" : kind == "artist" ? "artist" : "track", target);
        return;
    }
    if (x == "queueTag") { close(); openQueueTagDialog(""); return; }
    if (x == "queueExport") { close(); openQueueExportDialog(""); return; }
    if (hasPrefix(x, "addScope:")) { close(); openPlaylistPicker("queueAll", "", J{{"scope", x.substr(9)}}, true); return; }
    if (x == "rename" || x == "copy") {
        close();
        const std::string title = jstr(t, "title");
        prompt(x == "rename" ? "Rename playlist" : "Copy playlist", "", x == "rename" ? title : title + " (copy)", x == "copy" ? "Copy" : "Save",
               [kind, oid, x](const std::string &name) { S().call("itemAction", J{{"kind", kind}, {"oid", oid}, {"action", x}, {"args", J{{"name", name}}}}); });
        return;
    }
    if (x == "delete") {
        close();
        confirm("Delete playlist", "Delete “" + jstr(t, "title") + "”? This can't be undone.", "Delete",
                [kind, oid] { S().call("itemAction", J{{"kind", kind}, {"oid", oid}, {"action", "delete"}, {"args", J()}}); });
        return;
    }
    if (x == "clearUpcoming" || x == "clearAll") { close(); S().call("clearQueue", J{{"all", x == "clearAll"}}); return; }
    if (hasPrefix(x, "play:")) {
        close();
        const std::string how = x.substr(5);
        if (kind == "album") {
            // the album of this menu: its own key, never the open page's (a grid cell's menu is not the page)
            const std::string key = !m->albumKey.empty() ? m->albumKey : oid.empty() ? jstr(S().propObj("album"), "key") : std::string();
            if (!key.empty())
                S().call("playAlbum", J{{"key", key}, {"how", how}});
        } else if (kind == "playlist") {
            S().call("playPlaylist", J{{"how", how}, {"from", ""}, {"playlist", oid}});
        } else if (kind == "work") {
            S().call("playWork", J{{"how", how}, {"oid", oid}});
        }
        return;
    }
    act(m, x, e.args);
}

GtkWidget *entryButton(Menu *m, const Entry &e)
{
    GtkWidget *b = gtk_button_new();
    addClasses(b, {"flat", "menu-entry"});
    gtk_widget_set_name(b, ("menu-" + e.action).c_str());
    if (!e.tip.empty())
        gtk_widget_set_tooltip_text(b, e.tip.c_str());
    GtkWidget *row = hbox(12);
    GtkWidget *lead;
    if (!e.image.empty() && e.round)
        lead = avatar(e.text.substr(std::min<size_t>(e.text.size(), 6)), e.image, 20);
    else if (!e.image.empty())
        lead = cover(e.image, 20, CoverShape::Square, e.icon.c_str(), "tiny");
    else
        lead = gtk_image_new_from_icon_name(e.icon.c_str());
    gtk_box_append(GTK_BOX(row), lead);
    GtkWidget *l = label(e.text);
    gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(l), 1);
    gtk_widget_set_hexpand(l, TRUE);
    gtk_box_append(GTK_BOX(row), l);
    gtk_button_set_child(GTK_BUTTON(b), row);
    Entry copy = e;
    onClick(b, [m, copy] { trigger(m, copy); });
    return b;
}

void menuRebuild(Menu *m)
{
    clearChildren(m->box);
    JsonObject *live = S().propObj("trackMenu");
    // The daemon answers with the oid as a number string, so a header menu sent without one
    // (album / artist pages: the open item) comes back as "0".
    const std::string wantOid = m->oid.empty() ? std::string("0") : m->oid;
    const bool fresh = live && jstr(live, "kind") == m->kind && jstr(live, "oid") == wantOid;
    J merged(m->hint.obj());
    merged.set("kind", m->kind).set("oid", m->oid);
    if (fresh) {
        GList *members = json_object_get_members(live);
        for (GList *it = members; it; it = it->next) {
            const char *k = static_cast<const char *>(it->data);
            merged.set(k, Jv(json_node_copy(json_object_get_member(live, k))));
        }
        g_list_free(members);
    }
    JsonObject *t = merged.obj();
    const std::string kind = m->kind;
    m->albumKey = jstr(t, "albumKey");

    // header: cover, title, subtitle, heart
    GtkWidget *head = hbox(12);
    setMargins(head, 6);
    const char *ph = kind == "artist" ? "avatar-default-symbolic" : kind == "playlist" || kind == "queueAll" ? "view-list-symbolic" : "media-optical-cd-audio-symbolic";
    if (jbool(t, "round") || kind == "artist")
        gtk_box_append(GTK_BOX(head), avatar(jstr(t, "title"), jstr(t, "image"), 48));
    else
        gtk_box_append(GTK_BOX(head), cover(jstr(t, "image"), 48, CoverShape::Square, ph));
    GtkWidget *tcol = vbox(2);
    gtk_widget_set_hexpand(tcol, TRUE);
    gtk_widget_set_valign(tcol, GTK_ALIGN_CENTER);
    GtkWidget *tl = label(kind == "queueAll" && jstr(t, "title").empty() ? "Queue" : jstr(t, "title"), {"heading"});
    gtk_label_set_ellipsize(GTK_LABEL(tl), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(tl), 1);
    gtk_label_set_lines(GTK_LABEL(tl), 2);
    gtk_label_set_wrap(GTK_LABEL(tl), TRUE);
    gtk_box_append(GTK_BOX(tcol), tl);
    std::string sub = jstr(t, "subtitle");
    if (kind == "queueAll") {
        const gint64 up = jint(t, "upcoming", 0);
        sub = up == 1 ? "1 upcoming item" : std::to_string(up) + " upcoming items";
    }
    if (!sub.empty()) {
        GtkWidget *sl = label(sub, {"dim-label", "caption"});
        gtk_label_set_ellipsize(GTK_LABEL(sl), PANGO_ELLIPSIZE_END);
        gtk_label_set_max_width_chars(GTK_LABEL(sl), 1);
        gtk_box_append(GTK_BOX(tcol), sl);
    }
    gtk_box_append(GTK_BOX(head), tcol);
    if (trackLike(kind) || kind == "album" || kind == "artist") {
        const bool fav = jbool(t, "favorite");
        GtkWidget *heart = heartButton(fav, [m](bool on) { act(m, on ? "favorite" : "unfavorite"); });
        gtk_box_append(GTK_BOX(head), heart);
    }
    gtk_box_append(GTK_BOX(m->box), head);

    // quick actions: Library / Playlist / Listen Later
    if (kind != "queueAll") {
        GtkWidget *quick = hbox(0);
        gtk_widget_add_css_class(quick, "linked");
        gtk_box_set_homogeneous(GTK_BOX(quick), TRUE);
        setMargins(quick, 0, 6, 6, 6);
        struct Q {
            const char *icon, *text, *action, *tip;
            bool enabled;
        };
        const Q qs[] = {
            {"list-add-symbolic", "Library", "addLibrary", "Add to library", !jbool(t, "inLibrary") && !jstr(t, "service").empty()},
            {"view-list-symbolic", "Playlist", "playlist", "Add to playlist", true},
            {"alarm-symbolic", "Listen Later", "listenLater", "Add to Listen Later", (trackLike(kind) || kind == "album" || kind == "artist") && !jbool(t, "listenLater")},
        };
        for (const Q &q : qs) {
            GtkWidget *b = gtk_button_new();
            GtkWidget *c = vbox(2);
            gtk_box_append(GTK_BOX(c), gtk_image_new_from_icon_name(q.icon));
            gtk_box_append(GTK_BOX(c), label(q.text, {"caption"}, 0.5f));
            gtk_button_set_child(GTK_BUTTON(b), c);
            gtk_widget_add_css_class(b, "quick-action");
            gtk_widget_set_tooltip_text(b, q.tip);
            gtk_widget_set_sensitive(b, q.enabled);
            const std::string action = q.action;
            onClick(b, [m, action] {
                if (action == "playlist") {
                    const std::string k = m->kind, o = m->oid;
                    gtk_popover_popdown(GTK_POPOVER(m->pop));
                    openPlaylistPicker(k, o, J(), k != "artist" && k != "playlist");
                } else {
                    act(m, action);
                }
            });
            gtk_box_append(GTK_BOX(quick), b);
        }
        gtk_box_append(GTK_BOX(m->box), quick);
    } else {
        struct S2 {
            const char *scope;
            gint64 n;
            std::string text;
        };
        const gint64 up = jint(t, "upcoming", 0), prev = jint(t, "previous", 0);
        const S2 scopes[] = {
            {"upcoming", up, up == 1 ? "1 upcoming item" : std::to_string(up) + " upcoming items"},
            {"previous", prev, prev == 1 ? "1 previously queued item" : std::to_string(prev) + " previously queued items"},
            {"all", up + prev + 1, "everything in the queue"},
        };
        for (const S2 &s : scopes) {
            if (s.n <= 0)
                continue;
            Entry e;
            e.icon = "list-add-symbolic";
            e.text = "Add " + s.text + " to a playlist…";
            e.action = std::string("addScope:") + s.scope;
            gtk_box_append(GTK_BOX(m->box), entryButton(m, e));
        }
        Entry tag;
        tag.icon = "loom-tag-symbolic";
        tag.text = "Add to tag…";
        tag.action = "queueTag";
        gtk_box_append(GTK_BOX(m->box), entryButton(m, tag));
        Entry ex;
        ex.icon = "document-save-symbolic";
        ex.text = "Export…";
        ex.action = "queueExport";
        gtk_box_append(GTK_BOX(m->box), entryButton(m, ex));
        gtk_box_append(GTK_BOX(m->box), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
    }
    for (const Entry &e : entriesFor(t, kind)) {
        if (e.separator) {
            gtk_box_append(GTK_BOX(m->box), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
            if (!e.text.empty()) {
                GtkWidget *h = label(e.text, {"dim-label", "caption-heading"});
                setMargins(h, 6, 10, 2, 10);
                gtk_box_append(GTK_BOX(m->box), h);
            }
        } else {
            gtk_box_append(GTK_BOX(m->box), entryButton(m, e));
        }
    }
    if (kind == "queueAll") {
        // Roon's radio switches live in the queue's ⋮ menu too
        GtkWidget *radio = vbox(2);
        if (appendRadioMenuItems(radio, [m] { gtk_popover_popdown(GTK_POPOVER(m->pop)); })) {
            gtk_box_append(GTK_BOX(m->box), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
            gtk_box_append(GTK_BOX(m->box), radio);
        } else {
            g_object_ref_sink(radio);
            g_object_unref(radio);
        }
    }
}

} // namespace

static GtkWidget *g_lastMenu = nullptr;
GtkWidget *lastItemMenu() { return g_lastMenu; }

void openItemMenu(GtkWidget *anchor, const std::string &kind, const std::string &oid, const J &hint)
{
    S().call("itemMenu", J{{"kind", kind}, {"oid", oid}, {"hint", hint}});
    auto *m = new Menu;
    m->anchor = anchor;
    m->kind = kind;
    m->oid = oid;
    m->hint = hint;
    m->pop = gtk_popover_new();
    gtk_widget_add_css_class(m->pop, "item-menu");
    gtk_widget_set_parent(m->pop, anchor);
    if (g_pending.anchor == anchor) {
        // opened by a right-click / long-press: point at the pointer, like a context menu
        const GdkRectangle r{int(g_pending.x), int(g_pending.y), 1, 1};
        gtk_popover_set_pointing_to(GTK_POPOVER(m->pop), &r);
        gtk_popover_set_has_arrow(GTK_POPOVER(m->pop), FALSE);
        gtk_widget_set_halign(m->pop, GTK_ALIGN_START);
        g_pending.anchor = nullptr;
    }
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(sw), TRUE);
    gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(sw), 560);
    m->box = vbox(2);
    gtk_widget_set_size_request(m->box, 300, -1);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), m->box);
    gtk_popover_set_child(GTK_POPOVER(m->pop), sw);
    g_object_set_data_full(G_OBJECT(m->pop), "menu", m, +[](gpointer p) { delete static_cast<Menu *>(p); });
    S().watch(m->box, "trackMenu", [m] { menuRebuild(m); });
    on(m->pop, "closed", [m] {
        g_idle_add_once(+[](gpointer p) {
            auto *pop = GTK_WIDGET(p);
            if (gtk_widget_get_parent(pop))
                gtk_widget_unparent(pop);
            g_object_unref(pop);
        }, g_object_ref(m->pop));
    });
    if (!app().shot.out.empty())
        gtk_popover_set_autohide(GTK_POPOVER(m->pop), FALSE);   // headless screenshots have no seat to grab
    g_lastMenu = m->pop;
    g_object_add_weak_pointer(G_OBJECT(m->pop), reinterpret_cast<gpointer *>(&g_lastMenu));
    gtk_popover_popup(GTK_POPOVER(m->pop));
}

void atPointer(GtkWidget *anchor, double x, double y, const std::function<void()> &fn)
{
    g_pending = {anchor, x, y};
    fn();
    g_pending.anchor = nullptr;
}

void openItemMenuAt(GtkWidget *anchor, double x, double y, const std::string &kind, const std::string &oid, const J &hint)
{
    atPointer(anchor, x, y, [&] { openItemMenu(anchor, kind, oid, hint); });
}

bool openRowMenuAt(GtkWidget *anchor, double x, double y, const std::string &kind, JsonObject *row)
{
    static const char *kinds[] = {"album", "artist", "playlist", "work", "track"};
    bool known = false;
    for (const char *k : kinds)
        known = known || kind == k;
    const std::string oid = jstr(row, "oid");
    if (!known || !row || oid.empty())
        return false;
    J hint{{"title", jstr(row, "title").empty() ? jstr(row, "name") : jstr(row, "title")},
           {"subtitle", jstr(row, "artist").empty() ? jstr(row, "subtitle") : jstr(row, "artist")},
           {"image", jstr(row, "image")}};
    if (kind == "album" && !jstr(row, "key").empty())
        hint.set("albumKey", jstr(row, "key"));
    openItemMenuAt(anchor, x, y, kind, oid, hint);
    return true;
}

// ============================================================================================
// pickers
// ============================================================================================
JsonObject *playlistRow(const std::string &oid)
{
    JsonArray *rows = S().propArr("playlistRows");
    for (guint i = 0; i < jlen(rows); ++i)
        if (jstr(jat(rows, i), "oid") == oid)
            return jat(rows, i);
    return nullptr;
}

void openPlaylistPicker(const std::string &kind, const std::string &oid, const J &args, bool canCreate)
{
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, "Add to playlist");
    adw_dialog_set_content_width(d, 440);
    adw_dialog_set_content_height(d, 560);
    GtkWidget *tv = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
    GtkWidget *page = adw_preferences_page_new();
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), page);
    adw_dialog_set_child(d, tv);
    if (canCreate) {
        GtkWidget *g = adw_preferences_group_new();
        GtkWidget *row = adw_entry_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), "New playlist");
        GtkWidget *create = gtk_button_new_with_label("Create");
        addClasses(create, {"suggested-action"});
        gtk_widget_set_valign(create, GTK_ALIGN_CENTER);
        gtk_widget_set_sensitive(create, FALSE);
        adw_entry_row_add_suffix(ADW_ENTRY_ROW(row), create);
        on(row, "changed", [row, create] { gtk_widget_set_sensitive(create, gtk_editable_get_text(GTK_EDITABLE(row))[0] != 0); });
        auto doCreate = [d, row, kind, oid, args] {
            const std::string name = gtk_editable_get_text(GTK_EDITABLE(row));
            if (name.empty())
                return;
            J a(args.obj());
            a.set("name", name);
            S().call("itemAction", J{{"kind", kind}, {"oid", oid}, {"action", "newPlaylist"}, {"args", a}});
            adw_dialog_close(d);
        };
        onClick(create, doCreate);
        on(row, "entry-activated", doCreate);
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
        adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g));
    }
    GtkWidget *g = adw_preferences_group_new();
    JsonArray *rows = S().propArr("playlistRows");
    int added = 0;
    for (guint i = 0; i < jlen(rows); ++i) {
        JsonObject *p = jat(rows, i);
        if (!jbool(p, "editable", true) || jbool(p, "smart"))
            continue;
        GtkWidget *row = adw_action_row_new();
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(p, "title").c_str());
        adw_action_row_set_subtitle(ADW_ACTION_ROW(row), jstr(p, "subtitle").c_str());
        adw_action_row_add_prefix(ADW_ACTION_ROW(row), cover(jstr(p, "image"), 40, CoverShape::Square, "view-list-symbolic"));
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
        const std::string poid = jstr(p, "oid");
        on(row, "activated", [d, kind, oid, args, poid] {
            J a(args.obj());
            a.set("playlist", poid);
            S().call("itemAction", J{{"kind", kind}, {"oid", oid}, {"action", "playlist"}, {"args", a}});
            adw_dialog_close(d);
        });
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
        ++added;
    }
    if (!added)
        adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(g), canCreate ? "No playlists here yet. Name a new one above." : "No playlists here yet.");
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g));
    app().present(d);
}

void openTagPicker(GtkWidget *anchor, const std::string &kind, const std::string &oid)
{
    if (kind.empty())
        S().call("loadTags");
    else if (kind == "genre")
        S().call("loadTagsFor", J{{"kind", "genre"}, {"oid", ""}});
    else
        S().call("loadTagsFor", J{{"kind", kind}, {"oid", oid}});
    GtkWidget *pop = gtk_popover_new();
    if (anchor && gtk_widget_get_root(anchor))
        gtk_widget_set_parent(pop, anchor);
    else
        gtk_widget_set_parent(pop, GTK_WIDGET(app().win));
    GtkWidget *box = vbox(8);
    setMargins(box, 6);
    gtk_widget_set_size_request(box, 300, -1);
    gtk_box_append(GTK_BOX(box), label("Tags", {"heading"}));
    GtkWidget *entryRow = hbox(6);
    GtkWidget *entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(entry), "New tag");
    gtk_widget_set_hexpand(entry, TRUE);
    GtkWidget *addB = iconButton("list-add-symbolic", "Create and add", {"suggested-action"});
    gtk_widget_set_sensitive(addB, FALSE);
    on(entry, "changed", [entry, addB] { gtk_widget_set_sensitive(addB, gtk_editable_get_text(GTK_EDITABLE(entry))[0] != 0); });
    auto create = [entry] {
        const std::string n = gtk_editable_get_text(GTK_EDITABLE(entry));
        if (n.empty())
            return;
        S().call("createTag", J{{"name", n}, {"forAlbum", true}});
        gtk_editable_set_text(GTK_EDITABLE(entry), "");
    };
    onClick(addB, create);
    on(entry, "activate", create);
    gtk_box_append(GTK_BOX(entryRow), entry);
    gtk_box_append(GTK_BOX(entryRow), addB);
    gtk_box_append(GTK_BOX(box), entryRow);
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(sw), TRUE);
    gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(sw), 360);
    GtkWidget *list = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(list), GTK_SELECTION_NONE);
    gtk_widget_add_css_class(list, "boxed-list");
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), list);
    gtk_box_append(GTK_BOX(box), sw);
    GtkWidget *empty = label("No tags yet. Name one above.", {"dim-label"});
    gtk_box_append(GTK_BOX(box), empty);
    gtk_popover_set_child(GTK_POPOVER(pop), box);
    S().watch(list, "tags", [list, empty] {
        clearChildren(list);
        JsonArray *tags = S().propArr("tags");
        for (guint i = 0; i < jlen(tags); ++i) {
            JsonObject *tg = jat(tags, i);
            const bool editable = jbool(tg, "editable", true), checked = jbool(tg, "checked");
            GtkWidget *row = adw_action_row_new();
            adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), (jstr(tg, "name") + (editable ? "" : " · smart")).c_str());
            GtkWidget *check = gtk_check_button_new();
            gtk_check_button_set_active(GTK_CHECK_BUTTON(check), checked);
            gtk_widget_set_can_target(check, FALSE);
            adw_action_row_add_prefix(ADW_ACTION_ROW(row), check);
            if (jint(tg, "count", 0) > 0)
                adw_action_row_add_suffix(ADW_ACTION_ROW(row), label(std::to_string(jint(tg, "count", 0)), {"dim-label", "numeric"}));
            gtk_widget_set_sensitive(row, editable);
            gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), editable);
            const std::string toid = jstr(tg, "oid");
            on(row, "activated", [toid, checked] { S().call("tagTarget", J{{"tag", toid}, {"on", !checked}}); });
            gtk_list_box_append(GTK_LIST_BOX(list), row);
        }
        gtk_widget_set_visible(empty, jlen(tags) == 0);
        gtk_widget_set_visible(gtk_widget_get_parent(gtk_widget_get_parent(list)), jlen(tags) > 0);
    });
    on(pop, "closed", [pop] {
        g_idle_add_once(+[](gpointer p) {
            if (gtk_widget_get_parent(GTK_WIDGET(p)))
                gtk_widget_unparent(GTK_WIDGET(p));
            g_object_unref(p);
        }, g_object_ref(pop));
    });
    gtk_popover_popup(GTK_POPOVER(pop));
}

// ============================================================================================
// playlist actions
// ============================================================================================
void newPlaylist()
{
    prompt("Create playlist", "", "", "Create", [](const std::string &name) { S().call("createPlaylist", J{{"name", name}}); });
}

static void trackSmartDialog()
{
    AdwDialog *d = adw_alert_dialog_new("New smart playlist", "Tracks matching these criteria will automatically stay in this playlist.");
    GtkWidget *list = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(list), GTK_SELECTION_NONE);
    gtk_widget_add_css_class(list, "boxed-list");
    GtkWidget *name = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(name), "Name");
    GtkWidget *filter = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(filter), "Text filter (optional)");
    GtkWidget *favs = adw_switch_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(favs), "Favourites only");
    gtk_list_box_append(GTK_LIST_BOX(list), name);
    gtk_list_box_append(GTK_LIST_BOX(list), filter);
    gtk_list_box_append(GTK_LIST_BOX(list), favs);
    adw_alert_dialog_set_extra_child(ADW_ALERT_DIALOG(d), list);
    adw_alert_dialog_add_responses(ADW_ALERT_DIALOG(d), "cancel", "Cancel", "ok", "Create", nullptr);
    adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(d), "ok", ADW_RESPONSE_SUGGESTED);
    adw_alert_dialog_set_response_enabled(ADW_ALERT_DIALOG(d), "ok", FALSE);
    on(name, "changed", [d, name] { adw_alert_dialog_set_response_enabled(ADW_ALERT_DIALOG(d), "ok", gtk_editable_get_text(GTK_EDITABLE(name))[0] != 0); });
    g_object_set_data(G_OBJECT(d), "name", name);
    g_object_set_data(G_OBJECT(d), "filter", filter);
    g_object_set_data(G_OBJECT(d), "favs", favs);
    g_signal_connect(d, "response", cb(+[](AdwAlertDialog *dlg, const char *resp, gpointer) {
        if (g_strcmp0(resp, "ok") != 0)
            return;
        auto get = [dlg](const char *k) { return std::string(gtk_editable_get_text(GTK_EDITABLE(g_object_get_data(G_OBJECT(dlg), k)))); };
        const bool favs = adw_switch_row_get_active(ADW_SWITCH_ROW(g_object_get_data(G_OBJECT(dlg), "favs")));
        S().call("createTrackSmartPlaylist", J{{"name", get("name")}, {"filter", get("filter")}, {"favorites", favs}});
    }), nullptr);
    app().present(d);
}

void newSmartPlaylist()
{
    AdwDialog *d = adw_alert_dialog_new("New smart playlist", "Smart Playlists can be made from tracks or albums. Pick one to get started.");
    adw_alert_dialog_add_responses(ADW_ALERT_DIALOG(d), "cancel", "Cancel", "albums", "Albums", "tracks", "Tracks", nullptr);
    adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(d), "cancel");
    g_signal_connect(d, "response", cb(+[](AdwAlertDialog *, const char *resp, gpointer) {
        if (g_strcmp0(resp, "albums") == 0)
            app().go("albums", {{"focus", "1"}});
        else if (g_strcmp0(resp, "tracks") == 0)
            trackSmartDialog();
    }), nullptr);
    app().present(d);
}

void newPlaylistFolder(const std::string &parentId)
{
    prompt("New folder", "", "", "Create", [parentId](const std::string &name) { S().call("createPlaylistFolder", J{{"name", name}, {"parentId", parentId}}); });
}

void renamePlaylistFolder(const std::string &folderId, const std::string &name)
{
    prompt("Rename folder", "", name, "Save", [folderId](const std::string &n) { S().call("renamePlaylistFolder", J{{"folderId", folderId}, {"name", n}}); });
}

void confirmDeletePlaylistFolder(const std::string &folderId, const std::string &name)
{
    confirm("Delete folder", "Delete the folder \"" + name + "\"?", "Delete", [folderId] { S().call("deletePlaylistFolder", J{{"folderId", folderId}}); });
}

void editPlaylist(const std::string &oid)
{
    JsonObject *p = playlistRow(oid);
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, "Edit playlist");
    adw_dialog_set_content_width(d, 460);
    GtkWidget *tv = adw_toolbar_view_new();
    GtkWidget *hdr = adw_header_bar_new();
    adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(hdr), FALSE);
    adw_header_bar_set_show_start_title_buttons(ADW_HEADER_BAR(hdr), FALSE);
    GtkWidget *cancel = gtk_button_new_with_label("Cancel");
    GtkWidget *save = gtk_button_new_with_label("Save");
    gtk_widget_add_css_class(save, "suggested-action");
    adw_header_bar_pack_start(ADW_HEADER_BAR(hdr), cancel);
    adw_header_bar_pack_end(ADW_HEADER_BAR(hdr), save);
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hdr);
    GtkWidget *page = adw_preferences_page_new();
    GtkWidget *g = adw_preferences_group_new();
    GtkWidget *name = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(name), "Name");
    gtk_editable_set_text(GTK_EDITABLE(name), jstr(p, "title").c_str());
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), name);
    // Owner: shared or one profile.
    std::vector<std::string> ownerIds{""};
    GtkStringList *owners = gtk_string_list_new(nullptr);
    gtk_string_list_append(owners, "Shared (all profiles)");
    JsonArray *profiles = S().propArr("profiles");
    guint ownerSel = 0;
    for (guint i = 0; i < jlen(profiles); ++i) {
        JsonObject *pr = jat(profiles, i);
        ownerIds.push_back(jstr(pr, "oid"));
        gtk_string_list_append(owners, jstr(pr, "name").c_str());
        if (jstr(pr, "oid") == jstr(p, "owner"))
            ownerSel = i + 1;
    }
    GtkWidget *owner = adw_combo_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(owner), "Owner");
    adw_combo_row_set_model(ADW_COMBO_ROW(owner), G_LIST_MODEL(owners));
    adw_combo_row_set_selected(ADW_COMBO_ROW(owner), ownerSel);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), owner);
    std::vector<std::string> folderIds{""};
    GtkStringList *folders = gtk_string_list_new(nullptr);
    gtk_string_list_append(folders, "My Playlists");
    JsonArray *fl = S().propArr("playlistFolders");
    guint folderSel = 0;
    for (guint i = 0; i < jlen(fl); ++i) {
        JsonObject *f = jat(fl, i);
        if (!jbool(f, "custom"))
            continue;
        folderIds.push_back(jstr(f, "id"));
        gtk_string_list_append(folders, jstr(f, "name").c_str());
        if (jstr(f, "id") == jstr(p, "folderId"))
            folderSel = guint(folderIds.size() - 1);
    }
    GtkWidget *folder = adw_combo_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(folder), "Folder");
    adw_combo_row_set_model(ADW_COMBO_ROW(folder), G_LIST_MODEL(folders));
    adw_combo_row_set_selected(ADW_COMBO_ROW(folder), folderSel);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), folder);
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g));
    GtkWidget *g2 = adw_preferences_group_new();
    GtkWidget *del = adw_button_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(del), "Delete playlist");
    gtk_widget_add_css_class(del, "destructive-action");
    gtk_widget_set_visible(del, jbool(p, "deletable", true));
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g2), del);
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g2));
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), page);
    adw_dialog_set_child(d, tv);
    const std::string origName = jstr(p, "title"), origOwner = jstr(p, "owner"), origFolder = jstr(p, "folderId");
    onClick(cancel, [d] { adw_dialog_close(d); });
    on(del, "activated", [d, oid] {
        adw_dialog_close(d);
        confirmDeletePlaylist(oid);
    });
    onClick(save, [d, oid, name, owner, folder, ownerIds, folderIds, origName, origOwner, origFolder] {
        const std::string n = gtk_editable_get_text(GTK_EDITABLE(name));
        if (!n.empty() && n != origName)
            S().call("renamePlaylist", J{{"oid", oid}, {"name", n}});
        const std::string ow = ownerIds[std::min<size_t>(adw_combo_row_get_selected(ADW_COMBO_ROW(owner)), ownerIds.size() - 1)];
        if (ow != origOwner)
            S().call("setPlaylistOwner", J{{"oid", oid}, {"profileOid", ow}});
        const std::string fo = folderIds[std::min<size_t>(adw_combo_row_get_selected(ADW_COMBO_ROW(folder)), folderIds.size() - 1)];
        if (fo != origFolder)
            S().call("movePlaylist", J{{"oid", oid}, {"folderId", fo}});
        adw_dialog_close(d);
    });
    app().present(d);
}

void movePlaylist(const std::string &oid)
{
    JsonObject *p = playlistRow(oid);
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, "Move playlist");
    adw_dialog_set_content_width(d, 420);
    GtkWidget *tv = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
    GtkWidget *page = adw_preferences_page_new();
    GtkWidget *g = adw_preferences_group_new();
    adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(g), esc("Choose a folder for \"" + jstr(p, "title") + "\".").c_str());
    auto addRow = [&](const std::string &title, const std::string &fid) {
        GtkWidget *row = adw_action_row_new();
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), title.c_str());
        adw_action_row_add_prefix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name("folder-symbolic"));
        if (fid == jstr(p, "folderId"))
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name("object-select-symbolic"));
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
        on(row, "activated", [d, oid, fid] {
            S().call("movePlaylist", J{{"oid", oid}, {"folderId", fid}});
            adw_dialog_close(d);
        });
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
    };
    addRow("My Playlists (top level)", "");
    JsonArray *fl = S().propArr("playlistFolders");
    for (guint i = 0; i < jlen(fl); ++i)
        if (jbool(jat(fl, i), "custom"))
            addRow(jstr(jat(fl, i), "name"), jstr(jat(fl, i), "id"));
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g));
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), page);
    adw_dialog_set_child(d, tv);
    app().present(d);
}

void confirmDeletePlaylist(const std::string &oid)
{
    JsonObject *p = playlistRow(oid);
    confirm("Delete playlist",
            "Are you sure you want to delete the playlist \"" + jstr(p, "title") +
                "\"? Playlists from your hard drive will be permanently deleted. Playlists from streaming services will be removed from that service.",
            "Delete", [oid] { S().call("deletePlaylist", J{{"oid", oid}}); });
}

// ============================================================================================
// global dialogs: track sheet, remove from library
// ============================================================================================
static void showTrackSheet()
{
    JsonObject *s = S().propObj("trackSheet");
    const std::string kind = jstr(s, "kind");
    if (kind.empty())
        return;
    AdwDialog *d = adw_dialog_new();
    const std::string head = kind == "credits" ? "Credits" : kind == "info" ? (jstr(s, "heading").empty() ? "File info" : jstr(s, "heading")) : "Lyrics";
    adw_dialog_set_title(d, (head + " · " + jstr(s, "title")).c_str());
    adw_dialog_set_content_width(d, 440);
    adw_dialog_set_content_height(d, 640);
    GtkWidget *tv = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
    GtkWidget *page = adw_preferences_page_new();
    GtkWidget *g = adw_preferences_group_new();
    if (kind == "lyrics") {
        GtkWidget *l = label(jstr(s, "text"), {"sheet-lyrics"});
        gtk_label_set_wrap(GTK_LABEL(l), TRUE);
        gtk_label_set_selectable(GTK_LABEL(l), TRUE);
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), l);
        if (!jstr(s, "footer").empty()) {
            GtkWidget *f = label("Lyrics by " + jstr(s, "footer"), {"dim-label"});
            gtk_widget_set_margin_top(f, 12);
            adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), f);
        }
    } else if (kind == "info") {
        JsonArray *rows = jarr(s, "rows");
        for (guint i = 0; i < jlen(rows); ++i) {
            JsonObject *r = jat(rows, i);
            GtkWidget *row = adw_action_row_new();
            gtk_widget_add_css_class(row, "property");
            adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(r, "label").c_str());
            adw_action_row_set_subtitle(ADW_ACTION_ROW(row), esc(jstr(r, "value")).c_str());
            adw_action_row_set_subtitle_selectable(ADW_ACTION_ROW(row), TRUE);
            adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
        }
        if (!jstr(s, "url").empty()) {
            const std::string url = jstr(s, "url");
            GtkWidget *b = gtk_button_new_with_label(("View on " + (jstr(s, "service").empty() ? std::string("the service") : jstr(s, "service"))).c_str());
            addClasses(b, {"pill"});
            gtk_widget_set_halign(b, GTK_ALIGN_CENTER);
            gtk_widget_set_margin_top(b, 12);
            onClick(b, [url] { app().openUri(url); });
            adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), b);
        }
    } else {
        JsonArray *cr = jarr(s, "credits");
        for (guint i = 0; i < jlen(cr); ++i) {
            JsonObject *c = jat(cr, i);
            GtkWidget *row = adw_action_row_new();
            adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(c, "name").c_str());
            if (!jstr(c, "role").empty())
                adw_action_row_set_subtitle(ADW_ACTION_ROW(row), esc(jstr(c, "role")).c_str());
            adw_action_row_add_prefix(ADW_ACTION_ROW(row), avatar(jstr(c, "name"), jstr(c, "image"), 32));
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name("go-next-symbolic"));
            gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
            const std::string key = jstr(c, "key");
            on(row, "activated", [d, key] {
                adw_dialog_close(d);
                app().openArtist(key);
            });
            adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
        }
    }
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g));
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), page);
    adw_dialog_set_child(d, tv);
    on(d, "closed", [] { S().call("clearTrackSheet"); });
    app().present(d);
}

void installGlobalDialogs()
{
    S().watch(nullptr, "trackSheet", [] { showTrackSheet(); }, false);
    installDeleteFlow();
}

} // namespace loom::gtk
