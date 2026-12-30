// Settings > Storage: Roon's "Folders" page. The watched folders of the Core with their state and
// row menu, the Add / Edit dialog with the options, the folder picker that browses the Core's own
// filesystem and the network share dialog.
#include "settings.h"
#include "../spacing.h"
#include "../weblinks.h"

#include <adwaita.h>

#include <algorithm>
#include <memory>

namespace loom::gtk {
namespace sui {

namespace {

const char *kIntro = "Roon will monitor folders for new music. Your files are left in the folder and won't be copied or modified in any way, "
                     "unless you explicitly choose to add or delete them from your library.";

struct Interval {
    const char *text;
    int hours;       // -1: "Schedule"
};
const Interval kIntervals[] = {{"Only on startup", 0}, {"1 hour", 1},  {"2 hours", 2},  {"4 hours", 4},
                               {"8 hours", 8},         {"12 hours", 12}, {"24 hours", 24}, {"Schedule", -1}};

std::string lastScanned(double ms)
{
    GDateTime *dt = g_date_time_new_from_unix_local(gint64(ms / 1000.0));
    if (!dt)
        return "Never scanned";
    gchar *f = g_date_time_format(dt, "%Y-%m-%d %H:%M");
    std::string out = std::string("Last scanned: ") + f;
    g_free(f);
    g_date_time_unref(dt);
    return out;
}

// Roon's offline sentences (the "edit this folder" words are the Edit entry of the row's menu).
std::string offlineText(const std::string &reason)
{
    if (reason == "DirectoryEmpty")
        return "This directory appears to be empty. Add some files or edit this folder if it's been moved.";
    if (reason == "DriveNotReady")
        return "This drive is not available. Check the drive or edit this folder if it's been moved.";
    return "This directory is not available. Check the directory or edit this folder if it's been moved.";
}

std::string stateText(JsonObject *l)
{
    std::vector<std::string> lines;
    if (!jstr(l, "path").empty())
        lines.push_back(jstr(l, "path"));
    const std::string reason = jstr(l, "offlineReason");
    if (reason == "Removing") {
        lines.push_back("Removing folder...");
    } else if (jbool(l, "isScanning")) {
        lines.push_back("Scanning now...");
    } else if (!jbool(l, "isEnabled") || reason == "Disabled") {
        lines.push_back("Disabled");
    } else if (!jbool(l, "isOnline")) {
        lines.push_back(offlineText(reason));
    } else {
        if (jstr(l, "type") == "CIFSShare")
            lines.push_back("Connected");
        if (jbool(l, "realTime"))
            lines.push_back("Watching for new files in real time");
        lines.push_back(jnum(l, "lastScanMs") > 0 ? lastScanned(jnum(l, "lastScanMs")) : "Never scanned");
    }
    const gint64 n = jint(l, "musicFileCount", 0);
    lines.push_back(n == 1 ? "1 track imported" : std::to_string(n) + " tracks imported");
    const gint64 sc = jint(l, "scannedFileCount", 0);
    lines.push_back(sc == 1 ? "1 file scanned" : std::to_string(sc) + " files scanned");
    std::string out;
    for (const std::string &s : lines)
        out += (out.empty() ? "" : "\n") + s;
    return out;
}

// ============================================================================================
// network share
// ============================================================================================
// ST-56 / ST-62: Roon keeps the dialog open and shows the error banner while the call fails, and closes it when it succeeds.
// loomd answers with prop callResult {call, seq, ok, status, text}; `waiting` holds the seq to beat (-1 = nothing sent yet).
std::shared_ptr<gint64> resultBanner(AdwToolbarView *tv, AdwDialog *d, const char *call)
{
    GtkWidget *banner = adw_banner_new("");
    gtk_widget_set_name(banner, "call-result-banner");
    adw_banner_set_button_label(ADW_BANNER(banner), "Dismiss");
    on(banner, "button-clicked", [banner] { adw_banner_set_revealed(ADW_BANNER(banner), FALSE); });
    adw_toolbar_view_add_top_bar(tv, banner);
    auto waiting = std::make_shared<gint64>(-1);
    const std::string c = call;
    st().watch(banner, "callResult", [banner, d, waiting, c] {
        JsonObject *r = st().propObj("callResult");
        if (*waiting < 0 || !r || jstr(r, "call") != c || jint(r, "seq", 0) <= *waiting)
            return;
        *waiting = -1;
        if (jbool(r, "ok")) {
            adw_dialog_close(d);
        } else {
            adw_banner_set_title(ADW_BANNER(banner), jstr(r, "text").c_str());
            adw_banner_set_revealed(ADW_BANNER(banner), TRUE);
        }
    }, false);
    return waiting;
}

void shareDialog()
{
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, "Add network share");
    adw_dialog_set_content_width(d, 440);
    GtkWidget *tv = adw_toolbar_view_new();
    GtkWidget *hdr = adw_header_bar_new();
    adw_header_bar_set_show_start_title_buttons(ADW_HEADER_BAR(hdr), FALSE);
    adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(hdr), FALSE);
    GtkWidget *cancel = gtk_button_new_with_label("Cancel");
    onClick(cancel, [d] { adw_dialog_close(d); });
    GtkWidget *ok = gtk_button_new_with_label("Add");
    gtk_widget_add_css_class(ok, "suggested-action");
    gtk_widget_set_name(ok, "share-add");
    adw_header_bar_pack_start(ADW_HEADER_BAR(hdr), cancel);
    adw_header_bar_pack_end(ADW_HEADER_BAR(hdr), ok);
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hdr);
    GtkWidget *page = adw_preferences_page_new();
    GtkWidget *g = group(page, nullptr, "Please enter the location of network share.\nYou can specify a directory in the share location as well, but it will be ignored.");
    auto entry = [&](const char *title, const char *name, bool password) {
        GtkWidget *row = password ? adw_password_entry_row_new() : adw_entry_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), title);
        gtk_widget_set_name(row, name);
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
        return row;
    };
    GtkWidget *path = entry("Network share location", "share-path", false);
    gtk_widget_set_tooltip_text(path, "ex: \\\\host\\share or smb://host/share");
    GtkWidget *user = entry("Username (only if required)", "share-user", false);
    GtkWidget *pass = entry("Password", "share-pass", true);
    GtkWidget *wg = entry("Workgroup (only if required)", "share-workgroup", false);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), page);
    adw_dialog_set_child(d, tv);
    auto waiting = resultBanner(ADW_TOOLBAR_VIEW(tv), d, "storageAddShare");
    auto refresh = [ok, path] { gtk_widget_set_sensitive(ok, gtk_editable_get_text(GTK_EDITABLE(path))[0] != 0); };
    refresh();
    on(path, "changed", refresh);
    onClick(ok, [d, path, user, pass, wg, waiting] {
        *waiting = jint(st().propObj("callResult"), "seq", 0);
        st().call("storageAddShare", J{{"path", std::string(gtk_editable_get_text(GTK_EDITABLE(path)))},
                                       {"username", std::string(gtk_editable_get_text(GTK_EDITABLE(user)))},
                                       {"password", std::string(gtk_editable_get_text(GTK_EDITABLE(pass)))},
                                       {"workgroup", std::string(gtk_editable_get_text(GTK_EDITABLE(wg)))}});
    });
    presentOver(d);
}

// ============================================================================================
// folder picker (the Core's filesystem)
// ============================================================================================
struct Picker {
    AdwDialog *dlg = nullptr;
    GtkWidget *content = nullptr, *select = nullptr;
    std::function<void(const std::string &entry, const std::string &path)> done;
    bool askedEntries = false;
};

std::vector<std::string> pathParts(const std::string &path)
{
    std::vector<std::string> parts;
    std::string cur;
    for (char ch : path) {
        if (ch == '/' || ch == '\\') {
            if (!cur.empty())
                parts.push_back(cur);
            cur.clear();
        } else {
            cur += ch;
        }
    }
    if (!cur.empty())
        parts.push_back(cur);
    return parts;
}

void pickerRebuild(const std::shared_ptr<Picker> &p)
{
    clearChildren(p->content);
    JsonObject *b = st().propObj("storageBrowse");
    JsonArray *drives = jarr(b, "drives");
    if (!jlen(drives)) {
        gtk_box_append(GTK_BOX(p->content), spinnerPage());
        gtk_widget_set_sensitive(p->select, FALSE);
        return;
    }
    const std::string drive = jstr(b, "drive");
    // First answer of this session: open the drive's own start folder.
    if (!p->askedEntries) {
        p->askedEntries = true;
        JsonObject *d0 = jat(drives, 0);
        for (guint i = 0; i < jlen(drives); ++i)
            if (jstr(jat(drives, i), "oid") == drive)
                d0 = jat(drives, i);
        const std::string def = jstr(d0, "default");
        st().call("storageEntries", J{{"drive", jstr(d0, "oid")}, {"entry", (def.empty() || def == "0") ? jstr(d0, "root") : def}});
    }
    GtkWidget *box = vbox(sp::m);
    setMargins(box, sp::m);
    // drive picker, with network shares
    GtkWidget *dg = adw_preferences_group_new();
    std::vector<std::string> titles, oids, roots;
    GtkStringList *sl = gtk_string_list_new(nullptr);
    guint sel = 0;
    JsonObject *cur = nullptr;
    for (guint i = 0; i < jlen(drives); ++i) {
        JsonObject *dv = jat(drives, i);
        std::string t = jstr(dv, "title");
        t.erase(0, t.find_first_not_of(' '));
        if (t.empty())
            t = "Drive";
        if (!jstr(dv, "subtitle").empty())
            t += " (" + jstr(dv, "subtitle") + ")";
        gtk_string_list_append(sl, t.c_str());
        oids.push_back(jstr(dv, "oid"));
        roots.push_back(jstr(dv, "root"));
        if (jstr(dv, "oid") == drive) {
            sel = i;
            cur = dv;
        }
    }
    GtkWidget *combo = adw_combo_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(combo), "Drive");
    adw_combo_row_set_model(ADW_COMBO_ROW(combo), G_LIST_MODEL(sl));
    g_object_unref(sl);
    adw_combo_row_set_selected(ADW_COMBO_ROW(combo), sel);
    gtk_widget_set_name(combo, "picker-drive");
    GtkWidget *share = rowButton("Add network share", [] { shareDialog(); });
    gtk_widget_set_name(share, "picker-add-share");
    adw_action_row_add_suffix(ADW_ACTION_ROW(combo), share);
    if (cur && jint(cur, "type", 0) == 1) {
        GtkWidget *rm = iconButton("user-trash-symbolic", "Remove drive", {"flat", "circular"});
        gtk_widget_set_valign(rm, GTK_ALIGN_CENTER);
        gtk_widget_set_name(rm, "picker-remove-share");
        const std::string doid = drive;
        const std::string dname = jstr(cur, "title");
        onClick(rm, [doid, dname] {
            confirm("Remove drive?", "Are you sure you want to remove " + dname + "?", "Yes", true, [doid] { st().call("storageRemoveShare", J{{"drive", doid}}); });
        });
        adw_action_row_add_suffix(ADW_ACTION_ROW(combo), rm);
    }
    g_signal_connect_data(combo, "notify::selected", cb(+[](GObject *o, GParamSpec *, gpointer ud) {
        auto *v = static_cast<std::pair<std::vector<std::string>, std::vector<std::string>> *>(ud);
        const guint i = adw_combo_row_get_selected(ADW_COMBO_ROW(o));
        if (i < v->first.size() && v->first[i] != jstr(st().propObj("storageBrowse"), "drive"))
            st().call("storageEntries", J{{"drive", v->first[i]}, {"entry", v->second[i]}});
    }), new std::pair<std::vector<std::string>, std::vector<std::string>>(oids, roots),
        +[](gpointer p, GClosure *) { delete static_cast<std::pair<std::vector<std::string>, std::vector<std::string>> *>(p); }, GConnectFlags(0));
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(dg), combo);
    gtk_box_append(GTK_BOX(box), dg);

    // where we are: Roon's "Selected folder" breadcrumb, a click on an ancestor goes up that many folders (Drive.CdUp)
    const std::string path = jstr(b, "path"), entry = jstr(b, "entry");
    const bool isRoot = jbool(b, "isRoot");
    GtkWidget *here = adw_action_row_new();
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(here), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(here), "Selected folder");
    gtk_widget_set_name(here, "picker-path");
    {
        const std::vector<std::string> parts = pathParts(path);
        GtkWidget *crumbs = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
        gtk_widget_set_name(crumbs, "picker-breadcrumb");
        gtk_widget_set_halign(crumbs, GTK_ALIGN_START);
        auto addCrumb = [&](const std::string &text, int up, bool last) {
            GtkWidget *w;
            if (last) {
                w = label(text, {"heading"});
            } else {
                w = gtk_button_new_with_label(text.c_str());
                gtk_widget_add_css_class(w, "flat");
                gtk_widget_set_name(w, ("picker-crumb-" + std::to_string(up)).c_str());
                onClick(w, [drive, entry, up] { st().call("storageEntries", J{{"drive", drive}, {"entry", entry}, {"up", up}}); });
            }
            gtk_box_append(GTK_BOX(crumbs), w);
        };
        addCrumb("/", (int)parts.size(), parts.empty());
        for (size_t i = 0; i < parts.size(); ++i) {
            if (i) gtk_box_append(GTK_BOX(crumbs), label("/", {"dim-label"}));
            addCrumb(parts[i], (int)(parts.size() - 1 - i), i + 1 == parts.size());
        }
        GtkWidget *scroll = gtk_scrolled_window_new();
        gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_AUTOMATIC, GTK_POLICY_NEVER);
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), crumbs);
        gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(scroll), TRUE);
        gtk_widget_set_hexpand(scroll, TRUE);
        gtk_widget_set_valign(scroll, GTK_ALIGN_CENTER);
        gtk_widget_set_margin_start(scroll, sp::m);
        gtk_widget_set_margin_end(scroll, sp::m);
        gtk_widget_set_margin_bottom(scroll, sp::s);
        g_object_set_data(G_OBJECT(here), "crumbs", scroll);
    }
    GtkWidget *up = iconButton("go-up-symbolic", "Up", {"flat", "circular"});
    gtk_widget_set_valign(up, GTK_ALIGN_CENTER);
    gtk_widget_set_sensitive(up, !isRoot);
    gtk_widget_set_name(up, "picker-up");
    onClick(up, [drive, entry] { st().call("storageEntries", J{{"drive", drive}, {"entry", entry}, {"up", 1}}); });
    GtkWidget *nf = iconButton("folder-new-symbolic", "New folder", {"flat", "circular"});
    gtk_widget_set_valign(nf, GTK_ALIGN_CENTER);
    gtk_widget_set_name(nf, "picker-new-folder");
    gtk_widget_set_sensitive(nf, !jbool(b, "readOnly") && !entry.empty());
    onClick(nf, [drive, entry] {
        PromptOptions o;
        o.heading = "New folder";
        o.body = "Please enter the name of the folder you wish to create.";
        o.confirm = "Create";
        o.onConfirm = [drive, entry](const std::string &n) { st().call("storageNewFolder", J{{"drive", drive}, {"entry", entry}, {"name", n}}); };
        prompt(o);
    });
    adw_action_row_add_suffix(ADW_ACTION_ROW(here), nf);
    adw_action_row_add_suffix(ADW_ACTION_ROW(here), up);
    GtkWidget *hg = adw_preferences_group_new();
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(hg), here);
    {
        GtkWidget *crumbRow = gtk_list_box_row_new();
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(crumbRow), FALSE);
        gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(crumbRow), GTK_WIDGET(g_object_get_data(G_OBJECT(here), "crumbs")));
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(hg), crumbRow);
    }
    gtk_box_append(GTK_BOX(box), hg);
    if (jbool(b, "restricted")) {   // Roon's warning for a folder with IsRestrictedAccess
        GtkWidget *warn = label("Using this directory is not recommended in Roon. Using paths in this directory will most likely cause "
                                "usability and potentially data loss problems now, and in the future.", {"warning"});
        gtk_label_set_wrap(GTK_LABEL(warn), TRUE);
        gtk_label_set_xalign(GTK_LABEL(warn), 0);
        gtk_widget_set_name(warn, "picker-restricted");
        gtk_box_append(GTK_BOX(box), warn);
    }

    // folders
    JsonArray *entries = jarr(b, "entries");
    GtkWidget *fg = adw_preferences_group_new();
    for (guint i = 0; i < jlen(entries); ++i) {
        JsonObject *e = jat(entries, i);
        const std::string eoid = jstr(e, "oid");
        GtkWidget *row = adw_action_row_new();
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(e, "name").c_str());
        adw_action_row_add_prefix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name("folder-symbolic"));
        adw_action_row_add_suffix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name("go-next-symbolic"));
        if (jbool(e, "restricted")) {
            adw_action_row_set_subtitle(ADW_ACTION_ROW(row), "Using this directory is not recommended in Roon. Using paths in this directory will most likely cause "
                                                            "usability and potentially data loss problems now, and in the future.");
            adw_action_row_set_subtitle_lines(ADW_ACTION_ROW(row), 0);
        }
        else if (jbool(e, "readOnly"))
            adw_action_row_set_subtitle(ADW_ACTION_ROW(row), "Read-only");
        gtk_widget_set_name(row, ("picker-entry-" + jstr(e, "name")).c_str());
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
        on(row, "activated", [drive, eoid] { st().call("storageEntries", J{{"drive", drive}, {"entry", eoid}}); });
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(fg), row);
    }
    // ST-59: the folder's files after its folders, with Roon's size text; a file row is not a folder, a tap only selects it
    JsonArray *files = jarr(b, "files");
    for (guint i = 0; i < jlen(files); ++i) {
        JsonObject *e = jat(files, i);
        GtkWidget *row = adw_action_row_new();
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(e, "name").c_str());
        adw_action_row_add_prefix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name("text-x-generic-symbolic"));
        if (!jstr(e, "sizeText").empty())
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), label(jstr(e, "sizeText"), {"dim-label", "numeric"}));
        gtk_widget_set_name(row, ("picker-file-" + jstr(e, "name")).c_str());
        gtk_widget_add_css_class(row, "dim-label");
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(fg), row);
    }
    adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(fg), "Folder listing");
    if (!jstr(b, "error").empty())
        adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(fg), "Error loading folder");
    else if (!jlen(entries) && !jlen(files))
        adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(fg), "Empty folder");
    gtk_box_append(GTK_BOX(box), fg);
    gtk_box_append(GTK_BOX(p->content), box);
    gtk_widget_set_sensitive(p->select, !entry.empty());
    g_object_set_data_full(G_OBJECT(p->select), "pick-entry", g_strdup(entry.c_str()), g_free);
    g_object_set_data_full(G_OBJECT(p->select), "pick-path", g_strdup(path.c_str()), g_free);
}

void openPicker(std::function<void(const std::string &, const std::string &)> done, bool closeBrowse = false, const std::string &title = "Choose music storage folder", bool dropbox = false)
{
    auto p = std::make_shared<Picker>();
    p->done = std::move(done);
    p->dlg = adw_dialog_new();
    adw_dialog_set_title(p->dlg, title.c_str());
    adw_dialog_set_content_width(p->dlg, 480);
    adw_dialog_set_content_height(p->dlg, 620);
    GtkWidget *tv = adw_toolbar_view_new();
    GtkWidget *hdr = adw_header_bar_new();
    adw_header_bar_set_show_start_title_buttons(ADW_HEADER_BAR(hdr), FALSE);
    adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(hdr), FALSE);
    GtkWidget *cancel = gtk_button_new_with_label("Cancel");
    AdwDialog *dlg = p->dlg;
    onClick(cancel, [dlg] { adw_dialog_close(dlg); });
    p->select = gtk_button_new_with_label("Select this folder");
    gtk_widget_add_css_class(p->select, "suggested-action");
    gtk_widget_set_name(p->select, "picker-select");
    adw_header_bar_pack_start(ADW_HEADER_BAR(hdr), cancel);
    adw_header_bar_pack_end(ADW_HEADER_BAR(hdr), p->select);
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hdr);
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    p->content = vbox(0);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), p->content);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), sw);
    adw_dialog_set_child(p->dlg, tv);
    onClick(p->select, [p] {
        const char *e = static_cast<const char *>(g_object_get_data(G_OBJECT(p->select), "pick-entry"));
        const char *pa = static_cast<const char *>(g_object_get_data(G_OBJECT(p->select), "pick-path"));
        if (e && *e)
            p->done(e, pa ? pa : "");
        adw_dialog_close(p->dlg);   // the form's closing sends storageCloseBrowse, not this one
    });
    st().call("storageDrives", J{{"dropbox", dropbox}});
    st().watch(p->content, "storageBrowse", [p] { pickerRebuild(p); });
    if (closeBrowse)
        on(p->dlg, "closed", [] { st().call("storageCloseBrowse"); });
    presentOver(p->dlg);
}

// ============================================================================================
// Add / Edit dialog
// ============================================================================================
struct Form {
    bool edit = false;
    std::string oid, entry, path;
    bool canLocation = true, canOptions = true;
    std::vector<std::string> patterns;
    bool iTunes = true, playlists = true, schedule = false;
    int hours = 4;
    GtkWidget *folderRow = nullptr, *patternGroup = nullptr, *save = nullptr, *patternAdd = nullptr;
    std::vector<GtkWidget *> patternRows;
};

void patternsRebuild(const std::shared_ptr<Form> &f)
{
    for (GtkWidget *r : f->patternRows)
        adw_preferences_group_remove(ADW_PREFERENCES_GROUP(f->patternGroup), r);
    f->patternRows.clear();
    for (size_t i = 0; i < f->patterns.size(); ++i) {
        GtkWidget *row = actionRow(f->patterns[i]);
        GtkWidget *rm = iconButton("window-close-symbolic", "Remove", {"flat", "circular"});
        gtk_widget_set_valign(rm, GTK_ALIGN_CENTER);
        gtk_widget_set_name(rm, ("form-pattern-remove-" + std::to_string(i)).c_str());
        onClick(rm, [f, i] {
            if (i < f->patterns.size()) {
                f->patterns.erase(f->patterns.begin() + long(i));
                patternsRebuild(f);
            }
        });
        adw_action_row_add_suffix(ADW_ACTION_ROW(row), rm);
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(f->patternGroup), row);
        f->patternRows.push_back(row);
    }
}

void openForm(JsonObject *loc)
{
    auto f = std::make_shared<Form>();
    JsonObject *cfg = jobj(loc, "config");
    JsonArray *defaults = jarr(st().propObj("storage"), "defaultIgnorePatterns");
    f->edit = loc != nullptr;
    if (loc) {
        f->oid = jstr(loc, "oid");
        f->path = jstr(loc, "path");
        f->canLocation = jbool(loc, "canEditLocation");
        f->canOptions = jbool(loc, "canEditOptions");
        JsonArray *pats = jarr(cfg, "ignorePatterns");
        for (guint i = 0; i < jlen(pats); ++i)
            f->patterns.push_back(jstrAt(pats, i));
        f->iTunes = !jbool(cfg, "ignoreItunes");
        f->playlists = !jbool(cfg, "ignorePlaylists");
        f->schedule = jbool(cfg, "schedule");
        f->hours = int(jint(cfg, "rescanDelay", 4));
    } else {
        JsonArray *pats = defaults;
        for (guint i = 0; i < jlen(pats); ++i)
            f->patterns.push_back(jstrAt(pats, i));
    }
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, f->edit ? "Edit storage location" : "Add storage location");
    adw_dialog_set_content_width(d, 520);
    adw_dialog_set_content_height(d, 720);
    GtkWidget *tv = adw_toolbar_view_new();
    GtkWidget *hdr = adw_header_bar_new();
    adw_header_bar_set_show_start_title_buttons(ADW_HEADER_BAR(hdr), FALSE);
    adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(hdr), FALSE);
    GtkWidget *cancel = gtk_button_new_with_label("Cancel");
    gtk_widget_set_name(cancel, "form-cancel");
    onClick(cancel, [d] { adw_dialog_close(d); });
    f->save = gtk_button_new_with_label(f->edit ? "Save" : "Add");
    gtk_widget_add_css_class(f->save, "suggested-action");
    gtk_widget_set_name(f->save, "form-save");
    adw_header_bar_pack_start(ADW_HEADER_BAR(hdr), cancel);
    adw_header_bar_pack_end(ADW_HEADER_BAR(hdr), f->save);
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hdr);
    GtkWidget *page = adw_preferences_page_new();

    GtkWidget *g1 = group(page, "Folder", "Roon will scan this folder, and any supported files it finds will be added to your library. It will also monitor this folder for future imports.");
    f->folderRow = actionRow("Folder", f->path.empty() ? "No folder chosen yet." : f->path);
    gtk_widget_set_name(f->folderRow, "form-folder");
    GtkWidget *browse = rowButton("Browse…", [f] {
        openPicker([f](const std::string &entry, const std::string &path) {
            f->entry = entry;
            f->path = path;
            setSubtitle(f->folderRow, path);
            gtk_widget_set_sensitive(f->save, TRUE);
        });
    });
    gtk_widget_set_name(browse, "form-browse");
    gtk_widget_set_sensitive(browse, f->canLocation);
    adw_action_row_add_suffix(ADW_ACTION_ROW(f->folderRow), browse);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g1), f->folderRow);
    gtk_widget_set_sensitive(f->save, f->edit);

    GtkWidget *g2 = group(page, "Options");
    auto sw = [&](const char *title, const char *sub, const char *name, bool active, std::function<void(bool)> set) {
        GtkWidget *row = adw_switch_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), title);
        adw_action_row_set_subtitle(ADW_ACTION_ROW(row), sub);
        adw_switch_row_set_active(ADW_SWITCH_ROW(row), active);
        gtk_widget_set_name(row, name);
        gtk_widget_set_sensitive(row, f->canOptions);
        on(row, "notify::active", [row, set] { set(adw_switch_row_get_active(ADW_SWITCH_ROW(row))); });
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g2), row);
    };
    sw("Import iTunes playlists", "If an iTunes XML is found in this folder, Roon will import any iTunes playlists into your library.", "form-itunes", f->iTunes,
       [f](bool v) { f->iTunes = v; });
    sw("Import other playlists", "If any M3U files are found in this folder, Roon will import them into your library.", "form-playlists", f->playlists, [f](bool v) { f->playlists = v; });
    gtk_widget_set_visible(g2, !f->edit || f->canOptions);
    GtkWidget *combo = adw_combo_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(combo), "Automatic rescan interval");
    adw_action_row_set_subtitle(ADW_ACTION_ROW(combo), "Any changes reported by this folder will automatically be reflected in Roon. This setting will determine how often the folder will also be rescanned for changes.");
    GtkStringList *sl = gtk_string_list_new(nullptr);
    guint selIdx = 3;
    for (size_t i = 0; i + 1 < std::size(kIntervals); ++i) {   // "Schedule" is its own switch below
        gtk_string_list_append(sl, kIntervals[i].text);
        if (kIntervals[i].hours == f->hours)
            selIdx = guint(i);
    }
    adw_combo_row_set_model(ADW_COMBO_ROW(combo), G_LIST_MODEL(sl));
    g_object_unref(sl);
    adw_combo_row_set_selected(ADW_COMBO_ROW(combo), selIdx);
    gtk_widget_set_name(combo, "form-interval");
    gtk_widget_set_sensitive(combo, f->canOptions);
    on(combo, "notify::selected", [combo, f] {
        const guint i = adw_combo_row_get_selected(ADW_COMBO_ROW(combo));
        if (i + 1 < std::size(kIntervals))
            f->hours = kIntervals[i].hours;
    });
    // network shares only: the rescan interval and "Schedule"
    GtkWidget *g3 = group(page, nullptr);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g3), combo);
    GtkWidget *schedRow = adw_switch_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(schedRow), "Schedule");
    adw_action_row_set_subtitle(ADW_ACTION_ROW(schedRow), "Only rescan during scheduled background work.");
    adw_switch_row_set_active(ADW_SWITCH_ROW(schedRow), f->schedule);
    gtk_widget_set_name(schedRow, "form-schedule");
    on(schedRow, "notify::active", [schedRow, f] { f->schedule = adw_switch_row_get_active(ADW_SWITCH_ROW(schedRow)); });
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g3), schedRow);
    gtk_widget_set_visible(g3, jstr(loc, "type") == "CIFSShare");

    f->patternGroup = group(page, "Ignored paths", "Folders matching any of these patterns will be skipped when Roon scans.");
    gtk_widget_set_sensitive(f->patternGroup, f->canOptions);
    GtkWidget *add = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(add), "Add a pattern");
    adw_entry_row_set_show_apply_button(ADW_ENTRY_ROW(add), TRUE);
    gtk_widget_set_name(add, "form-pattern-add");
    // Roon's hint under the field: how Enter adds, or how many it will add
    GtkWidget *hint = label("Press Enter to add. Separate several with a semi-colon ( ; )", {"caption", "dim-label"});
    gtk_widget_set_margin_top(hint, sp::s);
    on(add, "changed", [add, hint] {
        const std::string t = gtk_editable_get_text(GTK_EDITABLE(add));
        int n = 0;
        size_t pos = 0;
        while (pos <= t.size()) {
            size_t semi = t.find(';', pos);
            if (semi == std::string::npos)
                semi = t.size();
            if (t.substr(pos, semi - pos).find_first_not_of(" \t") != std::string::npos)
                ++n;
            pos = semi + 1;
        }
        gtk_label_set_text(GTK_LABEL(hint), n > 1 ? ("Enter adds " + std::to_string(n) + " patterns.").c_str() : "Press Enter to add. Separate several with a semi-colon ( ; )");
    });
    on(add, "apply", [add, f] {
        std::string t = gtk_editable_get_text(GTK_EDITABLE(add));
        size_t pos = 0;
        while (pos <= t.size()) {
            size_t semi = t.find(';', pos);
            if (semi == std::string::npos)
                semi = t.size();
            std::string one = t.substr(pos, semi - pos);
            const size_t a = one.find_first_not_of(" \t"), b = one.find_last_not_of(" \t");
            if (a != std::string::npos && std::find(f->patterns.begin(), f->patterns.end(), one.substr(a, b - a + 1)) == f->patterns.end())
                f->patterns.push_back(one.substr(a, b - a + 1));
            pos = semi + 1;
        }
        gtk_editable_set_text(GTK_EDITABLE(add), "");
        patternsRebuild(f);
    });
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(f->patternGroup), add);
    patternsRebuild(f);
    GtkWidget *hg = group(page, nullptr);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(hg), hint);
    f->patternAdd = add;

    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), page);
    adw_dialog_set_child(d, tv);
    auto waiting = resultBanner(ADW_TOOLBAR_VIEW(tv), d, f->edit ? "storageEdit" : "storageAdd");
    onClick(f->save, [d, f, waiting] {
        // Save also takes a pattern still in the field
        if (f->patternAdd && *gtk_editable_get_text(GTK_EDITABLE(f->patternAdd)))
            g_signal_emit_by_name(f->patternAdd, "apply");
        J args{{"ignorePatterns", Jv::strings(f->patterns)}, {"ignoreItunes", !f->iTunes}, {"ignorePlaylists", !f->playlists}, {"rescanDelay", f->hours}, {"schedule", f->schedule}};
        if (f->edit) {
            args.set("oid", f->oid);
            if (!f->entry.empty())
                args.set("entry", f->entry);
            *waiting = jint(st().propObj("callResult"), "seq", 0);
            st().call("storageEdit", args);
        } else {
            if (f->entry.empty())
                return;
            args.set("entry", f->entry);
            *waiting = jint(st().propObj("callResult"), "seq", 0);
            st().call("storageAdd", args);
        }
    });
    on(d, "closed", [] { st().call("storageCloseBrowse"); });   // after storageAdd / storageEdit
    presentOver(d);
}

// ============================================================================================
// the rows
// ============================================================================================
GtkWidget *rowMenu(JsonObject *l)
{
    const std::string oid = jstr(l, "oid");
    struct Item {
        const char *text, *name;
        bool show;
        std::function<void()> fn;
    };
    const bool enabled = jbool(l, "isEnabled");
    auto copy = std::make_shared<J>(l);
    std::vector<Item> items = {
        {"Force rescan", "storage-rescan", jbool(l, "canRescan"), [oid] { st().call("storageRescan", J{{"oid", oid}}); }},
        {enabled ? "Disable" : "Enable", enabled ? "storage-disable" : "storage-enable", jbool(l, "canEnableDisable"),
         [oid, enabled] { st().call(enabled ? "storageDisable" : "storageEnable", J{{"oid", oid}}); }},
        {"Edit", "storage-edit", jbool(l, "canEditLocation") || jbool(l, "canEditOptions"), [copy] { openForm(copy->obj()); }},
        {"Remove", "storage-remove", jbool(l, "canRemove"), [oid] { st().call("storageRemove", J{{"oid", oid}}); }},
    };
    GtkWidget *mb = gtk_menu_button_new();
    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(mb), "view-more-symbolic");
    addClasses(mb, {"flat", "circular"});
    gtk_widget_set_valign(mb, GTK_ALIGN_CENTER);
    gtk_widget_set_tooltip_text(mb, "More");
    gtk_widget_set_name(mb, "storage-menu");
    GtkWidget *pop = gtk_popover_new();
    GtkWidget *box = vbox(sp::xs);
    setMargins(box, sp::s);
    int shown = 0;
    for (Item &it : items) {
        if (!it.show)
            continue;
        ++shown;
        GtkWidget *b = gtk_button_new();
        addClasses(b, {"flat", "menu-entry"});
        gtk_button_set_child(GTK_BUTTON(b), label(it.text));
        gtk_widget_set_name(b, it.name);
        auto fn = it.fn;
        onClick(b, [pop, fn] {
            gtk_popover_popdown(GTK_POPOVER(pop));
            fn();
        });
        gtk_box_append(GTK_BOX(box), b);
    }
    gtk_popover_set_child(GTK_POPOVER(pop), box);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(mb), pop);
    gtk_widget_set_visible(mb, shown > 0);
    return mb;
}

// win_confirm_legacy_itunes_remove
void confirmItunesRemove(const std::string &oid)
{
    AdwDialog *d = adw_alert_dialog_new("Remove iTunes library", nullptr);
    GtkWidget *box = vbox(sp::m);
    gtk_box_append(GTK_BOX(box), webLabel("Roon has a new and improved way to import your iTunes library and playlists."));
    gtk_box_append(GTK_BOX(box), webLabel("You can continue to use Roon's previous iTunes integration for now, but this functionality is no longer available to new "
                                          "users and may eventually be phased out. Finally, because our older iTunes functionality has been replaced, "
                                          "<span weight=\"medium\">removing this iTunes library from Roon cannot be undone.</span>"));
    GtkWidget *ck = gtk_check_button_new_with_label("I understand that I will not be able to undo this");
    gtk_widget_set_name(ck, "itunes-understand");
    gtk_box_append(GTK_BOX(box), ck);
    adw_alert_dialog_set_extra_child(ADW_ALERT_DIALOG(d), box);
    adw_alert_dialog_add_responses(ADW_ALERT_DIALOG(d), "cancel", "Cancel", "ok", "Ok", nullptr);
    adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(d), "ok", ADW_RESPONSE_DESTRUCTIVE);
    adw_alert_dialog_set_response_enabled(ADW_ALERT_DIALOG(d), "ok", FALSE);
    adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(d), "cancel");
    on(ck, "toggled", [d, ck] { adw_alert_dialog_set_response_enabled(ADW_ALERT_DIALOG(d), "ok", gtk_check_button_get_active(GTK_CHECK_BUTTON(ck))); });
    g_signal_connect_data(d, "response", cb(+[](AdwAlertDialog *, const char *resp, gpointer ud) {
        if (g_strcmp0(resp, "ok") == 0)
            st().call("storageRemove", J{{"oid", *static_cast<std::string *>(ud)}});
    }), new std::string(oid), +[](gpointer p2, GClosure *) { delete static_cast<std::string *>(p2); }, GConnectFlags(0));
    presentOver(d);
}

} // namespace

// win_importlocation_picker: where dropped files are copied ("<N> GB free", the offline reason), "Add location".
void importLocationPicker(std::function<void(const std::string &oid)> chosen)
{
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, "Import location");
    adw_dialog_set_content_width(d, 440);
    GtkWidget *tv = adw_toolbar_view_new();
    GtkWidget *hdr = adw_header_bar_new();
    adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(hdr), FALSE);
    adw_header_bar_set_show_start_title_buttons(ADW_HEADER_BAR(hdr), FALSE);
    GtkWidget *cancel = gtk_button_new_with_label("Cancel");
    onClick(cancel, [d] { adw_dialog_close(d); });
    adw_header_bar_pack_start(ADW_HEADER_BAR(hdr), cancel);
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hdr);
    GtkWidget *page = adw_preferences_page_new();
    GtkWidget *g = group(page, nullptr);
    auto fn = std::make_shared<std::function<void(const std::string &)>>(std::move(chosen));
    dynamicRows(g, {"importLocations", "storage"}, [g, d, fn](std::vector<GtkWidget *> &rows) {
        JsonObject *il = st().propObj("importLocations");
        JsonArray *items = jarr(il, "items");
        if (!jlen(items))
            items = jarr(st().propObj("storage"), "importLocations");
        const std::string missing = jstr(st().propObj("storage"), "importLocationMissingText");
        adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(g), missing.empty() ? nullptr : missing.c_str());
        for (guint i = 0; i < jlen(items); ++i) {
            JsonObject *it = jat(items, i);
            const std::string oid = jstr(it, "oid");
            const bool online = jbool(it, "online", jbool(it, "isOnline", true));
            std::string sub = jstr(it, "freeText");
            if (!online && !jstr(it, "offlineReason").empty())
                sub += (sub.empty() ? "" : " \u00b7 ") + jstr(it, "offlineReason");
            GtkWidget *row = actionRow(jstr(it, "name"), sub);
            adw_action_row_add_prefix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name("folder-music-symbolic"));
            if (jbool(it, "current"))
                adw_action_row_add_suffix(ADW_ACTION_ROW(row), checkMark());
            gtk_widget_set_sensitive(row, online);
            gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
            gtk_widget_set_name(row, "import-location");
            on(row, "activated", [d, fn, oid] {
                st().call("storageSetImportLocation", J{{"oid", oid}});
                adw_dialog_close(d);
                if (*fn)
                    (*fn)(oid);
            });
            rows.push_back(row);
        }
        GtkWidget *add = adw_button_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(add), "Add location");
        adw_button_row_set_start_icon_name(ADW_BUTTON_ROW(add), "list-add-symbolic");
        gtk_widget_set_name(add, "import-location-add");
        on(add, "activated", [d] {
            adw_dialog_close(d);
            openForm(nullptr);
        });
        rows.push_back(add);
    });
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), page);
    adw_dialog_set_child(d, tv);
    presentOver(d);
}

GtkWidget *storagePage()
{
    GtkWidget *page = adw_preferences_page_new();
    adw_preferences_page_set_name(ADW_PREFERENCES_PAGE(page), "storage");
    adw_preferences_page_set_title(ADW_PREFERENCES_PAGE(page), "Storage");
    adw_preferences_page_set_icon_name(ADW_PREFERENCES_PAGE(page), "drive-harddisk-symbolic");
    // What Roon OS says about its drives, where there is something
    GtkWidget *trouble = group(page, "Storage problems");
    gtk_widget_set_name(trouble, "storage-problems");
    dynamicRows(trouble, {"storage"}, [trouble](std::vector<GtkWidget *> &rows) {
        JsonObject *s = st().propObj("storage");
        JsonArray *issues = jarr(s, "issues");
        gtk_widget_set_visible(trouble, jlen(issues) > 0);
        for (guint i = 0; i < jlen(issues); ++i) {
            JsonObject *is = jat(issues, i);
            const std::string drive = jstr(is, "drive"), text = jstr(is, "text"), key = jstr(is, "key");
            const bool snoozed = jbool(is, "snoozed");
            GtkWidget *row = actionRow(jstr(is, "title"), drive + (drive.empty() || text.empty() ? "" : "\n") + text);
            adw_action_row_set_subtitle_lines(ADW_ACTION_ROW(row), 0);
            gtk_widget_set_name(row, ("storage-issue-" + key).c_str());
            if (jstr(is, "severity") == "error" && !snoozed)
                gtk_widget_add_css_class(row, "failed-row");
            GtkWidget *later = rowButton(snoozed ? "Reminder tomorrow" : "Remind me tomorrow", [key] { st().call("storageIssueSnooze", J{{"key", key}}); });
            gtk_widget_set_name(later, ("storage-snooze-" + key).c_str());
            gtk_widget_set_sensitive(later, !snoozed);
            gtk_widget_set_margin_start(later, sp::s);
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), later);
            rows.push_back(row);
        }
        const std::string url = jstr(s, "issuesUrl");
        if (jlen(issues) && !url.empty()) {
            GtkWidget *row = actionRow("Open Roon OS Storage settings");
            gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name("adw-external-link-symbolic"));
            on(row, "activated", [url] { app().openUri(url); });
            gtk_widget_set_name(row, "storage-issues-url");
            rows.push_back(row);
        }
    });
    GtkWidget *g = group(page, "Folders", kIntro);
    GtkWidget *add = rowButton("Add folder", [] { openForm(nullptr); }, {"suggested-action"});
    gtk_widget_set_name(add, "storage-add");
    groupSuffix(g, add);
    dynamicRows(g, {"storage"}, [](std::vector<GtkWidget *> &rows) {
        JsonArray *locs = jarr(st().propObj("storage"), "locations");
        for (guint i = 0; i < jlen(locs); ++i) {
            JsonObject *l = jat(locs, i);
            GtkWidget *row = actionRow(jstr(l, "name"), stateText(l));
            adw_action_row_set_subtitle_lines(ADW_ACTION_ROW(row), 0);
            adw_action_row_add_prefix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name(jstr(l, "type") == "CIFSShare" ? "network-server-symbolic" : "folder-music-symbolic"));
            gtk_widget_set_name(row, ("storage-row-" + jstr(l, "oid")).c_str());
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), rowMenu(l));
            rows.push_back(row);
        }
        if (!jlen(locs))
            rows.push_back(actionRow("No folders yet", "Add a folder and Roon starts importing what is in it."));
    });
    // iTunes Libraries (Roon 1.2 and older): only on a Core that still has them
    GtkWidget *it = group(page, "iTunes Libraries (Roon 1.2 and older)");
    gtk_widget_set_name(it, "storage-itunes");
    dynamicRows(it, {"storage"}, [it](std::vector<GtkWidget *> &rows) {
        JsonObject *itunes = jobj(st().propObj("storage"), "itunes");
        JsonArray *locs = jarr(itunes, "locations");
        gtk_widget_set_visible(it, jbool(itunes, "supported") && jlen(locs) > 0);
        for (guint i = 0; i < jlen(locs); ++i) {
            JsonObject *l = jat(locs, i);
            GtkWidget *row = actionRow(jstr(l, "name"), jbool(l, "isOnline", true) ? std::string() : offlineText(jstr(l, "offlineReason")));
            adw_action_row_add_prefix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name("folder-music-symbolic"));
            if (jbool(l, "canRemove", true)) {
                const std::string oid = jstr(l, "oid");
                GtkWidget *rm = rowButton("Remove", [oid] { confirmItunesRemove(oid); }, {"flat"});
                gtk_widget_set_name(rm, "storage-itunes-remove");
                adw_action_row_add_suffix(ADW_ACTION_ROW(row), rm);
            }
            rows.push_back(row);
        }
    });
    // where dropped files are copied
    GtkWidget *ig = group(page, nullptr);
    GtkWidget *loc = actionRow("Import location", "");
    GtkWidget *change = rowButton("Change", [] { importLocationPicker({}); }, {"flat"});
    gtk_widget_set_name(change, "storage-import-location");
    adw_action_row_add_suffix(ADW_ACTION_ROW(loc), change);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(ig), loc);
    st().watchMany(loc, {"importLocations", "storage"}, [loc] {
        JsonArray *items = jarr(st().propObj("importLocations"), "items");
        std::string cur;
        for (guint i = 0; i < jlen(items); ++i)
            if (jbool(jat(items, i), "current") || jlen(items) == 1)
                cur = jstr(jat(items, i), "name") + (jstr(jat(items, i), "freeText").empty() ? "" : " \u00b7 " + jstr(jat(items, i), "freeText"));
        const std::string missing = jstr(st().propObj("storage"), "importLocationMissingText");
        setSubtitle(loc, !missing.empty() ? missing : cur);
    });
    return page;
}

void openStorageForm(JsonObject *loc) { openForm(loc); }

void pickCoreFolder(std::function<void(const std::string &, const std::string &)> done, const std::string &title) { openPicker(std::move(done), true, title, true); }

} // namespace sui
} // namespace loom::gtk
