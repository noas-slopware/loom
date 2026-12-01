// Roon's album / track metadata editor (Edit album… / Edit track…, Ctrl+I): a dialog over the editInfo prop.
// editLoad opens it, editSave writes the fields that changed, editClear goes out whenever it closes.
// Each text field shows the layer it comes from (your edit, Roon's metadata or your file) and lets you
// pick another one: the pref goes back to the daemon exactly as editInfo's units describe it.
#include "menus.h"

#include "app.h"
#include "widgets.h"

#include <adwaita.h>

#include <algorithm>
#include <memory>
#include <regex>
#include <set>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

struct Field {
    std::string key, title;
    bool date = false, required = false;
    GtkWidget *row = nullptr, *source = nullptr;
    std::string loaded, pref, prefLoaded;   // text as loaded, the layer now chosen, the layer Roon had
    std::string file, meta, edit;
    bool hasFile = false, hasMeta = false, hasEdit = false;
    bool textDirty = false, quiet = false;
};

struct Editor {
    AdwDialog *dialog = nullptr;
    GtkWidget *save = nullptr, *revert = nullptr, *stack = nullptr, *body = nullptr;
    std::string kind, oid;
    std::vector<std::unique_ptr<Field>> fields;
    // genres (albums)
    std::vector<std::string> genres, genresLoaded;
    GtkWidget *genreBox = nullptr;
    // bools
    GtkWidget *hiddenRow = nullptr, *pickRow = nullptr;
    bool hiddenLoaded = false, pickLoaded = false;
    std::string builtFor;   // signature of what the body shows
    bool saved = false;
};

bool validDate(const std::string &t)
{
    static const std::regex re(R"(^\s*(\d{4})(-(\d{1,2})(-(\d{1,2}))?)?\s*$)");
    std::smatch m;
    if (t.find_first_not_of(" \t") == std::string::npos)
        return true;
    if (!std::regex_match(t, m, re))
        return false;
    const int mo = m[3].matched ? std::atoi(m[3].str().c_str()) : 0, d = m[5].matched ? std::atoi(m[5].str().c_str()) : 0;
    return mo <= 12 && d <= 31 && !(m[3].matched && mo == 0) && !(m[5].matched && d == 0);
}

std::string sourceName(const std::string &pref)
{
    return pref == "edit" ? "Edited" : pref == "file" ? "Your file" : "Roon";
}

bool dirty(const Editor *e)
{
    for (const auto &f : e->fields)
        if (f->textDirty || f->pref != f->prefLoaded)
            return true;
    if (e->kind == "album" && e->genres != e->genresLoaded)
        return true;
    if (e->hiddenRow && adw_switch_row_get_active(ADW_SWITCH_ROW(e->hiddenRow)) != e->hiddenLoaded)
        return true;
    if (e->pickRow && adw_switch_row_get_active(ADW_SWITCH_ROW(e->pickRow)) != e->pickLoaded)
        return true;
    return false;
}

bool valid(const Editor *e)
{
    for (const auto &f : e->fields) {
        const std::string t = gtk_editable_get_text(GTK_EDITABLE(f->row));
        if (f->date && !validDate(t))
            return false;
        if (f->required && f->pref == "edit" && t.find_first_not_of(" \t") == std::string::npos)
            return false;
    }
    return true;
}

void refreshState(Editor *e)
{
    for (const auto &f : e->fields) {
        const std::string t = gtk_editable_get_text(GTK_EDITABLE(f->row));
        const bool bad = (f->date && !validDate(t)) || (f->required && f->pref == "edit" && t.find_first_not_of(" \t") == std::string::npos);
        if (bad)
            gtk_widget_add_css_class(f->row, "error");
        else
            gtk_widget_remove_css_class(f->row, "error");
        if (f->source)
            gtk_label_set_text(GTK_LABEL(f->source), sourceName(f->pref).c_str());
    }
    if (e->save)
        gtk_widget_set_sensitive(e->save, dirty(e) && valid(e));
}

// The field's layer menu: Roon's metadata / your file / your earlier edit.
GtkWidget *layerMenu(Editor *e, Field *f)
{
    GtkWidget *mb = gtk_menu_button_new();
    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(mb), "view-more-symbolic");
    addClasses(mb, {"flat"});
    gtk_widget_set_valign(mb, GTK_ALIGN_CENTER);
    gtk_widget_set_tooltip_text(mb, "Metadata preference");
    gtk_widget_set_name(mb, ("edit-prefs-" + f->key).c_str());
    GtkWidget *pop = gtk_popover_new();
    GtkWidget *box = vbox(4);
    setMargins(box, 8);
    gtk_widget_set_size_request(box, 280, -1);
    gtk_box_append(GTK_BOX(box), label("Metadata preference", {"heading"}));
    GtkWidget *hint = label("Roon uses data from its own metadata databases and your files to present you with the data you see. If you prefer some fields to come from files vs Roon, you can set that up here.",
                            {"dim-label", "caption"});
    gtk_label_set_wrap(GTK_LABEL(hint), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(hint), 34);
    gtk_box_append(GTK_BOX(box), hint);
    struct Layer {
        const char *pref, *text;
        bool has;
        std::string value;
    };
    const Layer layers[] = {{"meta", "Prefer Roon's data", f->hasMeta, f->meta}, {"file", "Prefer file data", f->hasFile, f->file},
                            {"edit", "Your edit", f->hasEdit && f->edit != f->loaded, f->edit}};
    for (const Layer &l : layers) {
        if (!l.has)
            continue;
        GtkWidget *b = gtk_button_new();
        addClasses(b, {"flat"});
        GtkWidget *col = vbox(0);
        gtk_box_append(GTK_BOX(col), label(l.text));
        GtkWidget *v = label(l.value.empty() ? "No value" : l.value, {"dim-label", "caption"});
        gtk_label_set_ellipsize(GTK_LABEL(v), PANGO_ELLIPSIZE_END);
        gtk_label_set_max_width_chars(GTK_LABEL(v), 32);
        gtk_box_append(GTK_BOX(col), v);
        gtk_button_set_child(GTK_BUTTON(b), col);
        gtk_widget_set_name(b, (std::string("edit-layer-") + f->key + "-" + l.pref).c_str());
        const std::string pref = l.pref, value = l.value;
        onClick(b, [e, f, pop, pref, value] {
            f->quiet = true;
            gtk_editable_set_text(GTK_EDITABLE(f->row), value.c_str());
            f->quiet = false;
            f->pref = pref;
            f->textDirty = pref == "edit" && value != f->loaded;
            gtk_popover_popdown(GTK_POPOVER(pop));
            refreshState(e);
        });
        gtk_box_append(GTK_BOX(box), b);
    }
    gtk_popover_set_child(GTK_POPOVER(pop), box);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(mb), pop);
    return mb;
}

void addField(Editor *e, GtkWidget *group, JsonObject *info, const char *key, const char *title, bool date, bool required)
{
    JsonObject *u = jobj(info, key);
    if (!u)
        return;
    auto f = std::make_unique<Field>();
    Field *fp = f.get();
    fp->key = key;
    fp->title = title;
    fp->date = date;
    fp->required = required;
    fp->loaded = jstr(u, "value");
    fp->pref = fp->prefLoaded = jstr(u, "preference").empty() ? "meta" : jstr(u, "preference");
    fp->file = jstr(u, "file");
    fp->meta = jstr(u, "meta");
    fp->edit = jstr(u, "edit");
    fp->hasFile = jbool(u, "hasFile");
    fp->hasMeta = jbool(u, "hasMeta");
    fp->hasEdit = jbool(u, "hasEdit");
    fp->row = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(fp->row), title);
    gtk_widget_set_name(fp->row, (std::string("edit-") + key).c_str());
    gtk_editable_set_text(GTK_EDITABLE(fp->row), fp->loaded.c_str());
    if (date)
        gtk_widget_set_tooltip_text(fp->row, "A year, a year and month, or a full date like 1999-12-31.");
    fp->source = label(sourceName(fp->pref), {"dim-label", "caption"});
    gtk_widget_set_valign(fp->source, GTK_ALIGN_CENTER);
    adw_entry_row_add_suffix(ADW_ENTRY_ROW(fp->row), fp->source);
    if (fp->hasFile || fp->hasMeta || fp->hasEdit)
        adw_entry_row_add_suffix(ADW_ENTRY_ROW(fp->row), layerMenu(e, fp));
    on(fp->row, "changed", [e, fp] {
        if (fp->quiet)
            return;
        const std::string t = gtk_editable_get_text(GTK_EDITABLE(fp->row));
        fp->textDirty = t != fp->loaded;
        fp->pref = fp->textDirty ? "edit" : fp->prefLoaded;
        refreshState(e);
    });
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(group), fp->row);
    e->fields.push_back(std::move(f));
}

void rebuildGenres(Editor *e)
{
    clearChildren(e->genreBox);
    for (size_t i = 0; i < e->genres.size(); ++i) {
        GtkWidget *chip = hbox(2);
        addClasses(chip, {"genre-edit-chip"});
        gtk_box_append(GTK_BOX(chip), label(e->genres[i]));
        GtkWidget *x = iconButton("window-close-symbolic", "Remove genre", {"flat", "circular"});
        gtk_widget_set_name(x, ("edit-genre-remove-" + std::to_string(i)).c_str());
        onClick(x, [e, i] {
            e->genres.erase(e->genres.begin() + long(i));
            rebuildGenres(e);
            refreshState(e);
        });
        gtk_box_append(GTK_BOX(chip), x);
        adw_wrap_box_append(ADW_WRAP_BOX(e->genreBox), chip);
    }
    if (e->genres.empty())
        adw_wrap_box_append(ADW_WRAP_BOX(e->genreBox), label("No genres.", {"dim-label"}));
}

// What the editor sends: only what changed.
J saveFields(Editor *e)
{
    J fields;
    for (const auto &f : e->fields) {
        if (!f->textDirty && f->pref == f->prefLoaded)
            continue;
        const std::string t = gtk_editable_get_text(GTK_EDITABLE(f->row));
        if (f->pref == "edit")
            fields.set(f->key.c_str(), J{{"pref", "edit"}, {"value", t}});
        else
            fields.set(f->key.c_str(), J{{"pref", f->pref}});
    }
    if (e->kind == "album" && e->genres != e->genresLoaded)
        fields.set("genres", J{{"values", Jv::strings(e->genres)}});
    if (e->hiddenRow && adw_switch_row_get_active(ADW_SWITCH_ROW(e->hiddenRow)) != e->hiddenLoaded)
        fields.set("hidden", bool(adw_switch_row_get_active(ADW_SWITCH_ROW(e->hiddenRow))));
    if (e->pickRow && adw_switch_row_get_active(ADW_SWITCH_ROW(e->pickRow)) != e->pickLoaded)
        fields.set("pick", J{{"pref", "edit"}, {"value", bool(adw_switch_row_get_active(ADW_SWITCH_ROW(e->pickRow)))}});
    return fields;
}

// Roon's "Revert edits": every field that has an edit goes back to the layer under it.
J revertFields(JsonObject *info, const std::string &kind)
{
    J fields;
    const char *keys[] = {"title", "version", "originalReleaseDate", "releaseDate", "performanceStartDate", "performanceEndDate"};
    for (const char *k : keys) {
        JsonObject *u = jobj(info, k);
        if (!u || !jbool(u, "hasEdit"))
            continue;
        const bool file = jbool(u, "hasFile") && (!jbool(u, "hasMeta") || jstr(u, "preference") == "file");
        fields.set(k, J{{"pref", file ? "file" : "meta"}});
    }
    if (JsonObject *p = jobj(info, "pick"); p && jbool(p, "hasEdit"))
        fields.set("pick", J{{"pref", jbool(p, "hasMeta") ? "meta" : "file"}});
    if (JsonObject *h = jobj(info, "hidden"); h && jbool(h, "hasEdit"))
        fields.set("hidden", false);
    if (kind == "album")
        if (JsonObject *g = jobj(info, "genres"); g && jbool(g, "hasEdit")) {
            std::vector<std::string> v;
            for (const char *which : {"meta", "file"})
                for (guint i = 0; i < jlen(jarr(g, which)); ++i) {
                    const std::string s = jstrAt(jarr(g, which), i);
                    if (std::find(v.begin(), v.end(), s) == v.end())
                        v.push_back(s);
                }
            fields.set("genres", J{{"values", Jv::strings(v)}});
        }
    return fields;
}

bool anyEdit(JsonObject *info, const std::string &kind)
{
    for (const char *k : {"title", "version", "originalReleaseDate", "releaseDate", "performanceStartDate", "performanceEndDate", "pick", "hidden", "genres"})
        if (JsonObject *u = jobj(info, k); u && jbool(u, "hasEdit") && (kind == "album" || std::string(k) != "genres"))
            return true;
    return false;
}

void build(Editor *e, JsonObject *info)
{
    e->fields.clear();
    e->genres.clear();
    e->genresLoaded.clear();
    e->hiddenRow = e->pickRow = nullptr;
    GtkWidget *page = adw_preferences_page_new();
    // header: what is being edited
    GtkWidget *hg = adw_preferences_group_new();
    JsonObject *header = jobj(info, "header");
    adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(hg), jstr(header, "title").empty() ? (e->kind == "album" ? "Album" : "Track") : jstr(header, "title").c_str());
    adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(hg), jstr(header, "performedBy").c_str());
    GtkWidget *g = adw_preferences_group_new();
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(hg));
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g));
    addField(e, g, info, "title", "Title", false, true);
    if (e->kind == "album") {
        addField(e, g, info, "version", "Version", false, false);
        addField(e, g, info, "originalReleaseDate", "Original release date", true, false);
        addField(e, g, info, "releaseDate", "Release date", true, false);
    } else {
        addField(e, g, info, "performanceStartDate", "Recording start date", true, false);
        addField(e, g, info, "performanceEndDate", "Recording end date", true, false);
    }
    if (e->kind == "album") {
        GtkWidget *gg = adw_preferences_group_new();
        adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(gg), "Genres");
        e->genreBox = adw_wrap_box_new();
        adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(e->genreBox), 6);
        adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(e->genreBox), 6);
        gtk_widget_set_margin_bottom(e->genreBox, 6);
        JsonArray *vals = jarr(jobj(info, "genres"), "values");
        for (guint i = 0; i < jlen(vals); ++i)
            e->genres.push_back(jstrAt(vals, i));
        e->genresLoaded = e->genres;
        GtkWidget *add = adw_entry_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(add), "Search for genre");
        gtk_widget_set_name(add, "edit-genre-add");
        GtkWidget *plus = iconButton("list-add-symbolic", "Add genre", {"flat", "circular"});
        gtk_widget_set_name(plus, "edit-genre-add-button");
        gtk_widget_set_valign(plus, GTK_ALIGN_CENTER);
        adw_entry_row_add_suffix(ADW_ENTRY_ROW(add), plus);
        auto addGenre = [e, add] {
            std::string t = gtk_editable_get_text(GTK_EDITABLE(add));
            t.erase(0, t.find_first_not_of(" \t"));
            if (const size_t last = t.find_last_not_of(" \t"); last != std::string::npos)
                t.erase(last + 1);
            if (t.empty() || std::find(e->genres.begin(), e->genres.end(), t) != e->genres.end())
                return;
            e->genres.push_back(t);
            gtk_editable_set_text(GTK_EDITABLE(add), "");
            rebuildGenres(e);
            refreshState(e);
        };
        onClick(plus, addGenre);
        on(add, "entry-activated", addGenre);
        GtkWidget *holder = vbox(6);
        gtk_box_append(GTK_BOX(holder), e->genreBox);
        setMargins(holder, 8, 12, 8, 12);
        GtkWidget *plain = gtk_list_box_row_new();
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(plain), FALSE);
        gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(plain), holder);
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(gg), plain);
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(gg), add);
        rebuildGenres(e);
        adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(gg));
    }
    GtkWidget *flags = adw_preferences_group_new();
    if (JsonObject *h = jobj(info, "hidden")) {
        e->hiddenRow = adw_switch_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(e->hiddenRow), "Hidden");
        adw_action_row_set_subtitle(ADW_ACTION_ROW(e->hiddenRow), e->kind == "album" ? "Hidden albums are not shown in Roon by default." : "Hidden tracks are not shown in Roon by default.");
        e->hiddenLoaded = jbool(h, "value");
        adw_switch_row_set_active(ADW_SWITCH_ROW(e->hiddenRow), e->hiddenLoaded);
        gtk_widget_set_name(e->hiddenRow, "edit-hidden");
        on(e->hiddenRow, "notify::active", [e] { refreshState(e); });
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(flags), e->hiddenRow);
    }
    if (JsonObject *p = jobj(info, "pick")) {
        e->pickRow = adw_switch_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(e->pickRow), "Pick");
        e->pickLoaded = jbool(p, "value");
        adw_switch_row_set_active(ADW_SWITCH_ROW(e->pickRow), e->pickLoaded);
        gtk_widget_set_name(e->pickRow, "edit-pick");
        on(e->pickRow, "notify::active", [e] { refreshState(e); });
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(flags), e->pickRow);
    }
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(flags));
    // Your file (local files only): rescan, re-identify, re-analyze with Roon's descriptions, and Delete (the same flow as the selection bar).
    if (JsonObject *t = jobj(info, "title"); t && jbool(t, "hasFile")) {
        const bool alb = e->kind == "album";
        GtkWidget *fg = adw_preferences_group_new();
        adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(fg), "Your file");
        struct Op {
            const char *name, *call, *icon, *album, *track, *albumText, *trackText;
        };
        static const Op ops[] = {
            {"edit-rescan", "libReScan", "view-refresh-symbolic", "Rescan album", "Rescan track",
             "Rescans the selected albums for changes to file tags and embedded artwork. This will also scan for cover art saved in the same folder as the album.",
             "Checks for updated information in your file tags. This will also scan for updated cover art embedded in your files or saved in the same folder."},
            {"edit-reidentify", "libReIdentify", "system-search-symbolic", "Re-identify album", "Re-identify track",
             "Tries to match these albums to Roon's database, just like a new import. This will not affect any edits you've made previously.",
             "Tries to match these tracks to Roon's database, just like a new import. This will not affect any edits you've made previously."},
            {"edit-reanalyze", "libReAnalyze", "emblem-system-symbolic", "Re-analyze album", "Re-analyze track",
             "Re-analyzes the selected tracks for corruption and queues them for another round of audio analysis.",
             "Re-analyzes these files for corruption and queues them for a fresh round of audio analysis."},
        };
        for (const Op &op : ops) {
            GtkWidget *row = adw_action_row_new();
            adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), alb ? op.album : op.track);
            adw_action_row_set_subtitle(ADW_ACTION_ROW(row), alb ? op.albumText : op.trackText);
            adw_action_row_set_subtitle_lines(ADW_ACTION_ROW(row), 0);
            adw_action_row_add_prefix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name(op.icon));
            gtk_widget_set_name(row, op.name);
            gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
            const std::string method = op.call, kind = e->kind, oid = e->oid;
            on(row, "activated", [method, kind, oid] { S().call(method, J{{"kind", kind}, {"oids", Jv::strings({oid})}}); });
            adw_preferences_group_add(ADW_PREFERENCES_GROUP(fg), row);
        }
        GtkWidget *del = adw_action_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(del), "Delete…");
        adw_action_row_add_prefix(ADW_ACTION_ROW(del), gtk_image_new_from_icon_name("user-trash-symbolic"));
        gtk_widget_add_css_class(del, "error");
        gtk_widget_set_name(del, "edit-delete");
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(del), TRUE);
        {
            const std::string kind = e->kind, oid = e->oid;
            on(del, "activated", [e, kind, oid] {
                adw_dialog_close(e->dialog);
                S().call("previewDelete", J{{"kind", kind}, {"oid", oid}});
            });
        }
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(fg), del);
        adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(fg));
    }
    if (anyEdit(info, e->kind)) {
        GtkWidget *rg = adw_preferences_group_new();
        GtkWidget *rb = gtk_button_new_with_label("Revert edits");
        addClasses(rb, {"destructive-action", "pill"});
        gtk_widget_set_halign(rb, GTK_ALIGN_CENTER);
        gtk_widget_set_name(rb, "edit-revert");
        gtk_widget_set_tooltip_text(rb, "Puts this metadata back the way Roon and your files had it.");
        const std::string kind = e->kind, oid = e->oid;
        J revert = revertFields(info, e->kind);
        onClick(rb, [e, revert, kind, oid] {
            AdwDialog *d = adw_alert_dialog_new("Revert edits",
                                                "Are you sure you want to revert this metadata back to its original state?");
            adw_alert_dialog_add_responses(ADW_ALERT_DIALOG(d), "cancel", "Cancel", "revert", "Revert edits", nullptr);
            adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(d), "revert", ADW_RESPONSE_DESTRUCTIVE);
            adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(d), "cancel");
            auto *fields = new J(revert);
            g_object_set_data_full(G_OBJECT(d), "fields", fields, +[](gpointer p) { delete static_cast<J *>(p); });
            g_object_set_data(G_OBJECT(d), "editor", e);
            g_object_set_data_full(G_OBJECT(d), "kind", g_strdup(kind.c_str()), g_free);
            g_object_set_data_full(G_OBJECT(d), "oid", g_strdup(oid.c_str()), g_free);
            g_signal_connect(d, "response", cb(+[](AdwAlertDialog *dlg, const char *resp, gpointer) {
                if (g_strcmp0(resp, "revert") != 0)
                    return;
                auto *ed = static_cast<Editor *>(g_object_get_data(G_OBJECT(dlg), "editor"));
                auto *fields = static_cast<J *>(g_object_get_data(G_OBJECT(dlg), "fields"));
                S().call("editSave", J{{"kind", static_cast<const char *>(g_object_get_data(G_OBJECT(dlg), "kind"))},
                                       {"oid", static_cast<const char *>(g_object_get_data(G_OBJECT(dlg), "oid"))}, {"fields", *fields}});
                ed->saved = true;
                adw_dialog_close(ed->dialog);
            }), nullptr);
            app().present(d);
        });
        GtkWidget *row = gtk_list_box_row_new();
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), FALSE);
        gtk_widget_set_margin_top(rb, 6);
        gtk_widget_set_margin_bottom(rb, 6);
        gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), rb);
        gtk_widget_add_css_class(row, "transparent");
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(rg), row);
        adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(rg));
    }
    clearChildren(e->body);
    gtk_box_append(GTK_BOX(e->body), page);
    gtk_widget_set_vexpand(page, TRUE);
    refreshState(e);
}

void render(Editor *e)
{
    JsonObject *info = S().propObj("editInfo");
    if (!info || jstr(info, "oid") != e->oid || jstr(info, "kind") != e->kind) {
        adw_view_stack_set_visible_child_name(ADW_VIEW_STACK(e->stack), "loading");
        return;
    }
    if (jbool(info, "failed")) {
        adw_view_stack_set_visible_child_name(ADW_VIEW_STACK(e->stack), "failed");
        return;
    }
    if (jbool(info, "loading")) {
        adw_view_stack_set_visible_child_name(ADW_VIEW_STACK(e->stack), "loading");
        return;
    }
    // Rebuild only when the editor's data is new (a reload after Save), never under the user's typing.
    const std::string sig = jsonText(S().prop("editInfo"));
    if (sig == e->builtFor)
        return;
    e->builtFor = sig;
    build(e, info);
    adw_view_stack_set_visible_child_name(ADW_VIEW_STACK(e->stack), "form");
}

} // namespace

void openMetadataEditor(const std::string &kind, const std::string &oidIn)
{
    const std::string what = kind == "track" ? "track" : "album";
    std::string oid = oidIn;
    if (oid.empty() && what == "album")
        oid = jstr(S().propObj("album"), "oid");
    if (oid.empty())
        return;
    S().call("editLoad", J{{"kind", what}, {"oid", oid}});
    auto *e = new Editor;
    e->kind = what;
    e->oid = oid;
    e->dialog = adw_dialog_new();
    adw_dialog_set_title(e->dialog, what == "album" ? "Album editor" : "Track editor");
    adw_dialog_set_content_width(e->dialog, 520);
    adw_dialog_set_content_height(e->dialog, 680);
    GtkWidget *tv = adw_toolbar_view_new();
    GtkWidget *hb = adw_header_bar_new();
    adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(hb), FALSE);
    adw_header_bar_set_show_start_title_buttons(ADW_HEADER_BAR(hb), FALSE);
    GtkWidget *cancel = gtk_button_new_with_label("Cancel");
    gtk_widget_set_name(cancel, "edit-cancel");
    adw_header_bar_pack_start(ADW_HEADER_BAR(hb), cancel);
    e->save = gtk_button_new_with_label("Save");
    gtk_widget_set_name(e->save, "edit-save");
    addClasses(e->save, {"suggested-action"});
    gtk_widget_set_sensitive(e->save, FALSE);
    adw_header_bar_pack_end(ADW_HEADER_BAR(hb), e->save);
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hb);
    e->stack = adw_view_stack_new();
    e->body = vbox(0);
    gtk_widget_set_name(e->body, "edit-body");
    adw_view_stack_add_named(ADW_VIEW_STACK(e->stack), spinnerPage(), "loading");
    adw_view_stack_add_named(ADW_VIEW_STACK(e->stack), statusPage("dialog-warning-symbolic", "Roon didn't send the editor.", "Close this and try again."), "failed");
    adw_view_stack_add_named(ADW_VIEW_STACK(e->stack), e->body, "form");
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), e->stack);
    adw_dialog_set_child(e->dialog, tv);
    adw_dialog_set_default_widget(e->dialog, nullptr);
    onClick(cancel, [e] { adw_dialog_close(e->dialog); });
    onClick(e->save, [e] {
        J fields = saveFields(e);
        S().call("editSave", J{{"kind", e->kind}, {"oid", e->oid}, {"fields", fields}});
        e->saved = true;
        adw_dialog_close(e->dialog);
    });
    S().watch(e->stack, "editInfo", [e] { render(e); });
    g_object_set_data_full(G_OBJECT(e->dialog), "editor", e, +[](gpointer p) { delete static_cast<Editor *>(p); });
    on(e->dialog, "closed", [] { S().call("editClear"); });
    app().present(e->dialog);
}

} // namespace loom::gtk
