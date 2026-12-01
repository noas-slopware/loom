// Zone settings, the second half: the zone icon and, per audio device of the zone, Auto standby, Volume
// limits and Device Setup ("Identify this device"). The last three go through the setup transaction:
// zoneSetupBegin opens it, the controls change it, Save commits it, anything else cancels it.
#include "player.h"

#include "app.h"
#include "widgets.h"

#include <adwaita.h>

#include <algorithm>
#include <cmath>
#include <memory>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

struct IconDef {
    const char *key, *label;
};

// Roon's zone icons (the zone_<key>_icon images of its client).
const IconDef kIcons[] = {
    {"default", "Default icon"}, {"sofa", "Sofa"}, {"chair", "Chair"}, {"livingroom", "Living room"}, {"bedroom", "Bedroom"}, {"bed", "Bed"},
    {"bunkbed", "Bunk bed"}, {"desk", "Desk"}, {"desk2", "Desk 2"}, {"desk3", "Desk 3"}, {"diningroom", "Dining room"}, {"bookshelf", "Bookshelf"},
    {"fireplace", "Fireplace"}, {"hometheater", "Home theater"}, {"theater", "Theater"}, {"theater2", "Theater 2"}, {"tv", "TV"},
    {"listeningroom", "Listening room"}, {"gameroom", "Game room"}, {"silverware", "Silverware"}, {"coffee", "Coffee"}, {"pan", "Pan"},
    {"shower", "Shower"}, {"sink", "Sink"}, {"toilet", "Toilet"}, {"bathtub", "Bathtub"}, {"bar", "Bar"}, {"beermug", "Beer mug"},
    {"martini", "Martini"}, {"artistcanvas", "Artist canvas"}, {"garage", "Garage"}, {"garden", "Garden"}, {"grill", "Grill"}, {"weights", "Weights"},
    {"basketball", "Basketball"}, {"football", "Football"}, {"hoop", "Hoop"}, {"animalhead", "Animal head"}, {"dog", "Dog"}, {"bed2", "Bed 2"},
    {"trophy", "Trophy"}, {"pool", "Pool"}, {"jacuzzi", "Jacuzzi"}, {"patio", "Patio"}, {"house", "House"}, {"rooftop", "Rooftop"},
    {"doghouse", "Doghouse"}, {"saw", "Saw"}, {"car", "Car"}, {"earbuds", "Earbuds"}, {"headphones", "Headphones"}, {"boombox", "Boombox"},
    {"tablet", "Tablet"}, {"phone", "Phone"}, {"laptop", "Laptop"}, {"woman", "Woman"}, {"man", "Man"}, {"boy", "Boy"}, {"girl", "Girl"},
};

std::string iconLabel(const std::string &key)
{
    for (const IconDef &i : kIcons)
        if (key == i.key)
            return i.label;
    return key.empty() ? "Default icon" : key;
}

JsonObject *endpointOf(const std::string &oid)
{
    JsonArray *eps = jarr(S().propObj("zoneSetup"), "endpoints");
    for (guint i = 0; i < jlen(eps); ++i)
        if (jstr(jat(eps, i), "oid") == oid)
            return jat(eps, i);
    return nullptr;
}

std::string standbyText(gint64 seconds)
{
    if (seconds % 3600 == 0)
        return std::to_string(seconds / 3600) + (seconds == 3600 ? " hour" : " hours");
    if (seconds % 60 == 0)
        return std::to_string(seconds / 60) + " minutes";
    return std::to_string(seconds) + " seconds";
}

// --- the transaction dialog --------------------------------------------------------------------
struct Txn {
    std::string endpoint, kind;
    AdwDialog *dlg = nullptr;
    GtkWidget *save = nullptr, *stack = nullptr, *body = nullptr, *error = nullptr;
    bool saved = false, built = false;
    std::function<void(Txn *, JsonObject *setup)> build;   // fills body from the open transaction
};

bool mine(Txn *t, JsonObject *setup)
{
    return setup && jbool(setup, "active") && jstr(setup, "kind") == t->kind && jstr(setup, "endpoint") == t->endpoint;
}

void txnRender(Txn *t)
{
    JsonObject *setup = jobj(S().propObj("zoneSetup"), "setup");
    if (!mine(t, setup) || !jbool(setup, "loaded")) {
        adw_view_stack_set_visible_child_name(ADW_VIEW_STACK(t->stack), jstr(setup, "error").empty() || !mine(t, setup) ? "loading" : "failed");
        if (mine(t, setup) && !jstr(setup, "error").empty())
            gtk_label_set_text(GTK_LABEL(t->error), jstr(setup, "error").c_str());
        gtk_widget_set_sensitive(t->save, FALSE);
        return;
    }
    if (!t->built) {
        t->built = true;
        t->build(t, setup);
    }
    adw_view_stack_set_visible_child_name(ADW_VIEW_STACK(t->stack), "form");
    gtk_widget_set_sensitive(t->save, jbool(setup, "hasUnsavedChanges"));
}

void openTxn(const std::string &title, const std::string &kind, const std::string &endpoint, std::function<void(Txn *, JsonObject *)> build, int height = 460)
{
    auto *t = new Txn;
    t->endpoint = endpoint;
    t->kind = kind;
    t->build = std::move(build);
    S().call("zoneSetupBegin", J{{"endpoint", endpoint}, {"kind", kind}});
    t->dlg = adw_dialog_new();
    adw_dialog_set_title(t->dlg, title.c_str());
    adw_dialog_set_content_width(t->dlg, 460);
    adw_dialog_set_content_height(t->dlg, height);
    GtkWidget *tv = adw_toolbar_view_new();
    GtkWidget *hb = adw_header_bar_new();
    adw_header_bar_set_show_start_title_buttons(ADW_HEADER_BAR(hb), FALSE);
    adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(hb), FALSE);
    GtkWidget *cancel = gtk_button_new_with_label("Cancel");
    gtk_widget_set_name(cancel, "zonesetup-cancel");
    adw_header_bar_pack_start(ADW_HEADER_BAR(hb), cancel);
    t->save = gtk_button_new_with_label("Save");
    gtk_widget_set_name(t->save, "zonesetup-save");
    addClasses(t->save, {"suggested-action"});
    gtk_widget_set_sensitive(t->save, FALSE);
    adw_header_bar_pack_end(ADW_HEADER_BAR(hb), t->save);
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hb);
    t->stack = adw_view_stack_new();
    t->body = vbox(0);
    t->error = label("", {"dim-label"}, 0.5f);
    GtkWidget *failed = statusPage("dialog-warning-symbolic", "Roon couldn't open this.", "Close it and try again.");
    adw_view_stack_add_named(ADW_VIEW_STACK(t->stack), spinnerPage(), "loading");
    adw_view_stack_add_named(ADW_VIEW_STACK(t->stack), failed, "failed");
    adw_view_stack_add_named(ADW_VIEW_STACK(t->stack), t->body, "form");
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), t->stack);
    adw_dialog_set_child(t->dlg, tv);
    onClick(cancel, [t] { adw_dialog_close(t->dlg); });
    onClick(t->save, [t] {
        S().call("zoneSetupSave");
        t->saved = true;
        adw_dialog_close(t->dlg);
    });
    S().watch(t->stack, "zoneSetup", [t] { txnRender(t); });
    // anything but Save cancels the transaction (a Cancel, Esc, or a click outside)
    on(t->dlg, "closed", [t] {
        if (!t->saved)
            S().call("zoneSetupCancel");
    });
    g_object_set_data_full(G_OBJECT(t->dlg), "txn", t, +[](gpointer p) { delete static_cast<Txn *>(p); });
    app().present(t->dlg);
}

Jv nullOr(bool isNull, double v)
{
    if (isNull)
        return Jv(json_node_init_null(json_node_alloc()));
    return Jv(v);
}

// --- Auto standby ------------------------------------------------------------------------------
void openAutoStandby(const std::string &endpoint)
{
    openTxn("Auto standby", "autoStandby", endpoint, [](Txn *t, JsonObject *setup) {
        JsonObject *as = jobj(setup, "autoStandby");
        GtkWidget *page = adw_preferences_page_new();
        GtkWidget *g = adw_preferences_group_new();
        adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(g), "Roon will automatically set your device to standby if you haven't played anything recently.");
        adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g));
        std::vector<gint64> values;
        std::vector<std::string> labels{"Never"};
        for (guint i = 0; i < jlen(jarr(as, "values")); ++i) {
            const gint64 v = json_array_get_int_element(jarr(as, "values"), i);
            values.push_back(v);
            labels.push_back(standbyText(v));
        }
        GtkStringList *model = gtk_string_list_new(nullptr);
        for (const std::string &l : labels)
            gtk_string_list_append(model, l.c_str());
        GtkWidget *combo = adw_combo_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(combo), "Set auto standby");
        adw_combo_row_set_model(ADW_COMBO_ROW(combo), G_LIST_MODEL(model));
        g_object_unref(model);
        gtk_widget_set_name(combo, "zonesetup-standby");
        guint sel = 0;
        if (jmember(as, "seconds"))
            for (size_t i = 0; i < values.size(); ++i)
                if (values[i] == jint(as, "seconds", -1))
                    sel = guint(i + 1);
        adw_combo_row_set_selected(ADW_COMBO_ROW(combo), sel);
        on(combo, "notify::selected", [combo, values] {
            const guint s = adw_combo_row_get_selected(ADW_COMBO_ROW(combo));
            if (s == 0)
                S().call("zoneSetupAutoStandby", J{{"seconds", nullOr(true, 0)}});
            else
                S().call("zoneSetupAutoStandby", J{{"seconds", Jv(gint64(values[s - 1]))}});
        });
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), combo);
        gtk_box_append(GTK_BOX(t->body), page);
        gtk_widget_set_vexpand(page, TRUE);
    }, 340);
}

// --- Volume limits -----------------------------------------------------------------------------
void openVolumeLimits(const std::string &endpoint)
{
    openTxn("Volume limits", "volumeLimits", endpoint, [endpoint](Txn *t, JsonObject *setup) {
        JsonObject *vl = jobj(setup, "volumeLimits");
        JsonObject *ep = endpointOf(endpoint);
        const double lo = jnum(ep, "minVolume", -80), hi = jnum(ep, "maxVolume", 0);
        const std::string unit = lo < 0 ? " dB" : "";
        GtkWidget *page = adw_preferences_page_new();
        GtkWidget *intro = adw_preferences_group_new();
        adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(intro), "Set volume limits for safe and comfortable listening.");
        adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(intro));

        struct State {
            GtkWidget *comfortSwitch, *comfort, *min, *max;
            bool updating = false;
        };
        auto *st = new State;
        g_object_set_data_full(G_OBJECT(page), "state", st, +[](gpointer p) { delete static_cast<State *>(p); });
        auto send = [st] {
            if (st->updating)
                return;
            const bool comfortOn = adw_switch_row_get_active(ADW_SWITCH_ROW(st->comfortSwitch));
            S().call("zoneSetupVolumeLimits", J{{"hardMin", adw_spin_row_get_value(ADW_SPIN_ROW(st->min))},
                                                {"hardMax", adw_spin_row_get_value(ADW_SPIN_ROW(st->max))},
                                                {"soft", nullOr(!comfortOn, adw_spin_row_get_value(ADW_SPIN_ROW(st->comfort)))}});
        };
        auto spin = [&](const char *title, double value, const char *name) {
            GtkWidget *row = adw_spin_row_new_with_range(lo, hi, 1);
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), title);
            adw_spin_row_set_value(ADW_SPIN_ROW(row), std::clamp(value, lo, hi));
            gtk_widget_set_name(row, name);
            if (!unit.empty())
                adw_action_row_add_suffix(ADW_ACTION_ROW(row), label("dB", {"dim-label"}));
            on(row, "notify::value", send);
            return row;
        };
        GtkWidget *g1 = adw_preferences_group_new();
        adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(g1), "Comfort limit");
        adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(g1),
            "Set a limit here to ensure the volume slider can't be raised above a comfortable level. Only the + and - buttons can be used above this limit.");
        st->comfortSwitch = adw_switch_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(st->comfortSwitch), "Comfort limit");
        gtk_widget_set_name(st->comfortSwitch, "zonesetup-comfort-on");
        const bool hasSoft = jmember(vl, "soft") != nullptr;
        adw_switch_row_set_active(ADW_SWITCH_ROW(st->comfortSwitch), hasSoft);
        st->comfort = spin("Maximum on the slider", hasSoft ? jnum(vl, "soft") : hi, "zonesetup-comfort");
        gtk_widget_set_sensitive(st->comfort, hasSoft);
        on(st->comfortSwitch, "notify::active", [st, send] {
            gtk_widget_set_sensitive(st->comfort, adw_switch_row_get_active(ADW_SWITCH_ROW(st->comfortSwitch)));
            send();
        });
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g1), st->comfortSwitch);
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g1), st->comfort);
        adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g1));

        GtkWidget *g2 = adw_preferences_group_new();
        adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(g2), "Safety limits");
        adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(g2), "Set limits for minimum and maximum volume that reflect the usable volume range for this device.");
        st->min = spin("Minimum volume", jmember(vl, "hardMin") ? jnum(vl, "hardMin") : lo, "zonesetup-min");
        st->max = spin("Maximum volume", jmember(vl, "hardMax") ? jnum(vl, "hardMax") : hi, "zonesetup-max");
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g2), st->min);
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g2), st->max);
        adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g2));

        GtkWidget *g3 = adw_preferences_group_new();
        adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(g3), "Device limits");
        adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(g3), "These are the minimum and maximum Volume limits as reported by your device.");
        GtkWidget *dev = adw_action_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(dev), "Range");
        char buf[64];
        std::snprintf(buf, sizeof buf, "%g to %g%s", lo, hi, unit.c_str());
        adw_action_row_set_subtitle(ADW_ACTION_ROW(dev), buf);
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g3), dev);
        adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g3));
        gtk_box_append(GTK_BOX(t->body), page);
        gtk_widget_set_vexpand(page, TRUE);
    }, 640);
}

// --- Device Setup: Identify this device ----------------------------------------------------------
void openDeviceSetup(const std::string &endpoint)
{
    openTxn("Device Setup", "device", endpoint, [endpoint](Txn *t, JsonObject *setup) {
        JsonObject *dev = jobj(setup, "device");
        JsonObject *ep = endpointOf(endpoint);
        GtkWidget *page = adw_preferences_page_new();
        GtkWidget *g1 = adw_preferences_group_new();
        adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(g1), "Identify this device");
        adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(g1),
            jstr(dev, "product").empty() ? "Unidentified device" : "Not your device? Search for the right one below.");
        GtkWidget *cur = adw_action_row_new();
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(cur), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(cur), jstr(ep, "name").c_str());
        adw_action_row_set_subtitle(ADW_ACTION_ROW(cur), jstr(dev, "product").empty() ? "Unidentified device" : jstr(dev, "product").c_str());
        gtk_widget_set_name(cur, "zonesetup-product");
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g1), cur);
        if (!jstr(dev, "bridgedProduct").empty()) {
            GtkWidget *bridge = adw_action_row_new();
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(bridge), "Bridge device");
            adw_action_row_set_subtitle(ADW_ACTION_ROW(bridge), jstr(dev, "bridgedProduct").c_str());
            adw_preferences_group_add(ADW_PREFERENCES_GROUP(g1), bridge);
        }
        adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g1));

        GtkWidget *g2 = adw_preferences_group_new();
        GtkWidget *search = adw_entry_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(search), "Search for your device");
        gtk_widget_set_name(search, "zonesetup-search");
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g2), search);
        adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g2));
        GtkWidget *results = adw_preferences_group_new();
        adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(results));
        auto *timer = new guint(0);
        g_object_set_data_full(G_OBJECT(page), "timer", timer, +[](gpointer p) {
            if (*static_cast<guint *>(p))
                g_source_remove(*static_cast<guint *>(p));
            delete static_cast<guint *>(p);
        });
        struct Ask {
            GtkWidget *entry;
            guint *timer;
        };
        auto *ask = new Ask{search, timer};
        g_object_set_data_full(G_OBJECT(search), "ask", ask, +[](gpointer p) { delete static_cast<Ask *>(p); });
        on(search, "changed", [ask] {
            if (*ask->timer)
                g_source_remove(*ask->timer);
            *ask->timer = g_timeout_add(250, +[](gpointer p) -> gboolean {
                auto *a = static_cast<Ask *>(p);
                *a->timer = 0;
                S().call("zoneSetupProducts", J{{"filter", std::string(gtk_editable_get_text(GTK_EDITABLE(a->entry)))}});
                return G_SOURCE_REMOVE;
            }, ask);
        });
        S().call("zoneSetupProducts", J{{"filter", ""}});
        auto *rows = new std::vector<GtkWidget *>;
        g_object_set_data_full(G_OBJECT(results), "rows", rows, +[](gpointer p) { delete static_cast<std::vector<GtkWidget *> *>(p); });
        S().watch(results, "zoneSetup", [results, rows] {
            for (GtkWidget *r : *rows)
                adw_preferences_group_remove(ADW_PREFERENCES_GROUP(results), r);
            rows->clear();
            JsonArray *products = jarr(S().propObj("zoneSetup"), "products");
            JsonObject *device = jobj(jobj(S().propObj("zoneSetup"), "setup"), "device");
            for (guint i = 0; i < std::min<guint>(jlen(products), 40); ++i) {
                JsonObject *p = jat(products, i);
                GtkWidget *row = adw_action_row_new();
                adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
                adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(p, "name").c_str());
                adw_action_row_set_subtitle(ADW_ACTION_ROW(row), (jstr(p, "vendor") + (jbool(p, "roonReady") ? " · Roon Ready" : "")).c_str());
                gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
                if (jstr(p, "oid") == jstr(device, "productOid") || jstr(p, "name") == jstr(device, "product"))
                    adw_action_row_add_suffix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name("object-select-symbolic"));
                const std::string oid = jstr(p, "oid");
                gtk_widget_set_name(row, ("zonesetup-product-" + oid).c_str());
                on(row, "activated", [oid] { S().call("zoneSetupIdentify", J{{"product", oid}}); });
                adw_preferences_group_add(ADW_PREFERENCES_GROUP(results), row);
                rows->push_back(row);
            }
        });
        gtk_box_append(GTK_BOX(t->body), page);
        gtk_widget_set_vexpand(page, TRUE);
    }, 600);
}

// --- zone icons ----------------------------------------------------------------------------------
void openZoneIcons()
{
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, "Zone icons");
    adw_dialog_set_content_width(d, 460);
    adw_dialog_set_content_height(d, 520);
    GtkWidget *tv = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
    GtkWidget *sw = gtk_scrolled_window_new();
    GtkWidget *fb = gtk_flow_box_new();
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(fb), GTK_SELECTION_NONE);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(fb), 3);
    gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(fb), 2);
    gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(fb), TRUE);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(fb), 6);
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(fb), 6);
    setMargins(fb, 12);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), fb);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), sw);
    adw_dialog_set_child(d, tv);
    const std::string current = jstr(jobj(S().propObj("zoneSetup"), "zone"), "iconKey");
    for (const IconDef &i : kIcons) {
        GtkWidget *b = gtk_toggle_button_new_with_label(i.label);
        gtk_widget_set_name(b, (std::string("zone-icon-") + i.key).c_str());
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(b), current == i.key || (current.empty() && std::string(i.key) == "default"));
        const std::string key = i.key;
        onClick(b, [d, key] {
            S().call("zoneIcon", J{{"key", key}});
            adw_dialog_close(d);
        });
        gtk_flow_box_append(GTK_FLOW_BOX(fb), b);
    }
    app().present(d);
}

} // namespace

// The rows the zone settings dialog adds under its own: the zone icon, then one group per audio device.
void addZoneSetupGroups(GtkWidget *page)
{
    GtkWidget *opts = adw_preferences_group_new();
    adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(opts), "Zone options");
    GtkWidget *iconRow = adw_action_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(iconRow), "Edit zone icon");
    gtk_widget_set_name(iconRow, "zone-icon-row");
    gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(iconRow), TRUE);
    adw_action_row_add_suffix(ADW_ACTION_ROW(iconRow), gtk_image_new_from_icon_name("go-next-symbolic"));
    on(iconRow, "activated", [] { openZoneIcons(); });
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(opts), iconRow);
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(opts));

    auto *groups = new std::vector<GtkWidget *>;
    g_object_set_data_full(G_OBJECT(page), "device-groups", groups, +[](gpointer p) { delete static_cast<std::vector<GtkWidget *> *>(p); });
    S().watch(page, "zoneSetup", [page, iconRow, groups] {
        JsonObject *zs = S().propObj("zoneSetup");
        adw_action_row_set_subtitle(ADW_ACTION_ROW(iconRow), iconLabel(jstr(jobj(zs, "zone"), "iconKey")).c_str());
        for (GtkWidget *g : *groups)
            adw_preferences_page_remove(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g));
        groups->clear();
        JsonArray *eps = jarr(zs, "endpoints");
        for (guint i = 0; i < jlen(eps); ++i) {
            JsonObject *ep = jat(eps, i);
            const std::string oid = jstr(ep, "oid");
            GtkWidget *g = adw_preferences_group_new();
            adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(g), jlen(eps) > 1 ? esc(jstr(ep, "name")).c_str() : "Device info");
            if (jlen(eps) <= 1)
                adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(g), esc(jstr(ep, "name")).c_str());
            auto nav = [&](const char *title, const std::string &subtitle, const char *name, std::function<void()> open) {
                GtkWidget *row = adw_action_row_new();
                adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), title);
                adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
                adw_action_row_set_subtitle(ADW_ACTION_ROW(row), subtitle.c_str());
                gtk_widget_set_name(row, name);
                gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
                adw_action_row_add_suffix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name("go-next-symbolic"));
                on(row, "activated", std::move(open));
                adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
            };
            bool any = false;
            if (jbool(ep, "supportsAutoSleep")) {
                nav("Auto standby", jbool(ep, "autoSleepEnabled") ? "On" : "Never", "zone-autostandby", [oid] { openAutoStandby(oid); });
                any = true;
            }
            if (jbool(ep, "supportsVolumeLimits")) {
                char buf[96];
                std::snprintf(buf, sizeof buf, "%g to %g", jnum(ep, "volumeHardLimitMin"), jnum(ep, "volumeHardLimitMax"));
                std::string sub = buf;
                if (jmember(ep, "volumeSoftLimit"))
                    sub += ", comfort limit " + [&] { char b[32]; std::snprintf(b, sizeof b, "%g", jnum(ep, "volumeSoftLimit")); return std::string(b); }();
                nav("Volume limits", sub, "zone-volumelimits", [oid] { openVolumeLimits(oid); });
                any = true;
            }
            const std::string product = jstr(ep, "product");
            nav("Device Setup", product.empty() ? "Unidentified device" : product, "zone-devicesetup", [oid] { openDeviceSetup(oid); });
            any = true;
            (void)any;
            adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g));
            groups->push_back(g);
        }
    });
}

void openVolumeLimitsFor(const std::string &endpoint) { openVolumeLimits(endpoint); }

} // namespace loom::gtk
