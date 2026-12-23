// Shared pieces of the detail pages (load states, copy title, mentions, view-all shelves) and Roon's additions to the
// composition, tag and playlist pages (workdetails.broo, tagdetails.broo, playlistdetails.broo).
#include "detail_more.h"
#include "../spacing.h"

#include "../menus.h"
#include "../nowplaying.h"
#include "browse.h"
#include "focus.h"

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

GtkWidget *tagChips(JsonArray *tags, const std::string &kind, const std::string &targetOid, const std::string &prefix)
{
    if (!jlen(tags))
        return nullptr;
    GtkWidget *chips = adw_wrap_box_new();
    adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(chips), sp::s);
    adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(chips), sp::s);
    for (guint i = 0; i < jlen(tags); ++i) {
        JsonObject *t = jat(tags, i);
        GtkWidget *b = gtk_button_new_with_label(jstr(t, "name").c_str());
        addClasses(b, {"chip-tag"});
        const std::string key = jstr(t, "key"), toid = jstr(t, "oid");
        gtk_widget_set_name(b, (prefix + "-tag-" + key).c_str());
        onClick(b, [key, toid] { app().openTag(key.empty() ? toid : key); });
        // a right-click or long press: "Remove tag" (popup_remove_tag); the item becomes the tag target, then the tag goes off
        onContextMenu(b, [b, toid, kind, targetOid](double, double) {
            GtkWidget *pop = gtk_popover_new();
            GtkWidget *rm = gtk_button_new_with_label("Remove tag");
            addClasses(rm, {"flat"});
            onClick(rm, [pop, toid, kind, targetOid] {
                gtk_popover_popdown(GTK_POPOVER(pop));
                S().call("loadTagsFor", J{{"kind", kind}, {"oid", targetOid}});
                S().call("tagItem", J{{"tag", toid}, {"on", false}});
            });
            gtk_popover_set_child(GTK_POPOVER(pop), rm);
            gtk_widget_set_parent(pop, b);
            on(pop, "closed", [pop] { g_idle_add_once(+[](gpointer x) { gtk_widget_unparent(GTK_WIDGET(x)); }, pop); });
            gtk_popover_popup(GTK_POPOVER(pop));
        });
        adw_wrap_box_append(ADW_WRAP_BOX(chips), b);
    }
    return chips;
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
    if (kind == "people") {
        if (auto opener = composerPersonOpener(prop, field); opener && jlen(rows)) {
            CellOptions co{true, 150, false, "artist"};
            co.open = opener;
            return rowsShelf(title, rows, co, open);
        }
        return peopleShelf(title, rows, open);
    }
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
    GtkWidget *box = vbox(sp::l);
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
    if (GtkWidget *chips = tagChips(jarr(w, "tags"), "work", jstr(w, "oid"), "work"))
        gtk_box_append(GTK_BOX(box), chips);
    // the parts (section, title, role, first line), limited until expanded
    JsonArray *parts = jarr(w, "parts");
    if (jlen(parts)) {
        GtkWidget *ex = gtk_expander_new(("Parts · " + std::to_string(jlen(parts))).c_str());
        gtk_widget_set_name(ex, "work-parts");
        GtkWidget *pl = vbox(sp::xs);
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
    GtkWidget *box = vbox(sp::s);
    gtk_widget_set_name(box, "tag-extras");
    // up to four sample covers
    JsonArray *imgs = jarr(info, "sampleImages");
    if (jlen(imgs)) {
        GtkWidget *grid = gtk_grid_new();
        gtk_grid_set_row_spacing(GTK_GRID(grid), sp::xs);
        gtk_grid_set_column_spacing(GTK_GRID(grid), sp::xs);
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
        GtkWidget *pb = vbox(sp::xs);
        setMargins(pb, sp::xs);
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
    GtkWidget *box = vbox(sp::s);
    gtk_widget_set_name(box, "playlist-extras");
    S().call("playlistExtras", J{{"oid", oid}});
    S().watchMany(box, {"playlistExtras", "smartPlaylistFocus", "playlistInfo"}, [box, oid] {
        clearChildren(box);
        gtk_widget_set_visible(box, FALSE);
        JsonObject *x = S().propObj("playlistExtras");
        if (!x || jstr(x, "oid") != oid)
            return;
        GtkWidget *row = hbox(sp::toolbar);
        // The playlist image (the custom image, else the mosaic) is the page's own cover above: here only its add / change / remove
        // menu when the playlist takes one (a second, smaller copy of the cover sat under the first).
        if (jbool(x, "supportsCover") && !jbool(x, "readOnly") && jstr(x, "type") != "Smart") {
            GtkWidget *edit = gtk_menu_button_new();
            GtkWidget *ec = adw_button_content_new();
            adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(ec), "document-edit-symbolic");
            adw_button_content_set_label(ADW_BUTTON_CONTENT(ec), "Playlist image");
            gtk_menu_button_set_child(GTK_MENU_BUTTON(edit), ec);
            addClasses(edit, {"flat"});
            gtk_widget_set_valign(edit, GTK_ALIGN_CENTER);
            gtk_widget_set_name(edit, "playlist-cover-edit");
            GtkWidget *pop = gtk_popover_new();
            GtkWidget *pb = vbox(sp::xs);
            setMargins(pb, sp::xs);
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
        GtkWidget *texts = vbox(sp::xs);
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
        gtk_widget_set_valign(texts, GTK_ALIGN_CENTER);
        if (gtk_widget_get_first_child(texts))
            gtk_box_append(GTK_BOX(row), texts);
        else
            g_object_ref_sink(texts), g_object_unref(texts);
        if (gtk_widget_get_first_child(row))
            gtk_box_append(GTK_BOX(box), row);
        else
            g_object_ref_sink(row), g_object_unref(row);
        // Roon's curated playlists: description, "more info", genre chips
        if (jbool(x, "editorial")) {
            if (!jstr(x, "description").empty()) {
                GtkWidget *d = linkLabel(markdownToPango(jstr(x, "description")), {"prose"});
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
                adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(chips), sp::s);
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
                adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(chips), sp::s);
                gtk_widget_set_name(chips, "playlist-smart-focus");
                adw_wrap_box_append(ADW_WRAP_BOX(chips), label(jstr(sf, "kind") == "album" ? "ALBUM FOCUS" : "TRACK FOCUS", {"chip-label", "caption-heading"}));
                // DT-112: chips from the criteria as the browser view (view.focus [{text, exclude}], "Favorites"), else the raw members
                JsonObject *view = jobj(sf, "view");
                JsonArray *vf = jarr(view, "focus");
                if (jlen(vf) > 0 || view) {
                    if (jbool(view, "favorites"))
                        adw_wrap_box_append(ADW_WRAP_BOX(chips), label("Favorites", {"chip-label", "caption"}));
                    for (guint i = 0; i < jlen(vf); ++i) {
                        JsonObject *f = jat(vf, i);
                        const std::string t = jstr(f, "text").empty() ? jstr(f, "id") : jstr(f, "text");
                        adw_wrap_box_append(ADW_WRAP_BOX(chips), label((jbool(f, "exclude") ? "Not " : "") + t, {"chip-label", "caption"}));
                    }
                } else {
                    JsonObject *crit = jobj(sf, "criteria");
                    GList *members = crit ? json_object_get_members(crit) : nullptr;
                    for (GList *m = members; m; m = m->next)
                        adw_wrap_box_append(ADW_WRAP_BOX(chips), label(static_cast<const char *>(m->data), {"dim-label", "caption"}));
                    g_list_free(members);
                }
                // Roon's "Edit Focus": loomd loads the criteria into the Albums / Tracks browser (smartPlaylistEdit {oid}), which opens
                GtkWidget *edit = gtk_button_new_with_label("Edit Focus");
                addClasses(edit, {"flat", "pill-small"});
                gtk_widget_set_name(edit, "playlist-edit-focus");
                const std::string target = jstr(sf, "page") == "tracks" || jstr(sf, "kind") != "album" ? "tracks" : "albums";
                const std::string pname = jstr(sf, "name");
                onClick(edit, [oid, target, pname] {
                    focus::smartPlaylistEditStart(oid, pname);
                    app().store.call("smartPlaylistEdit", J{{"oid", oid}});
                    app().go(target);
                });
                adw_wrap_box_append(ADW_WRAP_BOX(chips), edit);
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
        gtk_widget_set_visible(box, gtk_widget_get_first_child(box) != nullptr);   // nothing to show: no gap of the hero for it
    });
    return box;
}

void openImproverOverlay(const std::string &oid, const std::string &onlyLabel)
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
    setMargins(list, sp::m);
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
    *build = [list, chosen, first, updateSave, oid, d, onlyLabel] {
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
                if (onlyLabel.empty() || jstr(jat(items, i), "label") == onlyLabel)
                    chosen->insert(jstr(jat(items, i), "id"));
        }
        for (guint i = 0; i < jlen(items); ++i) {
            JsonObject *it = jat(items, i);
            if (!onlyLabel.empty() && jstr(it, "label") != onlyLabel)
                continue;   // the row of the Improve popup that opened this overlay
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
    on(sel, "notify::selected", [sel, chosen, build, onlyLabel] {
        chosen->clear();
        if (gtk_drop_down_get_selected(GTK_DROP_DOWN(sel)) == 0) {
            JsonArray *items = jarr(S().propObj("playlistImproverItems"), "items");
            for (guint i = 0; i < jlen(items); ++i)
                if (onlyLabel.empty() || jstr(jat(items, i), "label") == onlyLabel)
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

namespace {
// What the caller of checkPlaylistDuplicateAdd waits for (one check at a time, like Roon's dialog).
struct DupWait {
    std::string playlist, newName;
    bool isNew = false, pending = false;
    std::function<void()> addAll, addNonDuplicates, cancel;
};
DupWait &dupWait()
{
    static DupWait w;
    return w;
}
} // namespace

void checkPlaylistDuplicateAdd(const std::string &playlist, const std::string &kind, const std::vector<std::string> &oids, bool isNewPlaylist,
                               const std::string &newPlaylistName, std::function<void()> addAll, std::function<void()> addNonDuplicates,
                               std::function<void()> cancel)
{
    installPlaylistDuplicateWarning();
    DupWait &w = dupWait();
    w = DupWait{playlist, newPlaylistName, isNewPlaylist, true, std::move(addAll), std::move(addNonDuplicates), std::move(cancel)};
    std::vector<Jv> ids;
    for (const std::string &o : oids)
        ids.push_back(Jv(o));
    // New playlist: Roon asks with no target playlist and the Core checks the selection against itself.
    if (isNewPlaylist)
        S().call("checkPlaylistDuplicates", J{{"newPlaylist", true}, {"name", newPlaylistName}, {"kind", kind}, {"oids", Jv::array(ids)}});
    else
        S().call("checkPlaylistDuplicates", J{{"playlist", playlist}, {"kind", kind}, {"oids", Jv::array(ids)}});
    // loomd answers every check (status NotChecked when the Core has nothing to check), each answer with a new `seq`.
}

void showPlaylistDuplicateWarning(JsonObject *pd, bool isNewPlaylist, const std::string &newPlaylistName, std::function<void()> addAll,
                                  std::function<void()> addNonDuplicates, std::function<void()> cancel)
{
    // dialog_playlist_duplicate_warning (matter.broo; conditions from addmenu.broo)
    const int dups = int(jint(pd, "duplicates", 0)), total = int(jint(pd, "total", 0));
    const std::string source = jstr(pd, "source"), name = jstr(pd, "name");
    const bool all = dups == total;
    const bool singular = dups == 1 && all;
    const bool fromSelection = source == "Selection" || source == "Both";
    std::string text;
    if (isNewPlaylist)
        text = "Your selection includes tracks that would create duplicates in your \"" + newPlaylistName + "\" playlist.";
    else if (fromSelection)
        text = "Your selection includes tracks that would create duplicates in your \"" + name + "\" playlist.";
    else if (singular)
        text = "This track is already in your \"" + name + "\" playlist.";
    else if (all)
        text = "These tracks are already in your \"" + name + "\" playlist.";
    else
        text = "Some of these tracks are already in your \"" + name + "\" playlist.";
    AdwDialog *d = adw_alert_dialog_new(singular ? "Duplicate track found" : "Duplicate tracks found", text.c_str());
    gtk_widget_set_name(GTK_WIDGET(d), "playlist-duplicates");
    // the button sets; every button is Roon's plain normal_button
    if (isNewPlaylist || fromSelection) {
        adw_alert_dialog_add_response(ADW_ALERT_DIALOG(d), "add_all", "Add anyway");
        adw_alert_dialog_add_response(ADW_ALERT_DIALOG(d), "add_non_duplicates", "Skip duplicates");
    } else if (singular || all) {
        adw_alert_dialog_add_response(ADW_ALERT_DIALOG(d), "cancel", "Don't add");
        adw_alert_dialog_add_response(ADW_ALERT_DIALOG(d), "add_all", "Add anyway");
    } else {
        adw_alert_dialog_add_response(ADW_ALERT_DIALOG(d), "add_all", "Add all tracks");
        adw_alert_dialog_add_response(ADW_ALERT_DIALOG(d), "add_non_duplicates", "Add only new tracks");
        // the small line under "Add all tracks"
        GtkWidget *l = label("including " + std::to_string(dups) + (dups == 1 ? " duplicate" : " duplicates"), {"dim-label", "caption"}, 0.5f);
        adw_alert_dialog_set_extra_child(ADW_ALERT_DIALOG(d), l);
    }
    adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(d), "close");
    struct Cbs {
        std::function<void()> addAll, addNonDuplicates, cancel;
    };
    auto *cbs = new Cbs{std::move(addAll), std::move(addNonDuplicates), std::move(cancel)};
    g_object_set_data_full(G_OBJECT(d), "cbs", cbs, +[](gpointer p) { delete static_cast<Cbs *>(p); });
    g_signal_connect(d, "response", cb(+[](AdwAlertDialog *d, const char *r, gpointer) {
        auto *c = static_cast<Cbs *>(g_object_get_data(G_OBJECT(d), "cbs"));
        app().store.call("clearPlaylistDuplicates");
        const std::string id = r;
        if (id == "add_all" && c->addAll)
            c->addAll();
        else if (id == "add_non_duplicates" && c->addNonDuplicates)
            c->addNonDuplicates();
        else if (c->cancel)
            c->cancel();
    }), nullptr);
    app().present(d);
}

void installPlaylistDuplicateWarning()
{
    static bool installed = false;
    if (installed)
        return;
    installed = true;
    // the answer to checkPlaylistDuplicateAdd: no duplicates adds straight away, else Roon's warning
    S().watch(nullptr, "playlistDuplicates", [] {
        JsonObject *pd = S().propObj("playlistDuplicates");
        DupWait &w = dupWait();
        if (!pd || !w.pending || jstr(pd, "playlist") != w.playlist || (w.isNew && jstr(pd, "name") != w.newName))
            return;
        w.pending = false;
        if (jint(pd, "duplicates", 0) <= 0) {
            app().store.call("clearPlaylistDuplicates");
            if (w.addAll)
                w.addAll();
            return;
        }
        showPlaylistDuplicateWarning(pd, w.isNew, w.newName, w.addAll, w.addNonDuplicates, w.cancel);
    }, false);
}

namespace {
// screenshots of the three duplicate warning cases (fixed counts, nothing is sent)
const bool kDupHooks = [] {
    auto show = [](int dups, int total, const char *source, bool isNew) {
        J pd{{"playlist", "29730"}, {"name", "Late Night"}, {"duplicates", dups}, {"total", total}, {"source", source}};
        showPlaylistDuplicateWarning(pd.obj(), isNew, "Road Trip", {}, {});
        return (GtkWidget *)nullptr;
    };
    pageShotHooks()["dupsome"] = [show] { return show(3, 12, "Playlist", false); };
    pageShotHooks()["dupone"] = [show] { return show(1, 1, "Playlist", false); };
    pageShotHooks()["dupnew"] = [show] { return show(2, 5, "Selection", true); };
    // the Add to playlist picker for one track: steps "text:picker-new-name=<name>;click:picker-new-create" run the New playlist check
    pageShotHooks()["pickernew"] = [] {
        openPlaylistPicker("track", "7001", J(), true, nullptr);
        return (GtkWidget *)nullptr;
    };
    return true;
}();
} // namespace

} // namespace loom::gtk
