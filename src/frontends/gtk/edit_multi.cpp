// Roon's multi editor (dialog_edit_tracks / dialog_edit_albums for a selection, MultiTrackEdit / MultiAlbumEdit + ManyTrackEdit /
// ManyAlbumEdit): editLoad {kind, oids} -> editInfo {multi: true, mode: "multi" | "many", fields: {key: {mixed, value}}}. A field that
// differs between the items says "Mixed"; saving sends only the fields the user set (editSave {kind, oids, fields, prefs, importDate}).
// 1000 or more items ("many"): only the metadata preferences and the Options tab, which Roon opens first. Docs: "The multi editor".
#include "menus.h"
#include "spacing.h"

#include "app.h"
#include "editparts.h"
#include "wizards.h"
#include "widgets.h"

#include <adwaita.h>

#include <algorithm>
#include <memory>
#include <regex>
#include <set>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

enum class FType { String, Date, Int, Bool };

struct MField {
    std::string key, title;
    FType type = FType::String;
    bool mixed = false;
    std::string loaded;          // the text of the common value ("" when mixed)
    bool loadedBool = false;
    bool touched = false, quiet = false;
    GtkWidget *row = nullptr, *mixedBtn = nullptr;
    std::string text() const { return row && type != FType::Bool ? gtk_editable_get_text(GTK_EDITABLE(row)) : std::string(); }
};

struct StringsField {   // genres, labels: the union is shown, the user adds and removes
    std::string key;
    std::vector<std::string> values, adds, removes;
    GtkWidget *box = nullptr;
};

// Credits and primary artist links of the multi editor: adds and removes only (MultiCreditsEditUnit / MultiPerformersEditUnit).
struct PeopleField {
    std::string key;
    std::vector<J> values;           // every item's, for reference (the remove picker's rows)
    std::vector<J> adds, removes;
    GtkWidget *summary = nullptr;
};

struct PrefRow {
    std::string key, title;
    std::vector<std::string> values;   // the choices after "No change" (Roon's checkmark that clears)
    GtkWidget *row = nullptr;   // an AdwComboRow: No change / Prefer Roon's data / Prefer file data
};

struct MEditor {
    AdwDialog *dialog = nullptr;
    GtkWidget *save = nullptr, *stack = nullptr, *body = nullptr, *tabs = nullptr;
    std::string kind;
    std::set<std::string> asked;   // the oids this editor was opened for
    std::vector<std::string> oids; // what loomd resolved (editInfo.oids)
    std::vector<std::unique_ptr<MField>> fields;
    std::vector<StringsField> lists;
    std::vector<std::shared_ptr<PeopleField>> people;
    GtkWidget *typeRow = nullptr;    // Album type: "Mixed" until one is chosen
    std::string typeLoaded;
    std::vector<PrefRow> prefs;
    GtkWidget *importRow = nullptr;
    std::vector<std::string> importChoices;   // "", "creation", "modification"
    std::string builtFor;
    bool many = false;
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

// Bool rows are combo rows: [Mixed,] Yes, No.
int boolSelected(const MField *f) { return int(adw_combo_row_get_selected(ADW_COMBO_ROW(f->row))); }
bool boolChanged(const MField *f)
{
    const int sel = boolSelected(f);
    return f->mixed ? sel != 0 : (sel == 0) != f->loadedBool;
}
bool boolValue(const MField *f)
{
    const int sel = boolSelected(f) - (f->mixed ? 1 : 0);
    return sel == 0;   // Yes
}

bool fieldChanged(const MField *f)
{
    if (f->type == FType::Bool)
        return boolChanged(f);
    return f->touched && (f->mixed || f->text() != f->loaded);
}

bool fieldValid(const MField *f)
{
    if (!fieldChanged(f))
        return true;
    const std::string t = f->text();
    if (f->type == FType::Date)
        return validDate(t);
    if (f->type == FType::Int)
        return !t.empty() && t.find_first_not_of("0123456789") == std::string::npos;   // media number: a number
    return true;
}

bool dirty(const MEditor *e)
{
    for (const auto &pf : e->people)
        if (!pf->adds.empty() || !pf->removes.empty())
            return true;
    if (e->typeRow && adw_combo_row_get_selected(ADW_COMBO_ROW(e->typeRow)) > 0)
        return true;
    for (const auto &f : e->fields)
        if (fieldChanged(f.get()))
            return true;
    for (const StringsField &l : e->lists)
        if (!l.adds.empty() || !l.removes.empty())
            return true;
    for (const PrefRow &p : e->prefs)
        if (adw_combo_row_get_selected(ADW_COMBO_ROW(p.row)) != 0)
            return true;
    if (e->importRow && adw_combo_row_get_selected(ADW_COMBO_ROW(e->importRow)) != 0)
        return true;
    return false;
}

void refreshState(MEditor *e)
{
    bool ok = true;
    for (const auto &f : e->fields) {
        const bool bad = !fieldValid(f.get());
        ok = ok && !bad;
        if (f->type != FType::Bool) {
            if (bad)
                gtk_widget_add_css_class(f->row, "error");
            else
                gtk_widget_remove_css_class(f->row, "error");
            if (f->mixedBtn)
                gtk_widget_set_visible(f->mixedBtn, f->mixed && !f->touched);
        }
    }
    const bool d = dirty(e);
    if (e->save)
        gtk_widget_set_sensitive(e->save, d && ok);
    adw_dialog_set_can_close(e->dialog, !d);   // the close attempt asks first
}

J saveFields(MEditor *e)
{
    J fields;
    for (const auto &f : e->fields) {
        if (!fieldChanged(f.get()))
            continue;
        if (f->type == FType::Bool)
            fields.set(f->key.c_str(), boolValue(f.get()));
        else if (f->type == FType::Int)
            fields.set(f->key.c_str(), int(std::atoi(f->text().c_str())));
        else
            fields.set(f->key.c_str(), f->text());   // an empty string or date clears
    }
    for (const StringsField &l : e->lists)
        if (!l.adds.empty() || !l.removes.empty())
            fields.set(l.key.c_str(), J{{"adds", Jv::strings(l.adds)}, {"removes", Jv::strings(l.removes)}});
    for (const auto &pf : e->people)
        if (!pf->adds.empty() || !pf->removes.empty()) {
            std::vector<Jv> a(pf->adds.begin(), pf->adds.end()), r(pf->removes.begin(), pf->removes.end());
            fields.set(pf->key.c_str(), J{{"adds", Jv::array(a)}, {"removes", Jv::array(r)}});
        }
    if (e->typeRow) {
        static const char *types[] = {"", "Main", "Single", "ExtendedPlay", "Soundtrack", "Other"};
        const guint i = adw_combo_row_get_selected(ADW_COMBO_ROW(e->typeRow));
        if (i > 0 && i < 6 && types[i] != e->typeLoaded)
            fields.set("type", types[i]);
    }
    return fields;
}

J savePrefs(MEditor *e)
{
    J prefs;
    for (const PrefRow &p : e->prefs)
        if (const guint s = adw_combo_row_get_selected(ADW_COMBO_ROW(p.row)); s != 0 && s <= p.values.size())
            prefs.set(p.key.c_str(), p.values[s - 1]);
    return prefs;
}

// --- rows ----------------------------------------------------------------------------------------------------------------------------
void addField(MEditor *e, GtkWidget *group, JsonObject *fields, const char *key, const char *title, FType type)
{
    JsonObject *u = jobj(fields, key);
    if (!u)
        return;
    auto f = std::make_unique<MField>();
    MField *fp = f.get();
    fp->key = key;
    fp->title = title;
    fp->type = type;
    fp->mixed = jbool(u, "mixed");
    if (type == FType::Bool) {
        fp->loadedBool = !fp->mixed && jbool(u, "value");
        fp->row = adw_combo_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(fp->row), title);
        GtkStringList *items = gtk_string_list_new(nullptr);
        if (fp->mixed)
            gtk_string_list_append(items, "Mixed");
        gtk_string_list_append(items, "Yes");
        gtk_string_list_append(items, "No");
        adw_combo_row_set_model(ADW_COMBO_ROW(fp->row), G_LIST_MODEL(items));
        g_object_unref(items);
        adw_combo_row_set_selected(ADW_COMBO_ROW(fp->row), fp->mixed ? 0 : fp->loadedBool ? 0 : 1);
        gtk_widget_set_name(fp->row, (std::string("medit-") + key).c_str());
        on(fp->row, "notify::selected", [e] { refreshState(e); });
    } else {
        fp->loaded = fp->mixed ? std::string() : jstr(u, "value");
        fp->row = adw_entry_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(fp->row), title);
        gtk_widget_set_name(fp->row, (std::string("medit-") + key).c_str());
        gtk_editable_set_text(GTK_EDITABLE(fp->row), fp->loaded.c_str());
        if (type == FType::Date)
            gtk_widget_set_tooltip_text(fp->row, "A year, a year and month, or a full date like 1999-12-31.");
        if (type == FType::Int)
            g_object_set(fp->row, "input-purpose", GTK_INPUT_PURPOSE_DIGITS, nullptr);
        if (fp->mixed) {
            // "Mixed": the items differ. Press it to blank the field on all of them, or type to set one value for all.
            fp->mixedBtn = gtk_button_new_with_label("Mixed");
            addClasses(fp->mixedBtn, {"flat", "caption"});
            gtk_widget_set_valign(fp->mixedBtn, GTK_ALIGN_CENTER);
            gtk_widget_set_name(fp->mixedBtn, (std::string("medit-mixed-") + key).c_str());
            gtk_widget_set_tooltip_text(fp->mixedBtn, "These items differ. Press to blank this field on all of them, or type a value to set it on all of them.");
            adw_entry_row_add_suffix(ADW_ENTRY_ROW(fp->row), fp->mixedBtn);
            onClick(fp->mixedBtn, [e, fp] {
                fp->touched = true;
                refreshState(e);
                gtk_widget_grab_focus(fp->row);
            });
        }
        on(fp->row, "changed", [e, fp] {
            if (!fp->quiet)
                fp->touched = true;
            refreshState(e);
        });
    }
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(group), fp->row);
    e->fields.push_back(std::move(f));
}

void rebuildList(MEditor *e, size_t index)
{
    StringsField &l = e->lists[index];
    clearChildren(l.box);
    std::vector<std::string> shown;
    for (const std::string &v : l.values)
        if (std::find(l.removes.begin(), l.removes.end(), v) == l.removes.end())
            shown.push_back(v);
    for (const std::string &v : l.adds)
        shown.push_back(v);
    for (const std::string &v : shown) {
        GtkWidget *chip = hbox(sp::xs);
        addClasses(chip, {"genre-edit-chip"});
        const bool added = std::find(l.adds.begin(), l.adds.end(), v) != l.adds.end();
        if (added)
            gtk_widget_add_css_class(chip, "accent");
        gtk_box_append(GTK_BOX(chip), label(v));
        GtkWidget *x = iconButton("window-close-symbolic", "Remove", {"flat", "circular"});
        onClick(x, [e, index, v] {
            StringsField &sl = e->lists[index];
            auto it = std::find(sl.adds.begin(), sl.adds.end(), v);
            if (it != sl.adds.end())
                sl.adds.erase(it);
            else
                sl.removes.push_back(v);
            rebuildList(e, index);
            refreshState(e);
        });
        gtk_box_append(GTK_BOX(chip), x);
        adw_wrap_box_append(ADW_WRAP_BOX(l.box), chip);
    }
    if (shown.empty())
        adw_wrap_box_append(ADW_WRAP_BOX(l.box), label("No value set.", {"dim-label"}));
}

void addList(MEditor *e, GtkWidget *page, JsonObject *fields, const char *key, const char *title, const char *searchTitle)
{
    JsonObject *u = jobj(fields, key);
    if (!u)
        return;
    const size_t index = e->lists.size();
    e->lists.push_back({});
    e->lists[index].key = key;
    JsonArray *vals = jarr(u, "values");
    for (guint i = 0; i < jlen(vals); ++i)
        e->lists[index].values.push_back(jstrAt(vals, i));
    GtkWidget *gg = adw_preferences_group_new();
    adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(gg), title);
    adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(gg), "Adds and removes apply to every selected item; the rest stays as it is.");
    GtkWidget *box = adw_wrap_box_new();
    adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(box), sp::s);
    adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(box), sp::s);
    gtk_widget_set_margin_bottom(box, sp::s);
    e->lists[index].box = box;
    GtkWidget *add = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(add), searchTitle);
    gtk_widget_set_name(add, (std::string("medit-add-") + key).c_str());
    GtkWidget *plus = iconButton("list-add-symbolic", "Add", {"flat", "circular"});
    gtk_widget_set_name(plus, (std::string("medit-add-") + key + "-button").c_str());
    gtk_widget_set_valign(plus, GTK_ALIGN_CENTER);
    adw_entry_row_add_suffix(ADW_ENTRY_ROW(add), plus);
    auto doAdd = [e, add, index] {
        std::string t = gtk_editable_get_text(GTK_EDITABLE(add));
        t.erase(0, t.find_first_not_of(" \t"));
        if (const size_t last = t.find_last_not_of(" \t"); last != std::string::npos)
            t.erase(last + 1);
        StringsField &l = e->lists[index];
        if (t.empty())
            return;
        auto rm = std::find(l.removes.begin(), l.removes.end(), t);
        if (rm != l.removes.end())
            l.removes.erase(rm);
        else if (std::find(l.values.begin(), l.values.end(), t) == l.values.end() && std::find(l.adds.begin(), l.adds.end(), t) == l.adds.end())
            l.adds.push_back(t);
        gtk_editable_set_text(GTK_EDITABLE(add), "");
        rebuildList(e, index);
        refreshState(e);
    };
    onClick(plus, doAdd);
    on(add, "entry-activated", doAdd);
    GtkWidget *holder = vbox(sp::s);
    gtk_box_append(GTK_BOX(holder), box);
    setMargins(holder, sp::s, sp::m, sp::s, sp::m);
    GtkWidget *plain = gtk_list_box_row_new();
    gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(plain), FALSE);
    gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(plain), holder);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(gg), plain);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(gg), add);
    rebuildList(e, index);
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(gg));
}

// Roon's "Metadata preference" tab: "Set preference for N albums:" with Prefer Roon / Prefer file per field (Artwork also
// Prefer best), then the tracks' import date; "No change" is Roon's checkmark that clears a choice.
GtkWidget *prefsPage(MEditor *e, int count)
{
    struct P {
        const char *key, *title;
        int set;   // 0 Roon / file, 1 + best, 2 import date, 3 display / hide
    };
    static const P tracks[] = {{"title", "Title", 0}, {"mediaNumber", "Media number", 0}, {"trackNumber", "Track number", 0},
                               {"performanceLocation", "Recording location", 0}, {"performanceStartDate", "Recording start date", 0},
                               {"performanceEndDate", "Recording end date", 0}, {"live", "Live", 0}};
    static const P albums[] = {{"mainImage", "Artwork", 1}, {"title", "Title", 0}, {"performedBy", "Album artist", 0},
                               {"originalReleaseDate", "Original release date", 0}, {"releaseDate", "Release date", 0}, {"compilation", "Compilation", 0},
                               {"labels", "Labels", 0}, {"country", "Release country", 0}, {"productCode", "Product code", 0}, {"catalogNumber", "Catalog number", 0}};
    GtkWidget *page = adw_preferences_page_new();
    GtkWidget *intro = adw_preferences_group_new();
    adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(intro),
                                          "Roon uses data from its own metadata databases and your files to present you with the data you see. If you prefer some fields to come from files vs Roon, you can set that up here.");
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(intro));
    const bool trk = e->kind == "track";
    const std::string n = std::to_string(count);
    GtkWidget *g = adw_preferences_group_new();
    adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(g), ("Set preference for " + n + (trk ? " tracks:" : " albums:")).c_str());
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g));
    e->prefs.clear();
    auto add = [&](GtkWidget *grp, const char *key, const char *title, int set) {
        PrefRow pr;
        pr.key = key;
        pr.title = title;
        pr.row = adw_combo_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(pr.row), title);
        GtkStringList *items = gtk_string_list_new(nullptr);
        gtk_string_list_append(items, "No change");
        if (set == 2) {
            gtk_string_list_append(items, "Prefer file modification date");
            gtk_string_list_append(items, "Prefer file creation date");
            gtk_string_list_append(items, "Prefer Roon import time");
            pr.values = {"modification", "creation", "roon"};
        } else if (set == 3) {
            gtk_string_list_append(items, "Display");
            gtk_string_list_append(items, "Hide");
            pr.values = {"display", "hide"};
        } else {
            gtk_string_list_append(items, "Prefer Roon");
            gtk_string_list_append(items, "Prefer file");
            pr.values = {"meta", "file"};
            if (set == 1) {
                gtk_string_list_append(items, "Prefer best");
                pr.values.push_back("base");
            }
        }
        adw_combo_row_set_model(ADW_COMBO_ROW(pr.row), G_LIST_MODEL(items));
        g_object_unref(items);
        gtk_widget_set_name(pr.row, (std::string("medit-pref-") + key).c_str());
        on(pr.row, "notify::selected", [e] { refreshState(e); });
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(grp), pr.row);
        e->prefs.push_back(std::move(pr));
    };
    if (trk) {
        for (const P &p : tracks)
            add(g, p.key, p.title, p.set);
        add(g, "importDate", "Import date", 2);
    } else {
        for (const P &p : albums)
            add(g, p.key, p.title, p.set);
        if (jbool(S().propObj("coreFeatures"), "displayDiscMetadata")) {
            GtkWidget *discs = adw_preferences_group_new();
            adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(discs), ("Set preference for the discs of " + n + " albums:").c_str());
            adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(discs));
            add(discs, "displayDiscMetadata", "Disc metadata", 3);
        }
        GtkWidget *g2 = adw_preferences_group_new();
        adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(g2), ("Set preference for the tracks of " + n + " albums").c_str());
        adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g2));
        add(g2, "trackImportDate", "Import date", 2);
    }
    return page;
}

GtkWidget *optionsPage(MEditor *e)
{
    const bool alb = e->kind == "album";
    const std::string n = alb ? "albums" : "tracks";
    GtkWidget *page = adw_preferences_page_new();
    GtkWidget *g = adw_preferences_group_new();
    adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(g), alb ? "Album options" : "Track options");
    struct Op {
        const char *name, *method, *icon, *title, *text;
        bool hide;
    };
    const Op ops[] = {
        {"medit-hide", "libHide", "view-conceal-symbolic", "Hide", "Hidden items are not shown in Roon by default.", true},
        {"medit-unhide", "libHide", "view-reveal-symbolic", "Unhide", "Shows hidden items again.", false},
        {"medit-rescan", "libReScan", "view-refresh-symbolic", "Rescan",
         alb ? "Rescans the selected albums for changes to file tags and embedded artwork. This will also scan for cover art saved in the same folder as the album."
             : "Checks for updated information in your file tags. This will also scan for updated cover art embedded in your files or saved in the same folder.",
         false},
        {"medit-reidentify", "libReIdentify", "system-search-symbolic", "Re-identify",
         alb ? "Tries to match these albums to Roon's database, just like a new import. This will not affect any edits you've made previously."
             : "Tries to match these tracks to Roon's database, just like a new import. This will not affect any edits you've made previously.",
         false},
        {"medit-reanalyze", "libReAnalyze", "emblem-system-symbolic", "Re-analyze",
         "Re-analyzes the selected tracks for corruption and queues them for another round of audio analysis.", false},
    };
    for (const Op &op : ops) {
        GtkWidget *row = adw_action_row_new();
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), (std::string(op.title) + " " + n).c_str());
        adw_action_row_set_subtitle(ADW_ACTION_ROW(row), op.text);
        adw_action_row_set_subtitle_lines(ADW_ACTION_ROW(row), 0);
        adw_action_row_add_prefix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name(op.icon));
        gtk_widget_set_name(row, op.name);
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
        const std::string method = op.method, kind = e->kind;
        const bool isHide = std::string(op.method) == "libHide", hide = op.hide;
        on(row, "activated", [e, method, kind, isHide, hide] {
            J a{{"kind", kind}, {"oids", Jv::strings(e->oids)}};
            if (isHide)
                a.set("hide", hide);
            S().call(method, a);
        });
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
    }
    if (alb) {
        // kept from the old selection bar: the Core's own grouping of several albums that are versions of one (docs "Album versions")
        GtkWidget *row = adw_action_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), "Group alternate versions");
        adw_action_row_set_subtitle(ADW_ACTION_ROW(row), "Groups multiple versions of the same album so they appear as a single cover in Roon. You can still access every version of the album by clicking \"Other versions of this album\".");
        adw_action_row_set_subtitle_lines(ADW_ACTION_ROW(row), 0);
        adw_action_row_add_prefix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name("view-paged-symbolic"));
        gtk_widget_set_name(row, "medit-group");
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
        on(row, "activated", [e] { S().call("versionsGroup", J{{"oids", Jv::strings(e->oids)}}); });
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
        // "Merge albums": the track grouping editor over every selected album (loomd answers Roon's over-150 warning)
        GtkWidget *merge = adw_action_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(merge), "Merge albums");
        adw_action_row_set_subtitle(ADW_ACTION_ROW(merge), "Merges the selected albums into one new album.");
        adw_action_row_add_prefix(ADW_ACTION_ROW(merge), gtk_image_new_from_icon_name("list-add-symbolic"));
        gtk_widget_set_name(merge, "medit-merge-albums");
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(merge), TRUE);
        on(merge, "activated", [e] {
            const std::vector<std::string> oids = e->oids;
            adw_dialog_close(e->dialog);
            openAlbumizer(oids, {});
        });
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), merge);
    }
    GtkWidget *del = adw_action_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(del), alb ? "Delete albums" : "Delete tracks");
    adw_action_row_add_prefix(ADW_ACTION_ROW(del), gtk_image_new_from_icon_name("user-trash-symbolic"));
    gtk_widget_add_css_class(del, "error");
    gtk_widget_set_name(del, "medit-delete");
    gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(del), TRUE);
    on(del, "activated", [e] {
        S().call("previewDelete", J{{"kind", e->kind}, {"oids", Jv::strings(e->oids)}});
        adw_dialog_set_can_close(e->dialog, TRUE);
        adw_dialog_close(e->dialog);
    });
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), del);
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g));
    return page;
}

std::string personName(const J &j)
{
    JsonObject *o = j.obj();
    if (jobj(o, "performer"))
        return jstr(jobj(o, "performer"), "name") + (jstr(o, "role").empty() ? "" : " (" + jstr(o, "role") + ")");
    return jstr(o, "name");
}

// "Credits" / "Primary artist links": Add (Choose artist, then Choose role for credits) and Remove (popup_remove_objects_picker).
void addPeople(MEditor *e, GtkWidget *page, JsonObject *fields, const char *key, const char *title, bool credits)
{
    JsonObject *f = jobj(fields, key);
    if (!f)
        return;
    auto pf = std::make_shared<PeopleField>();
    pf->key = key;
    JsonArray *vals = jarr(f, "values");
    for (guint i = 0; i < jlen(vals); ++i)
        pf->values.push_back(J(jat(vals, i)));
    e->people.push_back(pf);
    GtkWidget *g = adw_preferences_group_new();
    adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(g), title);
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g));
    pf->summary = adw_action_row_new();
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), pf->summary);
    auto show = [pf, credits] {
        std::string s = std::to_string(pf->values.size()) + (credits ? " credits" : " artists");
        if (!pf->adds.empty())
            s += " \u00b7 " + std::to_string(pf->adds.size()) + " added";
        if (!pf->removes.empty())
            s += " \u00b7 " + std::to_string(pf->removes.size()) + " removed";
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(pf->summary), s.c_str());
    };
    show();
    GtkWidget *add = gtk_button_new_with_label("Add");
    GtkWidget *rm = gtk_button_new_with_label("Remove");
    for (GtkWidget *b : {add, rm}) {
        addClasses(b, {"flat"});
        gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
        adw_action_row_add_suffix(ADW_ACTION_ROW(pf->summary), b);
    }
    gtk_widget_set_name(add, ("medit-" + pf->key + "-add").c_str());
    gtk_widget_set_name(rm, ("medit-" + pf->key + "-remove").c_str());
    onClick(add, [e, pf, credits, show] {
        pickArtist("Choose artist", [e, pf, credits, show](const J &perf) {
            JsonObject *p = perf.obj();
            J who = jstr(p, "id").empty() ? J{{"name", jstr(p, "name")}} : J{{"id", jstr(p, "id")}, {"name", jstr(p, "name")}};
            if (!credits) {
                pf->adds.push_back(who);
                show();
                refreshState(e);
                return;
            }
            pickRole([e, pf, show, who](const std::string &role) {
                pf->adds.push_back(J{{"performer", who}, {"role", role}});
                show();
                refreshState(e);
            });
        });
    });
    onClick(rm, [e, pf, show, title, credits] {
        std::vector<std::pair<std::string, std::string>> rows;
        for (const J &v : pf->values)
            rows.push_back({personName(v), ""});
        removeObjectsPicker(credits ? "Remove credits" : "Remove primary artist links", rows, [e, pf, show](const std::vector<int> &marked) {
            for (int i : marked)
                if (size_t(i) < pf->values.size())
                    pf->removes.push_back(pf->values[size_t(i)]);
            show();
            refreshState(e);
        });
        (void)title;
    });
}

void build(MEditor *e, JsonObject *info)
{
    e->people.clear();
    e->typeRow = nullptr;
    e->fields.clear();
    e->lists.clear();
    e->importRow = nullptr;
    e->oids.clear();
    JsonArray *oids = jarr(info, "oids");
    for (guint i = 0; i < jlen(oids); ++i)
        e->oids.push_back(jstrAt(oids, i));
    e->many = jstr(info, "mode") == "many";
    adw_dialog_set_title(e->dialog, jstr(info, "title").empty() ? "Edit" : jstr(info, "title").c_str());

    GtkWidget *edit = adw_preferences_page_new();
    GtkWidget *hg = adw_preferences_group_new();
    adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(hg), jstr(jobj(info, "header"), "title").c_str());
    if (e->many)
        adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(hg), "That is a lot of items to edit at once. Only the metadata preferences and the options are here.");
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(edit), ADW_PREFERENCES_GROUP(hg));
    JsonObject *fields = jobj(info, "fields");
    if (!e->many) {
        GtkWidget *g = adw_preferences_group_new();
        adw_preferences_page_add(ADW_PREFERENCES_PAGE(edit), ADW_PREFERENCES_GROUP(g));
        GtkWidget *flags = adw_preferences_group_new();
        if (e->kind == "track") {
            addField(e, g, fields, "mediaNumber", "Media number", FType::Int);
            addField(e, g, fields, "performanceLocation", "Recording location", FType::String);
            addField(e, g, fields, "performanceStartDate", "Recording start date", FType::Date);
            addField(e, g, fields, "performanceEndDate", "Recording end date", FType::Date);
            addField(e, flags, fields, "live", "Live", FType::Bool);
            addField(e, flags, fields, "pick", "Pick", FType::Bool);
            addField(e, flags, fields, "explicit", "Contains explicit lyrics", FType::Bool);
            addField(e, flags, fields, "hidden", "Hidden", FType::Bool);
            addPeople(e, edit, fields, "credits", "Credits", true);
        } else {
            addField(e, g, fields, "performedBy", "Album artist", FType::String);
            addField(e, g, fields, "version", "Version", FType::String);
            addField(e, g, fields, "country", "Release country", FType::String);
            addField(e, g, fields, "originalReleaseDate", "Original release date", FType::Date);
            addField(e, g, fields, "releaseDate", "Release date", FType::Date);
            addField(e, g, fields, "recordingStartDate", "Recording start date", FType::Date);
            addField(e, g, fields, "recordingEndDate", "Recording end date", FType::Date);
            addField(e, flags, fields, "compilation", "Compilation", FType::Bool);
            addField(e, flags, fields, "live", "Live", FType::Bool);
            addField(e, flags, fields, "bootleg", "Bootleg", FType::Bool);
            addField(e, flags, fields, "pick", "Pick", FType::Bool);
            addField(e, flags, fields, "explicit", "Contains explicit lyrics", FType::Bool);
            addField(e, flags, fields, "hidden", "Hidden", FType::Bool);
            addList(e, edit, fields, "genres", "Genres", "Search for genre");
            addList(e, edit, fields, "labels", "Labels", "Search for label");
            // Album type: Roon's choices, "Mixed" when the albums differ
            JsonObject *t = jobj(fields, "type");
            e->typeLoaded = jbool(t, "mixed") ? "" : jstr(t, "value");
            e->typeRow = adw_combo_row_new();
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(e->typeRow), "Album type");
            const std::string cur = e->typeLoaded.empty() ? "Mixed" : e->typeLoaded;
            const char *types[] = {cur.c_str(), "Main", "Single", "ExtendedPlay", "Soundtrack", "Other", nullptr};
            GtkStringList *tl = gtk_string_list_new(types);
            adw_combo_row_set_model(ADW_COMBO_ROW(e->typeRow), G_LIST_MODEL(tl));
            g_object_unref(tl);
            gtk_widget_set_name(e->typeRow, "medit-type");
            on(e->typeRow, "notify::selected", [e] { refreshState(e); });
            adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), e->typeRow);
            addPeople(e, edit, fields, "mainPerformers", "Primary artist links", false);
        }
        adw_preferences_page_add(ADW_PREFERENCES_PAGE(edit), ADW_PREFERENCES_GROUP(flags));
        if (e->kind != "track")
            addPeople(e, edit, fields, "credits", "Credits", true);
        if (e->kind == "track") {
            JsonObject *imp = jobj(info, "importDate");
            if (jbool(imp, "fromCreation") || jbool(imp, "fromModification")) {
                GtkWidget *ig = adw_preferences_group_new();
                e->importRow = adw_combo_row_new();
                adw_preferences_row_set_title(ADW_PREFERENCES_ROW(e->importRow), "Import date");
                GtkStringList *items = gtk_string_list_new(nullptr);
                gtk_string_list_append(items, "No change");
                e->importChoices = {""};
                if (jbool(imp, "fromCreation")) {
                    gtk_string_list_append(items, "Set from file creation date");
                    e->importChoices.push_back("creation");
                }
                if (jbool(imp, "fromModification")) {
                    gtk_string_list_append(items, "Set from file modification date");
                    e->importChoices.push_back("modification");
                }
                adw_combo_row_set_model(ADW_COMBO_ROW(e->importRow), G_LIST_MODEL(items));
                g_object_unref(items);
                gtk_widget_set_name(e->importRow, "medit-import");
                on(e->importRow, "notify::selected", [e] { refreshState(e); });
                adw_preferences_group_add(ADW_PREFERENCES_GROUP(ig), e->importRow);
                adw_preferences_page_add(ADW_PREFERENCES_PAGE(edit), ADW_PREFERENCES_GROUP(ig));
            }
        }
    }

    // Roon's tabs: the fields, the metadata preferences, and the options
    const bool trk = e->kind == "track";
    GtkWidget *stack = adw_view_stack_new();
    adw_view_stack_add_titled_with_icon(ADW_VIEW_STACK(stack), edit, "edit", trk ? "Edit tracks" : "Edit albums", "document-edit-symbolic");
    adw_view_stack_add_titled_with_icon(ADW_VIEW_STACK(stack), prefsPage(e, std::max<int>(int(e->oids.size()), int(jint(info, "count", 0)))), "prefs",
                                        "Metadata preference", "emblem-system-symbolic");
    adw_view_stack_add_titled_with_icon(ADW_VIEW_STACK(stack), optionsPage(e), "options", trk ? "Track options" : "Album options", "view-more-symbolic");
    adw_view_switcher_set_stack(ADW_VIEW_SWITCHER(e->tabs), ADW_VIEW_STACK(stack));
    gtk_widget_set_vexpand(stack, TRUE);
    clearChildren(e->body);
    gtk_box_append(GTK_BOX(e->body), stack);
    adw_view_stack_set_visible_child_name(ADW_VIEW_STACK(stack), jstr(info, "page") == "Options" ? "options" : "edit");
    refreshState(e);
}

bool ours(MEditor *e, JsonObject *info)
{
    if (!info || !jbool(info, "multi") || jstr(info, "kind") != e->kind)
        return false;
    JsonArray *oids = jarr(info, "oids");
    if (jlen(oids) == 0)
        return false;
    for (guint i = 0; i < jlen(oids); ++i)
        if (!e->asked.count(jstrAt(oids, i)))
            return false;
    return true;
}

void render(MEditor *e)
{
    JsonObject *info = S().propObj("editInfo");
    if (!ours(e, info)) {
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
    // Rebuild only when the data is new (a reload after Save), never under the user's typing.
    const std::string sig = jsonText(S().prop("editInfo"));
    if (sig == e->builtFor)
        return;
    e->builtFor = sig;
    build(e, info);
    adw_view_stack_set_visible_child_name(ADW_VIEW_STACK(e->stack), "form");
}

} // namespace

void openMultiEditor(const std::string &kindIn, const J &target)
{
    const std::string kind = kindIn == "album" ? "album" : "track";
    auto *e = new MEditor;
    e->kind = kind;
    JsonArray *oids = jarr(target.obj(), "oids");
    for (guint i = 0; i < jlen(oids); ++i)
        e->asked.insert(jstrAt(oids, i));
    J a{{"kind", kind}};
    if (JsonObject *t = target.obj()) {
        GList *members = json_object_get_members(t);
        for (GList *it = members; it; it = it->next) {
            const char *k = static_cast<const char *>(it->data);
            if (std::string(k) != "kind")
                a.set(k, Jv(json_node_copy(json_object_get_member(t, k))));
        }
        g_list_free(members);
    }
    S().call("editLoad", a);
    e->dialog = adw_dialog_new();
    adw_dialog_set_title(e->dialog, kind == "album" ? "Edit albums" : "Edit tracks");
    adw_dialog_set_content_width(e->dialog, 560);
    adw_dialog_set_content_height(e->dialog, 700);
    GtkWidget *tv = adw_toolbar_view_new();
    GtkWidget *hb = adw_header_bar_new();
    adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(hb), FALSE);
    adw_header_bar_set_show_start_title_buttons(ADW_HEADER_BAR(hb), FALSE);
    GtkWidget *cancel = gtk_button_new_with_label("Cancel");
    gtk_widget_set_name(cancel, "medit-cancel");
    adw_header_bar_pack_start(ADW_HEADER_BAR(hb), cancel);
    e->save = gtk_button_new_with_label("Save");
    gtk_widget_set_name(e->save, "medit-save");
    addClasses(e->save, {"suggested-action"});
    gtk_widget_set_sensitive(e->save, FALSE);
    adw_header_bar_pack_end(ADW_HEADER_BAR(hb), e->save);
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hb);
    // Roon's three tabs under the header, as in the single editor
    e->tabs = adw_view_switcher_new();
    adw_view_switcher_set_policy(ADW_VIEW_SWITCHER(e->tabs), ADW_VIEW_SWITCHER_POLICY_WIDE);
    gtk_widget_set_name(e->tabs, "medit-tabs");
    gtk_widget_set_halign(e->tabs, GTK_ALIGN_CENTER);
    setMargins(e->tabs, sp::s, sp::m, sp::s, sp::m);
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), e->tabs);
    e->stack = adw_view_stack_new();
    e->body = vbox(0);
    gtk_widget_set_name(e->body, "medit-body");
    adw_view_stack_add_named(ADW_VIEW_STACK(e->stack), spinnerPage(), "loading");
    adw_view_stack_add_named(ADW_VIEW_STACK(e->stack), statusPage("dialog-warning-symbolic", "Roon didn't send the editor.", "Close this and try again."), "failed");
    adw_view_stack_add_named(ADW_VIEW_STACK(e->stack), e->body, "form");
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), e->stack);
    adw_dialog_set_child(e->dialog, tv);
    adw_dialog_set_default_widget(e->dialog, nullptr);
    // leaving with unsaved changes asks first (Roon's text)
    g_signal_connect(e->dialog, "close-attempt", cb(+[](AdwDialog *d, gpointer ud) {
        auto *ed = static_cast<MEditor *>(ud);
        AdwDialog *c = adw_alert_dialog_new("Unsaved changes", "Are you sure you want to leave without saving your changes?");
        adw_alert_dialog_add_responses(ADW_ALERT_DIALOG(c), "stay", "Cancel", "leave", "Leave", nullptr);
        adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(c), "leave", ADW_RESPONSE_DESTRUCTIVE);
        adw_alert_dialog_set_default_response(ADW_ALERT_DIALOG(c), "stay");
        adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(c), "stay");
        g_object_set_data(G_OBJECT(c), "editor", ed);
        g_signal_connect(c, "response", cb(+[](AdwAlertDialog *dlg, const char *resp, gpointer) {
            if (g_strcmp0(resp, "leave") != 0)
                return;
            auto *ed2 = static_cast<MEditor *>(g_object_get_data(G_OBJECT(dlg), "editor"));
            adw_dialog_set_can_close(ed2->dialog, TRUE);
            adw_dialog_close(ed2->dialog);
        }), nullptr);
        app().present(c);
        (void)d;
    }), e);
    onClick(cancel, [e] { adw_dialog_close(e->dialog); });
    onClick(e->save, [e] {
        J a{{"kind", e->kind}, {"oids", Jv::strings(e->oids)}, {"fields", saveFields(e)}};
        J prefs = savePrefs(e);
        if (json_object_get_size(prefs.obj()) > 0)
            a.set("prefs", prefs);
        if (e->importRow)
            if (const guint s = adw_combo_row_get_selected(ADW_COMBO_ROW(e->importRow)); s > 0 && s < e->importChoices.size())
                a.set("importDate", e->importChoices[s]);
        S().call("editSave", a);
        adw_dialog_set_can_close(e->dialog, TRUE);
        adw_dialog_close(e->dialog);
    });
    S().watch(e->stack, "editInfo", [e] { render(e); });
    g_object_set_data_full(G_OBJECT(e->dialog), "editor", e, +[](gpointer p) { delete static_cast<MEditor *>(p); });
    on(e->dialog, "closed", [] { S().call("editClear"); });
    app().present(e->dialog);
}

} // namespace loom::gtk
