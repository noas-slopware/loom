// Roon's Device setup (dialog_audio_device_setup, device_setup.broo:91): the product header with "Identify this device",
// the bridged product, every field loomd sends in setup.device.fields (switches, choices, numbers, external source
// controls) with "Show advanced" / "Hide advanced", "Load defaults", Save / Cancel. The device picker
// (dialog_device_picker, "Find your device" / "Enable this device") and the Device info popup (menu_audiodevice_info).
#include "zones.h"
#include "spacing.h"

#include "app.h"
#include "pages/pages.h"
#include "widgets.h"

#include <adwaita.h>

#include <algorithm>
#include <memory>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

JsonObject *setupObj() { return jobj(S().propObj("zoneSetup"), "setup"); }
JsonObject *deviceObj() { return jobj(setupObj(), "device"); }

Jv nullJv() { return Jv(json_node_init_null(json_node_alloc())); }

struct DevSetup {
    std::string endpoint, deviceOid;   // which transaction is ours
    AdwDialog *dlg = nullptr;
    GtkWidget *stack = nullptr, *page = nullptr, *save = nullptr, *defaults = nullptr, *failed = nullptr;
    std::vector<GtkWidget *> groups;
    bool saved = false, advanced = false;
    std::string lastFields;            // the fields JSON the form was built from
};

bool mine(DevSetup *d, JsonObject *setup)
{
    if (!setup || !jbool(setup, "active") || jstr(setup, "kind") != "device")
        return false;
    if (!d->deviceOid.empty())
        return jstr(jobj(setup, "device"), "deviceOid") == d->deviceOid || jstr(setup, "endpoint") == d->endpoint;
    return jstr(setup, "endpoint") == d->endpoint;
}

GtkWidget *addGroup(DevSetup *d, const char *title = nullptr, const char *description = nullptr)
{
    GtkWidget *g = adw_preferences_group_new();
    if (title)
        adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(g), title);
    if (description)
        adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(g), description);
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(d->page), ADW_PREFERENCES_GROUP(g));
    d->groups.push_back(g);
    return g;
}

// The product header: line art, the product's name or "Unidentified device", the device's name, and the link.
void productRow(GtkWidget *g, JsonObject *product, const std::string &deviceName, bool canIdentify, bool bridged)
{
    GtkWidget *row = adw_action_row_new();
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
    const std::string pname = jstr(product, "name");
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), pname.empty() ? "Unidentified device" : pname.c_str());
    adw_action_row_set_subtitle(ADW_ACTION_ROW(row), deviceName.c_str());
    GtkWidget *art = cover(jstr(product, "lineArt"), 56, CoverShape::Square, "audio-speakers-symbolic");
    adw_action_row_add_prefix(ADW_ACTION_ROW(row), art);
    if (canIdentify) {
        GtkWidget *b = gtk_button_new_with_label(pname.empty() ? "Identify this device" : "Not your device?");
        addClasses(b, {"flat"});
        gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
        gtk_widget_set_name(b, bridged ? "devicesetup-identify-bridged" : "devicesetup-identify");
        onClick(b, [bridged] { openDevicePicker(bridged); });
        adw_action_row_add_suffix(ADW_ACTION_ROW(row), b);
    }
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
}

std::string nodeKey(JsonNode *n) { return n ? jsonText(n) : "null"; }

// One field of setup.device.fields (kind switch | choice | number | sources).
void fieldRow(GtkWidget *g, JsonObject *f)
{
    const std::string key = jstr(f, "key"), kind = jstr(f, "kind"), lbl = jstr(f, "label"), help = jstr(f, "help");
    const std::string wname = "devicesetup-" + key;
    if (kind == "switch") {
        GtkWidget *row = adw_switch_row_new();
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), lbl.c_str());
        if (!help.empty())
            adw_action_row_set_subtitle(ADW_ACTION_ROW(row), esc(help).c_str());
        adw_switch_row_set_active(ADW_SWITCH_ROW(row), jbool(f, "value"));
        gtk_widget_set_sensitive(row, !jbool(f, "locked"));
        gtk_widget_set_name(row, wname.c_str());
        on(row, "notify::active", [row, key] { S().call("zoneSetupSet", J{{"field", key}, {"value", bool(adw_switch_row_get_active(ADW_SWITCH_ROW(row)))}}); });
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
    } else if (kind == "choice") {
        GtkWidget *row = adw_combo_row_new();
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), lbl.c_str());
        if (!help.empty()) {
            adw_action_row_set_subtitle(ADW_ACTION_ROW(row), esc(help).c_str());
            adw_action_row_set_subtitle_lines(ADW_ACTION_ROW(row), 0);
        }
        GtkStringList *sl = gtk_string_list_new(nullptr);
        JsonArray *opts = jarr(f, "options");
        const std::string cur = nodeKey(jmember(f, "value"));
        guint sel = GTK_INVALID_LIST_POSITION;
        auto values = std::make_shared<std::vector<Jv>>();
        for (guint i = 0; i < jlen(opts); ++i) {
            JsonObject *o = jat(opts, i);
            gtk_string_list_append(sl, jstr(o, "label").c_str());
            JsonNode *v = jmember(o, "value");
            values->push_back(v ? Jv(json_node_copy(v)) : nullJv());
            if (nodeKey(v) == cur)
                sel = i;
        }
        adw_combo_row_set_model(ADW_COMBO_ROW(row), G_LIST_MODEL(sl));
        g_object_unref(sl);
        if (sel != GTK_INVALID_LIST_POSITION)
            adw_combo_row_set_selected(ADW_COMBO_ROW(row), sel);
        gtk_widget_set_sensitive(row, !jbool(f, "locked"));
        gtk_widget_set_name(row, wname.c_str());
        on(row, "notify::selected", [row, key, values] {
            const guint s = adw_combo_row_get_selected(ADW_COMBO_ROW(row));
            if (s < values->size())
                S().call("zoneSetupSet", J{{"field", key}, {"value", (*values)[s]}});
        });
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
    } else if (kind == "number") {
        GtkWidget *row = adw_entry_row_new();
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
        const std::string ph = jstr(f, "placeholder");
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), (lbl + (ph.empty() ? "" : " (" + ph + ")")).c_str());
        gtk_editable_set_text(GTK_EDITABLE(row), jmember(f, "value") ? jstr(f, "value").c_str() : "");
        adw_entry_row_set_show_apply_button(ADW_ENTRY_ROW(row), TRUE);
        adw_entry_row_set_input_purpose(ADW_ENTRY_ROW(row), GTK_INPUT_PURPOSE_NUMBER);
        gtk_widget_set_name(row, wname.c_str());
        on(row, "apply", [row, key] {
            const std::string t = gtk_editable_get_text(GTK_EDITABLE(row));
            char *end = nullptr;
            const double v = g_ascii_strtod(t.c_str(), &end);
            S().call("zoneSetupSet", J{{"field", key}, {"value", t.empty() || end == t.c_str() ? nullJv() : Jv(v)}});
        });
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
    } else if (kind == "sources") {
        // External source controls: the set ones (each removable) and "Add external source control" (ZN-62, ZN-91)
        GtkWidget *ex = adw_expander_row_new();
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(ex), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(ex), lbl.c_str());
        adw_expander_row_set_expanded(ADW_EXPANDER_ROW(ex), TRUE);
        gtk_widget_set_name(ex, wname.c_str());
        JsonArray *set = jarr(f, "value");
        JsonArray *opts = jarr(f, "options");
        std::vector<std::string> cur;
        for (guint i = 0; i < jlen(set); ++i)
            cur.push_back(jstrAt(set, i));
        auto labelOf = [opts](const std::string &v) {
            for (guint i = 0; i < jlen(opts); ++i)
                if (jstr(jat(opts, i), "value") == v)
                    return jstr(jat(opts, i), "label");
            return v;
        };
        for (const std::string &v : cur) {
            GtkWidget *r = adw_action_row_new();
            adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(r), FALSE);
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(r), labelOf(v).c_str());
            GtkWidget *rm = iconButton("window-close-symbolic", "Remove", {"flat", "circular"});
            gtk_widget_set_valign(rm, GTK_ALIGN_CENTER);
            gtk_widget_set_name(rm, ("devicesetup-source-remove-" + v).c_str());
            onClick(rm, [key, cur, v] {
                std::vector<std::string> next;
                for (const auto &c : cur)
                    if (c != v)
                        next.push_back(c);
                S().call("zoneSetupSet", J{{"field", key}, {"value", Jv::strings(next)}});
            });
            adw_action_row_add_suffix(ADW_ACTION_ROW(r), rm);
            adw_expander_row_add_row(ADW_EXPANDER_ROW(ex), r);
        }
        GtkWidget *add = gtk_menu_button_new();
        gtk_menu_button_set_label(GTK_MENU_BUTTON(add), jstr(f, "addLabel").empty() ? "Add external source control" : jstr(f, "addLabel").c_str());
        addClasses(add, {"flat"});
        gtk_widget_set_name(add, "devicesetup-source-add");
        GtkWidget *pop = gtk_popover_new();
        GtkWidget *pbox = vbox(sp::xs);
        setMargins(pbox, sp::xs);
        int offered = 0;
        for (guint i = 0; i < jlen(opts); ++i) {
            const std::string v = jstr(jat(opts, i), "value");
            if (std::find(cur.begin(), cur.end(), v) != cur.end())
                continue;
            ++offered;
            GtkWidget *b = gtk_button_new_with_label(jstr(jat(opts, i), "label").c_str());
            addClasses(b, {"flat"});
            gtk_widget_set_name(b, ("devicesetup-source-" + v).c_str());
            onClick(b, [pop, key, cur, v] {
                gtk_popover_popdown(GTK_POPOVER(pop));
                std::vector<std::string> next = cur;
                next.push_back(v);
                S().call("zoneSetupSet", J{{"field", key}, {"value", Jv::strings(next)}});
            });
            gtk_box_append(GTK_BOX(pbox), b);
        }
        gtk_popover_set_child(GTK_POPOVER(pop), pbox);
        gtk_menu_button_set_popover(GTK_MENU_BUTTON(add), pop);
        gtk_widget_set_sensitive(add, offered > 0);
        GtkWidget *addRow = adw_action_row_new();
        adw_action_row_add_suffix(ADW_ACTION_ROW(addRow), add);
        adw_expander_row_add_row(ADW_EXPANDER_ROW(ex), addRow);
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), ex);
    }
}

void devRender(DevSetup *d)
{
    JsonObject *setup = setupObj();
    if (!mine(d, setup) || !jbool(setup, "loaded")) {
        const bool err = mine(d, setup) && !jstr(setup, "error").empty();
        adw_view_stack_set_visible_child_name(ADW_VIEW_STACK(d->stack), err ? "failed" : "loading");
        if (err)
            adw_status_page_set_description(ADW_STATUS_PAGE(d->failed), esc(jstr(setup, "error")).c_str());
        gtk_widget_set_sensitive(d->save, FALSE);
        gtk_widget_set_sensitive(d->defaults, FALSE);
        return;
    }
    adw_view_stack_set_visible_child_name(ADW_VIEW_STACK(d->stack), "form");
    gtk_widget_set_sensitive(d->save, jbool(setup, "hasUnsavedChanges"));
    gtk_widget_set_sensitive(d->defaults, TRUE);
    JsonObject *dev = jobj(setup, "device");
    const std::string sig = jsonText(json_object_get_member(setup, "device")) + (d->advanced ? "A" : "a");
    if (sig == d->lastFields)
        return;
    d->lastFields = sig;
    for (GtkWidget *g : d->groups)
        adw_preferences_page_remove(ADW_PREFERENCES_PAGE(d->page), ADW_PREFERENCES_GROUP(g));
    d->groups.clear();

    GtkWidget *head = addGroup(d, jbool(dev, "supportsBridgedProduct") ? "Bridge device" : "Audio device");
    productRow(head, jobj(dev, "product"), jstr(dev, "deviceName"), jbool(dev, "supportsProduct"), false);
    if (jbool(dev, "supportsBridgedProduct")) {
        GtkWidget *bg = addGroup(d, "Audio device");
        productRow(bg, jobj(dev, "bridgedProduct"), jstr(dev, "bridgedDeviceName"), true, true);
    }
    if (jbool(dev, "supportsIsPrivate") && ![&] {
            JsonArray *fs = jarr(dev, "fields");
            for (guint i = 0; i < jlen(fs); ++i)
                if (jstr(jat(fs, i), "key") == "isPrivate")
                    return true;
            return false;
        }()) {
        // older loomd: the private switch outside fields
        GtkWidget *pg = addGroup(d);
        J f{{"key", "isPrivate"}, {"kind", "switch"}, {"label", "Private zone"},
            {"help", "Private zones can only be controlled from the machine where the audio hardware resides. They do not participate in grouped playback."},
            {"value", jbool(dev, "isPrivate")}};
        fieldRow(pg, f.obj());
    }
    JsonArray *fields = jarr(dev, "fields");
    GtkWidget *main = nullptr, *adv = nullptr;
    bool anyAdvanced = false;
    for (guint i = 0; i < jlen(fields); ++i) {
        JsonObject *f = jat(fields, i);
        if (jbool(f, "advanced")) {
            anyAdvanced = true;
            continue;
        }
        if (!main)
            main = addGroup(d);
        fieldRow(main, f);
    }
    if (anyAdvanced) {
        GtkWidget *tg = addGroup(d);
        GtkWidget *toggle = gtk_button_new();
        GtkWidget *c = adw_button_content_new();
        adw_button_content_set_label(ADW_BUTTON_CONTENT(c), d->advanced ? "Hide advanced" : "Show advanced");
        adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(c), d->advanced ? "pan-up-symbolic" : "pan-down-symbolic");
        gtk_button_set_child(GTK_BUTTON(toggle), c);
        addClasses(toggle, {"flat"});
        gtk_widget_set_halign(toggle, GTK_ALIGN_START);
        gtk_widget_set_name(toggle, "devicesetup-advanced");
        onClick(toggle, [d] {
            d->advanced = !d->advanced;
            g_idle_add_once(+[](gpointer p) { devRender(static_cast<DevSetup *>(p)); }, d);
        });
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(tg), toggle);
        if (d->advanced) {
            for (guint i = 0; i < jlen(fields); ++i) {
                JsonObject *f = jat(fields, i);
                if (!jbool(f, "advanced"))
                    continue;
                if (!adv)
                    adv = addGroup(d);
                fieldRow(adv, f);
            }
        }
    }
}

void openDevSetup(const std::string &endpoint, const std::string &deviceOid)
{
    auto *d = new DevSetup;
    d->endpoint = endpoint;
    d->deviceOid = deviceOid;
    if (!deviceOid.empty())
        S().call("zoneSetupBeginDevice", J{{"oid", deviceOid}});
    else
        S().call("zoneSetupBegin", J{{"endpoint", endpoint}, {"kind", "device"}});
    d->dlg = adw_dialog_new();
    adw_dialog_set_title(d->dlg, "Device setup");
    adw_dialog_set_content_width(d->dlg, 500);
    adw_dialog_set_content_height(d->dlg, 680);
    GtkWidget *tv = adw_toolbar_view_new();
    GtkWidget *hb = adw_header_bar_new();
    adw_header_bar_set_show_start_title_buttons(ADW_HEADER_BAR(hb), FALSE);
    adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(hb), FALSE);
    GtkWidget *cancel = gtk_button_new_with_label("Cancel");
    gtk_widget_set_name(cancel, "devicesetup-cancel");
    adw_header_bar_pack_start(ADW_HEADER_BAR(hb), cancel);
    d->save = gtk_button_new_with_label("Save");
    addClasses(d->save, {"suggested-action"});
    gtk_widget_set_name(d->save, "devicesetup-save");
    adw_header_bar_pack_end(ADW_HEADER_BAR(hb), d->save);
    d->defaults = gtk_button_new_with_label("Load defaults");
    gtk_widget_set_name(d->defaults, "devicesetup-defaults");
    adw_header_bar_pack_end(ADW_HEADER_BAR(hb), d->defaults);
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hb);
    d->stack = adw_view_stack_new();
    d->page = adw_preferences_page_new();
    d->failed = statusPage("dialog-warning-symbolic", "Roon couldn't open this.", "Close it and try again.");
    adw_view_stack_add_named(ADW_VIEW_STACK(d->stack), spinnerPage(), "loading");
    adw_view_stack_add_named(ADW_VIEW_STACK(d->stack), d->failed, "failed");
    adw_view_stack_add_named(ADW_VIEW_STACK(d->stack), d->page, "form");
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), d->stack);
    adw_dialog_set_child(d->dlg, tv);
    onClick(cancel, [d] { adw_dialog_close(d->dlg); });
    onClick(d->defaults, [] { S().call("zoneSetupRestoreDefaults"); });
    onClick(d->save, [d] {
        S().call("zoneSetupSave");
        d->saved = true;
        adw_dialog_close(d->dlg);
    });
    S().watch(d->stack, "zoneSetup", [d] { devRender(d); });
    on(d->dlg, "closed", [d] {
        if (!d->saved)
            S().call("zoneSetupCancel");
    });
    g_object_set_data_full(G_OBJECT(d->dlg), "devsetup", d, +[](gpointer p) { delete static_cast<DevSetup *>(p); });
    app().present(d->dlg);
}

} // namespace

void openDeviceSetupFor(const std::string &endpointOid) { openDevSetup(endpointOid, {}); }
void openDeviceSetupForDevice(const std::string &deviceOid, const std::string &endpointOid) { openDevSetup(endpointOid, deviceOid); }

// ============================================================================================
// dialog_device_picker
// ============================================================================================
namespace {
struct Picker {
    bool bridged = false;
    std::string enableOid, deviceName, filter, vendor, vendorName;
    AdwDialog *dlg = nullptr;
    GtkWidget *content = nullptr, *back = nullptr;
    guint timer = 0;
};

void ask(Picker *p)
{
    J base;
    if (p->bridged)
        base.set("bridged", true);
    if (!p->vendor.empty()) {
        J a = base;
        a.set("vendor", p->vendor);
        S().call("zoneSetupProducts", a);
        return;
    }
    J v = base, pr = base;
    if (!p->filter.empty()) {
        v.set("filter", p->filter);
        pr.set("filter", p->filter);
    } else {
        // "Possible matches": the products the Core detects for this audio device
        const std::string dev = !p->enableOid.empty() ? p->enableOid : jstr(deviceObj(), "deviceOid");
        if (!dev.empty())
            pr.set("device", dev);
    }
    S().call("zoneSetupVendors", v);
    S().call("zoneSetupProducts", pr);
}

void pick(Picker *p, const Jv &product)
{
    if (!p->enableOid.empty())
        S().call("enableAudioDeviceAs", J{{"oid", p->enableOid}, {"product", product}});
    else
        S().call(p->bridged ? "zoneSetupIdentifyBridged" : "zoneSetupIdentify", J{{"product", product}});
    adw_dialog_close(p->dlg);
}

void pickerRender(Picker *p)
{
    clearChildren(p->content);
    gtk_widget_set_visible(p->back, !p->vendor.empty());
    JsonObject *zs = S().propObj("zoneSetup");
    JsonArray *products = jarr(zs, "products");
    JsonArray *vendors = jarr(zs, "vendors");
    if (!p->deviceName.empty() || !jstr(deviceObj(), "deviceName").empty()) {
        GtkWidget *dn = vbox(sp::xs);
        gtk_box_append(GTK_BOX(dn), label("Device name", {"dim-label", "caption-heading"}));
        gtk_box_append(GTK_BOX(dn), label(!p->deviceName.empty() ? p->deviceName : p->bridged ? jstr(deviceObj(), "bridgedDeviceName") : jstr(deviceObj(), "deviceName"), {"heading"}));
        gtk_box_append(GTK_BOX(p->content), dn);
    }
    // "Current device" with Clear (only when one is set, not in the enable flow)
    JsonObject *cur = jobj(deviceObj(), p->bridged ? "bridgedProduct" : "product");
    if (p->enableOid.empty() && !jstr(cur, "name").empty()) {
        GtkWidget *row = hbox(sp::s);
        gtk_box_append(GTK_BOX(row), cover(jstr(cur, "lineArt"), 40, CoverShape::Square, "audio-speakers-symbolic"));
        GtkWidget *t = vbox(0);
        gtk_widget_set_hexpand(t, TRUE);
        gtk_box_append(GTK_BOX(t), label("Current device", {"dim-label", "caption-heading"}));
        gtk_box_append(GTK_BOX(t), label(jstr(cur, "name"), {}));
        gtk_box_append(GTK_BOX(row), t);
        GtkWidget *clear = gtk_button_new_with_label("Clear");
        addClasses(clear, {"flat"});
        gtk_widget_set_valign(clear, GTK_ALIGN_CENTER);
        gtk_widget_set_name(clear, "picker-clear");
        onClick(clear, [p] { pick(p, nullJv()); });
        gtk_box_append(GTK_BOX(row), clear);
        gtk_box_append(GTK_BOX(p->content), row);
    }
    auto productList = [p](JsonArray *list) {
        GtkWidget *lb = boxedList();
        for (guint i = 0; i < jlen(list); ++i) {
            JsonObject *pr = jat(list, i);
            GtkWidget *row = adw_action_row_new();
            adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(pr, "name").c_str());
            adw_action_row_set_subtitle(ADW_ACTION_ROW(row), (jstr(pr, "vendor") + (jbool(pr, "roonReady") ? " · Roon Ready" : jbool(pr, "roonTested") ? " · Roon Tested" : "")).c_str());
            adw_action_row_add_prefix(ADW_ACTION_ROW(row), cover(jstr(pr, "lineArt"), 40, CoverShape::Square, "audio-speakers-symbolic"));
            gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
            const std::string oid = jstr(pr, "oid");
            gtk_widget_set_name(row, ("picker-product-" + oid).c_str());
            setRowActivate(row, [p, oid] { pick(p, Jv(oid)); });
            gtk_list_box_append(GTK_LIST_BOX(lb), row);
        }
        return lb;
    };
    if (!p->vendor.empty()) {
        gtk_box_append(GTK_BOX(p->content), label(p->vendorName, {"title-4"}));
        gtk_box_append(GTK_BOX(p->content), productList(products));
        return;
    }
    if (!p->filter.empty())
        gtk_box_append(GTK_BOX(p->content), label("Filtered on \"" + p->filter + "\"", {"dim-label"}));
    if (!jlen(products) && !p->filter.empty() && !jlen(vendors)) {
        gtk_box_append(GTK_BOX(p->content), label("No devices found that match \"" + p->filter + "\"", {"heading"}));
        GtkWidget *reset = gtk_button_new_with_label("Reset filter");
        addClasses(reset, {"pill"});
        gtk_widget_set_halign(reset, GTK_ALIGN_START);
        gtk_widget_set_name(reset, "picker-reset");
        onClick(reset, [p] {
            p->filter.clear();
            if (auto *e = static_cast<GtkWidget *>(g_object_get_data(G_OBJECT(p->dlg), "search")))
                gtk_editable_set_text(GTK_EDITABLE(e), "");
            ask(p);
        });
        gtk_box_append(GTK_BOX(p->content), reset);
    } else if (jlen(products)) {
        gtk_box_append(GTK_BOX(p->content), label(p->filter.empty() ? "Possible matches" : "Devices", {"heading"}));
        gtk_box_append(GTK_BOX(p->content), productList(products));
    }
    if (!p->enableOid.empty()) {
        GtkWidget *none = gtk_button_new_with_label("My device isn't here");
        addClasses(none, {"pill"});
        gtk_widget_set_halign(none, GTK_ALIGN_START);
        gtk_widget_set_name(none, "picker-none");
        onClick(none, [p] { pick(p, nullJv()); });
        gtk_box_append(GTK_BOX(p->content), none);
    }
    if (jlen(vendors)) {
        gtk_box_append(GTK_BOX(p->content), label("All manufacturers", {"heading"}));
        GtkWidget *fb = gtk_flow_box_new();
        gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(fb), GTK_SELECTION_NONE);
        gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(fb), TRUE);
        gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(fb), 2);
        gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(fb), 4);
        gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(fb), sp::s);
        gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(fb), sp::s);
        for (guint i = 0; i < jlen(vendors); ++i) {
            JsonObject *v = jat(vendors, i);
            GtkWidget *b = gtk_button_new();
            GtkWidget *bx = vbox(sp::xs);
            if (!jstr(v, "image").empty())
                gtk_box_append(GTK_BOX(bx), cover(jstr(v, "image"), 64, CoverShape::Square, "applications-engineering-symbolic"));
            GtkWidget *n = label(jstr(v, "name"), {"caption"}, 0.5f);
            gtk_label_set_ellipsize(GTK_LABEL(n), PANGO_ELLIPSIZE_END);
            gtk_box_append(GTK_BOX(bx), n);
            gtk_button_set_child(GTK_BUTTON(b), bx);
            addClasses(b, {"flat"});
            const std::string oid = jstr(v, "oid"), name = jstr(v, "name");
            gtk_widget_set_name(b, ("picker-vendor-" + oid).c_str());
            onClick(b, [p, oid, name] {
                p->vendor = oid;
                p->vendorName = name;
                ask(p);
                pickerRender(p);
            });
            flowAppend(fb, b);
        }
        gtk_box_append(GTK_BOX(p->content), fb);
    }
}
} // namespace

void openDevicePicker(bool bridged, const std::string &enableDeviceOid, const std::string &deviceName)
{
    auto *p = new Picker;
    p->bridged = bridged;
    p->enableOid = enableDeviceOid;
    p->deviceName = deviceName;
    p->dlg = adw_dialog_new();
    const bool enable = !enableDeviceOid.empty();
    adw_dialog_set_title(p->dlg, enable ? "Enable this device" : "Find your device");
    adw_dialog_set_content_width(p->dlg, 520);
    adw_dialog_set_content_height(p->dlg, 680);
    GtkWidget *tv = adw_toolbar_view_new();
    GtkWidget *hb = adw_header_bar_new();
    p->back = iconButton("go-previous-symbolic", "All manufacturers", {"flat"});
    gtk_widget_set_name(p->back, "picker-back");
    adw_header_bar_pack_start(ADW_HEADER_BAR(hb), p->back);
    onClick(p->back, [p] {
        p->vendor.clear();
        ask(p);
        pickerRender(p);
    });
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hb);
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    GtkWidget *clamp = adw_clamp_new();
    GtkWidget *body = vbox(sp::m);
    setMargins(body, sp::m, sp::l, sp::xl, sp::l);
    GtkWidget *intro = label(enable ? "To finish enabling this device, choose your product below so that Roon can use the proper artwork and audio settings for your setup."
                                    : "By selecting your device Roon can use the proper artwork and audio settings for your setup.", {"dim-label"});
    gtk_label_set_wrap(GTK_LABEL(intro), TRUE);
    gtk_box_append(GTK_BOX(body), intro);
    GtkWidget *search = gtk_search_entry_new();
    gtk_search_entry_set_placeholder_text(GTK_SEARCH_ENTRY(search), "Search by model name or manufacturer");
    gtk_widget_set_name(search, "picker-search");
    g_object_set_data(G_OBJECT(p->dlg), "search", search);
    gtk_box_append(GTK_BOX(body), search);
    p->content = vbox(sp::m);
    gtk_box_append(GTK_BOX(body), p->content);
    adw_clamp_set_child(ADW_CLAMP(clamp), body);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), clamp);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), sw);
    adw_dialog_set_child(p->dlg, tv);
    on(search, "search-changed", [p, search] {
        p->filter = gtk_editable_get_text(GTK_EDITABLE(search));
        p->vendor.clear();
        ask(p);
    });
    S().watch(p->content, "zoneSetup", [p] { pickerRender(p); });
    g_object_set_data_full(G_OBJECT(p->dlg), "picker", p, +[](gpointer d) { delete static_cast<Picker *>(d); });
    ask(p);
    app().present(p->dlg);
}

// ============================================================================================
// menu_audiodevice_info
// ============================================================================================
JsonObject *audioDeviceByOid(const std::string &oid)
{
    if (oid.empty())
        return nullptr;
    JsonArray *hosts = S().propArr("audioDevices");
    for (guint h = 0; h < jlen(hosts); ++h) {
        JsonArray *devs = jarr(jat(hosts, h), "devices");
        for (guint i = 0; i < jlen(devs); ++i)
            if (jstr(jat(devs, i), "oid") == oid || jstr(jat(devs, i), "endpointOid") == oid)
                return jat(devs, i);
    }
    return nullptr;
}

void openDeviceInfo(JsonObject *device)
{
    if (!device)
        return;
    JsonObject *info = jobj(device, "deviceInfo");
    AdwDialog *dlg = adw_dialog_new();
    adw_dialog_set_title(dlg, jstr(device, "name").c_str());
    adw_dialog_set_content_width(dlg, 400);
    GtkWidget *tv = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
    GtkWidget *page = adw_preferences_page_new();
    GtkWidget *g = adw_preferences_group_new();
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g));
    const std::string type = jstr(device, "deviceType");
    const bool songcast = type.find("Songcast") != std::string::npos || jstr(device, "kind") == "Linn";
    const bool devialet = type.find("Devialet") != std::string::npos;
    auto line = [g](const char *title, const std::string &value) {
        if (value.empty())
            return;
        GtkWidget *row = adw_action_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), title);
        adw_action_row_set_subtitle(ADW_ACTION_ROW(row), esc(value).c_str());
        adw_action_row_set_subtitle_selectable(ADW_ACTION_ROW(row), TRUE);
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
    };
    if (songcast)
        line("Serial number", jstr(info, "serial"));
    if (!songcast && !devialet)
        line("Version", jstr(info, "version"));
    line("RAAT SDK version", jstr(info, "raatVersion"));
    if (songcast) {
        line("Vendor", jstr(info, "vendor"));
        line("Model", jstr(info, "model"));
        line("Software version", jstr(info, "softwareVersion"));
        line("Room name", jstr(info, "roomName"));
    }
    if (devialet) {
        if (jbool(info, "firmwareUpdateRecommended"))
            line("Firmware", jstr(info, "firmwareText").empty() ? "Please update your Expert to the latest firmware version available from Devialet." : jstr(info, "firmwareText"));
        if (!jstr(info, "networkText").empty())
            line("Network info", jstr(info, "networkText") + (jstr(info, "signalText").empty() ? "" : "\n" + jstr(info, "signalText")));
    }
    const std::string url = jstr(info, "configUrl");
    if (!url.empty()) {
        GtkWidget *row = adw_action_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), "Configure device");
        adw_action_row_add_suffix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name("adw-external-link-symbolic"));
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
        gtk_widget_set_name(row, "deviceinfo-configure");
        on(row, "activated", [url] { app().openUri(url); });
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
    }
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), page);
    adw_dialog_set_child(dlg, tv);
    app().present(dlg);
}

namespace {
const bool kShotHooks = [] {
    auto &h = pageShotHooks();
    h["devicesetup"] = [] { openDeviceSetupFor(jstr(jat(jarr(S().propObj("zoneSetup"), "endpoints"), 0), "oid")); return (GtkWidget *)nullptr; };
    h["devicepicker"] = [] { openDevicePicker(false); return (GtkWidget *)nullptr; };
    h["deviceenable"] = [] { openDevicePicker(false, "39788", "HD-Audio Generic MI 0"); return (GtkWidget *)nullptr; };
    return true;
}();
} // namespace

} // namespace loom::gtk
