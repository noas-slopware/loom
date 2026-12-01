// Shared pieces of the detail pages (load states, copy title, mentions, view-all shelves) and Roon's additions to the
// composition, tag and playlist pages (workdetails.broo, tagdetails.broo, playlistdetails.broo).
#include "detail_more.h"

#include "../menus.h"
#include "../nowplaying.h"
#include "browse.h"

#include <adwaita.h>

#include <algorithm>
#include <memory>
#include <set>

namespace loom::gtk {

namespace {
Store &S() { return app().store; }
} // namespace

GtkWidget *detailStatusPage(JsonObject *obj)
{
    const std::string st = jstr(obj, "status");
    if (st.empty() || st == "Loaded" || st == "InProgress")
        return nullptr;
    const char *icon = st == "Deleted" ? "user-trash-symbolic" : st == "NetworkError" ? "network-offline-symbolic" : "dialog-warning-symbolic";
    GtkWidget *p = statusPage(icon, jstr(obj, "statusText").empty() ? st : jstr(obj, "statusText"));
    gtk_widget_set_name(p, "detail-status");
    return p;
}

void copyOnHold(GtkWidget *w, const std::string &text)
{
    onContextMenu(w, [w, text](double, double) {
        gdk_clipboard_set_text(gtk_widget_get_clipboard(w), text.c_str());
        app().toast("Copied to clipboard");
    });
    gtk_widget_set_tooltip_text(w, "Long press or right-click to copy");
}

GtkWidget *mentionsOf(JsonArray *texts, const std::string &heading)
{
    for (guint i = 0; i < jlen(texts); ++i)
        if (GtkWidget *m = npMentions(heading, jarr(jat(texts, i), "mentions")))
            return m;
    return nullptr;
}

GtkWidget *viewAllShelf(const std::string &title, const std::string &prop, const std::string &field, const std::string &kind, JsonArray *rows,
                        const std::string &subtitle, bool yearLabels)
{
    auto open = [title, prop, field, kind, subtitle, yearLabels] {
        app().go("viewall", {{"prop", prop}, {"field", field}, {"kind", kind}, {"title", title}, {"subtitle", subtitle}, {"yearLabels", yearLabels ? "1" : ""}});
    };
    if (kind == "people")
        return peopleShelf(title, rows, open);
    if (kind == "albums")
        return albumsShelf(subtitle.empty() ? title : title + " · " + subtitle, rows, open);
    // tracks: the heading with "View all"
    GtkWidget *b = gtk_button_new_with_label("View all");
    addClasses(b, {"flat"});
    onClick(b, open);
    gtk_widget_set_name(b, "viewall-tracks");
    return sectionHeader(title, b);
}

// ============================================================================================
// composition
// ============================================================================================
GtkWidget *workExtras(JsonObject *w)
{
    GtkWidget *box = vbox(16);
    gtk_widget_set_name(box, "work-extras");
    // "N recordings" scrolls to the recordings
    const gint64 recs = jint(w, "total", jint(w, "recordings", 0));
    if (recs > 0) {
        GtkWidget *b = gtk_button_new_with_label(recs == 1 ? "1 recording" : (std::to_string(recs) + " recordings").c_str());
        addClasses(b, {"flat"});
        gtk_widget_set_halign(b, GTK_ALIGN_START);
        gtk_widget_set_name(b, "work-recordings-link");
        onClick(b, [b] {
            GtkWidget *sw = gtk_widget_get_ancestor(b, GTK_TYPE_SCROLLED_WINDOW);
            GtkWidget *target = gtk_widget_get_ancestor(b, GTK_TYPE_BOX);
            if (!sw || !target)
                return;
            std::function<GtkWidget *(GtkWidget *)> find = [&](GtkWidget *x) -> GtkWidget * {
                if (!x)
                    return nullptr;
                if (g_strcmp0(gtk_widget_get_name(x), "work-recordings") == 0)
                    return x;
                for (GtkWidget *c = gtk_widget_get_first_child(x); c; c = gtk_widget_get_next_sibling(c))
                    if (GtkWidget *f = find(c))
                        return f;
                return nullptr;
            };
            GtkWidget *rec = find(gtk_scrolled_window_get_child(GTK_SCROLLED_WINDOW(sw)));
            graphene_point_t pt, origin = GRAPHENE_POINT_INIT(0, 0);
            if (rec && gtk_widget_compute_point(rec, gtk_scrolled_window_get_child(GTK_SCROLLED_WINDOW(sw)), &origin, &pt))
                scrollTo(gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(sw)), sw, pt.y, 300);
        });
        gtk_box_append(GTK_BOX(box), b);
    }
    // tags (each opens its page; a right-click removes it from the composition)
    JsonArray *tags = jarr(w, "tags");
    if (jlen(tags)) {
        GtkWidget *chips = adw_wrap_box_new();
        adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(chips), 6);
        for (guint i = 0; i < jlen(tags); ++i) {
            JsonObject *t = jat(tags, i);
            GtkWidget *b = gtk_button_new_with_label(jstr(t, "name").c_str());
            addClasses(b, {"chip-tag"});
            const std::string key = jstr(t, "key"), toid = jstr(t, "oid");
            gtk_widget_set_name(b, ("work-tag-" + key).c_str());
            onClick(b, [key, toid] { app().openTag(toid.empty() ? key : toid); });
            const std::string woid = jstr(w, "oid");
            onContextMenu(b, [b, toid, woid](double, double) {
                GtkWidget *pop = gtk_popover_new();
                GtkWidget *rm = gtk_button_new_with_label("Remove tag");
                addClasses(rm, {"flat"});
                onClick(rm, [pop, toid, woid] {
                    gtk_popover_popdown(GTK_POPOVER(pop));
                    // as the menu's "Remove from tag": the work becomes the tag target, then the tag goes off
                    S().call("loadTagsFor", J{{"kind", "work"}, {"oid", woid}});
                    S().call("tagItem", J{{"tag", toid}, {"on", false}});
                });
                gtk_popover_set_child(GTK_POPOVER(pop), rm);
                gtk_widget_set_parent(pop, b);
                on(pop, "closed", [pop] { g_idle_add_once(+[](gpointer x) { gtk_widget_unparent(GTK_WIDGET(x)); }, pop); });
                gtk_popover_popup(GTK_POPOVER(pop));
            });
            adw_wrap_box_append(ADW_WRAP_BOX(chips), b);
        }
        gtk_box_append(GTK_BOX(box), chips);
    }
    // the parts (section, title, role, first line), limited until expanded
    JsonArray *parts = jarr(w, "parts");
    if (jlen(parts)) {
        GtkWidget *ex = gtk_expander_new(("Parts · " + std::to_string(jlen(parts))).c_str());
        gtk_widget_set_name(ex, "work-parts");
        GtkWidget *pl = vbox(4);
        std::string section;
        for (guint i = 0; i < jlen(parts); ++i) {
            JsonObject *pt = jat(parts, i);
            if (jstr(pt, "section") != section && !jstr(pt, "section").empty()) {
                section = jstr(pt, "section");
                gtk_box_append(GTK_BOX(pl), label(section, {"heading"}));
            }
            std::string t = jstr(pt, "title");
            if (!jstr(pt, "role").empty())
                t += " · " + jstr(pt, "role");
            gtk_box_append(GTK_BOX(pl), label(t));
            if (!jstr(pt, "firstLine").empty())
                gtk_box_append(GTK_BOX(pl), label(jstr(pt, "firstLine"), {"dim-label", "caption"}));
        }
        gtk_expander_set_child(GTK_EXPANDER(ex), pl);
        gtk_box_append(GTK_BOX(box), ex);
    }
    if (GtkWidget *m = mentionsOf(jarr(w, "texts"), "Mentioned in this description"))
        gtk_box_append(GTK_BOX(box), m);
    if (jlen(jarr(w, "topConductors")))
        gtk_box_append(GTK_BOX(box), viewAllShelf("Top conductors", "work", "topConductors", "people", jarr(w, "topConductors")));
    if (jlen(jarr(w, "topEnsembles")))
        gtk_box_append(GTK_BOX(box), viewAllShelf("Top ensembles", "work", "topEnsembles", "people", jarr(w, "topEnsembles")));
    return gtk_widget_get_first_child(box) ? box : nullptr;
}

// ============================================================================================
// tag
// ============================================================================================
GtkWidget *tagHeaderExtras(JsonObject *info, const std::string &tagOid)
{
    GtkWidget *box = vbox(8);
    gtk_widget_set_name(box, "tag-extras");
    // up to four sample covers
    JsonArray *imgs = jarr(info, "sampleImages");
    if (jlen(imgs)) {
        GtkWidget *grid = gtk_grid_new();
        gtk_grid_set_row_spacing(GTK_GRID(grid), 2);
        gtk_grid_set_column_spacing(GTK_GRID(grid), 2);
        for (guint i = 0; i < std::min<guint>(4, jlen(imgs)); ++i)
            gtk_grid_attach(GTK_GRID(grid), cover(jstrAt(imgs, i), 63), int(i % 2), int(i / 2), 1, 1);
        gtk_widget_set_halign(grid, GTK_ALIGN_START);
        gtk_widget_set_name(grid, "tag-mosaic");
        gtk_box_append(GTK_BOX(box), grid);
    }
    if (!jstr(info, "countsText").empty())
        gtk_box_append(GTK_BOX(box), label(jstr(info, "countsText"), {"dim-label"}));
    // menu_view_all_tag: the browsers with this tag as the Focus (each shown when its count isn't zero)
    JsonObject *counts = jobj(info, "counts");
    struct Entry {
        const char *text, *count, *page;
    };
    static const Entry kEntries[] = {{"View all artists", "artists", "artists"}, {"View all albums", "albums", "albums"}, {"View all tracks", "tracks", "tracks"},
                                     {"View all composers", "composers", "composers"}, {"View all compositions", "works", "compositions"}};
    std::vector<const Entry *> shown;
    for (const Entry &e : kEntries)
        if (!counts || jint(counts, e.count, 0) > 0)
            shown.push_back(&e);
    if (!shown.empty() && !tagOid.empty()) {
        GtkWidget *mb = gtk_menu_button_new();
        gtk_menu_button_set_label(GTK_MENU_BUTTON(mb), "View all");
        addClasses(mb, {"pill-small"});
        gtk_widget_set_halign(mb, GTK_ALIGN_START);
        gtk_widget_set_name(mb, "tag-viewall");
        GtkWidget *pop = gtk_popover_new();
        GtkWidget *pb = vbox(2);
        setMargins(pb, 4);
        const std::string name = jstr(info, "name");
        for (const Entry *e : shown) {
            GtkWidget *b = gtk_button_new_with_label(e->text);
            addClasses(b, {"flat"});
            const std::string page = e->page;
            gtk_widget_set_name(b, ("tag-viewall-" + page).c_str());
            onClick(b, [pop, page, tagOid, name] {
                gtk_popover_popdown(GTK_POPOVER(pop));
                J focus{{"column", "tags"}, {"id", tagOid}, {"text", name}, {"exclude", false}};
                if (page == "albums")
                    S().setProp("albumsView", J{{"focus", Jv::array({focus})}, {"favorites", false}, {"filter", ""}});
                else
                    S().call("browserView", J{{"page", page == "compositions" ? "works" : page}, {"view", J{{"focus", Jv::array({focus})}}}});
                app().go(page);
            });
            gtk_box_append(GTK_BOX(pb), b);
        }
        gtk_popover_set_child(GTK_POPOVER(pop), pb);
        gtk_menu_button_set_popover(GTK_MENU_BUTTON(mb), pop);
        gtk_box_append(GTK_BOX(box), mb);
    }
    return gtk_widget_get_first_child(box) ? box : nullptr;
}

// ============================================================================================
// playlist
// ============================================================================================
GtkWidget *playlistHeaderExtras(const std::string &oid)
{
    GtkWidget *box = vbox(8);
    gtk_widget_set_name(box, "playlist-extras");
    S().call("playlistExtras", J{{"oid", oid}});
    S().watchMany(box, {"playlistExtras", "smartPlaylistFocus", "playlistInfo"}, [box, oid] {
        clearChildren(box);
        JsonObject *x = S().propObj("playlistExtras");
        if (!x || jstr(x, "oid") != oid)
            return;
        GtkWidget *row = hbox(12);
        // the cover: the custom image, else the mosaic; edit / add / remove when the playlist takes one
        GtkWidget *art = cover(jstr(x, "cover"), 96, CoverShape::Square, "loom-playlist-symbolic");
        gtk_box_append(GTK_BOX(row), art);
        if (jbool(x, "supportsCover") && !jbool(x, "readOnly") && jstr(x, "type") != "Smart") {
            GtkWidget *edit = gtk_menu_button_new();
            gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(edit), "document-edit-symbolic");
            addClasses(edit, {"flat", "circular"});
            gtk_widget_set_valign(edit, GTK_ALIGN_END);
            gtk_widget_set_tooltip_text(edit, "Playlist image");
            gtk_widget_set_name(edit, "playlist-cover-edit");
            GtkWidget *pop = gtk_popover_new();
            GtkWidget *pb = vbox(2);
            setMargins(pb, 4);
            const bool has = jbool(x, "hasCustomCover");
            GtkWidget *pick = gtk_button_new_with_label(has ? "Change image" : "Add image");
            addClasses(pick, {"flat"});
            onClick(pick, [pop, oid] {
                gtk_popover_popdown(GTK_POPOVER(pop));
                if (!app().shot.page.empty())
                    return;   // test runs don't open the file chooser
                GtkFileDialog *fd = gtk_file_dialog_new();
                gtk_file_dialog_set_title(fd, "Playlist image");
                gtk_file_dialog_open(fd, GTK_WINDOW(app().win), nullptr, +[](GObject *src, GAsyncResult *res, gpointer p) {
                    auto *o = static_cast<std::string *>(p);
                    if (GFile *f = gtk_file_dialog_open_finish(GTK_FILE_DIALOG(src), res, nullptr)) {
                        gchar *path = g_file_get_path(f);
                        if (path)
                            app().store.call("playlistCover", J{{"oid", *o}, {"path", std::string(path)}});
                        g_free(path);
                        g_object_unref(f);
                    }
                    delete o;
                }, new std::string(oid));
                g_object_unref(fd);
            });
            gtk_box_append(GTK_BOX(pb), pick);
            if (has) {
                GtkWidget *rm = gtk_button_new_with_label("Remove image");
                addClasses(rm, {"flat"});
                onClick(rm, [pop, oid] {
                    gtk_popover_popdown(GTK_POPOVER(pop));
                    S().call("playlistCover", J{{"oid", oid}, {"remove", true}});
                });
                gtk_box_append(GTK_BOX(pb), rm);
            }
            gtk_popover_set_child(GTK_POPOVER(pop), pb);
            gtk_menu_button_set_popover(GTK_MENU_BUTTON(edit), pop);
            gtk_box_append(GTK_BOX(row), edit);
        }
        GtkWidget *texts = vbox(4);
        gtk_widget_set_valign(texts, GTK_ALIGN_END);
        // the folder link (none at the root)
        if (JsonObject *folder = jobj(x, "folder")) {
            GtkWidget *b = gtk_button_new();
            GtkWidget *c = adw_button_content_new();
            adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(c), "folder-symbolic");
            adw_button_content_set_label(ADW_BUTTON_CONTENT(c), jstr(folder, "name").c_str());
            gtk_button_set_child(GTK_BUTTON(b), c);
            addClasses(b, {"flat"});
            gtk_widget_set_halign(b, GTK_ALIGN_START);
            gtk_widget_set_name(b, "playlist-folder");
            const std::string fid = jstr(folder, "id").empty() ? jstr(folder, "oid") : jstr(folder, "id");
            onClick(b, [fid] { app().go("playlists", {{"folder", fid}}); });
            gtk_box_append(GTK_BOX(texts), b);
        }
        if (!jstr(x, "readOnlyNote").empty()) {
            GtkWidget *n = label(jstr(x, "readOnlyNote"), {"dim-label", "caption"});
            gtk_label_set_wrap(GTK_LABEL(n), TRUE);
            gtk_box_append(GTK_BOX(texts), n);
        }
        if (!jstr(x, "coverError").empty())
            gtk_box_append(GTK_BOX(texts), label(jstr(x, "coverError"), {"error"}));
        gtk_box_append(GTK_BOX(row), texts);
        gtk_box_append(GTK_BOX(box), row);
        // Roon's curated playlists: description, "more info", genre chips
        if (jbool(x, "editorial")) {
            if (!jstr(x, "description").empty()) {
                GtkWidget *d = linkLabel(markdownToPango(jstr(x, "description")));
                gtk_label_set_wrap(GTK_LABEL(d), TRUE);
                gtk_box_append(GTK_BOX(box), d);
            }
            if (!jstr(x, "curatedBy").empty())
                gtk_box_append(GTK_BOX(box), label(jstr(x, "curatedBy"), {"dim-label", "caption"}));
            const std::string link = jstr(x, "externalLink");
            if (!link.empty()) {
                GtkWidget *mi = gtk_button_new_with_label("more info");
                addClasses(mi, {"flat"});
                gtk_widget_set_halign(mi, GTK_ALIGN_START);
                gtk_widget_set_name(mi, "playlist-more-info");
                onClick(mi, [link] { app().openUri(link); });
                gtk_box_append(GTK_BOX(box), mi);
            }
            JsonArray *genres = jarr(x, "genres");
            if (jlen(genres)) {
                GtkWidget *chips = adw_wrap_box_new();
                adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(chips), 6);
                for (guint i = 0; i < jlen(genres); ++i) {
                    const std::string g = jstrAt(genres, i).empty() ? jstr(jat(genres, i), "name") : jstrAt(genres, i);
                    GtkWidget *b = gtk_button_new_with_label(g.c_str());
                    addClasses(b, {"chip-genre"});
                    onClick(b, [g] { app().openGenre(g); });
                    adw_wrap_box_append(ADW_WRAP_BOX(chips), b);
                }
                gtk_box_append(GTK_BOX(box), chips);
            }
        }
        // a smart playlist's Focus (smartPlaylistFocus): its kind and the number of criteria
        JsonObject *info = S().propObj("playlistInfo");
        if (jbool(info, "smart") || jstr(x, "type") == "Smart") {
            JsonObject *sf = S().propObj("smartPlaylistFocus");
            if (jstr(sf, "oid") != oid)
                S().call("smartPlaylistFocus", J{{"oid", oid}});
            else {
                GtkWidget *chips = adw_wrap_box_new();
                adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(chips), 6);
                gtk_widget_set_name(chips, "playlist-smart-focus");
                adw_wrap_box_append(ADW_WRAP_BOX(chips), label(jstr(sf, "kind") == "album" ? "Albums" : "Tracks", {"chip-label", "caption-heading"}));
                JsonObject *crit = jobj(sf, "criteria");
                GList *members = crit ? json_object_get_members(crit) : nullptr;
                for (GList *m = members; m; m = m->next)
                    adw_wrap_box_append(ADW_WRAP_BOX(chips), label(static_cast<const char *>(m->data), {"dim-label", "caption"}));
                g_list_free(members);
                gtk_box_append(GTK_BOX(box), chips);
            }
        }
        // the improver's overlay ("Improve" sits in the page's header)
        if (jbool(x, "supportsImprover")) {
            GtkWidget *b = gtk_button_new_with_label("Review improvements");
            addClasses(b, {"flat"});
            gtk_widget_set_halign(b, GTK_ALIGN_START);
            gtk_widget_set_name(b, "playlist-improver-overlay");
            onClick(b, [oid] { openImproverOverlay(oid); });
            gtk_box_append(GTK_BOX(box), b);
        }
    });
    return box;
}

void openImproverOverlay(const std::string &oid)
{
    S().call("playlistImproverItems", J{{"oid", oid}});
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, "Improve");
    adw_dialog_set_content_width(d, 560);
    adw_dialog_set_content_height(d, 640);
    GtkWidget *tv = adw_toolbar_view_new();
    GtkWidget *hb = adw_header_bar_new();
    GtkWidget *sel = gtk_drop_down_new_from_strings((const char *[]){"Select all", "Select none", nullptr});
    gtk_widget_set_name(sel, "improver-select");
    adw_header_bar_pack_start(ADW_HEADER_BAR(hb), sel);
    GtkWidget *save = gtk_button_new_with_label("Save");
    addClasses(save, {"suggested-action"});
    gtk_widget_set_name(save, "improver-save");
    adw_header_bar_pack_end(ADW_HEADER_BAR(hb), save);
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hb);
    GtkWidget *sw = gtk_scrolled_window_new();
    GtkWidget *list = boxedList();
    setMargins(list, 12);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), list);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), sw);
    adw_dialog_set_child(d, tv);
    auto chosen = std::make_shared<std::set<std::string>>();
    auto first = std::make_shared<bool>(true);
    auto updateSave = [save, chosen] {
        const size_t n = chosen->size();
        gtk_button_set_label(GTK_BUTTON(save), n == 1 ? "Save 1 improvement" : ("Save " + std::to_string(n) + " improvements").c_str());
        gtk_widget_set_sensitive(save, n > 0);
    };
    auto build = std::make_shared<std::function<void()>>();
    *build = [list, chosen, first, updateSave, oid, d] {
        clearChildren(list);
        JsonObject *x = S().propObj("playlistImproverItems");
        if (!x || jstr(x, "oid") != oid || jbool(x, "loading")) {
            gtk_list_box_append(GTK_LIST_BOX(list), spinnerPage());
            return;
        }
        JsonArray *items = jarr(x, "items");
        if (!jlen(items)) {   // nothing left to improve: Roon leaves the overlay
            adw_dialog_close(d);
            return;
        }
        if (*first) {
            *first = false;
            for (guint i = 0; i < jlen(items); ++i)
                chosen->insert(jstr(jat(items, i), "id"));
        }
        for (guint i = 0; i < jlen(items); ++i) {
            JsonObject *it = jat(items, i);
            GtkWidget *row = adw_action_row_new();
            adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
            JsonObject *nw = jobj(it, "new"), *old = jobj(it, "old");
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(nw ? nw : old, "title").c_str());
            adw_action_row_set_subtitle(ADW_ACTION_ROW(row), jstr(it, "label").c_str());
            GtkWidget *check = gtk_check_button_new();
            const std::string id = jstr(it, "id");
            gtk_check_button_set_active(GTK_CHECK_BUTTON(check), chosen->count(id) > 0);
            gtk_widget_set_name(check, ("improver-item-" + id).c_str());
            on(check, "toggled", [check, chosen, id, updateSave] {
                if (gtk_check_button_get_active(GTK_CHECK_BUTTON(check)))
                    chosen->insert(id);
                else
                    chosen->erase(id);
                updateSave();
            });
            adw_action_row_add_prefix(ADW_ACTION_ROW(row), check);
            gtk_list_box_append(GTK_LIST_BOX(list), row);
        }
        updateSave();
    };
    on(sel, "notify::selected", [sel, chosen, build] {
        chosen->clear();
        if (gtk_drop_down_get_selected(GTK_DROP_DOWN(sel)) == 0) {
            JsonArray *items = jarr(S().propObj("playlistImproverItems"), "items");
            for (guint i = 0; i < jlen(items); ++i)
                chosen->insert(jstr(jat(items, i), "id"));
        }
        (*build)();
    });
    onClick(save, [oid, chosen, d] {
        S().call("commitImprovements", J{{"oid", oid}, {"items", Jv::strings(std::vector<std::string>(chosen->begin(), chosen->end()))}});
        adw_dialog_close(d);
    });
    S().watch(list, "playlistImproverItems", [build] { (*build)(); });
    app().present(d);
}

void installPlaylistDuplicateWarning()
{
    static bool installed = false;
    if (installed)
        return;
    installed = true;
    // dialog_playlist_duplicate_warning: when the Core reports duplicates for an add
    S().watch(nullptr, "playlistDuplicates", [] {
        JsonObject *pd = S().propObj("playlistDuplicates");
        if (!pd || jint(pd, "duplicates", 0) <= 0 || jstr(pd, "title").empty())
            return;
        AdwDialog *d = adw_alert_dialog_new(jstr(pd, "title").c_str(), jstr(pd, "text").c_str());
        if (!jstr(pd, "detail").empty()) {
            GtkWidget *l = label(jstr(pd, "detail"), {"dim-label", "caption"}, 0.5f);
            adw_alert_dialog_set_extra_child(ADW_ALERT_DIALOG(d), l);
        }
        // the answer buttons' labels and what they send are not in Roon's bytes nor the IPC contract: OK closes it
        adw_alert_dialog_add_response(ADW_ALERT_DIALOG(d), "ok", "OK");
        g_signal_connect(d, "response", cb(+[](AdwAlertDialog *, const char *, gpointer) { app().store.call("clearPlaylistDuplicates"); }), nullptr);
        app().present(d);
    }, false);
}

} // namespace loom::gtk
