// Roon's delete flow: the summary dialog (with "View items"), the "Are you sure" confirmation and
// the list of tracks that could not be deleted. One dialog set follows the `deletePreview` prop;
// moving from one step to the next never sends clearDeletePreview, closing any step does.
#include "app.h"
#include "spacing.h"
#include "menus.h"
#include "widgets.h"

#include <adwaita.h>

#include <algorithm>
#include <set>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

struct Flow {
    AdwDialog *main = nullptr, *items = nullptr, *confirm = nullptr, *streaming = nullptr;
    GtkWidget *summary = nullptr, *deleteBtn = nullptr, *title = nullptr, *viewItems = nullptr;
    GtkWidget *itemsList = nullptr, *itemsCount = nullptr, *check = nullptr, *error = nullptr, *confirmLines = nullptr;
    std::vector<GtkWidget *> sections;   // the confirm dialog's per-kind ticks
    bool closing = false;
};
Flow g;
std::string g_resultSig;

// "summary" is Roon's line(s): a string, or an array of strings.
std::vector<std::string> summaryLines(JsonObject *p)
{
    std::vector<std::string> out;
    JsonNode *n = jmember(p, "summary");
    if (!n)
        return out;
    if (JsonArray *a = jarr(n)) {
        for (guint i = 0; i < jlen(a); ++i)
            out.push_back(jstrAt(a, i));
    } else {
        const std::string s = jstr(n);
        size_t pos = 0;
        while (pos <= s.size()) {
            size_t nl = s.find('\n', pos);
            if (nl == std::string::npos)
                nl = s.size();
            if (nl > pos)
                out.push_back(s.substr(pos, nl - pos));
            pos = nl + 1;
        }
    }
    return out;
}

// "deleted" in red, the rest as it is.
std::string redDeleted(const std::string &line)
{
    const bool dark = adw_style_manager_get_dark(adw_style_manager_get_default());
    const size_t at = line.find("deleted");
    if (at == std::string::npos)
        return esc(line);
    return esc(line.substr(0, at)) + "<span foreground=\"" + (dark ? "#ff7b63" : "#c01c28") + "\">deleted</span>" + esc(line.substr(at + 7));
}

GtkWidget *wrappedLabel(const std::string &markup)
{
    GtkWidget *l = markupLabel(markup);
    gtk_label_set_wrap(GTK_LABEL(l), TRUE);
    gtk_label_set_wrap_mode(GTK_LABEL(l), PANGO_WRAP_WORD_CHAR);
    gtk_label_set_max_width_chars(GTK_LABEL(l), 1);
    return l;
}

void forceClose(AdwDialog *&d)
{
    if (d) {
        AdwDialog *x = d;
        d = nullptr;
        adw_dialog_force_close(x);
    }
}

// Closes every step. clear: the user backed out, so loomd drops its pending list.
void closeAll(bool clear)
{
    g.closing = true;
    forceClose(g.confirm);
    forceClose(g.items);
    forceClose(g.main);
    forceClose(g.streaming);
    g.closing = false;
    if (clear)
        S().call("clearDeletePreview");
}

AdwDialog *newDialog(const char *title, int width)
{
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, title);
    adw_dialog_set_content_width(d, width);
    return d;
}

GtkWidget *buttonRow(GtkWidget *a, GtkWidget *b)
{
    GtkWidget *row = hbox(sp::s);
    gtk_widget_set_halign(row, GTK_ALIGN_END);
    gtk_box_append(GTK_BOX(row), a);
    gtk_box_append(GTK_BOX(row), b);
    return row;
}

// --- step 3: tracks that were not deleted ----------------------------------------------------------
void showResult()
{
    JsonObject *r = S().propObj("deleteResult");
    JsonArray *failed = jarr(r, "failed");
    if (!jlen(failed)) {
        g_resultSig.clear();
        return;
    }
    const std::string sig = jsonText(S().prop("deleteResult"));
    if (sig == g_resultSig)
        return;
    g_resultSig = sig;
    AdwDialog *d = adw_alert_dialog_new(jstr(r, "title").empty() ? "Some tracks were not deleted" : jstr(r, "title").c_str(), jstr(r, "text").empty() ? nullptr : jstr(r, "text").c_str());
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(sw), TRUE);
    gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(sw), 260);
    GtkWidget *list = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(list), GTK_SELECTION_NONE);
    gtk_widget_add_css_class(list, "boxed-list");
    gtk_widget_set_name(list, "delete-failed");
    for (guint i = 0; i < jlen(failed); ++i) {
        JsonObject *f = jat(failed, i);
        GtkWidget *row = adw_action_row_new();
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(f, "title").c_str());
        // Roon's columns: Track name, Artist, Error
        const std::string why = !jstr(f, "reason").empty() ? jstr(f, "reason") : jstr(f, "status");
        std::string sub = jstr(f, "artist");
        if (!why.empty())
            sub += (sub.empty() ? "" : " \u00b7 ") + why;
        if (!sub.empty())
            adw_action_row_set_subtitle(ADW_ACTION_ROW(row), esc(sub).c_str());
        gtk_list_box_append(GTK_LIST_BOX(list), row);
    }
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), list);
    GtkWidget *extra = vbox(sp::s);
    // tracks only iTunes can delete: Roon's count line and hint, not table rows
    if (JsonObject *it = jobj(r, "itunes"); it && jint(it, "count", 0) > 0) {
        gtk_box_append(GTK_BOX(extra), wrappedLabel("<b>" + esc(jstr(it, "text")) + "</b>"));
        gtk_box_append(GTK_BOX(extra), wrappedLabel(esc(jstr(it, "hint"))));
    }
    gtk_box_append(GTK_BOX(extra), sw);
    adw_alert_dialog_set_extra_child(ADW_ALERT_DIALOG(d), extra);
    adw_alert_dialog_add_response(ADW_ALERT_DIALOG(d), "ok", jstr(r, "okLabel").empty() ? "Ok" : jstr(r, "okLabel").c_str());
    adw_alert_dialog_set_default_response(ADW_ALERT_DIALOG(d), "ok");
    adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(d), "ok");
    app().present(d);
}

// --- step 2: are you sure ---------------------------------------------------------------------------
void openConfirm()
{
    if (g.confirm)
        return;
    JsonObject *p = S().propObj("deletePreview");
    JsonObject *counts = jobj(p, "counts");
    g.confirm = newDialog("Delete", 440);
    GtkWidget *box = vbox(sp::m);
    setMargins(box, sp::l);
    GtkWidget *head = label("Are you sure you want to delete these tracks?", {"title-3"});
    gtk_label_set_wrap(GTK_LABEL(head), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(head), 1);
    gtk_box_append(GTK_BOX(box), head);
    struct L {
        const char *key, *one, *many, *text;
    };
    // Roon's sections, each with its own tick (the KKBOX line keeps Roon's own "Qobuz" slip, edit.broo:746)
    const L lines[] = {{"local", "1 local file", " local files", "These files will be Permanently deleted from your hard drive."},
                       {"tidal", "1 TIDAL track", " TIDAL tracks", "These tracks will be removed from your TIDAL favorites."},
                       {"qobuz", "1 Qobuz track", " Qobuz tracks", "These tracks will be removed from your Qobuz favorites."},
                       {"kkbox", "1 KKBOX track", " KKBOX tracks", "These tracks will be removed from your Qobuz favorites."}};
    g.sections.clear();
    for (const L &l : lines) {
        const gint64 n = jint(counts, l.key, 0);
        if (n <= 0)
            continue;
        const std::string what = n == 1 ? l.one : std::to_string(n) + l.many;
        GtkWidget *ck = gtk_check_button_new();
        GtkWidget *lab = wrappedLabel("<b>" + esc(what) + "</b>\n" + esc(l.text));
        gtk_check_button_set_child(GTK_CHECK_BUTTON(ck), lab);
        gtk_widget_set_name(ck, (std::string("delete-understand-") + l.key).c_str());
        on(ck, "toggled", [] { gtk_widget_set_visible(g.error, FALSE); });
        g.sections.push_back(ck);
        gtk_box_append(GTK_BOX(box), ck);
    }
    g.check = gtk_check_button_new_with_label("This action cannot be undone.");
    gtk_widget_set_name(g.check, "delete-understand");
    g.error = label("Please confirm that you understand this action.", {"error", "caption"});
    gtk_widget_set_name(g.error, "delete-error");
    gtk_widget_set_visible(g.error, FALSE);
    on(g.check, "toggled", [] { gtk_widget_set_visible(g.error, FALSE); });
    gtk_box_append(GTK_BOX(box), g.check);
    gtk_box_append(GTK_BOX(box), g.error);
    GtkWidget *no = gtk_button_new_with_label("No");
    gtk_widget_set_name(no, "delete-no");
    GtkWidget *yes = gtk_button_new_with_label("Yes");
    gtk_widget_add_css_class(yes, "destructive-action");
    gtk_widget_set_name(yes, "delete-yes");
    onClick(no, [] { closeAll(true); });
    onClick(yes, [] {
        bool all = gtk_check_button_get_active(GTK_CHECK_BUTTON(g.check));
        for (GtkWidget *ck : g.sections)
            all = all && gtk_check_button_get_active(GTK_CHECK_BUTTON(ck));
        if (!all) {
            gtk_widget_set_visible(g.error, TRUE);
            return;
        }
        S().call("confirmDelete");
        closeAll(false);   // loomd now owns the pending list; the result comes back as deleteResult
    });
    gtk_box_append(GTK_BOX(box), buttonRow(no, yes));
    adw_dialog_set_child(g.confirm, box);
    on(g.confirm, "closed", [] {
        if (!g.closing) {
            g.confirm = nullptr;
            closeAll(true);   // Esc on the question is a No
        }
    });
    adw_dialog_present(g.confirm, g.main ? GTK_WIDGET(g.main) : GTK_WIDGET(app().win));
}

// --- View items --------------------------------------------------------------------------------------
std::vector<int> ticked()
{
    std::vector<int> out;
    for (GtkWidget *r = gtk_widget_get_first_child(g.itemsList); r; r = gtk_widget_get_next_sibling(r)) {
        auto *ck = static_cast<GtkWidget *>(g_object_get_data(G_OBJECT(r), "ck"));
        if (ck && gtk_check_button_get_active(GTK_CHECK_BUTTON(ck)))
            out.push_back(GPOINTER_TO_INT(g_object_get_data(G_OBJECT(r), "idx")));
    }
    return out;
}

void sendSelection()
{
    std::vector<Jv> v;
    for (int i : ticked())
        v.emplace_back(i);
    S().call("setDeleteSelection", J{{"indexes", Jv::array(v)}});
    const size_t n = v.size();
    gtk_label_set_text(GTK_LABEL(g.itemsCount), (std::to_string(n) + (n == 1 ? " item selected" : " items selected")).c_str());
}

void itemsRebuild()
{
    if (!g.items)
        return;
    clearChildren(g.itemsList);
    JsonObject *p = S().propObj("deletePreview");
    JsonArray *items = jarr(p, "items");
    size_t n = 0;
    for (guint i = 0; i < jlen(items); ++i) {
        JsonObject *it = jat(items, i);
        const bool selectable = jbool(it, "selectable", true), sel = jbool(it, "selected");
        n += sel ? 1 : 0;
        GtkWidget *row = adw_action_row_new();
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(it, "title").c_str());
        // Roon's columns: Title (with "(Track)" / "(Album)"), Artist, Source
        const std::string act = jstr(it, "action");
        std::string src = act.find("tidal") != std::string::npos || act.find("Tidal") != std::string::npos ? "TIDAL"
                        : act.find("qobuz") != std::string::npos || act.find("Qobuz") != std::string::npos ? "Qobuz"
                        : act.find("kkbox") != std::string::npos || act.find("KKBox") != std::string::npos ? "KKBOX" : "Local";
        // loomd's own columns: kindLabel ("(Track)" / "(Album)"), artist and source
        if (!jstr(it, "source").empty())
            src = jstr(it, "source");
        const std::string kindLabel = !jstr(it, "kindLabel").empty() ? jstr(it, "kindLabel") : jstr(it, "kind") == "album" ? "(Album)" : "(Track)";
        std::string sub = kindLabel + " " + (jstr(it, "artist").empty() ? jstr(it, "album") : jstr(it, "artist") + " \u00b7 " + jstr(it, "album"));
        sub += " \u00b7 " + src;
        if (!selectable && !jstr(it, "reason").empty())
            sub += (sub.empty() ? "" : " · ") + jstr(it, "reason");
        if (!sub.empty())
            adw_action_row_set_subtitle(ADW_ACTION_ROW(row), esc(sub).c_str());
        GtkWidget *ck = gtk_check_button_new();
        gtk_check_button_set_active(GTK_CHECK_BUTTON(ck), sel && selectable);
        gtk_widget_set_valign(ck, GTK_ALIGN_CENTER);
        adw_action_row_add_prefix(ADW_ACTION_ROW(row), ck);
        adw_action_row_set_activatable_widget(ADW_ACTION_ROW(row), ck);
        if (!jstr(it, "trackOid").empty()) {   // ED-057: Roon's file-info link (extended track info of that track)
            GtkWidget *fi = iconButton("dialog-information-symbolic", "File info", {"flat", "circular"});
            gtk_widget_set_valign(fi, GTK_ALIGN_CENTER);
            gtk_widget_set_name(fi, ("delete-item-file-info-" + std::to_string(jint(it, "index", int(i)))).c_str());
            const std::string toid = jstr(it, "trackOid");
            onClick(fi, [toid] { S().call("itemAction", J{{"kind", "track"}, {"oid", toid}, {"oids", Jv::strings({toid})}, {"action", "fileInfo"}, {"args", J()}}); });
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), fi);
        }
        gtk_widget_set_name(ck, ("delete-item-" + std::to_string(jint(it, "index", int(i)))).c_str());
        if (!selectable) {
            gtk_widget_set_sensitive(row, FALSE);   // greyed, with its reason
        } else {
            on(ck, "toggled", [] { sendSelection(); });
        }
        g_object_set_data(G_OBJECT(row), "ck", selectable ? ck : nullptr);
        g_object_set_data(G_OBJECT(row), "idx", GINT_TO_POINTER(int(jint(it, "index", int(i)))));
        gtk_list_box_append(GTK_LIST_BOX(g.itemsList), row);
    }
    gtk_label_set_text(GTK_LABEL(g.itemsCount), (std::to_string(n) + (n == 1 ? " item selected" : " items selected")).c_str());
}

void openItems()
{
    if (g.items)
        return;
    g.items = newDialog("View items", 480);
    adw_dialog_set_content_height(g.items, 560);
    GtkWidget *tv = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
    GtkWidget *box = vbox(sp::s);
    setMargins(box, sp::m);
    GtkWidget *bar = hbox(sp::s);
    g.itemsCount = label("", {"heading"});
    gtk_widget_set_hexpand(g.itemsCount, TRUE);
    GtkWidget *all = gtk_button_new_with_label("Select all");
    gtk_widget_add_css_class(all, "flat");
    gtk_widget_set_name(all, "delete-select-all");
    GtkWidget *none = gtk_button_new_with_label("Deselect all");
    gtk_widget_add_css_class(none, "flat");
    gtk_widget_set_name(none, "delete-deselect-all");
    gtk_box_append(GTK_BOX(bar), g.itemsCount);
    gtk_box_append(GTK_BOX(bar), all);
    gtk_box_append(GTK_BOX(bar), none);
    gtk_box_append(GTK_BOX(box), bar);
    g.itemsList = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(g.itemsList), GTK_SELECTION_NONE);
    gtk_widget_add_css_class(g.itemsList, "boxed-list");
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), g.itemsList);
    gtk_widget_set_vexpand(sw, TRUE);
    gtk_box_append(GTK_BOX(box), sw);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), box);
    adw_dialog_set_child(g.items, tv);
    auto setAll = [](bool on) {
        // one setDeleteSelection for the whole change
        for (GtkWidget *r = gtk_widget_get_first_child(g.itemsList); r; r = gtk_widget_get_next_sibling(r))
            if (auto *ck = static_cast<GtkWidget *>(g_object_get_data(G_OBJECT(r), "ck")))
                g_signal_handlers_block_matched(ck, G_SIGNAL_MATCH_ID, g_signal_lookup("toggled", GTK_TYPE_CHECK_BUTTON), 0, nullptr, nullptr, nullptr),
                    gtk_check_button_set_active(GTK_CHECK_BUTTON(ck), on),
                    g_signal_handlers_unblock_matched(ck, G_SIGNAL_MATCH_ID, g_signal_lookup("toggled", GTK_TYPE_CHECK_BUTTON), 0, nullptr, nullptr, nullptr);
        sendSelection();
    };
    onClick(all, [setAll] { setAll(true); });
    onClick(none, [setAll] { setAll(false); });
    S().watch(g.itemsList, "deletePreview", [] { itemsRebuild(); });
    on(g.items, "closed", [] { g.items = nullptr; });
    adw_dialog_present(g.items, g.main ? GTK_WIDGET(g.main) : GTK_WIDGET(app().win));
}

// --- step 1: what will be deleted -------------------------------------------------------------------
void mainUpdate()
{
    JsonObject *p = S().propObj("deletePreview");
    clearChildren(g.summary);
    const std::vector<std::string> lines = summaryLines(p);
    for (const std::string &l : lines)
        gtk_box_append(GTK_BOX(g.summary), wrappedLabel(redDeleted(l)));
    gtk_label_set_text(GTK_LABEL(g.title), jstr(p, "title").c_str());
    gtk_widget_set_visible(g.title, !jstr(p, "title").empty());
    gtk_widget_set_sensitive(g.deleteBtn, jint(p, "count", 0) > 0);
    gtk_widget_set_visible(g.viewItems, jlen(jarr(p, "items")) > 0);
}

void openMain()
{
    g.main = newDialog("Delete", 440);
    GtkWidget *box = vbox(sp::m);
    setMargins(box, sp::l);
    g.title = label("", {"heading"});
    gtk_label_set_wrap(GTK_LABEL(g.title), TRUE);
    gtk_label_set_xalign(GTK_LABEL(g.title), 0);
    gtk_label_set_max_width_chars(GTK_LABEL(g.title), 1);
    gtk_box_append(GTK_BOX(box), g.title);
    g.summary = vbox(sp::s);
    gtk_widget_set_name(g.summary, "delete-summary");
    gtk_box_append(GTK_BOX(box), g.summary);
    g.viewItems = gtk_button_new_with_label("View items");
    addClasses(g.viewItems, {"flat", "link-button"});
    gtk_widget_set_halign(g.viewItems, GTK_ALIGN_START);
    gtk_widget_set_name(g.viewItems, "delete-view-items");
    onClick(g.viewItems, [] { openItems(); });
    gtk_box_append(GTK_BOX(box), g.viewItems);
    GtkWidget *cancel = gtk_button_new_with_label("Cancel");
    gtk_widget_set_name(cancel, "delete-cancel");
    g.deleteBtn = gtk_button_new_with_label("Permanently delete");
    gtk_widget_add_css_class(g.deleteBtn, "destructive-action");
    gtk_widget_set_name(g.deleteBtn, "delete-permanently");
    onClick(cancel, [] { closeAll(true); });
    onClick(g.deleteBtn, [] { openConfirm(); });
    gtk_box_append(GTK_BOX(box), buttonRow(cancel, g.deleteBtn));
    adw_dialog_set_child(g.main, box);
    on(g.main, "closed", [] {
        if (!g.closing) {
            g.main = nullptr;
            closeAll(true);
        }
    });
    mainUpdate();
    adw_dialog_present(g.main, GTK_WIDGET(app().win));
}

// Streaming-only previews keep the one-step "Remove from library".
void openStreaming()
{
    JsonObject *p = S().propObj("deletePreview");
    const std::string title = jstr(p, "title");
    std::string body;
    for (const std::string &l : summaryLines(p))
        body += (body.empty() ? "" : "\n") + l;
    AdwDialog *d = adw_alert_dialog_new("Remove from library", ((title.empty() ? std::string() : "\"" + title + "\": ") + body).c_str());
    adw_alert_dialog_add_responses(ADW_ALERT_DIALOG(d), "cancel", "Cancel", "ok", "Remove", nullptr);
    adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(d), "ok", ADW_RESPONSE_DESTRUCTIVE);
    adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(d), "cancel");
    g.streaming = d;
    g_signal_connect(d, "response", cb(+[](AdwAlertDialog *, const char *resp, gpointer) {
        if (g_strcmp0(resp, "ok") == 0) {
            g.streaming = nullptr;
            S().call("confirmDelete");
        } else {
            g.streaming = nullptr;
            S().call("clearDeletePreview");
        }
    }), nullptr);
    app().present(d);
}

} // namespace

void installDeleteFlow()
{
    S().watch(nullptr, "deletePreview", [] {
        JsonObject *p = S().propObj("deletePreview");
        if (!jbool(p, "open")) {
            if (g.main || g.items || g.confirm || g.streaming)
                closeAll(false);   // loomd closed it (after confirmDelete or clearDeletePreview)
            return;
        }
        if (g.main) {
            mainUpdate();
            return;
        }
        if (g.streaming)
            return;
        if (jint(jobj(p, "counts"), "local", 0) == 0)
            openStreaming();
        else
            openMain();
    }, false);
    S().watch(nullptr, "deleteResult", [] { showResult(); }, false);
}

} // namespace loom::gtk
