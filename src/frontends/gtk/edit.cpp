// Roon's single metadata editors (dialog_edit_albums, dialog_edit_tracks, dialog_edit_performers, dialog_edit_works):
// one dialog over the editInfo prop with Roon's three tabs (Options, Metadata preference, Edit). editLoad opens it,
// editSave writes only the fields that changed, editRevert clears chosen fields, editClear goes out when it closes.
// Every field is drawn from its unit (docs/ipc-protocol.md "Editors"): its layers (Roon / file / your edit), its kind
// (text, date, number, choice, yes/no, date and time, image, grouping, lists of strings / artists, credits).
#include "menus.h"
#include "spacing.h"

#include "app.h"
#include "editparts.h"
#include "weblinks.h"
#include "widgets.h"
#include "wizards.h"

#include <adwaita.h>

#include <algorithm>
#include <map>
#include <memory>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

struct FieldState {
    std::string key, kind, label;
    std::string pref, prefLoaded;
    JsonNode *editValue = nullptr;     // the value the user typed or picked (for pref "edit")
    bool dirty = false;                // editValue differs from what was loaded
    bool hasFile = false, hasMeta = false, hasEdit = false, canBase = false, required = false;
    // lists
    std::vector<J> values, valuesLoaded;
    std::shared_ptr<CreditsState> credits;
    std::string upload;                // image: a local file to send
    GtkWidget *sourceLabel = nullptr;  // "Roon" / "Your file" / "Edited"
    std::function<void()> refreshWidget;   // puts the widget back in line with pref / value
    ~FieldState()
    {
        if (editValue)
            json_node_unref(editValue);
    }
};

struct Editor {
    AdwDialog *dialog = nullptr;
    GtkWidget *save = nullptr, *stack = nullptr, *tabs = nullptr, *switcher = nullptr, *header = nullptr;
    GtkWidget *optionsPage = nullptr, *prefsPage = nullptr, *editPage = nullptr;
    std::string kind, oid;
    std::map<std::string, std::unique_ptr<FieldState>> fields;
    std::vector<std::string> order;
    std::string importDateFrom;        // "creation" | "modification"
    std::string builtFor, lastTab = "edit";
    bool guarding = false;
};

std::string layerName(const std::string &pref)
{
    return pref == "edit" ? "Edited" : pref == "file" ? "Your file" : pref == "base" ? "Best" : "Roon";
}

std::string valueText(JsonNode *n)
{
    if (!n || JSON_NODE_HOLDS_NULL(n))
        return "";
    if (JSON_NODE_HOLDS_VALUE(n) && json_node_get_value_type(n) == G_TYPE_BOOLEAN)
        return json_node_get_boolean(n) ? "Yes" : "No";
    if (JSON_NODE_HOLDS_OBJECT(n)) {
        JsonObject *o = json_node_get_object(n);
        if (jhas(o, "width"))
            return std::to_string(jint(o, "width", 0)) + " x " + std::to_string(jint(o, "height", 0)) + (jstr(o, "format").empty() ? "" : " " + jstr(o, "format"));
        if (jhas(o, "trackCount"))
            return std::to_string(jint(o, "trackCount", 0)) + " tracks, " + std::to_string(jint(o, "performanceCount", 0)) + " performances";
        return jstr(o, "name");
    }
    return jstr(n);
}

// A yes / no field's two words.
std::pair<const char *, const char *> boolWords(const FieldState *f)
{
    return f->key == "displayDiscMetadata" ? std::pair{"Display", "Hide"} : std::pair{"Yes", "No"};
}

std::string layerText(const FieldState *f, JsonNode *n)
{
    if (n && JSON_NODE_HOLDS_VALUE(n) && json_node_get_value_type(n) == G_TYPE_BOOLEAN)
        return json_node_get_boolean(n) ? boolWords(f).first : boolWords(f).second;
    return valueText(n);
}

bool fieldChanged(const FieldState *f)
{
    if (f->kind == "strings" || f->kind == "performers")
        return f->values.size() != f->valuesLoaded.size() ||
               !std::equal(f->values.begin(), f->values.end(), f->valuesLoaded.begin(), [](const J &a, const J &b) { return a.text() == b.text(); }) ||
               f->pref != f->prefLoaded;
    if (f->kind == "credits") {
        if (!f->credits)
            return false;
        if (!f->credits->added.empty())
            return true;
        return std::find(f->credits->removed.begin(), f->credits->removed.end(), true) != f->credits->removed.end();
    }
    return f->dirty || f->pref != f->prefLoaded || !f->upload.empty();
}

bool anyChange(const Editor *e)
{
    for (const auto &[k, f] : e->fields)
        if (fieldChanged(f.get()))
            return true;
    return !e->importDateFrom.empty();
}

void refresh(Editor *e)
{
    for (const auto &[k, f] : e->fields)
        if (f->sourceLabel)
            gtk_label_set_text(GTK_LABEL(f->sourceLabel), layerName(f->pref).c_str());
    bool ok = true;
    for (const auto &[k, f] : e->fields)
        if (f->required && f->pref == "edit" && valueText(f->editValue).find_first_not_of(" \t") == std::string::npos)
            ok = false;
    if (e->save)
        gtk_widget_set_sensitive(e->save, anyChange(e) && ok);
}

void setEdit(Editor *e, FieldState *f, JsonNode *v)
{
    if (f->editValue)
        json_node_unref(f->editValue);
    f->editValue = v;
    f->dirty = true;
    f->pref = "edit";
    refresh(e);
}

// The layer menu of a unit (Roon's "Prefer Roon data" / "Prefer file" / "Prefer best" / "Edit" choices).
GtkWidget *layerMenu(Editor *e, FieldState *f, JsonObject *u)
{
    GtkWidget *mb = gtk_menu_button_new();
    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(mb), "view-more-symbolic");
    addClasses(mb, {"flat"});
    gtk_widget_set_valign(mb, GTK_ALIGN_CENTER);
    gtk_widget_set_tooltip_text(mb, "Metadata preference");
    gtk_widget_set_name(mb, ("edit-prefs-" + f->key).c_str());
    GtkWidget *pop = gtk_popover_new();
    GtkWidget *box = vbox(sp::xs);
    setMargins(box, sp::s);
    struct Layer {
        const char *pref, *text;
        bool has;
        std::string value;
    };
    const Layer layers[] = {{"meta", "Prefer Roon data", f->hasMeta, layerText(f, jmember(u, "meta"))},
                            {"file", "Prefer file data", f->hasFile, layerText(f, jmember(u, "file"))},
                            {"base", "Prefer best", f->canBase, layerText(f, jmember(u, "base"))},
                            {"edit", "Edit", true, layerText(f, jmember(u, "edit"))}};
    for (const Layer &l : layers) {
        if (!l.has)
            continue;
        GtkWidget *b = gtk_button_new();
        addClasses(b, {"flat"});
        GtkWidget *col = vbox(0);
        gtk_box_append(GTK_BOX(col), label(l.text));
        if (std::string(l.pref) != "edit") {
            GtkWidget *v = label(l.value.empty() ? "No value set" : l.value, {"dim-label", "caption"});
            gtk_label_set_ellipsize(GTK_LABEL(v), PANGO_ELLIPSIZE_END);
            gtk_label_set_max_width_chars(GTK_LABEL(v), 32);
            gtk_box_append(GTK_BOX(col), v);
        }
        gtk_button_set_child(GTK_BUTTON(b), col);
        gtk_widget_set_name(b, (std::string("edit-layer-") + f->key + "-" + l.pref).c_str());
        const std::string pref = l.pref;
        onClick(b, [e, f, pop, pref] {
            f->pref = pref;
            gtk_popover_popdown(GTK_POPOVER(pop));
            if (f->refreshWidget)
                f->refreshWidget();
            refresh(e);
        });
        gtk_box_append(GTK_BOX(box), b);
    }
    // Roon's caption for the layer in use
    const std::string caption = f->pref == "file" && !f->hasMeta ? "Data from your file is being used because Roon does not have this data."
                              : f->pref == "meta" && !f->hasFile  ? "Roon data is being used because your file does not have this data."
                                                                  : "";
    if (!caption.empty()) {
        GtkWidget *c = label(caption, {"dim-label", "caption"});
        gtk_label_set_wrap(GTK_LABEL(c), TRUE);
        gtk_label_set_max_width_chars(GTK_LABEL(c), 34);
        gtk_box_append(GTK_BOX(box), c);
    }
    gtk_popover_set_child(GTK_POPOVER(pop), box);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(mb), pop);
    return mb;
}

void addSource(Editor *e, FieldState *f, JsonObject *u, GtkWidget *row, bool entryRow)
{
    f->sourceLabel = label(layerName(f->pref), {"dim-label", "caption"});
    gtk_widget_set_valign(f->sourceLabel, GTK_ALIGN_CENTER);
    if (entryRow) {
        adw_entry_row_add_suffix(ADW_ENTRY_ROW(row), f->sourceLabel);
        adw_entry_row_add_suffix(ADW_ENTRY_ROW(row), layerMenu(e, f, u));
    } else {
        adw_action_row_add_suffix(ADW_ACTION_ROW(row), f->sourceLabel);
        adw_action_row_add_suffix(ADW_ACTION_ROW(row), layerMenu(e, f, u));
    }
}

// the value a layer has, as the widgets show it
JsonNode *layerValue(JsonObject *u, const std::string &pref)
{
    if (pref == "edit")
        return jmember(u, "edit") ? jmember(u, "edit") : jmember(u, "value");
    return jmember(u, pref.c_str());
}

// --- text, numbers, places ----------------------------------------------------------------------
GtkWidget *textRow(Editor *e, FieldState *f, JsonObject *u)
{
    GtkWidget *row = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), f->label.c_str());
    gtk_widget_set_name(row, ("edit-" + f->key).c_str());
    if (f->kind == "int")
        adw_entry_row_set_input_purpose(ADW_ENTRY_ROW(row), GTK_INPUT_PURPOSE_DIGITS);
    auto quiet = std::make_shared<bool>(false);
    f->refreshWidget = [f, u2 = std::make_shared<J>(u), row, quiet] {
        *quiet = true;
        gtk_editable_set_text(GTK_EDITABLE(row), f->pref == "edit" && f->editValue ? valueText(f->editValue).c_str() : valueText(layerValue(u2->obj(), f->pref)).c_str());
        *quiet = false;
    };
    f->refreshWidget();
    on(row, "changed", [e, f, row, quiet] {
        if (*quiet)
            return;
        const std::string t = gtk_editable_get_text(GTK_EDITABLE(row));
        JsonNode *n = json_node_new(JSON_NODE_VALUE);
        if (f->kind == "int" && !t.empty())
            json_node_set_int(n, std::atoll(t.c_str()));
        else if (f->kind == "int")
            json_node_init_null(n);
        else
            json_node_set_string(n, t.c_str());
        setEdit(e, f, n);
    });
    addSource(e, f, u, row, true);
    return row;
}

// --- dates: Roon's "YYYY" "MM" "DD" boxes (and "Hour" "Minute" "Second" for the import date) -----------------
GtkWidget *dateRow(Editor *e, FieldState *f, JsonObject *u, bool withTime)
{
    GtkWidget *row = adw_action_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), f->label.c_str());
    gtk_widget_set_name(row, ("edit-" + f->key).c_str());
    GtkWidget *line = hbox(sp::xs);
    gtk_widget_set_valign(line, GTK_ALIGN_CENTER);
    std::vector<GtkWidget *> parts;
    const char *ph[] = {"YYYY", "MM", "DD", "HH", "MM", "SS"};
    const char *tips[] = {"Year", "Month", "Day", "Hour", "Minute", "Second"};
    for (int i = 0; i < (withTime ? 6 : 3); ++i) {
        GtkWidget *en = gtk_entry_new();
        gtk_entry_set_placeholder_text(GTK_ENTRY(en), ph[i]);
        gtk_widget_set_tooltip_text(en, tips[i]);
        gtk_entry_set_max_length(GTK_ENTRY(en), i == 0 ? 4 : 2);
        gtk_editable_set_width_chars(GTK_EDITABLE(en), i == 0 ? 4 : 2);
        gtk_entry_set_input_purpose(GTK_ENTRY(en), GTK_INPUT_PURPOSE_DIGITS);
        gtk_widget_set_name(en, ("edit-" + f->key + "-" + std::to_string(i)).c_str());
        gtk_box_append(GTK_BOX(line), en);
        parts.push_back(en);
    }
    adw_action_row_add_suffix(ADW_ACTION_ROW(row), line);
    auto quiet = std::make_shared<bool>(false);
    auto u2 = std::make_shared<J>(u);
    f->refreshWidget = [f, u2, parts, quiet] {
        const std::string v = f->pref == "edit" && f->editValue ? valueText(f->editValue) : valueText(layerValue(u2->obj(), f->pref));
        // "YYYY[-MM[-DD]]" or "YYYY-MM-DDTHH:MM:SS"
        const size_t at[] = {0, 5, 8, 11, 14, 17}, len[] = {4, 2, 2, 2, 2, 2};
        *quiet = true;
        for (size_t i = 0; i < parts.size(); ++i)
            gtk_editable_set_text(GTK_EDITABLE(parts[i]), v.size() >= at[i] + len[i] ? v.substr(at[i], len[i]).c_str() : "");
        *quiet = false;
    };
    f->refreshWidget();
    for (GtkWidget *p : parts)
        on(p, "changed", [e, f, parts, quiet, withTime] {
            if (*quiet)
                return;
            std::vector<std::string> v;
            for (GtkWidget *q : parts)
                v.push_back(gtk_editable_get_text(GTK_EDITABLE(q)));
            std::string out = v[0];
            if (!v[1].empty())
                out += "-" + std::string(v[1].size() == 1 ? "0" : "") + v[1];
            if (!v[1].empty() && !v[2].empty())
                out += "-" + std::string(v[2].size() == 1 ? "0" : "") + v[2];
            if (withTime) {
                auto two = [](const std::string &s) { return s.empty() ? std::string("00") : s.size() == 1 ? "0" + s : s; };
                out = v[0] + "-" + two(v[1]) + "-" + two(v[2]) + "T" + two(v[3]) + ":" + two(v[4]) + ":" + two(v[5]);
            }
            JsonNode *n = json_node_new(JSON_NODE_VALUE);
            json_node_set_string(n, out.c_str());
            setEdit(e, f, n);
        });
    addSource(e, f, u, row, false);
    return row;
}

// --- choices and yes / no -----------------------------------------------------------------------------
GtkWidget *choiceRow(Editor *e, FieldState *f, JsonObject *u, const std::vector<std::pair<std::string, JsonNode *>> &choices)
{
    GtkWidget *row = adw_combo_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), f->label.c_str());
    gtk_widget_set_name(row, ("edit-" + f->key).c_str());
    GtkStringList *sl = gtk_string_list_new(nullptr);
    auto nodes = std::make_shared<std::vector<std::shared_ptr<JsonNode>>>();
    for (const auto &[l, n] : choices) {
        gtk_string_list_append(sl, l.c_str());
        nodes->emplace_back(n, json_node_unref);
    }
    adw_combo_row_set_model(ADW_COMBO_ROW(row), G_LIST_MODEL(sl));
    g_object_unref(sl);
    auto quiet = std::make_shared<bool>(false);
    auto u2 = std::make_shared<J>(u);
    f->refreshWidget = [f, u2, row, nodes, quiet] {
        JsonNode *v = f->pref == "edit" && f->editValue ? f->editValue : layerValue(u2->obj(), f->pref);
        guint sel = GTK_INVALID_LIST_POSITION;
        for (guint i = 0; i < nodes->size(); ++i)
            if (v && jsonText(v) == jsonText((*nodes)[i].get()))
                sel = i;
        *quiet = true;
        adw_combo_row_set_selected(ADW_COMBO_ROW(row), sel);
        *quiet = false;
    };
    f->refreshWidget();
    on(row, "notify::selected", [e, f, row, nodes, quiet] {
        const guint i = adw_combo_row_get_selected(ADW_COMBO_ROW(row));
        if (!*quiet && i < nodes->size())
            setEdit(e, f, json_node_copy((*nodes)[i].get()));
    });
    addSource(e, f, u, row, false);
    return row;
}

JsonNode *boolNode(bool b)
{
    JsonNode *n = json_node_new(JSON_NODE_VALUE);
    json_node_set_boolean(n, b);
    return n;
}

JsonNode *strNode(const std::string &s)
{
    JsonNode *n = json_node_new(JSON_NODE_VALUE);
    json_node_set_string(n, s.c_str());
    return n;
}

// --- image: Album artwork / Photo ---------------------------------------------------------------------
GtkWidget *imageRow(Editor *e, FieldState *f, JsonObject *u)
{
    GtkWidget *row = adw_action_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), f->label.c_str());
    gtk_widget_set_name(row, ("edit-" + f->key).c_str());
    GtkWidget *pic = cover("", 64, e->kind == "album" ? CoverShape::Square : CoverShape::Round, "image-x-generic-symbolic");
    adw_action_row_add_prefix(ADW_ACTION_ROW(row), pic);
    // DT-40: the preview opens the big image dialog (edit.broo:1927 edit_albums.main_image)
    auto shownKey = std::make_shared<std::string>();
    gtk_widget_set_name(pic, "edit-image-preview");
    gtk_widget_set_cursor_from_name(pic, "pointer");
    gtk_widget_set_tooltip_text(pic, "View bigger");
    onActivate(pic, [shownKey] { openBigImage(*shownKey); });
    auto u2 = std::make_shared<J>(u);
    f->refreshWidget = [f, u2, row, pic, shownKey] {
        JsonNode *v = layerValue(u2->obj(), f->pref);
        if (!f->upload.empty()) {
            adw_action_row_set_subtitle(ADW_ACTION_ROW(row), esc(f->upload).c_str());
            return;
        }
        *shownKey = jstr(jobj(v), "key");
        coverSetKey(pic, jstr(jobj(v), "key"));
        adw_action_row_set_subtitle(ADW_ACTION_ROW(row), valueText(v).empty() ? "No image" : valueText(v).c_str());
    };
    f->refreshWidget();
    GtkWidget *add = gtk_button_new_with_label(valueText(jmember(u, "value")).empty() ? "Add image" : "Change image");
    addClasses(add, {"flat"});
    gtk_widget_set_valign(add, GTK_ALIGN_CENTER);
    gtk_widget_set_name(add, ("edit-" + f->key + "-add").c_str());
    onClick(add, [e, f] {
        editImageDialog([e, f](const std::string &path) {
            f->upload = path;
            f->pref = "edit";
            if (f->refreshWidget)
                f->refreshWidget();
            refresh(e);
        });
    });
    adw_action_row_add_suffix(ADW_ACTION_ROW(row), add);
    addSource(e, f, u, row, false);
    return row;
}

// --- Multi-part composition grouping -----------------------------------------------------------------
GtkWidget *groupingRow(Editor *e, FieldState *f, JsonObject *u)
{
    GtkWidget *row = adw_expander_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), f->label.c_str());
    gtk_widget_set_name(row, ("edit-" + f->key).c_str());
    JsonObject *v = jobj(u, "value");
    adw_expander_row_set_subtitle(ADW_EXPANDER_ROW(row), (std::to_string(jint(v, "trackCount", 0)) + " tracks, " + std::to_string(jint(v, "performanceCount", 0)) + " performances").c_str());
    GtkWidget *cap = adw_action_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(cap), "Since neither your files nor Roon provide composition/part information, Roon is attempting to re-construct "
                                                          "this information using track titles.");
    adw_action_row_set_title_lines(ADW_ACTION_ROW(cap), 0);
    gtk_widget_add_css_class(cap, "dim-label");
    adw_expander_row_add_row(ADW_EXPANDER_ROW(row), cap);
    GtkWidget *off = adw_switch_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(off), "Disable multi-part compositions on this album");
    adw_switch_row_set_active(ADW_SWITCH_ROW(off), f->prefLoaded == "edit");
    gtk_widget_set_name(off, "edit-grouping-off");
    on(off, "notify::active", [e, f, off] {
        f->pref = adw_switch_row_get_active(ADW_SWITCH_ROW(off)) ? "edit" : (f->prefLoaded == "edit" ? "meta" : f->prefLoaded);
        refresh(e);
    });
    adw_expander_row_add_row(ADW_EXPANDER_ROW(row), off);
    return row;
}

// --- lists: genres, labels (strings), primary artist links, composers (performers) ---------------------------
std::string itemName(const J &j)
{
    JsonNode *n = j.node();
    std::string out = JSON_NODE_HOLDS_OBJECT(n) ? jstr(json_node_get_object(n), "name") : jstr(n);
    json_node_unref(n);
    return out;
}

GtkWidget *listGroup(Editor *e, FieldState *f, JsonObject *u)
{
    GtkWidget *grp = adw_preferences_group_new();
    adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(grp), f->label.c_str());
    gtk_widget_set_name(grp, ("edit-" + f->key).c_str());
    GtkWidget *chips = adw_wrap_box_new();
    adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(chips), sp::s);
    adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(chips), sp::s);
    GtkWidget *holder = gtk_list_box_row_new();
    gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(holder), FALSE);
    setMargins(chips, sp::m, sp::m, sp::m, sp::m);
    gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(holder), chips);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(grp), holder);
    auto render = std::make_shared<std::function<void()>>();
    *render = [e, f, chips, render] {
        clearChildren(chips);
        for (size_t i = 0; i < f->values.size(); ++i) {
            GtkWidget *chip = hbox(sp::xs);
            addClasses(chip, {"genre-edit-chip"});
            if (f->kind == "performers") {
                JsonNode *n = f->values[i].node();
                gtk_box_append(GTK_BOX(chip), avatar(itemName(f->values[i]), JSON_NODE_HOLDS_OBJECT(n) ? jstr(json_node_get_object(n), "image") : "", 20));
                json_node_unref(n);
            }
            gtk_box_append(GTK_BOX(chip), label(itemName(f->values[i])));
            GtkWidget *x = iconButton("window-close-symbolic", "Remove", {"flat", "circular"});
            gtk_widget_set_name(x, ("edit-" + f->key + "-remove").c_str());
            onClick(x, [e, f, i, render] {
                if (i < f->values.size())
                    f->values.erase(f->values.begin() + long(i));
                (*render)();
                refresh(e);
            });
            gtk_box_append(GTK_BOX(chip), x);
            adw_wrap_box_append(ADW_WRAP_BOX(chips), chip);
        }
        if (f->values.empty())
            adw_wrap_box_append(ADW_WRAP_BOX(chips), label("No value set", {"dim-label"}));
    };
    (*render)();
    if (f->kind == "performers") {
        GtkWidget *add = adw_button_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(add), f->key == "composers" ? "Add composer" : "Add primary artist");
        adw_button_row_set_start_icon_name(ADW_BUTTON_ROW(add), "list-add-symbolic");
        gtk_widget_set_name(add, ("edit-" + f->key + "-add").c_str());
        on(add, "activated", [e, f, render] {
            pickArtist("Choose artist", [e, f, render](const J &perf) {
                JsonObject *p = perf.obj();
                f->values.push_back(jstr(p, "id").empty() ? J{{"name", jstr(p, "name")}} : J{{"id", jstr(p, "id")}, {"name", jstr(p, "name")}, {"image", jstr(p, "image")}});
                (*render)();
                refresh(e);
            });
        });
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(grp), add);
        return grp;
    }
    // strings with Roon's autocomplete (genres, labels)
    GtkWidget *add = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(add), f->key == "genres" ? "Search for genre" : f->key == "labels" ? "Additional labels?" : "Add");
    gtk_widget_set_name(add, ("edit-" + f->key + "-add").c_str());
    GtkWidget *sugg = adw_wrap_box_new();
    adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(sugg), sp::s);
    setMargins(sugg, sp::s, sp::m, sp::s, sp::m);
    GtkWidget *suggRow = gtk_list_box_row_new();
    gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(suggRow), FALSE);
    gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(suggRow), sugg);
    gtk_widget_set_visible(suggRow, FALSE);
    auto addValue = [e, f, render, add](const std::string &v) {
        std::string t = v;
        t.erase(0, t.find_first_not_of(" \t"));
        if (const size_t last = t.find_last_not_of(" \t"); last != std::string::npos)
            t.erase(last + 1);
        if (t.empty())
            return;
        for (const J &x : f->values)
            if (itemName(x) == t)
                return;
        f->values.push_back(J{{"name", t}});
        gtk_editable_set_text(GTK_EDITABLE(add), "");
        (*render)();
        refresh(e);
    };
    const std::string pickerKind = f->key == "genres" ? "genres" : "labels";
    on(add, "changed", [add, pickerKind] {
        const std::string t = gtk_editable_get_text(GTK_EDITABLE(add));
        if (t.size() >= 2)
            S().call("editPicker", J{{"kind", pickerKind}, {"filter", t}});
    });
    S().watch(sugg, "editPicker", [sugg, suggRow, add, pickerKind, addValue] {
        clearChildren(sugg);
        JsonObject *p = S().propObj("editPicker");
        const std::string t = gtk_editable_get_text(GTK_EDITABLE(add));
        int n = 0;
        if (jstr(p, "kind") == pickerKind && !t.empty() && jstr(p, "filter") == t)
            for (guint i = 0; i < jlen(jarr(p, "items")) && n < 8; ++i, ++n) {
                const std::string name = jstr(jat(jarr(p, "items"), i), "name");
                GtkWidget *b = gtk_button_new_with_label(name.c_str());
                addClasses(b, {"pill", "small"});
                gtk_widget_set_name(b, "edit-suggestion");
                onClick(b, [addValue, name] { addValue(name); });
                adw_wrap_box_append(ADW_WRAP_BOX(sugg), b);
            }
        gtk_widget_set_visible(suggRow, n > 0);
    }, false);
    on(add, "entry-activated", [add, addValue] { addValue(gtk_editable_get_text(GTK_EDITABLE(add))); });
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(grp), add);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(grp), suggRow);
    if (f->key == "labels" && (f->hasFile || f->hasMeta)) {
        // the labels unit's own layer: Prefer Roon / Prefer file
        GtkWidget *pr = adw_combo_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(pr), "Labels from");
        const char *pl[] = {"Prefer Roon", "Prefer file", nullptr};
        GtkStringList *sl = gtk_string_list_new(pl);
        adw_combo_row_set_model(ADW_COMBO_ROW(pr), G_LIST_MODEL(sl));
        g_object_unref(sl);
        adw_combo_row_set_selected(ADW_COMBO_ROW(pr), f->pref == "file" ? 1 : 0);
        gtk_widget_set_name(pr, "edit-labels-pref");
        on(pr, "notify::selected", [e, f, pr] {
            f->pref = adw_combo_row_get_selected(ADW_COMBO_ROW(pr)) == 1 ? "file" : "meta";
            refresh(e);
        });
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(grp), pr);
    }
    (void)u;
    return grp;
}

// --- credits ------------------------------------------------------------------------------------------
GtkWidget *creditsRow(Editor *e, FieldState *f)
{
    GtkWidget *row = adw_action_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), "Credits");
    gtk_widget_set_name(row, "edit-credits");
    auto summary = [f, row] {
        int removed = 0;
        for (bool r : f->credits->removed)
            removed += r;
        std::string s = std::to_string(f->credits->base.size()) + " credits";
        if (removed)
            s += " · " + std::to_string(removed) + " removed";
        if (!f->credits->added.empty())
            s += " · " + (f->credits->added.size() == 1 ? std::string("1 credit added") : std::to_string(f->credits->added.size()) + " credits added");
        adw_action_row_set_subtitle(ADW_ACTION_ROW(row), s.c_str());
    };
    summary();
    GtkWidget *b = gtk_button_new_with_label("Edit credits");
    addClasses(b, {"flat"});
    gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
    gtk_widget_set_name(b, "edit-credits-open");
    onClick(b, [e, f, summary] {
        editCreditsDialog(e->kind == "album" ? "album" : "track", f->credits, [e, summary] {
            summary();
            refresh(e);
        });
    });
    adw_action_row_add_suffix(ADW_ACTION_ROW(row), b);
    return row;
}

// --- discs (box sets): dialog_edit_discs and dialog_edit_disc ----------------------------------------------
void discEditor(Editor *e, JsonObject *disc, int count)
{
    const int n = int(jint(disc, "mediaNumber", 1));
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, ("Disc " + std::to_string(n)).c_str());
    adw_dialog_set_content_width(d, 460);
    adw_dialog_set_content_height(d, 620);
    GtkWidget *tv = adw_toolbar_view_new();
    GtkWidget *hdr = adw_header_bar_new();
    adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(hdr), FALSE);
    adw_header_bar_set_show_start_title_buttons(ADW_HEADER_BAR(hdr), FALSE);
    GtkWidget *cancel = gtk_button_new_with_label("Cancel");
    onClick(cancel, [d] { adw_dialog_close(d); });
    GtkWidget *save = gtk_button_new_with_label("Save");
    gtk_widget_add_css_class(save, "suggested-action");
    gtk_widget_set_name(save, "disc-save");
    adw_header_bar_pack_start(ADW_HEADER_BAR(hdr), cancel);
    adw_header_bar_pack_end(ADW_HEADER_BAR(hdr), save);
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hdr);
    GtkWidget *page = adw_preferences_page_new();
    GtkWidget *g1 = adw_preferences_group_new();
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g1));
    const bool identified = jbool(disc, "identified");
    GtkWidget *idRow = adw_action_row_new();
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(idRow), FALSE);
    if (identified) {
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(idRow), "Identified as");
        adw_action_row_set_subtitle(ADW_ACTION_ROW(idRow), (jstr(disc, "memberAlbumTitle").empty() ? "An album in Roon" : jstr(disc, "memberAlbumTitle")).c_str());
    } else {
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(idRow), "Not identified");
        adw_action_row_set_subtitle(ADW_ACTION_ROW(idRow), "Match this disc to an album to fill in title, year and artwork.");
    }
    GtkWidget *ident = gtk_button_new_with_label("Identify");
    gtk_widget_set_valign(ident, GTK_ALIGN_CENTER);
    gtk_widget_set_name(ident, "disc-identify");
    const std::string oid = e->oid;
    onClick(ident, [d, oid, n, count] {
        adw_dialog_close(d);
        openDiscIdentify(oid, n, count);
    });
    adw_action_row_add_suffix(ADW_ACTION_ROW(idRow), ident);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g1), idRow);
    GtkWidget *g2 = adw_preferences_group_new();
    adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(g2), "Or edit manually");
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g2));
    GtkWidget *title = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(title), "Disc title");
    gtk_editable_set_text(GTK_EDITABLE(title), valueText(jmember(jobj(disc, "title"), "value")).empty() ? jstr(disc, "title").c_str()
                                                                                                         : valueText(jmember(jobj(disc, "title"), "value")).c_str());
    gtk_widget_set_name(title, "disc-title");
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g2), title);
    GtkWidget *year = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(year), "Release date");
    adw_entry_row_set_input_purpose(ADW_ENTRY_ROW(year), GTK_INPUT_PURPOSE_DIGITS);
    gtk_editable_set_text(GTK_EDITABLE(year), (valueText(jmember(jobj(disc, "releaseDate"), "value")).empty() ? jstr(disc, "releaseDate")
                                                                                                           : valueText(jmember(jobj(disc, "releaseDate"), "value")))
                                                  .substr(0, 4)
                                                  .c_str());
    gtk_widget_set_name(year, "disc-year");
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g2), year);
    // Disc artwork: Prefer best / Prefer Roon / Prefer file / Edit
    GtkWidget *art = adw_combo_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(art), "Disc artwork");
    const char *arts[] = {"Prefer best", "Prefer Roon", "Prefer file", "Edit", nullptr};
    GtkStringList *sl = gtk_string_list_new(arts);
    adw_combo_row_set_model(ADW_COMBO_ROW(art), G_LIST_MODEL(sl));
    g_object_unref(sl);
    const std::string artPref = jstr(jobj(disc, "artwork"), "preference");
    adw_combo_row_set_selected(ADW_COMBO_ROW(art), artPref == "meta" ? 1 : artPref == "file" ? 2 : artPref == "edit" ? 3 : 0);
    gtk_widget_set_name(art, "disc-artwork");
    {
        // DT-40: the disc artwork preview (edit.broo:1927 edit_disc.artwork) opens the big image dialog
        const std::string discKey = jstr(jobj(disc, "image"), "key").empty() ? jstr(disc, "image") : jstr(jobj(disc, "image"), "key");
        if (!discKey.empty()) {
            GtkWidget *prev = cover(discKey, 40, CoverShape::Round, "media-optical-symbolic");
            gtk_widget_set_name(prev, "disc-artwork-preview");
            gtk_widget_set_cursor_from_name(prev, "pointer");
            gtk_widget_set_tooltip_text(prev, "View bigger");
            onActivate(prev, [discKey] { openBigImage(discKey); });
            adw_action_row_add_prefix(ADW_ACTION_ROW(art), prev);
        }
    }
    auto upload = std::make_shared<std::string>();
    GtkWidget *addImg = gtk_button_new_with_label("Add image");
    addClasses(addImg, {"flat"});
    gtk_widget_set_valign(addImg, GTK_ALIGN_CENTER);
    onClick(addImg, [upload, art] {
        editImageDialog([upload, art](const std::string &p) {
            *upload = p;
            adw_combo_row_set_selected(ADW_COMBO_ROW(art), 3);
        });
    });
    adw_action_row_add_suffix(ADW_ACTION_ROW(art), addImg);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g2), art);
    // Revert edits... : Title, Year, Artwork
    GtkWidget *g3 = adw_preferences_group_new();
    adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(g3), "Revert edits...");
    if (identified && !jstr(disc, "memberAlbumTitle").empty())
        adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(g3), esc("Reverting the title also removes the link to " + jstr(disc, "memberAlbumTitle") +
                                                                             ", and the year and artwork that came from it.")
                                                                             .c_str());
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g3));
    std::map<std::string, GtkWidget *> rv;
    for (const char *k : {"Title", "Year", "Artwork"}) {
        GtkWidget *r = adw_action_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(r), k);
        GtkWidget *ck = gtk_check_button_new();
        adw_action_row_add_prefix(ADW_ACTION_ROW(r), ck);
        adw_action_row_set_activatable_widget(ADW_ACTION_ROW(r), ck);
        gtk_widget_set_name(ck, (std::string("disc-revert-") + k).c_str());
        rv[k] = ck;
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g3), r);
    }
    const std::string kind = e->kind;
    const std::string loadedTitle = gtk_editable_get_text(GTK_EDITABLE(title)), loadedYear = gtk_editable_get_text(GTK_EDITABLE(year));
    const guint loadedArt = adw_combo_row_get_selected(ADW_COMBO_ROW(art));
    onClick(save, [d, kind, oid, n, title, year, art, upload, rv, loadedTitle, loadedYear, loadedArt] {
        J de{{"mediaNumber", n}};
        auto checked = [&](const char *k) { return gtk_check_button_get_active(GTK_CHECK_BUTTON(rv.at(k))); };
        const std::string t = gtk_editable_get_text(GTK_EDITABLE(title)), y = gtk_editable_get_text(GTK_EDITABLE(year));
        if (checked("Title"))
            de.set("title", J{{"pref", "meta"}}).set("link", "revert");
        else if (t != loadedTitle)
            de.set("title", J{{"pref", "edit"}, {"value", t}});
        if (checked("Year"))
            de.set("releaseDate", J{{"pref", "meta"}});
        else if (y != loadedYear)
            de.set("releaseDate", J{{"pref", "edit"}, {"value", y}});
        const guint a = adw_combo_row_get_selected(ADW_COMBO_ROW(art));
        static const char *prefs[] = {"base", "meta", "file", "edit"};
        if (checked("Artwork"))
            de.set("artwork", J{{"pref", "base"}});
        else if (!upload->empty())
            de.set("artwork", J{{"pref", "edit"}, {"upload", J{{"path", *upload}}}});
        else if (a != loadedArt && a < 4)
            de.set("artwork", J{{"pref", prefs[a]}});
        S().call("editSave", J{{"kind", kind}, {"oid", oid}, {"fields", J()}, {"discs", Jv::array({Jv(de)})}});
        adw_dialog_close(d);
    });
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), page);
    adw_dialog_set_child(d, tv);
    app().present(d);
}

void discList(Editor *e)
{
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, "Discs");
    adw_dialog_set_content_width(d, 560);
    adw_dialog_set_content_height(d, 620);
    GtkWidget *tv = adw_toolbar_view_new();
    GtkWidget *hdr = adw_header_bar_new();
    adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(hdr), FALSE);
    GtkWidget *done = gtk_button_new_with_label("Done");
    gtk_widget_add_css_class(done, "suggested-action");
    onClick(done, [d] { adw_dialog_close(d); });
    adw_header_bar_pack_end(ADW_HEADER_BAR(hdr), done);
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hdr);
    GtkWidget *page = adw_preferences_page_new();
    GtkWidget *g = adw_preferences_group_new();
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g));
    GtkWidget *filter = gtk_search_entry_new();
    gtk_search_entry_set_placeholder_text(GTK_SEARCH_ENTRY(filter), "Filter");
    gtk_widget_set_name(filter, "discs-filter");
    groupSuffix(g, filter);
    auto render = [e, g, filter] {
        JsonObject *info = S().propObj("editInfo");
        JsonObject *h = jobj(info, "header");
        adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(g), esc(jstr(h, "title") + " · " + jstr(h, "performedBy")).c_str());
        adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(g), esc(jstr(info, "discStatus")).c_str());
        auto *rows = static_cast<std::vector<GtkWidget *> *>(g_object_get_data(G_OBJECT(g), "rows"));
        if (!rows) {
            rows = new std::vector<GtkWidget *>;
            g_object_set_data_full(G_OBJECT(g), "rows", rows, +[](gpointer p) { delete static_cast<std::vector<GtkWidget *> *>(p); });
        }
        for (GtkWidget *r : *rows)
            adw_preferences_group_remove(ADW_PREFERENCES_GROUP(g), r);
        rows->clear();
        JsonArray *discs = jarr(info, "discs");
        const std::string q = lower(gtk_editable_get_text(GTK_EDITABLE(filter)));
        bool perDisc = false;
        for (guint i = 0; i < jlen(discs); ++i)
            perDisc = perDisc || jbool(jat(discs, i), "identified") || !jstr(jat(discs, i), "title").empty();
        if (!perDisc && jlen(discs)) {
            GtkWidget *r = adw_action_row_new();
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(r), "Roon has no per-disc details for this set yet. Open a disc to add a title, year or artwork, or to identify it.");
            adw_action_row_set_title_lines(ADW_ACTION_ROW(r), 0);
            adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), r);
            rows->push_back(r);
        }
        int shown = 0;
        for (guint i = 0; i < jlen(discs); ++i) {
            JsonObject *dc = jat(discs, i);
            const int n = int(jint(dc, "mediaNumber", int(i) + 1));
            const std::string t = jstr(dc, "displayTitle").empty() ? "Disc " + std::to_string(n) : jstr(dc, "displayTitle");
            if (!q.empty() && lower(t).find(q) == std::string::npos)
                continue;
            ++shown;
            std::string sub = std::to_string(jint(dc, "trackCount", 0)) + " tracks · " +
                              (jstr(dc, "releaseDate").empty() ? fmtTime(jnum(dc, "lengthSeconds")) : jstr(dc, "releaseDate").substr(0, 4)) + " · " +
                              (jbool(dc, "identified") ? (jstr(dc, "memberAlbumTitle").empty() ? "An album in Roon" : jstr(dc, "memberAlbumTitle")) : "Not identified");
            GtkWidget *r = adw_action_row_new();
            adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(r), FALSE);
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(r), (std::to_string(n) + "  " + t).c_str());
            adw_action_row_set_subtitle(ADW_ACTION_ROW(r), sub.c_str());
            adw_action_row_add_prefix(ADW_ACTION_ROW(r), cover(jstr(jobj(dc, "image"), "key").empty() ? jstr(dc, "image") : jstr(jobj(dc, "image"), "key"), 40));
            GtkWidget *edit = iconButton("document-edit-symbolic", "Edit", {"flat", "circular"});
            gtk_widget_set_valign(edit, GTK_ALIGN_CENTER);
            gtk_widget_set_name(edit, "discs-edit");
            auto keep = std::make_shared<J>(dc);
            const int count = int(jlen(discs));
            onClick(edit, [e, keep, count] { discEditor(e, keep->obj(), count); });
            adw_action_row_add_suffix(ADW_ACTION_ROW(r), edit);
            adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), r);
            rows->push_back(r);
        }
        if (!shown && !q.empty()) {
            GtkWidget *r = adw_action_row_new();
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(r), ("No discs match \"" + std::string(gtk_editable_get_text(GTK_EDITABLE(filter))) + "\"").c_str());
            adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), r);
            rows->push_back(r);
        }
    };
    on(filter, "search-changed", render);
    S().watch(g, "editInfo", render);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), page);
    adw_dialog_set_child(d, tv);
    app().present(d);
}

// ============================================================================================
// the tabs
// ============================================================================================
GtkWidget *group(GtkWidget *page, const char *title, const char *description = nullptr)
{
    GtkWidget *g = adw_preferences_group_new();
    if (title)
        adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(g), title);
    if (description)
        adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(g), description);
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g));
    return g;
}

GtkWidget *optionRow(GtkWidget *grp, const std::string &title, const std::string &text, const char *name, const char *button, std::function<void()> fn,
                     bool destructive = false)
{
    GtkWidget *r = adw_action_row_new();
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(r), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(r), title.c_str());
    if (!text.empty())
        adw_action_row_set_subtitle(ADW_ACTION_ROW(r), text.c_str());
    adw_action_row_set_subtitle_lines(ADW_ACTION_ROW(r), 0);
    GtkWidget *b = gtk_button_new_with_label(button);
    gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
    gtk_widget_set_name(b, name);
    if (destructive)
        gtk_widget_add_css_class(b, "destructive-action");
    onClick(b, std::move(fn));
    adw_action_row_add_suffix(ADW_ACTION_ROW(r), b);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(grp), r);
    return r;
}

void editTracksHelp()
{
    AdwDialog *d = adw_alert_dialog_new("Edit tracks", "To Edit tracks in Roon, select them with a right-click (or a long tap on touch) then choose Edit");
    adw_alert_dialog_add_response(ADW_ALERT_DIALOG(d), "ok", "OK");
    app().present(d);
}

void buildOptions(Editor *e, JsonObject *info)
{
    GtkWidget *page = e->optionsPage;
    const bool alb = e->kind == "album", trk = e->kind == "track";
    const std::string oid = e->oid, kind = e->kind;
    if (alb) {
        JsonObject *opts = jobj(info, "albumOptions");
        if (jbool(opts, "identify", true)) {
            GtkWidget *g = group(page, "Identify album");
            optionRow(g, "Identify album", "Search Roon's database to find a better match for This album.", "edit-identify", "Identify album", [e, oid] {
                adw_dialog_close(e->dialog);
                openIdentify(oid);
            });
        }
        if (jbool(opts, "missingTracks", true)) {
            GtkWidget *g = group(page, "Missing or extra tracks");
            optionRow(g, "Missing or extra tracks",
                      "It's possible that some tracks were separated from This album during identification. Don't worry, you can easily find those tracks and "
                      "group them all together.",
                      "edit-missing-tracks", "Group tracks", [e, oid] {
                          adw_dialog_close(e->dialog);
                          openAlbumizer({oid}, {});
                      });
        }
    }
    if (trk) {
        GtkWidget *g = group(page, "Group track");
        optionRow(g, "Group track", "Opens the track grouping editor, where you can confirm the track list and create a new album.", "edit-group-tracks", "Group track",
                  [e, oid] {
                      adw_dialog_close(e->dialog);
                      openAlbumizer({}, {oid});
                  });
    }
    if (alb || trk) {
        // Visibility in Roon
        const bool hidden = jbool(jobj(info, "hidden"), "value");
        GtkWidget *g = group(page, "Visibility in Roon");
        if (alb)
            optionRow(g, hidden ? "Unhide album" : "Hide album",
                      hidden ? "Unhides albums you’ve previously hidden in Roon. To see all hidden albums, visit Settings."
                             : "Sets these albums as hidden. By default, hidden albums are not shown in Roon, although this can be changed from Settings.",
                      "edit-hide", hidden ? "Unhide album" : "Hide album", [e, oid, hidden] {
                          S().call("libHide", J{{"kind", "album"}, {"oids", Jv::strings({oid})}, {"hide", !hidden}});
                          adw_dialog_close(e->dialog);
                      });
        else
            optionRow(g, hidden ? "Unhide track" : "Hide track",
                      hidden ? "Unhides tracks you’ve previously hidden in Roon. To see all hidden tracks, visit Settings."
                             : "Sets these tracks as hidden. Hidden tracks are not shown in Roon by default, although this can be changed from Settings.",
                      "edit-hide", hidden ? "Unhide track" : "Hide track", [e, oid, hidden] {
                          S().call("libHide", J{{"kind", "track"}, {"oids", Jv::strings({oid})}, {"hide", !hidden}});
                          adw_dialog_close(e->dialog);
                      });
        // Your file (local files only)
        if (JsonObject *t = jobj(info, "title"); t && jbool(t, "hasFile")) {
            GtkWidget *fg = group(page, "Your file");
            struct Op {
                const char *name, *call, *album, *track, *albumText, *trackText;
            };
            static const Op ops[] = {
                {"edit-rescan", "libReScan", "Rescan album", "Rescan track",
                 "Rescans the selected albums for changes to file tags and embedded artwork. This will also scan for cover art saved in the same folder as the album.",
                 "Checks for updated information in your file tags. This will also scan for updated cover art embedded in your files or saved in the same folder."},
                {"edit-reidentify", "libReIdentify", "Re-identify album", "Re-identify track",
                 "Tries to match This album to Roon’s database, just like a new import. This will not affect any edits you’ve made previously.",
                 "Tries to match these tracks to Roon’s database, just like a new import. This will not affect any edits you’ve made previously."},
                {"edit-reanalyze", "libReAnalyze", "Re-analyze album", "Re-analyze track",
                 "Re-analyzes the selected tracks for corruption and queues them for another round of audio analysis.",
                 "Re-analyzes these files for corruption and queues them for a fresh round of audio analysis."},
            };
            for (const Op &op : ops) {
                const std::string method = op.call;
                optionRow(fg, alb ? op.album : op.track, alb ? op.albumText : op.trackText, op.name, alb ? op.album : op.track, [e, method, kind, oid] {
                    S().call(method, J{{"kind", kind}, {"oids", Jv::strings({oid})}});
                    adw_dialog_close(e->dialog);
                });
            }
            optionRow(fg, alb ? "Delete album" : "Delete track",
                      "Permanently deletes files from your hard drive. Tracks from streaming services will be removed from your favorites on the streaming service, and "
                      "will no longer appear in your Roon library.",
                      "edit-delete", alb ? "Delete album" : "Delete track", [e, kind, oid] {
                          adw_dialog_close(e->dialog);
                          S().call("previewDelete", J{{"kind", kind}, {"oid", oid}});
                      }, true);
        }
    }
    if (alb) {
        GtkWidget *g = group(page, nullptr);
        GtkWidget *help = adw_button_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(help), "Edit tracks");
        adw_button_row_set_start_icon_name(ADW_BUTTON_ROW(help), "help-about-symbolic");
        gtk_widget_set_name(help, "edit-tracks-help");
        on(help, "activated", [] { editTracksHelp(); });
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), help);
    }
    JsonArray *revert = jarr(info, "revert");
    if (jlen(revert)) {
        GtkWidget *g = group(page, nullptr);
        GtkWidget *rb = adw_button_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(rb), "Revert edits...");
        gtk_widget_add_css_class(rb, "destructive-action");
        gtk_widget_set_name(rb, "edit-revert");
        auto rows = std::make_shared<J>(J{{"rows", Jv(json_node_copy(jmember(info, "revert")))}});
        on(rb, "activated", [e, rows, kind, oid] {
            revertEditsDialog(jarr(rows->obj(), "rows"), [e, kind, oid](const std::vector<std::string> &keys) {
                S().call("editRevert", J{{"kind", kind}, {"oid", oid}, {"fields", Jv::strings(keys)}});
                (void)e;
            });
        });
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), rb);
    }
}

// Metadata preference: each layered field's source in one place ("Prefer Roon" / "Prefer file", artwork "Prefer best").
void buildPreferences(Editor *e)
{
    GtkWidget *page = e->prefsPage;
    group(page, nullptr, "Roon uses data from its own metadata databases and your files to present you with the data you see. If you prefer some fields to come "
                         "from files vs Roon, you can set that up here.");
    GtkWidget *g = group(page, nullptr);
    int n = 0;
    for (const std::string &k : e->order) {
        auto it = e->fields.find(k);
        if (it == e->fields.end())
            continue;
        FieldState *f = it->second.get();
        if (f->kind == "strings" || f->kind == "performers" || f->kind == "credits" || f->kind == "grouping" || !(f->hasFile && f->hasMeta))
            continue;
        ++n;
        GtkWidget *row = adw_combo_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), (e->kind == "track" ? f->label : f->label).c_str());
        std::vector<std::string> prefs = {"meta", "file"};
        GtkStringList *sl = gtk_string_list_new(nullptr);
        gtk_string_list_append(sl, "Prefer Roon");
        gtk_string_list_append(sl, "Prefer file");
        if (f->canBase) {
            gtk_string_list_append(sl, "Prefer best");
            prefs.push_back("base");
        }
        adw_combo_row_set_model(ADW_COMBO_ROW(row), G_LIST_MODEL(sl));
        g_object_unref(sl);
        guint sel = GTK_INVALID_LIST_POSITION;
        for (guint i = 0; i < prefs.size(); ++i)
            if (prefs[i] == f->pref)
                sel = i;
        adw_combo_row_set_selected(ADW_COMBO_ROW(row), sel);
        gtk_widget_set_name(row, ("edit-pref-" + f->key).c_str());
        on(row, "notify::selected", [e, f, row, prefs] {
            const guint i = adw_combo_row_get_selected(ADW_COMBO_ROW(row));
            if (i < prefs.size() && prefs[i] != f->pref) {
                f->pref = prefs[i];
                if (f->refreshWidget)
                    f->refreshWidget();
                refresh(e);
            }
        });
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
    }
    if (!n)
        adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(g), "None of these fields have data from both Roon and your files.");
}

void buildEdit(Editor *e, JsonObject *info)
{
    GtkWidget *page = e->editPage;
    GtkWidget *g = group(page, nullptr);
    for (const std::string &k : e->order) {
        if (k == "hidden" || k == "rating")
            continue;   // Options and the page's own stars
        JsonObject *u = jobj(info, k.c_str());
        auto it = e->fields.find(k);
        if (!u || it == e->fields.end())
            continue;
        FieldState *f = it->second.get();
        const std::string kind = f->kind;
        if (kind == "strings" || kind == "performers") {
            GtkWidget *lg = listGroup(e, f, u);
            adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(lg));
            g = group(page, nullptr);
            continue;
        }
        GtkWidget *row = nullptr;
        if (kind == "string" || kind == "int")
            row = textRow(e, f, u);
        else if (kind == "date")
            row = dateRow(e, f, u, false);
        else if (kind == "datetime")
            row = dateRow(e, f, u, true);
        else if (kind == "enum") {
            std::vector<std::pair<std::string, JsonNode *>> ch;
            JsonArray *cs = jarr(u, "choices");
            for (guint i = 0; i < jlen(cs); ++i)
                ch.push_back({jstrAt(cs, i), strNode(jstrAt(cs, i))});
            row = choiceRow(e, f, u, ch);
        } else if (kind == "bool")
            row = choiceRow(e, f, u, {{boolWords(f).first, boolNode(true)}, {boolWords(f).second, boolNode(false)}});
        else if (kind == "image")
            row = imageRow(e, f, u);
        else if (kind == "grouping")
            row = groupingRow(e, f, u);
        else if (kind == "credits")
            row = creditsRow(e, f);
        if (row)
            adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
        if (k == "importDate") {
            // Set from file creation date / Set from file modification date
            for (const auto &[text, what] : {std::pair<const char *, const char *>{"Set from file creation date", "creation"}, {"Set from file modification date", "modification"}}) {
                GtkWidget *b = adw_button_row_new();
                adw_preferences_row_set_title(ADW_PREFERENCES_ROW(b), text);
                gtk_widget_set_name(b, (std::string("edit-importdate-") + what).c_str());
                const std::string w = what;
                on(b, "activated", [e, w] {
                    e->importDateFrom = w;
                    refresh(e);
                });
                adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), b);
            }
        }
    }
    // Disc metadata (box sets)
    if (jlen(jarr(info, "discs"))) {
        GtkWidget *dg = group(page, nullptr);
        GtkWidget *r = adw_action_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(r), "Disc metadata");
        adw_action_row_set_subtitle(ADW_ACTION_ROW(r), esc(jstr(info, "discStatus") + "\n" + jstr(info, "discText")).c_str());
        GtkWidget *b = gtk_button_new_with_label("Edit discs");
        gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
        gtk_widget_set_name(b, "edit-discs");
        onClick(b, [e] { discList(e); });
        adw_action_row_add_suffix(ADW_ACTION_ROW(r), b);
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(dg), r);
    }
}

void loadFields(Editor *e, JsonObject *info)
{
    e->fields.clear();
    e->order.clear();
    e->importDateFrom.clear();
    JsonArray *order = jarr(info, "order");
    for (guint i = 0; i < jlen(order); ++i) {
        const std::string k = jstrAt(order, i);
        JsonObject *u = jobj(info, k.c_str());
        if (!u)
            continue;
        e->order.push_back(k);
        auto f = std::make_unique<FieldState>();
        f->key = k;
        f->kind = jstr(u, "kind");
        f->label = jstr(u, "label");
        f->pref = f->prefLoaded = jstr(u, "preference").empty() ? "meta" : jstr(u, "preference");
        f->hasFile = jbool(u, "hasFile");
        f->hasMeta = jbool(u, "hasMeta");
        f->hasEdit = jbool(u, "hasEdit");
        f->canBase = jbool(u, "canBase");
        f->required = jbool(u, "required");
        if (f->kind == "strings" || f->kind == "performers") {
            JsonArray *v = jarr(u, "values");
            for (guint j = 0; j < jlen(v); ++j) {
                JsonNode *n = json_array_get_element(v, j);
                f->values.push_back(JSON_NODE_HOLDS_OBJECT(n) ? J(json_node_get_object(n)) : J{{"name", jstr(n)}});
            }
            f->valuesLoaded = f->values;
        } else if (f->kind == "credits") {
            f->credits = std::make_shared<CreditsState>();
            JsonArray *b = jarr(u, "base");
            for (guint j = 0; j < jlen(b); ++j) {
                f->credits->base.push_back(J(jat(b, j)));
                f->credits->removed.push_back(false);
            }
        }
        e->fields[k] = std::move(f);
    }
}

// What the editor sends: only what changed.
J saveFields(Editor *e)
{
    J fields;
    for (const auto &[k, fp] : e->fields) {
        FieldState *f = fp.get();
        if (!fieldChanged(f))
            continue;
        if (f->kind == "strings" || f->kind == "performers") {
            std::vector<Jv> vals;
            for (const J &v : f->values) {
                JsonObject *o = v.obj();
                if (f->kind == "strings")
                    vals.push_back(Jv(jstr(o, "name")));
                else
                    vals.push_back(jstr(o, "id").empty() ? Jv(J{{"name", jstr(o, "name")}}) : Jv(J{{"id", jstr(o, "id")}}));
            }
            J out{{"values", Jv::array(vals)}};
            if (f->key == "labels")
                out.set("pref", f->pref);
            fields.set(k.c_str(), out);
        } else if (f->kind == "credits") {
            std::vector<Jv> vals;
            for (size_t i = 0; i < f->credits->base.size(); ++i) {
                if (f->credits->removed[i])
                    continue;
                JsonObject *c = f->credits->base[i].obj();
                vals.push_back(Jv(J{{"performer", J{{"id", jstr(jobj(c, "performer"), "id")}}}, {"role", jstr(c, "role")}}));
            }
            for (const J &a : f->credits->added)
                vals.push_back(Jv(a));
            fields.set("credits", J{{"values", Jv::array(vals)}});
        } else if (f->kind == "image" && !f->upload.empty()) {
            fields.set(k.c_str(), J{{"pref", "edit"}, {"upload", J{{"path", f->upload}}}});
        } else if (f->kind == "grouping") {
            fields.set(k.c_str(), J{{"pref", f->pref}});
        } else if (f->pref == "edit" && f->editValue) {
            fields.set(k.c_str(), J{{"pref", "edit"}, {"value", Jv(json_node_copy(f->editValue))}});
        } else {
            fields.set(k.c_str(), J{{"pref", f->pref}});
        }
    }
    return fields;
}

void build(Editor *e, JsonObject *info)
{
    loadFields(e, info);
    // header: cover, title, artists
    clearChildren(e->header);
    JsonObject *h = jobj(info, "header");
    std::string coverKey = jstr(jobj(jobj(info, "mainImage"), "value"), "key");
    gtk_box_append(GTK_BOX(e->header), cover(coverKey, 56, e->kind == "artist" || e->kind == "composer" ? CoverShape::Round : CoverShape::Square));
    GtkWidget *col = vbox(sp::xs);
    gtk_widget_set_valign(col, GTK_ALIGN_CENTER);
    GtkWidget *t = label(jstr(h, "title"), {"heading"});
    gtk_label_set_ellipsize(GTK_LABEL(t), PANGO_ELLIPSIZE_END);
    gtk_box_append(GTK_BOX(col), t);
    if (!jstr(h, "performedBy").empty())
        gtk_box_append(GTK_BOX(col), label(jstr(h, "performedBy"), {"dim-label"}));
    gtk_box_append(GTK_BOX(e->header), col);
    for (GtkWidget *p : {e->optionsPage, e->prefsPage, e->editPage}) {
        // empty the pages (their groups)
        std::vector<GtkWidget *> groups;
        std::function<void(GtkWidget *)> find = [&](GtkWidget *w) {
            if (ADW_IS_PREFERENCES_GROUP(w)) {
                groups.push_back(w);
                return;
            }
            for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c))
                find(c);
        };
        find(p);
        for (GtkWidget *gp : groups)
            adw_preferences_page_remove(ADW_PREFERENCES_PAGE(p), ADW_PREFERENCES_GROUP(gp));
    }
    buildEdit(e, info);
    buildPreferences(e);
    buildOptions(e, info);
    refresh(e);
}

void render(Editor *e)
{
    JsonObject *info = S().propObj("editInfo");
    const std::string infoKind = jstr(info, "kind");
    if (!info || jstr(info, "oid") != e->oid || (infoKind != e->kind && !(e->kind == "composer" && infoKind == "artist"))) {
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
    // Rebuild only when the editor's data is new (a reload after Save or Revert), never under the user's typing.
    const std::string sig = jsonText(S().prop("editInfo"));
    if (sig == e->builtFor)
        return;
    e->builtFor = sig;
    build(e, info);
    adw_view_stack_set_visible_child_name(ADW_VIEW_STACK(e->stack), "form");
}

// Roon's leave guard: unsaved changes ask before they are dropped.
void confirmLeave(Editor *e, std::function<void()> leave, std::function<void()> stay)
{
    if (!anyChange(e)) {
        leave();
        return;
    }
    AdwDialog *d = adw_alert_dialog_new("Confirm", "Are you sure you want to leave without saving your changes?");
    adw_alert_dialog_add_responses(ADW_ALERT_DIALOG(d), "no", "No", "yes", "Yes", nullptr);
    adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(d), "yes", ADW_RESPONSE_DESTRUCTIVE);
    adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(d), "no");
    struct C {
        std::function<void()> leave, stay;
    };
    g_signal_connect_data(d, "response", cb(+[](AdwAlertDialog *, const char *resp, gpointer ud) {
        auto *c = static_cast<C *>(ud);
        if (g_strcmp0(resp, "yes") == 0)
            c->leave();
        else if (c->stay)
            c->stay();
    }), new C{std::move(leave), std::move(stay)}, +[](gpointer p, GClosure *) { delete static_cast<C *>(p); }, GConnectFlags(0));
    adw_dialog_present(d, GTK_WIDGET(e->dialog));
}

GtkWidget *scrollPage(GtkWidget *prefsPage) { return prefsPage; }

} // namespace

void openMetadataEditor(const std::string &kindIn, const std::string &oidIn)
{
    const std::string what = kindIn == "track" || kindIn == "artist" || kindIn == "composer" || kindIn == "work" ? kindIn : "album";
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
    const char *title = what == "album" ? "Album editor" : what == "track" ? "Track editor" : what == "work" ? "Composition editor" : "Artist editor";
    adw_dialog_set_title(e->dialog, title);
    adw_dialog_set_content_width(e->dialog, 620);
    adw_dialog_set_content_height(e->dialog, 760);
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

    // Roon's three tabs: Options, Metadata preference, Edit (the artist and composition editors have Edit and Options)
    e->tabs = adw_view_stack_new();
    e->optionsPage = adw_preferences_page_new();
    e->prefsPage = adw_preferences_page_new();
    e->editPage = adw_preferences_page_new();
    gtk_widget_set_name(e->editPage, "edit-page");
    const bool lib = what == "album" || what == "track";
    adw_view_stack_add_titled_with_icon(ADW_VIEW_STACK(e->tabs), e->editPage, "edit",
                                        what == "album" ? "Edit album" : what == "track" ? "Edit track" : what == "work" ? "Edit composition" : "Edit artist",
                                        "document-edit-symbolic");
    if (lib)
        adw_view_stack_add_titled_with_icon(ADW_VIEW_STACK(e->tabs), e->prefsPage, "prefs", "Metadata preference", "emblem-system-symbolic");
    adw_view_stack_add_titled_with_icon(ADW_VIEW_STACK(e->tabs), e->optionsPage, "options",
                                        what == "album" ? "Album options" : what == "track" ? "Track options" : "Options", "view-more-symbolic");
    // Roon opens the album, track and composition editors on their options tab ("Album options", ...).
    if (lib || what == "work") {
        adw_view_stack_set_visible_child_name(ADW_VIEW_STACK(e->tabs), "options");
        e->lastTab = "options";
    }
    e->switcher = adw_view_switcher_new();
    adw_view_switcher_set_policy(ADW_VIEW_SWITCHER(e->switcher), ADW_VIEW_SWITCHER_POLICY_WIDE);
    adw_view_switcher_set_stack(ADW_VIEW_SWITCHER(e->switcher), ADW_VIEW_STACK(e->tabs));
    gtk_widget_set_name(e->switcher, "edit-tabs");
    gtk_widget_set_halign(e->switcher, GTK_ALIGN_CENTER);
    e->header = hbox(sp::m);
    GtkWidget *top = vbox(sp::m);
    setMargins(top, sp::m, sp::l, 0, sp::l);
    gtk_box_append(GTK_BOX(top), e->header);
    gtk_box_append(GTK_BOX(top), e->switcher);
    GtkWidget *formBox = vbox(0);
    gtk_box_append(GTK_BOX(formBox), top);
    gtk_widget_set_vexpand(e->tabs, TRUE);
    gtk_box_append(GTK_BOX(formBox), e->tabs);
    // the leave guard when Edit is left with unsaved changes
    on(e->tabs, "notify::visible-child-name", [e] {
        const std::string now = adw_view_stack_get_visible_child_name(ADW_VIEW_STACK(e->tabs));
        if (e->guarding || e->lastTab != "edit" || now == "edit") {
            e->lastTab = now;
            return;
        }
        e->guarding = true;
        confirmLeave(e, [e, now] {
            e->builtFor.clear();
            render(e);   // the edits go: the fields are read again
            e->lastTab = now;
            e->guarding = false;
        }, [e] {
            adw_view_stack_set_visible_child_name(ADW_VIEW_STACK(e->tabs), "edit");
            e->lastTab = "edit";
            e->guarding = false;
        });
    });

    e->stack = adw_view_stack_new();
    adw_view_stack_add_named(ADW_VIEW_STACK(e->stack), spinnerPage(), "loading");
    adw_view_stack_add_named(ADW_VIEW_STACK(e->stack), statusPage("dialog-warning-symbolic", "Roon didn't send the editor.", "Close this and try again."), "failed");
    adw_view_stack_add_named(ADW_VIEW_STACK(e->stack), formBox, "form");
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), e->stack);
    adw_dialog_set_child(e->dialog, tv);
    adw_dialog_set_default_widget(e->dialog, nullptr);
    onClick(cancel, [e] { confirmLeave(e, [e] { adw_dialog_force_close(e->dialog); }, {}); });
    onClick(e->save, [e] {
        J args{{"kind", e->kind}, {"oid", e->oid}, {"fields", saveFields(e)}};
        if (!e->importDateFrom.empty())
            args.set("importDate", e->importDateFrom);
        S().call("editSave", args);
        adw_dialog_force_close(e->dialog);
    });
    S().watch(e->stack, "editInfo", [e] { render(e); });
    g_object_set_data_full(G_OBJECT(e->dialog), "editor", e, +[](gpointer p) { delete static_cast<Editor *>(p); });
    on(e->dialog, "closed", [] { S().call("editClear"); });
    (void)scrollPage;
    app().present(e->dialog);
}

} // namespace loom::gtk
