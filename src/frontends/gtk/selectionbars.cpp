// What the bar's buttons do (docs/ipc-protocol.md "Selection bar"): Play, the ⋯, Roon's confirms for Remove and Delete, the Merge
// dialog (dialog_merge_performers / dialog_merge_works) and History's editor. The bar itself is selection.cpp.
#include "selection.h"
#include "spacing.h"

#include "app.h"
#include "menus.h"
#include "pages/pages.h"
#include "widgets.h"

#include <adwaita.h>

#include <algorithm>
#include <memory>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

void mergeInto(J &dst, const J &src)
{
    JsonObject *o = src.obj();
    if (!o)
        return;
    GList *members = json_object_get_members(o);
    for (GList *it = members; it; it = it->next) {
        const char *k = static_cast<const char *>(it->data);
        dst.set(k, Jv(json_node_copy(json_object_get_member(o, k))));
    }
    g_list_free(members);
}

// A confirm in Roon's words: the buttons are "DELETECANCEL" (Delete / Cancel) or "YESNO" (Yes / No).
void confirmDialog(const std::string &title, const std::string &text, const std::string &buttons, std::function<void()> yes)
{
    const bool deleteCancel = buttons == "DELETECANCEL";
    AdwDialog *d = adw_alert_dialog_new(title.c_str(), text.c_str());
    adw_alert_dialog_add_responses(ADW_ALERT_DIALOG(d), "no", deleteCancel ? "Cancel" : "No", "yes", deleteCancel ? "Delete" : "Yes", nullptr);
    adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(d), "yes", deleteCancel ? ADW_RESPONSE_DESTRUCTIVE : ADW_RESPONSE_SUGGESTED);
    adw_alert_dialog_set_default_response(ADW_ALERT_DIALOG(d), "no");
    adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(d), "no");
    g_object_set_data_full(G_OBJECT(d), "yes", new std::function<void()>(std::move(yes)), +[](gpointer p) { delete static_cast<std::function<void()> *>(p); });
    g_signal_connect(d, "response", cb(+[](AdwAlertDialog *dlg, const char *resp, gpointer) {
        if (g_strcmp0(resp, "yes") == 0)
            (*static_cast<std::function<void()> *>(g_object_get_data(G_OBJECT(dlg), "yes")))();
    }), nullptr);
    app().present(d);
}

} // namespace

void selectionPlay(Selection &sel, const std::string &how)
{
    J a{{"kind", sel.itemKind.empty() ? sel.kind : sel.itemKind}, {"how", how}};
    mergeInto(a, sel.target(true));
    S().call("playSelection", a);
}

void selectionMore(Selection &sel, GtkWidget *anchor)
{
    const std::string kind = sel.itemKind.empty() ? sel.kind : sel.itemKind;
    if (!sel.all() && sel.count() == 1) {
        // one item: that item's own menu
        const std::string id = sel.ordered().front();
        const std::string oid = sel.itemOid ? sel.itemOid(id) : id;
        J hint = sel.singleHint ? sel.singleHint(id) : J{{"context", sel.context}};
        openItemMenu(anchor, kind, oid, hint);
        return;
    }
    openSelectionMenu(anchor, kind, sel.target(true), J{{"context", sel.context}}, int(sel.count()));
}

void selectionRemove(Selection &sel, JsonObject *button)
{
    Selection *self = &sel;
    const std::vector<std::string> items = sel.ordered();
    confirmDialog(jstr(button, "confirmTitle"), jstr(button, "confirmText"), jstr(button, "buttons"), [self, items] {
        S().call("playlistRemoveItems", J{{"items", Jv::strings(items)}});
        self->setOn(false);
    });
}

void selectionDelete(Selection &sel, JsonObject *button)
{
    Selection *self = &sel;
    JsonObject *call = jobj(button, "call");
    const std::string method = jstr(call, "method");
    auto *args = new J(jobj(call, "args"));
    std::shared_ptr<J> keep(args);
    confirmDialog(jstr(button, "confirmTitle"), jstr(button, "confirmText"), jstr(button, "buttons"), [self, method, keep] {
        S().call(method, *keep);
        self->setOn(false);
    });
}

void confirmDeleteMany(const std::string &kind, int count, const J &call)
{
    const bool tags = kind == "tag";
    const std::string n = std::to_string(count);
    const std::string title = "Delete " + n + (tags ? " tags" : " playlists");
    const std::string text = "Are you sure you want to delete " + n + (tags ? " tags?" : " playlists?") + (tags ? "" : "\n\nDeleting playlists cannot be undone.");
    const std::string method = jstr(call.obj(), "method");
    auto args = std::make_shared<J>(jobj(call.obj(), "args"));
    confirmDialog(title, text, tags ? "YESNO" : "DELETECANCEL", [method, args] { S().call(method, *args); });
}

// --- Merge ---------------------------------------------------------------------------------------------------------------------------
namespace {

struct MergeDlg {
    AdwDialog *dialog = nullptr;
    GtkWidget *title = nullptr, *prompt = nullptr, *text = nullptr, *list = nullptr, *stack = nullptr;
    Selection *sel = nullptr;
    bool done = false;
};

void mergeRender(MergeDlg *m)
{
    JsonObject *info = S().propObj("mergeInfo");
    if (!info)
        return;
    if (jhas(info, "merged")) {   // loomd answered the commit
        if (jbool(info, "merged") && m->sel)
            m->sel->setOn(false);
        m->done = true;
        adw_dialog_close(m->dialog);
        return;
    }
    if (jstr(info, "kind").empty())
        return;
    adw_dialog_set_title(m->dialog, jstr(info, "title").empty() ? "Merge" : jstr(info, "title").c_str());
    gtk_label_set_text(GTK_LABEL(m->prompt), jstr(info, "prompt").c_str());
    gtk_label_set_text(GTK_LABEL(m->text), jstr(info, "text").c_str());
    if (jbool(info, "loading") || jbool(info, "saving")) {
        adw_view_stack_set_visible_child_name(ADW_VIEW_STACK(m->stack), "loading");
        return;
    }
    clearChildren(m->list);
    const bool works = jstr(info, "kind") == "work";
    JsonArray *items = jarr(info, "items");
    for (guint i = 0; i < jlen(items); ++i) {
        JsonObject *it = jat(items, i);
        const std::string oid = jstr(it, "oid");
        GtkWidget *row = adw_action_row_new();
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
        const std::string name = works ? jstr(it, "title") : jstr(it, "name");
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), name.c_str());
        std::string sub;
        auto line = [&sub](const std::string &s) {
            if (s.empty())
                return;
            sub += (sub.empty() ? "" : "\n") + s;
        };
        if (works) {
            line(jstr(it, "recordings"));
            for (const auto &[key, lbl] : std::vector<std::pair<const char *, const char *>>{{"period", "Period"}, {"dates", "Date"}, {"form", "Form"}, {"instrumentation", "For"}})
                if (!jstr(it, key).empty())
                    line(std::string(lbl) + ": " + jstr(it, key));
        } else {
            line(jstr(it, "albums"));
            line(jstr(it, "compositions"));
        }
        adw_action_row_set_subtitle(ADW_ACTION_ROW(row), sub.c_str());
        adw_action_row_set_subtitle_lines(ADW_ACTION_ROW(row), 0);
        if (works)
            adw_action_row_add_prefix(ADW_ACTION_ROW(row), cover(jstr(it, "image"), 48, CoverShape::Square, "loom-composition-symbolic"));
        else
            adw_action_row_add_prefix(ADW_ACTION_ROW(row), avatar(name, jstr(it, "image"), 48));
        adw_action_row_add_suffix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name("go-next-symbolic"));
        gtk_widget_set_name(row, ("merge-row-" + std::to_string(i)).c_str());
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
        on(row, "activated", [oid] { S().call("mergeCommit", J{{"primary", oid}}); });
        gtk_list_box_append(GTK_LIST_BOX(m->list), row);
    }
    adw_view_stack_set_visible_child_name(ADW_VIEW_STACK(m->stack), "list");
}

} // namespace

void selectionMerge(Selection &sel, JsonObject *button)
{
    J a{{"kind", jstr(button, "kind")}};
    mergeInto(a, sel.target(false));
    S().call("mergeLoad", a);
    auto *m = new MergeDlg;
    m->sel = &sel;
    m->dialog = adw_dialog_new();
    adw_dialog_set_title(m->dialog, jstr(button, "label").c_str());
    adw_dialog_set_content_width(m->dialog, 520);
    adw_dialog_set_content_height(m->dialog, 640);
    GtkWidget *tv = adw_toolbar_view_new();
    GtkWidget *hb = adw_header_bar_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hb);
    GtkWidget *body = vbox(sp::m);
    setMargins(body, sp::m, sp::l, sp::l, sp::l);
    m->prompt = label("", {"heading"}, 0.0f);
    gtk_widget_set_name(m->prompt, "merge-prompt");
    m->text = label("", {"dim-label"}, 0.0f);
    gtk_label_set_wrap(GTK_LABEL(m->text), TRUE);
    gtk_label_set_wrap_mode(GTK_LABEL(m->text), PANGO_WRAP_WORD_CHAR);
    gtk_label_set_max_width_chars(GTK_LABEL(m->text), 1);
    gtk_box_append(GTK_BOX(body), m->prompt);
    gtk_box_append(GTK_BOX(body), m->text);
    m->list = boxedList();
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), m->list);
    gtk_widget_set_vexpand(sw, TRUE);
    m->stack = adw_view_stack_new();
    adw_view_stack_add_named(ADW_VIEW_STACK(m->stack), spinnerPage(), "loading");
    adw_view_stack_add_named(ADW_VIEW_STACK(m->stack), sw, "list");
    gtk_widget_set_vexpand(m->stack, TRUE);
    gtk_box_append(GTK_BOX(body), m->stack);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), body);
    adw_dialog_set_child(m->dialog, tv);
    g_object_set_data_full(G_OBJECT(m->dialog), "merge", m, +[](gpointer p) { delete static_cast<MergeDlg *>(p); });
    S().watch(m->stack, "mergeInfo", [m] { mergeRender(m); });
    on(m->dialog, "closed", [] { S().call("mergeClear"); });
    app().present(m->dialog);
}

// --- History's editor ----------------------------------------------------------------------------------------------------------------
void openHistoryEditor(Selection &sel)
{
    Selection *self = &sel;
    // the plays: their oids, or "everything except" for Select all (loomd fills `plays`)
    auto plays = std::make_shared<J>();
    if (sel.all()) {
        J t = sel.target(false);
        mergeInto(*plays, t);
    } else {
        plays->set("plays", Jv::strings(sel.ordered()));
    }
    const size_t n = sel.count();
    const std::string noun = n == 1 ? "1 play" : std::to_string(n) + " plays";
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, "History editor");
    adw_dialog_set_content_width(d, 460);
    GtkWidget *tv = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
    GtkWidget *page = adw_preferences_page_new();
    GtkWidget *head = adw_preferences_group_new();
    adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(head), ("Editing " + noun).c_str());
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(head));

    GtkWidget *move = adw_preferences_group_new();
    adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(move), "Move plays");
    adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(move), "Move plays to another profile.");
    JsonArray *profiles = S().propArr("profiles");
    int others = 0;
    for (guint i = 0; i < jlen(profiles); ++i) {
        JsonObject *p = jat(profiles, i);
        if (jstr(p, "id") == S().propStr("profileId"))
            continue;
        ++others;
        GtkWidget *row = adw_action_row_new();
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(p, "name").c_str());
        adw_action_row_add_prefix(ADW_ACTION_ROW(row), avatar(jstr(p, "name"), "", 32));
        adw_action_row_add_suffix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name("go-next-symbolic"));
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
        gtk_widget_set_name(row, ("history-move-" + jstr(p, "oid")).c_str());
        const std::string profile = jstr(p, "oid");
        on(row, "activated", [d, self, plays, profile, noun, n] {
            J a(plays->obj());
            a.set("profile", profile);
            S().call("historyMove", a);
            app().toast(n == 1 ? "Moved 1 play" : "Moved " + std::to_string(n) + " plays");
            adw_dialog_close(d);
            self->setOn(false);
        });
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(move), row);
    }
    if (others == 0)
        adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(move), "Move plays to another profile. There is no other profile here.");
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(move));

    GtkWidget *del = adw_preferences_group_new();
    adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(del), "Delete plays");
    adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(del), "Remove plays from your history.");
    GtkWidget *delRow = adw_action_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(delRow), "Delete plays");
    adw_action_row_add_prefix(ADW_ACTION_ROW(delRow), gtk_image_new_from_icon_name("user-trash-symbolic"));
    gtk_widget_add_css_class(delRow, "error");
    gtk_widget_set_name(delRow, "history-delete");
    gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(delRow), TRUE);
    on(delRow, "activated", [d, self, plays, n] {
        const std::string text = n == 1 ? "Are you sure you want to remove 1 item from your play history?"
                                        : "Are you sure you want to remove " + std::to_string(n) + " items from your play history?";
        AdwDialog *c = adw_alert_dialog_new("Delete history", text.c_str());
        adw_alert_dialog_add_responses(ADW_ALERT_DIALOG(c), "cancel", "Cancel", "delete", "Delete plays", nullptr);
        adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(c), "delete", ADW_RESPONSE_DESTRUCTIVE);
        adw_alert_dialog_set_default_response(ADW_ALERT_DIALOG(c), "cancel");
        adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(c), "cancel");
        struct Ctx {
            AdwDialog *editor;
            Selection *sel;
            std::shared_ptr<J> plays;
        };
        g_object_set_data_full(G_OBJECT(c), "ctx", new Ctx{d, self, plays}, +[](gpointer p) { delete static_cast<Ctx *>(p); });
        g_signal_connect(c, "response", cb(+[](AdwAlertDialog *dlg, const char *resp, gpointer) {
            if (g_strcmp0(resp, "delete") != 0)
                return;
            auto *ctx = static_cast<Ctx *>(g_object_get_data(G_OBJECT(dlg), "ctx"));
            S().call("historyDelete", *ctx->plays);
            adw_dialog_close(ctx->editor);
            ctx->sel->setOn(false);
        }), nullptr);
        app().present(c);
    });
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(del), delRow);
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(del));
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), page);
    adw_dialog_set_child(d, tv);
    app().present(d);
}

} // namespace loom::gtk
