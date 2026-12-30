// "Copy edits to another version": the open album's edits onto another version of it in the library. The Core's answer (what it copied,
// or why it could not) shows under the choice, and the dialog stays open.
#include "menus.h"
#include "spacing.h"
#include "widgets.h"

namespace loom::gtk {

namespace {

std::string versionLine(JsonObject *v)
{
    const gint64 n = jint(v, "tracks", 0);
    std::vector<std::string> parts;
    if (n > 0)
        parts.push_back(std::to_string(n) + (n == 1 ? " track" : " tracks"));
    parts.push_back(jstr(v, "formatText").empty() ? jstr(v, "format") : jstr(v, "formatText"));
    JsonArray *places = jarr(v, "storageLocations");
    for (guint i = 0; i < jlen(places); ++i)
        parts.push_back(jstrAt(places, i));
    std::string out;
    for (const std::string &p : parts)
        if (!p.empty())
            out += (out.empty() ? "" : " \u00b7 ") + p;
    return out;
}

} // namespace

void openCopyEdits(const std::string &from, JsonArray *versions)
{
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, "Copy edits to another version");
    adw_dialog_set_content_width(d, 520);
    GtkWidget *tv = adw_toolbar_view_new();
    GtkWidget *hdr = adw_header_bar_new();
    adw_header_bar_set_show_start_title_buttons(ADW_HEADER_BAR(hdr), FALSE);
    adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(hdr), FALSE);
    adw_header_bar_set_show_title(ADW_HEADER_BAR(hdr), FALSE);   // with two buttons beside it there is no room for it on a phone
    GtkWidget *close = gtk_button_new_with_label("Close");
    gtk_widget_set_name(close, "copyedits-close");
    onClick(close, [d] { adw_dialog_close(d); });
    GtkWidget *copy = gtk_button_new_with_label("Copy edits");
    gtk_widget_add_css_class(copy, "suggested-action");
    gtk_widget_set_name(copy, "copyedits-go");
    adw_header_bar_pack_start(ADW_HEADER_BAR(hdr), close);
    adw_header_bar_pack_end(ADW_HEADER_BAR(hdr), copy);
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hdr);

    GtkWidget *body = vbox(sp::m);
    setMargins(body, sp::m, sp::l, sp::l, sp::l);
    auto wrapped = [](const std::string &text, std::initializer_list<const char *> classes) {
        GtkWidget *l = label(text, classes);
        gtk_label_set_wrap(GTK_LABEL(l), TRUE);
        gtk_label_set_wrap_mode(GTK_LABEL(l), PANGO_WRAP_WORD_CHAR);
        return l;
    };
    gtk_box_append(GTK_BOX(body), wrapped("Copy edits to another version", {"title-4"}));
    gtk_box_append(GTK_BOX(body), wrapped("Choose the version to copy this version's edits to. Title, artist, original release and recording dates, performers, credits, "
                                          "genres, tags and flags are copied. Edits the other version already has are kept. The version name, its release date, label, "
                                          "catalogue number, images and track edits are not copied.", {"dim-label"}));
    GtkWidget *list = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(list), GTK_SELECTION_NONE);
    gtk_widget_add_css_class(list, "boxed-list");
    gtk_box_append(GTK_BOX(body), list);
    // Under the scrolling list, so it is seen whatever the list's length.
    GtkWidget *result = wrapped("", {});
    gtk_widget_set_name(result, "copyedits-result");
    setMargins(result, sp::m, sp::l, sp::m, sp::l);
    adw_toolbar_view_add_bottom_bar(ADW_TOOLBAR_VIEW(tv), result);

    struct State {
        std::string picked;
        bool busy = false;
    };
    auto st = std::make_shared<State>();
    auto sync = [st, list, copy] {
        gtk_widget_set_sensitive(list, !st->busy);
        gtk_widget_set_sensitive(copy, !st->busy && !st->picked.empty());
        gtk_button_set_label(GTK_BUTTON(copy), st->busy ? "Copying..." : "Copy edits");
    };
    auto say = [d, result](const std::string &text, bool failed) {
        gtk_label_set_text(GTK_LABEL(result), text.c_str());
        gtk_widget_set_visible(result, !text.empty());
        if (failed)
            gtk_widget_add_css_class(result, "error");
        else
            gtk_widget_remove_css_class(result, "error");
        dialogFitHeight(d);
    };
    std::vector<JsonObject *> rows;
    for (guint i = 0; i < jlen(versions); ++i)
        if (JsonObject *v = jat(versions, i); jbool(v, "library") && !jbool(v, "current"))
            rows.push_back(v);
    GtkWidget *first = nullptr;
    for (JsonObject *v : rows) {
        const std::string oid = jstr(v, "oid");
        GtkWidget *row = adw_action_row_new();
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(v, "title").c_str());
        adw_action_row_set_subtitle(ADW_ACTION_ROW(row), versionLine(v).c_str());
        GtkWidget *radio = gtk_check_button_new();
        gtk_widget_set_valign(radio, GTK_ALIGN_CENTER);
        gtk_widget_set_name(radio, ("copyedits-to-" + oid).c_str());
        if (first)
            gtk_check_button_set_group(GTK_CHECK_BUTTON(radio), GTK_CHECK_BUTTON(first));
        else
            first = radio;
        GtkWidget *art = cover(jstr(v, "image"), 44);
        gtk_widget_set_valign(art, GTK_ALIGN_CENTER);
        adw_action_row_add_prefix(ADW_ACTION_ROW(row), art);
        adw_action_row_add_prefix(ADW_ACTION_ROW(row), radio);
        adw_action_row_set_activatable_widget(ADW_ACTION_ROW(row), radio);
        on(radio, "toggled", [radio, st, oid, sync, say] {
            if (!gtk_check_button_get_active(GTK_CHECK_BUTTON(radio)))
                return;
            st->picked = oid;
            say("", false);
            sync();
        });
        gtk_list_box_append(GTK_LIST_BOX(list), row);
    }
    if (rows.size() == 1)
        gtk_check_button_set_active(GTK_CHECK_BUTTON(first), TRUE);
    onClick(copy, [d, st, from, sync, say] {
        if (st->busy || st->picked.empty())
            return;
        st->busy = true;
        say("", false);
        sync();
        app().store.callAnswered(d, "albumCopyEdits", J{{"from", from}, {"to", st->picked}}, [st, sync, say](bool ok, const std::string &text) {
            st->busy = false;
            say(text, !ok);
            sync();
        });
    });
    say("", false);
    sync();

    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(sw), TRUE);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), body);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), sw);
    adw_dialog_set_child(d, tv);
    app().present(d);
    dialogFitHeight(d);
}

} // namespace loom::gtk
