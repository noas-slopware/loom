// Roon's metadata wizard (win_metadata_wizard, album Options "Identify album", ED-064 / ED-150) and the disc identify dialog
// (dialog_identify_disc, ED-127), both over the `identify` prop.
//
// Declare in a header (namespace loom::gtk):
//     void openIdentify(const std::string &albumOid);
//     void openDiscIdentify(const std::string &albumOid, int mediaNumber, int discCount);
//
// Wizard calls: identifyStart {oid} (on open), identifySearch {album, artist}, identifyUseFileTags {on}, identifyChoose {oid},
// identifyEdition {index}, identifyMoveFile {from, to}, identifyAddRow, identifyEditRow {row, mediaNumber, trackNumber, title},
// identifySave, identifyRevertToTags, identifyBack, identifyClear (when the dialog closes).
// Disc calls: discIdentifyStart {mediaNumber} (on open), discIdentifySearch {album, artist}, discIdentifyUseFileTags {on},
// discIdentifyBack, editSave {kind: "album", oid, fields: {}, discs: [{mediaNumber, link, memberAlbumId}]} (the pick), identifyClear.
#include "app.h"
#include "spacing.h"
#include "menus.h"
#include "store.h"
#include "widgets.h"

#include <adwaita.h>

#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

// One identify dialog at a time: both flows share the one `identify` prop.
AdwDialog *g_open = nullptr;

GtkWidget *wrapText(const std::string &t, std::initializer_list<const char *> cls = {})
{
    GtkWidget *l = label(t, cls);
    gtk_label_set_wrap(GTK_LABEL(l), TRUE);
    gtk_label_set_wrap_mode(GTK_LABEL(l), PANGO_WRAP_WORD_CHAR);
    gtk_label_set_xalign(GTK_LABEL(l), 0.0f);
    return l;
}

GtkWidget *named(GtkWidget *w, const std::string &name)
{
    gtk_widget_set_name(w, name.c_str());
    return w;
}

// A scrolled page with a clamped column; returns the page and the column box.
GtkWidget *scrollPage(GtkWidget *&column)
{
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_vexpand(sw, TRUE);
    GtkWidget *clamp = adw_clamp_new();
    adw_clamp_set_maximum_size(ADW_CLAMP(clamp), 560);
    adw_clamp_set_tightening_threshold(ADW_CLAMP(clamp), 360);
    column = vbox(sp::m);
    setMargins(column, sp::m, sp::l, sp::l, sp::l);
    adw_clamp_set_child(ADW_CLAMP(clamp), column);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), clamp);
    return sw;
}

GtkWidget *loadingPage(GtkWidget *&titleLabel)
{
    GtkWidget *box = vbox(sp::l);
    gtk_widget_set_valign(box, GTK_ALIGN_CENTER);
    gtk_widget_set_halign(box, GTK_ALIGN_CENTER);
    titleLabel = label("", {"title-2"}, 0.5f);
    gtk_label_set_wrap(GTK_LABEL(titleLabel), TRUE);
    gtk_label_set_justify(GTK_LABEL(titleLabel), GTK_JUSTIFY_CENTER);
    gtk_box_append(GTK_BOX(box), titleLabel);
    GtkWidget *spin = adw_spinner_new();
    gtk_widget_set_size_request(spin, 48, 48);
    gtk_widget_set_halign(spin, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(box), spin);
    return box;
}

GtkWidget *boxedList()
{
    GtkWidget *l = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(l), GTK_SELECTION_NONE);
    addClasses(l, {"boxed-list"});
    return l;
}

std::string albumSubtitle(JsonObject *a)
{
    std::string s = jstr(a, "performedBy");
    const gint64 year = jint(a, "year");
    if (year) {
        if (!s.empty())
            s += ", ";
        s += std::to_string(year);
    }
    return s;
}

struct Mark {
    std::string key;
    GtkWidget *check;
};

// The albums of a result list: a row per album (cover, title, "artist, year"); activating one calls pick(key).
GtkWidget *albumRow(JsonObject *a, const std::string &namePrefix, const std::string &key, bool disabled, const std::string &note,
                    std::vector<Mark> *marks, std::function<void()> pick)
{
    GtkWidget *row = adw_action_row_new();
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(a, "title").c_str());
    std::string sub = albumSubtitle(a);
    if (!note.empty())
        sub += (sub.empty() ? "" : "\n") + note;
    adw_action_row_set_subtitle(ADW_ACTION_ROW(row), sub.c_str());
    adw_action_row_set_subtitle_lines(ADW_ACTION_ROW(row), 3);
    adw_action_row_add_prefix(ADW_ACTION_ROW(row), cover(jstr(a, "image"), 48));
    GtkWidget *check = gtk_image_new_from_icon_name("object-select-symbolic");
    gtk_widget_set_visible(check, FALSE);
    adw_action_row_add_suffix(ADW_ACTION_ROW(row), check);
    if (marks)
        marks->push_back({key, check});
    gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), !disabled);
    gtk_widget_set_sensitive(row, !disabled);
    named(row, namePrefix + key);
    if (!disabled)
        on(row, "activated", std::move(pick));
    return row;
}

// ===================================================================================================
// The metadata wizard
// ===================================================================================================

struct Wiz {
    std::string oid;
    AdwDialog *dlg = nullptr;
    GtkWidget *back = nullptr, *primary = nullptr, *stack = nullptr;
    GtkWidget *loadTitle = nullptr, *emptyHost = nullptr;
    // autofind page
    GtkWidget *autoHeading = nullptr, *autoList = nullptr, *autoError = nullptr, *autoManual = nullptr, *autoRevert = nullptr;
    // search page
    GtkWidget *artistRow = nullptr, *albumRowW = nullptr, *tagsRow = nullptr, *searchBtn = nullptr, *resList = nullptr,
              *resNote = nullptr, *resSpin = nullptr, *resRevert = nullptr;
    // reorder page
    GtkWidget *reBox = nullptr, *reError = nullptr, *reHost = nullptr;
    std::vector<Mark> marks;
    std::string chosen, autoSig, resSig, reSig, emptySig, page, lastAlbumHint, lastArtistHint;
    bool syncing = false, hintsSeen = false, closing = false;
    std::string primaryAction;   // "choose" | "save" | ""
};

void doSearch(Wiz *w)
{
    S().call("identifySearch", J{{"album", std::string(gtk_editable_get_text(GTK_EDITABLE(w->albumRowW)))},
                                  {"artist", std::string(gtk_editable_get_text(GTK_EDITABLE(w->artistRow)))}});
}

void markChosen(Wiz *w)
{
    for (const Mark &m : w->marks)
        gtk_widget_set_visible(m.check, m.key == w->chosen);
    if (w->primaryAction == "choose")
        gtk_widget_set_sensitive(w->primary, !w->chosen.empty());
}

void fillAlbums(Wiz *w, GtkWidget *list, JsonArray *arr, const std::string &prefix)
{
    // Drop this list's marks (they point into widgets about to be destroyed).
    std::vector<Mark> keep;
    for (const Mark &m : w->marks)
        if (gtk_widget_get_ancestor(m.check, GTK_TYPE_LIST_BOX) != list)
            keep.push_back(m);
    w->marks = keep;
    clearChildren(list);
    for (guint i = 0; i < jlen(arr); i++) {
        JsonObject *a = jat(arr, i);
        const std::string oid = jstr(a, "oid");
        gtk_list_box_append(GTK_LIST_BOX(list), albumRow(a, prefix, oid, false, "", &w->marks, [w, oid] {
            w->chosen = oid;
            markChosen(w);
        }));
    }
    markChosen(w);
}

void setEntryFromProp(Wiz *w, GtkWidget *row, const std::string &value)
{
    if (value == gtk_editable_get_text(GTK_EDITABLE(row)))
        return;
    w->syncing = true;
    gtk_editable_set_text(GTK_EDITABLE(row), value.c_str());
    w->syncing = false;
}

GtkWidget *smallEntry(const std::string &name, const std::string &placeholder, const std::string &text, int chars, bool expand)
{
    GtkWidget *e = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(e), placeholder.c_str());
    gtk_editable_set_text(GTK_EDITABLE(e), text.c_str());
    gtk_editable_set_width_chars(GTK_EDITABLE(e), chars);
    gtk_editable_set_max_width_chars(GTK_EDITABLE(e), expand ? 40 : chars);
    gtk_widget_set_hexpand(e, expand);
    named(e, name);
    return e;
}

std::string nodeText(JsonObject *o, const char *k)
{
    return jstr(o, k);   // numbers are formatted, null is ""
}

void buildReorder(Wiz *w, JsonObject *p)
{
    clearChildren(w->reHost);
    JsonArray *editions = jarr(p, "editions");
    const int n = int(jlen(editions));
    const int sel = int(jint(p, "selected"));
    JsonObject *ed = jat(editions, guint(sel));

    gtk_box_append(GTK_BOX(w->reHost), wrapText(jstr(p, "header"), {"title-3"}));

    // The edition card: release title, artist, date, labels, format, with the "x of y" stepper.
    GtkWidget *card = adw_preferences_group_new();
    GtkWidget *row = adw_action_row_new();
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(ed, "releaseTitle").c_str());
    std::string sub = jstr(ed, "performedBy");
    for (const char *k : {"releaseDate", "labels", "format"}) {
        const std::string v = jstr(ed, k);
        if (!v.empty())
            sub += (sub.empty() ? "" : "\n") + v;
    }
    adw_action_row_set_subtitle(ADW_ACTION_ROW(row), sub.c_str());
    adw_action_row_set_subtitle_lines(ADW_ACTION_ROW(row), 4);
    gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), FALSE);
    named(row, "identify-edition");
    if (n > 1) {
        GtkWidget *prev = iconButton("go-previous-symbolic", "Previous", {"flat", "circular"});
        GtkWidget *next = iconButton("go-next-symbolic", "Next", {"flat", "circular"});
        named(prev, "identify-edition-prev");
        named(next, "identify-edition-next");
        gtk_widget_set_valign(prev, GTK_ALIGN_CENTER);
        gtk_widget_set_valign(next, GTK_ALIGN_CENTER);
        onClick(prev, [sel] { S().call("identifyEdition", J{{"index", sel - 1}}); });
        onClick(next, [sel] { S().call("identifyEdition", J{{"index", sel + 1}}); });
        GtkWidget *count = label(std::to_string(sel + 1) + " of " + std::to_string(n), {"dim-label", "numeric"});
        named(count, "identify-edition-count");
        gtk_widget_set_valign(count, GTK_ALIGN_CENTER);
        adw_action_row_add_suffix(ADW_ACTION_ROW(row), prev);
        adw_action_row_add_suffix(ADW_ACTION_ROW(row), count);
        adw_action_row_add_suffix(ADW_ACTION_ROW(row), next);
    }
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(card), row);
    gtk_box_append(GTK_BOX(w->reHost), card);

    gtk_box_append(GTK_BOX(w->reHost), wrapText("Let's make sure everything is in order", {"title-3"}));
    gtk_box_append(GTK_BOX(w->reHost), wrapText("Match your files with the correct metadata track", {"dim-label"}));

    JsonArray *rows = jarr(p, "rows");
    const int count = int(jlen(rows));
    GtkWidget *list = boxedList();
    for (int i = 0; i < count; i++) {
        JsonObject *r = jat(rows, guint(i));
        JsonObject *track = jobj(r, "track");
        JsonObject *file = jobj(r, "file");
        JsonObject *edit = jobj(r, "editable");
        GtkWidget *lr = gtk_list_box_row_new();
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(lr), FALSE);
        GtkWidget *col = vbox(sp::s);
        setMargins(col, sp::m, sp::m, sp::m, sp::m);
        gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(lr), col);

        // the metadata side
        if (track) {
            const std::string num = jstr(track, "mediaNumber") + " - " + jstr(track, "trackNumber");
            GtkWidget *line = hbox(sp::s);
            gtk_box_append(GTK_BOX(line), label(num, {"dim-label", "numeric"}));
            GtkWidget *t = wrapText(jstr(track, "title"));
            gtk_widget_set_hexpand(t, TRUE);
            gtk_box_append(GTK_BOX(line), t);
            gtk_box_append(GTK_BOX(col), line);
        } else {
            // a row without a metadata track: Disc, Track, Title typed in
            GtkWidget *line = hbox(sp::s);
            const std::string idx = std::to_string(i);
            GtkWidget *disc = smallEntry("identify-row-disc-" + idx, "Disc", nodeText(edit, "mediaNumber"), 4, false);
            GtkWidget *trk = smallEntry("identify-row-track-" + idx, "Track", nodeText(edit, "trackNumber"), 4, false);
            GtkWidget *title = smallEntry("identify-row-title-" + idx, "Untitled", nodeText(edit, "title"), 12, true);
            gtk_editable_set_alignment(GTK_EDITABLE(disc), 0.5f);
            gtk_editable_set_alignment(GTK_EDITABLE(trk), 0.5f);
            gtk_accessible_update_property(GTK_ACCESSIBLE(disc), GTK_ACCESSIBLE_PROPERTY_LABEL, "Disc", -1);
            gtk_accessible_update_property(GTK_ACCESSIBLE(trk), GTK_ACCESSIBLE_PROPERTY_LABEL, "Track", -1);
            gtk_accessible_update_property(GTK_ACCESSIBLE(title), GTK_ACCESSIBLE_PROPERTY_LABEL, "Title", -1);
            auto send = [i, disc, trk, title] {
                J a{{"row", i}, {"title", std::string(gtk_editable_get_text(GTK_EDITABLE(title)))}};
                const char *d = gtk_editable_get_text(GTK_EDITABLE(disc));
                const char *t = gtk_editable_get_text(GTK_EDITABLE(trk));
                if (*d)
                    a.set("mediaNumber", std::atoi(d));
                if (*t)
                    a.set("trackNumber", std::atoi(t));
                S().call("identifyEditRow", a);
            };
            for (GtkWidget *e : {disc, trk, title}) {
                on(e, "activate", send);
                GtkEventController *fc = gtk_event_controller_focus_new();
                gtk_widget_add_controller(e, fc);
                on(fc, "leave", send);
            }
            gtk_box_append(GTK_BOX(line), disc);
            gtk_box_append(GTK_BOX(line), trk);
            gtk_box_append(GTK_BOX(line), title);
            gtk_box_append(GTK_BOX(col), line);
        }

        // the file side: name, length (red when it is 5 s or more apart), up / down
        GtkWidget *fl = hbox(sp::s);
        if (file) {
            GtkWidget *name = wrapText(jstr(file, "filename"), {"caption"});
            gtk_widget_set_hexpand(name, TRUE);
            gtk_widget_set_tooltip_text(name, jstr(file, "path").c_str());
            gtk_box_append(GTK_BOX(fl), name);
            const bool bad = jbool(r, "badLength");
            GtkWidget *len = label(fmtTime(jnum(file, "length")), bad ? std::initializer_list<const char *>{"caption", "error", "numeric"}
                                                                      : std::initializer_list<const char *>{"caption", "dim-label", "numeric"});
            gtk_box_append(GTK_BOX(fl), len);
            // ED-119: the file's tags (identify.rows[].file.fileTags) in Roon's dialog_file_tags
            if (JsonArray *ftags = jarr(file, "fileTags")) {
                GtkWidget *info = iconButton("dialog-information-symbolic", "File tags", {"flat", "circular"});
                named(info, "identify-row-file-tags-" + std::to_string(i));
                json_array_ref(ftags);
                g_object_set_data_full(G_OBJECT(info), "file-tags", ftags, +[](gpointer p) { json_array_unref(static_cast<JsonArray *>(p)); });
                const std::string fpath = jstr(file, "path").empty() ? jstr(file, "filename") : jstr(file, "path");
                onClick(info, [info, fpath] { fileTagsDialog(fpath, static_cast<JsonArray *>(g_object_get_data(G_OBJECT(info), "file-tags"))); });
                gtk_box_append(GTK_BOX(fl), info);
            }
        } else {
            GtkWidget *none = label("No matching file.", {"caption", "dim-label"});
            gtk_widget_set_hexpand(none, TRUE);
            gtk_box_append(GTK_BOX(fl), none);
        }
        GtkWidget *up = iconButton("go-up-symbolic", "Move file up", {"flat", "circular"});
        GtkWidget *down = iconButton("go-down-symbolic", "Move file down", {"flat", "circular"});
        named(up, "identify-row-up-" + std::to_string(i));
        named(down, "identify-row-down-" + std::to_string(i));
        gtk_widget_set_sensitive(up, file && i > 0);
        gtk_widget_set_sensitive(down, file && i + 1 < count);
        onClick(up, [i] { S().call("identifyMoveFile", J{{"from", i}, {"to", i - 1}}); });
        onClick(down, [i] { S().call("identifyMoveFile", J{{"from", i}, {"to", i + 1}}); });
        gtk_box_append(GTK_BOX(fl), up);
        gtk_box_append(GTK_BOX(fl), down);
        gtk_box_append(GTK_BOX(col), fl);
        gtk_list_box_append(GTK_LIST_BOX(list), lr);
    }
    gtk_box_append(GTK_BOX(w->reHost), list);

    gtk_box_append(GTK_BOX(w->reHost),
                   wrapText("If you have files on the right side that don't match with anything on the left side, adding a row can help "
                            "you fix up the album.",
                            {"dim-label", "caption"}));
    GtkWidget *add = gtk_button_new_with_label("Add row");
    named(add, "identify-add-row");
    gtk_widget_set_halign(add, GTK_ALIGN_START);
    onClick(add, [] { S().call("identifyAddRow"); });
    gtk_box_append(GTK_BOX(w->reHost), add);

    GtkWidget *mismatch = wrapText(jstr(p, "mismatchText"), {"warning"});
    named(mismatch, "identify-mismatch");
    gtk_widget_set_visible(mismatch, !jstr(p, "mismatchText").empty());
    gtk_box_append(GTK_BOX(w->reHost), mismatch);

    GtkWidget *none = gtk_button_new_with_label("None of these look right");
    named(none, "identify-none");
    addClasses(none, {"flat"});
    gtk_widget_set_halign(none, GTK_ALIGN_START);
    onClick(none, [] { S().call("identifyBack"); });
    gtk_box_append(GTK_BOX(w->reHost), none);
}

void renderWizard(Wiz *w)
{
    JsonObject *p = S().propObj("identify");
    const std::string mode = jstr(p, "mode");
    JsonObject *album = jobj(p, "album");
    if (!p || mode.empty() || jstr(album, "oid") != w->oid || mode == "disc") {
        w->page = "loading";
        gtk_label_set_text(GTK_LABEL(w->loadTitle), "");
        gtk_stack_set_visible_child_name(GTK_STACK(w->stack), "loading");
        gtk_widget_set_visible(w->back, FALSE);
        gtk_widget_set_visible(w->primary, FALSE);
        w->primaryAction.clear();
        return;
    }
    if (jbool(p, "saved")) {
        if (!w->closing) {
            w->closing = true;
            adw_dialog_close(w->dlg);
        }
        return;
    }
    const std::string status = jstr(p, "status");
    const std::string error = jstr(p, "error");
    JsonArray *list = jarr(p, "list");
    const bool matched = jlen(jarr(p, "sourceAlbumIds")) > 0;
    std::string page, primary;
    bool primaryOn = false, backOn = false;

    if (mode == "autofind") {
        if (status == "InProgress" && !list && error.empty()) {
            page = "loading";
            gtk_label_set_text(GTK_LABEL(w->loadTitle), "Automatically detecting your album");
        } else {
            page = "auto";
            const std::string key = error + "|" + (list ? std::to_string(jlen(list)) : "-");
            std::string items;
            for (guint i = 0; i < jlen(list); i++)
                items += jstr(jat(list, i), "oid") + ",";
            if (w->autoSig != key + items) {
                w->autoSig = key + items;
                fillAlbums(w, w->autoList, list, "identify-album-");
            }
            gtk_label_set_text(GTK_LABEL(w->autoError), error.c_str());
            gtk_widget_set_visible(w->autoError, !error.empty());
            gtk_widget_set_visible(w->autoHeading, jlen(list) > 0);
            gtk_widget_set_visible(w->autoList, jlen(list) > 0);
            gtk_widget_set_visible(w->autoRevert, matched);
            primaryOn = jlen(list) > 0;
            primary = "Next";
            w->primaryAction = "choose";
        }
    } else if (mode == "search") {
        page = "search";
        const std::string ah = jstr(p, "albumHint"), th = jstr(p, "artistHint");
        if (!w->hintsSeen || ah != w->lastAlbumHint) {
            setEntryFromProp(w, w->albumRowW, ah);
            w->lastAlbumHint = ah;
        }
        if (!w->hintsSeen || th != w->lastArtistHint) {
            setEntryFromProp(w, w->artistRow, th);
            w->lastArtistHint = th;
        }
        w->hintsSeen = true;
        if (adw_switch_row_get_active(ADW_SWITCH_ROW(w->tagsRow)) != jbool(p, "useFileTags")) {
            w->syncing = true;
            adw_switch_row_set_active(ADW_SWITCH_ROW(w->tagsRow), jbool(p, "useFileTags"));
            w->syncing = false;
        }
        std::string items;
        for (guint i = 0; i < jlen(list); i++)
            items += jstr(jat(list, i), "oid") + ",";
        if (w->resSig != items) {
            w->resSig = items;
            fillAlbums(w, w->resList, list, "identify-result-");
        }
        gtk_widget_set_visible(w->resList, jlen(list) > 0);
        gtk_widget_set_visible(w->resSpin, status == "InProgress" && jstr(p, "searchStatus") == "Good");
        gtk_label_set_text(GTK_LABEL(w->resNote), error.c_str());
        gtk_widget_set_visible(w->resNote, !error.empty());
        gtk_widget_set_visible(w->resRevert, matched);
        backOn = jbool(p, "hasAutoFind");
        primaryOn = jlen(list) > 0;
        primary = "Next";
        w->primaryAction = "choose";
    } else {   // reorder
        backOn = true;
        JsonArray *editions = jarr(p, "editions");
        if (status == "InProgress" && jlen(editions) == 0) {
            page = "loading";
            gtk_label_set_text(GTK_LABEL(w->loadTitle), "");
        } else if (jlen(editions) == 0) {
            page = "empty";
            const std::string text = error.empty() ? "No results found." : error;
            if (w->emptySig != text) {
                w->emptySig = text;
                clearChildren(w->emptyHost);
                GtkWidget *sp = statusPage("dialog-warning-symbolic", text, "", "Back", [] { S().call("identifyBack"); });
                gtk_box_append(GTK_BOX(w->emptyHost), sp);
            }
        } else {
            page = "reorder";
            // Rebuild only when something but the typed values changed (a typed row keeps its focus).
            std::string sig = jstr(p, "selected") + "|" + jstr(p, "header") + "|" + jstr(p, "mismatchText") + "|";
            for (guint i = 0; i < jlen(jarr(p, "rows")); i++) {
                JsonObject *r = jat(jarr(p, "rows"), i);
                sig += jstr(jobj(r, "track"), "oid") + ":" + jstr(jobj(r, "file"), "index") + ":" + (jbool(r, "badLength") ? "b" : "g") + ";";
            }
            if (w->reSig != sig) {
                w->reSig = sig;
                buildReorder(w, p);
            }
            gtk_label_set_text(GTK_LABEL(w->reError), error.c_str());
            gtk_widget_set_visible(w->reError, !error.empty());
            primaryOn = !jbool(p, "saving");
            primary = "Save";
            w->primaryAction = "save";
        }
    }
    if (primary.empty())
        w->primaryAction.clear();
    gtk_button_set_label(GTK_BUTTON(w->primary), primary.c_str());
    gtk_widget_set_visible(w->primary, !primary.empty());
    gtk_widget_set_sensitive(w->primary, primaryOn && (w->primaryAction != "choose" || !w->chosen.empty()));
    gtk_widget_set_visible(w->back, backOn);
    w->page = page;
    gtk_stack_set_visible_child_name(GTK_STACK(w->stack), page.c_str());
}

void closedWizard(Wiz *w)
{
    S().call("identifyClear");
    if (g_open == w->dlg)
        g_open = nullptr;
}

} // namespace

void openIdentify(const std::string &albumOid)
{
    if (albumOid.empty())
        return;
    if (g_open)
        adw_dialog_close(g_open);
    auto *w = new Wiz();
    w->oid = albumOid;
    AdwDialog *d = adw_dialog_new();
    w->dlg = d;
    g_open = d;
    adw_dialog_set_title(d, "Identify album");
    adw_dialog_set_content_width(d, 560);
    adw_dialog_set_content_height(d, 680);
    g_object_set_data_full(G_OBJECT(d), "wiz", w, +[](gpointer p) { delete static_cast<Wiz *>(p); });

    GtkWidget *view = adw_toolbar_view_new();
    GtkWidget *header = adw_header_bar_new();
    adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(header), FALSE);
    adw_header_bar_set_show_start_title_buttons(ADW_HEADER_BAR(header), FALSE);
    adw_header_bar_set_title_widget(ADW_HEADER_BAR(header), adw_window_title_new("Identify album", ""));
    GtkWidget *cancel = gtk_button_new_with_label("Cancel");
    named(cancel, "identify-cancel");
    onClick(cancel, [d] { adw_dialog_close(d); });
    adw_header_bar_pack_start(ADW_HEADER_BAR(header), cancel);
    w->back = gtk_button_new_with_label("Back");
    named(w->back, "identify-back");
    gtk_widget_set_visible(w->back, FALSE);
    onClick(w->back, [] { S().call("identifyBack"); });
    adw_header_bar_pack_start(ADW_HEADER_BAR(header), w->back);
    w->primary = gtk_button_new_with_label("Next");
    named(w->primary, "identify-primary");
    addClasses(w->primary, {"suggested-action"});
    gtk_widget_set_visible(w->primary, FALSE);
    onClick(w->primary, [w] {
        if (w->primaryAction == "choose" && !w->chosen.empty())
            S().call("identifyChoose", J{{"oid", w->chosen}});
        else if (w->primaryAction == "save")
            S().call("identifySave");
    });
    adw_header_bar_pack_end(ADW_HEADER_BAR(header), w->primary);
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(view), header);

    w->stack = gtk_stack_new();
    gtk_stack_set_transition_type(GTK_STACK(w->stack), GTK_STACK_TRANSITION_TYPE_CROSSFADE);

    gtk_stack_add_named(GTK_STACK(w->stack), loadingPage(w->loadTitle), "loading");

    // autofind
    {
        GtkWidget *col;
        GtkWidget *page = scrollPage(col);
        w->autoError = wrapText("", {"error"});
        gtk_widget_set_visible(w->autoError, FALSE);
        named(w->autoError, "identify-auto-error");
        gtk_box_append(GTK_BOX(col), w->autoError);
        w->autoHeading = wrapText("Please check if your album is below. If so, select it to continue.");
        gtk_box_append(GTK_BOX(col), w->autoHeading);
        w->autoList = boxedList();
        gtk_box_append(GTK_BOX(col), w->autoList);
        w->autoManual = gtk_button_new_with_label("Manually search for album");
        named(w->autoManual, "identify-manual");
        gtk_widget_set_halign(w->autoManual, GTK_ALIGN_START);
        addClasses(w->autoManual, {"pill"});
        onClick(w->autoManual, [w] {
            JsonObject *p = S().propObj("identify");
            S().call("identifySearch", J{{"album", jstr(p, "albumHint")}, {"artist", jstr(p, "artistHint")}});
            (void)w;
        });
        gtk_box_append(GTK_BOX(col), w->autoManual);
        w->autoRevert = gtk_button_new_with_label("Use basic File information");
        named(w->autoRevert, "identify-revert");
        gtk_widget_set_halign(w->autoRevert, GTK_ALIGN_START);
        addClasses(w->autoRevert, {"flat"});
        gtk_widget_set_visible(w->autoRevert, FALSE);
        onClick(w->autoRevert, [] { S().call("identifyRevertToTags"); });
        gtk_box_append(GTK_BOX(col), w->autoRevert);
        gtk_stack_add_named(GTK_STACK(w->stack), page, "auto");
    }

    // search
    {
        GtkWidget *col;
        GtkWidget *page = scrollPage(col);
        gtk_box_append(GTK_BOX(col), wrapText("Manually search for your album", {"title-3"}));
        gtk_box_append(GTK_BOX(col), wrapText("Give us some clues to help find your album.", {"dim-label"}));
        GtkWidget *group = adw_preferences_group_new();
        w->artistRow = adw_entry_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(w->artistRow), "Artist");
        named(w->artistRow, "identify-artist");
        w->albumRowW = adw_entry_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(w->albumRowW), "Album");
        named(w->albumRowW, "identify-album");
        w->tagsRow = adw_switch_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(w->tagsRow), "Use file tag info");
        named(w->tagsRow, "identify-use-tags");
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(group), w->artistRow);
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(group), w->albumRowW);
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(group), w->tagsRow);
        gtk_box_append(GTK_BOX(col), group);
        on(w->artistRow, "entry-activated", [w] { doSearch(w); });
        on(w->albumRowW, "entry-activated", [w] { doSearch(w); });
        on(w->tagsRow, "notify::active", [w] {
            if (!w->syncing)
                S().call("identifyUseFileTags", J{{"on", bool(adw_switch_row_get_active(ADW_SWITCH_ROW(w->tagsRow)))}});
        });
        w->searchBtn = gtk_button_new_with_label("Search");
        named(w->searchBtn, "identify-search");
        addClasses(w->searchBtn, {"pill", "suggested-action"});
        gtk_widget_set_halign(w->searchBtn, GTK_ALIGN_START);
        onClick(w->searchBtn, [w] { doSearch(w); });
        gtk_box_append(GTK_BOX(col), w->searchBtn);
        w->resSpin = adw_spinner_new();
        gtk_widget_set_size_request(w->resSpin, 32, 32);
        gtk_widget_set_halign(w->resSpin, GTK_ALIGN_CENTER);
        gtk_widget_set_visible(w->resSpin, FALSE);
        gtk_box_append(GTK_BOX(col), w->resSpin);
        w->resNote = wrapText("", {"error"});
        gtk_widget_set_visible(w->resNote, FALSE);
        named(w->resNote, "identify-search-error");
        gtk_box_append(GTK_BOX(col), w->resNote);
        w->resList = boxedList();
        gtk_widget_set_visible(w->resList, FALSE);
        gtk_box_append(GTK_BOX(col), w->resList);
        w->resRevert = gtk_button_new_with_label("Use basic File information");
        named(w->resRevert, "identify-revert-search");
        gtk_widget_set_halign(w->resRevert, GTK_ALIGN_START);
        addClasses(w->resRevert, {"flat"});
        gtk_widget_set_visible(w->resRevert, FALSE);
        onClick(w->resRevert, [] { S().call("identifyRevertToTags"); });
        gtk_box_append(GTK_BOX(col), w->resRevert);
        gtk_stack_add_named(GTK_STACK(w->stack), page, "search");
    }

    // reorder
    {
        GtkWidget *col;
        GtkWidget *page = scrollPage(col);
        w->reError = wrapText("", {"error"});
        gtk_widget_set_visible(w->reError, FALSE);
        named(w->reError, "identify-save-error");
        gtk_box_append(GTK_BOX(col), w->reError);
        w->reHost = vbox(sp::m);
        gtk_box_append(GTK_BOX(col), w->reHost);
        gtk_stack_add_named(GTK_STACK(w->stack), page, "reorder");
    }

    w->emptyHost = vbox(0);
    gtk_widget_set_vexpand(w->emptyHost, TRUE);
    gtk_stack_add_named(GTK_STACK(w->stack), w->emptyHost, "empty");

    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(view), w->stack);
    adw_dialog_set_child(d, view);
    adw_dialog_set_default_widget(d, nullptr);

    gtk_stack_set_visible_child_name(GTK_STACK(w->stack), "loading");
    S().watch(d, "identify", [w] { renderWizard(w); });
    on(d, "closed", [w] { closedWizard(w); });

    app().present(d);
    S().call("identifyStart", J{{"oid", albumOid}});
}

// ===================================================================================================
// Disc identify
// ===================================================================================================

namespace {

struct Disc {
    std::string oid;
    int media = 0, total = 0;
    AdwDialog *dlg = nullptr;
    GtkWidget *titleW = nullptr, *text = nullptr, *artistRow = nullptr, *albumRowW = nullptr, *tagsRow = nullptr, *backBtn = nullptr;
    GtkWidget *section = nullptr, *spin = nullptr, *note = nullptr, *list = nullptr;
    std::string sig, lastAlbumHint, lastArtistHint;
    bool syncing = false, hintsSeen = false, closing = false;
};

void discSearch(Disc *d)
{
    S().call("discIdentifySearch", J{{"album", std::string(gtk_editable_get_text(GTK_EDITABLE(d->albumRowW)))},
                                      {"artist", std::string(gtk_editable_get_text(GTK_EDITABLE(d->artistRow)))}});
}

void discChoose(Disc *d, const std::string &linkId, bool isSet)
{
    J disc{{"mediaNumber", d->media}, {"link", isSet ? "deny" : "identify"}};
    if (!isSet)
        disc.set("memberAlbumId", linkId);
    S().call("editSave", J{{"kind", "album"}, {"oid", d->oid}, {"fields", J{}}, {"discs", Jv::array({Jv(disc)})}});
    if (!d->closing) {
        d->closing = true;
        adw_dialog_close(d->dlg);
    }
}

GtkWidget *discRow(Disc *d, JsonObject *a)
{
    if (jbool(a, "isSet")) {
        GtkWidget *row = adw_action_row_new();
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
        JsonObject *album = jobj(S().propObj("identify"), "album");
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(album, "title").c_str());
        adw_action_row_set_subtitle(ADW_ACTION_ROW(row),
                                    ("This is the set you are editing. Choosing it leaves the disc as \"Disc " + std::to_string(d->media) + "\".").c_str());
        adw_action_row_set_subtitle_lines(ADW_ACTION_ROW(row), 4);
        adw_action_row_add_prefix(ADW_ACTION_ROW(row), cover(jstr(album, "image"), 48));
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
        named(row, "identify-disc-set");
        on(row, "activated", [d] { discChoose(d, "", true); });
        return row;
    }
    const bool linked = jbool(a, "linkedElsewhere");
    const std::string linkId = jstr(a, "linkId");
    return albumRow(a, "identify-disc-album-", linkId, linked, linked ? "Already linked to another disc in this set." : "", nullptr,
                    [d, linkId] { discChoose(d, linkId, false); });
}

void renderDisc(Disc *d)
{
    JsonObject *p = S().propObj("identify");
    if (!p || jstr(p, "mode") != "disc" || jstr(jobj(p, "album"), "oid") != d->oid || int(jint(p, "mediaNumber")) != d->media) {
        gtk_widget_set_visible(d->spin, TRUE);
        gtk_widget_set_visible(d->list, FALSE);
        gtk_widget_set_visible(d->note, FALSE);
        gtk_widget_set_visible(d->section, FALSE);
        gtk_widget_set_visible(d->backBtn, FALSE);
        return;
    }
    const std::string title = jstr(p, "title");
    if (!title.empty())
        adw_window_title_set_title(ADW_WINDOW_TITLE(d->titleW), title.c_str());
    gtk_label_set_text(GTK_LABEL(d->text), jstr(p, "text").c_str());
    const std::string ah = jstr(p, "albumHint"), th = jstr(p, "artistHint");
    if (!d->hintsSeen || ah != d->lastAlbumHint) {
        if (ah != gtk_editable_get_text(GTK_EDITABLE(d->albumRowW))) {
            d->syncing = true;
            gtk_editable_set_text(GTK_EDITABLE(d->albumRowW), ah.c_str());
            d->syncing = false;
        }
        d->lastAlbumHint = ah;
    }
    if (!d->hintsSeen || th != d->lastArtistHint) {
        if (th != gtk_editable_get_text(GTK_EDITABLE(d->artistRow))) {
            d->syncing = true;
            gtk_editable_set_text(GTK_EDITABLE(d->artistRow), th.c_str());
            d->syncing = false;
        }
        d->lastArtistHint = th;
    }
    d->hintsSeen = true;
    if (bool(adw_switch_row_get_active(ADW_SWITCH_ROW(d->tagsRow))) != jbool(p, "useFileTags")) {
        d->syncing = true;
        adw_switch_row_set_active(ADW_SWITCH_ROW(d->tagsRow), jbool(p, "useFileTags"));
        d->syncing = false;
    }

    const bool results = jbool(p, "showingResults");
    const std::string phase = results ? jstr(p, "searchPhase") : jstr(p, "phase");
    const bool loading = phase == "Loading" || phase.empty();
    JsonArray *items = results ? jarr(p, "results") : jarr(p, "suggestions");
    gtk_widget_set_visible(d->backBtn, results);
    gtk_widget_set_visible(d->spin, loading);
    gtk_widget_set_visible(d->section, !loading);
    gtk_label_set_text(GTK_LABEL(d->section), results ? "Search results" : "Suggested from this disc's track layout");

    std::string note;
    if (!loading) {
        if (results) {
            note = jstr(p, "error");
            if (note == "No albums found. Try fewer words.")
                note += " Search by artist and album above, or leave the disc as \"Disc " + std::to_string(d->media) + "\".";
        } else if (phase == "Failed") {
            note = "Couldn't look up suggestions";
        } else if (jbool(p, "noSuggestions")) {
            note = "No albums match this disc's track layout";
        }
    }
    if (!note.empty() && note.back() != '.' && note.back() != '!' && note.back() != '?')
        note += ".";
    gtk_label_set_text(GTK_LABEL(d->note), note.c_str());
    gtk_widget_set_visible(d->note, !note.empty());

    std::string sig = std::string(results ? "r" : "s") + phase;
    for (guint i = 0; i < jlen(items); i++)
        sig += "," + jstr(jat(items, i), "linkId") + (jbool(jat(items, i), "linkedElsewhere") ? "L" : "") + (jbool(jat(items, i), "isSet") ? "S" : "");
    if (sig != d->sig) {
        d->sig = sig;
        clearChildren(d->list);
        if (!loading)
            for (guint i = 0; i < jlen(items); i++)
                gtk_list_box_append(GTK_LIST_BOX(d->list), discRow(d, jat(items, i)));
    }
    gtk_widget_set_visible(d->list, !loading && jlen(items) > 0);
}

} // namespace

void openDiscIdentify(const std::string &albumOid, int mediaNumber, int discCount)
{
    if (albumOid.empty() || mediaNumber <= 0)
        return;
    if (g_open)
        adw_dialog_close(g_open);
    auto *d = new Disc();
    d->oid = albumOid;
    d->media = mediaNumber;
    d->total = discCount;
    const std::string title = "Identify disc " + std::to_string(mediaNumber) + " of " + std::to_string(discCount);
    AdwDialog *dlg = adw_dialog_new();
    d->dlg = dlg;
    g_open = dlg;
    adw_dialog_set_title(dlg, title.c_str());
    adw_dialog_set_content_width(dlg, 520);
    adw_dialog_set_content_height(dlg, 640);
    g_object_set_data_full(G_OBJECT(dlg), "disc", d, +[](gpointer p) { delete static_cast<Disc *>(p); });

    GtkWidget *view = adw_toolbar_view_new();
    GtkWidget *header = adw_header_bar_new();
    adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(header), FALSE);
    adw_header_bar_set_show_start_title_buttons(ADW_HEADER_BAR(header), FALSE);
    d->titleW = adw_window_title_new(title.c_str(), "");
    adw_header_bar_set_title_widget(ADW_HEADER_BAR(header), d->titleW);
    GtkWidget *cancel = gtk_button_new_with_label("Cancel");
    named(cancel, "identify-disc-cancel");
    onClick(cancel, [dlg] { adw_dialog_close(dlg); });
    adw_header_bar_pack_start(ADW_HEADER_BAR(header), cancel);
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(view), header);

    GtkWidget *col;
    GtkWidget *page = scrollPage(col);
    d->text = wrapText("");
    gtk_box_append(GTK_BOX(col), d->text);
    gtk_box_append(GTK_BOX(col), wrapText("Fills in this disc's title, year and artwork from the album you pick.", {"dim-label", "caption"}));

    GtkWidget *group = adw_preferences_group_new();
    d->artistRow = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(d->artistRow), "Artist");
    named(d->artistRow, "identify-disc-artist");
    d->albumRowW = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(d->albumRowW), "Album");
    named(d->albumRowW, "identify-disc-album");
    d->tagsRow = adw_switch_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(d->tagsRow), "Use file tag info");
    named(d->tagsRow, "identify-disc-use-tags");
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(group), d->artistRow);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(group), d->albumRowW);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(group), d->tagsRow);
    gtk_box_append(GTK_BOX(col), group);
    on(d->artistRow, "entry-activated", [d] { discSearch(d); });
    on(d->albumRowW, "entry-activated", [d] { discSearch(d); });
    on(d->tagsRow, "notify::active", [d] {
        if (!d->syncing)
            S().call("discIdentifyUseFileTags", J{{"on", bool(adw_switch_row_get_active(ADW_SWITCH_ROW(d->tagsRow)))}});
    });

    GtkWidget *actions = hbox(sp::s);
    GtkWidget *search = gtk_button_new_with_label("Search");
    named(search, "identify-disc-search");
    addClasses(search, {"pill", "suggested-action"});
    onClick(search, [d] { discSearch(d); });
    gtk_box_append(GTK_BOX(actions), search);
    d->backBtn = gtk_button_new_with_label("Back to suggestions");
    named(d->backBtn, "identify-disc-back");
    addClasses(d->backBtn, {"pill"});
    gtk_widget_set_visible(d->backBtn, FALSE);
    onClick(d->backBtn, [] { S().call("discIdentifyBack"); });
    gtk_box_append(GTK_BOX(actions), d->backBtn);
    gtk_box_append(GTK_BOX(col), actions);

    d->section = label("", {"heading"});
    gtk_widget_set_visible(d->section, FALSE);
    gtk_box_append(GTK_BOX(col), d->section);
    d->spin = adw_spinner_new();
    gtk_widget_set_size_request(d->spin, 32, 32);
    gtk_widget_set_halign(d->spin, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(col), d->spin);
    d->note = wrapText("", {"dim-label"});
    gtk_widget_set_visible(d->note, FALSE);
    named(d->note, "identify-disc-note");
    gtk_box_append(GTK_BOX(col), d->note);
    d->list = boxedList();
    gtk_widget_set_visible(d->list, FALSE);
    gtk_box_append(GTK_BOX(col), d->list);

    GtkWidget *manual = gtk_button_new_with_label("Edit manually instead");
    named(manual, "identify-disc-manual");
    addClasses(manual, {"flat"});
    gtk_widget_set_halign(manual, GTK_ALIGN_START);
    onClick(manual, [dlg] { adw_dialog_close(dlg); });
    gtk_box_append(GTK_BOX(col), manual);

    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(view), page);
    adw_dialog_set_child(dlg, view);

    S().watch(dlg, "identify", [d] { renderDisc(d); });
    on(dlg, "closed", [dlg] {
        S().call("identifyClear");
        if (g_open == dlg)
            g_open = nullptr;
    });

    app().present(dlg);
    S().call("discIdentifyStart", J{{"mediaNumber", mediaNumber}});
}

} // namespace loom::gtk
