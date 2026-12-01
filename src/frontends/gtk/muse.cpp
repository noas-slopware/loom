// MUSE (zone DSP): Roon's structure, one dialog. The sidebar holds the preset line, the filters
// (before / items / after) with their switches and menus, "Add filter" and the signal path; the
// content shows the selected filter's editor. The prop `zoneDsp` is re-read on every change; an
// editor that is being dragged is left alone until the drag ends.
#include "muse.h"

#include "app.h"
#include "signalpath.h"
#include "widgets.h"

#include <adwaita.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <set>

namespace loom::gtk {
namespace muse {

Store &S() { return app().store; }

namespace {

struct Ctx {
    AdwDialog *dlg = nullptr;
    GtkWidget *split = nullptr, *sideBox = nullptr, *editBox = nullptr, *sideScroll = nullptr, *editScroll = nullptr;
    GtkWidget *stack = nullptr, *applyBtn = nullptr, *autoSwitch = nullptr, *title = nullptr;
    GtkWidget *contentPage = nullptr;
    std::string selected, selectKind, lastSig;
    std::string hpLoadedFor;        // headphone EQ: the item whose database was asked for
    bool dirty = false;
};
Ctx *g = nullptr;
int g_drag = 0;
std::string g_hpQuery;

JsonObject *dsp() { return S().propObj("zoneDsp"); }
JsonObject *config() { return jobj(dsp(), "config"); }

GtkWidget *dialogParent() { return g && g->dlg ? GTK_WIDGET(g->dlg) : GTK_WIDGET(app().win); }

// --- id: the widget a rebuild puts the focus back on -------------------------------------------
std::string focusId(GtkWidget *scope)
{
    GtkRoot *root = gtk_widget_get_root(scope);
    GtkWidget *f = root ? gtk_root_get_focus(root) : nullptr;
    for (; f && f != scope; f = gtk_widget_get_parent(f))
        if (const char *id = static_cast<const char *>(g_object_get_data(G_OBJECT(f), "fid")))
            return id;
    return {};
}

GtkWidget *findFid(GtkWidget *w, const std::string &id)
{
    if (!w)
        return nullptr;
    const char *v = static_cast<const char *>(g_object_get_data(G_OBJECT(w), "fid"));
    if (v && id == v)
        return w;
    for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c))
        if (GtkWidget *f = findFid(c, id))
            return f;
    return nullptr;
}

void tag(GtkWidget *w, const char *name)
{
    if (!name || !*name)
        return;
    gtk_widget_set_name(w, name);
    g_object_set_data_full(G_OBJECT(w), "fid", g_strdup(name), g_free);
}

} // namespace

JsonNode *copyOf(JsonObject *o, const char *key)
{
    JsonNode *n = jmember(o, key);
    return n ? json_node_copy(n) : nullptr;
}

void dspSet(const std::string &oid, const char *prop, const Jv &value)
{
    S().call("dspSet", J{{"oid", oid}, {"prop", prop}, {"value", value}});
}

bool dragging() { return g_drag > 0; }
void setDragging(bool on)
{
    g_drag = on ? g_drag + 1 : std::max(0, g_drag - 1);
    if (!on && g_drag == 0 && g && g->dirty)
        requestRefresh();
}

// ============================================================================================
// small widgets
// ============================================================================================
GtkWidget *group(const char *title, const char *description)
{
    GtkWidget *g2 = adw_preferences_group_new();
    if (title)
        adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(g2), title);
    if (description)
        adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(g2), description);
    return g2;
}

GtkWidget *spinRow(const char *name, const std::string &title, const std::string &subtitle, double lo, double hi, double step, int digits, double value,
                   std::function<void(double)> set)
{
    GtkAdjustment *adj = gtk_adjustment_new(std::clamp(value, lo, hi), lo, hi, step, step * 10, 0);
    GtkWidget *row = adw_spin_row_new(adj, step, guint(digits));
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), title.c_str());
    if (!subtitle.empty())
        adw_action_row_set_subtitle(ADW_ACTION_ROW(row), subtitle.c_str());
    tag(row, name);
    g_signal_connect_data(row, "notify::value", cb(+[](GObject *o, GParamSpec *, gpointer ud) {
        (*static_cast<std::function<void(double)> *>(ud))(adw_spin_row_get_value(ADW_SPIN_ROW(o)));
    }), new std::function<void(double)>(std::move(set)), +[](gpointer p, GClosure *) { delete static_cast<std::function<void(double)> *>(p); }, GConnectFlags(0));
    return row;
}

GtkWidget *switchRow(const char *name, const std::string &title, const std::string &subtitle, bool on, std::function<void(bool)> set)
{
    GtkWidget *row = adw_switch_row_new();
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), title.c_str());
    if (!subtitle.empty())
        adw_action_row_set_subtitle(ADW_ACTION_ROW(row), subtitle.c_str());
    adw_switch_row_set_active(ADW_SWITCH_ROW(row), on);
    tag(row, name);
    g_signal_connect_data(row, "notify::active", cb(+[](GObject *o, GParamSpec *, gpointer ud) {
        (*static_cast<std::function<void(bool)> *>(ud))(adw_switch_row_get_active(ADW_SWITCH_ROW(o)));
    }), new std::function<void(bool)>(std::move(set)), +[](gpointer p, GClosure *) { delete static_cast<std::function<void(bool)> *>(p); }, GConnectFlags(0));
    return row;
}

GtkWidget *comboRow(const char *name, const std::string &title, const std::string &subtitle, const std::vector<std::string> &labels, int selected,
                    std::function<void(int)> set)
{
    GtkWidget *row = adw_combo_row_new();
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), title.c_str());
    if (!subtitle.empty())
        adw_action_row_set_subtitle(ADW_ACTION_ROW(row), subtitle.c_str());
    GtkStringList *sl = gtk_string_list_new(nullptr);
    for (const std::string &l : labels)
        gtk_string_list_append(sl, l.c_str());
    adw_combo_row_set_model(ADW_COMBO_ROW(row), G_LIST_MODEL(sl));
    g_object_unref(sl);
    if (selected >= 0)
        adw_combo_row_set_selected(ADW_COMBO_ROW(row), guint(selected));
    else
        adw_combo_row_set_selected(ADW_COMBO_ROW(row), GTK_INVALID_LIST_POSITION);
    tag(row, name);
    g_signal_connect_data(row, "notify::selected", cb(+[](GObject *o, GParamSpec *, gpointer ud) {
        const guint i = adw_combo_row_get_selected(ADW_COMBO_ROW(o));
        if (i != GTK_INVALID_LIST_POSITION)
            (*static_cast<std::function<void(int)> *>(ud))(int(i));
    }), new std::function<void(int)>(std::move(set)), +[](gpointer p, GClosure *) { delete static_cast<std::function<void(int)> *>(p); }, GConnectFlags(0));
    return row;
}

void confirmDialog(const std::string &heading, const std::string &body, const std::string &okLabel, bool destructive, std::function<void()> fn)
{
    AdwDialog *d = adw_alert_dialog_new(heading.c_str(), body.empty() ? nullptr : body.c_str());
    adw_alert_dialog_add_responses(ADW_ALERT_DIALOG(d), "cancel", "Cancel", "ok", okLabel.c_str(), nullptr);
    adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(d), "ok", destructive ? ADW_RESPONSE_DESTRUCTIVE : ADW_RESPONSE_SUGGESTED);
    adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(d), "cancel");
    g_signal_connect_data(d, "response", cb(+[](AdwAlertDialog *, const char *resp, gpointer ud) {
        if (g_strcmp0(resp, "ok") == 0)
            (*static_cast<std::function<void()> *>(ud))();
    }), new std::function<void()>(std::move(fn)), +[](gpointer p, GClosure *) { delete static_cast<std::function<void()> *>(p); }, GConnectFlags(0));
    adw_dialog_present(d, dialogParent());
}

namespace {
struct NameCtx {
    std::function<void(const std::string &)> fn;
    std::function<void()> extra;
    GtkWidget *entry;
};
} // namespace

void nameDialog(const std::string &heading, const std::string &field, const std::string &initial, const std::string &okLabel, const std::string &blankHint,
                std::function<void(const std::string &)> fn, const std::string &extraLabel, std::function<void()> onExtra)
{
    AdwDialog *d = adw_alert_dialog_new(heading.c_str(), nullptr);
    GtkWidget *box = vbox(6);
    GtkWidget *entry = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(entry), field.c_str());
    gtk_editable_set_text(GTK_EDITABLE(entry), initial.c_str());
    gtk_widget_set_name(entry, "muse-name-entry");
    GtkWidget *hint = label(blankHint, {"caption", "error"});
    GtkWidget *lb = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(lb), GTK_SELECTION_NONE);
    gtk_widget_add_css_class(lb, "boxed-list");
    gtk_list_box_append(GTK_LIST_BOX(lb), entry);
    gtk_box_append(GTK_BOX(box), lb);
    gtk_box_append(GTK_BOX(box), hint);
    adw_alert_dialog_set_extra_child(ADW_ALERT_DIALOG(d), box);
    adw_alert_dialog_add_response(ADW_ALERT_DIALOG(d), "cancel", "Cancel");
    if (!extraLabel.empty()) {
        adw_alert_dialog_add_response(ADW_ALERT_DIALOG(d), "extra", extraLabel.c_str());
        adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(d), "extra", ADW_RESPONSE_DESTRUCTIVE);
    }
    adw_alert_dialog_add_response(ADW_ALERT_DIALOG(d), "ok", okLabel.c_str());
    adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(d), "ok", ADW_RESPONSE_SUGGESTED);
    adw_alert_dialog_set_default_response(ADW_ALERT_DIALOG(d), "ok");
    adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(d), "cancel");
    auto refresh = [d, entry, hint] {
        const std::string t = gtk_editable_get_text(GTK_EDITABLE(entry));
        const bool blank = t.find_first_not_of(" \t") == std::string::npos;
        adw_alert_dialog_set_response_enabled(ADW_ALERT_DIALOG(d), "ok", !blank);
        gtk_widget_set_visible(hint, blank);
    };
    refresh();
    on(entry, "changed", refresh);
    auto *ctx = new NameCtx{std::move(fn), std::move(onExtra), entry};
    g_signal_connect_data(d, "response", cb(+[](AdwAlertDialog *, const char *resp, gpointer ud) {
        auto *c = static_cast<NameCtx *>(ud);
        if (g_strcmp0(resp, "ok") == 0) {
            std::string t = gtk_editable_get_text(GTK_EDITABLE(c->entry));
            const size_t a = t.find_first_not_of(" \t"), b = t.find_last_not_of(" \t");
            if (a != std::string::npos)
                c->fn(t.substr(a, b - a + 1));
        } else if (g_strcmp0(resp, "extra") == 0 && c->extra) {
            c->extra();
        }
    }), ctx, +[](gpointer p, GClosure *) { delete static_cast<NameCtx *>(p); }, GConnectFlags(0));
    adw_dialog_present(d, dialogParent());
    gtk_widget_grab_focus(entry);
}

namespace {

// ============================================================================================
// presets
// ============================================================================================
void loadPresetConfirm(const std::string &oid)
{
    confirmDialog("Load preset?", "This will replace the configuration for MUSE with the selected preset. It cannot be undone.", "Load", false,
                  [oid] { S().call("loadDspPreset", J{{"oid", oid}}); });
}

void renamePreset(const std::string &oid, const std::string &current)
{
    nameDialog("Rename preset", "New preset name", current, "Rename", "Enter a name for your preset.",
               [oid](const std::string &n) { S().call("dspRenamePreset", J{{"oid", oid}, {"name", n}}); });
}

void deletePreset(const std::string &oid)
{
    confirmDialog("Delete preset?", "Are you sure you want to delete this preset? This can't be undone.", "Delete", true,
                  [oid] { S().call("dspDeletePreset", J{{"oid", oid}}); });
}

void savePresetAs()
{
    nameDialog("Save preset", "Preset name", "", "Save", "Enter a name for your preset.", [](const std::string &n) { S().call("dspSavePreset", J{{"name", n}}); });
}

void managePresets()
{
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, "Manage presets");
    adw_dialog_set_content_width(d, 460);
    adw_dialog_set_content_height(d, 480);
    GtkWidget *tv = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    GtkWidget *box = vbox(12);
    setMargins(box, 12);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), box);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), sw);
    adw_dialog_set_child(d, tv);
    S().watch(box, "zoneDsp", [box] {
        clearChildren(box);
        JsonArray *presets = jarr(config(), "presets");
        if (!jlen(presets)) {
            gtk_box_append(GTK_BOX(box), statusPage("view-list-symbolic", "You don't have any presets."));
            return;
        }
        GtkWidget *list = gtk_list_box_new();
        gtk_list_box_set_selection_mode(GTK_LIST_BOX(list), GTK_SELECTION_NONE);
        gtk_widget_add_css_class(list, "boxed-list");
        for (guint i = 0; i < jlen(presets); ++i) {
            JsonObject *p = jat(presets, i);
            const std::string oid = jstr(p, "oid"), name = jstr(p, "name");
            GtkWidget *row = adw_action_row_new();
            adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), name.c_str());
            GtkWidget *rn = gtk_button_new_with_label("Rename");
            gtk_widget_set_valign(rn, GTK_ALIGN_CENTER);
            gtk_widget_set_name(rn, "muse-preset-rename");
            onClick(rn, [oid, name] { renamePreset(oid, name); });
            GtkWidget *del = iconButton("user-trash-symbolic", "Delete preset", {"flat", "circular"});
            gtk_widget_set_valign(del, GTK_ALIGN_CENTER);
            gtk_widget_set_name(del, "muse-preset-delete");
            onClick(del, [oid] { deletePreset(oid); });
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), rn);
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), del);
            gtk_list_box_append(GTK_LIST_BOX(list), row);
        }
        gtk_box_append(GTK_BOX(box), list);
    });
    adw_dialog_present(d, dialogParent());
}

// The preset menu: what Roon's engine menu holds besides Save, Revert and Apply (those are rows
// of their own).
GtkWidget *presetPopover(JsonObject *cfg)
{
    GtkWidget *pop = gtk_popover_new();
    GtkWidget *box = vbox(2);
    setMargins(box, 6);
    gtk_widget_set_size_request(box, 260, -1);
    const std::string active = jstr(jobj(cfg, "activePreset"), "oid");
    JsonArray *presets = jarr(cfg, "presets");
    if (jlen(presets))
        gtk_box_append(GTK_BOX(box), label("Presets", {"heading", "dim-label"}));
    for (guint i = 0; i < jlen(presets); ++i) {
        JsonObject *p = jat(presets, i);
        const std::string oid = jstr(p, "oid");
        GtkWidget *b = gtk_button_new();
        addClasses(b, {"flat", "menu-entry"});
        gtk_widget_set_name(b, "muse-preset-load");
        GtkWidget *row = hbox(8);
        GtkWidget *l = label(jstr(p, "name"));
        gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
        gtk_label_set_max_width_chars(GTK_LABEL(l), 1);
        gtk_widget_set_hexpand(l, TRUE);
        gtk_box_append(GTK_BOX(row), l);
        if (oid == active) {
            GtkWidget *ck = gtk_image_new_from_icon_name("object-select-symbolic");
            gtk_widget_add_css_class(ck, "accent");
            gtk_box_append(GTK_BOX(row), ck);
        }
        gtk_button_set_child(GTK_BUTTON(b), row);
        onClick(b, [pop, oid] {
            gtk_popover_popdown(GTK_POPOVER(pop));
            loadPresetConfirm(oid);
        });
        gtk_box_append(GTK_BOX(box), b);
    }
    if (jlen(presets))
        gtk_box_append(GTK_BOX(box), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
    auto entry = [&](const char *text, const char *name, std::function<void()> fn) {
        GtkWidget *b = gtk_button_new_with_label(text);
        addClasses(b, {"flat", "menu-entry"});
        gtk_widget_set_name(b, name);
        gtk_button_set_child(GTK_BUTTON(b), label(text));
        onClick(b, [pop, fn] {
            gtk_popover_popdown(GTK_POPOVER(pop));
            fn();
        });
        gtk_box_append(GTK_BOX(box), b);
    };
    entry("Save preset as…", "muse-save-as", savePresetAs);
    entry("Manage presets…", "muse-manage", managePresets);
    gtk_popover_set_child(GTK_POPOVER(pop), box);
    return pop;
}

// ============================================================================================
// generic controls
// ============================================================================================
std::string unitSuffix(JsonObject *c)
{
    const std::string unit = jstr(c, "unit");
    return unit;
}

int digitsFor(double step)
{
    if (step >= 1)
        return 0;
    if (step >= 0.1)
        return 1;
    return 2;
}

// switch / number / choice, as Roon's per-kind pages build them from the control list.
GtkWidget *controlRow(JsonObject *c)
{
    const std::string type = jstr(c, "type"), oid = jstr(c, "oid"), prop = jstr(c, "prop"), lbl = jstr(c, "label"), help = jstr(c, "help");
    const std::string name = "muse-ctl-" + prop;
    if (type == "switch") {
        return switchRow(name.c_str(), lbl, help, jbool(c, "value"), [oid, prop](bool on) { dspSet(oid, prop.c_str(), Jv(on)); });
    }
    if (type == "number") {
        const double step = jnum(c, "step", 1);
        std::string title = lbl;
        const std::string unit = unitSuffix(c);
        if (!unit.empty() && title.find(unit) == std::string::npos)
            title += " (" + unit + ")";
        return spinRow(name.c_str(), title, help, jnum(c, "min", 0), jnum(c, "max", 100), step, digitsFor(step), jnum(c, "value"),
                       [oid, prop](double v) { dspSet(oid, prop.c_str(), Jv(v)); });
    }
    if (type == "choice") {
        JsonArray *opts = jarr(c, "options");
        std::vector<std::string> labels;
        std::vector<std::string> values;
        int sel = -1;
        const std::string cur = jstr(c, "value");
        for (guint i = 0; i < jlen(opts); ++i) {
            labels.push_back(jstr(jat(opts, i), "label"));
            values.push_back(jstr(jat(opts, i), "value"));
            if (values.back() == cur)
                sel = int(i);
        }
        // Options keep their own JSON type (string or number): send the node back as it was.
        std::vector<std::shared_ptr<JsonNode>> nodes;
        for (guint i = 0; i < jlen(opts); ++i)
            nodes.emplace_back(json_node_copy(jmember(jat(opts, i), "value") ? jmember(jat(opts, i), "value") : json_node_new(JSON_NODE_NULL)), json_node_unref);
        return comboRow(name.c_str(), lbl, help, labels, sel, [oid, prop, nodes](int i) {
            if (i >= 0 && size_t(i) < nodes.size())
                dspSet(oid, prop.c_str(), Jv(json_node_copy(nodes[size_t(i)].get())));
        });
    }
    return nullptr;
}

// ============================================================================================
// kind editors
// ============================================================================================
std::string rateText(double hz)
{
    char buf[32];
    g_ascii_formatd(buf, sizeof buf, "%.1f", hz / 1000.0);
    std::string s = buf;
    if (s.size() > 2 && s.compare(s.size() - 2, 2, ".0") == 0)
        s.resize(s.size() - 2);
    return s + "kHz";
}

GtkWidget *srcRules(JsonObject *item)
{
    JsonArray *rules = jarr(item, "rules");
    if (!jlen(rules))
        return nullptr;
    GtkWidget *grp = group("Output sample rate", "What each input sample rate is converted to.");
    for (guint i = 0; i < jlen(rules); ++i) {
        JsonObject *r = jat(rules, i);
        const std::string oid = jstr(r, "oid");
        JsonArray *opts = jarr(r, "options");
        std::vector<std::string> labels;
        std::vector<std::shared_ptr<JsonNode>> nodes;
        int sel = -1;
        const std::string cur = jstr(r, "value");
        for (guint k = 0; k < jlen(opts); ++k) {
            JsonNode *el = json_array_get_element(opts, k);
            JsonNode *val = nullptr;
            std::string lab;
            if (JSON_NODE_HOLDS_OBJECT(el)) {
                val = jmember(json_node_get_object(el), "value");
                lab = jstr(json_node_get_object(el), "label");
            } else {
                val = el;
            }
            if (lab.empty())
                lab = val ? rateText(jnum(val)) : "";
            labels.push_back(lab);
            nodes.emplace_back(val ? json_node_copy(val) : json_node_new(JSON_NODE_NULL), json_node_unref);
            if (val && jstr(val) == cur)
                sel = int(k);
        }
        GtkWidget *row = comboRow(("muse-rule-" + oid).c_str(), "From " + rateText(jnum(r, "input")), "", labels, sel, [oid, nodes](int i) {
            if (i >= 0 && size_t(i) < nodes.size())
                dspSet(oid, "OutputSampleRate", Jv(json_node_copy(nodes[size_t(i)].get())));
        });
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(grp), row);
    }
    return grp;
}

std::string delayText(double ms)
{
    char buf[32];
    g_ascii_formatd(buf, sizeof buf, "%.2f", ms);
    std::string s = buf;
    while (!s.empty() && s.back() == '0')
        s.pop_back();
    if (!s.empty() && s.back() == '.')
        s.pop_back();
    return s + " ms delay";
}

void speakerEditor(GtkWidget *box, JsonObject *item)
{
    JsonArray *sp = jarr(item, "speakers");
    std::vector<std::string> oids;
    bool allInverted = jlen(sp) > 0;
    for (guint i = 0; i < jlen(sp); ++i) {
        JsonObject *s = jat(sp, i);
        const std::string oid = jstr(s, "oid"), nm = jstr(s, "name");
        oids.push_back(oid);
        allInverted = allInverted && jbool(s, "invertPhase");
        GtkWidget *grp = group(nm.c_str(), delayText(jnum(s, "delayMs")).c_str());
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(grp), spinRow(("muse-spk-dist-" + oid).c_str(), "Distance (cm)", "", 0, 3000, 1, 0, jnum(s, "distanceCm"),
                                                                  [oid](double v) { dspSet(oid, "DistanceCm", Jv(v)); }));
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(grp), spinRow(("muse-spk-gain-" + oid).c_str(), "Gain (dB)", "", -30, 30, 0.1, 1, jnum(s, "gainDb"),
                                                                  [oid](double v) { dspSet(oid, "GainDb", Jv(v)); }));
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(grp), switchRow(("muse-spk-inv-" + oid).c_str(), "Invert phase", "", jbool(s, "invertPhase"),
                                                                    [oid](bool on) { dspSet(oid, "InvertPhase", Jv(on)); }));
        gtk_box_append(GTK_BOX(box), grp);
    }
    if (!oids.empty()) {
        GtkWidget *grp = group();
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(grp),
                                  switchRow("muse-spk-invert-all", "Invert phase for all channels", "This should only be used if your system requires it.", allInverted,
                                            [oids](bool on) {
                                                for (const std::string &o : oids)
                                                    dspSet(o, "InvertPhase", Jv(on));
                                            }));
        gtk_box_append(GTK_BOX(box), grp);
    }
}

// A copy of the last upload's errors; shown until the next upload.
void convolutionEditor(GtkWidget *box, JsonObject *item)
{
    const std::string sub = jstr(item, "subOid"), name = jstr(item, "filterName");
    GtkWidget *grp = group();
    GtkWidget *cur = adw_action_row_new();
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(cur), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(cur), "Currently selected filter");
    adw_action_row_set_subtitle(ADW_ACTION_ROW(cur), name.empty() ? "(none)" : esc(name).c_str());
    GtkWidget *clear = gtk_button_new_with_label("Clear");
    gtk_widget_set_valign(clear, GTK_ALIGN_CENTER);
    gtk_widget_set_name(clear, "muse-conv-clear");
    gtk_widget_set_sensitive(clear, !name.empty());
    onClick(clear, [sub] { S().call("dspConvolutionClear", J{{"oid", sub}}); });
    adw_action_row_add_suffix(ADW_ACTION_ROW(cur), clear);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(grp), cur);
    GtkWidget *load = adw_action_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(load), "Load convolution filter");
    gtk_widget_set_name(load, "muse-conv-load");
    gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(load), TRUE);
    adw_action_row_add_prefix(ADW_ACTION_ROW(load), gtk_image_new_from_icon_name("document-open-symbolic"));
    std::vector<std::string> exts;
    JsonArray *ea = jarr(item, "extensions");
    for (guint i = 0; i < jlen(ea); ++i)
        exts.push_back(jstrAt(ea, i));
    on(load, "activated", [sub, exts] {
        GtkFileDialog *fd = gtk_file_dialog_new();
        gtk_file_dialog_set_title(fd, "Load convolution filter");
        GtkFileFilter *filter = gtk_file_filter_new();
        gtk_file_filter_set_name(filter, "Convolution filters");
        for (const std::string &e : exts)
            gtk_file_filter_add_suffix(filter, e.c_str());
        GListStore *filters = g_list_store_new(GTK_TYPE_FILE_FILTER);
        g_list_store_append(filters, filter);
        gtk_file_dialog_set_filters(fd, G_LIST_MODEL(filters));
        gtk_file_dialog_set_default_filter(fd, filter);
        g_object_unref(filter);
        g_object_unref(filters);
        gtk_file_dialog_open(fd, GTK_WINDOW(app().win), nullptr, +[](GObject *src, GAsyncResult *res, gpointer ud) {
            auto *oid = static_cast<std::string *>(ud);
            GFile *f = gtk_file_dialog_open_finish(GTK_FILE_DIALOG(src), res, nullptr);
            if (f) {
                char *path = g_file_get_path(f);
                if (path)
                    S().call("dspConvolutionUpload", J{{"oid", *oid}, {"path", path}});
                g_free(path);
                g_object_unref(f);
            }
            delete oid;
        }, new std::string(sub));
        g_object_unref(fd);
    });
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(grp), load);
    gtk_box_append(GTK_BOX(box), grp);

    JsonObject *res = S().propObj("dspUploadResult");
    JsonArray *errs = jarr(res, "errors");
    if (jlen(errs) && !jbool(res, "ok")) {
        GtkWidget *eg = group("Error loading convolution filter");
        gtk_widget_set_name(eg, "muse-conv-errors");
        for (guint i = 0; i < jlen(errs); ++i) {
            JsonObject *e = jat(errs, i);
            std::string t = jstr(e, "file");
            if (jint(e, "line", 0) > 0)
                t += ", line " + std::to_string(jint(e, "line", 0));
            GtkWidget *row = adw_action_row_new();
            adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), t.c_str());
            std::string detail = jstr(e, "error");
            if (!jstr(e, "value").empty())
                detail += ": " + jstr(e, "value");
            adw_action_row_set_subtitle(ADW_ACTION_ROW(row), esc(detail).c_str());
            adw_preferences_group_add(ADW_PREFERENCES_GROUP(eg), row);
        }
        gtk_box_append(GTK_BOX(box), eg);
    }
}

void headphoneEditor(GtkWidget *box, JsonObject *item)
{
    const std::string sub = jstr(item, "subOid");
    JsonObject *selected = jobj(item, "selected");
    GtkWidget *sg = group();
    GtkWidget *cur = adw_action_row_new();
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(cur), FALSE);
    gtk_widget_set_name(cur, "muse-hp-selected");
    if (selected && !jstr(selected, "product").empty()) {
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(cur), (jstr(selected, "vendor") + " " + jstr(selected, "product")).c_str());
        adw_action_row_set_subtitle(ADW_ACTION_ROW(cur), esc("Preset created by " + jstr(selected, "author")).c_str());
        GtkWidget *ex = gtk_button_new_with_label("Export to Parametric EQ");
        gtk_widget_set_valign(ex, GTK_ALIGN_CENTER);
        gtk_widget_set_name(ex, "muse-hp-export");
        onClick(ex, [sub, selected_name = jstr(selected, "product")] {
            nameDialog("Save parametric EQ preset", "Preset name", selected_name, "Save", "Enter a name for your preset.",
                       [sub](const std::string &n) { S().call("dspHeadphoneExport", J{{"oid", sub}, {"name", n}}); });
        });
        adw_action_row_add_suffix(ADW_ACTION_ROW(cur), ex);
    } else {
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(cur), "No headphone selected");
        adw_action_row_set_subtitle(ADW_ACTION_ROW(cur), "Search for your model below.");
    }
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(sg), cur);
    gtk_box_append(GTK_BOX(box), sg);

    GtkWidget *search = gtk_search_entry_new();
    gtk_widget_set_name(search, "muse-hp-search");
    gtk_search_entry_set_placeholder_text(GTK_SEARCH_ENTRY(search), "Search by model name");
    gtk_editable_set_text(GTK_EDITABLE(search), g_hpQuery.c_str());
    g_object_set_data_full(G_OBJECT(search), "fid", g_strdup("muse-hp-search"), g_free);
    on(search, "search-changed", [search, sub] {
        const std::string q = gtk_editable_get_text(GTK_EDITABLE(search));
        if (q == g_hpQuery)
            return;
        g_hpQuery = q;
        S().call("dspHeadphoneBrowse", q.empty() ? J{{"oid", sub}} : J{{"oid", sub}, {"query", q}});
    });
    gtk_box_append(GTK_BOX(box), search);

    JsonObject *db = S().propObj("dspHeadphoneDb");
    JsonArray *vendors = jarr(db, "vendors"), *products = jarr(db, "products");
    GtkWidget *grp = group();
    if (jlen(products)) {
        GtkWidget *back = adw_action_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(back), "All vendors");
        adw_action_row_add_prefix(ADW_ACTION_ROW(back), gtk_image_new_from_icon_name("go-previous-symbolic"));
        gtk_widget_set_name(back, "muse-hp-back");
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(back), TRUE);
        on(back, "activated", [sub, search] {
            g_hpQuery.clear();
            gtk_editable_set_text(GTK_EDITABLE(search), "");
            S().call("dspHeadphoneBrowse", J{{"oid", sub}});
        });
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(grp), back);
        for (guint i = 0; i < jlen(products); ++i) {
            JsonObject *p = jat(products, i);
            GtkWidget *er = adw_expander_row_new();
            adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(er), FALSE);
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(er), jstr(p, "name").c_str());
            adw_expander_row_set_subtitle(ADW_EXPANDER_ROW(er), esc(jstr(p, "vendor")).c_str());
            JsonArray *presets = jarr(p, "presets");
            for (guint k = 0; k < jlen(presets); ++k) {
                JsonObject *pr = jat(presets, k);
                const std::string poid = jstr(pr, "oid");
                GtkWidget *row = adw_action_row_new();
                adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
                adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), ("Preset created by " + jstr(pr, "author")).c_str());
                std::string detail = jstr(pr, "type");
                if (!jstr(pr, "details").empty())
                    detail += (detail.empty() ? "" : " · ") + jstr(pr, "details");
                adw_action_row_set_subtitle(ADW_ACTION_ROW(row), esc(detail).c_str());
                gtk_widget_set_name(row, "muse-hp-preset");
                gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
                on(row, "activated", [sub, poid] { S().call("dspHeadphoneSetPreset", J{{"oid", sub}, {"preset", poid}}); });
                adw_expander_row_add_row(ADW_EXPANDER_ROW(er), row);
            }
            if (!jlen(presets)) {
                GtkWidget *none = adw_action_row_new();
                adw_preferences_row_set_title(ADW_PREFERENCES_ROW(none), "No presets found for this headphone model.");
                adw_expander_row_add_row(ADW_EXPANDER_ROW(er), none);
            }
            adw_preferences_group_add(ADW_PREFERENCES_GROUP(grp), er);
        }
    } else if (jlen(vendors)) {
        for (guint i = 0; i < jlen(vendors); ++i) {
            JsonObject *v = jat(vendors, i);
            const std::string vendorOid = jstr(v, "oid");
            GtkWidget *row = adw_action_row_new();
            adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(v, "name").c_str());
            adw_action_row_set_subtitle(ADW_ACTION_ROW(row), (std::to_string(jint(v, "count", 0)) + (jint(v, "count", 0) == 1 ? " model" : " models")).c_str());
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name("go-next-symbolic"));
            gtk_widget_set_name(row, "muse-hp-vendor");
            gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
            on(row, "activated", [sub, vendorOid] { S().call("dspHeadphoneBrowse", J{{"oid", sub}, {"vendor", vendorOid}}); });
            adw_preferences_group_add(ADW_PREFERENCES_GROUP(grp), row);
        }
    } else {
        GtkWidget *row = adw_action_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(item, "loadStatus") == "Success" ? "Nothing found." : "Loading the headphone database…");
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(grp), row);
    }
    gtk_box_append(GTK_BOX(box), grp);
}

// ============================================================================================
// the editor of the selected filter
// ============================================================================================
bool knownKind(const std::string &k)
{
    static const std::set<std::string> kinds = {"headroom", "src", "crossfeed", "speakerSetup", "parametricEq", "peq", "convolution", "headphoneEq"};
    return kinds.count(k) > 0;
}

GtkWidget *buildEditor(JsonObject *item)
{
    GtkWidget *box = vbox(18);
    setMargins(box, 12, 18, 24, 18);
    const std::string kind = jstr(item, "kind"), oid = jstr(item, "oid");
    if (!jstr(item, "description").empty()) {
        GtkWidget *d = label(jstr(item, "description"), {"dim-label"});
        gtk_label_set_wrap(GTK_LABEL(d), TRUE);
        gtk_label_set_wrap_mode(GTK_LABEL(d), PANGO_WRAP_WORD_CHAR);
        gtk_label_set_max_width_chars(GTK_LABEL(d), 1);
        gtk_widget_set_name(d, "muse-description");
        gtk_box_append(GTK_BOX(box), d);
    }
    JsonArray *controls = jarr(item, "controls");
    if (jlen(controls) && kind != "peq") {
        GtkWidget *grp = group();
        for (guint i = 0; i < jlen(controls); ++i)
            if (GtkWidget *r = controlRow(jat(controls, i)))
                adw_preferences_group_add(ADW_PREFERENCES_GROUP(grp), r);
        gtk_box_append(GTK_BOX(box), grp);
    }
    if (kind == "src") {
        if (GtkWidget *rules = srcRules(item))
            gtk_box_append(GTK_BOX(box), rules);
    } else if (kind == "speakerSetup") {
        speakerEditor(box, item);
    } else if (kind == "convolution") {
        convolutionEditor(box, item);
    } else if (kind == "headphoneEq") {
        headphoneEditor(box, item);
    } else if (kind == "parametricEq") {
        JsonNode *spec = jmember(item, "spec");
        gtk_box_append(GTK_BOX(box), eqEditor(jstr(item, "subOid"), spec, true, jstr(item, "subOid")));
    } else if (kind == "peq") {
        gtk_box_append(GTK_BOX(box), peqEditor(item));
    }
    if (!knownKind(kind) || (!jlen(controls) && kind != "src" && kind != "speakerSetup" && kind != "convolution" && kind != "headphoneEq" && kind != "parametricEq" && kind != "peq")) {
        // Unknown kinds (and the ones Roon only gives a switch): title and switch.
        GtkWidget *grp = group();
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(grp),
                                  switchRow("muse-kind-enabled", "Enabled", "", jbool(item, "enabled"), [oid](bool on) { S().call("setDspItemEnabled", J{{"oid", oid}, {"on", on}}); }));
        gtk_widget_set_sensitive(grp, jbool(item, "canToggle", true));
        gtk_box_append(GTK_BOX(box), grp);
    }
    return box;
}

// ============================================================================================
// the sidebar
// ============================================================================================
JsonObject *findItem(const std::string &oid)
{
    JsonArray *items = jarr(dsp(), "items");
    for (guint i = 0; i < jlen(items); ++i)
        if (jstr(jat(items, i), "oid") == oid)
            return jat(items, i);
    return nullptr;
}

void selectItem(const std::string &oid, bool show)
{
    if (!g)
        return;
    JsonObject *it = findItem(oid);
    if (it && jstr(it, "kind") == "headphoneEq" && g->hpLoadedFor != oid) {
        g->hpLoadedFor = oid;
        g_hpQuery.clear();
        S().call("dspHeadphoneLoad", J{{"oid", jstr(it, "subOid")}});
    }
    g->selected = oid;
    g->lastSig.clear();
    requestRefresh();
    if (show)
        adw_navigation_split_view_set_show_content(ADW_NAVIGATION_SPLIT_VIEW(g->split), TRUE);
}

GtkWidget *filterMenu(JsonObject *it)
{
    const std::string oid = jstr(it, "oid"), group2 = jstr(it, "group");
    const bool up = jbool(it, "canMoveUp") && group2 == "items", down = jbool(it, "canMoveDown") && group2 == "items", rem = jbool(it, "canRemove");
    if (!up && !down && !rem)
        return nullptr;
    GtkWidget *mb = gtk_menu_button_new();
    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(mb), "view-more-symbolic");
    addClasses(mb, {"flat", "circular"});
    gtk_widget_set_valign(mb, GTK_ALIGN_CENTER);
    gtk_widget_set_tooltip_text(mb, "More");
    gtk_widget_set_name(mb, "muse-filter-menu");
    GtkWidget *pop = gtk_popover_new();
    GtkWidget *box = vbox(2);
    setMargins(box, 6);
    auto entry = [&](const char *text, const char *name, bool enabled, std::function<void()> fn) {
        GtkWidget *b = gtk_button_new();
        addClasses(b, {"flat", "menu-entry"});
        gtk_button_set_child(GTK_BUTTON(b), label(text));
        gtk_widget_set_name(b, name);
        gtk_widget_set_sensitive(b, enabled);
        onClick(b, [pop, fn] {
            gtk_popover_popdown(GTK_POPOVER(pop));
            fn();
        });
        gtk_box_append(GTK_BOX(box), b);
    };
    if (group2 == "items") {
        entry("Move up", "muse-move-up", up, [oid] { S().call("dspMoveItem", J{{"oid", oid}, {"dir", "up"}}); });
        entry("Move down", "muse-move-down", down, [oid] { S().call("dspMoveItem", J{{"oid", oid}, {"dir", "down"}}); });
    }
    if (rem)
        entry("Remove filter", "muse-remove-filter", true, [oid] { S().call("dspRemoveItem", J{{"oid", oid}}); });
    gtk_popover_set_child(GTK_POPOVER(pop), box);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(mb), pop);
    return mb;
}

GtkWidget *addFilterButton(JsonObject *cfg)
{
    GtkWidget *mb = gtk_menu_button_new();
    gtk_widget_set_name(mb, "muse-add-filter");
    GtkWidget *content = adw_button_content_new();
    adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(content), "list-add-symbolic");
    adw_button_content_set_label(ADW_BUTTON_CONTENT(content), "Add filter");
    gtk_menu_button_set_child(GTK_MENU_BUTTON(mb), content);
    addClasses(mb, {"flat"});
    GtkWidget *pop = gtk_popover_new();
    GtkWidget *box = vbox(2);
    setMargins(box, 6);
    gtk_widget_set_size_request(box, 240, -1);
    gtk_box_append(GTK_BOX(box), label("Add filter", {"heading", "dim-label"}));
    JsonArray *types = jarr(cfg, "addTypes");
    for (guint i = 0; i < jlen(types); ++i) {
        const std::string type = jstr(jat(types, i), "value");
        GtkWidget *b = gtk_button_new();
        addClasses(b, {"flat", "menu-entry"});
        gtk_button_set_child(GTK_BUTTON(b), label(jstr(jat(types, i), "label")));
        gtk_widget_set_name(b, ("muse-add-" + type).c_str());
        onClick(b, [pop, type] {
            gtk_popover_popdown(GTK_POPOVER(pop));
            S().call("dspAddItem", J{{"type", type}});
        });
        gtk_box_append(GTK_BOX(box), b);
    }
    if (!jlen(types))
        gtk_box_append(GTK_BOX(box), label("Nothing to add.", {"dim-label"}));
    gtk_popover_set_child(GTK_POPOVER(pop), box);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(mb), pop);
    gtk_widget_set_halign(mb, GTK_ALIGN_START);
    return mb;
}

void buildSidebar(GtkWidget *box)
{
    JsonObject *d = dsp(), *cfg = config();
    // zone / endpoint picker: only when the zone has several endpoints
    JsonArray *eps = jarr(d, "endpoints");
    if (jlen(eps) > 1) {
        GtkWidget *grp = group();
        std::vector<std::string> labels, oids;
        int sel = 0;
        for (guint i = 0; i < jlen(eps); ++i) {
            labels.push_back(jstr(jat(eps, i), "name"));
            oids.push_back(jstr(jat(eps, i), "oid"));
            if (oids.back() == jstr(d, "endpoint"))
                sel = int(i);
        }
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(grp), comboRow("muse-endpoint", "Endpoint", "", labels, sel, [oids](int i) {
            if (size_t(i) < oids.size() && oids[size_t(i)] != jstr(dsp(), "endpoint"))
                S().call("dspSelectEndpoint", J{{"oid", oids[size_t(i)]}});
        }));
        gtk_box_append(GTK_BOX(box), grp);
    }

    // preset line
    GtkWidget *pg = group();
    GtkWidget *pr = adw_action_row_new();
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(pr), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(pr), "Preset");
    JsonObject *active = jobj(cfg, "activePreset");
    const bool modified = jbool(cfg, "activePresetIsModified");
    std::string line = active ? jstr(active, "name") : "No preset set";
    if (active && modified)
        line += " (modified)";
    adw_action_row_set_subtitle(ADW_ACTION_ROW(pr), esc(line).c_str());
    gtk_widget_set_name(pr, "muse-preset-line");
    GtkWidget *pm = gtk_menu_button_new();
    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(pm), "view-list-symbolic");
    addClasses(pm, {"flat", "circular"});
    gtk_widget_set_valign(pm, GTK_ALIGN_CENTER);
    gtk_widget_set_tooltip_text(pm, "Presets");
    gtk_widget_set_name(pm, "muse-preset-menu");
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(pm), presetPopover(cfg));
    adw_action_row_add_suffix(ADW_ACTION_ROW(pr), pm);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(pg), pr);
    if (active && modified) {
        GtkWidget *row = adw_action_row_new();
        GtkWidget *btns = hbox(8);
        gtk_widget_set_halign(btns, GTK_ALIGN_END);
        gtk_widget_set_hexpand(btns, TRUE);
        gtk_widget_set_valign(btns, GTK_ALIGN_CENTER);
        GtkWidget *save = gtk_button_new_with_label("Save");
        addClasses(save, {"suggested-action"});
        gtk_widget_set_name(save, "muse-save");
        onClick(save, [] { S().call("dspSaveActive"); });
        GtkWidget *revert = gtk_button_new_with_label("Revert");
        gtk_widget_set_name(revert, "muse-revert");
        onClick(revert, [] { S().call("dspRevert"); });
        gtk_box_append(GTK_BOX(btns), revert);
        gtk_box_append(GTK_BOX(btns), save);
        gtk_widget_set_margin_top(btns, 6);
        gtk_widget_set_margin_bottom(btns, 6);
        adw_action_row_add_suffix(ADW_ACTION_ROW(row), btns);
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(pg), row);
    }
    gtk_box_append(GTK_BOX(box), pg);

    // filters
    GtkWidget *fg = group("Filters");
    GtkWidget *hdr = hbox(8);
    gtk_box_append(GTK_BOX(hdr), label("Bypass all filters", {"caption", "dim-label"}));
    GtkWidget *bypass = gtk_switch_new();
    gtk_widget_set_valign(bypass, GTK_ALIGN_CENTER);
    gtk_widget_set_name(bypass, "muse-bypass");
    const bool isBypass = jbool(cfg, "isBypass");
    gtk_switch_set_active(GTK_SWITCH(bypass), isBypass);
    gtk_widget_set_sensitive(bypass, isBypass ? jbool(cfg, "canRestore") : jbool(cfg, "canBypass"));
    g_signal_connect(bypass, "notify::active", cb(+[](GObject *o, GParamSpec *, gpointer) {
        S().call(gtk_switch_get_active(GTK_SWITCH(o)) ? "dspBypass" : "dspRestore");
    }), nullptr);
    gtk_box_append(GTK_BOX(hdr), bypass);
    adw_preferences_group_set_header_suffix(ADW_PREFERENCES_GROUP(fg), hdr);

    GtkWidget *list = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(list), GTK_SELECTION_SINGLE);
    gtk_widget_add_css_class(list, "boxed-list");
    gtk_widget_set_name(list, "muse-filter-list");
    JsonArray *items = jarr(d, "items");
    GtkWidget *selRow = nullptr;
    for (const char *grpName : {"before", "items", "after"}) {
        for (guint i = 0; i < jlen(items); ++i) {
            JsonObject *it = jat(items, i);
            if (jstr(it, "group") != grpName)
                continue;
            const std::string oid = jstr(it, "oid"), kind = jstr(it, "kind");
            GtkWidget *row = adw_action_row_new();
            adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(it, "title").c_str());
            gtk_widget_set_name(row, ("muse-item-" + kind).c_str());
            g_object_set_data_full(G_OBJECT(row), "oid", g_strdup(oid.c_str()), g_free);
            gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
            GtkWidget *sw = gtk_switch_new();
            gtk_widget_set_valign(sw, GTK_ALIGN_CENTER);
            gtk_switch_set_active(GTK_SWITCH(sw), jbool(it, "enabled"));
            gtk_widget_set_sensitive(sw, jbool(it, "canToggle"));
            gtk_widget_set_name(sw, ("muse-switch-" + kind).c_str());
            g_object_set_data_full(G_OBJECT(sw), "oid", g_strdup(oid.c_str()), g_free);
            g_signal_connect(sw, "notify::active", cb(+[](GObject *o, GParamSpec *, gpointer) {
                const char *oid2 = static_cast<const char *>(g_object_get_data(o, "oid"));
                S().call("setDspItemEnabled", J{{"oid", oid2}, {"on", bool(gtk_switch_get_active(GTK_SWITCH(o)))}});
            }), nullptr);
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), sw);
            if (GtkWidget *menu = filterMenu(it))
                adw_action_row_add_suffix(ADW_ACTION_ROW(row), menu);
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name("go-next-symbolic"));
            gtk_list_box_append(GTK_LIST_BOX(list), row);
            if (oid == g->selected)
                selRow = row;
        }
    }
    if (selRow)
        gtk_list_box_select_row(GTK_LIST_BOX(list), GTK_LIST_BOX_ROW(selRow));
    g_signal_connect(list, "row-activated", cb(+[](GtkListBox *, GtkListBoxRow *row, gpointer) {
        const char *oid = static_cast<const char *>(g_object_get_data(G_OBJECT(row), "oid"));
        if (oid)
            selectItem(oid, true);
    }), nullptr);
    if (jlen(items))
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(fg), list);
    else
        adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(fg), "You have no filters. Add filters below.");
    gtk_box_append(GTK_BOX(box), fg);
    gtk_box_append(GTK_BOX(box), addFilterButton(cfg));

    GtkWidget *sg = group("Signal path");
    GtkWidget *card = signalPathCard(false);
    setMargins(card, 12);
    GtkWidget *cardFrame = gtk_frame_new(nullptr);
    gtk_widget_add_css_class(cardFrame, "card");
    gtk_frame_set_child(GTK_FRAME(cardFrame), card);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(sg), cardFrame);
    gtk_box_append(GTK_BOX(box), sg);
}

// ============================================================================================
// rebuild
// ============================================================================================
void rebuild(bool force)
{
    if (!g)
        return;
    if (dragging()) {
        g->dirty = true;
        return;
    }
    g->dirty = false;
    JsonNode *node = S().prop("zoneDsp");
    const std::string zoneName = jstr(S().currentZone(), "name");
    const std::string sig = jsonText(node) + "|" + zoneName + "|" + g->selected;
    if (!force && sig == g->lastSig)
        return;
    g->lastSig = sig;

    adw_window_title_set_subtitle(ADW_WINDOW_TITLE(g->title), zoneName.c_str());
    JsonObject *d = dsp();
    const char *state = !S().currentZone() ? "nozone" : jbool(d, "loading") ? "loading" : !jbool(d, "supported") ? "unsupported" : "content";
    gtk_stack_set_visible_child_name(GTK_STACK(g->stack), state);
    gtk_widget_set_visible(g->applyBtn, jbool(config(), "isApplyPending"));
    if (g->autoSwitch)
        gtk_switch_set_active(GTK_SWITCH(g->autoSwitch), jbool(config(), "autoApply"));
    if (std::string(state) != "content")
        return;

    const std::string fid = focusId(GTK_WIDGET(g->dlg));
    auto keepScroll = [](GtkWidget *sw) {
        return gtk_adjustment_get_value(gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(sw)));
    };
    const double sideY = keepScroll(g->sideScroll), editY = keepScroll(g->editScroll);

    // a selection that is gone, or the one a screenshot asked for by kind
    if (!g->selectKind.empty()) {
        JsonArray *items = jarr(d, "items");
        for (guint i = 0; i < jlen(items); ++i)
            if (jstr(jat(items, i), "kind") == g->selectKind) {
                g->selected = jstr(jat(items, i), "oid");
                if (g->selectKind == "headphoneEq") {
                    g->hpLoadedFor = g->selected;
                    S().call("dspHeadphoneLoad", J{{"oid", jstr(jat(items, i), "subOid")}});
                }
                break;
            }
        g->selectKind.clear();
    }
    if (!g->selected.empty() && !findItem(g->selected))
        g->selected.clear();

    clearChildren(g->sideBox);
    buildSidebar(g->sideBox);
    clearChildren(g->editBox);
    JsonObject *item = g->selected.empty() ? nullptr : findItem(g->selected);
    if (item) {
        adw_navigation_page_set_title(ADW_NAVIGATION_PAGE(g->contentPage), jstr(item, "title").c_str());
        gtk_box_append(GTK_BOX(g->editBox), buildEditor(item));
    } else {
        adw_navigation_page_set_title(ADW_NAVIGATION_PAGE(g->contentPage), "Filter");
        GtkWidget *intro = statusPage("multimedia-volume-control-symbolic", "Precision audio control",
                                      "MUSE algorithmically alters the audio signal, using tools like EQ, upsampling, and more. Pick a filter to edit it.");
        gtk_widget_set_name(intro, "muse-intro");
        gtk_box_append(GTK_BOX(g->editBox), intro);
    }
    // put the focus and scroll positions back once the new rows are measured
    struct Restore {
        std::string fid;
        double sideY, editY;
        GtkWidget *dlg, *side, *edit;
    };
    auto *r = new Restore{fid, sideY, editY, GTK_WIDGET(g->dlg), g->sideScroll, g->editScroll};
    g_object_ref(r->side);
    g_object_ref(r->edit);
    g_idle_add_full(G_PRIORITY_DEFAULT_IDLE, +[](gpointer p) -> gboolean {
        auto *r = static_cast<Restore *>(p);
        gtk_adjustment_set_value(gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(r->side)), r->sideY);
        gtk_adjustment_set_value(gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(r->edit)), r->editY);
        if (!r->fid.empty() && gtk_widget_get_root(r->dlg))
            if (GtkWidget *w = findFid(r->dlg, r->fid))
                gtk_widget_grab_focus(w);
        return G_SOURCE_REMOVE;
    }, r, +[](gpointer p) {
        auto *r = static_cast<Restore *>(p);
        g_object_unref(r->side);
        g_object_unref(r->edit);
        delete r;
    });
}

GtkWidget *scrolled(GtkWidget *child)
{
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), child);
    gtk_widget_set_vexpand(sw, TRUE);
    return sw;
}

GtkWidget *overflowButton()
{
    GtkWidget *mb = gtk_menu_button_new();
    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(mb), "view-more-symbolic");
    gtk_widget_set_tooltip_text(mb, "More");
    gtk_widget_set_name(mb, "muse-overflow");
    GtkWidget *pop = gtk_popover_new();
    GtkWidget *box = vbox(2);
    setMargins(box, 6);
    gtk_widget_set_size_request(box, 260, -1);
    GtkWidget *autoRow = hbox(8);
    gtk_box_append(GTK_BOX(autoRow), label("Automatically apply settings"));
    gtk_widget_set_hexpand(gtk_widget_get_first_child(autoRow), TRUE);
    GtkWidget *sw = gtk_switch_new();
    gtk_widget_set_valign(sw, GTK_ALIGN_CENTER);
    gtk_widget_set_name(sw, "muse-auto-apply");
    gtk_box_append(GTK_BOX(autoRow), sw);
    setMargins(autoRow, 6, 8, 6, 8);
    g->autoSwitch = sw;
    g_signal_connect(sw, "notify::active", cb(+[](GObject *o, GParamSpec *, gpointer) {
        const bool on = gtk_switch_get_active(GTK_SWITCH(o));
        if (on != jbool(config(), "autoApply"))
            S().call("dspSetAutoApply", J{{"on", on}});
    }), nullptr);
    gtk_box_append(GTK_BOX(box), autoRow);
    GtkWidget *reset = gtk_button_new();
    addClasses(reset, {"flat", "menu-entry"});
    gtk_button_set_child(GTK_BUTTON(reset), label("Reset to default"));
    gtk_widget_set_name(reset, "muse-reset");
    onClick(reset, [pop] {
        gtk_popover_popdown(GTK_POPOVER(pop));
        confirmDialog("Are you sure?", "This will reset MUSE for this zone back to the default settings. It cannot be undone.", "Reset", true, [] { S().call("dspReset"); });
    });
    gtk_box_append(GTK_BOX(box), reset);
    gtk_popover_set_child(GTK_POPOVER(pop), box);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(mb), pop);
    return mb;
}

} // namespace

void requestRefresh() { rebuild(false); }

void openMuseImpl(const std::string &select)
{
    if (g && g->dlg) {
        g->selectKind = select;
        rebuild(true);
        return;
    }
    S().call("loadZoneDsp");
    g = new Ctx;
    g->selectKind = select;
    g->dlg = adw_dialog_new();
    adw_dialog_set_title(g->dlg, "MUSE");
    adw_dialog_set_content_width(g->dlg, 1000);
    adw_dialog_set_content_height(g->dlg, 720);

    GtkWidget *bin = adw_breakpoint_bin_new();
    gtk_widget_set_size_request(bin, 320, 360);
    g->split = adw_navigation_split_view_new();
    adw_navigation_split_view_set_min_sidebar_width(ADW_NAVIGATION_SPLIT_VIEW(g->split), 320);
    adw_navigation_split_view_set_max_sidebar_width(ADW_NAVIGATION_SPLIT_VIEW(g->split), 400);
    adw_navigation_split_view_set_sidebar_width_fraction(ADW_NAVIGATION_SPLIT_VIEW(g->split), 0.36);
    AdwBreakpoint *bp = adw_breakpoint_new(adw_breakpoint_condition_parse("max-width: 700sp"));
    GValue yes = G_VALUE_INIT;
    g_value_init(&yes, G_TYPE_BOOLEAN);
    g_value_set_boolean(&yes, TRUE);
    adw_breakpoint_add_setter(bp, G_OBJECT(g->split), "collapsed", &yes);
    adw_breakpoint_bin_add_breakpoint(ADW_BREAKPOINT_BIN(bin), bp);

    // sidebar
    GtkWidget *stv = adw_toolbar_view_new();
    GtkWidget *shdr = adw_header_bar_new();
    g->title = adw_window_title_new("MUSE", "");
    adw_header_bar_set_title_widget(ADW_HEADER_BAR(shdr), g->title);
    g->applyBtn = gtk_button_new_with_label("Apply changes");
    addClasses(g->applyBtn, {"suggested-action"});
    gtk_widget_set_name(g->applyBtn, "muse-apply");
    gtk_widget_set_visible(g->applyBtn, FALSE);
    onClick(g->applyBtn, [] { S().call("dspApply"); });
    adw_header_bar_pack_start(ADW_HEADER_BAR(shdr), g->applyBtn);
    adw_header_bar_pack_end(ADW_HEADER_BAR(shdr), overflowButton());
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(stv), shdr);
    g->sideBox = vbox(18);
    setMargins(g->sideBox, 12, 12, 18, 12);
    g->sideScroll = scrolled(g->sideBox);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(stv), g->sideScroll);
    AdwNavigationPage *sidePage = adw_navigation_page_new(stv, "Filters");
    adw_navigation_split_view_set_sidebar(ADW_NAVIGATION_SPLIT_VIEW(g->split), sidePage);

    // content
    GtkWidget *ctv = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(ctv), adw_header_bar_new());
    g->editBox = vbox(0);
    GtkWidget *clamp = adw_clamp_new();
    adw_clamp_set_maximum_size(ADW_CLAMP(clamp), 640);
    adw_clamp_set_tightening_threshold(ADW_CLAMP(clamp), 480);
    adw_clamp_set_child(ADW_CLAMP(clamp), g->editBox);
    g->editScroll = scrolled(clamp);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(ctv), g->editScroll);
    g->contentPage = GTK_WIDGET(adw_navigation_page_new(ctv, "Filter"));
    adw_navigation_split_view_set_content(ADW_NAVIGATION_SPLIT_VIEW(g->split), ADW_NAVIGATION_PAGE(g->contentPage));

    // states around the split view: no zone, loading, nothing to edit (each with a header bar)
    auto withHeader = [](GtkWidget *content) {
        GtkWidget *tv = adw_toolbar_view_new();
        adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
        adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), content);
        return tv;
    };
    g->stack = gtk_stack_new();
    gtk_stack_add_named(GTK_STACK(g->stack), g->split, "content");
    gtk_stack_add_named(GTK_STACK(g->stack), withHeader(statusPage("audio-speakers-symbolic", "No zone selected", "Select a zone to make changes to MUSE.")), "nozone");
    gtk_stack_add_named(GTK_STACK(g->stack), withHeader(spinnerPage()), "loading");
    gtk_stack_add_named(GTK_STACK(g->stack), withHeader(statusPage("dialog-information-symbolic", "No MUSE for this zone", "There is no active audio device DSP configuration for this zone.")), "unsupported");
    adw_breakpoint_bin_set_child(ADW_BREAKPOINT_BIN(bin), g->stack);
    adw_dialog_set_child(g->dlg, bin);

    S().watchMany(g->split, {"zoneDsp", "currentZone"}, [] { rebuild(false); }, false);
    on(g->dlg, "closed", [] {
        Ctx *c = g;
        g = nullptr;
        g_drag = 0;
        // widgets are gone with the dialog; the watchers went with their owners
        delete c;
    });
    adw_dialog_present(g->dlg, GTK_WIDGET(app().win));
    rebuild(true);
}

} // namespace muse

void openMuse(const std::string &select) { muse::openMuseImpl(select); }

} // namespace loom::gtk
