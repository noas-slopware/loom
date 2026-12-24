// Settings building blocks and subpages: rows bound to props, reorderable lists (Languages,
// Editorial sources), Customize album display with its live preview, Authorizations, and the
// profile / RAATflector dialogs.
#include "settings.h"
#include "../spacing.h"
#include "../sandbox.h"
#include "../weblinks.h"

#include <algorithm>
#include <cstdio>
#include <memory>

namespace loom::gtk {
namespace sui {

namespace {
AdwDialog *g_dialog = nullptr;
} // namespace

Store &st() { return app().store; }
AdwDialog *dialog() { return g_dialog; }
void setDialog(AdwDialog *d) { g_dialog = d; }
GtkWidget *parentWidget() { return g_dialog ? GTK_WIDGET(g_dialog) : GTK_WIDGET(app().win); }
void presentOver(AdwDialog *d) { adw_dialog_present(d, parentWidget()); }

// ============================================================================================
// rows
// ============================================================================================
GtkWidget *group(GtkWidget *page, const char *title, const char *description)
{
    GtkWidget *g = adw_preferences_group_new();
    if (title)
        adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(g), title);
    if (description)
        adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(g), description);
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g));
    return g;
}

GtkWidget *actionRow(const std::string &title, const std::string &subtitle)
{
    GtkWidget *row = adw_action_row_new();
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), title.c_str());
    if (!subtitle.empty())
        adw_action_row_set_subtitle(ADW_ACTION_ROW(row), subtitle.c_str());
    return row;
}

void setSubtitle(GtkWidget *row, const std::string &subtitle) { adw_action_row_set_subtitle(ADW_ACTION_ROW(row), subtitle.c_str()); }

GtkWidget *rowButton(const char *text, std::function<void()> fn, std::initializer_list<const char *> classes)
{
    GtkWidget *b = gtk_button_new_with_label(text);
    gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
    addClasses(b, classes);
    onClick(b, std::move(fn));
    return b;
}

GtkWidget *navRow(const std::string &title, const std::string &subtitle, std::function<void()> open)
{
    GtkWidget *row = actionRow(title, subtitle);
    gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
    adw_action_row_add_suffix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name("go-next-symbolic"));
    on(row, "activated", std::move(open));
    return row;
}

GtkWidget *checkMark()
{
    GtkWidget *i = gtk_image_new_from_icon_name("object-select-symbolic");
    gtk_widget_add_css_class(i, "accent");
    return i;
}

GtkWidget *switchRow(GtkWidget *g, const char *title, const char *subtitle, std::function<bool()> get, std::function<void(bool)> set,
                     std::initializer_list<const char *> props)
{
    GtkWidget *row = adw_switch_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), title);
    if (subtitle)
        adw_action_row_set_subtitle(ADW_ACTION_ROW(row), subtitle);
    auto updating = std::make_shared<bool>(false);
    st().watchMany(row, props, [row, get, updating] {
        *updating = true;
        adw_switch_row_set_active(ADW_SWITCH_ROW(row), get());
        *updating = false;
    });
    on(row, "notify::active", [row, set, updating] {
        if (!*updating)
            set(adw_switch_row_get_active(ADW_SWITCH_ROW(row)));
    });
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
    return row;
}

GtkWidget *propSwitch(GtkWidget *g, const char *title, const char *key, bool def, const char *subtitle)
{
    const std::string k = key;
    return switchRow(g, title, subtitle, [k, def] { return st().propBool(k, def); }, [k](bool on) { st().setSetting(k, Jv(on)); }, {key});
}

GtkWidget *prefSwitch(GtkWidget *g, const char *title, const char *pref, bool def, const char *subtitle)
{
    const std::string k = pref;
    GtkWidget *row = switchRow(g, title, subtitle, [k, def] { return st().pref(k.c_str(), def); }, [k](bool on) { st().setSetting("prefs." + k, Jv(on)); }, {"prefs"});
    gtk_widget_set_name(row, ("pref-" + k).c_str());
    return row;
}

GtkWidget *comboRow(GtkWidget *g, const char *title, const char *subtitle, const std::vector<Choice> &choices, std::function<std::string()> get,
                    std::function<void(const std::string &)> set, std::initializer_list<const char *> props)
{
    GtkWidget *row = adw_combo_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), title);
    if (subtitle)
        adw_action_row_set_subtitle(ADW_ACTION_ROW(row), subtitle);
    GtkStringList *labels = gtk_string_list_new(nullptr);
    for (const Choice &c : choices)
        gtk_string_list_append(labels, c.label.c_str());
    adw_combo_row_set_model(ADW_COMBO_ROW(row), G_LIST_MODEL(labels));
    g_object_unref(labels);
    auto updating = std::make_shared<bool>(false);
    st().watchMany(row, props, [row, choices, get, updating] {
        const std::string v = get();
        guint sel = GTK_INVALID_LIST_POSITION;
        for (guint i = 0; i < choices.size(); ++i)
            if (choices[i].value == v)
                sel = i;
        *updating = true;
        adw_combo_row_set_selected(ADW_COMBO_ROW(row), sel == GTK_INVALID_LIST_POSITION ? 0 : sel);
        *updating = false;
    });
    on(row, "notify::selected", [row, choices, set, updating] {
        const guint i = adw_combo_row_get_selected(ADW_COMBO_ROW(row));
        if (!*updating && i < choices.size())
            set(choices[i].value);
    });
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
    return row;
}

void dynamicRows(GtkWidget *g, std::initializer_list<const char *> props, std::function<void(std::vector<GtkWidget *> &)> build)
{
    auto *rows = new std::vector<GtkWidget *>;
    g_object_set_data_full(G_OBJECT(g), "dyn", rows, +[](gpointer d) { delete static_cast<std::vector<GtkWidget *> *>(d); });
    st().watchMany(g, props, [g, rows, build] {
        for (GtkWidget *r : *rows)
            adw_preferences_group_remove(ADW_PREFERENCES_GROUP(g), r);
        rows->clear();
        build(*rows);
        for (GtkWidget *r : *rows)
            adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), r);
    });
}

// ============================================================================================
// ordering
// ============================================================================================
GtkWidget *dragHandle()
{
    GtkWidget *h = gtk_image_new_from_icon_name("list-drag-handle-symbolic");
    gtk_widget_add_css_class(h, "dim-label");
    gtk_widget_set_tooltip_text(h, "Drag to reorder");
    gtk_widget_set_cursor_from_name(h, "grab");
    return h;
}

namespace {
struct DropCtx {
    int index;
    std::function<void(int, int)> move;
};
} // namespace

void makeReorderable(GtkWidget *row, GtkWidget *handle, int index, std::function<void(int, int)> move)
{
    GtkDragSource *src = gtk_drag_source_new();
    gtk_drag_source_set_actions(src, GDK_ACTION_MOVE);
    g_signal_connect(src, "prepare", cb(+[](GtkDragSource *, double, double, gpointer ud) -> GdkContentProvider * {
        return gdk_content_provider_new_typed(G_TYPE_INT, GPOINTER_TO_INT(ud));
    }), GINT_TO_POINTER(index));
    g_signal_connect(src, "drag-begin", cb(+[](GtkDragSource *s, GdkDrag *, gpointer r) {
        GdkPaintable *p = gtk_widget_paintable_new(GTK_WIDGET(r));
        gtk_drag_source_set_icon(s, p, 24, 24);
        g_object_unref(p);
    }), row);
    gtk_widget_add_controller(handle, GTK_EVENT_CONTROLLER(src));

    GtkDropTarget *dt = gtk_drop_target_new(G_TYPE_INT, GDK_ACTION_MOVE);
    g_signal_connect_data(dt, "drop", cb(+[](GtkDropTarget *, const GValue *v, double, double, gpointer ud) -> gboolean {
        auto *c = static_cast<DropCtx *>(ud);
        const int from = g_value_get_int(v);
        if (from != c->index)
            c->move(from, c->index);
        return TRUE;
    }), new DropCtx{index, std::move(move)}, +[](gpointer p, GClosure *) { delete static_cast<DropCtx *>(p); }, GConnectFlags(0));
    gtk_widget_add_controller(row, GTK_EVENT_CONTROLLER(dt));
}

namespace {
struct Restore {
    GtkAdjustment *adj;
    double value;
};
} // namespace

void keepScroll(GtkWidget *inside, const std::function<void()> &rebuild)
{
    GtkWidget *sw = inside ? gtk_widget_get_ancestor(inside, GTK_TYPE_SCROLLED_WINDOW) : nullptr;
    GtkAdjustment *adj = sw ? gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(sw)) : nullptr;
    const double v = adj ? gtk_adjustment_get_value(adj) : 0;
    rebuild();
    if (!adj)
        return;
    gtk_adjustment_set_value(adj, v);
    // The new rows are measured in the next frame: put the scroller back after that too.
    g_idle_add_full(G_PRIORITY_DEFAULT_IDLE, +[](gpointer d) -> gboolean {
        auto *r = static_cast<Restore *>(d);
        gtk_adjustment_set_value(r->adj, r->value);
        return G_SOURCE_REMOVE;
    }, new Restore{GTK_ADJUSTMENT(g_object_ref(adj)), v}, +[](gpointer d) {
        auto *r = static_cast<Restore *>(d);
        g_object_unref(r->adj);
        delete r;
    });
}

// ============================================================================================
// dialogs
// ============================================================================================
namespace {
struct PromptCtx {
    PromptOptions o;
    GtkWidget *entry;
};
} // namespace

void prompt(const PromptOptions &o)
{
    AdwDialog *d = adw_alert_dialog_new(o.heading.c_str(), o.body.empty() ? nullptr : o.body.c_str());
    GtkWidget *entry = gtk_entry_new();
    gtk_editable_set_text(GTK_EDITABLE(entry), o.initial.c_str());
    gtk_entry_set_activates_default(GTK_ENTRY(entry), TRUE);
    if (!o.placeholder.empty())
        gtk_entry_set_placeholder_text(GTK_ENTRY(entry), o.placeholder.c_str());
    adw_alert_dialog_set_extra_child(ADW_ALERT_DIALOG(d), entry);
    adw_alert_dialog_add_response(ADW_ALERT_DIALOG(d), "cancel", "Cancel");
    if (!o.extraLabel.empty())
        adw_alert_dialog_add_response(ADW_ALERT_DIALOG(d), "extra", o.extraLabel.c_str());
    adw_alert_dialog_add_response(ADW_ALERT_DIALOG(d), "confirm", o.confirm.c_str());
    adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(d), "confirm", ADW_RESPONSE_SUGGESTED);
    adw_alert_dialog_set_default_response(ADW_ALERT_DIALOG(d), "confirm");
    adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(d), "cancel");
    const bool allowEmpty = o.allowEmpty;
    auto refresh = [d, entry, allowEmpty] {
        const std::string t = gtk_editable_get_text(GTK_EDITABLE(entry));
        const bool blank = t.find_first_not_of(" \t") == std::string::npos;
        adw_alert_dialog_set_response_enabled(ADW_ALERT_DIALOG(d), "confirm", allowEmpty || !blank);
    };
    refresh();
    on(entry, "changed", refresh);
    auto *ctx = new PromptCtx{o, entry};
    g_signal_connect_data(d, "response", cb(+[](AdwAlertDialog *, const char *resp, gpointer ud) {
        auto *c = static_cast<PromptCtx *>(ud);
        if (g_strcmp0(resp, "confirm") == 0 && c->o.onConfirm) {
            std::string t = gtk_editable_get_text(GTK_EDITABLE(c->entry));
            const size_t a = t.find_first_not_of(" \t"), b = t.find_last_not_of(" \t");
            c->o.onConfirm(a == std::string::npos ? std::string() : t.substr(a, b - a + 1));
        } else if (g_strcmp0(resp, "extra") == 0 && c->o.onExtra) {
            c->o.onExtra();
        }
    }), ctx, +[](gpointer p, GClosure *) { delete static_cast<PromptCtx *>(p); }, GConnectFlags(0));
    presentOver(d);
    gtk_widget_grab_focus(entry);
}

void confirm(const std::string &heading, const std::string &body, const std::string &label, bool destructive, std::function<void()> fn)
{
    AdwDialog *d = adw_alert_dialog_new(heading.c_str(), body.empty() ? nullptr : body.c_str());
    adw_alert_dialog_add_responses(ADW_ALERT_DIALOG(d), "cancel", "Cancel", "ok", label.c_str(), nullptr);
    adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(d), "ok", destructive ? ADW_RESPONSE_DESTRUCTIVE : ADW_RESPONSE_SUGGESTED);
    adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(d), "cancel");
    g_signal_connect_data(d, "response", cb(+[](AdwAlertDialog *, const char *resp, gpointer ud) {
        if (g_strcmp0(resp, "ok") == 0)
            (*static_cast<std::function<void()> *>(ud))();
    }), new std::function<void()>(std::move(fn)), +[](gpointer p, GClosure *) { delete static_cast<std::function<void()> *>(p); }, GConnectFlags(0));
    presentOver(d);
}

namespace {
// A dialog with Cancel and a suggested action in its header bar and a preferences page below.
struct Form {
    AdwDialog *dlg;
    GtkWidget *page;
    GtkWidget *ok;
};

Form formDialog(const char *title, const char *okLabel, int height)
{
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, title);
    adw_dialog_set_content_width(d, 440);
    // The form's own height: an AdwPreferencesPage scrolls inside and asks for no height of its own, so a dialog that followed its content
    // (pass 4 tried content height -1) cut the form off under its first rows (the birthdate picker, the RAATflector address).
    adw_dialog_set_content_height(d, height);
    GtkWidget *tv = adw_toolbar_view_new();
    GtkWidget *hdr = adw_header_bar_new();
    adw_header_bar_set_show_start_title_buttons(ADW_HEADER_BAR(hdr), FALSE);
    adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(hdr), FALSE);
    GtkWidget *cancel = gtk_button_new_with_label("Cancel");
    onClick(cancel, [d] { adw_dialog_close(d); });
    GtkWidget *ok = gtk_button_new_with_label(okLabel);
    gtk_widget_add_css_class(ok, "suggested-action");
    adw_header_bar_pack_start(ADW_HEADER_BAR(hdr), cancel);
    adw_header_bar_pack_end(ADW_HEADER_BAR(hdr), ok);
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hdr);
    GtkWidget *page = adw_preferences_page_new();
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), page);
    adw_dialog_set_child(d, tv);
    adw_dialog_set_default_widget(d, ok);
    // Once on screen with its rows, the dialog shrinks to the form when the form is shorter than `height` (no empty strip under a short
    // one); a longer form keeps `height` and scrolls. The page's scrolled window asks for no height itself, so its content is measured.
    g_object_set_data(G_OBJECT(page), "fit-height", GINT_TO_POINTER(height));
    g_signal_connect(page, "map", G_CALLBACK(+[](GtkWidget *pg, gpointer) {
        g_idle_add_full(G_PRIORITY_DEFAULT_IDLE, +[](gpointer q) -> gboolean {   // the page is held until the idle has run
            GtkWidget *pg2 = GTK_WIDGET(q);
            const int height = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(pg2), "fit-height"));
            GtkWidget *dlg = gtk_widget_get_ancestor(pg2, ADW_TYPE_DIALOG);   // still in its dialog (closed: nothing to do)
            GtkWidget *tv2 = gtk_widget_get_ancestor(pg2, ADW_TYPE_TOOLBAR_VIEW);
            if (!dlg || !tv2)
                return G_SOURCE_REMOVE;
            GtkWidget *sw = gtk_widget_get_first_child(pg2);
            while (sw && !GTK_IS_SCROLLED_WINDOW(sw))
                sw = gtk_widget_get_next_sibling(sw);
            GtkWidget *inner = sw ? gtk_scrolled_window_get_child(GTK_SCROLLED_WINDOW(sw)) : nullptr;
            const int w = sw ? gtk_widget_get_width(sw) : 0;
            if (inner && w > 0) {
                int nat = 0;
                gtk_widget_measure(inner, GTK_ORIENTATION_VERTICAL, w, nullptr, &nat, nullptr, nullptr);
                const int want = nat + adw_toolbar_view_get_top_bar_height(ADW_TOOLBAR_VIEW(tv2));
                if (want > 0 && want < height)
                    adw_dialog_set_content_height(ADW_DIALOG(dlg), want);
            }
            return G_SOURCE_REMOVE;
        }, g_object_ref(pg), g_object_unref);
    }), nullptr);
    return {d, page, ok};
}

} // namespace

// dialog_delete_profile
void deleteProfileDialog(const std::string &oid, const std::string &name, AdwDialog *owner)
{
    AdwDialog *d = adw_alert_dialog_new(name.c_str(), nullptr);
    adw_alert_dialog_set_body_use_markup(ADW_ALERT_DIALOG(d), TRUE);
    adw_alert_dialog_set_body(ADW_ALERT_DIALOG(d), "Deleting this profile will destroy favorites, play history, and other data associated with this profile.\n\n"
                                                   "<span foreground=\"#e01b24\">This can not be undone.</span>\n\n"
                                                   "Are you sure you want to <span foreground=\"#e01b24\">delete</span> this profile?");
    adw_alert_dialog_add_responses(ADW_ALERT_DIALOG(d), "cancel", "Cancel", "delete", "Permanently Delete", nullptr);
    adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(d), "delete", ADW_RESPONSE_DESTRUCTIVE);
    adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(d), "cancel");
    struct C {
        std::string oid;
        AdwDialog *owner;
    };
    g_signal_connect_data(d, "response", cb(+[](AdwAlertDialog *, const char *resp, gpointer ud) {
        auto *c = static_cast<C *>(ud);
        if (g_strcmp0(resp, "delete") != 0)
            return;
        st().call("deleteProfile", J{{"oid", c->oid}});
        if (c->owner)
            adw_dialog_close(c->owner);
    }), new C{oid, owner}, +[](gpointer p, GClosure *) { delete static_cast<C *>(p); }, GConnectFlags(0));
    presentOver(d);
}

// win_create_profile / win_edit_profile: Name, Birthdate (DD MM YYYY), the picture, the profile's services.
void profileDialog(JsonObject *profile)
{
    const bool editing = profile != nullptr;
    const std::string oid = editing ? (jstr(profile, "oid").empty() ? jstr(profile, "id") : jstr(profile, "oid")) : std::string();
    const std::string curName = editing ? jstr(profile, "name") : std::string();
    const std::string curBirth = editing ? jstr(profile, "birthDate") : std::string();   // "YYYYMMDD", 00 for an unknown part
    Form f = formDialog(editing ? "Edit profile" : "Create profile", editing ? "Save" : "Create", editing ? 620 : 420);
    GtkWidget *g = group(f.page, nullptr);
    GtkWidget *name = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(name), "Name");
    gtk_editable_set_text(GTK_EDITABLE(name), curName.c_str());
    gtk_widget_set_name(name, "profile-name");
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), name);

    // Birthdate: three small inputs
    GtkWidget *bg = group(f.page, "Birthdate", "Your age and birthday are used to improve and personalize music recommendations. Roon never shares your age with anyone.");
    GtkWidget *line = hbox(sp::s);
    setMargins(line, 0, 0, 0, 0);
    auto part = [&](const char *ph, int width, const std::string &init) {
        GtkWidget *e = gtk_entry_new();
        gtk_entry_set_placeholder_text(GTK_ENTRY(e), ph);
        gtk_entry_set_max_length(GTK_ENTRY(e), width);
        gtk_editable_set_width_chars(GTK_EDITABLE(e), width + 1);
        gtk_entry_set_input_purpose(GTK_ENTRY(e), GTK_INPUT_PURPOSE_DIGITS);
        gtk_editable_set_text(GTK_EDITABLE(e), init.c_str());
        gtk_box_append(GTK_BOX(line), e);
        return e;
    };
    auto sub = [&](size_t at, size_t n) {
        const std::string v = curBirth.size() >= at + n ? curBirth.substr(at, n) : std::string();
        return v.find_first_not_of('0') == std::string::npos ? std::string() : v;
    };
    GtkWidget *dd = part("DD", 2, sub(6, 2)), *mm = part("MM", 2, sub(4, 2)), *yy = part("YYYY", 4, sub(0, 4));
    gtk_widget_set_name(dd, "profile-day");
    gtk_widget_set_name(mm, "profile-month");
    gtk_widget_set_name(yy, "profile-year");
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(bg), line);
    GtkWidget *err = label("", {"error"});
    gtk_widget_set_visible(err, FALSE);
    gtk_widget_set_margin_top(err, sp::s);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(bg), err);

    // edit: the picture, the services of this profile, Delete
    auto image = std::make_shared<std::string>();      // a picked file
    auto removeImage = std::make_shared<bool>(false);
    if (editing) {
        GtkWidget *pg = group(f.page, nullptr);
        GtkWidget *pic = actionRow("Profile picture", "");
        GtkWidget *av = avatar(curName, jstr(profile, "image"), 48);
        adw_action_row_add_prefix(ADW_ACTION_ROW(pic), av);
        GtkWidget *add = rowButton("Add image", [image, pic] {
            if (sandboxBlocks("the image file chooser"))
                return;
            GtkFileDialog *fd = gtk_file_dialog_new();
            gtk_file_dialog_set_title(fd, "Add an image");
            GtkFileFilter *ff = gtk_file_filter_new();
            gtk_file_filter_set_name(ff, "Images");
            gtk_file_filter_add_mime_type(ff, "image/jpeg");
            gtk_file_filter_add_mime_type(ff, "image/png");
            GListStore *fl = g_list_store_new(GTK_TYPE_FILE_FILTER);
            g_list_store_append(fl, ff);
            gtk_file_dialog_set_filters(fd, G_LIST_MODEL(fl));
            g_object_unref(ff);
            g_object_unref(fl);
            struct P {
                std::shared_ptr<std::string> image;
                GtkWidget *row;
            };
            gtk_file_dialog_open(fd, GTK_WINDOW(app().win), nullptr, +[](GObject *src, GAsyncResult *res, gpointer ud) {
                auto *p = static_cast<P *>(ud);
                if (GFile *file = gtk_file_dialog_open_finish(GTK_FILE_DIALOG(src), res, nullptr)) {
                    char *path = g_file_get_path(file);
                    if (path) {
                        *p->image = path;
                        setSubtitle(p->row, path);
                    }
                    g_free(path);
                    g_object_unref(file);
                }
                delete p;
            }, new P{image, pic});
            g_object_unref(fd);
        }, {"flat"});
        gtk_widget_set_name(add, "profile-add-image");
        adw_action_row_add_suffix(ADW_ACTION_ROW(pic), add);
        if (!jstr(profile, "image").empty()) {
            GtkWidget *rm = rowButton("Remove photo", [removeImage, pic, av, curName] {
                *removeImage = true;
                avatarSet(av, curName, "");
                setSubtitle(pic, "The photo is removed when you save.");
            }, {"flat"});
            gtk_widget_set_name(rm, "profile-remove-image");
            adw_action_row_add_suffix(ADW_ACTION_ROW(pic), rm);
        }
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(pg), pic);

        GtkWidget *sg = group(f.page, "Connected to your profile");
        JsonArray *list = st().propArr("serviceLogins");
        for (guint i = 0; i < jlen(list); ++i) {
            JsonObject *s = jat(list, i);
            const std::string id = jstr(s, "id");
            if (id != "lastfm" && id != "listenbrainz")
                continue;
            const std::string status = jstr(s, "status");
            const char *text = status == "LoginSucceeded" ? "Connected" : status == "LoginFailed" ? "Failed to login" : status == "AttemptingLogin" ? "Connecting..." : "Not connected";
            GtkWidget *r = actionRow(jstr(s, "name"), text);
            if (status == "LoginSucceeded")
                adw_action_row_add_suffix(ADW_ACTION_ROW(r), checkMark());
            adw_preferences_group_add(ADW_PREFERENCES_GROUP(sg), r);
        }
        AdwDialog *dlg0 = f.dlg;
        GtkWidget *manage = navRow("Manage Services", "", [dlg0] {
            adw_dialog_close(dlg0);
            openSettings("services");
        });
        gtk_widget_set_name(manage, "profile-manage-services");
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(sg), manage);
        if (jlen(st().propArr("profiles")) > 1) {
            GtkWidget *dg = group(f.page, nullptr);
            GtkWidget *del = adw_button_row_new();
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(del), "Delete profile");
            gtk_widget_add_css_class(del, "destructive-action");
            gtk_widget_set_name(del, "profile-delete");
            on(del, "activated", [oid, curName, dlg0] { deleteProfileDialog(oid, curName, dlg0); });
            adw_preferences_group_add(ADW_PREFERENCES_GROUP(dg), del);
        }
    }

    // Roon's checks, in its order: name, then the date parts
    auto check = [name, dd, mm, yy]() -> std::string {
        std::string n = gtk_editable_get_text(GTK_EDITABLE(name));
        if (n.find_first_not_of(" \t") == std::string::npos)
            return "Please enter a valid name";
        const std::string d = gtk_editable_get_text(GTK_EDITABLE(dd)), m = gtk_editable_get_text(GTK_EDITABLE(mm)), y = gtk_editable_get_text(GTK_EDITABLE(yy));
        if (d.empty() && m.empty() && y.empty())
            return "";
        auto num = [](const std::string &s, int lo, int hi) {
            if (s.empty() || s.find_first_not_of("0123456789") != std::string::npos)
                return false;
            const int v = std::atoi(s.c_str());
            return v >= lo && v <= hi;
        };
        if (!num(y, 1900, 2100))
            return "Please enter a valid Birth year";
        if (!m.empty() && !num(m, 1, 12))
            return "Please enter a valid birth month";
        if (!d.empty() && !num(d, 1, 31))
            return "Please enter a valid birth day";
        if (!d.empty() && m.empty())
            return "Please enter a valid birth date";
        return "";
    };
    auto birthValue = [dd, mm, yy] {
        const std::string d = gtk_editable_get_text(GTK_EDITABLE(dd)), m = gtk_editable_get_text(GTK_EDITABLE(mm)), y = gtk_editable_get_text(GTK_EDITABLE(yy));
        if (y.empty())
            return std::string();
        char buf[16];
        std::snprintf(buf, sizeof buf, "%04d%02d%02d", std::atoi(y.c_str()), m.empty() ? 0 : std::atoi(m.c_str()), d.empty() ? 0 : std::atoi(d.c_str()));
        return std::string(buf);
    };
    AdwDialog *dlg = f.dlg;
    auto submit = [name, dlg, editing, oid, curName, curBirth, check, birthValue, err, image, removeImage] {
        const std::string problem = check();
        gtk_label_set_text(GTK_LABEL(err), problem.c_str());
        gtk_widget_set_visible(err, !problem.empty());
        if (!problem.empty())
            return;
        std::string n = gtk_editable_get_text(GTK_EDITABLE(name));
        const size_t a = n.find_first_not_of(" \t"), b = n.find_last_not_of(" \t");
        n = n.substr(a, b - a + 1);
        if (editing) {
            J args{{"oid", oid}};
            if (n != curName)
                args.set("name", n);
            if (birthValue() != curBirth)
                args.set("birthDate", birthValue());
            if (!image->empty())
                args.set("imagePath", *image);
            else if (*removeImage)
                args.set("removeImage", true);
            st().call("editProfile", args);
        } else {
            st().call("createProfile", J{{"name", n}, {"birthDate", birthValue()}});
        }
        adw_dialog_close(dlg);
    };
    onClick(f.ok, submit);
    on(name, "entry-activated", submit);
    presentOver(f.dlg);
    gtk_widget_grab_focus(name);
}
void raatflectorDialog()
{
    JsonObject *r = st().propObj("raatEndpoint");
    Form f = formDialog("RAATflector", "Save", jstr(r, "raatflectorServer").empty() ? 350 : 430);
    GtkWidget *g = group(f.page, nullptr, "Reflects Roon SOOD discovery across Tailscale or L3 VPNs. Audio and clock traffic still go directly peer to peer. The server address is host:port, and the port defaults to 9004.");
    GtkWidget *server = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(server), "Server address");
    gtk_editable_set_text(GTK_EDITABLE(server), jstr(r, "raatflectorServer").c_str());
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), server);
    GtkWidget *token = adw_password_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(token), "Shared token (optional)");
    gtk_editable_set_text(GTK_EDITABLE(token), jstr(r, "raatflectorToken").c_str());
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), token);
    AdwDialog *dlg = f.dlg;
    auto trim = [](std::string t) {
        const size_t a = t.find_first_not_of(" \t"), b = t.find_last_not_of(" \t");
        return a == std::string::npos ? std::string() : t.substr(a, b - a + 1);
    };
    onClick(f.ok, [server, token, dlg, trim] {
        st().call("setRaatEndpoint", J{{"raatflectorServer", trim(gtk_editable_get_text(GTK_EDITABLE(server)))},
                                       {"raatflectorToken", trim(gtk_editable_get_text(GTK_EDITABLE(token)))}});
        adw_dialog_close(dlg);
    });
    if (!jstr(r, "raatflectorServer").empty()) {
        GtkWidget *dg = group(f.page);
        GtkWidget *off = gtk_button_new_with_label("Disable RAATflector");
        gtk_widget_add_css_class(off, "pill");
        gtk_widget_set_halign(off, GTK_ALIGN_CENTER);
        onClick(off, [dlg] {
            st().call("setRaatEndpoint", J{{"raatflectorServer", ""}, {"raatflectorToken", ""}});
            adw_dialog_close(dlg);
        });
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(dg), off);
    }
    presentOver(f.dlg);
    gtk_widget_grab_focus(server);
}

// ============================================================================================
// subpages
// ============================================================================================
namespace {
AdwNavigationPage *subpage(const char *title, GtkWidget *page)
{
    GtkWidget *tv = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), page);
    return adw_navigation_page_new(tv, title);
}

// --- reorderable lists --------------------------------------------------------------------
struct OrderedSpec {
    const char *title, *description, *prop;
    bool lockLast;     // the last enabled entry cannot be turned off
    std::function<std::string(JsonObject *)> name;
    std::function<std::string(JsonObject *)> kicker;
};

// Enabled entries in their order, then the disabled ones sorted by name.
std::vector<JsonObject *> normalized(const OrderedSpec &sp, size_t *enabledCount)
{
    std::vector<JsonObject *> on, off;
    JsonArray *arr = st().propArr(sp.prop);
    for (guint i = 0; i < jlen(arr); ++i) {
        JsonObject *o = jat(arr, i);
        (jbool(o, "enabled") ? on : off).push_back(o);
    }
    std::stable_sort(off.begin(), off.end(), [&](JsonObject *a, JsonObject *b) { return g_utf8_collate(sp.name(a).c_str(), sp.name(b).c_str()) < 0; });
    if (enabledCount)
        *enabledCount = on.size();
    on.insert(on.end(), off.begin(), off.end());
    return on;
}

void sendOrdered(const OrderedSpec &sp, const std::vector<JsonObject *> &list, JsonObject *flipped, bool flippedOn)
{
    std::vector<Jv> out;
    for (JsonObject *o : list) {
        J j(o);
        if (o == flipped)
            j.set("enabled", flippedOn);
        out.push_back(Jv(j));
    }
    st().setSetting(sp.prop, Jv::array(out));
}

AdwNavigationPage *orderedPage(const OrderedSpec &spec)
{
    auto sp = std::make_shared<OrderedSpec>(spec);
    GtkWidget *page = adw_preferences_page_new();
    GtkWidget *onGroup = group(page, nullptr, sp->description);
    GtkWidget *offGroup = group(page, "Not in use");
    auto rowsOn = std::make_shared<std::vector<GtkWidget *>>(), rowsOff = std::make_shared<std::vector<GtkWidget *>>();

    auto rebuild = [sp, onGroup, offGroup, rowsOn, rowsOff] {
        keepScroll(onGroup, [&] {
            for (GtkWidget *r : *rowsOn)
                adw_preferences_group_remove(ADW_PREFERENCES_GROUP(onGroup), r);
            for (GtkWidget *r : *rowsOff)
                adw_preferences_group_remove(ADW_PREFERENCES_GROUP(offGroup), r);
            rowsOn->clear();
            rowsOff->clear();
            size_t enabled = 0;
            const std::vector<JsonObject *> list = normalized(*sp, &enabled);
            for (size_t i = 0; i < list.size(); ++i) {
                JsonObject *o = list[i];
                const bool isOn = i < enabled;
                const std::string kick = sp->kicker ? sp->kicker(o) : std::string();
                // With a kicker (a source's language) the row reads like Roon's: the language small above the name.
                GtkWidget *row = kick.empty() ? actionRow(sp->name(o)) : actionRow(kick, sp->name(o));
                if (!kick.empty())
                    gtk_widget_add_css_class(row, "property");
                GtkWidget *sw = gtk_switch_new();
                const std::string id = jstr(o, "tag").empty() ? jstr(o, "source") : jstr(o, "tag");
                gtk_widget_set_name(sw, ("use-" + id).c_str());
                gtk_widget_set_valign(sw, GTK_ALIGN_CENTER);
                gtk_switch_set_active(GTK_SWITCH(sw), isOn);
                const bool locked = isOn && sp->lockLast && enabled <= 1;
                gtk_widget_set_sensitive(sw, !locked);
                if (isOn) {
                    GtkWidget *handle = dragHandle();
                    adw_action_row_add_prefix(ADW_ACTION_ROW(row), handle);
                    makeReorderable(row, handle, int(i), [sp](int from, int to) {
                        size_t n = 0;
                        std::vector<JsonObject *> l = normalized(*sp, &n);
                        if (from < 0 || to < 0 || size_t(from) >= n || size_t(to) >= n)
                            return;
                        JsonObject *it = l[size_t(from)];
                        l.erase(l.begin() + from);
                        l.insert(l.begin() + to, it);
                        sendOrdered(*sp, l, nullptr, false);
                    });
                    for (int dir : {-1, 1}) {
                        GtkWidget *b = iconButton(dir < 0 ? "go-up-symbolic" : "go-down-symbolic", dir < 0 ? "Move up" : "Move down", {"flat", "circular"});
                        gtk_widget_set_name(b, ((dir < 0 ? "up-" : "down-") + id).c_str());
                        gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
                        gtk_widget_set_sensitive(b, dir < 0 ? i > 0 : i + 1 < enabled);
                        onClick(b, [sp, i, dir] {
                            size_t n = 0;
                            std::vector<JsonObject *> l = normalized(*sp, &n);
                            const long to = long(i) + dir;
                            if (i >= n || to < 0 || size_t(to) >= n)
                                return;
                            std::swap(l[i], l[size_t(to)]);
                            sendOrdered(*sp, l, nullptr, false);
                        });
                        adw_action_row_add_suffix(ADW_ACTION_ROW(row), b);
                    }
                } else {
                    gtk_widget_add_css_class(row, "dim-label");
                }
                adw_action_row_add_suffix(ADW_ACTION_ROW(row), sw);
                if (!locked)
                    adw_action_row_set_activatable_widget(ADW_ACTION_ROW(row), sw);
                // Turning one on makes it the lowest priority of the ones in use; off, it sorts with the others.
                on(sw, "notify::active", [sp, i, sw] {
                    size_t n = 0;
                    std::vector<JsonObject *> l = normalized(*sp, &n);
                    if (i >= l.size())
                        return;
                    const bool want = gtk_switch_get_active(GTK_SWITCH(sw));
                    JsonObject *it = l[i];
                    if (want == jbool(it, "enabled"))
                        return;
                    l.erase(l.begin() + long(i));
                    l.insert(l.begin() + long(want ? n : n - 1), it);
                    sendOrdered(*sp, l, it, want);
                });
                adw_preferences_group_add(ADW_PREFERENCES_GROUP(isOn ? onGroup : offGroup), row);
                (isOn ? rowsOn : rowsOff)->push_back(row);
            }
            gtk_widget_set_visible(offGroup, !rowsOff->empty());
        });
    };
    st().watchMany(page, {sp->prop, "nameLanguages"}, rebuild);
    return subpage(sp->title, page);
}

std::string albumDetail()
{
    std::vector<std::string> p;
    if (st().pref("albumFormat", false))
        p.push_back("FLAC 48/24");
    if (st().pref("albumLoudness", false))
        p.push_back("\u222b 6");
    std::string out;
    for (size_t i = 0; i < p.size(); ++i)
        out += (i ? " | " : "") + p[i];
    return out;
}
} // namespace

AdwNavigationPage *languagesPage()
{
    OrderedSpec s;
    s.title = "Languages for artist and album names";
    s.description = "Roon will display artist and album names in the languages you can read. Order the list below to reflect which languages you're most comfortable with.";
    s.prop = "nameLanguages";
    s.lockLast = true;
    s.name = [](JsonObject *o) { return jstr(o, "native").empty() ? jstr(o, "tag") : jstr(o, "native"); };
    return orderedPage(s);
}

AdwNavigationPage *editorialPage()
{
    OrderedSpec s;
    s.title = "Editorial sources";
    s.description = "Roon can display long form text like album descriptions and artist biographies from multiple sources.";
    s.prop = "editorialList";
    s.lockLast = false;
    s.name = [](JsonObject *o) { return jstr(o, "name").empty() ? jstr(o, "source") : jstr(o, "name"); };
    s.kicker = [](JsonObject *o) {
        const std::string src = jstr(o, "source");
        const size_t c = src.find(':');
        if (c == std::string::npos)
            return std::string();
        std::string code = src.substr(c + 1);
        JsonArray *langs = st().propArr("nameLanguages");
        for (const std::string &candidate : {code, code.substr(0, code.find('-'))})
            for (guint i = 0; i < jlen(langs); ++i)
                if (jstr(jat(langs, i), "tag") == candidate)
                    return jstr(jat(langs, i), "native");
        std::transform(code.begin(), code.end(), code.begin(), [](unsigned char ch) { return char(std::toupper(ch)); });
        return code;
    };
    return orderedPage(s);
}

AdwNavigationPage *albumDisplayPage()
{
    GtkWidget *page = adw_preferences_page_new();
    GtkWidget *pg = group(page, nullptr, "This is how an album looks in the grids.");
    GtkWidget *frame = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_add_css_class(frame, "card");
    gtk_widget_set_halign(frame, GTK_ALIGN_CENTER);
    CellOptions opts;
    opts.size = 176;
    J fake{{"title", "Album name"}, {"artist", "Artist name"}, {"explicit", true}, {"tidal", true}, {"inLibrary", true}, {"compilation", true}};
    GtkWidget *cell = albumCell(fake.obj(), opts);
    gtk_widget_set_can_target(cell, FALSE);
    setMargins(cell, sp::m);
    gtk_box_append(GTK_BOX(frame), cell);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(pg), frame);
    st().watch(frame, "prefs", [cell] {
        J row{{"title", "Album name"}, {"artist", "Artist name"}, {"format", albumDetail()}, {"explicit", true}, {"tidal", true}, {"inLibrary", true}, {"compilation", true}, {"isPick", true}, {"rating", 7}};
        if (AlbumCell *c = AlbumCell::from(cell))
            c->set(row.obj());
    });
    GtkWidget *g = group(page, "Show on every album");
    prefSwitch(g, "Show album format", "albumFormat", false);
    prefSwitch(g, "Show album dynamic range", "albumLoudness", false);
    prefSwitch(g, "Show album pick badge", "albumPick", false);
    prefSwitch(g, "Show album rating", "albumRating", false);
    prefSwitch(g, "Show compilation badge", "albumCompilation", false);
    prefSwitch(g, "Show explicit badge", "albumExplicit", true);
    prefSwitch(g, "Show TIDAL badge", "albumTidal", true);
    prefSwitch(g, "Show \"in library\" badge", "albumInLibrary", true);
    prefSwitch(g, "Show album listen later badge", "albumListenLater", true);
    prefSwitch(g, "Show album favorite badge", "albumFavorite", true);
    prefSwitch(g, "Show album banned badge", "albumBanned", true);
    prefSwitch(g, "Show Qobuz badge", "albumQobuz", true);
    // Roon lists the KKBOX badge only while KKBOX is signed in
    GtkWidget *kkbox = prefSwitch(g, "Show KKBOX badge", "albumKkbox", true);
    st().watch(kkbox, "serviceLogins", [kkbox] {
        bool on = false;
        JsonArray *l = st().propArr("serviceLogins");
        for (guint i = 0; i < jlen(l); ++i)
            on = on || (jstr(jat(l, i), "id") == "kkbox" && jbool(jat(l, i), "signedIn"));
        gtk_widget_set_visible(kkbox, on);
    });
    prefSwitch(g, "Show nugs badge", "albumNugs", true);
    prefSwitch(g, "Show MQA badge", "albumMqa", false);
    prefSwitch(g, "Show live badge", "albumLive", false);
    prefSwitch(g, "Show bootleg badge", "albumBootleg", false);
    prefSwitch(g, "Show album version", "albumVersion", false, "Album version");
    return subpage("Customize album display", page);
}

AdwNavigationPage *authorizationsPage()
{
    GtkWidget *page = adw_preferences_page_new();
    GtkWidget *g = group(page, nullptr, "Extensions authorized to connect to this Roon Core. Revoking one removes its token.");
    dynamicRows(g, {"extensionAuthorizations", "selfExtensionId"}, [g](std::vector<GtkWidget *> &rows) {
        JsonArray *arr = st().propArr("extensionAuthorizations");
        const std::string self = st().propStr("selfExtensionId");
        adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(g), jlen(arr) ? "Extensions authorized to connect to this Roon Core. Revoking one removes its token."
                                                                                  : "No authorized extensions.");
        for (guint i = 0; i < jlen(arr); ++i) {
            JsonObject *a = jat(arr, i);
            const std::string oid = jstr(a, "oid");
            const bool isSelf = jstr(a, "extensionId") == self;
            std::string title = jstr(a, "name").empty() ? jstr(a, "extensionId") : jstr(a, "name");
            std::string sub;
            // ST-193: publisher, version, "Services authorized: ...", "Last seen: <when> at <ip>" (loomd words both), email and website links
            const std::string seen = jstr(a, "lastSeenText");
            for (const std::string &part : {jstr(a, "publisher"), jstr(a, "version").empty() ? std::string() : "Version " + jstr(a, "version"),
                                            seen.empty() ? jstr(a, "lastIp") : std::string(), std::string(jbool(a, "connected") ? "Connected" : "Offline")})
                if (!part.empty())
                    sub += (sub.empty() ? "" : " \u00b7 ") + part;
            for (const std::string &line : {jstr(a, "servicesText"), seen})
                if (!line.empty())
                    sub += (sub.empty() ? "" : "\n") + line;
            GtkWidget *row = actionRow(title, sub);
            adw_action_row_set_subtitle_lines(ADW_ACTION_ROW(row), 0);
            const std::string email = jstr(a, "email"), website = jstr(a, "website");
            if (!email.empty()) {
                GtkWidget *mb = rowButton("Email", [email] { copyText(email); }, {"flat"});
                gtk_widget_set_tooltip_text(mb, email.c_str());
                gtk_widget_set_name(mb, "authorization-email");
                adw_action_row_add_suffix(ADW_ACTION_ROW(row), mb);
            }
            if (!website.empty()) {
                GtkWidget *wb = rowButton("Website", [website] { app().openUri(website); }, {"flat"});
                gtk_widget_set_tooltip_text(wb, website.c_str());
                gtk_widget_set_name(wb, "authorization-website");
                adw_action_row_add_suffix(ADW_ACTION_ROW(row), wb);
            }
            GtkWidget *btn = isSelf ? rowButton("Required", [] {}) : rowButton("Revoke", [oid, title] {
                confirm("Revoke \"" + title + "\"?", "It has to be authorized again before it can connect.", "Revoke", true,
                        [oid] { st().call("revokeAuthorization", J{{"oid", oid}}); });
            });
            gtk_widget_set_sensitive(btn, !isSelf);
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), btn);
            rows.push_back(row);
        }
    });
    return subpage("Extension authorizations", page);
}

} // namespace sui
} // namespace loom::gtk
