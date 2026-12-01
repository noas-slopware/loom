#include "editparts.h"

#include "app.h"
#include "sandbox.h"
#include "widgets.h"

#include <adwaita.h>

#include <algorithm>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

struct Shell {
    AdwDialog *dlg;
    GtkWidget *done;      // the header's end button (nullptr when none)
    GtkWidget *body;      // a vertical box inside a scroller
};

// An AdwDialog with Cancel / <okLabel> in the header bar and a scrolling body.
Shell shell(const std::string &title, const char *okLabel, int width = 420, int height = 560)
{
    Shell s{};
    s.dlg = adw_dialog_new();
    adw_dialog_set_title(s.dlg, title.c_str());
    adw_dialog_set_content_width(s.dlg, width);
    adw_dialog_set_content_height(s.dlg, height);
    GtkWidget *tv = adw_toolbar_view_new();
    GtkWidget *hdr = adw_header_bar_new();
    if (okLabel) {
        adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(hdr), FALSE);
        adw_header_bar_set_show_start_title_buttons(ADW_HEADER_BAR(hdr), FALSE);
        GtkWidget *cancel = gtk_button_new_with_label("Cancel");
        AdwDialog *d = s.dlg;
        onClick(cancel, [d] { adw_dialog_close(d); });
        adw_header_bar_pack_start(ADW_HEADER_BAR(hdr), cancel);
        s.done = gtk_button_new_with_label(okLabel);
        gtk_widget_add_css_class(s.done, "suggested-action");
        adw_header_bar_pack_end(ADW_HEADER_BAR(hdr), s.done);
    }
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hdr);
    s.body = vbox(12);
    setMargins(s.body, 12, 12, 18, 12);
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), s.body);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), sw);
    adw_dialog_set_child(s.dlg, tv);
    return s;
}

GtkWidget *boxed()
{
    GtkWidget *l = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(l), GTK_SELECTION_NONE);
    gtk_widget_add_css_class(l, "boxed-list");
    return l;
}

GtkWidget *row(const std::string &title, const std::string &subtitle = {})
{
    GtkWidget *r = adw_action_row_new();
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(r), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(r), title.c_str());
    if (!subtitle.empty())
        adw_action_row_set_subtitle(ADW_ACTION_ROW(r), esc(subtitle).c_str());
    return r;
}

// popup_create_artist
void createArtist(std::function<void(const J &)> fn)
{
    AdwDialog *d = adw_alert_dialog_new("Create artist", nullptr);
    GtkWidget *box = vbox(6);
    GtkWidget *entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(entry), "Name");
    gtk_entry_set_activates_default(GTK_ENTRY(entry), TRUE);
    gtk_widget_set_name(entry, "create-artist-name");
    GtkWidget *err = label("Invalid artist name", {"error", "caption"});
    gtk_widget_set_visible(err, FALSE);
    gtk_box_append(GTK_BOX(box), entry);
    gtk_box_append(GTK_BOX(box), err);
    adw_alert_dialog_set_extra_child(ADW_ALERT_DIALOG(d), box);
    adw_alert_dialog_add_responses(ADW_ALERT_DIALOG(d), "cancel", "Cancel", "create", "Create", nullptr);
    adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(d), "create", ADW_RESPONSE_SUGGESTED);
    adw_alert_dialog_set_default_response(ADW_ALERT_DIALOG(d), "create");
    adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(d), "cancel");
    on(entry, "changed", [d, entry, err] {
        const std::string t = gtk_editable_get_text(GTK_EDITABLE(entry));
        const bool ok = t.find_first_not_of(" \t") != std::string::npos;
        adw_alert_dialog_set_response_enabled(ADW_ALERT_DIALOG(d), "create", ok);
        gtk_widget_set_visible(err, !t.empty() && !ok);
    });
    adw_alert_dialog_set_response_enabled(ADW_ALERT_DIALOG(d), "create", FALSE);
    struct C {
        std::function<void(const J &)> fn;
        GtkWidget *entry;
    };
    g_signal_connect_data(d, "response", cb(+[](AdwAlertDialog *, const char *resp, gpointer ud) {
        auto *c = static_cast<C *>(ud);
        if (g_strcmp0(resp, "create") != 0)
            return;
        std::string t = gtk_editable_get_text(GTK_EDITABLE(c->entry));
        const size_t a = t.find_first_not_of(" \t"), b = t.find_last_not_of(" \t");
        if (a != std::string::npos)
            c->fn(J{{"name", t.substr(a, b - a + 1)}});
    }), new C{std::move(fn), entry}, +[](gpointer p, GClosure *) { delete static_cast<C *>(p); }, GConnectFlags(0));
    app().present(d);
}

} // namespace

void pickArtist(const std::string &title, std::function<void(const J &)> fn)
{
    S().call("editPicker", J{{"kind", "artists"}, {"filter", ""}});
    Shell s = shell(title.empty() ? "Choose artist" : title, nullptr);
    auto cb2 = std::make_shared<std::function<void(const J &)>>(std::move(fn));
    GtkWidget *search = gtk_search_entry_new();
    gtk_search_entry_set_placeholder_text(GTK_SEARCH_ENTRY(search), "Filter");
    gtk_widget_set_name(search, "artist-picker-filter");
    on(search, "search-changed", [search] { S().call("editPicker", J{{"kind", "artists"}, {"filter", std::string(gtk_editable_get_text(GTK_EDITABLE(search)))}}); });
    gtk_box_append(GTK_BOX(s.body), search);
    GtkWidget *create = gtk_button_new_with_label("Create artist");
    addClasses(create, {"flat"});
    gtk_widget_set_halign(create, GTK_ALIGN_START);
    gtk_widget_set_name(create, "artist-picker-create");
    AdwDialog *dlg = s.dlg;
    onClick(create, [dlg, cb2] {
        adw_dialog_close(dlg);
        createArtist(*cb2);
    });
    gtk_box_append(GTK_BOX(s.body), create);
    GtkWidget *list = boxed();
    gtk_box_append(GTK_BOX(s.body), list);
    auto render = [list, dlg, cb2] {
        clearChildren(list);
        JsonObject *p = S().propObj("editPicker");
        if (jstr(p, "kind") != "artists")
            return;
        const std::string model = jstr(p, "model").empty() ? "library:editPickerArtists" : jstr(p, "model");
        Model *m = S().model(model);
        if (m->count() == 0)
            S().ensureRows(model, 0, 100);
        int shown = 0;
        for (int i = 0; i < std::min(m->count(), 200); ++i) {
            JsonObject *r = m->row(i);
            if (!r) {
                S().ensureRows(model, i, 100);
                break;
            }
            GtkWidget *w = row(jstr(r, "name"), jstr(r, "subtitle"));
            adw_action_row_add_prefix(ADW_ACTION_ROW(w), avatar(jstr(r, "name"), jstr(r, "image"), 32));
            gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(w), TRUE);
            gtk_widget_set_name(w, "artist-picker-row");
            J perf{{"oid", jstr(r, "oid")}, {"id", jstr(r, "key")}, {"name", jstr(r, "name")}, {"image", jstr(r, "image")}};
            on(w, "activated", [dlg, cb2, perf] {
                adw_dialog_close(dlg);
                (*cb2)(perf);
            });
            gtk_list_box_append(GTK_LIST_BOX(list), w);
            ++shown;
        }
        if (!shown)
            gtk_list_box_append(GTK_LIST_BOX(list), row(jbool(p, "loading") ? "Loading" : "No artists found."));
    };
    S().watch(list, "editPicker", render);
    S().watchModel(list, "library:editPickerArtists", [render](const ModelChange &) { render(); });
    on(s.dlg, "closed", [] { S().call("editPickerClear"); });
    app().present(s.dlg);
}

void pickRole(std::function<void(const std::string &)> fn)
{
    S().call("editPicker", J{{"kind", "roles"}, {"filter", ""}});
    Shell s = shell("Choose role", nullptr);
    auto cb2 = std::make_shared<std::function<void(const std::string &)>>(std::move(fn));
    GtkWidget *search = gtk_search_entry_new();
    gtk_search_entry_set_placeholder_text(GTK_SEARCH_ENTRY(search), "Filter");
    gtk_widget_set_name(search, "role-picker-filter");
    on(search, "search-changed", [search] { S().call("editPicker", J{{"kind", "roles"}, {"filter", std::string(gtk_editable_get_text(GTK_EDITABLE(search)))}}); });
    gtk_box_append(GTK_BOX(s.body), search);
    GtkWidget *list = boxed();
    gtk_box_append(GTK_BOX(s.body), list);
    AdwDialog *dlg = s.dlg;
    S().watch(list, "editPicker", [list, dlg, cb2] {
        clearChildren(list);
        JsonObject *p = S().propObj("editPicker");
        if (jstr(p, "kind") != "roles")
            return;
        JsonArray *items = jarr(p, "items");
        for (guint i = 0; i < jlen(items); ++i) {
            const std::string name = jstr(jat(items, i), "name");
            GtkWidget *w = row(name);
            gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(w), TRUE);
            gtk_widget_set_name(w, "role-picker-row");
            on(w, "activated", [dlg, cb2, name] {
                adw_dialog_close(dlg);
                (*cb2)(name);
            });
            gtk_list_box_append(GTK_LIST_BOX(list), w);
        }
        if (!jlen(items))
            gtk_list_box_append(GTK_LIST_BOX(list), row(jbool(p, "loading") ? "Loading" : "No roles found."));
    });
    on(s.dlg, "closed", [] { S().call("editPickerClear"); });
    app().present(s.dlg);
}

void removeObjectsPicker(const std::string &title, const std::vector<std::pair<std::string, std::string>> &rows,
                         std::function<void(const std::vector<int> &)> fn)
{
    Shell s = shell(title, "Done");
    GtkWidget *search = gtk_search_entry_new();
    gtk_search_entry_set_placeholder_text(GTK_SEARCH_ENTRY(search), "Filter");
    gtk_box_append(GTK_BOX(s.body), search);
    GtkWidget *list = boxed();
    gtk_box_append(GTK_BOX(s.body), list);
    auto checks = std::make_shared<std::vector<GtkWidget *>>();
    std::vector<GtkWidget *> rowWidgets;
    for (size_t i = 0; i < rows.size(); ++i) {
        GtkWidget *w = row(rows[i].first, rows[i].second);
        adw_action_row_add_prefix(ADW_ACTION_ROW(w), avatar(rows[i].first, "", 32));
        GtkWidget *ck = gtk_check_button_new();
        adw_action_row_add_suffix(ADW_ACTION_ROW(w), ck);
        adw_action_row_set_activatable_widget(ADW_ACTION_ROW(w), ck);
        gtk_widget_set_name(ck, "remove-picker-check");
        g_object_set_data_full(G_OBJECT(w), "filter-text", g_strdup((rows[i].first + " " + rows[i].second).c_str()), g_free);
        checks->push_back(ck);
        gtk_list_box_append(GTK_LIST_BOX(list), w);
    }
    on(search, "search-changed", [search, list] {
        const std::string q = lower(gtk_editable_get_text(GTK_EDITABLE(search)));
        for (GtkWidget *c = gtk_widget_get_first_child(list); c; c = gtk_widget_get_next_sibling(c))
            if (const char *t = static_cast<const char *>(g_object_get_data(G_OBJECT(c), "filter-text")))
                gtk_widget_set_visible(c, q.empty() || lower(t).find(q) != std::string::npos);
    });
    AdwDialog *dlg = s.dlg;
    gtk_widget_set_name(s.done, "remove-picker-done");
    onClick(s.done, [dlg, checks, fn] {
        std::vector<int> marked;
        for (size_t i = 0; i < checks->size(); ++i)
            if (gtk_check_button_get_active(GTK_CHECK_BUTTON((*checks)[i])))
                marked.push_back(int(i));
        adw_dialog_close(dlg);
        fn(marked);
    });
    app().present(s.dlg);
}

void editCreditsDialog(const std::string &kindLabel, std::shared_ptr<CreditsState> state, std::function<void()> changed)
{
    Shell s = shell("Edit credits", nullptr, 460, 620);
    // Sort by Name / Role
    auto byRole = std::make_shared<bool>(false);
    GtkWidget *sort = adw_toggle_group_new();
    adw_toggle_group_add(ADW_TOGGLE_GROUP(sort), [] {
        AdwToggle *t = adw_toggle_new();
        adw_toggle_set_label(t, "Name");
        adw_toggle_set_name(t, "name");
        return t;
    }());
    adw_toggle_group_add(ADW_TOGGLE_GROUP(sort), [] {
        AdwToggle *t = adw_toggle_new();
        adw_toggle_set_label(t, "Role");
        adw_toggle_set_name(t, "role");
        return t;
    }());
    adw_toggle_group_set_active_name(ADW_TOGGLE_GROUP(sort), "name");
    gtk_widget_set_name(sort, "credits-sort");
    GtkWidget *sortLine = hbox(8);
    gtk_box_append(GTK_BOX(sortLine), label("Sort by", {"dim-label"}));
    gtk_box_append(GTK_BOX(sortLine), sort);
    gtk_box_append(GTK_BOX(s.body), sortLine);
    GtkWidget *content = vbox(12);
    gtk_box_append(GTK_BOX(s.body), content);
    auto render = std::make_shared<std::function<void()>>();
    *render = [content, state, byRole, changed, kindLabel, render] {
        clearChildren(content);
        auto section = [&](const char *title) {
            gtk_box_append(GTK_BOX(content), label(title, {"heading"}));
            GtkWidget *l = boxed();
            gtk_box_append(GTK_BOX(content), l);
            return l;
        };
        std::vector<size_t> order(state->base.size());
        for (size_t i = 0; i < order.size(); ++i)
            order[i] = i;
        std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
            const std::string ka = *byRole ? jstr(state->base[a].obj(), "role") : jstr(jobj(state->base[a].obj(), "performer"), "name");
            const std::string kb = *byRole ? jstr(state->base[b].obj(), "role") : jstr(jobj(state->base[b].obj(), "performer"), "name");
            return ka < kb;
        });
        GtkWidget *l1 = section("Roon and file tag credits");
        if (order.empty())
            gtk_list_box_append(GTK_LIST_BOX(l1), row("No credits for this " + kindLabel));
        for (size_t i : order) {
            JsonObject *c = state->base[i].obj();
            GtkWidget *w = row(jstr(jobj(c, "performer"), "name"), jstr(c, "role"));
            if (state->removed[i])
                gtk_widget_add_css_class(w, "dim-label");
            GtkWidget *b = gtk_button_new_with_label(state->removed[i] ? "Restore" : "Remove");
            addClasses(b, {"flat"});
            gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
            gtk_widget_set_name(b, "credits-toggle");
            onClick(b, [state, i, changed, render] {
                state->removed[i] = !state->removed[i];
                changed();
                (*render)();
            });
            adw_action_row_add_suffix(ADW_ACTION_ROW(w), b);
            gtk_list_box_append(GTK_LIST_BOX(l1), w);
        }
        GtkWidget *l2 = section("Additional credits");
        for (size_t i = 0; i < state->added.size(); ++i) {
            JsonObject *c = state->added[i].obj();
            GtkWidget *w = row(jstr(jobj(c, "performer"), "name"), jstr(c, "role"));
            GtkWidget *b = iconButton("window-close-symbolic", "Remove", {"flat", "circular"});
            gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
            onClick(b, [state, i, changed, render] {
                state->added.erase(state->added.begin() + long(i));
                changed();
                (*render)();
            });
            adw_action_row_add_suffix(ADW_ACTION_ROW(w), b);
            gtk_list_box_append(GTK_LIST_BOX(l2), w);
        }
        GtkWidget *add = adw_button_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(add), "Add credit");
        adw_button_row_set_start_icon_name(ADW_BUTTON_ROW(add), "list-add-symbolic");
        gtk_widget_set_name(add, "credits-add");
        on(add, "activated", [state, changed, render] {
            pickArtist("Choose artist", [state, changed, render](const J &perf) {
                pickRole([state, changed, render, perf](const std::string &role) {
                    J performer = jstr(perf.obj(), "id").empty() ? J{{"name", jstr(perf.obj(), "name")}} : J{{"id", jstr(perf.obj(), "id")}, {"name", jstr(perf.obj(), "name")}};
                    state->added.push_back(J{{"performer", performer}, {"role", role}});
                    changed();
                    (*render)();
                });
            });
        });
        gtk_list_box_append(GTK_LIST_BOX(l2), add);
    };
    on(sort, "notify::active-name", [sort, byRole, render] {
        *byRole = std::string(adw_toggle_group_get_active_name(ADW_TOGGLE_GROUP(sort))) == "role";
        (*render)();
    });
    (*render)();
    app().present(s.dlg);
}

void editImageDialog(std::function<void(const std::string &)> fn)
{
    Shell s = shell("Add an image", nullptr, 400, 360);
    auto cb2 = std::make_shared<std::function<void(const std::string &)>>(std::move(fn));
    AdwDialog *dlg = s.dlg;
    GtkWidget *drop = adw_status_page_new();
    adw_status_page_set_icon_name(ADW_STATUS_PAGE(drop), "image-x-generic-symbolic");
    adw_status_page_set_title(ADW_STATUS_PAGE(drop), "Drag in an image");
    gtk_widget_add_css_class(drop, "compact");
    GtkDropTarget *dt = gtk_drop_target_new(GDK_TYPE_FILE_LIST, GDK_ACTION_COPY);
    struct D {
        AdwDialog *dlg;
        std::shared_ptr<std::function<void(const std::string &)>> fn;
    };
    g_signal_connect_data(dt, "drop", cb(+[](GtkDropTarget *, const GValue *value, double, double, gpointer ud) -> gboolean {
        auto *d = static_cast<D *>(ud);
        GSList *l = static_cast<GSList *>(g_value_get_boxed(value));
        char *p = l ? g_file_get_path(G_FILE(l->data)) : nullptr;
        if (!p) {
            app().toast("Failed to load image from drag/drop");
            return FALSE;
        }
        const std::string path = p;
        g_free(p);
        adw_dialog_close(d->dlg);
        (*d->fn)(path);
        return TRUE;
    }), new D{dlg, cb2}, +[](gpointer p, GClosure *) { delete static_cast<D *>(p); }, GConnectFlags(0));
    gtk_widget_add_controller(drop, GTK_EVENT_CONTROLLER(dt));
    gtk_box_append(GTK_BOX(s.body), drop);
    gtk_box_append(GTK_BOX(s.body), label("or", {"dim-label"}, 0.5f));
    GtkWidget *browse = gtk_button_new_with_label("Browse for image");
    addClasses(browse, {"pill"});
    gtk_widget_set_halign(browse, GTK_ALIGN_CENTER);
    gtk_widget_set_name(browse, "image-browse");
    onClick(browse, [dlg, cb2] {
        if (sandboxBlocks("the image file chooser"))
            return;
        GtkFileDialog *fd = gtk_file_dialog_new();
        gtk_file_dialog_set_title(fd, "Add an image");
        GtkFileFilter *ff = gtk_file_filter_new();
        gtk_file_filter_set_name(ff, "Images");
        for (const char *ext : {"jpg", "jpeg", "png", "gif", "bmp", "webp"})
            gtk_file_filter_add_suffix(ff, ext);
        GListStore *fl = g_list_store_new(GTK_TYPE_FILE_FILTER);
        g_list_store_append(fl, ff);
        gtk_file_dialog_set_filters(fd, G_LIST_MODEL(fl));
        g_object_unref(ff);
        g_object_unref(fl);
        gtk_file_dialog_open(fd, GTK_WINDOW(app().win), nullptr, +[](GObject *src, GAsyncResult *res, gpointer ud) {
            auto *d = static_cast<D *>(ud);
            GError *err = nullptr;
            if (GFile *f = gtk_file_dialog_open_finish(GTK_FILE_DIALOG(src), res, &err)) {
                char *p = g_file_get_path(f);
                if (p) {
                    adw_dialog_close(d->dlg);
                    (*d->fn)(p);
                } else {
                    app().toast("Failed to load image from file browser");
                }
                g_free(p);
                g_object_unref(f);
            } else if (err && !g_error_matches(err, GTK_DIALOG_ERROR, GTK_DIALOG_ERROR_DISMISSED)) {
                app().toast("Failed to load image from file browser");
            }
            g_clear_error(&err);
            delete d;
        }, new D{dlg, cb2});
        g_object_unref(fd);
    });
    gtk_box_append(GTK_BOX(s.body), browse);
    gtk_box_append(GTK_BOX(s.body), label("or", {"dim-label"}, 0.5f));
    // "Paste URL from clipboard": an image on the clipboard is written to a temporary file and sent like a picked one
    GtkWidget *paste = gtk_button_new_with_label("Paste URL from clipboard");
    addClasses(paste, {"pill"});
    gtk_widget_set_halign(paste, GTK_ALIGN_CENTER);
    gtk_widget_set_name(paste, "image-paste");
    onClick(paste, [dlg, cb2] {
        GdkClipboard *clip = gtk_widget_get_clipboard(GTK_WIDGET(app().win));
        gdk_clipboard_read_texture_async(clip, nullptr, +[](GObject *src, GAsyncResult *res, gpointer ud) {
            auto *d = static_cast<D *>(ud);
            GdkTexture *tex = gdk_clipboard_read_texture_finish(GDK_CLIPBOARD(src), res, nullptr);
            if (!tex) {
                app().toast("Failed to load image from clipboard");
            } else {
                gchar *path = g_build_filename(g_get_user_cache_dir(), "loom-clipboard-image.png", nullptr);
                if (gdk_texture_save_to_png(tex, path)) {
                    adw_dialog_close(d->dlg);
                    (*d->fn)(path);
                } else {
                    app().toast("Failed to load image from clipboard");
                }
                g_free(path);
                g_object_unref(tex);
            }
            delete d;
        }, new D{dlg, cb2});
    });
    gtk_box_append(GTK_BOX(s.body), paste);
    app().present(s.dlg);
}

void textEditorDialog(const std::string &title, const std::string &initial, std::function<void(const std::string &)> fn)
{
    Shell s = shell(title, "Save", 520, 460);
    GtkWidget *tv = gtk_text_view_new();
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(tv), GTK_WRAP_WORD_CHAR);
    gtk_text_view_set_top_margin(GTK_TEXT_VIEW(tv), 8);
    gtk_text_view_set_left_margin(GTK_TEXT_VIEW(tv), 8);
    gtk_text_view_set_right_margin(GTK_TEXT_VIEW(tv), 8);
    gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(tv)), initial.c_str(), -1);
    gtk_widget_add_css_class(tv, "card");
    gtk_widget_set_vexpand(tv, TRUE);
    gtk_widget_set_size_request(tv, -1, 300);
    gtk_widget_set_name(tv, "texteditor-text");
    gtk_box_append(GTK_BOX(s.body), tv);
    AdwDialog *dlg = s.dlg;
    gtk_widget_set_name(s.done, "texteditor-save");
    auto text = [tv] {
        GtkTextBuffer *b = gtk_text_view_get_buffer(GTK_TEXT_VIEW(tv));
        GtkTextIter a, e;
        gtk_text_buffer_get_bounds(b, &a, &e);
        gchar *t = gtk_text_buffer_get_text(b, &a, &e, FALSE);
        std::string out = t;
        g_free(t);
        return out;
    };
    onClick(s.done, [dlg, text, initial, fn] {
        const std::string t = text();
        adw_dialog_force_close(dlg);
        if (t != initial)
            fn(t);
    });
    // a changed text asks before it is thrown away (texteditor_confirm_discard)
    on(gtk_text_view_get_buffer(GTK_TEXT_VIEW(tv)), "changed", [dlg] { adw_dialog_set_can_close(dlg, FALSE); });
    struct T {
        std::function<std::string()> text;
        std::string initial;
    };
    g_signal_connect_data(dlg, "close-attempt", cb(+[](AdwDialog *d, gpointer ud) {
        auto *t = static_cast<T *>(ud);
        if (t->text() == t->initial) {
            adw_dialog_force_close(d);
            return;
        }
        AdwDialog *a = adw_alert_dialog_new("Discard changes?", "The text you changed is not saved.");
        adw_alert_dialog_add_responses(ADW_ALERT_DIALOG(a), "keep", "Keep editing", "discard", "Discard", nullptr);
        adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(a), "discard", ADW_RESPONSE_DESTRUCTIVE);
        adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(a), "keep");
        g_signal_connect(a, "response", cb(+[](AdwAlertDialog *, const char *resp, gpointer dd) {
            if (g_strcmp0(resp, "discard") == 0)
                adw_dialog_force_close(ADW_DIALOG(dd));
        }), d);
        adw_dialog_present(a, GTK_WIDGET(d));
    }), new T{text, initial}, +[](gpointer p, GClosure *) { delete static_cast<T *>(p); }, GConnectFlags(0));
    app().present(dlg);
}

void revertEditsDialog(JsonArray *revertRows, std::function<void(const std::vector<std::string> &)> fn)
{
    Shell s = shell("Revert edits", "Revert", 420, 560);
    GtkWidget *list = boxed();
    auto checks = std::make_shared<std::vector<std::pair<std::string, GtkWidget *>>>();
    GtkWidget *all = gtk_check_button_new_with_label("Select all");
    gtk_widget_set_name(all, "revert-all");
    gtk_box_append(GTK_BOX(s.body), all);
    for (guint i = 0; i < jlen(revertRows); ++i) {
        JsonObject *r = jat(revertRows, i);
        GtkWidget *w = row(jstr(r, "label"));
        GtkWidget *ck = gtk_check_button_new();
        adw_action_row_add_prefix(ADW_ACTION_ROW(w), ck);
        adw_action_row_set_activatable_widget(ADW_ACTION_ROW(w), ck);
        gtk_widget_set_name(ck, ("revert-" + jstr(r, "key")).c_str());
        checks->push_back({jstr(r, "key"), ck});
        gtk_list_box_append(GTK_LIST_BOX(list), w);
    }
    gtk_box_append(GTK_BOX(s.body), list);
    on(all, "toggled", [all, checks] {
        for (auto &[k, ck] : *checks)
            gtk_check_button_set_active(GTK_CHECK_BUTTON(ck), gtk_check_button_get_active(GTK_CHECK_BUTTON(all)));
    });
    AdwDialog *dlg = s.dlg;
    gtk_widget_set_name(s.done, "revert-go");
    onClick(s.done, [dlg, checks, fn] {
        std::vector<std::string> keys;
        for (auto &[k, ck] : *checks)
            if (gtk_check_button_get_active(GTK_CHECK_BUTTON(ck)))
                keys.push_back(k);
        if (keys.empty())
            return;
        AdwDialog *c = adw_alert_dialog_new("Revert edits", "Are you sure you want to revert this metadata back to its original state? Be careful -- this can "
                                                            "permanently undo the edits you've made in Roon.");
        adw_alert_dialog_add_responses(ADW_ALERT_DIALOG(c), "no", "No", "yes", "Yes", nullptr);
        adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(c), "yes", ADW_RESPONSE_DESTRUCTIVE);
        adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(c), "no");
        struct R {
            AdwDialog *dlg;
            std::vector<std::string> keys;
            std::function<void(const std::vector<std::string> &)> fn;
        };
        g_signal_connect_data(c, "response", cb(+[](AdwAlertDialog *, const char *resp, gpointer ud) {
            auto *r = static_cast<R *>(ud);
            if (g_strcmp0(resp, "yes") != 0)
                return;
            adw_dialog_close(r->dlg);
            r->fn(r->keys);
        }), new R{dlg, keys, fn}, +[](gpointer p, GClosure *) { delete static_cast<R *>(p); }, GConnectFlags(0));
        adw_dialog_present(c, GTK_WIDGET(dlg));
    });
    app().present(s.dlg);
}

} // namespace loom::gtk
