// "Set play count" of a track's menu: the number this profile's count starts from. "Use recorded plays" goes back to what the history
// holds. The dialog stays open with the Core's words when the Core refuses.
#include "menus.h"
#include "spacing.h"
#include "widgets.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <iterator>

namespace loom::gtk {

namespace {

// Digits only, whatever is typed or pasted.
void digitsOnly(GtkEditable *field)
{
    g_signal_connect(gtk_editable_get_delegate(field), "insert-text", cb(+[](GtkEditable *text, const char *what, int length, int *at, gpointer) {
        const std::string in(what, size_t(length < 0 ? int(strlen(what)) : length));
        std::string digits;
        std::copy_if(in.begin(), in.end(), std::back_inserter(digits), [](char c) { return g_ascii_isdigit(c); });
        if (digits == in)
            return;
        g_signal_stop_emission_by_name(text, "insert-text");
        if (!digits.empty())
            gtk_editable_insert_text(text, digits.c_str(), int(digits.size()), at);
    }), nullptr);
}

} // namespace

void openPlayCount(const std::string &oid, const std::string &title, gint64 plays)
{
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, "Set play count");
    adw_dialog_set_content_width(d, 420);
    GtkWidget *tv = adw_toolbar_view_new();
    GtkWidget *hdr = adw_header_bar_new();
    adw_header_bar_set_show_start_title_buttons(ADW_HEADER_BAR(hdr), FALSE);
    adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(hdr), FALSE);
    GtkWidget *cancel = gtk_button_new_with_label("Cancel");
    gtk_widget_set_name(cancel, "playcount-cancel");
    onClick(cancel, [d] { adw_dialog_close(d); });
    GtkWidget *save = gtk_button_new_with_label("Save");
    gtk_widget_add_css_class(save, "suggested-action");
    gtk_widget_set_name(save, "playcount-save");
    adw_header_bar_pack_start(ADW_HEADER_BAR(hdr), cancel);
    adw_header_bar_pack_end(ADW_HEADER_BAR(hdr), save);
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hdr);

    GtkWidget *body = vbox(sp::m);
    setMargins(body, sp::m, sp::l, sp::l, sp::l);
    auto wrapped = [](const std::string &text, std::initializer_list<const char *> classes) {
        GtkWidget *l = label(text, classes);
        gtk_label_set_wrap(GTK_LABEL(l), TRUE);
        gtk_label_set_wrap_mode(GTK_LABEL(l), PANGO_WRAP_WORD_CHAR);
        return l;
    };
    GtkWidget *track = wrapped(title, {"heading"});
    gtk_widget_set_visible(track, !title.empty());
    gtk_box_append(GTK_BOX(body), track);
    auto listOf = [body](GtkWidget *row) {
        GtkWidget *list = gtk_list_box_new();
        gtk_list_box_set_selection_mode(GTK_LIST_BOX(list), GTK_SELECTION_NONE);
        gtk_widget_add_css_class(list, "boxed-list");
        gtk_list_box_append(GTK_LIST_BOX(list), row);
        gtk_box_append(GTK_BOX(body), list);
    };
    GtkWidget *field = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(field), "Play count");
    adw_entry_row_set_max_length(ADW_ENTRY_ROW(field), 9);
    adw_entry_row_set_input_purpose(ADW_ENTRY_ROW(field), GTK_INPUT_PURPOSE_DIGITS);
    digitsOnly(GTK_EDITABLE(field));
    gtk_widget_set_name(field, "playcount-field");
    gtk_editable_set_text(GTK_EDITABLE(field), std::to_string(plays).c_str());
    listOf(field);
    GtkWidget *error = wrapped("", {"error"});
    gtk_widget_set_name(error, "playcount-error");
    gtk_widget_set_visible(error, FALSE);
    gtk_box_append(GTK_BOX(body), error);
    gtk_box_append(GTK_BOX(body), wrapped("The count is kept on this Core for your profile. It does not add plays to your history, and later plays still add to it.", {"dim-label"}));
    GtkWidget *recorded = adw_button_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(recorded), "Use recorded plays");
    gtk_widget_set_name(recorded, "playcount-recorded");
    listOf(recorded);

    auto busy = std::make_shared<bool>(false);
    auto typed = [field] { return std::string(gtk_editable_get_text(GTK_EDITABLE(field))); };
    auto sync = [busy, typed, save, field, recorded] {
        gtk_widget_set_sensitive(save, !*busy && !typed().empty());
        gtk_widget_set_sensitive(recorded, !*busy);
        gtk_editable_set_editable(GTK_EDITABLE(field), !*busy);
    };
    auto fail = [d, error, field](const std::string &text) {
        gtk_label_set_text(GTK_LABEL(error), text.c_str());
        gtk_widget_set_visible(error, !text.empty());
        if (text.empty())
            gtk_widget_remove_css_class(field, "error");
        else
            gtk_widget_add_css_class(field, "error");
        dialogFitHeight(d);
    };
    auto send = [d, oid, busy, sync, fail, field](const Jv &count) {
        if (*busy)
            return;
        *busy = true;
        fail("");
        sync();
        app().store.callAnswered(d, "trackPlayCount", J{{"oid", oid}, {"count", count}}, [d, busy, sync, fail, field](bool ok, const std::string &text) {
            *busy = false;
            sync();
            if (ok) {
                adw_dialog_close(d);
                return;
            }
            fail(text);
            gtk_widget_grab_focus(field);
        });
    };
    auto saveIt = [typed, send] {
        const std::string t = typed();
        if (!t.empty())
            send(gint64(std::strtoll(t.c_str(), nullptr, 10)));
    };
    on(field, "changed", [sync, fail] {
        fail("");
        sync();
    });
    on(field, "entry-activated", saveIt);
    onClick(save, saveIt);
    on(recorded, "activated", [send] { send(json_node_new(JSON_NODE_NULL)); });
    sync();

    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(sw), TRUE);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), body);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), sw);
    adw_dialog_set_child(d, tv);
    adw_dialog_set_focus(d, field);
    app().present(d);
    dialogFitHeight(d);
    gtk_widget_grab_focus(field);
    gtk_editable_select_region(GTK_EDITABLE(field), 0, -1);
}

} // namespace loom::gtk
