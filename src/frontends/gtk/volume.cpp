// Roon's volume popup (popup_zone_volume, popups.broo:1825) and the volume OSD (volume_feedback_panel): the zone's
// buttons (standby, Sleep timer, Display zone, MUSE, Transfer zone, Zone settings), one row per endpoint by its control
// type (slider with hard and soft limits, + and - that repeat while held, incremental, fixed or unavailable), the
// grouped zone's endpoint names, Mute all, the volume limits nag and its tip.
#include "zones.h"
#include "arc.h"
#include "spacing.h"

#include "app.h"
#include "muse.h"
#include "player.h"
#include "widgets.h"

#include <adwaita.h>

#include <algorithm>
#include <cmath>
#include <memory>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

bool hasSlider(JsonObject *o)
{
    const std::string t = jstr(o, "controlType");
    if (t.empty())
        return jbool(o, "hasVolume");
    return t == "Other" || t == "Meridian" || t == "DigitalAttenuationDb" || t == "HiddenNumber";
}

std::string levelText(JsonObject *o, double v)
{
    const std::string t = jstr(o, "controlType");
    if (t == "HiddenNumber")
        return {};
    char buf[32];
    if (t == "DigitalAttenuationDb" || jstr(o, "volumeType") == "db")
        g_snprintf(buf, sizeof buf, "%g dB", std::round(v * 10) / 10);
    else
        g_snprintf(buf, sizeof buf, "%g", std::round(v * 10) / 10);
    return buf;
}

double hardMin(JsonObject *o) { return jhas(o, "hardMin") && jnum(o, "hardMax") > jnum(o, "hardMin") ? jnum(o, "hardMin") : jnum(o, "min"); }
double hardMax(JsonObject *o) { return jhas(o, "hardMax") && jnum(o, "hardMax") > jnum(o, "hardMin") ? jnum(o, "hardMax") : jnum(o, "max", 100); }
// The comfort limit when it is below the hard maximum (else none).
double softLimit(JsonObject *o)
{
    const double s = jnum(o, "softLimit", hardMax(o));
    return s > hardMin(o) && s < hardMax(o) ? s : hardMax(o);
}

// + and -: one step now, then repeating while held (Roon's add_timer_repeating).
struct Repeat {
    std::string output, dir;
    guint timer = 0, delay = 0;
};
void stepOnce(Repeat *r)
{
    JsonObject *o = nullptr;
    JsonArray *outs = jarr(S().currentZone(), "outputs");
    for (guint i = 0; i < jlen(outs); ++i)
        if (jstr(jat(outs, i), "id") == r->output)
            o = jat(outs, i);
    // under the comfort limit the + stops there; at or above it the + goes on to the hard limit
    const bool soft = r->dir == "up" && o && jnum(o, "volume") < softLimit(o) && softLimit(o) < hardMax(o);
    S().call("volumeStep", J{{"output", r->output}, {"dir", r->dir}, {"limit", soft ? "softlimit" : "hardlimit"}});
}
GtkWidget *stepButton(const std::string &output, const std::string &dir, std::function<void()> pressed = {})
{
    GtkWidget *b = iconButton(dir == "up" ? "list-add-symbolic" : "list-remove-symbolic", dir == "up" ? "Volume up (Ctrl+Up)" : "Volume down (Ctrl+Down)", {"flat", "circular"});
    gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
    gtk_widget_set_name(b, ("volume-" + dir + "-" + output).c_str());
    auto *r = new Repeat{output, dir};
    g_object_set_data_full(G_OBJECT(b), "repeat", r, +[](gpointer p) {
        auto *r = static_cast<Repeat *>(p);
        if (r->timer)
            g_source_remove(r->timer);
        if (r->delay)
            g_source_remove(r->delay);
        delete r;
    });
    GtkGesture *press = gtk_gesture_click_new();
    gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(press), GTK_PHASE_CAPTURE);
    auto *pf = new std::function<void()>(std::move(pressed));
    g_object_set_data_full(G_OBJECT(b), "pressed-fn", pf, +[](gpointer p) { delete static_cast<std::function<void()> *>(p); });
    g_object_set_data(G_OBJECT(press), "pf", pf);
    g_signal_connect(press, "pressed", cb(+[](GtkGestureClick *g, int, double, double, gpointer ud) {
        auto *r = static_cast<Repeat *>(ud);
        gtk_gesture_set_state(GTK_GESTURE(g), GTK_EVENT_SEQUENCE_CLAIMED);   // the press steps; no "clicked" after it
        stepOnce(r);
        if (auto *f = static_cast<std::function<void()> *>(g_object_get_data(G_OBJECT(g), "pf")); f && *f)
            (*f)();
        if (r->delay)
            g_source_remove(r->delay);
        r->delay = g_timeout_add(400, +[](gpointer ud) -> gboolean {
            auto *r = static_cast<Repeat *>(ud);
            r->delay = 0;
            r->timer = g_timeout_add(120, +[](gpointer ud) -> gboolean {
                stepOnce(static_cast<Repeat *>(ud));
                return G_SOURCE_CONTINUE;
            }, r);
            return G_SOURCE_REMOVE;
        }, r);
    }), r);
    auto stop = +[](GtkGesture *, gpointer ud) {
        auto *r = static_cast<Repeat *>(ud);
        if (r->delay)
            g_source_remove(r->delay), r->delay = 0;
        if (r->timer)
            g_source_remove(r->timer), r->timer = 0;
    };
    g_signal_connect(press, "released", cb(+[](GtkGestureClick *g, int, double, double, gpointer ud) {
        auto *r = static_cast<Repeat *>(ud);
        (void)g;
        if (r->delay)
            g_source_remove(r->delay), r->delay = 0;
        if (r->timer)
            g_source_remove(r->timer), r->timer = 0;
    }), r);
    g_signal_connect(press, "cancel", cb(stop), r);
    gtk_widget_add_controller(b, GTK_EVENT_CONTROLLER(press));
    // keyboard (Enter / Space): one step
    g_signal_connect(b, "clicked", cb(+[](GtkButton *, gpointer ud) { stepOnce(static_cast<Repeat *>(ud)); }), r);
    return b;
}

// While a slider is dragged the popup must not rebuild under the pointer (player.cpp reads "vol-busy-until").
void markBusy(GtkWidget *pop)
{
    g_object_set_data_full(G_OBJECT(pop), "vol-busy-until", new gint64(g_get_monotonic_time() + 800000), +[](gpointer p) { delete static_cast<gint64 *>(p); });
}

struct VolCtx {
    std::string oid;
    GtkWidget *val, *pop;
    JsonObject *o;
    guint timer = 0;
    double pending = 0, startValue = 0;
    bool pastSoft = false;
};

GtkWidget *sliderRow(JsonObject *o, GtkWidget *pop)
{
    const std::string oid = jstr(o, "id");
    const double lo = hardMin(o), hi = hardMax(o), soft = softLimit(o);
    GtkWidget *col = vbox(0);
    GtkWidget *row = hbox(sp::toolbar);
    GtkWidget *mute = iconButton(jbool(o, "muted") ? "audio-volume-muted-symbolic" : "audio-volume-high-symbolic", jbool(o, "muted") ? "Unmute" : "Mute", {"flat", "circular"});
    gtk_widget_set_valign(mute, GTK_ALIGN_CENTER);
    gtk_widget_set_name(mute, ("volume-mute-" + oid).c_str());
    onClick(mute, [oid] { S().call("mute", J{{"output", oid}}); });
    gtk_box_append(GTK_BOX(row), mute);
    gtk_box_append(GTK_BOX(row), stepButton(oid, "down"));
    GtkWidget *scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, lo, std::max(lo + 1, hi), std::max(0.5, jnum(o, "step", 1)));
    gtk_scale_set_draw_value(GTK_SCALE(scale), FALSE);
    gtk_range_set_value(GTK_RANGE(scale), jnum(o, "volume"));
    gtk_widget_set_hexpand(scale, TRUE);
    gtk_widget_set_size_request(scale, 160, -1);
    gtk_widget_set_name(scale, ("volume-slider-" + oid).c_str());
    if (soft < hi) {
        gtk_scale_add_mark(GTK_SCALE(scale), soft, GTK_POS_TOP, nullptr);
        gtk_widget_add_css_class(scale, "soft-limited");
        gtk_widget_set_tooltip_text(scale, ("Comfort limit " + levelText(o, soft)).c_str());
    }
    if (jbool(o, "muted"))
        gtk_widget_add_css_class(scale, "muted");   // style.cpp: drawn grey while muted
    gtk_box_append(GTK_BOX(row), scale);
    gtk_box_append(GTK_BOX(row), stepButton(oid, "up"));
    GtkWidget *val = label(levelText(o, jnum(o, "volume")), {"numeric"}, 1.0f);
    gtk_widget_set_size_request(val, 56, -1);
    gtk_box_append(GTK_BOX(row), val);
    gtk_box_append(GTK_BOX(col), row);
    // the hard limits under the ends of the slider
    if (jstr(o, "controlType") != "HiddenNumber") {
        GtkWidget *ends = hbox(0);
        GtkWidget *l = label(levelText(o, lo), {"dim-label", "caption", "numeric"});
        GtkWidget *r = label(levelText(o, hi), {"dim-label", "caption", "numeric"}, 1.0f);
        gtk_widget_set_hexpand(r, TRUE);
        gtk_box_append(GTK_BOX(ends), l);
        gtk_box_append(GTK_BOX(ends), r);
        setMargins(ends, 0, 100, 0, 84);
        gtk_box_append(GTK_BOX(col), ends);
    }
    auto *ctx = new VolCtx{oid, val, pop, json_object_ref(o)};
    g_object_set_data_full(G_OBJECT(scale), "ctx", ctx, +[](gpointer p) {
        auto *c = static_cast<VolCtx *>(p);
        if (c->timer)
            g_source_remove(c->timer);
        json_object_unref(c->o);
        delete c;
    });
    // a drag that starts below the comfort limit stops there until the pointer is let go (Roon's is_at_soft_limit)
    GtkGesture *press = gtk_gesture_click_new();
    gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(press), GTK_PHASE_CAPTURE);
    g_signal_connect(press, "pressed", cb(+[](GtkGestureClick *, int, double, double, gpointer ud) {
        auto *c = static_cast<VolCtx *>(ud);
        c->startValue = jnum(c->o, "volume");
        c->pastSoft = c->startValue >= softLimit(c->o);
        markBusy(c->pop);
    }), ctx);
    gtk_widget_add_controller(scale, GTK_EVENT_CONTROLLER(press));
    g_signal_connect(scale, "change-value", cb(+[](GtkRange *range, GtkScrollType, double value, gpointer ud) -> gboolean {
        auto *c = static_cast<VolCtx *>(ud);
        const double soft = softLimit(c->o);
        bool held = false;   // held at the comfort limit: the handler places the knob itself
        if (!c->pastSoft && value > soft) {
            value = soft;
            gtk_range_set_value(range, value);
            held = true;
        }
        markBusy(c->pop);
        c->pending = std::clamp(value, hardMin(c->o), hardMax(c->o));
        gtk_label_set_text(GTK_LABEL(c->val), levelText(c->o, c->pending).c_str());
        if (!c->timer)
            c->timer = g_timeout_add(120, +[](gpointer ud) -> gboolean {
                auto *c = static_cast<VolCtx *>(ud);
                c->timer = 0;
                S().call("volume", J{{"output", c->oid}, {"value", c->pending}});
                return G_SOURCE_REMOVE;
            }, c);
        return held ? TRUE : FALSE;   // otherwise the knob follows the drag
    }), ctx);
    return col;
}

// Incremental control: mute, the hint "Volume up" / "Volume down" / "Toggle mute" for a moment after a press, + and -.
GtkWidget *incrementalRow(JsonObject *o)
{
    const std::string oid = jstr(o, "id");
    GtkWidget *row = hbox(sp::toolbar);
    GtkWidget *hint = label("", {"dim-label"});
    gtk_widget_set_hexpand(hint, TRUE);
    gtk_widget_set_name(hint, ("volume-hint-" + oid).c_str());
    auto show = [hint](const char *text) {
        gtk_label_set_text(GTK_LABEL(hint), text);
        g_object_ref(hint);
        g_timeout_add_once(1500, +[](gpointer w) {
            gtk_label_set_text(GTK_LABEL(w), "");
            g_object_unref(w);
        }, hint);
    };
    GtkWidget *mute = iconButton("audio-volume-muted-symbolic", "Toggle mute", {"flat", "circular"});
    gtk_widget_set_valign(mute, GTK_ALIGN_CENTER);
    onClick(mute, [oid, show] {
        S().call("mute", J{{"output", oid}});
        show("Toggle mute");
    });
    gtk_box_append(GTK_BOX(row), mute);
    gtk_box_append(GTK_BOX(row), hint);
    gtk_box_append(GTK_BOX(row), stepButton(oid, "down", [show] { show("Volume down"); }));
    gtk_box_append(GTK_BOX(row), stepButton(oid, "up", [show] { show("Volume up"); }));
    return row;
}

GtkWidget *textRow(const char *icon, const char *text)
{
    GtkWidget *row = hbox(sp::s);
    GtkWidget *img = gtk_image_new_from_icon_name(icon);
    gtk_widget_add_css_class(img, "dim-label");
    gtk_box_append(GTK_BOX(row), img);
    GtkWidget *l = label(text, {"dim-label"});
    gtk_widget_set_hexpand(l, TRUE);
    gtk_box_append(GTK_BOX(row), l);
    setMargins(row, sp::s, sp::s, sp::s, sp::m);
    return row;
}

// The nag's tip on the Zone settings button (popup_zone_volume_limits_tip).
void showLimitsTip(GtkWidget *anchor)
{
    GtkWidget *tip = gtk_popover_new();
    GtkWidget *t = label("Set volume limits here", {"heading"});
    setMargins(t, sp::s);
    gtk_popover_set_child(GTK_POPOVER(tip), t);
    gtk_widget_add_css_class(tip, "limits-tip");
    gtk_widget_set_name(tip, "volume-limits-tip");
    gtk_widget_set_parent(tip, anchor);
    on(tip, "closed", [tip] { g_idle_add_once(+[](gpointer w) { gtk_widget_unparent(GTK_WIDGET(w)); }, tip); });
    gtk_popover_popup(GTK_POPOVER(tip));
}

bool nagDismissed()
{
    return g_key_file_get_boolean(app().state, "client", "volumeLimitsNagDismissed", nullptr);
}

} // namespace

void fillVolumePopup(GtkWidget *box, GtkWidget *pop)
{
    clearChildren(box);
    JsonObject *z = S().currentZone();
    JsonArray *outs = jarr(z, "outputs");
    const bool audioInput = hasPrefix(jstr(z, "mode"), "AudioInput");

    // the zone's buttons (Roon's row above the list)
    GtkWidget *head = hbox(sp::toolbar);
    GtkWidget *name = label(arc::active() ? arc::outputName() : jstr(z, "name"), {"heading"});
    gtk_label_set_ellipsize(GTK_LABEL(name), PANGO_ELLIPSIZE_END);
    gtk_widget_set_hexpand(name, TRUE);
    gtk_box_append(GTK_BOX(head), name);
    auto tool = [&](const char *icon, const char *tip, const char *wname, std::function<void()> fn) {
        GtkWidget *b = iconButton(icon, tip, {"flat", "circular"});
        gtk_widget_set_name(b, wname);
        onClick(b, [pop, fn] {
            gtk_popover_popdown(GTK_POPOVER(pop));
            fn();
        });
        gtk_box_append(GTK_BOX(head), b);
        return b;
    };
    // standby: one power button per endpoint that supports it (Roon's toggle_standby)
    for (guint i = 0; i < jlen(outs); ++i) {
        JsonObject *o = jat(outs, i);
        if (!jbool(o, "supportsStandby"))
            continue;
        const std::string oid = jstr(o, "id");
        GtkWidget *b = iconButton("system-shutdown-symbolic", jlen(outs) > 1 ? ("Standby: " + jstr(o, "name")).c_str() : "Standby", {"flat", "circular"});
        gtk_widget_set_name(b, ("volume-standby-" + oid).c_str());
        if (jbool(o, "isStandby"))
            gtk_widget_add_css_class(b, "error");
        onClick(b, [oid] { S().call("standby", J{{"output", oid}}); });
        gtk_box_append(GTK_BOX(head), b);
    }
    JsonObject *zs = S().propObj("zoneSettings");
    const bool zones = S().feature("zones");   // Loom ARC plays on this device: no zone to set up or move to
    if (zones) {
    GtkWidget *sleep = tool(jbool(zs, "sleepOn") ? "night-light-symbolic" : "night-light-disabled-symbolic", "Sleep timer", "volume-sleep", openSleepTimer);
    if (jbool(zs, "sleepOn"))
        gtk_widget_add_css_class(sleep, "accent");
    if (jbool(z, "sleepPendingAtTrackEnd"))
        gtk_widget_add_css_class(sleep, "sleep-badge");
    bool anyDisplay = false;
    JsonArray *ds = S().propArr("displays");
    for (guint i = 0; i < jlen(ds); ++i)
        anyDisplay = anyDisplay || jbool(jat(ds, i), "activeOnCurrent");
    GtkWidget *disp = tool("tv-symbolic", "Display zone", "volume-displays", openDisplays);
    if (anyDisplay)
        gtk_widget_add_css_class(disp, "accent");
    }
    JsonObject *museCfg = jobj(S().propObj("zoneDsp"), "config");
    GtkWidget *muse = tool("multimedia-volume-control-symbolic", "MUSE (Ctrl+/)", "volume-muse", openDsp);
    if (arc::active() ? arc::museOn() : museCfg && !jbool(museCfg, "isBypass"))
        gtk_widget_add_css_class(muse, "accent");
    if (!audioInput && zones) {
        GtkWidget *transfer = tool("send-to-symbolic", "Transfer zone", "volume-transfer", openTransfer);
        gtk_widget_set_sensitive(transfer, jlen(S().propArr("zones")) > 1);
    }
    if (S().feature("audioDevices"))
        tool("audio-card-symbolic", "Device setup", "volume-device-setup", openZoneDeviceSetup);
    GtkWidget *settingsBtn = zones ? tool("emblem-system-symbolic", "Zone settings", "volume-zone-settings", openZoneSettings) : nullptr;
    gtk_box_append(GTK_BOX(box), head);

    // endpoints: the ones with a level first (Roon's sort_endpoints_for_new_volume_control)
    std::vector<JsonObject *> order;
    for (guint i = 0; i < jlen(outs); ++i)
        if (hasSlider(jat(outs, i)))
            order.push_back(jat(outs, i));
    for (guint i = 0; i < jlen(outs); ++i)
        if (!hasSlider(jat(outs, i)))
            order.push_back(jat(outs, i));
    for (JsonObject *o : order) {
        const std::string oid = jstr(o, "id");
        if (jlen(outs) > 1) {
            // a grouped zone names each endpoint, editable (placeholder "Unnamed")
            GtkWidget *e = gtk_entry_new();
            gtk_entry_set_placeholder_text(GTK_ENTRY(e), "Unnamed");
            gtk_editable_set_text(GTK_EDITABLE(e), jstr(o, "endpointName").empty() && !jhas(o, "endpointName") ? jstr(o, "name").c_str() : jstr(o, "endpointName").c_str());
            gtk_widget_add_css_class(e, "flat");
            gtk_widget_set_name(e, ("volume-name-" + oid).c_str());
            on(e, "activate", [e, oid] { S().call("outputRename", J{{"output", oid}, {"name", std::string(gtk_editable_get_text(GTK_EDITABLE(e)))}}); });
            gtk_box_append(GTK_BOX(box), e);
        }
        const std::string type = jstr(o, "controlType");
        if (!jbool(o, "available", true))
            gtk_box_append(GTK_BOX(box), textRow("dialog-warning-symbolic", "Audio device is unavailable"));
        else if (type == "TemporarilyUnavailable")
            gtk_box_append(GTK_BOX(box), textRow("audio-volume-high-symbolic", "Volume control is unavailable"));
        else if (type == "Incremental")
            gtk_box_append(GTK_BOX(box), incrementalRow(o));
        else if (hasSlider(o))
            gtk_box_append(GTK_BOX(box), sliderRow(o, pop));
        else
            gtk_box_append(GTK_BOX(box), textRow("audio-volume-high-symbolic", "Volume control is fixed"));
    }
    if (!jlen(outs))
        gtk_box_append(GTK_BOX(box), label("No zone selected", {"dim-label"}));
    if (jlen(outs) > 1) {
        bool allMuted = true;
        for (guint i = 0; i < jlen(outs); ++i)
            allMuted = allMuted && jbool(jat(outs, i), "muted");
        GtkWidget *all = gtk_button_new_with_label(allMuted ? "UnMute all" : "Mute all");
        addClasses(all, {"flat"});
        gtk_widget_set_name(all, "volume-mute-all");
        gtk_widget_set_halign(all, GTK_ALIGN_START);
        onClick(all, [allMuted] { S().call("muteAll", J{{"on", !allMuted}}); });
        gtk_box_append(GTK_BOX(box), all);
    }
    // "Volume limits ensure your music doesn't get too loud." until some are set (or the nag is dismissed)
    JsonArray *eps = jarr(S().propObj("zoneSetup"), "endpoints");
    for (guint i = 0; i < jlen(eps) && !nagDismissed(); ++i) {
        JsonObject *ep = jat(eps, i);
        const bool untouched = !jmember(ep, "volumeSoftLimit") && jnum(ep, "volumeHardLimitMin", jnum(ep, "minVolume")) <= jnum(ep, "minVolume")
                               && jnum(ep, "volumeHardLimitMax", jnum(ep, "maxVolume")) >= jnum(ep, "maxVolume");
        if (!jbool(ep, "supportsVolumeLimits") || !untouched)
            continue;
        GtkWidget *hint = hbox(sp::s);
        GtkWidget *txt = label("Volume limits ensure your music doesn't get too loud.", {"dim-label", "caption"});
        gtk_label_set_wrap(GTK_LABEL(txt), TRUE);
        gtk_label_set_max_width_chars(GTK_LABEL(txt), 28);
        gtk_widget_set_hexpand(txt, TRUE);
        gtk_box_append(GTK_BOX(hint), txt);
        GtkWidget *setNow = gtk_button_new_with_label("Set limits now");
        addClasses(setNow, {"pill-small"});
        gtk_widget_set_name(setNow, "volume-set-limits");
        gtk_widget_set_valign(setNow, GTK_ALIGN_CENTER);
        onClick(setNow, [pop] {
            gtk_popover_popdown(GTK_POPOVER(pop));
            openZoneSettingsWithLimitsTip();
        });
        gtk_box_append(GTK_BOX(hint), setNow);
        GtkWidget *dismiss = iconButton("window-close-symbolic", "Dismiss", {"flat", "circular"});
        gtk_widget_set_valign(dismiss, GTK_ALIGN_CENTER);
        gtk_widget_set_name(dismiss, "volume-nag-dismiss");
        onClick(dismiss, [hint, settingsBtn] {
            g_key_file_set_boolean(app().state, "client", "volumeLimitsNagDismissed", TRUE);
            app().saveState();
            gtk_widget_set_visible(hint, FALSE);
            showLimitsTip(settingsBtn);
        });
        gtk_box_append(GTK_BOX(hint), dismiss);
        gtk_box_append(GTK_BOX(box), hint);
        break;
    }
}

// The OSD: a big volume icon and the level (one endpoint), "+" / "-" (incremental), "Muted" / "Unmuted",
// "Grouped volume" (several endpoints) or "Volume control is fixed".
void showVolumeOsd(const std::string &what)
{
    JsonObject *z = S().currentZone();
    JsonArray *outs = jarr(z, "outputs");
    JsonObject *o = jat(outs, 0);
    if (!o)
        return;
    bool muted = jbool(o, "muted");
    std::string text;
    if (what == "mute") {
        muted = !muted;   // the props diff comes after the key
        text = muted ? "Muted" : "Unmuted";
    } else if (jlen(outs) > 1)
        text = "Grouped volume";
    else if (jstr(o, "controlType") == "Incremental")
        text = what == "down" ? "-" : "+";
    else if (!hasSlider(o))
        text = "Volume control is fixed";
    else {
        const double step = std::max(0.5, jnum(o, "step", 1)) * 2;
        const double v = std::clamp(jnum(o, "volume") + (what == "up" ? step : what == "down" ? -step : 0.0), hardMin(o), hardMax(o));
        text = levelText(o, v);
    }
    static AdwToast *last = nullptr;
    if (last)
        adw_toast_dismiss(last);
    GtkWidget *row = hbox(sp::m);
    GtkWidget *icon = gtk_image_new_from_icon_name(muted ? "audio-volume-muted-symbolic" : "audio-volume-high-symbolic");
    gtk_image_set_pixel_size(GTK_IMAGE(icon), 32);
    gtk_box_append(GTK_BOX(row), icon);
    gtk_box_append(GTK_BOX(row), label(text, {"title-3", "numeric"}));
    gtk_widget_set_name(row, "volume-osd");
    AdwToast *t = adw_toast_new("");
    adw_toast_set_custom_title(t, row);
    adw_toast_set_timeout(t, 1);
    last = t;
    g_object_add_weak_pointer(G_OBJECT(t), reinterpret_cast<gpointer *>(&last));
    if (app().toasts)
        adw_toast_overlay_add_toast(app().toasts, t);
}

} // namespace loom::gtk
