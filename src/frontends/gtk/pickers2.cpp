// Roon's tag picker (popup_tag_picker, "Manage tags"), the remove-tag popup on a tag link (popup_remove_tag) and the
// genre editor with its parent picker (dialog_genre_edit, dialog_edit_parent_genre).
#include "menus.h"
#include "spacing.h"

#include "app.h"
#include "editparts.h"
#include "weblinks.h"
#include "widgets.h"

#include <adwaita.h>

#include <algorithm>
#include <map>
#include <memory>

namespace loom::gtk {

namespace {
Store &S() { return app().store; }

GtkWidget *boxedList()
{
    GtkWidget *l = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(l), GTK_SELECTION_NONE);
    gtk_widget_add_css_class(l, "boxed-list");
    return l;
}
} // namespace

// "Manage tags": filter, a row per tag with Roon's "All" / "Some" mark, changes kept until Save. The caller has sent
// loadTagsFor / loadTags already.
void tagPickerForm()
{
    struct Ctx {
        std::map<std::string, bool> wanted;   // tag oid -> on, for the rows the user changed
        AdwDialog *dlg;
        GtkWidget *list, *filter, *profile = nullptr, *shared = nullptr;
        std::vector<std::string> profiles;   // profile names behind the drop-down (index 0 = every profile)
    };
    auto c = std::make_shared<Ctx>();
    c->dlg = adw_dialog_new();
    adw_dialog_set_title(c->dlg, "Manage tags");
    adw_dialog_set_content_width(c->dlg, 420);
    adw_dialog_set_content_height(c->dlg, 560);
    GtkWidget *tv = adw_toolbar_view_new();
    GtkWidget *hdr = adw_header_bar_new();
    adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(hdr), FALSE);
    adw_header_bar_set_show_start_title_buttons(ADW_HEADER_BAR(hdr), FALSE);
    GtkWidget *cancel = gtk_button_new_with_label("Cancel");
    onClick(cancel, [c] { adw_dialog_close(c->dlg); });
    GtkWidget *save = gtk_button_new_with_label("Save");
    gtk_widget_add_css_class(save, "suggested-action");
    gtk_widget_set_name(save, "tags-save");
    onClick(save, [c] {
        for (const auto &[oid, on] : c->wanted)
            S().call("tagTarget", J{{"tag", oid}, {"on", on}});
        adw_dialog_close(c->dlg);
    });
    adw_header_bar_pack_start(ADW_HEADER_BAR(hdr), cancel);
    adw_header_bar_pack_end(ADW_HEADER_BAR(hdr), save);
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hdr);
    GtkWidget *box = vbox(sp::m);
    setMargins(box, sp::m);
    c->filter = gtk_search_entry_new();
    gtk_search_entry_set_placeholder_text(GTK_SEARCH_ENTRY(c->filter), "Filter");
    gtk_widget_set_name(c->filter, "tags-filter");
    gtk_box_append(GTK_BOX(box), c->filter);
    // a new tag (created at once, then ticked like the others)
    GtkWidget *newRow = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(newRow), "New tag");
    adw_entry_row_set_show_apply_button(ADW_ENTRY_ROW(newRow), TRUE);
    gtk_widget_set_name(newRow, "tags-new");
    on(newRow, "apply", [newRow] {
        const std::string n = gtk_editable_get_text(GTK_EDITABLE(newRow));
        if (!n.empty())
            S().call("createTag", J{{"name", n}, {"forAlbum", true}});
        gtk_editable_set_text(GTK_EDITABLE(newRow), "");
    });
    GtkWidget *nl = boxedList();
    gtk_list_box_append(GTK_LIST_BOX(nl), newRow);
    // ED-128: whose tags (the profile drop-down) and Roon's "Shared Tags" switch; the rows carry profile, profileName, shared, mine
    c->profile = adw_combo_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(c->profile), "Tags of");
    gtk_widget_set_name(c->profile, "tags-profile");
    gtk_list_box_append(GTK_LIST_BOX(nl), c->profile);
    c->shared = adw_switch_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(c->shared), "Shared Tags");
    adw_switch_row_set_active(ADW_SWITCH_ROW(c->shared), TRUE);
    gtk_widget_set_name(c->shared, "tags-shared");
    gtk_list_box_append(GTK_LIST_BOX(nl), c->shared);
    gtk_box_append(GTK_BOX(box), nl);
    c->list = boxedList();
    gtk_widget_set_name(c->list, "tags-list");
    gtk_box_append(GTK_BOX(box), c->list);
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), box);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), sw);
    adw_dialog_set_child(c->dlg, tv);
    auto quiet = std::make_shared<bool>(false);
    auto render = [c, quiet] {
        clearChildren(c->list);
        const std::string q = lower(gtk_editable_get_text(GTK_EDITABLE(c->filter)));
        JsonArray *tags = S().propArr("tags");
        // the profiles that own tags here: the drop-down's entries ("Everyone" first), kept while the choice stays valid
        std::vector<std::string> names{"Everyone"};
        bool anyShared = false, anyOwned = false;
        for (guint i = 0; i < jlen(tags); ++i) {
            JsonObject *tg = jat(tags, i);
            if (jbool(tg, "shared")) {
                anyShared = true;
            } else if (!jstr(tg, "profileName").empty()) {
                anyOwned = true;
                if (std::find(names.begin(), names.end(), jstr(tg, "profileName")) == names.end())
                    names.push_back(jstr(tg, "profileName"));
            }
        }
        if (names != c->profiles) {
            const std::string was = c->profiles.empty() ? std::string() : c->profiles[std::min<size_t>(adw_combo_row_get_selected(ADW_COMBO_ROW(c->profile)), c->profiles.size() - 1)];
            c->profiles = names;
            GtkStringList *sl = gtk_string_list_new(nullptr);
            guint sel = 0;
            for (guint k = 0; k < names.size(); ++k) {
                gtk_string_list_append(sl, names[k].c_str());
                if (names[k] == was)
                    sel = k;
            }
            *quiet = true;
            adw_combo_row_set_model(ADW_COMBO_ROW(c->profile), G_LIST_MODEL(sl));
            adw_combo_row_set_selected(ADW_COMBO_ROW(c->profile), sel);
            *quiet = false;
            g_object_unref(sl);
        }
        gtk_widget_set_visible(c->profile, anyOwned && names.size() > 2);
        gtk_widget_set_visible(c->shared, anyShared);
        const guint psel = adw_combo_row_get_selected(ADW_COMBO_ROW(c->profile));
        const std::string onlyProfile = psel > 0 && psel < c->profiles.size() ? c->profiles[psel] : std::string();
        const bool sharedOn = adw_switch_row_get_active(ADW_SWITCH_ROW(c->shared));
        int shown = 0;
        for (guint i = 0; i < jlen(tags); ++i) {
            JsonObject *tg = jat(tags, i);
            const std::string oid = jstr(tg, "oid"), name = jstr(tg, "name");
            if (!q.empty() && lower(name).find(q) == std::string::npos)
                continue;
            if (jbool(tg, "shared") ? !sharedOn : (!onlyProfile.empty() && jstr(tg, "profileName") != onlyProfile))
                continue;
            ++shown;
            const auto it = c->wanted.find(oid);
            const bool partial = it == c->wanted.end() && jbool(tg, "partial");
            const bool on2 = it != c->wanted.end() ? it->second : jbool(tg, "checked");
            GtkWidget *row = adw_action_row_new();
            adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), name.c_str());
            if (jbool(tg, "shared"))
                adw_action_row_set_subtitle(ADW_ACTION_ROW(row), "Shared");
            else if (!jstr(tg, "profileName").empty() && !jbool(tg, "mine", true))
                adw_action_row_set_subtitle(ADW_ACTION_ROW(row), jstr(tg, "profileName").c_str());
            GtkWidget *ck = gtk_check_button_new();
            gtk_check_button_set_active(GTK_CHECK_BUTTON(ck), on2);
            gtk_check_button_set_inconsistent(GTK_CHECK_BUTTON(ck), partial);
            adw_action_row_add_prefix(ADW_ACTION_ROW(row), ck);
            adw_action_row_set_activatable_widget(ADW_ACTION_ROW(row), ck);
            if (on2 || partial)   // Roon's mark: the tag is on every item, or on some
                adw_action_row_add_suffix(ADW_ACTION_ROW(row), label(partial ? "Some" : "All", {"dim-label", "caption"}));
            gtk_widget_set_sensitive(row, jbool(tg, "editable", true));
            gtk_widget_set_name(ck, ("tags-row-" + oid).c_str());
            on(ck, "toggled", [c, ck, oid] {
                c->wanted[oid] = gtk_check_button_get_active(GTK_CHECK_BUTTON(ck));
                gtk_check_button_set_inconsistent(GTK_CHECK_BUTTON(ck), FALSE);
            });
            gtk_list_box_append(GTK_LIST_BOX(c->list), row);
        }
        if (!shown) {
            GtkWidget *row = adw_action_row_new();
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jlen(tags) ? "No tags match." : "No tags yet.");
            gtk_list_box_append(GTK_LIST_BOX(c->list), row);
        }
    };
    on(c->filter, "search-changed", render);
    on(c->profile, "notify::selected", [render, quiet] { if (!*quiet) render(); });
    on(c->shared, "notify::active", render);
    S().watch(c->list, "tags", render);
    app().present(c->dlg);
}

// popup_remove_tag on a track's tag link: "Remove tag". The link names the tag; loadTagsFor sets the track as the target
// and gives the tag's object, then tagItem {on: false}.
void openRemoveTagMenu(GtkWidget *anchor, double x, double y, const std::string &tagName, const std::string &kind, const std::string &oid, const std::string &tagOid)
{
    GtkWidget *pop = gtk_popover_new();
    gtk_widget_set_parent(pop, anchor);
    GdkRectangle r{int(x), int(y), 1, 1};
    gtk_popover_set_pointing_to(GTK_POPOVER(pop), &r);
    gtk_popover_set_has_arrow(GTK_POPOVER(pop), FALSE);
    GtkWidget *b = gtk_button_new_with_label("Remove tag");
    addClasses(b, {"flat", "menu-entry"});
    gtk_widget_set_name(b, "remove-tag");
    onClick(b, [pop, tagName, kind, oid, tagOid] {
        gtk_popover_popdown(GTK_POPOVER(pop));
        S().call("loadTagsFor", J{{"kind", kind}, {"oid", oid}});
        if (!tagOid.empty()) {   // ED-130: the track row's tags[] carry the tag's oid; loomd's tagItem waits for the tags answer
            S().call("tagItem", J{{"tag", tagOid}, {"on", false}});
            return;
        }
        // the answer names the tag's object: remove it once, then let go
        GtkWidget *owner = gtk_label_new(nullptr);
        g_object_ref_sink(owner);
        auto done = std::make_shared<bool>(false);
        S().watch(owner, "tags", [owner, tagName, done] {
            if (*done)
                return;
            JsonArray *tags = S().propArr("tags");
            for (guint i = 0; i < jlen(tags); ++i)
                if (jstr(jat(tags, i), "name") == tagName && jbool(jat(tags, i), "checked")) {
                    *done = true;
                    S().call("tagItem", J{{"tag", jstr(jat(tags, i), "oid")}, {"on", false}});
                    g_idle_add(+[](gpointer w) -> gboolean {
                        g_object_unref(w);
                        return G_SOURCE_REMOVE;
                    }, owner);
                    return;
                }
        }, false);
    });
    gtk_popover_set_child(GTK_POPOVER(pop), b);
    on(pop, "closed", [pop] { g_idle_add(+[](gpointer p) -> gboolean { gtk_widget_unparent(GTK_WIDGET(p)); return G_SOURCE_REMOVE; }, pop); });
    gtk_popover_popup(GTK_POPOVER(pop));
}

void tagLinksRemoveMenu(GtkWidget *label, JsonArray *tags, const std::string &trackOid)
{
    struct Tag {
        std::string key, name, oid;
    };
    auto keep = std::make_shared<std::vector<Tag>>();
    for (guint i = 0; i < jlen(tags); ++i)
        keep->push_back({jstr(jat(tags, i), "key"), jstr(jat(tags, i), "name"), jstr(jat(tags, i), "oid")});
    onContextMenu(label, [label, keep, trackOid](double x, double y) {
        const char *uri = gtk_label_get_current_uri(GTK_LABEL(label));
        const std::string u = uri ? uri : "", key = u.empty() ? std::string() : u.substr(u.rfind('/') + 1);
        for (const Tag &t : *keep)
            if (t.key == key || (key.empty() && keep->size() == 1)) {
                openRemoveTagMenu(label, x, y, t.name, "track", trackOid, t.oid);
                return;
            }
    });
}

// ============================================================================================
// Genres editor
// ============================================================================================
namespace {

// dialog_edit_parent_genre: Roon's genre tree with its filter; fn(oid, name), oid "" for "Make top-level genre".
void parentGenrePicker(const std::string &self, std::function<void(const std::string &, const std::string &)> fn)
{
    S().call("editPicker", J{{"kind", "genres"}, {"filter", ""}});
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, "Parent genre");
    adw_dialog_set_content_width(d, 420);
    adw_dialog_set_content_height(d, 560);
    GtkWidget *tv = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
    GtkWidget *box = vbox(sp::m);
    setMargins(box, sp::m);
    GtkWidget *filter = gtk_search_entry_new();
    gtk_search_entry_set_placeholder_text(GTK_SEARCH_ENTRY(filter), "Genre");
    gtk_accessible_update_property(GTK_ACCESSIBLE(filter), GTK_ACCESSIBLE_PROPERTY_LABEL, "Filter Roon genres", -1);
    gtk_widget_set_name(filter, "genre-parent-filter");
    on(filter, "search-changed", [filter] { S().call("editPicker", J{{"kind", "genres"}, {"filter", std::string(gtk_editable_get_text(GTK_EDITABLE(filter)))}}); });
    gtk_box_append(GTK_BOX(box), label("Filter Roon genres", {"heading"}));
    gtk_box_append(GTK_BOX(box), filter);
    GtkWidget *top = gtk_button_new_with_label("Make top-level genre");
    gtk_widget_set_halign(top, GTK_ALIGN_START);
    gtk_widget_set_name(top, "genre-parent-top");
    auto cb2 = std::make_shared<std::function<void(const std::string &, const std::string &)>>(std::move(fn));
    onClick(top, [d, cb2] {
        adw_dialog_close(d);
        (*cb2)("", "");
    });
    gtk_box_append(GTK_BOX(box), top);
    GtkWidget *list = boxedList();
    gtk_box_append(GTK_BOX(box), list);
    S().watch(list, "editPicker", [list, d, cb2, self] {
        clearChildren(list);
        JsonObject *p = S().propObj("editPicker");
        if (jstr(p, "kind") != "genres")
            return;
        JsonArray *items = jarr(p, "items");
        // parents by oid, for "itself or one of its subgenres"
        auto parents = std::make_shared<std::map<std::string, std::string>>();
        auto names = std::make_shared<std::map<std::string, std::string>>();
        for (guint i = 0; i < jlen(items); ++i) {
            (*parents)[jstr(jat(items, i), "oid")] = jstr(jat(items, i), "parent");
            (*names)[jstr(jat(items, i), "oid")] = jstr(jat(items, i), "name");
        }
        for (guint i = 0; i < jlen(items); ++i) {
            JsonObject *it = jat(items, i);
            const std::string oid = jstr(it, "oid"), name = jstr(it, "name");
            GtkWidget *row = adw_action_row_new();
            adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), name.c_str());
            gtk_widget_set_margin_start(row, int(jint(it, "level", 0)) * 18);
            gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
            gtk_widget_set_name(row, "genre-parent-row");
            on(row, "activated", [d, cb2, oid, name, self, parents, names] {
                for (std::string at = oid; !at.empty(); at = (*parents)[at])
                    if ((*names)[at] == self) {
                        AdwDialog *e = adw_alert_dialog_new("Error", "A genre's parent can not be set to itself or one of its subgenres.");
                        adw_alert_dialog_add_response(ADW_ALERT_DIALOG(e), "ok", "OK");
                        adw_dialog_present(e, GTK_WIDGET(d));
                        return;
                    }
                adw_dialog_close(d);
                (*cb2)(oid, name);
            });
            gtk_list_box_append(GTK_LIST_BOX(list), row);
        }
    });
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), box);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), sw);
    adw_dialog_set_child(d, tv);
    on(d, "closed", [] { S().call("editPickerClear"); });
    app().present(d);
}

} // namespace

// dialog_genre_edit: "Parent genre" ("Prefer Roon?" / Edit with "Choose genre") and "Description" (shortened, Copy,
// Edit through the text editor), Save when changed.
void openGenreEditorRoon(const std::string &name, const std::string &oid)
{
    S().call("loadGenreEdit", oid.empty() ? J{{"name", name}} : J{{"oid", oid}});
    struct G {
        std::string name;
        bool parentCustom = false, descCustom = false, loaded = false;
        std::string parentOid, parentName, desc;
        bool parentCustom0 = false, descCustom0 = false;
        std::string parentOid0, desc0;
        AdwDialog *dlg;
        GtkWidget *save, *parentRow, *parentPref, *descRow, *descPref, *stack;
    };
    auto g = std::make_shared<G>();
    g->name = name;
    g->dlg = adw_dialog_new();
    adw_dialog_set_title(g->dlg, "Genres editor");
    adw_dialog_set_content_width(g->dlg, 480);
    adw_dialog_set_content_height(g->dlg, 600);
    GtkWidget *tv = adw_toolbar_view_new();
    GtkWidget *hdr = adw_header_bar_new();
    adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(hdr), FALSE);
    adw_header_bar_set_show_start_title_buttons(ADW_HEADER_BAR(hdr), FALSE);
    adw_header_bar_set_title_widget(ADW_HEADER_BAR(hdr), adw_window_title_new("Genres editor", name.c_str()));
    GtkWidget *cancel = gtk_button_new_with_label("Cancel");
    onClick(cancel, [g] { adw_dialog_close(g->dlg); });
    g->save = gtk_button_new_with_label("Save");
    gtk_widget_add_css_class(g->save, "suggested-action");
    gtk_widget_set_sensitive(g->save, FALSE);
    gtk_widget_set_name(g->save, "genre-save");
    adw_header_bar_pack_start(ADW_HEADER_BAR(hdr), cancel);
    adw_header_bar_pack_end(ADW_HEADER_BAR(hdr), g->save);
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hdr);
    GtkWidget *page = adw_preferences_page_new();
    auto refresh = std::make_shared<std::function<void()>>();
    // Parent genre
    GtkWidget *g1 = adw_preferences_group_new();
    adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(g1), "Parent genre");
    g->parentPref = adw_combo_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(g->parentPref), "Parent genre");
    const char *pp[] = {"Prefer Roon?", "Edit", nullptr};
    GtkStringList *sl = gtk_string_list_new(pp);
    adw_combo_row_set_model(ADW_COMBO_ROW(g->parentPref), G_LIST_MODEL(sl));
    g_object_unref(sl);
    gtk_widget_set_name(g->parentPref, "genre-parent-pref");
    g->parentRow = adw_action_row_new();
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(g->parentRow), FALSE);
    GtkWidget *choose = gtk_button_new_with_label("Choose genre");
    addClasses(choose, {"flat"});
    gtk_widget_set_valign(choose, GTK_ALIGN_CENTER);
    gtk_widget_set_name(choose, "genre-choose");
    onClick(choose, [g, refresh] {
        parentGenrePicker(g->name, [g, refresh](const std::string &oid, const std::string &nm) {
            g->parentCustom = true;
            g->parentOid = oid;
            g->parentName = nm;
            (*refresh)();
        });
    });
    adw_action_row_add_suffix(ADW_ACTION_ROW(g->parentRow), choose);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g1), g->parentPref);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g1), g->parentRow);
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g1));
    // Description
    GtkWidget *g2 = adw_preferences_group_new();
    adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(g2), "Description");
    g->descPref = adw_combo_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(g->descPref), "Description");
    sl = gtk_string_list_new(pp);
    adw_combo_row_set_model(ADW_COMBO_ROW(g->descPref), G_LIST_MODEL(sl));
    g_object_unref(sl);
    gtk_widget_set_name(g->descPref, "genre-desc-pref");
    g->descRow = adw_action_row_new();
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(g->descRow), FALSE);
    adw_action_row_set_title_lines(ADW_ACTION_ROW(g->descRow), 4);
    GtkWidget *copy = gtk_button_new_with_label("Copy");
    GtkWidget *edit = gtk_button_new_with_label("Edit");
    for (GtkWidget *b : {copy, edit}) {
        addClasses(b, {"flat"});
        gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
        adw_action_row_add_suffix(ADW_ACTION_ROW(g->descRow), b);
    }
    gtk_widget_set_name(copy, "genre-desc-copy");
    gtk_widget_set_name(edit, "genre-desc-edit");
    onClick(copy, [g] { copyText(g->desc); });
    onClick(edit, [g, refresh] {
        textEditorDialog("Description", g->desc, [g, refresh](const std::string &t) {
            g->descCustom = true;
            g->desc = t;
            (*refresh)();
        });
    });
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g2), g->descPref);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g2), g->descRow);
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g2));
    auto quiet = std::make_shared<bool>(false);
    *refresh = [g, quiet] {
        *quiet = true;
        adw_combo_row_set_selected(ADW_COMBO_ROW(g->parentPref), g->parentCustom ? 1 : 0);
        adw_combo_row_set_selected(ADW_COMBO_ROW(g->descPref), g->descCustom ? 1 : 0);
        *quiet = false;
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(g->parentRow), g->parentName.empty() ? "Top-level genre" : g->parentName.c_str());
        std::string shown = g->desc;
        if (shown.size() > 160)
            shown = shown.substr(0, 160) + " (...)";
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(g->descRow), shown.empty() ? "No value" : shown.c_str());
        const bool changed = g->parentCustom != g->parentCustom0 || g->descCustom != g->descCustom0 || g->parentOid != g->parentOid0 || g->desc != g->desc0;
        gtk_widget_set_sensitive(g->save, g->loaded && changed);
    };
    on(g->parentPref, "notify::selected", [g, quiet, refresh] {
        if (*quiet)
            return;
        g->parentCustom = adw_combo_row_get_selected(ADW_COMBO_ROW(g->parentPref)) == 1;
        JsonObject *ed = S().propObj("genreEdit");
        if (!g->parentCustom)
            g->parentName = jstr(ed, "parentMeta");
        (*refresh)();
    });
    on(g->descPref, "notify::selected", [g, quiet, refresh] {
        if (*quiet)
            return;
        g->descCustom = adw_combo_row_get_selected(ADW_COMBO_ROW(g->descPref)) == 1;
        JsonObject *ed = S().propObj("genreEdit");
        g->desc = g->descCustom ? jstr(ed, "descriptionEdit") : jstr(ed, "descriptionMeta");
        (*refresh)();
    });
    onClick(g->save, [g] {
        S().call("saveGenreEdit", J{{"parentCustom", g->parentCustom}, {"parentOid", g->parentOid}, {"descriptionCustom", g->descCustom}, {"description", g->desc}});
        adw_dialog_close(g->dlg);
    });
    S().watch(page, "genreEdit", [g, refresh] {
        JsonObject *ed = S().propObj("genreEdit");
        if (!ed || jbool(ed, "loading") || !jhas(ed, "parentMeta") || g->loaded)
            return;
        g->loaded = true;
        g->parentCustom = g->parentCustom0 = jbool(ed, "parentCustom");
        g->parentOid = g->parentOid0 = g->parentCustom ? jstr(ed, "parentEditOid") : std::string();
        g->parentName = g->parentCustom ? jstr(ed, "parentEdit") : jstr(ed, "parentMeta");
        g->descCustom = g->descCustom0 = jbool(ed, "descriptionCustom");
        g->desc = g->desc0 = g->descCustom ? jstr(ed, "descriptionEdit") : jstr(ed, "descriptionMeta");
        (*refresh)();
    });
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), page);
    adw_dialog_set_child(g->dlg, tv);
    app().present(g->dlg);
}

} // namespace loom::gtk

namespace loom::gtk {

// dialog_file_tags: "File tags", the file's tag names and values in a scrolling list. tags: [{key, value}].
void fileTagsDialog(const std::string &subtitle, JsonArray *tags)
{
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, "File tags");
    adw_dialog_set_content_width(d, 480);
    adw_dialog_set_content_height(d, 520);
    GtkWidget *tv = adw_toolbar_view_new();
    GtkWidget *hdr = adw_header_bar_new();
    adw_header_bar_set_title_widget(ADW_HEADER_BAR(hdr), adw_window_title_new("File tags", subtitle.c_str()));
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hdr);
    GtkWidget *page = adw_preferences_page_new();
    GtkWidget *g = adw_preferences_group_new();
    for (guint i = 0; i < jlen(tags); ++i) {
        JsonObject *t = jat(tags, i);
        GtkWidget *row = adw_action_row_new();
        gtk_widget_add_css_class(row, "property");
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(t, "key").c_str());
        adw_action_row_set_subtitle(ADW_ACTION_ROW(row), jstr(t, "value").c_str());
        adw_action_row_set_subtitle_selectable(ADW_ACTION_ROW(row), TRUE);
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
    }
    if (!jlen(tags))
        adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(g), "This file has no tags.");
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g));
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), page);
    adw_dialog_set_child(d, tv);
    app().present(d);
}

} // namespace loom::gtk
