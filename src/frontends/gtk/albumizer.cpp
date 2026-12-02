// Roon's track grouping editor (win_albumizer, ED-151) with its dialogs: add tracks (ED-152), find missing tracks (ED-153),
// merge discs (ED-154), move tracks (ED-155), confirm fix duplicates (ED-156) and the renumber warning (ED-157), over the
// `albumizer` prop. Opened from "Missing or extra tracks" (ED-065), "Merge albums" (ED-066) and "Group tracks" (ED-094).
//
// Declared in wizards.h:  void openAlbumizer(const std::vector<std::string> &albumOids, const std::vector<std::string> &trackOids);
//
// Calls: albumizerStart {albums} | {tracks} (on open), albumizerSelectDisc {disc}, albumizerOrganize, albumizerSortDiscs,
// albumizerSortTracks {disc}, albumizerRenumberDiscs, albumizerRenumberTracks {disc}, albumizerMoveDisc {from, to},
// albumizerMoveTrack {disc, from, to}, albumizerSetDisc {disc, mediaNumber}, albumizerSetTrack {track, trackNumber},
// albumizerMergeDiscs {discs, to}, albumizerMoveTracks {tracks, to}, albumizerRemoveDiscs {discs}, albumizerRemoveTracks {tracks},
// albumizerRevert, albumizerFindMissing {text}, albumizerAddTracks {tracks, mediaNumber?}, albumizerSave {renumber? | confirmDuplicates?},
// albumizerClear (when the dialog closes).
#include "app.h"
#include "spacing.h"
#include "store.h"
#include "widgets.h"
#include "wizards.h"
#include "menus.h"

#include <adwaita.h>

#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

AdwDialog *g_main = nullptr;   // one editor at a time (they share the one `albumizer` prop)
AdwDialog *g_find = nullptr;

GtkWidget *named(GtkWidget *w, const std::string &name)
{
    gtk_widget_set_name(w, name.c_str());
    return w;
}

std::string cnt(int n, const char *one, const char *many) { return std::to_string(n) + " " + (n == 1 ? one : many); }

GtkWidget *parentWidget()
{
    if (g_find)
        return GTK_WIDGET(g_find);
    if (g_main)
        return GTK_WIDGET(g_main);
    return app().win ? GTK_WIDGET(app().win) : nullptr;
}

JsonArray *discsOf(JsonObject *p) { return jarr(p, "discs"); }

JsonObject *currentDisc(JsonObject *p)
{
    JsonArray *d = discsOf(p);
    const gint64 cur = jint(p, "currentDisc");
    for (guint i = 0; i < jlen(d); i++)
        if (jint(jat(d, i), "mediaNumber") == cur)
            return jat(d, i);
    return nullptr;
}

Jv intArray(const std::vector<int> &v)
{
    std::vector<Jv> items;
    for (int i : v)
        items.emplace_back(i);
    return Jv::array(items);
}

// --- alerts ----------------------------------------------------------------------------------------

struct Resp {
    const char *id;
    const char *label;
    AdwResponseAppearance appearance;
};

AdwDialog *alertDialog(const std::string &title, const std::string &body, std::initializer_list<Resp> responses, const char *def,
                       const char *close, std::function<void(const std::string &)> onResponse, GtkWidget *extra = nullptr)
{
    AdwDialog *d = adw_alert_dialog_new(title.c_str(), body.empty() ? nullptr : body.c_str());
    if (extra)
        adw_alert_dialog_set_extra_child(ADW_ALERT_DIALOG(d), extra);
    for (const Resp &r : responses) {
        adw_alert_dialog_add_response(ADW_ALERT_DIALOG(d), r.id, r.label);
        adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(d), r.id, r.appearance);
    }
    if (def)
        adw_alert_dialog_set_default_response(ADW_ALERT_DIALOG(d), def);
    adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(d), close);
    auto *f = new std::function<void(const std::string &)>(std::move(onResponse));
    g_signal_connect_data(d, "response", cb(+[](AdwAlertDialog *, const char *r, gpointer ud) {
        (*static_cast<std::function<void(const std::string &)> *>(ud))(r);
    }), f, +[](gpointer p, GClosure *) { delete static_cast<std::function<void(const std::string &)> *>(p); }, GConnectFlags(0));
    adw_dialog_present(d, parentWidget());
    return d;
}

// Roon's confirms: "No" / "Yes".
void ask(const std::string &title, const std::string &body, bool destructive, std::function<void()> yes)
{
    alertDialog(title, body, {{"no", "No", ADW_RESPONSE_DEFAULT}, {"yes", "Yes", destructive ? ADW_RESPONSE_DESTRUCTIVE : ADW_RESPONSE_SUGGESTED}},
                "no", "no", [yes = std::move(yes)](const std::string &r) {
                    if (r == "yes")
                        yes();
                });
}

// A scrolled column for an alert's extra child.
GtkWidget *scrolled(GtkWidget *content, int maxHeight)
{
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(sw), TRUE);
    gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(sw), maxHeight);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), content);
    return sw;
}

GtkWidget *boxedList()
{
    GtkWidget *l = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(l), GTK_SELECTION_NONE);
    addClasses(l, {"boxed-list"});
    return l;
}

GtkWidget *spin(const std::string &name, int value, const char *tooltip)
{
    GtkWidget *s = gtk_spin_button_new_with_range(1, 9999, 1);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(s), value);
    gtk_widget_set_valign(s, GTK_ALIGN_CENTER);
    gtk_widget_set_tooltip_text(s, tooltip);
    named(s, name);
    return s;
}

// --- radio choices (merge, move, add) ---------------------------------------------------------------

struct Choice {
    std::string text;
    int disc = 0;              // the disc it names; 0 = none (keep) ; -1 = a new disc (see spin)
    GtkWidget *check = nullptr;
    GtkWidget *spin = nullptr;
};

GtkWidget *choiceList(std::vector<Choice> &choices, const std::string &prefix)
{
    GtkWidget *list = boxedList();
    GtkWidget *first = nullptr;
    for (size_t i = 0; i < choices.size(); i++) {
        Choice &c = choices[i];
        GtkWidget *row = adw_action_row_new();
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), c.text.c_str());
        c.check = gtk_check_button_new();
        named(c.check, prefix + "-choice-" + std::to_string(i));
        if (first)
            gtk_check_button_set_group(GTK_CHECK_BUTTON(c.check), GTK_CHECK_BUTTON(first));
        else
            first = c.check;
        adw_action_row_add_prefix(ADW_ACTION_ROW(row), c.check);
        adw_action_row_set_activatable_widget(ADW_ACTION_ROW(row), c.check);
        if (c.disc == -1) {
            GtkWidget *check = c.check;
            c.spin = spin(prefix + "-new-disc", 1, "Disc");
            on(c.spin, "value-changed", [check] { gtk_check_button_set_active(GTK_CHECK_BUTTON(check), TRUE); });
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), c.spin);
        }
        gtk_list_box_append(GTK_LIST_BOX(list), row);
    }
    if (first)
        gtk_check_button_set_active(GTK_CHECK_BUTTON(first), TRUE);
    return list;
}

// The chosen disc number: 0 for "keep", else the disc or the new disc's number.
int choiceDisc(const std::vector<Choice> &choices)
{
    for (const Choice &c : choices)
        if (gtk_check_button_get_active(GTK_CHECK_BUTTON(c.check)))
            return c.disc == -1 ? gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(c.spin)) : c.disc;
    return 0;
}

int maxDisc(JsonObject *p)
{
    int m = 0;
    JsonArray *d = discsOf(p);
    for (guint i = 0; i < jlen(d); i++)
        m = std::max(m, int(jint(jat(d, i), "mediaNumber")));
    return m;
}

// --- the dialogs ---------------------------------------------------------------------------------------

// ED-154. discs: the media numbers to merge.
void openMerge(const std::vector<int> &discs)
{
    JsonObject *p = S().propObj("albumizer");
    int tracks = 0;
    for (guint i = 0; i < jlen(discsOf(p)); i++)
        for (int n : discs)
            if (jint(jat(discsOf(p), i), "mediaNumber") == n)
                tracks += int(jint(jat(discsOf(p), i), "trackCount"));
    auto choices = std::make_shared<std::vector<Choice>>();
    for (guint i = 0; i < jlen(discsOf(p)); i++) {
        JsonObject *d = jat(discsOf(p), i);
        choices->push_back({jstr(d, "title"), int(jint(d, "mediaNumber"))});
    }
    // The first selected disc is the default target.
    GtkWidget *list = choiceList(*choices, "albumizer-merge");
    for (Choice &c : *choices)
        if (!discs.empty() && c.disc == discs.front())
            gtk_check_button_set_active(GTK_CHECK_BUTTON(c.check), TRUE);
    alertDialog("Merge discs", tracks == 1 ? "1 track will be merged into:" : cnt(tracks, "track", "tracks") + " will be merged into:",
                {{"cancel", "Cancel", ADW_RESPONSE_DEFAULT}, {"merge", "Merge discs", ADW_RESPONSE_SUGGESTED}}, "merge", "cancel",
                [choices, discs](const std::string &r) {
                    if (r == "merge")
                        S().call("albumizerMergeDiscs", J{{"discs", intArray(discs)}, {"to", choiceDisc(*choices)}});
                }, scrolled(list, 260));
}

// ED-155. tracks: the selected tracks' oids on `fromDisc`.
void openMove(const std::vector<std::string> &tracks, int fromDisc)
{
    JsonObject *p = S().propObj("albumizer");
    auto choices = std::make_shared<std::vector<Choice>>();
    for (guint i = 0; i < jlen(discsOf(p)); i++) {
        JsonObject *d = jat(discsOf(p), i);
        if (jint(d, "mediaNumber") != fromDisc)
            choices->push_back({"Move to " + std::string("disc ") + std::to_string(jint(d, "mediaNumber")), int(jint(d, "mediaNumber"))});
    }
    choices->push_back({"Move tracks to new disc", -1});
    GtkWidget *col = vbox(sp::m);
    GtkWidget *titles = vbox(sp::xs);
    const std::set<std::string> want(tracks.begin(), tracks.end());
    for (guint i = 0; i < jlen(discsOf(p)); i++) {
        JsonArray *ts = jarr(jat(discsOf(p), i), "tracks");
        for (guint k = 0; k < jlen(ts); k++)
            if (want.count(jstr(jat(ts, k), "oid"))) {
                GtkWidget *l = label(jstr(jat(ts, k), "title"), {"dim-label"});
                gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
                gtk_box_append(GTK_BOX(titles), l);
            }
    }
    gtk_box_append(GTK_BOX(col), titles);
    GtkWidget *list = choiceList(*choices, "albumizer-move");
    for (Choice &c : *choices)
        if (c.spin)
            gtk_spin_button_set_value(GTK_SPIN_BUTTON(c.spin), maxDisc(p) + 1);
    gtk_box_append(GTK_BOX(col), list);
    const int n = int(tracks.size());
    const std::string moveLabel = "Move " + cnt(n, "track", "tracks");
    alertDialog("Move to disc", n == 1 ? "1 track will be moved:" : cnt(n, "track", "tracks") + " will be moved:",
                {{"cancel", "Cancel", ADW_RESPONSE_DEFAULT}, {"move", moveLabel.c_str(), ADW_RESPONSE_SUGGESTED}}, "move", "cancel",
                [choices, tracks](const std::string &r) {
                    if (r == "move")
                        S().call("albumizerMoveTracks", J{{"tracks", Jv::strings(tracks)}, {"to", choiceDisc(*choices)}});
                }, scrolled(col, 320));
}

// ED-152.
void openAdd(const std::vector<std::string> &tracks)
{
    JsonObject *p = S().propObj("albumizer");
    auto choices = std::make_shared<std::vector<Choice>>();
    choices->push_back({"Keep original disc numbers", 0});
    for (guint i = 0; i < jlen(discsOf(p)); i++) {
        JsonObject *d = jat(discsOf(p), i);
        choices->push_back({"Add tracks to disc " + std::to_string(jint(d, "mediaNumber")), int(jint(d, "mediaNumber"))});
    }
    choices->push_back({"Add tracks to new disc", -1});
    GtkWidget *list = choiceList(*choices, "albumizer-add");
    for (Choice &c : *choices)
        if (c.spin)
            gtk_spin_button_set_value(GTK_SPIN_BUTTON(c.spin), maxDisc(p) + 1);
    const std::string addLabel = "Add " + cnt(int(tracks.size()), "track", "tracks");
    alertDialog("Add tracks", "", {{"cancel", "Cancel", ADW_RESPONSE_DEFAULT}, {"add", addLabel.c_str(), ADW_RESPONSE_SUGGESTED}}, "add",
                "cancel", [choices, tracks](const std::string &r) {
                    if (r != "add")
                        return;
                    J args{{"tracks", Jv::strings(tracks)}};
                    const int to = choiceDisc(*choices);
                    if (to > 0)
                        args.set("mediaNumber", to);
                    S().call("albumizerAddTracks", args);
                    if (g_find)
                        adw_dialog_close(g_find);
                }, scrolled(list, 320));
}

// ED-153.
struct Find {
    AdwDialog *dlg = nullptr;
    GtkWidget *entry = nullptr, *list = nullptr, *count = nullptr, *spinner = nullptr, *add = nullptr;
    std::set<std::string> sel;
    std::vector<std::string> shown;
};

void updateFindButton(Find *f)
{
    std::vector<std::string> keep;
    for (const std::string &t : f->shown)
        if (f->sel.count(t))
            keep.push_back(t);
    const int n = int(keep.size());
    gtk_widget_set_sensitive(f->add, n > 0);
    gtk_button_set_label(GTK_BUTTON(f->add), ("Add " + cnt(n > 0 ? n : 0, "track", "tracks") + " to album").c_str());
    if (n == 0)
        gtk_button_set_label(GTK_BUTTON(f->add), "Add tracks to album");
}

void renderFind(Find *f)
{
    JsonObject *p = S().propObj("albumizer");
    JsonObject *fm = jobj(p, "findMissing");
    gtk_widget_set_visible(f->spinner, jbool(fm, "loading"));
    const std::string count = jstr(fm, "countText");
    gtk_label_set_text(GTK_LABEL(f->count), count.c_str());
    gtk_widget_set_visible(f->count, !count.empty());
    clearChildren(f->list);
    f->shown.clear();
    JsonArray *rows = jarr(fm, "results");
    std::set<std::string> present;
    for (guint i = 0; i < jlen(rows); i++) {
        JsonObject *r = jat(rows, i);
        const std::string track = jstr(r, "track");
        present.insert(track);
        f->shown.push_back(track);
        GtkWidget *row = adw_action_row_new();
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(r, "title").c_str());
        std::string sub = jstr(r, "album");
        if (!jstr(r, "artist").empty())
            sub += std::string(sub.empty() ? "" : "\n") + jstr(r, "artist");
        adw_action_row_set_subtitle(ADW_ACTION_ROW(row), sub.c_str());
        adw_action_row_set_subtitle_lines(ADW_ACTION_ROW(row), 2);
        GtkWidget *check = gtk_check_button_new();
        named(check, "albumizer-find-check-" + track);
        gtk_check_button_set_active(GTK_CHECK_BUTTON(check), f->sel.count(track) > 0);
        on(check, "toggled", [f, check, track] {
            if (gtk_check_button_get_active(GTK_CHECK_BUTTON(check)))
                f->sel.insert(track);
            else
                f->sel.erase(track);
            updateFindButton(f);
        });
        adw_action_row_add_prefix(ADW_ACTION_ROW(row), check);
        adw_action_row_set_activatable_widget(ADW_ACTION_ROW(row), check);
        GtkWidget *num = label(jstr(r, "number"), {"dim-label", "numeric"});
        gtk_widget_set_tooltip_text(num, "#");
        adw_action_row_add_suffix(ADW_ACTION_ROW(row), num);
        gtk_widget_set_tooltip_text(row, jstr(r, "path").c_str());
        named(row, "albumizer-find-row-" + track);
        gtk_list_box_append(GTK_LIST_BOX(f->list), row);
    }
    for (auto it = f->sel.begin(); it != f->sel.end();)
        it = present.count(*it) ? std::next(it) : f->sel.erase(it);
    updateFindButton(f);
}

void openFind()
{
    if (g_find)
        return;
    auto *f = new Find();
    AdwDialog *d = adw_dialog_new();
    f->dlg = d;
    g_find = d;
    adw_dialog_set_title(d, "Find missing tracks");
    adw_dialog_set_content_width(d, 640);
    adw_dialog_set_content_height(d, 600);
    g_object_set_data_full(G_OBJECT(d), "find", f, +[](gpointer p) { delete static_cast<Find *>(p); });

    GtkWidget *view = adw_toolbar_view_new();
    GtkWidget *header = adw_header_bar_new();
    adw_header_bar_set_show_start_title_buttons(ADW_HEADER_BAR(header), FALSE);
    adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(header), FALSE);
    adw_header_bar_set_title_widget(ADW_HEADER_BAR(header), adw_window_title_new("Find missing tracks", ""));
    GtkWidget *cancel = named(gtk_button_new_with_label("Cancel"), "albumizer-find-cancel");
    onClick(cancel, [d] { adw_dialog_close(d); });
    adw_header_bar_pack_start(ADW_HEADER_BAR(header), cancel);
    f->add = named(gtk_button_new_with_label("Add tracks to album"), "albumizer-find-add");
    addClasses(f->add, {"suggested-action"});
    gtk_widget_set_sensitive(f->add, FALSE);
    onClick(f->add, [f] {
        std::vector<std::string> picked;
        for (const std::string &t : f->shown)
            if (f->sel.count(t))
                picked.push_back(t);
        if (!picked.empty())
            openAdd(picked);
    });
    adw_header_bar_pack_end(ADW_HEADER_BAR(header), f->add);
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(view), header);

    GtkWidget *col = vbox(sp::m);
    setMargins(col, sp::m, sp::l, sp::l, sp::l);
    GtkWidget *intro = label("Search tracks in your library by file name, artist, album, and track tags. This search can take a few seconds, so please be patient.",
                             {"dim-label"});
    gtk_label_set_wrap(GTK_LABEL(intro), TRUE);
    gtk_box_append(GTK_BOX(col), intro);
    f->entry = named(gtk_search_entry_new(), "albumizer-find-entry");
    gtk_search_entry_set_placeholder_text(GTK_SEARCH_ENTRY(f->entry), "Search for tracks in your library");
    gtk_accessible_update_property(GTK_ACCESSIBLE(f->entry), GTK_ACCESSIBLE_PROPERTY_LABEL, "Search for tracks in your library", -1);
    JsonObject *old = jobj(S().propObj("albumizer"), "findMissing");
    if (!jstr(old, "text").empty())
        gtk_editable_set_text(GTK_EDITABLE(f->entry), jstr(old, "text").c_str());
    GtkWidget *entry = f->entry;
    on(entry, "activate", [entry] {
        const std::string text = gtk_editable_get_text(GTK_EDITABLE(entry));
        if (!text.empty())
            S().call("albumizerFindMissing", J{{"text", text}});
    });
    gtk_box_append(GTK_BOX(col), f->entry);
    GtkWidget *status = hbox(sp::s);
    f->spinner = adw_spinner_new();
    gtk_widget_set_size_request(f->spinner, 16, 16);
    gtk_widget_set_visible(f->spinner, FALSE);
    gtk_box_append(GTK_BOX(status), f->spinner);
    f->count = label("", {"dim-label"});
    gtk_label_set_wrap(GTK_LABEL(f->count), TRUE);
    gtk_box_append(GTK_BOX(status), f->count);
    gtk_box_append(GTK_BOX(col), status);
    f->list = named(boxedList(), "albumizer-find-results");
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_vexpand(sw, TRUE);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), f->list);
    gtk_box_append(GTK_BOX(col), sw);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(view), col);
    adw_dialog_set_child(d, view);
    adw_dialog_set_focus(d, f->entry);

    S().watch(d, "albumizer", [f] { renderFind(f); });
    on(d, "closed", [d] {
        if (g_find == d)
            g_find = nullptr;
    });
    adw_dialog_present(d, g_main ? GTK_WIDGET(g_main) : nullptr);
}

// --- the editor ------------------------------------------------------------------------------------------

struct Ed {
    AdwDialog *dlg = nullptr;
    GtkWidget *stack = nullptr, *split = nullptr, *discList = nullptr, *trackList = nullptr, *discScroll = nullptr, *trackScroll = nullptr;
    AdwNavigationPage *trackPage = nullptr;
    GtkWidget *save = nullptr, *summary = nullptr, *warning = nullptr, *revert = nullptr;
    GtkWidget *bRenumD = nullptr, *bSortD = nullptr, *bMerge = nullptr, *bDelD = nullptr, *bFind = nullptr;
    GtkWidget *bRenumT = nullptr, *bSortT = nullptr, *bMove = nullptr, *bDelT = nullptr;
    std::set<int> selDiscs;              // the user's selection lives here, not in the widgets
    std::set<std::string> selTracks;
    bool armed = false, shownFix = false, shownSave = false, closing = false;
};

std::vector<int> selectedDiscs(Ed *e, JsonObject *p)
{
    std::vector<int> out;
    for (guint i = 0; i < jlen(discsOf(p)); i++) {
        const int n = int(jint(jat(discsOf(p), i), "mediaNumber"));
        if (e->selDiscs.count(n))
            out.push_back(n);
    }
    return out;
}

std::vector<std::string> selectedTracks(Ed *e, JsonObject *p)
{
    std::vector<std::string> out;
    JsonArray *ts = jarr(currentDisc(p), "tracks");
    for (guint i = 0; i < jlen(ts); i++) {
        const std::string oid = jstr(jat(ts, i), "oid");
        if (e->selTracks.count(oid))
            out.push_back(oid);
    }
    return out;
}

void updateButtons(Ed *e)
{
    JsonObject *p = S().propObj("albumizer");
    JsonObject *cur = currentDisc(p);
    const bool idle = !jbool(p, "saving");
    gtk_widget_set_sensitive(e->bRenumD, idle && jbool(p, "canRenumberDiscs"));
    gtk_widget_set_sensitive(e->bSortD, idle && jbool(p, "canSortDiscs"));
    gtk_widget_set_sensitive(e->bMerge, idle && jlen(discsOf(p)) >= 2 && !selectedDiscs(e, p).empty());
    gtk_widget_set_sensitive(e->bDelD, idle && !selectedDiscs(e, p).empty());
    gtk_widget_set_sensitive(e->bFind, idle && jbool(p, "supportsFileSearch"));
    gtk_widget_set_sensitive(e->bRenumT, idle && cur && jbool(cur, "canRenumberTracks"));
    gtk_widget_set_sensitive(e->bSortT, idle && cur && jbool(cur, "canSortTracks"));
    gtk_widget_set_sensitive(e->bMove, idle && !selectedTracks(e, p).empty());
    gtk_widget_set_sensitive(e->bDelT, idle && !selectedTracks(e, p).empty());
    gtk_widget_set_sensitive(e->revert, idle && jbool(p, "isEdited"));
}

// --- drag and drop (the handle drags, the row takes the drop) ------------------------------------------------

struct DropData {
    std::function<void(int)> fn;
};

void dragRow(GtkWidget *row, GtkWidget *handle, bool track, int index, std::function<void(int from)> onDrop)
{
    GtkDragSource *src = gtk_drag_source_new();
    gtk_drag_source_set_actions(src, GDK_ACTION_MOVE);
    // Discs drag as an int, tracks as a uint, so a track can never land on a disc row.
    g_signal_connect(src, "prepare", cb(+[](GtkDragSource *, double, double, gpointer ud) -> GdkContentProvider * {
        const intptr_t v = reinterpret_cast<intptr_t>(ud);
        return v < 0 ? gdk_content_provider_new_typed(G_TYPE_UINT, guint(-v - 1)) : gdk_content_provider_new_typed(G_TYPE_INT, int(v));
    }), reinterpret_cast<gpointer>(track ? intptr_t(-index - 1) : intptr_t(index)));
    gtk_widget_add_controller(handle, GTK_EVENT_CONTROLLER(src));
    GtkDropTarget *dt = gtk_drop_target_new(track ? G_TYPE_UINT : G_TYPE_INT, GDK_ACTION_MOVE);
    g_signal_connect_data(dt, "drop", cb(+[](GtkDropTarget *, const GValue *v, double, double, gpointer ud) -> gboolean {
        static_cast<DropData *>(ud)->fn(G_VALUE_HOLDS_UINT(v) ? int(g_value_get_uint(v)) : g_value_get_int(v));
        return TRUE;
    }), new DropData{std::move(onDrop)}, +[](gpointer p, GClosure *) { delete static_cast<DropData *>(p); }, GConnectFlags(0));
    gtk_widget_add_controller(row, GTK_EVENT_CONTROLLER(dt));
}

GtkWidget *handle(const std::string &name)
{
    GtkWidget *h = gtk_image_new_from_icon_name("list-drag-handle-symbolic");
    gtk_widget_set_valign(h, GTK_ALIGN_CENTER);
    addClasses(h, {"dim-label"});
    gtk_widget_set_tooltip_text(h, "Drag to reorder");
    gtk_widget_set_cursor_from_name(h, "grab");
    named(h, name);
    return h;
}

// --- rows --------------------------------------------------------------------------------------------------

GtkWidget *discRow(Ed *e, JsonObject *d, int index)
{
    const int media = int(jint(d, "mediaNumber"));
    GtkWidget *row = adw_action_row_new();
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(d, "title").c_str());
    std::string sub = cnt(int(jint(d, "trackCount")), "track", "tracks") + ", " + fmtTime(jnum(d, "lengthSeconds"));
    JsonArray *marks = jarr(d, "markers");
    for (guint i = 0; i < jlen(marks); i++)
        sub += "\n" + jstrAt(marks, i);
    adw_action_row_set_subtitle(ADW_ACTION_ROW(row), sub.c_str());
    adw_action_row_set_subtitle_lines(ADW_ACTION_ROW(row), 8);
    GtkWidget *check = named(gtk_check_button_new(), "albumizer-disc-check-" + std::to_string(media));
    gtk_check_button_set_active(GTK_CHECK_BUTTON(check), e->selDiscs.count(media) > 0);
    gtk_widget_set_tooltip_text(check, "Select disc");
    on(check, "toggled", [e, check, media] {
        if (gtk_check_button_get_active(GTK_CHECK_BUTTON(check)))
            e->selDiscs.insert(media);
        else
            e->selDiscs.erase(media);
        updateButtons(e);
    });
    adw_action_row_add_prefix(ADW_ACTION_ROW(row), check);
    GtkWidget *num = spin("albumizer-disc-number-" + std::to_string(media), media, "Disc");
    GtkWidget *numW = num;
    on(num, "value-changed", [numW, media] {
        const int v = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(numW));
        if (v != media)
            S().call("albumizerSetDisc", J{{"disc", media}, {"mediaNumber", v}});
    });
    adw_action_row_add_suffix(ADW_ACTION_ROW(row), num);
    GtkWidget *h = handle("albumizer-disc-handle-" + std::to_string(media));
    adw_action_row_add_suffix(ADW_ACTION_ROW(row), h);
    dragRow(row, h, false, index, [index](int from) {
        if (from != index)
            S().call("albumizerMoveDisc", J{{"from", from}, {"to", index}});
    });
    gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
    if (jbool(d, "current"))
        addClasses(row, {"accent"});
    on(row, "activated", [e, media] {
        S().call("albumizerSelectDisc", J{{"disc", media}});
        adw_navigation_split_view_set_show_content(ADW_NAVIGATION_SPLIT_VIEW(e->split), TRUE);
    });
    named(row, "albumizer-disc-" + std::to_string(media));
    return row;
}

void showFileInfo(const std::string &title, const std::string &path)
{
    alertDialog("File information", title + "\n\n" + path, {{"ok", "OK", ADW_RESPONSE_DEFAULT}}, "ok", "ok", [](const std::string &) {});
}

GtkWidget *trackRow(Ed *e, JsonObject *t, int disc, int index)
{
    const std::string oid = jstr(t, "oid");
    GtkWidget *row = adw_action_row_new();
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(t, "title").c_str());
    std::string sub = jstr(t, "artist");
    if (!jstr(t, "album").empty())
        sub += std::string(sub.empty() ? "" : " - ") + jstr(t, "album");
    sub += std::string(sub.empty() ? "" : "\n") + "Disc " + std::to_string(jint(t, "mediaNumber")) + ", Track " +
           std::to_string(jint(t, "trackNumber")) + ", " + jstr(t, "duration");
    adw_action_row_set_subtitle(ADW_ACTION_ROW(row), sub.c_str());
    adw_action_row_set_subtitle_lines(ADW_ACTION_ROW(row), 3);
    GtkWidget *check = named(gtk_check_button_new(), "albumizer-track-check-" + oid);
    gtk_check_button_set_active(GTK_CHECK_BUTTON(check), e->selTracks.count(oid) > 0);
    gtk_widget_set_tooltip_text(check, "Select track");
    on(check, "toggled", [e, check, oid] {
        if (gtk_check_button_get_active(GTK_CHECK_BUTTON(check)))
            e->selTracks.insert(oid);
        else
            e->selTracks.erase(oid);
        updateButtons(e);
    });
    adw_action_row_add_prefix(ADW_ACTION_ROW(row), check);
    adw_action_row_set_activatable_widget(ADW_ACTION_ROW(row), check);
    if (jbool(t, "duplicate")) {
        GtkWidget *w = gtk_image_new_from_icon_name("dialog-warning-symbolic");
        gtk_widget_set_tooltip_text(w, "Has duplicates");
        adw_action_row_add_suffix(ADW_ACTION_ROW(row), w);
    }
    const int number = int(jint(t, "trackNumber"));
    GtkWidget *num = spin("albumizer-track-number-" + oid, number > 0 ? number : 1, "Track");
    GtkWidget *numW = num;
    on(num, "value-changed", [numW, oid, number] {
        const int v = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(numW));
        if (v != number)
            S().call("albumizerSetTrack", J{{"track", oid}, {"trackNumber", v}});
    });
    adw_action_row_add_suffix(ADW_ACTION_ROW(row), num);
    GtkWidget *info = iconButton("dialog-information-symbolic", "File information");
    named(info, "albumizer-track-info-" + oid);
    const std::string title = jstr(t, "title"), path = jstr(t, "path");
    if (JsonArray *ftags = jarr(t, "fileTags")) {   // Roon's row info: dialog_file_tags
        json_array_ref(ftags);
        g_object_set_data_full(G_OBJECT(info), "file-tags", ftags, +[](gpointer p) { json_array_unref(static_cast<JsonArray *>(p)); });
    }
    onClick(info, [info, title, path] {
        if (auto *ft = static_cast<JsonArray *>(g_object_get_data(G_OBJECT(info), "file-tags")))
            fileTagsDialog(path.empty() ? title : path, ft);
        else
            showFileInfo(title, path);
    });
    adw_action_row_add_suffix(ADW_ACTION_ROW(row), info);
    GtkWidget *h = handle("albumizer-track-handle-" + oid);
    adw_action_row_add_suffix(ADW_ACTION_ROW(row), h);
    dragRow(row, h, true, index, [disc, index](int from) {
        if (from != index)
            S().call("albumizerMoveTrack", J{{"disc", disc}, {"from", from}, {"to", index}});
    });
    named(row, "albumizer-track-" + oid);
    return row;
}

// Rebuilds a list without losing the scroll position.
void rebuild(GtkWidget *scroll, const std::function<void()> &fill)
{
    GtkAdjustment *adj = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(scroll));
    const double v = gtk_adjustment_get_value(adj);
    fill();
    if (v > 0) {
        struct Restore {
            GtkAdjustment *adj;
            double v;
        };
        auto *r = new Restore{GTK_ADJUSTMENT(g_object_ref(adj)), v};
        g_idle_add(+[](gpointer d) -> gboolean {
            auto *r = static_cast<Restore *>(d);
            gtk_adjustment_set_value(r->adj, r->v);
            g_object_unref(r->adj);
            delete r;
            return G_SOURCE_REMOVE;
        }, r);
    }
}

void render(Ed *e)
{
    JsonObject *p = S().propObj("albumizer");
    if (!e->armed) {
        // Wait for this session's first state (an older prop, e.g. a finished save, must not close us).
        if (!p || !(jbool(p, "loading") || jhas(p, "discs")))
            return;
        e->armed = true;
    }
    if (!p || jbool(p, "loading")) {
        gtk_stack_set_visible_child_name(GTK_STACK(e->stack), "loading");
        gtk_widget_set_sensitive(e->save, FALSE);
        return;
    }
    if (jbool(p, "saved")) {
        if (!e->closing) {
            e->closing = true;
            // Roon opens the new album here: `albumKey` is the AlbumId the album page opens by (ED-151).
            const std::string albumKey = jstr(p, "albumKey");
            adw_dialog_close(e->dlg);
            if (!albumKey.empty())
                app().openAlbum(albumKey);
        }
        return;
    }
    if (jbool(p, "failed")) {
        gtk_stack_set_visible_child_name(GTK_STACK(e->stack), "failed");
        gtk_widget_set_sensitive(e->save, FALSE);
        return;
    }
    gtk_stack_set_visible_child_name(GTK_STACK(e->stack), "content");

    // header, summary, warning
    const std::string saveLabel = jstr(p, "saveLabel");
    gtk_button_set_label(GTK_BUTTON(e->save), saveLabel.c_str());
    gtk_widget_set_tooltip_text(e->save, saveLabel.c_str());
    gtk_widget_set_sensitive(e->save, jlen(discsOf(p)) > 0 && !jbool(p, "saving"));
    gtk_label_set_text(GTK_LABEL(e->summary), jstr(p, "summary").c_str());
    gtk_widget_set_visible(e->summary, !jstr(p, "summary").empty());
    gtk_label_set_text(GTK_LABEL(e->warning), jstr(p, "warning").c_str());
    gtk_widget_set_visible(e->warning, !jstr(p, "warning").empty());

    // prune the selection to what still exists
    std::set<int> discsNow;
    for (guint i = 0; i < jlen(discsOf(p)); i++)
        discsNow.insert(int(jint(jat(discsOf(p), i), "mediaNumber")));
    for (auto it = e->selDiscs.begin(); it != e->selDiscs.end();)
        it = discsNow.count(*it) ? std::next(it) : e->selDiscs.erase(it);
    std::set<std::string> tracksNow;
    for (guint i = 0; i < jlen(discsOf(p)); i++) {
        JsonArray *ts = jarr(jat(discsOf(p), i), "tracks");
        for (guint k = 0; k < jlen(ts); k++)
            tracksNow.insert(jstr(jat(ts, k), "oid"));
    }
    for (auto it = e->selTracks.begin(); it != e->selTracks.end();)
        it = tracksNow.count(*it) ? std::next(it) : e->selTracks.erase(it);

    // discs pane
    rebuild(e->discScroll, [&] {
        clearChildren(e->discList);
        for (guint i = 0; i < jlen(discsOf(p)); i++)
            gtk_list_box_append(GTK_LIST_BOX(e->discList), discRow(e, jat(discsOf(p), i), int(i)));
    });

    // tracks pane: the current disc
    JsonObject *cur = currentDisc(p);
    const int curMedia = cur ? int(jint(cur, "mediaNumber")) : 0;
    adw_navigation_page_set_title(e->trackPage, cur ? ("Edit tracks - " + jstr(cur, "title")).c_str() : "Edit tracks");
    rebuild(e->trackScroll, [&] {
        clearChildren(e->trackList);
        JsonArray *ts = jarr(cur, "tracks");
        for (guint i = 0; i < jlen(ts); i++)
            gtk_list_box_append(GTK_LIST_BOX(e->trackList), trackRow(e, jat(ts, i), curMedia, int(i)));
    });
    updateButtons(e);

    // Roon's own prompts
    if (jobj(p, "confirmFixDuplicates")) {
        if (!e->shownFix) {
            e->shownFix = true;
            JsonObject *c = jobj(p, "confirmFixDuplicates");
            alertDialog("Organize discs", jstr(c, "text") + "\n\n" + jstr(c, "text2"),
                        {{"skip", jstr(c, "skip").c_str(), ADW_RESPONSE_DEFAULT}, {"organize", jstr(c, "organize").c_str(), ADW_RESPONSE_SUGGESTED}},
                        "organize", "skip", [](const std::string &r) {
                            if (r == "organize")
                                S().call("albumizerOrganize");
                        });
        }
    } else {
        e->shownFix = false;
    }
    if (jobj(p, "confirmSave")) {
        if (!e->shownSave) {
            e->shownSave = true;
            JsonObject *c = jobj(p, "confirmSave");
            ask(jstr(c, "title"), jstr(c, "text"), false, [] { S().call("albumizerSave", J{{"confirmDuplicates", true}}); });
        }
    } else {
        e->shownSave = false;
    }
}

// The save button: the renumber warning (ED-157) first when the order changed.
void onSave()
{
    JsonObject *p = S().propObj("albumizer");
    JsonObject *w = jobj(p, "renumberWarning");
    if (!w) {
        S().call("albumizerSave");
        return;
    }
    const std::string renum = jstr(w, "renumberAndSave").empty() ? "Re-number and save" : jstr(w, "renumberAndSave");
    alertDialog(jstr(w, "title"), jstr(w, "text"),
                {{"cancel", "Cancel", ADW_RESPONSE_DEFAULT}, {"plain", "Save", ADW_RESPONSE_DESTRUCTIVE}, {"renumber", renum.c_str(), ADW_RESPONSE_SUGGESTED}},
                "renumber", "cancel", [](const std::string &r) {
                    if (r == "renumber")
                        S().call("albumizerSave", J{{"renumber", true}});
                    else if (r == "plain")
                        S().call("albumizerSave");
                });
}

GtkWidget *toolButton(const char *icon, const char *tip, const std::string &name)
{
    GtkWidget *b = iconButton(icon, tip);
    named(b, name);
    gtk_accessible_update_property(GTK_ACCESSIBLE(b), GTK_ACCESSIBLE_PROPERTY_LABEL, tip, -1);
    return b;
}

GtkWidget *listPane(GtkWidget *list, GtkWidget *&scroll)
{
    scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_vexpand(scroll, TRUE);
    setMargins(list, sp::m, sp::m, sp::m, sp::m);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), list);
    return scroll;
}

} // namespace

void openAlbumizer(const std::vector<std::string> &albumOids, const std::vector<std::string> &trackOids)
{
    if (albumOids.empty() && trackOids.empty())
        return;
    if (albumOids.size() > 150) {
        // Roon refuses (the daemon notifies the same text); no editor opens.
        app().toast("Please try this action with 150 or fewer albums at a time.");
        S().call("albumizerStart", J{{"albums", Jv::strings(albumOids)}});
        return;
    }
    if (g_main)
        adw_dialog_close(g_main);

    auto *e = new Ed();
    AdwDialog *d = adw_dialog_new();
    e->dlg = d;
    g_main = d;
    adw_dialog_set_title(d, "Edit track grouping");
    adw_dialog_set_content_width(d, 900);
    adw_dialog_set_content_height(d, 700);
    g_object_set_data_full(G_OBJECT(d), "albumizer", e, +[](gpointer p) { delete static_cast<Ed *>(p); });

    GtkWidget *view = adw_toolbar_view_new();
    GtkWidget *header = adw_header_bar_new();
    adw_header_bar_set_show_start_title_buttons(ADW_HEADER_BAR(header), FALSE);
    adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(header), FALSE);
    adw_header_bar_set_title_widget(ADW_HEADER_BAR(header), adw_window_title_new("Edit track grouping", ""));
    GtkWidget *cancel = named(gtk_button_new_with_label("Cancel"), "albumizer-cancel");
    onClick(cancel, [d] { adw_dialog_close(d); });
    adw_header_bar_pack_start(ADW_HEADER_BAR(header), cancel);
    e->save = named(gtk_button_new_with_label("Create album"), "albumizer-save");
    addClasses(e->save, {"suggested-action"});
    gtk_widget_set_sensitive(e->save, FALSE);
    if (GtkWidget *child = gtk_button_get_child(GTK_BUTTON(e->save)); GTK_IS_LABEL(child))
        gtk_label_set_ellipsize(GTK_LABEL(child), PANGO_ELLIPSIZE_END);
    onClick(e->save, [] { onSave(); });
    adw_header_bar_pack_end(ADW_HEADER_BAR(header), e->save);
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(view), header);

    // bottom bar: the summary and Revert changes
    GtkWidget *bottom = hbox(sp::m);
    setMargins(bottom, sp::s, sp::m, sp::s, sp::m);
    e->summary = label("", {"dim-label"});
    gtk_label_set_wrap(GTK_LABEL(e->summary), TRUE);
    gtk_label_set_wrap_mode(GTK_LABEL(e->summary), PANGO_WRAP_WORD_CHAR);
    gtk_widget_set_hexpand(e->summary, TRUE);
    gtk_box_append(GTK_BOX(bottom), e->summary);
    e->revert = named(gtk_button_new_with_label("Revert changes"), "albumizer-revert");
    addClasses(e->revert, {"flat"});
    gtk_widget_set_valign(e->revert, GTK_ALIGN_CENTER);
    gtk_widget_set_sensitive(e->revert, FALSE);
    onClick(e->revert, [] {
        ask("Revert changes?", "This will revert all changes made on this screen.", true, [] { S().call("albumizerRevert"); });
    });
    gtk_box_append(GTK_BOX(bottom), e->revert);
    adw_toolbar_view_add_bottom_bar(ADW_TOOLBAR_VIEW(view), bottom);

    // discs pane (sidebar)
    AdwNavigationPage *discPage;
    {
        GtkWidget *tv = adw_toolbar_view_new();
        GtkWidget *hb = adw_header_bar_new();
        adw_header_bar_set_show_start_title_buttons(ADW_HEADER_BAR(hb), FALSE);
        adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(hb), FALSE);
        adw_header_bar_set_title_widget(ADW_HEADER_BAR(hb), adw_window_title_new("Edit discs", ""));
        e->bRenumD = toolButton("view-list-ordered-symbolic", "Re-number discs", "albumizer-renumber-discs");
        e->bSortD = toolButton("view-sort-ascending-symbolic", "Sort discs", "albumizer-sort-discs");
        e->bMerge = toolButton("view-continuous-symbolic", "Merge", "albumizer-merge");
        e->bDelD = toolButton("user-trash-symbolic", "Delete", "albumizer-delete-discs");
        e->bFind = toolButton("edit-find-symbolic", "Find missing tracks", "albumizer-find-missing");
        for (GtkWidget *b : {e->bFind, e->bDelD, e->bMerge, e->bSortD, e->bRenumD})
            adw_header_bar_pack_end(ADW_HEADER_BAR(hb), b);
        adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hb);
        e->discList = named(boxedList(), "albumizer-discs");
        adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), listPane(e->discList, e->discScroll));
        discPage = adw_navigation_page_new(tv, "Edit discs");
    }
    // tracks pane (content)
    {
        GtkWidget *tv = adw_toolbar_view_new();
        GtkWidget *hb = adw_header_bar_new();
        adw_header_bar_set_show_start_title_buttons(ADW_HEADER_BAR(hb), FALSE);
        adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(hb), FALSE);
        e->bRenumT = toolButton("view-list-ordered-symbolic", "Re-number tracks", "albumizer-renumber-tracks");
        e->bSortT = toolButton("view-sort-ascending-symbolic", "Sort tracks", "albumizer-sort-tracks");
        e->bMove = toolButton("go-jump-symbolic", "Move to disc", "albumizer-move-tracks");
        e->bDelT = toolButton("user-trash-symbolic", "Delete", "albumizer-delete-tracks");
        for (GtkWidget *b : {e->bDelT, e->bMove, e->bSortT, e->bRenumT})
            adw_header_bar_pack_end(ADW_HEADER_BAR(hb), b);
        adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hb);
        e->trackList = named(boxedList(), "albumizer-tracks");
        adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), listPane(e->trackList, e->trackScroll));
        e->trackPage = adw_navigation_page_new(tv, "Edit tracks");
    }
    e->split = adw_navigation_split_view_new();
    named(e->split, "albumizer-split");
    adw_navigation_split_view_set_sidebar(ADW_NAVIGATION_SPLIT_VIEW(e->split), discPage);
    adw_navigation_split_view_set_content(ADW_NAVIGATION_SPLIT_VIEW(e->split), e->trackPage);
    adw_navigation_split_view_set_sidebar_width_fraction(ADW_NAVIGATION_SPLIT_VIEW(e->split), 0.4);
    adw_navigation_split_view_set_min_sidebar_width(ADW_NAVIGATION_SPLIT_VIEW(e->split), 280);

    GtkWidget *bin = adw_breakpoint_bin_new();
    gtk_widget_set_size_request(bin, 300, 200);
    adw_breakpoint_bin_set_child(ADW_BREAKPOINT_BIN(bin), e->split);
    AdwBreakpoint *bp = adw_breakpoint_new(adw_breakpoint_condition_parse("max-width: 640sp"));
    GValue yes = G_VALUE_INIT;
    g_value_init(&yes, G_TYPE_BOOLEAN);
    g_value_set_boolean(&yes, TRUE);
    adw_breakpoint_add_setter(bp, G_OBJECT(e->split), "collapsed", &yes);
    g_value_unset(&yes);
    adw_breakpoint_bin_add_breakpoint(ADW_BREAKPOINT_BIN(bin), bp);

    e->warning = label("", {"warning"});
    gtk_label_set_wrap(GTK_LABEL(e->warning), TRUE);
    setMargins(e->warning, sp::s, sp::l, sp::s, sp::l);
    gtk_widget_set_visible(e->warning, FALSE);
    GtkWidget *content = vbox(0);
    gtk_box_append(GTK_BOX(content), e->warning);
    gtk_widget_set_vexpand(bin, TRUE);
    gtk_box_append(GTK_BOX(content), bin);

    e->stack = gtk_stack_new();
    gtk_stack_add_named(GTK_STACK(e->stack), spinnerPage(), "loading");
    gtk_stack_add_named(GTK_STACK(e->stack), statusPage("dialog-error-symbolic", "Track information could not be loaded."), "failed");
    gtk_stack_add_named(GTK_STACK(e->stack), content, "content");
    gtk_stack_set_visible_child_name(GTK_STACK(e->stack), "loading");
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(view), e->stack);
    adw_dialog_set_child(d, view);

    // toolbar actions
    onClick(e->bRenumD, [e] {
        JsonObject *p = S().propObj("albumizer");
        ask("Re-number discs?",
            "This will re-number the discs from 1 to " + std::to_string(jlen(discsOf(p))) + " according to the current order on the screen. Are you sure?",
            false, [] { S().call("albumizerRenumberDiscs"); });
        (void)e;
    });
    onClick(e->bSortD, [] { S().call("albumizerSortDiscs"); });
    onClick(e->bMerge, [e] {
        const std::vector<int> discs = selectedDiscs(e, S().propObj("albumizer"));
        if (!discs.empty())
            openMerge(discs);
    });
    onClick(e->bDelD, [e] {
        const std::vector<int> discs = selectedDiscs(e, S().propObj("albumizer"));
        if (discs.empty())
            return;
        const int n = int(discs.size());
        ask(n == 1 ? "Remove disc?" : "Remove discs?", "This will remove " + cnt(n, "disc", "discs") + " from this album. Are you sure?", true,
            [discs] { S().call("albumizerRemoveDiscs", J{{"discs", intArray(discs)}}); });
    });
    onClick(e->bFind, [] { openFind(); });
    onClick(e->bRenumT, [] {
        JsonObject *cur = currentDisc(S().propObj("albumizer"));
        if (!cur)
            return;
        const int media = int(jint(cur, "mediaNumber"));
        ask("Re-number tracks?",
            "This will re-number the tracks on disc " + std::to_string(media) + " from 1 to " + std::to_string(jlen(jarr(cur, "tracks"))) +
                " according to the current order on the screen. Are you sure?",
            false, [media] { S().call("albumizerRenumberTracks", J{{"disc", media}}); });
    });
    onClick(e->bSortT, [] {
        JsonObject *cur = currentDisc(S().propObj("albumizer"));
        if (cur)
            S().call("albumizerSortTracks", J{{"disc", int(jint(cur, "mediaNumber"))}});
    });
    onClick(e->bMove, [e] {
        JsonObject *p = S().propObj("albumizer");
        const std::vector<std::string> tracks = selectedTracks(e, p);
        JsonObject *cur = currentDisc(p);
        if (!tracks.empty() && cur)
            openMove(tracks, int(jint(cur, "mediaNumber")));
    });
    onClick(e->bDelT, [e] {
        const std::vector<std::string> tracks = selectedTracks(e, S().propObj("albumizer"));
        if (tracks.empty())
            return;
        const int n = int(tracks.size());
        ask(n == 1 ? "Remove track?" : "Remove tracks?", "This will remove " + cnt(n, "track", "tracks") + " from this album. Are you sure?", true,
            [tracks] { S().call("albumizerRemoveTracks", J{{"tracks", Jv::strings(tracks)}}); });
    });

    S().watch(d, "albumizer", [e] { render(e); });
    on(d, "closed", [d] {
        if (g_find)
            adw_dialog_close(g_find);
        if (g_main == d)
            g_main = nullptr;
        S().call("albumizerClear");
    });

    app().present(d);
    if (!albumOids.empty())
        S().call("albumizerStart", J{{"albums", Jv::strings(albumOids)}});
    else
        S().call("albumizerStart", J{{"tracks", Jv::strings(trackOids)}});
}

} // namespace loom::gtk
